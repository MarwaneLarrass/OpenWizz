// ============================================================================
// UserAccountGroups.cpp - Group Membership Management
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

#include "../include/UserAccountManager.hpp"
#include "../include/Logging.hpp"
#include "../include/OperationLogger.hpp"
#include <Windows.h>
#include <Lm.h>
#include <array>

#pragma comment(lib, "netapi32.lib")
#pragma comment(lib, "advapi32.lib")

namespace MigrationTool {

    // =========================================================================
    // Add User to Administrators Group
    // =========================================================================

    OwResult UserAccountManager::AddToAdministrators(const std::wstring& username) {
        auto* logger = OpLogger::UserAccount();
        logger->Info(L"Adding user to Administrators group: " + username, L"AddToAdministrators");
        
        if (username.empty()) {
            logger->Error(L"Username cannot be empty", L"AddToAdministrators");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, 
                L"Username cannot be empty", 
                L"UserAccountManager") };
        }

        // Wait for user SID to be available in SAM database
        constexpr int MAX_RETRIES = 10;
        constexpr DWORD RETRY_DELAY_MS = 100;
        
        logger->Debug(L"Waiting for user SID to become available in SAM...", L"AddToAdministrators");
        
        UserSidInfo userSidInfo;
        for (int attempt = 0; attempt < MAX_RETRIES; ++attempt) {
            userSidInfo = GetUserSid(username);
            if (userSidInfo.valid) {
                logger->Debug(std::format(L"User SID found on attempt {}: {}", 
                    attempt + 1, userSidInfo.sidString), L"AddToAdministrators");
                break;
            }
            
            if (attempt < MAX_RETRIES - 1) {
                logger->Debug(std::format(L"Attempt {} failed, retrying in {}ms...", 
                    attempt + 1, RETRY_DELAY_MS), L"AddToAdministrators");
                Sleep(RETRY_DELAY_MS);
            }
        }
        
        if (!userSidInfo.valid) {
            logger->Error(std::format(L"User SID not available after {} retries: {}", 
                MAX_RETRIES, username), L"AddToAdministrators");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                std::format(L"User not found in SAM database after {} retries. The account may not have been created successfully.", MAX_RETRIES),
                L"UserAccountManager") };
        }

        // Get the localized name for the Administrators group using well-known SID
        std::array<BYTE, SECURITY_MAX_SID_SIZE> adminsSidBuffer{};
        DWORD adminsSidSize = SECURITY_MAX_SID_SIZE;
        if (!CreateWellKnownSid(WinBuiltinAdministratorsSid, nullptr, adminsSidBuffer.data(), &adminsSidSize)) {
            DWORD err = GetLastError();
            logger->LogWinError(L"CreateWellKnownSid (Administrators)", err, L"AddToAdministrators");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                std::format(L"Failed to create Administrators SID: {}", err),
                L"UserAccountManager") };
        }

        // Lookup the localized group name
        std::array<WCHAR, 256> groupName{};
        DWORD groupNameSize = 256;
        std::array<WCHAR, 256> domainName{};
        DWORD domainNameSize = 256;
        SID_NAME_USE sidType;
        
        if (!LookupAccountSidW(nullptr, adminsSidBuffer.data(), groupName.data(), &groupNameSize, 
                               domainName.data(), &domainNameSize, &sidType)) {
            DWORD err = GetLastError();
            logger->LogWinError(L"LookupAccountSid (Administrators)", err, L"AddToAdministrators");
            // Fallback to English name
            wcscpy_s(groupName.data(), groupName.size(), L"Administrators");
            logger->Warn(L"Using fallback group name: Administrators", L"AddToAdministrators");
        }
        
        logger->Debug(L"Resolved Administrators group name: " + std::wstring(groupName.data()), L"AddToAdministrators");

        // Add user to group with retry loop for transient failures
        LOCALGROUP_MEMBERS_INFO_3 member = {};
        member.lgrmi3_domainandname = const_cast<LPWSTR>(username.c_str());

        NET_API_STATUS status = ERROR_NOT_FOUND;
        
        for (int attempt = 0; attempt < MAX_RETRIES; ++attempt) {
            logger->Debug(std::format(L"NetLocalGroupAddMembers attempt {}/{} for group: {}",
                attempt + 1, MAX_RETRIES, groupName.data()), L"AddToAdministrators");
            
            status = NetLocalGroupAddMembers(
                nullptr,                    // Local computer
                groupName.data(),          // Localized group name
                3,                         // Info level
                reinterpret_cast<LPBYTE>(&member),
                1                          // One member
            );

            logger->Debug(std::format(L"NetLocalGroupAddMembers returned: {}", status), L"AddToAdministrators");

            // Success or already a member - done
            if (status == NERR_Success || status == ERROR_MEMBER_IN_ALIAS) {
                break;
            }
            
            // User not found - retry after delay (SAM may still be committing)
            if ((status == NERR_UserNotFound || status == ERROR_NO_SUCH_MEMBER) && attempt < MAX_RETRIES - 1) {
                logger->Debug(std::format(L"User not found in group API, retrying in {}ms...",
                    RETRY_DELAY_MS), L"AddToAdministrators");
                Sleep(RETRY_DELAY_MS);
                continue;
            }
            
            // Other errors - don't retry
            break;
        }

        if (status != NERR_Success && status != ERROR_MEMBER_IN_ALIAS) {
            std::wstring errorMsg = std::format(L"Failed to add user to Administrators group (NetAPI error: {})", status);
            logger->Error(errorMsg, L"AddToAdministrators");
            logger->LogNetApiError(L"NetLocalGroupAddMembers", status, L"AddToAdministrators");
            OwLog::Error(errorMsg, L"UserAccountManager");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, 
                errorMsg, 
                L"UserAccountManager") };
        }

        if (status == ERROR_MEMBER_IN_ALIAS) {
            logger->Info(L"User already in Administrators group", L"AddToAdministrators");
        } else {
            logger->Success(L"User added to Administrators group: " + username, L"AddToAdministrators");
        }
        OwLog::Success(L"User added to Administrators group: " + username, L"UserAccountManager");
        return { true, {} };
    }

    // =========================================================================
    // Add User to Users Group
    // =========================================================================

    OwResult UserAccountManager::AddToUsers(const std::wstring& username) {
        auto* logger = OpLogger::UserAccount();
        logger->Info(L"Adding user to Users group: " + username, L"AddToUsers");
        
        if (username.empty()) {
            logger->Error(L"Username cannot be empty", L"AddToUsers");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, 
                L"Username cannot be empty", 
                L"UserAccountManager") };
        }

        // Get the localized name for the Users group using well-known SID
        std::array<BYTE, SECURITY_MAX_SID_SIZE> usersSidBuffer{};
        DWORD usersSidSize = SECURITY_MAX_SID_SIZE;
        if (!CreateWellKnownSid(WinBuiltinUsersSid, nullptr, usersSidBuffer.data(), &usersSidSize)) {
            DWORD err = GetLastError();
            logger->LogWinError(L"CreateWellKnownSid (Users)", err, L"AddToUsers");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                std::format(L"Failed to create Users SID: {}", err),
                L"UserAccountManager") };
        }

        // Lookup the localized group name
        std::array<WCHAR, 256> groupName{};
        DWORD groupNameSize = 256;
        std::array<WCHAR, 256> domainName{};
        DWORD domainNameSize = 256;
        SID_NAME_USE sidType;
        
        if (!LookupAccountSidW(nullptr, usersSidBuffer.data(), groupName.data(), &groupNameSize, 
                               domainName.data(), &domainNameSize, &sidType)) {
            DWORD err = GetLastError();
            logger->LogWinError(L"LookupAccountSid (Users)", err, L"AddToUsers");
            // Fallback to English name
            wcscpy_s(groupName.data(), groupName.size(), L"Users");
            logger->Warn(L"Using fallback group name: Users", L"AddToUsers");
        }
        
        logger->Debug(L"Resolved Users group name: " + std::wstring(groupName.data()), L"AddToUsers");

        LOCALGROUP_MEMBERS_INFO_3 member = {};
        member.lgrmi3_domainandname = const_cast<LPWSTR>(username.c_str());

        logger->Debug(L"Calling NetLocalGroupAddMembers for group: " + std::wstring(groupName.data()), L"AddToUsers");
        NET_API_STATUS status = NetLocalGroupAddMembers(
            nullptr,                    // Local computer
            groupName.data(),          // Localized group name
            3,                         // Info level
            reinterpret_cast<LPBYTE>(&member),
            1                          // One member
        );

        logger->Debug(L"NetLocalGroupAddMembers (Users) returned: " + std::to_wstring(status), L"AddToUsers");

        if (status != NERR_Success && status != ERROR_MEMBER_IN_ALIAS) {
            std::wstring errorMsg = L"Failed to add user to Users group (NetAPI error: " + 
                std::to_wstring(status) + L")";
            logger->Error(errorMsg, L"AddToUsers");
            logger->LogNetApiError(L"NetLocalGroupAddMembers", status, L"AddToUsers");
            OwLog::Error(errorMsg, L"UserAccountManager");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, 
                errorMsg, 
                L"UserAccountManager") };
        }

        if (status == ERROR_MEMBER_IN_ALIAS) {
            logger->Info(L"User already in Users group", L"AddToUsers");
        } else {
            logger->Success(L"User added to Users group: " + username, L"AddToUsers");
        }
        OwLog::Success(L"User added to Users group: " + username, L"UserAccountManager");
        return { true, {} };
    }

} // namespace MigrationTool

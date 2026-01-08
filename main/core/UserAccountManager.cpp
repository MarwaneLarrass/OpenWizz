// ============================================================================
// UserAccountManager.cpp - Windows User Account Management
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

#include "../header/UserAccountManager.hpp"
#include "../header/Logging.hpp"
#include <Windows.h>
#include <lm.h>

#pragma comment(lib, "netapi32.lib")

namespace MigrationTool {

    bool UserAccountManager::UserExists(const std::wstring& username) {
        if (username.empty()) return false;

        USER_INFO_0* pUserInfo = nullptr;
        NET_API_STATUS status = NetUserGetInfo(
            nullptr,                    // Local computer
            username.c_str(),          // Username
            0,                         // Info level 0 (basic info)
            reinterpret_cast<LPBYTE*>(&pUserInfo)
        );

        if (pUserInfo) {
            NetApiBufferFree(pUserInfo);
        }

        return (status == NERR_Success);
    }

    OwResult UserAccountManager::CreateLocalUser(
        const std::wstring& username,
        const std::wstring& password,
        const std::wstring& fullName,
        const std::wstring& description)
    {
        if (username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, 
                L"Username cannot be empty", 
                L"UserAccountManager") };
        }

        // Check if user already exists
        if (UserExists(username)) {
            OwLog::Info(L"User already exists: " + username, L"UserAccountManager");
            return { true, {} };  // Not an error - user exists
        }

        // Prepare user info structure
        USER_INFO_1 userInfo = {};
        userInfo.usri1_name = const_cast<LPWSTR>(username.c_str());
        userInfo.usri1_password = const_cast<LPWSTR>(password.empty() ? L"" : password.c_str());
        userInfo.usri1_priv = USER_PRIV_USER;  // Regular user privileges
        userInfo.usri1_home_dir = nullptr;
        userInfo.usri1_comment = const_cast<LPWSTR>(description.empty() ? 
            L"Migrated user account" : description.c_str());
        userInfo.usri1_flags = UF_SCRIPT | UF_DONT_EXPIRE_PASSWD;  // Enable account, password doesn't expire
        userInfo.usri1_script_path = nullptr;

        // Create the user
        DWORD errorParam = 0;
        NET_API_STATUS status = NetUserAdd(
            nullptr,                    // Local computer
            1,                         // Info level 1
            reinterpret_cast<LPBYTE>(&userInfo),
            &errorParam
        );

        if (status != NERR_Success) {
            std::wstring errorMsg = L"Failed to create user account: " + username + L" (NetAPI error: " + 
                std::to_wstring(status) + L")";
            
            if (status == ERROR_ACCESS_DENIED) {
                errorMsg += L" - Access denied. Administrator privileges required.";
            } else if (status == NERR_UserExists) {
                errorMsg += L" - User already exists.";
            } else if (status == NERR_PasswordTooShort) {
                errorMsg += L" - Password does not meet complexity requirements.";
            } else if (status == NERR_BadUsername) {
                errorMsg += L" - Invalid username.";
            }

            OwLog::Error(errorMsg, L"UserAccountManager");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, 
                errorMsg, 
                L"UserAccountManager") };
        }

        OwLog::Success(L"User account created: " + username, L"UserAccountManager");

        // Add user to Users group (standard practice)
        auto addResult = AddToUsers(username);
        if (!addResult.success) {
            OwLog::Warn(L"Failed to add user to Users group: " + addResult.error.message, 
                L"UserAccountManager");
        }

        return { true, {} };
    }

    OwResult UserAccountManager::AddToAdministrators(const std::wstring& username) {
        if (username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, 
                L"Username cannot be empty", 
                L"UserAccountManager") };
        }

        LOCALGROUP_MEMBERS_INFO_3 member = {};
        member.lgrmi3_domainandname = const_cast<LPWSTR>(username.c_str());

        NET_API_STATUS status = NetLocalGroupAddMembers(
            nullptr,                    // Local computer
            L"Administrators",         // Group name
            3,                         // Info level
            reinterpret_cast<LPBYTE>(&member),
            1                          // One member
        );

        if (status != NERR_Success && status != ERROR_MEMBER_IN_ALIAS) {
            std::wstring errorMsg = L"Failed to add user to Administrators group (NetAPI error: " + 
                std::to_wstring(status) + L")";
            OwLog::Error(errorMsg, L"UserAccountManager");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, 
                errorMsg, 
                L"UserAccountManager") };
        }

        OwLog::Success(L"User added to Administrators group: " + username, L"UserAccountManager");
        return { true, {} };
    }

    OwResult UserAccountManager::AddToUsers(const std::wstring& username) {
        if (username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, 
                L"Username cannot be empty", 
                L"UserAccountManager") };
        }

        LOCALGROUP_MEMBERS_INFO_3 member = {};
        member.lgrmi3_domainandname = const_cast<LPWSTR>(username.c_str());

        NET_API_STATUS status = NetLocalGroupAddMembers(
            nullptr,                    // Local computer
            L"Users",                  // Group name
            3,                         // Info level
            reinterpret_cast<LPBYTE>(&member),
            1                          // One member
        );

        if (status != NERR_Success && status != ERROR_MEMBER_IN_ALIAS) {
            std::wstring errorMsg = L"Failed to add user to Users group (NetAPI error: " + 
                std::to_wstring(status) + L")";
            OwLog::Error(errorMsg, L"UserAccountManager");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, 
                errorMsg, 
                L"UserAccountManager") };
        }

        OwLog::Success(L"User added to Users group: " + username, L"UserAccountManager");
        return { true, {} };
    }

} // namespace MigrationTool

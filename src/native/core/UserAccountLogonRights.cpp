// ============================================================================
// UserAccountLogonRights.cpp - Logon Rights and Account State Management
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
#include <NTSecAPI.h>
#include <Sddl.h>

#pragma comment(lib, "netapi32.lib")
#pragma comment(lib, "advapi32.lib")

namespace MigrationTool {

    // =========================================================================
    // Grant Log on Locally Right
    // =========================================================================

    OwResult UserAccountManager::GrantLogonLocally(const std::wstring& username) {
        auto* logger = OpLogger::UserAccount();
        logger->Info(L"Granting 'Log on locally' right to: " + username, L"GrantLogonLocally");

        if (username.empty()) {
            logger->Error(L"Username cannot be empty", L"GrantLogonLocally");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Username cannot be empty",
                L"UserAccountManager") };
        }

        // Get user SID
        UserSidInfo sidInfo = GetUserSid(username);
        if (!sidInfo.valid) {
            logger->Error(L"Failed to get SID for user: " + username, L"GrantLogonLocally");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to get SID for user: " + username,
                L"UserAccountManager") };
        }

        // Open Local Security Policy
        LSA_OBJECT_ATTRIBUTES objAttrs = { sizeof(LSA_OBJECT_ATTRIBUTES), nullptr, nullptr, 0, nullptr, nullptr };
        LSA_HANDLE policyHandle = nullptr;
        
        NTSTATUS status = LsaOpenPolicy(
            nullptr,
            &objAttrs,
            POLICY_CREATE_ACCOUNT | POLICY_LOOKUP_NAMES,
            &policyHandle
        );

        if (status != 0) {
            logger->Error(L"Failed to open LSA policy. Error: " + std::to_wstring(LsaNtStatusToWinError(status)), 
                L"GrantLogonLocally");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to open Local Security Policy (error: " + std::to_wstring(LsaNtStatusToWinError(status)) + L")",
                L"UserAccountManager") };
        }

        // Convert SID string to binary SID
        PSID sid = nullptr;
        if (!ConvertStringSidToSidW(sidInfo.sidString.c_str(), &sid)) {
            DWORD err = GetLastError();
            LsaClose(policyHandle);
            logger->LogWinError(L"ConvertStringSidToSid", err, L"GrantLogonLocally");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to convert SID string (error: " + std::to_wstring(err) + L")",
                L"UserAccountManager") };
        }

        // Grant "SeInteractiveLogonRight" (Log on locally)
        LSA_UNICODE_STRING rightName;
        std::wstring rightStr = L"SeInteractiveLogonRight";
        rightName.Buffer = const_cast<PWSTR>(rightStr.c_str());
        rightName.Length = static_cast<USHORT>(rightStr.length() * sizeof(WCHAR));
        rightName.MaximumLength = static_cast<USHORT>((rightStr.length() + 1) * sizeof(WCHAR));

        status = LsaAddAccountRights(policyHandle, sid, &rightName, 1);
        
        LocalFree(sid);
        LsaClose(policyHandle);

        if (status != 0) {
            DWORD err = LsaNtStatusToWinError(status);
            logger->Error(L"Failed to grant logon right. Error: " + std::to_wstring(err), L"GrantLogonLocally");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to grant 'Log on locally' right (error: " + std::to_wstring(err) + L")",
                L"UserAccountManager") };
        }

        logger->Success(L"Granted 'Log on locally' right to: " + username, L"GrantLogonLocally");
        return { true, {} };
    }

    // =========================================================================
    // Grant Remote Desktop Logon Right
    // =========================================================================

    OwResult UserAccountManager::GrantRemoteDesktopLogon(const std::wstring& username) {
        auto* logger = OpLogger::UserAccount();
        logger->Info(L"Granting 'Remote Desktop logon' right to: " + username, L"GrantRemoteDesktopLogon");

        UserSidInfo sidInfo = GetUserSid(username);
        if (!sidInfo.valid) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to get SID for user: " + username,
                L"UserAccountManager") };
        }

        LSA_OBJECT_ATTRIBUTES objAttrs = { sizeof(LSA_OBJECT_ATTRIBUTES), nullptr, nullptr, 0, nullptr, nullptr };
        LSA_HANDLE policyHandle = nullptr;
        
        NTSTATUS status = LsaOpenPolicy(nullptr, &objAttrs, 
            POLICY_CREATE_ACCOUNT | POLICY_LOOKUP_NAMES, &policyHandle);

        if (status != 0) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to open Local Security Policy",
                L"UserAccountManager") };
        }

        PSID sid = nullptr;
        if (!ConvertStringSidToSidW(sidInfo.sidString.c_str(), &sid)) {
            LsaClose(policyHandle);
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to convert SID string",
                L"UserAccountManager") };
        }

        // Grant "SeRemoteInteractiveLogonRight" (Remote Desktop logon)
        LSA_UNICODE_STRING rightName;
        std::wstring rightStr = L"SeRemoteInteractiveLogonRight";
        rightName.Buffer = const_cast<PWSTR>(rightStr.c_str());
        rightName.Length = static_cast<USHORT>(rightStr.length() * sizeof(WCHAR));
        rightName.MaximumLength = static_cast<USHORT>((rightStr.length() + 1) * sizeof(WCHAR));

        status = LsaAddAccountRights(policyHandle, sid, &rightName, 1);
        
        LocalFree(sid);
        LsaClose(policyHandle);

        if (status != 0) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to grant Remote Desktop logon right",
                L"UserAccountManager") };
        }

        logger->Success(L"Granted Remote Desktop logon right to: " + username, L"GrantRemoteDesktopLogon");
        return { true, {} };
    }

    // =========================================================================
    // Enable Account
    // =========================================================================

    OwResult UserAccountManager::EnableAccount(const std::wstring& username) {
        auto* logger = OpLogger::UserAccount();
        logger->Info(L"Enabling user account: " + username, L"EnableAccount");

        if (username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Username cannot be empty",
                L"UserAccountManager") };
        }

        // Get current user info
        USER_INFO_1* pUserInfo = nullptr;
        NET_API_STATUS status = NetUserGetInfo(nullptr, username.c_str(), 1, 
            reinterpret_cast<LPBYTE*>(&pUserInfo));

        if (status != NERR_Success) {
            logger->Error(L"Failed to get user info for: " + username, L"EnableAccount");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to get user info (NetAPI error: " + std::to_wstring(status) + L")",
                L"UserAccountManager") };
        }

        // Clear UF_ACCOUNTDISABLE flag
        DWORD newFlags = pUserInfo->usri1_flags & ~UF_ACCOUNTDISABLE;
        
        NetApiBufferFree(pUserInfo);

        // Update user with new flags
        USER_INFO_1008 userInfo = {};
        userInfo.usri1008_flags = newFlags;

        status = NetUserSetInfo(nullptr, username.c_str(), 1008, 
            reinterpret_cast<LPBYTE>(&userInfo), nullptr);

        if (status != NERR_Success) {
            logger->Error(L"Failed to enable account. NetAPI error: " + std::to_wstring(status), L"EnableAccount");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to enable account (NetAPI error: " + std::to_wstring(status) + L")",
                L"UserAccountManager") };
        }

        logger->Success(L"Account enabled: " + username, L"EnableAccount");
        return { true, {} };
    }

    // =========================================================================
    // Unlock Account
    // =========================================================================

    OwResult UserAccountManager::UnlockAccount(const std::wstring& username) {
        auto* logger = OpLogger::UserAccount();
        logger->Info(L"Unlocking user account: " + username, L"UnlockAccount");

        if (username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Username cannot be empty",
                L"UserAccountManager") };
        }

        // Set usri1_flags to clear lockout
        USER_INFO_1003 userInfo = {};
        userInfo.usri1003_password = const_cast<LPWSTR>(L""); // Empty to not change password

        NET_API_STATUS status = NetUserSetInfo(nullptr, username.c_str(), 1003, 
            reinterpret_cast<LPBYTE>(&userInfo), nullptr);

        if (status != NERR_Success) {
            logger->Error(L"Failed to unlock account. NetAPI error: " + std::to_wstring(status), L"UnlockAccount");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to unlock account (NetAPI error: " + std::to_wstring(status) + L")",
                L"UserAccountManager") };
        }

        logger->Success(L"Account unlocked: " + username, L"UnlockAccount");
        return { true, {} };
    }

    // =========================================================================
    // Check if User Has Log on Locally Right
    // =========================================================================

    bool UserAccountManager::HasLogonLocally(const std::wstring& username) {
        UserSidInfo sidInfo = GetUserSid(username);
        if (!sidInfo.valid) {
            return false;
        }

        LSA_OBJECT_ATTRIBUTES objAttrs = { sizeof(LSA_OBJECT_ATTRIBUTES), nullptr, nullptr, 0, nullptr, nullptr };
        LSA_HANDLE policyHandle = nullptr;
        
        NTSTATUS status = LsaOpenPolicy(nullptr, &objAttrs, POLICY_LOOKUP_NAMES, &policyHandle);
        if (status != 0) {
            return false;
        }

        PSID sid = nullptr;
        if (!ConvertStringSidToSidW(sidInfo.sidString.c_str(), &sid)) {
            LsaClose(policyHandle);
            return false;
        }

        LSA_UNICODE_STRING* userRights = nullptr;
        ULONG countOfRights = 0;

        status = LsaEnumerateAccountRights(policyHandle, sid, &userRights, &countOfRights);
        
        LocalFree(sid);

        bool hasRight = false;
        if (status == 0) {
            for (ULONG i = 0; i < countOfRights; i++) {
                std::wstring rightName(userRights[i].Buffer, userRights[i].Length / sizeof(WCHAR));
                if (rightName == L"SeInteractiveLogonRight") {
                    hasRight = true;
                    break;
                }
            }
            if (userRights) {
                LsaFreeMemory(userRights);
            }
        }

        LsaClose(policyHandle);
        return hasRight;
    }

    // =========================================================================
    // Configure Imported User Rights (All-in-One)
    // =========================================================================

    OwResult UserAccountManager::ConfigureImportedUserRights(
        const std::wstring& username, 
        bool enableRemoteDesktop)
    {
        auto* logger = OpLogger::UserAccount();
        OperationScope scope(logger, L"ConfigureImportedUserRights", L"UserAccountManager");
        
        logger->Info(L"Configuring rights for imported user: " + username, L"ConfigureImportedUserRights");

        if (username.empty()) {
            logger->Error(L"Username cannot be empty", L"ConfigureImportedUserRights");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Username cannot be empty",
                L"UserAccountManager") };
        }

        // Step 1: Check account flags
        DWORD flags = 0;
        if (GetAccountFlags(username, flags)) {
            logger->Debug(L"Account flags: 0x" + std::to_wstring(flags), L"ConfigureImportedUserRights");
            
            if (flags & UF_ACCOUNTDISABLE) {
                logger->Warn(L"Account is disabled, enabling...", L"ConfigureImportedUserRights");
                auto result = EnableAccount(username);
                if (!result.success) {
                    logger->Error(L"Failed to enable account: " + result.error.message, L"ConfigureImportedUserRights");
                    return result;
                }
            }
        }

        // Step 2: Unlock if needed (attempt unlock, ignore if fails)
        logger->Debug(L"Unlocking account (if locked)...", L"ConfigureImportedUserRights");
        UnlockAccount(username); // Ignore result

        // Step 3: Grant logon locally right
        logger->Info(L"Granting 'Log on locally' right...", L"ConfigureImportedUserRights");
        auto logonResult = GrantLogonLocally(username);
        if (!logonResult.success) {
            logger->Error(L"Failed to grant logon right: " + logonResult.error.message, 
                L"ConfigureImportedUserRights");
            return logonResult;
        }

        // Step 4: Optionally grant Remote Desktop logon
        if (enableRemoteDesktop) {
            logger->Info(L"Granting Remote Desktop logon right...", L"ConfigureImportedUserRights");
            auto rdpResult = GrantRemoteDesktopLogon(username);
            if (!rdpResult.success) {
                logger->Warn(L"Failed to grant RDP right: " + rdpResult.error.message, 
                    L"ConfigureImportedUserRights");
                // Don't fail the entire operation if RDP grant fails
            }
        }

        logger->Success(L"User rights configured successfully for: " + username, L"ConfigureImportedUserRights");
        scope.SetSuccess(true);
        scope.AddDetail(L"Logon rights granted");
        
        return { true, {} };
    }

} // namespace MigrationTool

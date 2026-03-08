// ============================================================================
// UserAccountCore.cpp - Basic User Account Operations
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

#pragma comment(lib, "netapi32.lib")

namespace MigrationTool {

    // =========================================================================
    // User Existence Check
    // =========================================================================

    bool UserAccountManager::UserExists(const std::wstring& username) {
        if (username.empty()) return false;

        auto* logger = OpLogger::UserAccount();
        logger->Debug(L"Checking if user exists: " + username, L"UserExists");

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

        bool exists = (status == NERR_Success);
        logger->Debug(std::format(L"User '{}' exists: {} (NetAPI status: {})", 
            username, exists ? L"Yes" : L"No", status), L"UserExists");

        return exists;
    }

    // =========================================================================
    // Create Local User Account
    // =========================================================================

    OwResult UserAccountManager::CreateLocalUser(
        const std::wstring& username,
        const std::wstring& password,
        const std::wstring& fullName,
        const std::wstring& description)
    {
        auto* logger = OpLogger::UserAccount();
        OperationScope scope(logger, L"CreateLocalUser", L"UserAccountManager");
        
        logger->Info(L"Creating local user account: " + username, L"CreateLocalUser");
        logger->Debug(L"  Password provided: " + std::wstring(password.empty() ? L"No" : L"Yes"), L"CreateLocalUser");
        logger->Debug(L"  Full name: " + fullName, L"CreateLocalUser");
        logger->Debug(L"  Description: " + description, L"CreateLocalUser");
        
        if (username.empty()) {
            logger->Error(L"Username cannot be empty", L"CreateLocalUser");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, 
                L"Username cannot be empty", 
                L"UserAccountManager") };
        }

        // Check if user already exists
        if (UserExists(username)) {
            logger->Info(L"User already exists: " + username, L"CreateLocalUser");
            OwLog::Info(L"User already exists: " + username, L"UserAccountManager");
            scope.SetSuccess(true);
            scope.AddDetail(L"User already existed");
            // Profile migration is file-level only - we do not migrate SAM hashes
            return { true, {} };
        }

        // Prepare user info structure
        USER_INFO_1 userInfo = {};
        userInfo.usri1_name = const_cast<LPWSTR>(username.c_str());
        userInfo.usri1_password = const_cast<LPWSTR>(password.empty() ? L"" : password.c_str());
        userInfo.usri1_priv = USER_PRIV_USER;
        userInfo.usri1_home_dir = nullptr;
        userInfo.usri1_comment = const_cast<LPWSTR>(description.empty() ? 
            L"Migrated user account" : description.c_str());
        userInfo.usri1_flags = UF_SCRIPT | UF_DONT_EXPIRE_PASSWD;
        userInfo.usri1_script_path = nullptr;

        logger->Debug(L"Calling NetUserAdd...", L"CreateLocalUser");
        logger->Debug(std::format(L"  usri1_flags: 0x{:X}", userInfo.usri1_flags), L"CreateLocalUser");

        // Create the user
        DWORD errorParam = 0;
        NET_API_STATUS status = NetUserAdd(
            nullptr,
            1,
            reinterpret_cast<LPBYTE>(&userInfo),
            &errorParam
        );

        logger->Debug(std::format(L"NetUserAdd returned: status={}, errorParam={}", status, errorParam), L"CreateLocalUser");

        if (status != NERR_Success) {
            std::wstring errorMsg = std::format(L"Failed to create user account: {} (NetAPI error: {})",
                username, status);
            
            if (status == ERROR_ACCESS_DENIED) {
                errorMsg += L" - Access denied. Administrator privileges required.";
                logger->LogWinError(L"NetUserAdd", ERROR_ACCESS_DENIED, L"CreateLocalUser");
            } else if (status == NERR_UserExists) {
                errorMsg += L" - User already exists.";
            } else if (status == NERR_PasswordTooShort) {
                errorMsg += L" - Password does not meet complexity requirements.";
            } else if (status == NERR_BadUsername) {
                errorMsg += L" - Invalid username.";
            }

            logger->Error(errorMsg, L"CreateLocalUser");
            logger->LogNetApiError(L"NetUserAdd", status, L"CreateLocalUser");
            OwLog::Error(errorMsg, L"UserAccountManager");
            
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, 
                errorMsg, 
                L"UserAccountManager") };
        }

        logger->Success(L"User account created: " + username, L"CreateLocalUser");
        OwLog::Success(L"User account created: " + username, L"UserAccountManager");

        // Add user to Users group (standard practice)
        logger->Debug(L"Adding user to Users group...", L"CreateLocalUser");
        if (auto addResult = AddToUsers(username); !addResult.success) {
            logger->Warn(L"Failed to add user to Users group: " + addResult.error.message, L"CreateLocalUser");
            OwLog::Warn(L"Failed to add user to Users group: " + addResult.error.message, 
                L"UserAccountManager");
        } else {
            logger->Success(L"User added to Users group", L"CreateLocalUser");
        }

        scope.SetSuccess(true);
        scope.AddDetail(L"Account created successfully");
        return { true, {} };
    }

    // =========================================================================
    // Delete Local User Account
    // =========================================================================

    OwResult UserAccountManager::DeleteLocalUser(const std::wstring& username)
    {
        auto* logger = OpLogger::UserAccount();
        OperationScope scope(logger, L"DeleteLocalUser", L"UserAccountManager");
        
        logger->Info(L"Deleting local user account: " + username, L"DeleteLocalUser");

        if (username.empty()) {
            logger->Error(L"Username cannot be empty", L"DeleteLocalUser");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Username cannot be empty",
                L"UserAccountManager") };
        }

        // Check if user exists first (idempotent operation)
        if (!UserExists(username)) {
            logger->Info(L"User account '" + username + L"' does not exist (already deleted)", L"DeleteLocalUser");
            scope.SetSuccess(true);
            scope.AddDetail(L"Account already deleted");
            return { true, {} };
        }

        logger->Debug(L"Calling NetUserDel for: " + username, L"DeleteLocalUser");
        
        NET_API_STATUS status = NetUserDel(
            nullptr,                    // Local computer
            username.c_str()           // Username to delete
        );

        if (status != NERR_Success) {
            std::wstring errorMsg = L"Failed to delete user account: " + username;
            
            switch (status) {
                case ERROR_ACCESS_DENIED:
                    errorMsg += L" - Access denied. Administrator privileges required.";
                    logger->LogWinError(L"NetUserDel", ERROR_ACCESS_DENIED, L"DeleteLocalUser");
                    break;
                    
                case NERR_UserNotFound:
                    // User doesn't exist - treat as success (idempotent)
                    logger->Info(L"User not found (already deleted): " + username, L"DeleteLocalUser");
                    scope.SetSuccess(true);
                    scope.AddDetail(L"User not found (OK)");
                    return { true, {} };
                    
                case ERROR_INVALID_NAME:
                    errorMsg += L" - Invalid username format.";
                    break;
                    
                default:
                    errorMsg += L" - NetAPI error: " + std::to_wstring(status);
                    logger->LogNetApiError(L"NetUserDel", status, L"DeleteLocalUser");
                    break;
            }

            logger->Error(errorMsg, L"DeleteLocalUser");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                errorMsg,
                L"UserAccountManager") };
        }

        logger->Success(L"User account deleted successfully: " + username, L"DeleteLocalUser");
        OwLog::Success(L"User account deleted from SAM: " + username, L"UserAccountManager");

        scope.SetSuccess(true);
        scope.AddDetail(L"Account removed from SAM");

        return { true, {} };
    }

    // =========================================================================
    // Set Target Account Password (Destination Security)
    // Uses USER_INFO_1003 + NetUserSetInfo to inject password into SAM.
    // Forces UF_PASSWORD_REQD so Windows never allows blank-password logon.
    // =========================================================================

    OwResult UserAccountManager::SetTargetAccountPassword(
        const std::wstring& username,
        const std::wstring& password)
    {
        auto* logger = OpLogger::UserAccount();
        OperationScope scope(logger, L"SetTargetAccountPassword", L"UserAccountManager");

        logger->Info(L"Setting password for migrated account: " + username, L"SetTargetAccountPassword");

        if (username.empty() || password.empty()) {
            logger->Error(L"Username and password must not be empty", L"SetTargetAccountPassword");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Username and password must not be empty",
                L"UserAccountManager") };
        }

        // ---- Step 1: Set the password via USER_INFO_1003 ----
        // Allocate a writable copy so NetUserSetInfo can work with it.
        std::wstring passwordCopy = password;

        USER_INFO_1003 pwInfo{};
        pwInfo.usri1003_password = const_cast<LPWSTR>(passwordCopy.c_str());

        DWORD parmError = 0;
        NET_API_STATUS status = NetUserSetInfo(
            nullptr,                                         // local computer
            username.c_str(),                                // target user
            1003,                                            // info level for password-only
            reinterpret_cast<LPBYTE>(&pwInfo),
            &parmError);

        // Wipe the password copy from memory immediately
        SecureZeroMemory(passwordCopy.data(), passwordCopy.size() * sizeof(wchar_t));

        if (status != NERR_Success) {
            std::wstring errorMsg = std::format(
                L"NetUserSetInfo(1003) failed for '{}': status={}, parmError={}",
                username, status, parmError);

            if (status == ERROR_ACCESS_DENIED) {
                errorMsg += L" — Administrator privileges required.";
            } else if (status == NERR_PasswordTooShort) {
                errorMsg += L" — Password does not meet complexity requirements.";
            } else if (status == NERR_UserNotFound) {
                errorMsg += L" — User account not found in SAM.";
            }

            logger->Error(errorMsg, L"SetTargetAccountPassword");
            logger->LogNetApiError(L"NetUserSetInfo", status, L"SetTargetAccountPassword");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, errorMsg, L"UserAccountManager") };
        }

        logger->Success(L"Password set successfully for: " + username, L"SetTargetAccountPassword");

        // ---- Step 2: Force UF_PASSWORD_REQD flag ----
        DWORD currentFlags = 0;
        if (GetAccountFlags(username, currentFlags)) {
            if (!(currentFlags & UF_PASSWD_NOTREQD)) {
                // Flag is already correct (password IS required)
                logger->Debug(L"UF_PASSWD_NOTREQD is already clear — good", L"SetTargetAccountPassword");
            } else {
                // Clear UF_PASSWD_NOTREQD to enforce password requirement
                USER_INFO_1008 flagInfo{};
                flagInfo.usri1008_flags = currentFlags & ~UF_PASSWD_NOTREQD;

                status = NetUserSetInfo(nullptr, username.c_str(), 1008,
                                        reinterpret_cast<LPBYTE>(&flagInfo), &parmError);
                if (status != NERR_Success) {
                    logger->Warn(std::format(
                        L"Failed to clear UF_PASSWD_NOTREQD for '{}': status={}",
                        username, status), L"SetTargetAccountPassword");
                } else {
                    logger->Info(L"UF_PASSWD_NOTREQD cleared — password is now mandatory", 
                                 L"SetTargetAccountPassword");
                }
            }
        } else {
            logger->Warn(L"Could not read account flags for: " + username, L"SetTargetAccountPassword");
        }

        scope.SetSuccess(true);
        scope.AddDetail(L"Password set and UF_PASSWORD_REQD enforced");
        return { true, {} };
    }

    // =========================================================================
    // Get Account Flags
    // =========================================================================

    bool UserAccountManager::GetAccountFlags(const std::wstring& username, DWORD& flags) {
        if (username.empty()) {
            return false;
        }

        USER_INFO_1* pUserInfo = nullptr;
        NET_API_STATUS status = NetUserGetInfo(nullptr, username.c_str(), 1, 
            reinterpret_cast<LPBYTE*>(&pUserInfo));

        if (status != NERR_Success) {
            return false;
        }

        flags = pUserInfo->usri1_flags;
        NetApiBufferFree(pUserInfo);
        return true;
    }

} // namespace MigrationTool

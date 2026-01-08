// ============================================================================
// UserAccountManager.cpp - User Account Creation and Management
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../header/UserAccountManager.hpp"
#include "../header/Logging.hpp"
#include <Windows.h>
#include <Lm.h>
#include <sddl.h>

#pragma comment(lib, "netapi32.lib")

namespace MigrationTool {

    OwResult UserAccountManager::CreateLocalUser(
        const std::wstring& username,
        const std::wstring& password,
        const std::wstring& fullName,
        const std::wstring& description)
    {
        if (username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INVALID_PARAMETER, 
                L"Username cannot be empty", 
                L"UserAccountManager") };
        }

        OwLog::Info(L"Creating local user account: " + username, L"UserAccountManager");

        // Check if user already exists
        if (UserExists(username)) {
            OwLog::Warn(L"User already exists: " + username, L"UserAccountManager");
            return { true, {} }; // Not an error, account exists
        }

        // Prepare USER_INFO_1 structure
        USER_INFO_1 userInfo;
        ZeroMemory(&userInfo, sizeof(USER_INFO_1));

        // Set username
        userInfo.usri1_name = const_cast<LPWSTR>(username.c_str());

        // Set password (or empty for no password)
        if (!password.empty()) {
            userInfo.usri1_password = const_cast<LPWSTR>(password.c_str());
        } else {
            // No password - user will set on first login
            userInfo.usri1_password = nullptr;
        }

        // Set full name (optional)
        if (!fullName.empty()) {
            userInfo.usri1_comment = const_cast<LPWSTR>(fullName.c_str());
        } else {
            userInfo.usri1_comment = const_cast<LPWSTR>(L"");
        }

        // Set privilege level (USER_PRIV_USER = standard user)
        userInfo.usri1_priv = USER_PRIV_USER;

        // Set home directory (will be auto-created by Windows)
        userInfo.usri1_home_dir = nullptr;

        // Set flags
        userInfo.usri1_flags = UF_SCRIPT | UF_NORMAL_ACCOUNT | UF_DONT_EXPIRE_PASSWD;

        // If no password, set password not required
        if (password.empty()) {
            userInfo.usri1_flags |= UF_PASSWD_NOTREQD;
        }

        // Call NetUserAdd API
        DWORD dwError = 0;
        NET_API_STATUS nStatus = NetUserAdd(
            NULL,               // local computer
            1,                  // information level
            (LPBYTE)&userInfo,  // user info
            &dwError);          // error code

        if (nStatus != NERR_Success) {
            std::wstring errorMsg;
            
            switch (nStatus) {
            case NERR_UserExists:
                OwLog::Info(L"User already exists: " + username, L"UserAccountManager");
                return { true, {} }; // Not an error
                
            case ERROR_ACCESS_DENIED:
                errorMsg = L"Access denied. Administrator privileges required.";
                break;
                
            case NERR_PasswordTooShort:
                errorMsg = L"Password does not meet minimum length requirements.";
                break;
                
            case NERR_BadUsername:
                errorMsg = L"Invalid username format.";
                break;
                
            case NERR_InvalidComputer:
                errorMsg = L"Computer name is invalid.";
                break;
                
            default:
                errorMsg = L"Failed to create user account. Error code: " + std::to_wstring(nStatus);
                break;
            }

            OwLog::Error(errorMsg, L"UserAccountManager");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, errorMsg, L"UserAccountManager") };
        }

        OwLog::Success(L"User account created successfully: " + username, L"UserAccountManager");

        // Wait for profile directory to be created by Windows
        Sleep(500);

        return { true, {} };
    }

    bool UserAccountManager::UserExists(const std::wstring& username) {
        if (username.empty()) return false;

        USER_INFO_0* pUserInfo = NULL;
        NET_API_STATUS nStatus = NetUserGetInfo(
            NULL,                               // local computer
            username.c_str(),                   // username
            0,                                  // information level
            (LPBYTE*)&pUserInfo);               // user info buffer

        if (pUserInfo != NULL) {
            NetApiBufferFree(pUserInfo);
        }

        return (nStatus == NERR_Success);
    }

    OwResult UserAccountManager::SetPassword(
        const std::wstring& username,
        const std::wstring& password)
    {
        if (username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INVALID_PARAMETER, 
                L"Username cannot be empty", 
                L"UserAccountManager") };
        }

        if (!UserExists(username)) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::PROFILE_NOT_FOUND, 
                L"User does not exist: " + username, 
                L"UserAccountManager") };
        }

        USER_INFO_1003 userInfo;
        userInfo.usri1003_password = const_cast<LPWSTR>(password.c_str());

        NET_API_STATUS nStatus = NetUserSetInfo(
            NULL,                   // local computer
            username.c_str(),       // username
            1003,                   // information level
            (LPBYTE)&userInfo,      // user info
            NULL);                  // error parameter

        if (nStatus != NERR_Success) {
            std::wstring errorMsg = L"Failed to set password. Error code: " + std::to_wstring(nStatus);
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, errorMsg, L"UserAccountManager") };
        }

        return { true, {} };
    }

    OwResult UserAccountManager::SetAccountEnabled(
        const std::wstring& username,
        bool enabled)
    {
        if (username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INVALID_PARAMETER, 
                L"Username cannot be empty", 
                L"UserAccountManager") };
        }

        if (!UserExists(username)) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::PROFILE_NOT_FOUND, 
                L"User does not exist: " + username, 
                L"UserAccountManager") };
        }

        USER_INFO_1008 userInfo;
        userInfo.usri1008_flags = enabled ? UF_SCRIPT | UF_NORMAL_ACCOUNT : UF_ACCOUNTDISABLE;

        NET_API_STATUS nStatus = NetUserSetInfo(
            NULL,                   // local computer
            username.c_str(),       // username
            1008,                   // information level
            (LPBYTE)&userInfo,      // user info
            NULL);                  // error parameter

        if (nStatus != NERR_Success) {
            std::wstring errorMsg = L"Failed to modify account status. Error code: " + std::to_wstring(nStatus);
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, errorMsg, L"UserAccountManager") };
        }

        return { true, {} };
    }

    OwResult UserAccountManager::AddToGroup(
        const std::wstring& username,
        const std::wstring& groupName)
    {
        if (username.empty() || groupName.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INVALID_PARAMETER, 
                L"Username and group name cannot be empty", 
                L"UserAccountManager") };
        }

        if (!UserExists(username)) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::PROFILE_NOT_FOUND, 
                L"User does not exist: " + username, 
                L"UserAccountManager") };
        }

        LOCALGROUP_MEMBERS_INFO_3 memberInfo;
        memberInfo.lgrmi3_domainandname = const_cast<LPWSTR>(username.c_str());

        NET_API_STATUS nStatus = NetLocalGroupAddMembers(
            NULL,                   // local computer
            groupName.c_str(),      // group name
            3,                      // information level
            (LPBYTE)&memberInfo,    // member info
            1);                     // member count

        if (nStatus != NERR_Success && nStatus != ERROR_MEMBER_IN_ALIAS) {
            std::wstring errorMsg = L"Failed to add user to group. Error code: " + std::to_wstring(nStatus);
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, errorMsg, L"UserAccountManager") };
        }

        return { true, {} };
    }

} // namespace MigrationTool

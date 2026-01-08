// ============================================================================
// UserAccountManager.cpp - Windows User Account Management Implementation
// OpenWizz Profile Migration Tool
// ============================================================================

#include "../header/UserAccountManager.hpp"
#include "../header/Logging.hpp"
#include <Lm.h>

#pragma comment(lib, "netapi32.lib")

namespace MigrationTool {

    bool UserAccountManager::UserExists(const std::wstring& username) {
        if (username.empty()) return false;

        LPUSER_INFO_0 pBuf = nullptr;
        NET_API_STATUS nStatus = NetUserGetInfo(
            nullptr,                    // local computer
            username.c_str(),          // username
            0,                         // level 0 (minimal info)
            (LPBYTE*)&pBuf
        );

        if (pBuf != nullptr) {
            NetApiBufferFree(pBuf);
        }

        return (nStatus == NERR_Success);
    }

    OwResult UserAccountManager::CreateLocalUser(
        const std::wstring& username,
        const std::wstring& password,
        const std::wstring& fullName,
        const std::wstring& description) {
        
        if (username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INVALID_PARAMETER,
                L"Username cannot be empty",
                L"UserAccountManager") };
        }

        // Check if user already exists
        if (UserExists(username)) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"User '" + username + L"' already exists",
                L"UserAccountManager") };
        }

        OwLog::Info(L"Creating local user account: " + username, L"UserAccountManager");

        // Prepare user info structure
        USER_INFO_1 ui;
        ZeroMemory(&ui, sizeof(ui));

        // Set username
        ui.usri1_name = const_cast<LPWSTR>(username.c_str());

        // Set password (empty for no password, or a temporary password)
        std::wstring tempPassword = password.empty() ? L"" : password;
        ui.usri1_password = const_cast<LPWSTR>(tempPassword.c_str());

        // Set privileges (USER_PRIV_USER = standard user)
        ui.usri1_priv = USER_PRIV_USER;

        // Set home directory (will be created automatically)
        ui.usri1_home_dir = nullptr;

        // Set comment/description
        ui.usri1_comment = const_cast<LPWSTR>(description.c_str());

        // Set flags
        ui.usri1_flags = UF_SCRIPT |                    // Enable logon script execution
                         UF_DONT_EXPIRE_PASSWD |        // Password never expires
                         UF_NORMAL_ACCOUNT;             // Normal account

        // Full name
        if (!fullName.empty()) {
            ui.usri1_comment = const_cast<LPWSTR>(fullName.c_str());
        }

        // Create the user account
        DWORD dwError = 0;
        NET_API_STATUS nStatus = NetUserAdd(
            nullptr,                    // local computer
            1,                          // information level
            (LPBYTE)&ui,               // user info
            &dwError                    // parameter error
        );

        if (nStatus == NERR_Success) {
            OwLog::Success(L"User account created: " + username, L"UserAccountManager");

            // Add user to Users group
            auto usersResult = AddToUsers(username);
            if (!usersResult.success) {
                OwLog::Warn(L"Failed to add user to Users group: " + usersResult.error.message,
                    L"UserAccountManager");
            }

            return { true, {} };
        }
        else {
            std::wstring errorMsg;
            switch (nStatus) {
            case NERR_UserExists:
                errorMsg = L"User already exists";
                break;
            case ERROR_ACCESS_DENIED:
                errorMsg = L"Access denied. Administrator privileges required";
                break;
            case NERR_PasswordTooShort:
                errorMsg = L"Password does not meet complexity requirements";
                break;
            case NERR_InvalidComputer:
                errorMsg = L"Invalid computer name";
                break;
            case ERROR_INVALID_PARAMETER:
                errorMsg = L"Invalid parameter (index: " + std::to_wstring(dwError) + L")";
                break;
            default:
                errorMsg = L"NetUserAdd failed with error: " + std::to_wstring(nStatus);
                break;
            }

            OwLog::Error(L"Failed to create user '" + username + L"': " + errorMsg,
                L"UserAccountManager");

            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                errorMsg,
                L"UserAccountManager") };
        }
    }

    OwResult UserAccountManager::AddToAdministrators(const std::wstring& username) {
        if (username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INVALID_PARAMETER,
                L"Username cannot be empty",
                L"UserAccountManager") };
        }

        LOCALGROUP_MEMBERS_INFO_3 lgmi;
        lgmi.lgrmi3_domainandname = const_cast<LPWSTR>(username.c_str());

        NET_API_STATUS nStatus = NetLocalGroupAddMembers(
            nullptr,                        // local computer
            L"Administrators",             // group name
            3,                             // level
            (LPBYTE)&lgmi,                // member info
            1                              // member count
        );

        if (nStatus == NERR_Success) {
            OwLog::Info(L"User '" + username + L"' added to Administrators group",
                L"UserAccountManager");
            return { true, {} };
        }
        else if (nStatus == ERROR_MEMBER_IN_ALIAS) {
            // Already a member - not an error
            return { true, {} };
        }
        else {
            std::wstring errorMsg = L"NetLocalGroupAddMembers failed: " + std::to_wstring(nStatus);
            OwLog::Warn(errorMsg, L"UserAccountManager");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                errorMsg,
                L"UserAccountManager") };
        }
    }

    OwResult UserAccountManager::AddToUsers(const std::wstring& username) {
        if (username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INVALID_PARAMETER,
                L"Username cannot be empty",
                L"UserAccountManager") };
        }

        LOCALGROUP_MEMBERS_INFO_3 lgmi;
        lgmi.lgrmi3_domainandname = const_cast<LPWSTR>(username.c_str());

        NET_API_STATUS nStatus = NetLocalGroupAddMembers(
            nullptr,                        // local computer
            L"Users",                      // group name
            3,                             // level
            (LPBYTE)&lgmi,                // member info
            1                              // member count
        );

        if (nStatus == NERR_Success) {
            OwLog::Info(L"User '" + username + L"' added to Users group",
                L"UserAccountManager");
            return { true, {} };
        }
        else if (nStatus == ERROR_MEMBER_IN_ALIAS) {
            // Already a member - not an error
            return { true, {} };
        }
        else {
            std::wstring errorMsg = L"NetLocalGroupAddMembers failed: " + std::to_wstring(nStatus);
            OwLog::Warn(errorMsg, L"UserAccountManager");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                errorMsg,
                L"UserAccountManager") };
        }
    }

} // namespace MigrationTool

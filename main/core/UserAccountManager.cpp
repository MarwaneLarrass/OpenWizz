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
#include "../header/OperationLogger.hpp"
#include <Windows.h>
#include <lm.h>
#include <AclAPI.h>
#include <Sddl.h>
#include <filesystem>
#include <memory>

#pragma comment(lib, "netapi32.lib")
#pragma comment(lib, "advapi32.lib")

namespace MigrationTool {

    // =========================================================================
    // Existing Methods - ENHANCED with operation logging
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
        logger->Debug(L"User '" + username + L"' exists: " + (exists ? L"Yes" : L"No") + 
            L" (NetAPI status: " + std::to_wstring(status) + L")", L"UserExists");
        
        return exists;
    }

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

        logger->Debug(L"Calling NetUserAdd...", L"CreateLocalUser");
        logger->Debug(L"  usri1_flags: 0x" + std::to_wstring(userInfo.usri1_flags), L"CreateLocalUser");

        // Create the user
        DWORD errorParam = 0;
        NET_API_STATUS status = NetUserAdd(
            nullptr,                    // Local computer
            1,                         // Info level 1
            reinterpret_cast<LPBYTE>(&userInfo),
            &errorParam
        );

        logger->Debug(L"NetUserAdd returned: status=" + std::to_wstring(status) + 
            L", errorParam=" + std::to_wstring(errorParam), L"CreateLocalUser");

        if (status != NERR_Success) {
            std::wstring errorMsg = L"Failed to create user account: " + username + L" (NetAPI error: " + 
                std::to_wstring(status) + L")";
            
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
        auto addResult = AddToUsers(username);
        if (!addResult.success) {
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

        // Get the localized name for the Administrators group using well-known SID
        BYTE adminsSidBuffer[SECURITY_MAX_SID_SIZE];
        DWORD adminsSidSize = SECURITY_MAX_SID_SIZE;
        if (!CreateWellKnownSid(WinBuiltinAdministratorsSid, nullptr, adminsSidBuffer, &adminsSidSize)) {
            DWORD err = GetLastError();
            logger->LogWinError(L"CreateWellKnownSid (Administrators)", err, L"AddToAdministrators");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to create Administrators SID: " + std::to_wstring(err),
                L"UserAccountManager") };
        }

        // Lookup the localized group name
        WCHAR groupName[256] = {0};
        DWORD groupNameSize = 256;
        WCHAR domainName[256] = {0};
        DWORD domainNameSize = 256;
        SID_NAME_USE sidType;
        
        if (!LookupAccountSidW(nullptr, adminsSidBuffer, groupName, &groupNameSize, 
                               domainName, &domainNameSize, &sidType)) {
            DWORD err = GetLastError();
            logger->LogWinError(L"LookupAccountSid (Administrators)", err, L"AddToAdministrators");
            // Fallback to English name
            wcscpy_s(groupName, L"Administrators");
            logger->Warn(L"Using fallback group name: Administrators", L"AddToAdministrators");
        }
        
        logger->Debug(L"Resolved Administrators group name: " + std::wstring(groupName), L"AddToAdministrators");

        LOCALGROUP_MEMBERS_INFO_3 member = {};
        member.lgrmi3_domainandname = const_cast<LPWSTR>(username.c_str());

        logger->Debug(L"Calling NetLocalGroupAddMembers for group: " + std::wstring(groupName), L"AddToAdministrators");
        NET_API_STATUS status = NetLocalGroupAddMembers(
            nullptr,                    // Local computer
            groupName,                 // Localized group name
            3,                         // Info level
            reinterpret_cast<LPBYTE>(&member),
            1                          // One member
        );

        logger->Debug(L"NetLocalGroupAddMembers returned: " + std::to_wstring(status), L"AddToAdministrators");

        if (status != NERR_Success && status != ERROR_MEMBER_IN_ALIAS) {
            std::wstring errorMsg = L"Failed to add user to Administrators group (NetAPI error: " + 
                std::to_wstring(status) + L")";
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
        BYTE usersSidBuffer[SECURITY_MAX_SID_SIZE];
        DWORD usersSidSize = SECURITY_MAX_SID_SIZE;
        if (!CreateWellKnownSid(WinBuiltinUsersSid, nullptr, usersSidBuffer, &usersSidSize)) {
            DWORD err = GetLastError();
            logger->LogWinError(L"CreateWellKnownSid (Users)", err, L"AddToUsers");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to create Users SID: " + std::to_wstring(err),
                L"UserAccountManager") };
        }

        // Lookup the localized group name
        WCHAR groupName[256] = {0};
        DWORD groupNameSize = 256;
        WCHAR domainName[256] = {0};
        DWORD domainNameSize = 256;
        SID_NAME_USE sidType;
        
        if (!LookupAccountSidW(nullptr, usersSidBuffer, groupName, &groupNameSize, 
                               domainName, &domainNameSize, &sidType)) {
            DWORD err = GetLastError();
            logger->LogWinError(L"LookupAccountSid (Users)", err, L"AddToUsers");
            // Fallback to English name
            wcscpy_s(groupName, L"Users");
            logger->Warn(L"Using fallback group name: Users", L"AddToUsers");
        }
        
        logger->Debug(L"Resolved Users group name: " + std::wstring(groupName), L"AddToUsers");

        LOCALGROUP_MEMBERS_INFO_3 member = {};
        member.lgrmi3_domainandname = const_cast<LPWSTR>(username.c_str());

        logger->Debug(L"Calling NetLocalGroupAddMembers for group: " + std::wstring(groupName), L"AddToUsers");
        NET_API_STATUS status = NetLocalGroupAddMembers(
            nullptr,                    // Local computer
            groupName,                 // Localized group name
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

    // =========================================================================
    // NEW: SID Management Functions
    // =========================================================================

    UserSidInfo UserAccountManager::GetUserSid(const std::wstring& username) {
        UserSidInfo result;
        result.valid = false;

        if (username.empty()) {
            OwLog::Error(L"GetUserSid: Username is empty", L"UserAccountManager");
            return result;
        }

        // Buffer sizes
        DWORD sidSize = 0;
        DWORD domainSize = 0;
        SID_NAME_USE sidType;

        // First call to get required buffer sizes
        LookupAccountNameW(
            nullptr,              // Local computer
            username.c_str(),
            nullptr,              // SID buffer (null to get size)
            &sidSize,
            nullptr,              // Domain buffer (null to get size)
            &domainSize,
            &sidType
        );

        if (sidSize == 0) {
            DWORD err = GetLastError();
            OwLog::Error(L"GetUserSid: LookupAccountName failed for '" + username + 
                L"' (error: " + std::to_wstring(err) + L")", L"UserAccountManager");
            return result;
        }

        // Allocate buffers
        result.sidBinary.resize(sidSize);
        std::vector<wchar_t> domainBuffer(domainSize);

        // Second call to get actual data
        if (!LookupAccountNameW(
            nullptr,
            username.c_str(),
            result.sidBinary.data(),
            &sidSize,
            domainBuffer.data(),
            &domainSize,
            &sidType))
        {
            DWORD err = GetLastError();
            OwLog::Error(L"GetUserSid: Failed to get SID for '" + username + 
                L"' (error: " + std::to_wstring(err) + L")", L"UserAccountManager");
            return result;
        }

        result.domainName = domainBuffer.data();
        result.sidType = sidType;

        // Convert SID to string
        LPWSTR sidString = nullptr;
        if (ConvertSidToStringSidW(reinterpret_cast<PSID>(result.sidBinary.data()), &sidString)) {
            result.sidString = sidString;
            LocalFree(sidString);
        }

        result.valid = true;
        OwLog::Debug(L"GetUserSid: Found SID for '" + username + L"': " + result.sidString, 
            L"UserAccountManager");
        
        return result;
    }

    std::wstring UserAccountManager::SidToString(PSID sid) {
        if (!sid || !IsValidSid(sid)) {
            return L"";
        }

        LPWSTR sidString = nullptr;
        if (ConvertSidToStringSidW(sid, &sidString)) {
            std::wstring result = sidString;
            LocalFree(sidString);
            return result;
        }
        return L"";
    }

    std::vector<BYTE> UserAccountManager::StringToSid(const std::wstring& sidString) {
        std::vector<BYTE> result;
        
        if (sidString.empty()) return result;

        PSID sid = nullptr;
        if (ConvertStringSidToSidW(sidString.c_str(), &sid)) {
            DWORD sidLength = GetLengthSid(sid);
            result.resize(sidLength);
            CopySid(sidLength, result.data(), sid);
            LocalFree(sid);
        }
        
        return result;
    }

    // =========================================================================
    // NEW: Privilege Management (Internal Helpers)
    // =========================================================================

    bool UserAccountManager::EnableTakeOwnershipPrivilege() {
        HANDLE hToken;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
            return false;
        }

        TOKEN_PRIVILEGES tp;
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

        if (!LookupPrivilegeValueW(nullptr, SE_TAKE_OWNERSHIP_NAME, &tp.Privileges[0].Luid)) {
            CloseHandle(hToken);
            return false;
        }

        bool success = AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), nullptr, nullptr) != 0
            && GetLastError() != ERROR_NOT_ALL_ASSIGNED;

        CloseHandle(hToken);
        return success;
    }

    bool UserAccountManager::EnableRestorePrivilege() {
        HANDLE hToken;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
            return false;
        }

        TOKEN_PRIVILEGES tp;
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

        if (!LookupPrivilegeValueW(nullptr, SE_RESTORE_NAME, &tp.Privileges[0].Luid)) {
            CloseHandle(hToken);
            return false;
        }

        bool success = AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), nullptr, nullptr) != 0
            && GetLastError() != ERROR_NOT_ALL_ASSIGNED;

        CloseHandle(hToken);
        return success;
    }

    bool UserAccountManager::EnableSecurityPrivilege() {
        HANDLE hToken;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
            return false;
        }

        TOKEN_PRIVILEGES tp;
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

        if (!LookupPrivilegeValueW(nullptr, SE_SECURITY_NAME, &tp.Privileges[0].Luid)) {
            CloseHandle(hToken);
            return false;
        }

        bool success = AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), nullptr, nullptr) != 0
            && GetLastError() != ERROR_NOT_ALL_ASSIGNED;

        CloseHandle(hToken);
        return success;
    }

    // =========================================================================
    // NEW: ACL and Ownership Management
    // =========================================================================

    DWORD UserAccountManager::ApplyAclToPath(
        const std::wstring& path,
        PSID userSid,
        DWORD accessMask,
        bool inherit)
    {
        if (path.empty() || !userSid) {
            return ERROR_INVALID_PARAMETER;
        }

        // Create explicit access entry
        EXPLICIT_ACCESS_W ea = {};
        ea.grfAccessPermissions = accessMask;
        ea.grfAccessMode = SET_ACCESS;  // Replace existing ACE for this SID
        ea.grfInheritance = inherit ? (CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE) : NO_INHERITANCE;
        ea.Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea.Trustee.TrusteeType = TRUSTEE_IS_USER;
        ea.Trustee.ptstrName = reinterpret_cast<LPWSTR>(userSid);

        // Get current DACL
        PACL pOldDacl = nullptr;
        PSECURITY_DESCRIPTOR pSD = nullptr;
        
        DWORD result = GetNamedSecurityInfoW(
            path.c_str(),
            SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION,
            nullptr,
            nullptr,
            &pOldDacl,
            nullptr,
            &pSD
        );

        if (result != ERROR_SUCCESS) {
            return result;
        }

        // Create new DACL with the new ACE
        PACL pNewDacl = nullptr;
        result = SetEntriesInAclW(1, &ea, pOldDacl, &pNewDacl);

        if (pSD) LocalFree(pSD);

        if (result != ERROR_SUCCESS) {
            return result;
        }

        // Apply new DACL
        result = SetNamedSecurityInfoW(
            const_cast<LPWSTR>(path.c_str()),
            SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION,
            nullptr,
            nullptr,
            pNewDacl,
            nullptr
        );

        LocalFree(pNewDacl);
        return result;
    }

    OwResult UserAccountManager::TakeOwnership(
        const std::wstring& path,
        const std::wstring& username,
        bool recursive)
    {
        if (path.empty() || username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Path and username are required",
                L"UserAccountManager") };
        }

        // Enable required privileges
        if (!EnableTakeOwnershipPrivilege()) {
            OwLog::Warn(L"Could not enable SE_TAKE_OWNERSHIP_NAME privilege", L"UserAccountManager");
        }
        if (!EnableRestorePrivilege()) {
            OwLog::Warn(L"Could not enable SE_RESTORE_NAME privilege", L"UserAccountManager");
        }

        // Get user SID
        UserSidInfo sidInfo = GetUserSid(username);
        if (!sidInfo.valid) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to get SID for user: " + username,
                L"UserAccountManager") };
        }

        PSID userSid = reinterpret_cast<PSID>(sidInfo.sidBinary.data());

        // Take ownership of the root path
        DWORD result = SetNamedSecurityInfoW(
            const_cast<LPWSTR>(path.c_str()),
            SE_FILE_OBJECT,
            OWNER_SECURITY_INFORMATION,
            userSid,
            nullptr,
            nullptr,
            nullptr
        );

        if (result != ERROR_SUCCESS) {
            std::wstring errorMsg = L"Failed to take ownership of '" + path + 
                L"' (error: " + std::to_wstring(result) + L")";
            OwLog::Error(errorMsg, L"UserAccountManager");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                errorMsg,
                L"UserAccountManager") };
        }

        OwLog::Debug(L"Took ownership of: " + path, L"UserAccountManager");

        // Recursively take ownership of all contents
        if (recursive && std::filesystem::is_directory(path)) {
            try {
                for (const auto& entry : std::filesystem::recursive_directory_iterator(
                    path, std::filesystem::directory_options::skip_permission_denied))
                {
                    std::wstring entryPath = entry.path().wstring();
                    
                    DWORD entryResult = SetNamedSecurityInfoW(
                        const_cast<LPWSTR>(entryPath.c_str()),
                        SE_FILE_OBJECT,
                        OWNER_SECURITY_INFORMATION,
                        userSid,
                        nullptr,
                        nullptr,
                        nullptr
                    );

                    if (entryResult != ERROR_SUCCESS) {
                        OwLog::Warn(L"Failed to take ownership of: " + entryPath, L"UserAccountManager");
                    }
                }
            }
            catch (const std::filesystem::filesystem_error& e) {
                OwLog::Warn(L"Filesystem error during ownership change: " + 
                    std::wstring(e.what(), e.what() + strlen(e.what())), L"UserAccountManager");
            }
        }

        OwLog::Success(L"Ownership taken for: " + path, L"UserAccountManager");
        return { true, {} };
    }

    OwResult UserAccountManager::SetFullControlForUser(
        const std::wstring& path,
        const std::wstring& username,
        bool inherit)
    {
        if (path.empty() || username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Path and username are required",
                L"UserAccountManager") };
        }

        // Enable required privileges
        EnableSecurityPrivilege();
        EnableRestorePrivilege();

        // Get user SID
        UserSidInfo sidInfo = GetUserSid(username);
        if (!sidInfo.valid) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to get SID for user: " + username,
                L"UserAccountManager") };
        }

        PSID userSid = reinterpret_cast<PSID>(sidInfo.sidBinary.data());

        // Apply Full Control to the root path
        DWORD result = ApplyAclToPath(path, userSid, GENERIC_ALL, inherit);

        if (result != ERROR_SUCCESS) {
            std::wstring errorMsg = L"Failed to set ACL on '" + path + 
                L"' (error: " + std::to_wstring(result) + L")";
            OwLog::Error(errorMsg, L"UserAccountManager");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                errorMsg,
                L"UserAccountManager") };
        }

        OwLog::Success(L"Set Full Control for '" + username + L"' on: " + path, L"UserAccountManager");
        return { true, {} };
    }

    OwResult UserAccountManager::ApplyProfileFolderPermissions(
        const std::wstring& profilePath,
        const std::wstring& username)
    {
        if (profilePath.empty() || username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Profile path and username are required",
                L"UserAccountManager") };
        }

        // Enable privileges
        EnableSecurityPrivilege();
        EnableRestorePrivilege();
        EnableTakeOwnershipPrivilege();

        // Get user SID
        UserSidInfo userSid = GetUserSid(username);
        if (!userSid.valid) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to get SID for user: " + username,
                L"UserAccountManager") };
        }

        // Get well-known SIDs for SYSTEM and Administrators
        BYTE systemSidBuffer[SECURITY_MAX_SID_SIZE];
        DWORD systemSidSize = SECURITY_MAX_SID_SIZE;
        CreateWellKnownSid(WinLocalSystemSid, nullptr, systemSidBuffer, &systemSidSize);

        BYTE adminsSidBuffer[SECURITY_MAX_SID_SIZE];
        DWORD adminsSidSize = SECURITY_MAX_SID_SIZE;
        CreateWellKnownSid(WinBuiltinAdministratorsSid, nullptr, adminsSidBuffer, &adminsSidSize);

        // Create ACL with 3 ACEs: User (Full), SYSTEM (Full), Administrators (Full)
        EXPLICIT_ACCESS_W ea[3] = {};

        // User - Full Control
        ea[0].grfAccessPermissions = GENERIC_ALL;
        ea[0].grfAccessMode = SET_ACCESS;
        ea[0].grfInheritance = CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE;
        ea[0].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea[0].Trustee.TrusteeType = TRUSTEE_IS_USER;
        ea[0].Trustee.ptstrName = reinterpret_cast<LPWSTR>(userSid.sidBinary.data());

        // SYSTEM - Full Control
        ea[1].grfAccessPermissions = GENERIC_ALL;
        ea[1].grfAccessMode = SET_ACCESS;
        ea[1].grfInheritance = CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE;
        ea[1].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea[1].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        ea[1].Trustee.ptstrName = reinterpret_cast<LPWSTR>(systemSidBuffer);

        // Administrators - Full Control
        ea[2].grfAccessPermissions = GENERIC_ALL;
        ea[2].grfAccessMode = SET_ACCESS;
        ea[2].grfInheritance = CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE;
        ea[2].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea[2].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        ea[2].Trustee.ptstrName = reinterpret_cast<LPWSTR>(adminsSidBuffer);

        // Create new ACL
        PACL pNewDacl = nullptr;
        DWORD result = SetEntriesInAclW(3, ea, nullptr, &pNewDacl);

        if (result != ERROR_SUCCESS) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to create ACL (error: " + std::to_wstring(result) + L")",
                L"UserAccountManager") };
        }

        // Apply to root folder with inheritance
        result = SetNamedSecurityInfoW(
            const_cast<LPWSTR>(profilePath.c_str()),
            SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
            nullptr,
            nullptr,
            pNewDacl,
            nullptr
        );

        if (result != ERROR_SUCCESS) {
            LocalFree(pNewDacl);
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to apply ACL to profile folder (error: " + std::to_wstring(result) + L")",
                L"UserAccountManager") };
        }

        LocalFree(pNewDacl);

        OwLog::Success(L"Applied profile folder permissions for: " + username, L"UserAccountManager");
        return { true, {} };
    }

    // =========================================================================
    // NEW: Complete Profile Import Finalization
    // =========================================================================

    OwResult UserAccountManager::FinalizeProfileImport(
        const std::wstring& username,
        const std::wstring& profilePath,
        const ProfileImportOptions& options)
    {
        auto* logger = OpLogger::Import();
        OperationScope scope(logger, L"FinalizeProfileImport", L"UserAccountManager");
        
        logger->Info(L"=== FINALIZING PROFILE IMPORT ===", L"FinalizeProfileImport");
        logger->Info(L"Username: " + username, L"FinalizeProfileImport");
        logger->Info(L"Profile path: " + profilePath, L"FinalizeProfileImport");
        logger->Info(L"Options:", L"FinalizeProfileImport");
        logger->Debug(L"  takeOwnership: " + std::wstring(options.takeOwnership ? L"true" : L"false"), L"FinalizeProfileImport");
        logger->Debug(L"  setFullControl: " + std::wstring(options.setFullControl ? L"true" : L"false"), L"FinalizeProfileImport");
        logger->Debug(L"  makeAdministrator: " + std::wstring(options.makeAdministrator ? L"true" : L"false"), L"FinalizeProfileImport");
        
        OwLog::Info(L"Finalizing profile import for: " + username, L"UserAccountManager");

        // Step 1: Create user account if needed
        logger->Info(L"Step 1: Checking/creating user account...", L"FinalizeProfileImport");
        if (!UserExists(username)) {
            logger->Info(L"Creating user account: " + username, L"FinalizeProfileImport");
            OwLog::Info(L"Creating user account: " + username, L"UserAccountManager");
            auto createResult = CreateLocalUser(username, L"", L"", 
                L"User account created by OpenWizz profile import");
            
            if (!createResult.success) {
                logger->Error(L"FAILED to create user account!", L"FinalizeProfileImport");
                return createResult;
            }
            logger->Success(L"User account created", L"FinalizeProfileImport");
        } else {
            logger->Info(L"User account already exists", L"FinalizeProfileImport");
        }

        // Step 2: Get user SID (needed for ACL operations)
        logger->Info(L"Step 2: Getting user SID...", L"FinalizeProfileImport");
        UserSidInfo sidInfo = GetUserSid(username);
        if (!sidInfo.valid) {
            logger->Error(L"FAILED to get SID for user: " + username, L"FinalizeProfileImport");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to get SID for newly created user: " + username,
                L"UserAccountManager") };
        }

        logger->Success(L"User SID: " + sidInfo.sidString, L"FinalizeProfileImport");
        OwLog::Debug(L"User SID: " + sidInfo.sidString, L"UserAccountManager");

        // Step 3: Take ownership of the imported profile folder
        if (options.takeOwnership) {
            logger->Info(L"Step 3: Taking ownership of profile folder...", L"FinalizeProfileImport");
            OwLog::Info(L"Taking ownership of profile folder...", L"UserAccountManager");
            auto ownershipResult = TakeOwnership(profilePath, username, true);
            if (!ownershipResult.success) {
                logger->Warn(L"Ownership change had issues: " + ownershipResult.error.message, L"FinalizeProfileImport");
                OwLog::Warn(L"Ownership change had issues: " + ownershipResult.error.message, 
                    L"UserAccountManager");
                // Continue anyway - might still work
            } else {
                logger->Success(L"Ownership taken successfully", L"FinalizeProfileImport");
            }
        } else {
            logger->Info(L"Step 3: Skipped (takeOwnership=false)", L"FinalizeProfileImport");
        }

        // Step 4: Apply standard profile permissions
        if (options.setFullControl) {
            logger->Info(L"Step 4: Applying profile folder permissions...", L"FinalizeProfileImport");
            OwLog::Info(L"Applying profile folder permissions...", L"UserAccountManager");
            auto aclResult = ApplyProfileFolderPermissions(profilePath, username);
            if (!aclResult.success) {
                logger->Error(L"FAILED to set profile permissions: " + aclResult.error.message, L"FinalizeProfileImport");
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::GENERIC_FAILURE,
                    L"Failed to set profile permissions: " + aclResult.error.message,
                    L"UserAccountManager") };
            }
            logger->Success(L"Profile permissions applied", L"FinalizeProfileImport");
        } else {
            logger->Info(L"Step 4: Skipped (setFullControl=false)", L"FinalizeProfileImport");
        }

        // Step 5: Add user to appropriate groups
        logger->Info(L"Step 5: Adding user to groups...", L"FinalizeProfileImport");
        AddToUsers(username);  // Always add to Users group

        if (options.makeAdministrator) {
            logger->Info(L"Adding user to Administrators group...", L"FinalizeProfileImport");
            OwLog::Info(L"Adding user to Administrators group...", L"UserAccountManager");
            auto adminResult = AddToAdministrators(username);
            if (!adminResult.success) {
                logger->Warn(L"Failed to add to Administrators: " + adminResult.error.message, L"FinalizeProfileImport");
                OwLog::Warn(L"Failed to add to Administrators: " + adminResult.error.message, 
                    L"UserAccountManager");
            } else {
                logger->Success(L"User added to Administrators group", L"FinalizeProfileImport");
            }
        }

        // Step 6: Verify access (optional check)
        logger->Info(L"Step 6: Verifying profile access...", L"FinalizeProfileImport");
        if (!VerifyProfileAccess(username, profilePath)) {
            logger->Warn(L"Profile access verification returned warnings", L"FinalizeProfileImport");
            OwLog::Warn(L"Profile access verification returned warnings", L"UserAccountManager");
        } else {
            logger->Success(L"Profile access verified", L"FinalizeProfileImport");
        }

        logger->Success(L"=== PROFILE IMPORT FINALIZED ===", L"FinalizeProfileImport");
        OwLog::Success(L"Profile import finalized for: " + username, L"UserAccountManager");
        
        scope.SetSuccess(true);
        scope.AddDetail(L"SID=" + sidInfo.sidString);
        return { true, {} };
    }

    bool UserAccountManager::VerifyProfileAccess(
        const std::wstring& username,
        const std::wstring& profilePath)
    {
        if (username.empty() || profilePath.empty()) {
            return false;
        }

        // Get user SID
        UserSidInfo sidInfo = GetUserSid(username);
        if (!sidInfo.valid) {
            OwLog::Warn(L"VerifyProfileAccess: Could not get SID for " + username, L"UserAccountManager");
            return false;
        }

        // Check if path exists
        if (!std::filesystem::exists(profilePath)) {
            OwLog::Warn(L"VerifyProfileAccess: Profile path does not exist: " + profilePath, 
                L"UserAccountManager");
            return false;
        }

        // Get the DACL and check if user has access
        PACL pDacl = nullptr;
        PSECURITY_DESCRIPTOR pSD = nullptr;

        DWORD result = GetNamedSecurityInfoW(
            profilePath.c_str(),
            SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION,
            nullptr,
            nullptr,
            &pDacl,
            nullptr,
            &pSD
        );

        if (result != ERROR_SUCCESS) {
            OwLog::Warn(L"VerifyProfileAccess: Could not read security info (error: " + 
                std::to_wstring(result) + L")", L"UserAccountManager");
            return false;
        }

        // Simple check: ensure DACL exists and is not empty
        ACL_SIZE_INFORMATION aclInfo;
        if (!GetAclInformation(pDacl, &aclInfo, sizeof(aclInfo), AclSizeInformation)) {
            LocalFree(pSD);
            return false;
        }

        bool hasUserAccess = false;
        PSID userSid = reinterpret_cast<PSID>(sidInfo.sidBinary.data());

        // Check each ACE for the user SID
        for (DWORD i = 0; i < aclInfo.AceCount; i++) {
            LPVOID pAce;
            if (GetAce(pDacl, i, &pAce)) {
                ACE_HEADER* aceHeader = reinterpret_cast<ACE_HEADER*>(pAce);
                
                if (aceHeader->AceType == ACCESS_ALLOWED_ACE_TYPE) {
                    ACCESS_ALLOWED_ACE* allowedAce = reinterpret_cast<ACCESS_ALLOWED_ACE*>(pAce);
                    PSID aceSid = &allowedAce->SidStart;
                    
                    if (EqualSid(aceSid, userSid)) {
                        hasUserAccess = true;
                        break;
                    }
                }
            }
        }

        LocalFree(pSD);

        if (hasUserAccess) {
            OwLog::Debug(L"VerifyProfileAccess: User has access to profile folder", L"UserAccountManager");
        } else {
            OwLog::Warn(L"VerifyProfileAccess: User may not have proper access", L"UserAccountManager");
        }

        return hasUserAccess;
    }

} // namespace MigrationTool

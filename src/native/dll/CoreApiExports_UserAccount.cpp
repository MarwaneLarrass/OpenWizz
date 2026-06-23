// ============================================================================
// Copyright (C) 2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY, without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

#include "pch.h"
#include "CoreApiExports_Internal.hpp"
#include "../include/UserAccountManager.hpp"
#include <LM.h>

#pragma comment(lib, "Netapi32.lib")

using namespace MigrationTool;

extern "C" {

// =========================================================================
// User Account Data Structures
// =========================================================================

#pragma pack(push, 4)
struct ExportedUserInfo {
    wchar_t username[256];
    wchar_t fullName[256];
    wchar_t description[512];
    int32_t isAdmin;
    int32_t isDisabled;
};

struct ExportedCreateUserOptions {
    wchar_t username[256];
    wchar_t password[256];
    wchar_t fullName[256];
    wchar_t description[512];
    int32_t makeAdministrator;
};
#pragma pack(pop)

// =========================================================================
// Helper Functions (SonarQube S3776 - Reduce Cognitive Complexity)
// =========================================================================

namespace {
    /// <summary>
    /// Check if user is administrator (extracted helper)
    /// </summary>
    [[nodiscard]] bool IsUserAdministrator(const wchar_t* username) noexcept {
        if (!username || username[0] == L'\0') return false;
        
        LPGROUP_USERS_INFO_0 pGroupBuf = nullptr;
        DWORD dwGroupEntriesRead = 0;
        DWORD dwGroupTotalEntries = 0;
        
        const NET_API_STATUS status = NetUserGetLocalGroups(
            nullptr, username, 0, LG_INCLUDE_INDIRECT,
            reinterpret_cast<LPBYTE*>(&pGroupBuf), MAX_PREFERRED_LENGTH,
            &dwGroupEntriesRead, &dwGroupTotalEntries);
        
        if (status != NERR_Success) return false;
        
        bool isAdmin = false;
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): Windows API buffer
        const auto* pGroupTmp = reinterpret_cast<LPLOCALGROUP_USERS_INFO_0>(pGroupBuf);
        for (DWORD j = 0; j < dwGroupEntriesRead; j++) {
            // S1066: Merged if statements
            if (pGroupTmp && pGroupTmp->lgrui0_name &&
                _wcsicmp(pGroupTmp->lgrui0_name, L"Administrators") == 0) {
                isAdmin = true;
                break;
            }
            pGroupTmp++;
        }
        
        if (pGroupBuf) NetApiBufferFree(pGroupBuf);
        return isAdmin;
    }

    void InitUserResult(ExportedResult* result) {
        if (!result) {
            return;
        }
        memset(result, 0, sizeof(ExportedResult));
    }

    void SetUserResultFailure(
        ExportedResult* result,
        OwErrorCode errorCode,
        const wchar_t* message,
        const wchar_t* context,
        DWORD win32Code = ERROR_GEN_FAILURE)
    {
        if (!result) {
            if (message) {
                SetCoreApiInteropLastError(static_cast<int32_t>(win32Code), message);
            }
            else {
                SetCoreApiInteropLastError(static_cast<int32_t>(win32Code), L"Operation failed");
            }
            return;
        }

        result->success = 0;
        result->error.code = static_cast<int32_t>(errorCode);
        if (message) {
            wcsncpy_s(result->error.message, _countof(result->error.message), message, _TRUNCATE);
        }
        if (context) {
            wcsncpy_s(result->error.context, _countof(result->error.context), context, _TRUNCATE);
        }

        SetCoreApiInteropLastError(
            static_cast<int32_t>(win32Code),
            result->error.message[0] != L'\0' ? result->error.message : L"Operation failed");
    }

    void SetUserResultSuccess(ExportedResult* result) {
        if (!result) {
            return;
        }

        result->success = 1;
        ClearCoreApiInteropLastError();
    }

    void SetUserUnhandledException(
        ExportedResult* result,
        const wchar_t* context,
        const std::exception* ex = nullptr)
    {
        if (!result) {
            SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, L"Unhandled exception");
            return;
        }

        result->success = 0;
        result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
        if (context) {
            wcsncpy_s(result->error.context, _countof(result->error.context), context, _TRUNCATE);
        }

        if (ex) {
            const std::wstring msg = L"Exception: " + SecureCharToWString(ex->what());
            wcsncpy_s(result->error.message, _countof(result->error.message), msg.c_str(), _TRUNCATE);
        }
        else {
            wcscpy_s(result->error.message, _countof(result->error.message), L"Unhandled exception");
        }

        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, result->error.message);
    }
    
    /// <summary>
    /// Fill user info structure (extracted helper)
    /// </summary>
    void FillUserInfo(ExportedUserInfo& userInfo, const USER_INFO_1* pUserInfo) noexcept {
        if (!pUserInfo) return;
        
        if (pUserInfo->usri1_name) {
            wcsncpy_s(userInfo.username, _countof(userInfo.username),
                     pUserInfo->usri1_name, _TRUNCATE);
        }
        
        if (pUserInfo->usri1_comment) {
            wcsncpy_s(userInfo.description, _countof(userInfo.description),
                     pUserInfo->usri1_comment, _TRUNCATE);
        }
        
        userInfo.isDisabled = (pUserInfo->usri1_flags & UF_ACCOUNTDISABLE) ? 1 : 0;
        userInfo.isAdmin = IsUserAdministrator(pUserInfo->usri1_name) ? 1 : 0;
    }
    
    /// <summary>
    /// Create essential profile directories (extracted helper)
    /// </summary>
    [[nodiscard]] bool CreateProfileDirectories(const wchar_t* usersPath) noexcept {
        constexpr const wchar_t* subDirs[] = {
            L"\\AppData",
            L"\\AppData\\Local",
            L"\\AppData\\LocalLow",
            L"\\AppData\\Roaming",
            L"\\Desktop",
            L"\\Documents",
            L"\\Downloads",
            L"\\Pictures",
            L"\\Music",
            L"\\Videos"
        };
        
        wchar_t subPath[MAX_PATH] = {0};
        for (const auto& subDir : subDirs) {
            wcscpy_s(subPath, usersPath);
            wcscat_s(subPath, subDir);
            subPath[MAX_PATH - 1] = L'\0';  // Ensure null-termination
            
            if (!CreateDirectoryW(subPath, nullptr)) {
                const DWORD err = GetLastError();
                if (err != ERROR_ALREADY_EXISTS) {
                    // Non-fatal, continue
                }
            }
        }
        return true;
    }
}

// =========================================================================
// User Account Operations
// =========================================================================

/// <summary>
/// Check if a local user account exists
/// </summary>
__declspec(dllexport) int32_t __stdcall UserAccount_Exists(const wchar_t* username) {
    if (!username || wcslen(username) == 0) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"UserAccount_Exists: username cannot be empty");
        return 0;
    }
    
    try {
        const int32_t exists = UserAccountManager::UserExists(username) ? 1 : 0;
        ClearCoreApiInteropLastError();
        return exists;
    }
    catch (const std::exception& ex) {
        const std::wstring msg = L"UserAccount_Exists exception: " + SecureCharToWString(ex.what());
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, msg.c_str());
        return 0;
    }
    catch (...) {
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, L"UserAccount_Exists: unhandled exception");
        return 0;
    }
}

/// <summary>
/// Create a new local user account
/// 
/// NOTE ON DOMAIN ACCOUNTS:
/// This function creates LOCAL accounts only. Domain accounts cannot be created
/// through this API (they must be created in Active Directory by domain admins).
/// 
/// For importing profiles from domain accounts to local accounts:
/// 1. Create a new local account with this function
/// 2. Import/copy the profile files from the domain account's profile folder
/// 3. Fix ACLs using RepairProfileACLs_Nuclear_Simple
/// 
/// PASSWORD BEHAVIOR:
/// - The password provided here is set on the newly created local account
/// - This does NOT affect or migrate the domain account's password
/// - If importing from a domain account, the user will log in with the NEW password
/// </summary>
__declspec(dllexport) int32_t __stdcall UserAccount_Create(
    const ExportedCreateUserOptions* options,
    ExportedResult* result)
{
    if (!options || !result) {
        SetUserResultFailure(result, OwErrorCode::INVALID_PARAMETER,
            L"UserAccount_Create: options and result are required", L"UserAccount_Create", ERROR_INVALID_PARAMETER);
        return 0;
    }
    
    InitUserResult(result);
    
    try {
        const std::wstring username = options->username;
        const std::wstring password = options->password;
        const std::wstring fullName = options->fullName;
        std::wstring description = options->description;
        
        if (username.empty()) {
            SetUserResultFailure(result, OwErrorCode::INVALID_PARAMETER,
                L"Username cannot be empty", L"UserAccount_Create", ERROR_INVALID_PARAMETER);
            return 0;
        }
        
        // Validate username format - reject domain format (DOMAIN\User)
        if (username.find(L'\\') != std::wstring::npos) {
            SetUserResultFailure(result, OwErrorCode::INVALID_PARAMETER,
                L"Cannot create domain accounts. Use local username only (without DOMAIN\\ prefix).",
                L"UserAccount_Create", ERROR_INVALID_PARAMETER);
            return 0;
        }
        
        // Default description
        if (description.empty()) {
            description = L"Account created by OpenWizz";
        }
        
        // Create user account
        auto createResult = UserAccountManager::CreateLocalUser(
            username, password, fullName, description);
        
        if (!createResult.success) {
            SetUserResultFailure(result,
                createResult.error.code,
                createResult.error.message.c_str(),
                L"UserAccount_Create",
                ERROR_GEN_FAILURE);
            return 0;
        }
        
        // Add to Administrators if requested - with retry loop to handle SAM race condition
        if (options->makeAdministrator != 0) {
            const int MAX_RETRIES = 5;
            const int RETRY_DELAY_MS = 500;
            bool adminAddSuccess = false;
            std::wstring lastErrorMsg;
            
            for (int attempt = 1; attempt <= MAX_RETRIES; attempt++) {
                auto adminResult = UserAccountManager::AddToAdministrators(username);
                if (adminResult.success) {
                    adminAddSuccess = true;
                    break;
                }
                
                // Store the error message from the last attempt
                lastErrorMsg = adminResult.error.message;
                
                // If this isn't the last attempt, wait before retrying
                if (attempt < MAX_RETRIES) {
                    Sleep(RETRY_DELAY_MS);
                }
            }
            
            if (!adminAddSuccess) {
                // Account created but admin add failed after all retries
                result->success = 1;
                wchar_t warningMsg[512];
                _snwprintf_s(warningMsg, _countof(warningMsg), _TRUNCATE,
                            L"Account created but failed to add to Administrators after %d attempts: %s", 
                            MAX_RETRIES, lastErrorMsg.c_str());
                wcsncpy_s(result->error.message, _countof(result->error.message),
                         warningMsg, _TRUNCATE);
                wcscpy_s(result->error.context, L"UserAccount_Create");
                SetCoreApiInteropLastError(ERROR_RETRY, result->error.message);
                return 1;
            }
        }
        
        SetUserResultSuccess(result);
        return 1;
    }
    catch (const std::exception& ex) {
        SetUserUnhandledException(result, L"UserAccount_Create", &ex);
        return 0;
    }
    catch (...) {
        SetUserUnhandledException(result, L"UserAccount_Create");
        return 0;
    }
}

/// <summary>
/// Get count of local user accounts
/// </summary>
__declspec(dllexport) int32_t __stdcall UserAccount_GetCount() {
    try {
        LPUSER_INFO_0 pBuf = nullptr;
        DWORD dwEntriesRead = 0;
        DWORD dwTotalEntries = 0;
        
        const NET_API_STATUS nStatus = NetUserEnum(
            nullptr, 0, FILTER_NORMAL_ACCOUNT,
            reinterpret_cast<LPBYTE*>(&pBuf), MAX_PREFERRED_LENGTH,
            &dwEntriesRead, &dwTotalEntries, nullptr);
        
        if (pBuf != nullptr) {
            NetApiBufferFree(pBuf);
        }
        
        if (nStatus == NERR_Success || nStatus == ERROR_MORE_DATA) {
            ClearCoreApiInteropLastError();
            return static_cast<int32_t>(dwTotalEntries);
        }
        
        SetCoreApiInteropLastError(static_cast<int32_t>(nStatus), L"UserAccount_GetCount: NetUserEnum failed");
        return 0;
    }
    catch (const std::exception& ex) {
        const std::wstring msg = L"UserAccount_GetCount exception: " + SecureCharToWString(ex.what());
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, msg.c_str());
        return 0;
    }
    catch (...) {
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, L"UserAccount_GetCount: unhandled exception");
        return 0;
    }
}

/// <summary>
/// Get list of local user accounts
/// 
/// IMPORTANT LIMITATION:
/// This function uses NetUserEnum with FILTER_NORMAL_ACCOUNT, which ONLY returns
/// LOCAL SAM accounts. Domain accounts are NOT included in this enumeration.
/// 
/// WORKAROUND FOR DOMAIN ACCOUNTS:
/// For profile migration/import operations involving domain accounts:
/// 1. Use CoreApi_GetInstalledProfiles() instead - it scans the registry ProfileList
///    which includes both local AND domain accounts (including cached domain credentials)
/// 2. OR allow manual entry of username in DOMAIN\User format
/// 3. Domain accounts can be imported even if not returned by this function
/// 
/// TECHNICAL REASON:
/// NetUserEnum queries the local SAM database only. Domain user enumeration requires:
/// - NetQueryDisplayInformation (requires DC connectivity)
/// - Or scanning HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList
/// </summary>
__declspec(dllexport) int32_t __stdcall UserAccount_GetList(
    ExportedUserInfo* users,
    int32_t maxCount,
    int32_t* actualCount)
{
    if (!users || maxCount <= 0 || !actualCount) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"UserAccount_GetList: invalid arguments");
        return 0;
    }
    
    *actualCount = 0;
    memset(users, 0, sizeof(ExportedUserInfo) * maxCount);
    
    try {
        LPUSER_INFO_1 pBuf = nullptr;
        DWORD dwEntriesRead = 0;
        DWORD dwTotalEntries = 0;
        
        const NET_API_STATUS nStatus = NetUserEnum(
            nullptr, 1, FILTER_NORMAL_ACCOUNT,
            reinterpret_cast<LPBYTE*>(&pBuf), MAX_PREFERRED_LENGTH,
            &dwEntriesRead, &dwTotalEntries, nullptr);
        
        if (nStatus != NERR_Success && nStatus != ERROR_MORE_DATA) {
            if (pBuf) NetApiBufferFree(pBuf);
            SetCoreApiInteropLastError(static_cast<int32_t>(nStatus), L"UserAccount_GetList: NetUserEnum failed");
            return 0;
        }
        
        int32_t count = 0;
        auto* pTmpBuf = pBuf;
        for (DWORD i = 0; i < dwEntriesRead && count < maxCount; i++) {
            if (pTmpBuf && count < maxCount) {
                FillUserInfo(users[count], pTmpBuf);
                count++;
                pTmpBuf++;
            }
        }
        
        *actualCount = count;
        if (pBuf) NetApiBufferFree(pBuf);
        
        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        const std::wstring msg = L"UserAccount_GetList exception: " + SecureCharToWString(ex.what());
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, msg.c_str());
        return 0;
    }
    catch (...) {
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, L"UserAccount_GetList: unhandled exception");
        return 0;
    }
}

/// <summary>
/// Add user to Administrators group
/// </summary>
__declspec(dllexport) int32_t __stdcall UserAccount_AddToAdministrators(
    const wchar_t* username,
    ExportedResult* result)
{
    if (!username || !result) {
        SetUserResultFailure(result, OwErrorCode::INVALID_PARAMETER,
            L"UserAccount_AddToAdministrators: username and result are required",
            L"UserAccount_AddToAdministrators", ERROR_INVALID_PARAMETER);
        return 0;
    }
    
    InitUserResult(result);
    
    try {
        auto adminResult = UserAccountManager::AddToAdministrators(username);
        
        if (!adminResult.success) {
            SetUserResultFailure(result,
                adminResult.error.code,
                adminResult.error.message.c_str(),
                L"UserAccount_AddToAdministrators",
                ERROR_GEN_FAILURE);
            return 0;
        }

        wcscpy_s(result->error.context, L"UserAccount_AddToAdministrators");
        SetUserResultSuccess(result);
        return 1;
    }
    catch (const std::exception& ex) {
        SetUserUnhandledException(result, L"UserAccount_AddToAdministrators", &ex);
        return 0;
    }
    catch (...) {
        SetUserUnhandledException(result, L"UserAccount_AddToAdministrators");
        return 0;
    }
}

/// <summary>
/// Initialize profile directory for user
/// </summary>
__declspec(dllexport) int32_t __stdcall UserAccount_InitializeProfile(
    const wchar_t* username,
    ExportedResult* result)
{
    if (!username || !result) {
        SetUserResultFailure(result, OwErrorCode::INVALID_PARAMETER,
            L"UserAccount_InitializeProfile: username and result are required",
            L"UserAccount_InitializeProfile", ERROR_INVALID_PARAMETER);
        return 0;
    }
    
    InitUserResult(result);
    
    try {
        wchar_t usersPath[MAX_PATH] = {0};
        DWORD len = GetEnvironmentVariableW(L"SYSTEMDRIVE", usersPath, MAX_PATH);
        if (len == 0 || len >= MAX_PATH) {
            wcscpy_s(usersPath, L"C:");
        }
        wcscat_s(usersPath, L"\\Users\\");
        wcscat_s(usersPath, username);
        
        if (!CreateDirectoryW(usersPath, nullptr)) {
            const DWORD err = GetLastError();
            if (err != ERROR_ALREADY_EXISTS) {
                wchar_t msg[512] = {0};
                swprintf_s(msg, L"Failed to create profile directory: %lu", err);
                SetUserResultFailure(result, OwErrorCode::DIRECTORY_CREATE_FAILED,
                    msg, L"UserAccount_InitializeProfile", err);
                return 0;
            }
        }
        
        [[maybe_unused]] const bool subDirsCreated = CreateProfileDirectories(usersPath);
        
        wcscpy_s(result->error.context, L"UserAccount_InitializeProfile");
        SetUserResultSuccess(result);
        return 1;
    }
    catch (const std::exception& ex) {
        SetUserUnhandledException(result, L"UserAccount_InitializeProfile", &ex);
        return 0;
    }
    catch (...) {
        SetUserUnhandledException(result, L"UserAccount_InitializeProfile");
        return 0;
    }
}

/// <summary>
/// Delete local user account (CRITICAL for complete profile deletion)
/// </summary>
__declspec(dllexport) int32_t __stdcall UserAccount_DeleteLocalUser(
    const wchar_t* username,
    ExportedResult* result)
{
    if (!username || !result) {
        SetUserResultFailure(result, OwErrorCode::INVALID_PARAMETER,
            L"UserAccount_DeleteLocalUser: username and result are required",
            L"UserAccount_DeleteLocalUser", ERROR_INVALID_PARAMETER);
        return 0;
    }
    
    InitUserResult(result);
    
    try {
        auto deleteResult = UserAccountManager::DeleteLocalUser(username);
        
        if (!deleteResult.success) {
            SetUserResultFailure(result,
                deleteResult.error.code,
                deleteResult.error.message.c_str(),
                deleteResult.error.context.empty() ? L"UserAccount_DeleteLocalUser" : deleteResult.error.context.c_str(),
                ERROR_GEN_FAILURE);
            return 0;
        }

        wcscpy_s(result->error.context, L"UserAccount_DeleteLocalUser");
        SetUserResultSuccess(result);
        return 1;
    }
    catch (const std::exception& ex) {
        SetUserUnhandledException(result, L"UserAccount_DeleteLocalUser", &ex);
        return 0;
    }
    catch (...) {
        SetUserUnhandledException(result, L"UserAccount_DeleteLocalUser");
        return 0;
    }
}

} // extern "C"

// ============================================================================
// CoreApiExports_UserAccount.cpp
// User account management exports (conforme SonarQube)
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "pch.h"
#include "CoreApiExports_Internal.hpp"
#include "../main/header/UserAccountManager.hpp"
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
    if (!username || wcslen(username) == 0) return 0;
    
    try {
        return UserAccountManager::UserExists(username) ? 1 : 0;
    }
    catch (...) {
        return 0;
    }
}

/// <summary>
/// Create a new local user account
/// </summary>
__declspec(dllexport) int32_t __stdcall UserAccount_Create(
    const ExportedCreateUserOptions* options,
    ExportedResult* result)
{
    if (!options || !result) return 0;
    
    memset(result, 0, sizeof(ExportedResult));
    
    try {
        const std::wstring username = options->username;
        const std::wstring password = options->password;
        const std::wstring fullName = options->fullName;
        std::wstring description = options->description;
        
        if (username.empty()) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INVALID_PARAMETER);
            wcscpy_s(result->error.message, L"Username cannot be empty");
            wcscpy_s(result->error.context, L"UserAccount_Create");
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
            result->success = 0;
            result->error.code = static_cast<int32_t>(createResult.error.code);
            wcsncpy_s(result->error.message, _countof(result->error.message),
                     createResult.error.message.c_str(), _TRUNCATE);
            wcscpy_s(result->error.context, L"UserAccount_Create");
            return 0;
        }
        
        // Add to Administrators if requested
        if (options->makeAdministrator != 0) {
            auto adminResult = UserAccountManager::AddToAdministrators(username);
            if (!adminResult.success) {
                // Account created but admin add failed
                result->success = 1;
                wcsncpy_s(result->error.message, _countof(result->error.message),
                         L"Account created but failed to add to Administrators", _TRUNCATE);
                return 1;
            }
        }
        
        result->success = 1;
        return 1;
    }
    catch (const std::exception& ex) {
        result->success = 0;
        result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
        
        std::wstring msg = L"Exception: " + SecureCharToWString(ex.what());
        wcsncpy_s(result->error.message, _countof(result->error.message), 
                 msg.c_str(), _TRUNCATE);
        wcscpy_s(result->error.context, L"UserAccount_Create");
        return 0;
    }
    catch (...) {
        result->success = 0;
        result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
        wcscpy_s(result->error.message, L"Unhandled exception");
        wcscpy_s(result->error.context, L"UserAccount_Create");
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
            return static_cast<int32_t>(dwTotalEntries);
        }
        
        return 0;
    }
    catch (...) {
        return 0;
    }
}

/// <summary>
/// Get list of local user accounts
/// </summary>
__declspec(dllexport) int32_t __stdcall UserAccount_GetList(
    ExportedUserInfo* users,
    int32_t maxCount,
    int32_t* actualCount)
{
    if (!users || maxCount <= 0 || !actualCount) return 0;
    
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
            return 0;
        }
        
        // Process users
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
        
        return 1;
    }
    catch (...) {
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
    if (!username || !result) return 0;
    
    memset(result, 0, sizeof(ExportedResult));
    
    try {
        auto adminResult = UserAccountManager::AddToAdministrators(username);
        
        result->success = adminResult.success ? 1 : 0;
        if (!adminResult.success) {
            result->error.code = static_cast<int32_t>(adminResult.error.code);
            wcsncpy_s(result->error.message, _countof(result->error.message),
                     adminResult.error.message.c_str(), _TRUNCATE);
        }
        wcscpy_s(result->error.context, L"UserAccount_AddToAdministrators");
        
        return adminResult.success ? 1 : 0;
    }
    catch (...) {
        result->success = 0;
        result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
        wcscpy_s(result->error.message, L"Unhandled exception");
        wcscpy_s(result->error.context, L"UserAccount_AddToAdministrators");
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
    if (!username || !result) return 0;
    
    memset(result, 0, sizeof(ExportedResult));
    
    try {
        // Get Users folder path
        wchar_t usersPath[MAX_PATH] = {0};
        DWORD len = GetEnvironmentVariableW(L"SYSTEMDRIVE", usersPath, MAX_PATH);
        if (len == 0 || len >= MAX_PATH) {
            wcscpy_s(usersPath, L"C:");
        }
        wcscat_s(usersPath, L"\\Users\\");
        wcscat_s(usersPath, username);
        
        // Create main directory
        if (!CreateDirectoryW(usersPath, nullptr)) {
            const DWORD err = GetLastError();
            if (err != ERROR_ALREADY_EXISTS) {
                result->success = 0;
                result->error.code = static_cast<int32_t>(OwErrorCode::DIRECTORY_CREATE_FAILED);
                swprintf_s(result->error.message, L"Failed to create profile directory: %lu", err);
                wcscpy_s(result->error.context, L"UserAccount_InitializeProfile");
                return 0;
            }
        }
        
        // Create subdirectories (ignore return value - best effort)
        [[maybe_unused]] const bool subDirsCreated = CreateProfileDirectories(usersPath);
        
        result->success = 1;
        return 1;
    }
    catch (...) {
        result->success = 0;
        result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
        wcscpy_s(result->error.message, L"Unhandled exception");
        wcscpy_s(result->error.context, L"UserAccount_InitializeProfile");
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
    if (!username || !result) return 0;
    
    memset(result, 0, sizeof(ExportedResult));
    
    try {
        auto deleteResult = UserAccountManager::DeleteLocalUser(username);
        
        result->success = deleteResult.success ? 1 : 0;
        if (!deleteResult.success) {
            result->error.code = static_cast<int32_t>(deleteResult.error.code);
            wcsncpy_s(result->error.message, _countof(result->error.message),
                     deleteResult.error.message.c_str(), _TRUNCATE);
            wcsncpy_s(result->error.context, _countof(result->error.context),
                     deleteResult.error.context.c_str(), _TRUNCATE);
        }
        else {
            wcscpy_s(result->error.context, L"UserAccount_DeleteLocalUser");
        }
        
        return deleteResult.success ? 1 : 0;
    }
    catch (const std::exception& ex) {
        result->success = 0;
        result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
        
        std::wstring msg = L"Exception: " + SecureCharToWString(ex.what());
        wcsncpy_s(result->error.message, _countof(result->error.message), 
                 msg.c_str(), _TRUNCATE);
        wcscpy_s(result->error.context, L"UserAccount_DeleteLocalUser");
        return 0;
    }
    catch (...) {
        result->success = 0;
        result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
        wcscpy_s(result->error.message, L"Unhandled exception");
        wcscpy_s(result->error.context, L"UserAccount_DeleteLocalUser");
        return 0;
    }
}

} // extern "C"

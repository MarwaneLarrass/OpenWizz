// ============================================================================
// ProfileManagement_Enum.cpp
// Native profile enumeration - Registry and user account scanning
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

#include "pch.h"
#include "ProfileManagement.h"
#include <sddl.h>
#include <lm.h>
#include <shlobj.h>
#include <string>
#include <vector>
#include <set>
#include <algorithm>

#pragma comment(lib, "netapi32.lib")
#pragma comment(lib, "advapi32.lib")

namespace {
    // =========================================================================
    // Internal Constants
    // =========================================================================
    
    constexpr const wchar_t* PROFILE_LIST_KEY = 
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList";
    
    // User SID prefix (S-1-5-21-...)
    constexpr const wchar_t* USER_SID_PREFIX = L"S-1-5-21-";
    
    // System accounts to skip
    constexpr const wchar_t* SYSTEM_ACCOUNTS[] = {
        L"Guest",
        L"DefaultAccount",
        L"WDAGUtilityAccount",
        L"Administrator"  // Often disabled, skip for enumeration
    };
    
    // =========================================================================
    // Internal Helper Functions
    // =========================================================================
    
    /// <summary>
    /// Check if SID is a user SID (S-1-5-21-...)
    /// </summary>
    [[nodiscard]] bool IsUserSid(const wchar_t* sid) noexcept {
        return sid && wcsncmp(sid, USER_SID_PREFIX, wcslen(USER_SID_PREFIX)) == 0;
    }
    
    /// <summary>
    /// Resolve SID to username and domain
    /// </summary>
    [[nodiscard]] bool ResolveSidToName(
        const wchar_t* sidString,
        wchar_t* username, size_t usernameSize,
        wchar_t* domain, size_t domainSize) noexcept 
    {
        PSID pSid = nullptr;
        if (!ConvertStringSidToSidW(sidString, &pSid)) {
            return false;
        }
        
        DWORD nameLen = static_cast<DWORD>(usernameSize);
        DWORD domainLen = static_cast<DWORD>(domainSize);
        SID_NAME_USE sidType;
        
        const BOOL result = LookupAccountSidW(
            nullptr, pSid,
            username, &nameLen,
            domain, &domainLen,
            &sidType);
        
        LocalFree(pSid);
        return result != FALSE;
    }
    
    /// <summary>
    /// Check if NTUSER.DAT is locked (profile loaded)
    /// </summary>
    [[nodiscard]] bool IsNtuserDatLocked(const wchar_t* profilePath) noexcept {
        wchar_t ntuserPath[MAX_PATH];
        if (swprintf_s(ntuserPath, L"%s\\NTUSER.DAT", profilePath) < 0) {
            return false;
        }
        
        const HANDLE hFile = CreateFileW(
            ntuserPath,
            GENERIC_READ,
            0,  // No sharing - exclusive access
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        
        if (hFile == INVALID_HANDLE_VALUE) {
            // Can't open exclusively = file is locked = profile loaded
            return GetLastError() == ERROR_SHARING_VIOLATION;
        }
        
        CloseHandle(hFile);
        return false;  // Could open = not locked
    }
    
    /// <summary>
    /// Detect if account is Azure AD
    /// </summary>
    [[nodiscard]] bool IsAzureAdAccount(
        const wchar_t* domain,
        const wchar_t* username,
        const wchar_t* profilePath) noexcept 
    {
        // Check domain name
        if (domain && _wcsicmp(domain, L"AzureAD") == 0) {
            return true;
        }
        
        // Check for email pattern in username
        if (username && wcschr(username, L'@') != nullptr) {
            return true;
        }
        
        // Check profile path for Azure AD patterns
        if (profilePath) {
            if (wcsstr(profilePath, L".com") != nullptr ||
                wcsstr(profilePath, L".onmicrosoft") != nullptr) {
                return true;
            }
        }
        
        return false;
    }
    
    /// <summary>
    /// Check if account is a system account to skip
    /// </summary>
    [[nodiscard]] bool IsSystemAccount(const wchar_t* username) noexcept {
        if (!username) return true;
        
        for (const auto& sysAccount : SYSTEM_ACCOUNTS) {
            if (_wcsicmp(username, sysAccount) == 0) {
                return true;
            }
        }
        return false;
    }

    /// <summary>
    /// Fill profile info from registry data
    /// </summary>
    void FillProfileFromRegistry(
        NativeProfileInfo* profile,
        const wchar_t* sid,
        const wchar_t* profilePath,
        const wchar_t* username,
        const wchar_t* domain) noexcept 
    {
        memset(profile, 0, sizeof(NativeProfileInfo));
        
        // Copy SID
        wcsncpy_s(profile->Sid, _countof(profile->Sid), sid, _TRUNCATE);
        
        // Copy path
        if (profilePath && profilePath[0]) {
            wcsncpy_s(profile->Path, _countof(profile->Path), profilePath, _TRUNCATE);
        }
        
        // Copy username
        if (username && username[0]) {
            wcsncpy_s(profile->Username, _countof(profile->Username), username, _TRUNCATE);
        }
        
        // Copy domain
        if (domain && domain[0]) {
            wcsncpy_s(profile->DomainName, _countof(profile->DomainName), domain, _TRUNCATE);
        }
        
        // Check if path exists
        if (profilePath && profilePath[0]) {
            const DWORD attrs = GetFileAttributesW(profilePath);
            profile->HasLocalProfile = (attrs != INVALID_FILE_ATTRIBUTES && 
                                       (attrs & FILE_ATTRIBUTE_DIRECTORY)) ? 1 : 0;
            profile->Status = profile->HasLocalProfile ? 0 : 1;  // Available : NotFound
        } else {
            profile->HasLocalProfile = 0;
            profile->Status = 1;  // NotFound
        }
        
        // Check if loaded
        if (profile->HasLocalProfile && profilePath) {
            profile->IsLoaded = IsNtuserDatLocked(profilePath) ? 1 : 0;
        }
        
        // Detect Azure AD / Domain
        profile->IsDomain = IsAzureAdAccount(domain, username, profilePath) ? 1 : 0;
        if (!profile->IsDomain && domain && domain[0]) {
            wchar_t computerName[MAX_COMPUTERNAME_LENGTH + 1] = {0};
            DWORD size = _countof(computerName);
            if (GetComputerNameW(computerName, &size)) {
                profile->IsDomain = (_wcsicmp(domain, computerName) != 0 &&
                                    _wcsicmp(domain, L"WORKGROUP") != 0) ? 1 : 0;
            }
        }
    }
}

// ============================================================================
// Exported Functions Implementation
// ============================================================================

extern "C" {

__declspec(dllexport) int32_t __stdcall ProfileMgmt_EnumerateProfiles(
    NativeProfileInfo* profiles,
    int32_t maxProfiles,
    int32_t* actualCount,
    int32_t includeUnconstructed)
{
    if (!profiles || maxProfiles <= 0 || !actualCount) {
        return 0;
    }
    
    *actualCount = 0;
    
    try {
        HKEY hProfileList = nullptr;
        LSTATUS status = RegOpenKeyExW(
            HKEY_LOCAL_MACHINE,
            PROFILE_LIST_KEY,
            0,
            KEY_READ | KEY_WOW64_64KEY,  // Force 64-bit registry view
            &hProfileList);
        
        if (status != ERROR_SUCCESS) {
            return 0;
        }
        
        // Track usernames we've seen (for unconstructed account detection)
        std::set<std::wstring> seenUsernames;
        int32_t profileCount = 0;
        
        // Enumerate registry subkeys (SIDs)
        DWORD index = 0;
        wchar_t sidBuffer[256];
        DWORD sidSize;
        
        while (profileCount < maxProfiles) {
            sidSize = _countof(sidBuffer);
            status = RegEnumKeyExW(hProfileList, index++, sidBuffer, &sidSize,
                                   nullptr, nullptr, nullptr, nullptr);
            
            if (status == ERROR_NO_MORE_ITEMS) break;
            if (status != ERROR_SUCCESS) continue;
            
            // Skip non-user SIDs
            if (!IsUserSid(sidBuffer)) continue;
            
            // Open the SID subkey
            HKEY hSidKey = nullptr;
            if (RegOpenKeyExW(hProfileList, sidBuffer, 0, KEY_READ | KEY_WOW64_64KEY, 
                             &hSidKey) != ERROR_SUCCESS) {
                continue;
            }
            
            // Read ProfileImagePath
            wchar_t profilePath[520] = {0};
            DWORD pathSize = sizeof(profilePath);
            DWORD pathType = 0;
            
            status = RegQueryValueExW(hSidKey, L"ProfileImagePath", nullptr,
                                      &pathType, reinterpret_cast<LPBYTE>(profilePath), &pathSize);
            
            RegCloseKey(hSidKey);
            
            if (status != ERROR_SUCCESS || pathType != REG_EXPAND_SZ && pathType != REG_SZ) {
                continue;
            }
            
            // Expand environment variables
            wchar_t expandedPath[520] = {0};
            if (ExpandEnvironmentStringsW(profilePath, expandedPath, _countof(expandedPath)) == 0) {
                wcsncpy_s(expandedPath, profilePath, _TRUNCATE);
            }
            
            // Resolve SID to username/domain
            wchar_t username[256] = {0};
            wchar_t domain[128] = {0};
            
            if (!ResolveSidToName(sidBuffer, username, _countof(username),
                                  domain, _countof(domain))) {
                // Fallback: extract username from path
                const wchar_t* lastSlash = wcsrchr(expandedPath, L'\\');
                if (lastSlash) {
                    wcsncpy_s(username, lastSlash + 1, _TRUNCATE);
                }
            }
            
            // Track username
            if (username[0]) {
                seenUsernames.insert(std::wstring(username));
            }
            
            // Fill profile info
            FillProfileFromRegistry(&profiles[profileCount], sidBuffer,
                                   expandedPath, username, domain);
            
            profileCount++;
        }
        
        RegCloseKey(hProfileList);
        
        // Include unconstructed accounts if requested
        if (includeUnconstructed && profileCount < maxProfiles) {
            // Enumerate local users via NetUserEnum
            LPUSER_INFO_0 pUserBuf = nullptr;
            DWORD entriesRead = 0;
            DWORD totalEntries = 0;
            DWORD resumeHandle = 0;
            
            const NET_API_STATUS netStatus = NetUserEnum(
                nullptr, 0, FILTER_NORMAL_ACCOUNT,
                reinterpret_cast<LPBYTE*>(&pUserBuf),
                MAX_PREFERRED_LENGTH,
                &entriesRead, &totalEntries, &resumeHandle);
            
            if (netStatus == NERR_Success && pUserBuf) {
                for (DWORD i = 0; i < entriesRead && profileCount < maxProfiles; i++) {
                    const wchar_t* localUsername = pUserBuf[i].usri0_name;
                    
                    // Skip if already have a profile
                    if (seenUsernames.count(localUsername) > 0) continue;
                    
                    // Skip system accounts
                    if (IsSystemAccount(localUsername)) continue;
                    
                    // Get SID for this user
                    wchar_t sidStr[128] = {0};
                    int32_t dummy = 0;
                    if (ProfileMgmt_GetUserSid(localUsername, nullptr, sidStr, _countof(sidStr))) {
                        // Create unconstructed profile entry
                        NativeProfileInfo* profile = &profiles[profileCount];
                        memset(profile, 0, sizeof(NativeProfileInfo));
                        
                        wcsncpy_s(profile->Username, localUsername, _TRUNCATE);
                        wcsncpy_s(profile->Sid, sidStr, _TRUNCATE);
                        
                        // Build expected profile path
                        wchar_t usersPath[MAX_PATH];
                        if (SHGetFolderPathW(nullptr, CSIDL_PROFILE, nullptr, 0, usersPath) == S_OK) {
                            // Go up one level to Users folder
                            wchar_t* lastSlash = wcsrchr(usersPath, L'\\');
                            if (lastSlash) {
                                *lastSlash = L'\0';
                                swprintf_s(profile->Path, L"%s\\%s", usersPath, localUsername);
                            }
                        }
                        
                        profile->Status = 3;  // NeverOpened
                        profile->HasLocalProfile = 0;
                        profile->IsLoaded = 0;
                        profile->IsDomain = 0;
                        
                        // Get computer name as domain
                        wchar_t computerName[MAX_COMPUTERNAME_LENGTH + 1] = {0};
                        DWORD nameSize = _countof(computerName);
                        if (GetComputerNameW(computerName, &nameSize)) {
                            wcsncpy_s(profile->DomainName, computerName, _TRUNCATE);
                        }
                        
                        profileCount++;
                    }
                }
                NetApiBufferFree(pUserBuf);
            }
        }
        
        *actualCount = profileCount;
        return 1;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall ProfileMgmt_EnumerateLocalUsers(
    NativeLocalUserInfo* users,
    int32_t maxUsers,
    int32_t* actualCount)
{
    if (!users || maxUsers <= 0 || !actualCount) {
        return 0;
    }
    
    *actualCount = 0;
    
    try {
        LPUSER_INFO_1 pUserBuf = nullptr;
        DWORD entriesRead = 0;
        DWORD totalEntries = 0;
        DWORD resumeHandle = 0;
        
        const NET_API_STATUS status = NetUserEnum(
            nullptr,
            1,  // Level 1 - includes more info
            FILTER_NORMAL_ACCOUNT,
            reinterpret_cast<LPBYTE*>(&pUserBuf),
            MAX_PREFERRED_LENGTH,
            &entriesRead, &totalEntries, &resumeHandle);
        
        if (status != NERR_Success || !pUserBuf) {
            return 0;
        }
        
        int32_t userCount = 0;
        for (DWORD i = 0; i < entriesRead && userCount < maxUsers; i++) {
            const USER_INFO_1* pUser = &pUserBuf[i];
            
            // Skip system accounts
            if (IsSystemAccount(pUser->usri1_name)) continue;
            
            NativeLocalUserInfo* user = &users[userCount];
            memset(user, 0, sizeof(NativeLocalUserInfo));
            
            // Copy username
            wcsncpy_s(user->Username, pUser->usri1_name, _TRUNCATE);
            
            // Copy description
            if (pUser->usri1_comment) {
                wcsncpy_s(user->Description, pUser->usri1_comment, _TRUNCATE);
            }
            
            // Check flags
            user->IsDisabled = (pUser->usri1_flags & UF_ACCOUNTDISABLE) ? 1 : 0;
            
            // Get SID
            ProfileMgmt_GetUserSid(pUser->usri1_name, nullptr,
                                   user->Sid, _countof(user->Sid));
            
            // Check if admin (simplified check)
            user->IsAdmin = 0;  // Would need NetUserGetLocalGroups for full check
            
            // Check if has profile
            user->HasProfile = 0;
            if (user->Sid[0]) {
                wchar_t profilePath[MAX_PATH] = {0};
                if (ProfileMgmt_GetProfilePath(user->Sid, profilePath, _countof(profilePath))) {
                    const DWORD attrs = GetFileAttributesW(profilePath);
                    user->HasProfile = (attrs != INVALID_FILE_ATTRIBUTES) ? 1 : 0;
                }
            }
            
            userCount++;
        }
        
        NetApiBufferFree(pUserBuf);
        *actualCount = userCount;
        return 1;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall ProfileMgmt_GetUserSid(
    const wchar_t* username,
    const wchar_t* domain,
    wchar_t* sidBuffer,
    int32_t bufferSize)
{
    if (!username || !sidBuffer || bufferSize <= 0) {
        return 0;
    }
    
    sidBuffer[0] = L'\0';
    
    try {
        BYTE sidData[256];
        DWORD sidSize = sizeof(sidData);
        wchar_t referencedDomain[256] = {0};
        DWORD domainSize = _countof(referencedDomain);
        SID_NAME_USE sidUse;
        
        // Use provided domain or local machine
        const wchar_t* systemName = domain;
        if (!domain || domain[0] == L'\0') {
            // Get local computer name
            static wchar_t computerName[MAX_COMPUTERNAME_LENGTH + 1] = {0};
            if (computerName[0] == L'\0') {
                DWORD size = _countof(computerName);
                GetComputerNameW(computerName, &size);
            }
            systemName = computerName;
        }
        
        if (!LookupAccountNameW(
            systemName,
            username,
            sidData,
            &sidSize,
            referencedDomain,
            &domainSize,
            &sidUse))
        {
            return 0;
        }
        
        // Convert SID to string
        LPWSTR sidString = nullptr;
        if (!ConvertSidToStringSidW(reinterpret_cast<PSID>(sidData), &sidString)) {
            return 0;
        }
        
        wcsncpy_s(sidBuffer, bufferSize, sidString, _TRUNCATE);
        LocalFree(sidString);
        
        return 1;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall ProfileMgmt_IsProfileLoaded(
    const wchar_t* profilePath)
{
    if (!profilePath || profilePath[0] == L'\0') {
        return 0;
    }
    
    return IsNtuserDatLocked(profilePath) ? 1 : 0;
}

__declspec(dllexport) int32_t __stdcall ProfileMgmt_GetProfilePath(
    const wchar_t* sid,
    wchar_t* pathBuffer,
    int32_t bufferSize)
{
    if (!sid || !pathBuffer || bufferSize <= 0) {
        return 0;
    }
    
    pathBuffer[0] = L'\0';
    
    try {
        // Open ProfileList\{SID} key
        wchar_t keyPath[512];
        if (swprintf_s(keyPath, L"%s\\%s", PROFILE_LIST_KEY, sid) < 0) {
            return 0;
        }
        
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, keyPath, 0, 
                         KEY_READ | KEY_WOW64_64KEY, &hKey) != ERROR_SUCCESS) {
            return 0;
        }
        
        wchar_t profilePath[520] = {0};
        DWORD pathSize = sizeof(profilePath);
        DWORD pathType = 0;
        
        const LSTATUS status = RegQueryValueExW(
            hKey, L"ProfileImagePath", nullptr,
            &pathType, reinterpret_cast<LPBYTE>(profilePath), &pathSize);
        
        RegCloseKey(hKey);
        
        if (status != ERROR_SUCCESS) {
            return 0;
        }
        
        // Expand environment variables
        wchar_t expandedPath[520] = {0};
        if (ExpandEnvironmentStringsW(profilePath, expandedPath, _countof(expandedPath)) == 0) {
            wcsncpy_s(pathBuffer, bufferSize, profilePath, _TRUNCATE);
        } else {
            wcsncpy_s(pathBuffer, bufferSize, expandedPath, _TRUNCATE);
        }
        
        return 1;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall ProfileMgmt_IsAvailable(void) {
    return 1;
}

__declspec(dllexport) int32_t __stdcall ProfileMgmt_GetVersion(void) {
    return 1;  // Version 1.0
}

} // extern "C"

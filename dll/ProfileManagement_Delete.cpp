// ============================================================================
// ProfileManagement_Delete.cpp
// Complete profile deletion - directory, registry, and user account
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
#include <lm.h>
#include <string>
#include <filesystem>

#pragma comment(lib, "netapi32.lib")

namespace {
    constexpr const wchar_t* PROFILE_LIST_KEY = 
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList";

    /// <summary>
    /// After deleting the registered profile folder, scan the parent directory for any
    /// remaining username.SUFFIX folders (e.g., "user.MDORLY", "user.000") and delete them.
    /// These orphaned folders are created by ProfSvc when a SID conflict is detected.
    /// </summary>
    static void DeleteSuffixedProfileFolders(const wchar_t* username, const wchar_t* registeredProfilePath)
    {
        if (!username || !*username) return;

        // Determine parent directory from the registered profile path,
        // falling back to the default profiles directory if unavailable.
        std::wstring parentDir;
        if (registeredProfilePath && *registeredProfilePath) {
            std::filesystem::path p(registeredProfilePath);
            parentDir = p.parent_path().wstring();
        }

        if (parentDir.empty()) {
            // Fall back: read ProfilesDirectory from registry
            wchar_t regPath[MAX_PATH] = {};
            DWORD regSize = sizeof(regPath);
            DWORD regType = 0;
            HKEY hKey = nullptr;
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList",
                0, KEY_READ, &hKey) == ERROR_SUCCESS) {
                RegQueryValueExW(hKey, L"ProfilesDirectory", nullptr, &regType,
                    reinterpret_cast<LPBYTE>(regPath), &regSize);
                RegCloseKey(hKey);
            }
            if (regPath[0]) {
                wchar_t expanded[MAX_PATH] = {};
                if (ExpandEnvironmentStringsW(regPath, expanded, MAX_PATH) > 0)
                    parentDir = expanded;
                else
                    parentDir = regPath;
            }
        }

        if (parentDir.empty()) {
            parentDir = L"C:\\Users";
        }

        // Scan for folders matching "username.*"
        std::wstring baseName = username;
        std::wstring searchPattern = parentDir + L"\\" + baseName + L".*";

        WIN32_FIND_DATAW fd = {};
        HANDLE hFind = FindFirstFileW(searchPattern.c_str(), &fd);
        if (hFind == INVALID_HANDLE_VALUE) return;

        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;

            std::wstring folderName = fd.cFileName;
            // Confirm it starts with username (case-insensitive) and has a dot suffix
            if (folderName.length() > baseName.length() &&
                _wcsnicmp(folderName.c_str(), baseName.c_str(), baseName.length()) == 0 &&
                folderName[baseName.length()] == L'.') {

                std::wstring fullPath = parentDir + L"\\" + folderName;

                DeleteDirectoryOptions delOpts = {
                    .HandleJunctionPoints = 1,
                    .SkipInUseFiles = 1,
                    .MarkForRebootDelete = 1,
                    .RemoveReadOnly = 1
                };
                NativeProfileResult delResult = {};
                ProfileMgmt_DeleteDirectoryRecursive(fullPath.c_str(), &delOpts, &delResult);
            }
        } while (FindNextFileW(hFind, &fd));

        FindClose(hFind);
    }
}

// ============================================================================
// Exported Functions Implementation
// ============================================================================

extern "C" {

__declspec(dllexport) int32_t __stdcall ProfileMgmt_RemoveFromRegistry(
    const wchar_t* sid,
    NativeProfileResult* result)
{
    if (!sid || !result) {
        return 0;
    }
    
    memset(result, 0, sizeof(NativeProfileResult));
    
    try {
        HKEY hProfileList = nullptr;
        LSTATUS status = RegOpenKeyExW(
            HKEY_LOCAL_MACHINE,
            PROFILE_LIST_KEY,
            0,
            KEY_ALL_ACCESS | KEY_WOW64_64KEY,
            &hProfileList);
        
        if (status != ERROR_SUCCESS) {
            result->ErrorCode = static_cast<int32_t>(status);
            wcscpy_s(result->ErrorMessage, L"Failed to open ProfileList registry key");
            return 0;
        }
        
        // Delete the SID subkey tree
        status = RegDeleteTreeW(hProfileList, sid);
        RegCloseKey(hProfileList);
        
        if (status != ERROR_SUCCESS && status != ERROR_FILE_NOT_FOUND) {
            result->ErrorCode = static_cast<int32_t>(status);
            wcscpy_s(result->ErrorMessage, L"Failed to delete profile registry entry");
            return 0;
        }
        
        result->Success = 1;
        result->ItemsProcessed = 1;
        return 1;
    }
    catch (...) {
        wcscpy_s(result->ErrorMessage, L"Unexpected error removing registry entry");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall ProfileMgmt_DeleteProfile(
    const wchar_t* username,
    int32_t deleteUserAccount,
    NativeProfileResult* result)
{
    if (!username || !result) {
        return 0;
    }
    
    memset(result, 0, sizeof(NativeProfileResult));
    
    try {
        // Get current user name to prevent self-deletion
        wchar_t currentUser[256] = {0};
        DWORD currentUserSize = _countof(currentUser);
        if (GetUserNameW(currentUser, &currentUserSize)) {
            if (_wcsicmp(username, currentUser) == 0) {
                result->ErrorCode = 0x800700AA;  // ERROR_BUSY
                wcscpy_s(result->ErrorMessage, L"Cannot delete currently logged-in user's profile");
                return 0;
            }
        }
        
        // Get SID for username
        wchar_t sidString[128] = {0};
        if (!ProfileMgmt_GetUserSid(username, nullptr, sidString, _countof(sidString))) {
            result->ErrorCode = 0x80070525;  // ERROR_NO_SUCH_USER
            wcscpy_s(result->ErrorMessage, L"Could not find user account");
            return 0;
        }
        
        // Get profile path
        wchar_t profilePath[520] = {0};
        const bool hasPath = ProfileMgmt_GetProfilePath(sidString, profilePath, _countof(profilePath)) != 0;
        
        // Check if profile is loaded
        if (hasPath && ProfileMgmt_IsProfileLoaded(profilePath)) {
            result->ErrorCode = 0x800700AA;  // ERROR_BUSY
            wcscpy_s(result->ErrorMessage, L"Profile is currently loaded. User must log off first.");
            return 0;
        }
        
        int32_t totalProcessed = 0;
        int32_t totalFailed = 0;
        
        // Step 1: Delete profile directory if exists
        if (hasPath) {
            const DWORD attrs = GetFileAttributesW(profilePath);
            if (attrs != INVALID_FILE_ATTRIBUTES) {
                DeleteDirectoryOptions options = {
                    .HandleJunctionPoints = 1,
                    .SkipInUseFiles = 1,
                    .MarkForRebootDelete = 1,
                    .RemoveReadOnly = 1
                };
                
                NativeProfileResult dirResult;
                ProfileMgmt_DeleteDirectoryRecursive(profilePath, &options, &dirResult);
                
                totalProcessed += dirResult.ItemsProcessed;
                totalFailed += dirResult.ItemsFailed;
            }
        }
        
        // Step 2: Remove from registry
        NativeProfileResult regResult;
        ProfileMgmt_RemoveFromRegistry(sidString, &regResult);
        totalProcessed += regResult.ItemsProcessed;
        if (!regResult.Success) {
            totalFailed++;
        }
        
        // Step 3: Delete user account if requested
        if (deleteUserAccount) {
            const NET_API_STATUS netStatus = NetUserDel(nullptr, username);
            if (netStatus == NERR_Success || netStatus == NERR_UserNotFound) {
                totalProcessed++;
            } else {
                totalFailed++;
                // Non-fatal - profile data is deleted even if account deletion fails
            }
        }
        
        result->ItemsProcessed = totalProcessed;
        result->ItemsFailed = totalFailed;
        result->Success = (totalFailed == 0 || totalProcessed > totalFailed) ? 1 : 0;
        
        if (!result->Success) {
            swprintf_s(result->ErrorMessage, 
                      L"Profile deletion partially failed (%d items failed)", 
                      totalFailed);
        }
        
        return result->Success;
    }
    catch (...) {
        wcscpy_s(result->ErrorMessage, L"Unexpected error during profile deletion");
        return 0;
    }
}

} // extern "C"

// ============================================================================
// ProfileManagement_FileOps.cpp
// Native file system operations for profile management
// Handles directory deletion with junction points, reparse points, etc.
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
#include <string>
#include <vector>

namespace {
    // =========================================================================
    // Internal Helper Functions
    // =========================================================================
    
    /// <summary>
    /// Check if path is a reparse point (junction or symlink)
    /// </summary>
    [[nodiscard]] bool IsReparsePointInternal(const wchar_t* path) noexcept {
        const DWORD attrs = GetFileAttributesW(path);
        if (attrs == INVALID_FILE_ATTRIBUTES) {
            return false;
        }
        return (attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
    }
    
    /// <summary>
    /// Remove read-only attribute from file
    /// </summary>
    [[nodiscard]] bool RemoveReadOnlyAttribute(const wchar_t* path) noexcept {
        const DWORD attrs = GetFileAttributesW(path);
        if (attrs == INVALID_FILE_ATTRIBUTES) {
            return false;
        }
        
        if (attrs & FILE_ATTRIBUTE_READONLY) {
            return SetFileAttributesW(path, attrs & ~FILE_ATTRIBUTE_READONLY) != FALSE;
        }
        return true;
    }
    
    /// <summary>
    /// Delete a single file with retry logic
    /// </summary>
    [[nodiscard]] bool DeleteFileWithRetry(
        const wchar_t* path,
        bool removeReadOnly,
        bool markForReboot) noexcept 
    {
        // Try removing read-only first
        if (removeReadOnly) {
            if (!RemoveReadOnlyAttribute(path)) {
                // Continue even if we can't remove read-only; DeleteFileW may still succeed
            }
        }
        
        // Try to delete
        if (DeleteFileW(path)) {
            return true;
        }
        
        const DWORD error = GetLastError();
        
        // If file is in use and we should mark for reboot
        if (markForReboot && 
            (error == ERROR_ACCESS_DENIED || error == ERROR_SHARING_VIOLATION)) {
            return MoveFileExW(path, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT) != FALSE;
        }
        
        return false;
    }
    
    /// <summary>
    /// Delete reparse point (junction/symlink) without following it
    /// </summary>
    [[nodiscard]] bool DeleteReparsePoint(const wchar_t* path) noexcept {
        // RemoveDirectory works on empty junctions without following them
        if (RemoveDirectoryW(path)) {
            return true;
        }
        
        // Try marking for reboot deletion
        return MoveFileExW(path, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT) != FALSE;
    }
    
    /// <summary>
    /// Recursive directory deletion implementation
    /// Returns number of items that couldn't be deleted
    /// </summary>
    int32_t DeleteDirectoryContents(
        const std::wstring& path,
        const DeleteDirectoryOptions* options,
        int32_t* itemsProcessed) noexcept 
    {
        int32_t failures = 0;
        
        WIN32_FIND_DATAW findData;
        std::wstring searchPath = path + L"\\*";
        
        HANDLE hFind = FindFirstFileExW(
            searchPath.c_str(),
            FindExInfoBasic,
            &findData,
            FindExSearchNameMatch,
            nullptr,
            FIND_FIRST_EX_LARGE_FETCH);
        
        if (hFind == INVALID_HANDLE_VALUE) {
            return (GetLastError() == ERROR_FILE_NOT_FOUND) ? 0 : 1;
        }
        
        do {
            // Skip . and ..
            if (wcscmp(findData.cFileName, L".") == 0 ||
                wcscmp(findData.cFileName, L"..") == 0) {
                continue;
            }
            
            std::wstring fullPath = path + L"\\" + findData.cFileName;
            
            if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                // Check for reparse point (junction/symlink)
                if (findData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
                    if (options->HandleJunctionPoints) {
                        // Delete junction without recursing
                        if (!DeleteReparsePoint(fullPath.c_str())) {
                            failures++;
                        }
                    }
                } else {
                    // Regular directory - recurse
                    failures += DeleteDirectoryContents(fullPath, options, itemsProcessed);
                    
                    // Try to remove the empty directory
                    if (!RemoveDirectoryW(fullPath.c_str())) {
                        if (options->MarkForRebootDelete) {
                            MoveFileExW(fullPath.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
                        }
                        failures++;
                    }
                }
            } else {
                // It's a file
                if (!DeleteFileWithRetry(fullPath.c_str(),
                                        options->RemoveReadOnly != 0,
                                        options->MarkForRebootDelete != 0)) {
                    if (!options->SkipInUseFiles) {
                        failures++;
                    }
                }
            }
            
            if (itemsProcessed) {
                (*itemsProcessed)++;
            }
            
        } while (FindNextFileW(hFind, &findData));
        
        FindClose(hFind);
        return failures;
    }
}

// ============================================================================
// Exported Functions Implementation
// ============================================================================

extern "C" {

__declspec(dllexport) int32_t __stdcall ProfileMgmt_DeleteDirectoryRecursive(
    const wchar_t* path,
    const DeleteDirectoryOptions* options,
    NativeProfileResult* result)
{
    if (!path || !result) {
        return 0;
    }
    
    // Initialize result
    memset(result, 0, sizeof(NativeProfileResult));
    
    // Check if path exists
    const DWORD attrs = GetFileAttributesW(path);
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        result->Success = 1;  // Already doesn't exist
        return 1;
    }
    
    // Use default options if not provided
    DeleteDirectoryOptions defaultOptions = {
        .HandleJunctionPoints = 1,
        .SkipInUseFiles = 1,
        .MarkForRebootDelete = 1,
        .RemoveReadOnly = 1
    };
    const DeleteDirectoryOptions* opts = options ? options : &defaultOptions;
    
    try {
        // Check if root is a reparse point
        if (IsReparsePointInternal(path)) {
            if (opts->HandleJunctionPoints) {
                if (DeleteReparsePoint(path)) {
                    result->Success = 1;
                    result->ItemsProcessed = 1;
                    return 1;
                }
            }
            result->Success = 0;
            result->ItemsFailed = 1;
            wcscpy_s(result->ErrorMessage, L"Failed to delete reparse point");
            return 0;
        }
        
        // Delete contents recursively
        int32_t itemsProcessed = 0;
        const int32_t failures = DeleteDirectoryContents(path, opts, &itemsProcessed);
        
        result->ItemsProcessed = itemsProcessed;
        result->ItemsFailed = failures;
        
        // Try to remove the root directory
        if (RemoveDirectoryW(path)) {
            result->Success = 1;
            return 1;
        }
        
        // Directory still exists - maybe mark for reboot
        if (opts->MarkForRebootDelete) {
            if (MoveFileExW(path, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT)) {
                result->Success = 1;
                wcscpy_s(result->ErrorMessage, L"Directory marked for deletion on reboot");
                return 1;
            }
        }
        
        result->Success = (failures == 0) ? 1 : 0;
        if (!result->Success) {
            result->ErrorCode = static_cast<int32_t>(GetLastError());
            swprintf_s(result->ErrorMessage, 
                      L"Could not delete directory completely (%d items failed)", 
                      failures);
        }
        
        return result->Success;
    }
    catch (...) {
        result->Success = 0;
        wcscpy_s(result->ErrorMessage, L"Unexpected error during deletion");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall ProfileMgmt_MarkForRebootDelete(
    const wchar_t* path)
{
    if (!path || path[0] == L'\0') {
        return 0;
    }
    
    return MoveFileExW(path, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT) ? 1 : 0;
}

__declspec(dllexport) int32_t __stdcall ProfileMgmt_IsReparsePoint(
    const wchar_t* path)
{
    if (!path || path[0] == L'\0') {
        return 0;
    }
    
    return IsReparsePointInternal(path) ? 1 : 0;
}

} // extern "C"

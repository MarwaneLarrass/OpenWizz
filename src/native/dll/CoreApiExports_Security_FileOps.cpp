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
#include "CoreApiExports_Security_Internal.hpp"
#include <array>
#include <filesystem>

namespace OpenWizz::Security {

// ============================================================================
// FileAttributeGuard Implementation
// ============================================================================

FileAttributeGuard::FileAttributeGuard(const wchar_t* path, bool keepModified) noexcept
    : m_path(path ? path : L"")
    , m_keepModified(keepModified)
{
    if (m_path.empty()) {
        return;
    }
    
    m_originalAttributes = ::GetFileAttributesW(m_path.c_str());
    if (m_originalAttributes == INVALID_FILE_ATTRIBUTES) {
        return;
    }
    
    // Attributes that prevent security modification
    constexpr DWORD problematicAttrs = 
        FILE_ATTRIBUTE_HIDDEN | 
        FILE_ATTRIBUTE_SYSTEM | 
        FILE_ATTRIBUTE_READONLY;
    
    if ((m_originalAttributes & problematicAttrs) == 0) {
        return; // No problematic attributes
    }
    
    DWORD newAttrs = m_originalAttributes & ~problematicAttrs;
    if (newAttrs == 0) {
        newAttrs = FILE_ATTRIBUTE_NORMAL;
    }
    
    if (::SetFileAttributesW(m_path.c_str(), newAttrs)) {
        m_modified = true;
    }
}

FileAttributeGuard::~FileAttributeGuard() noexcept {
    Restore();
}

void FileAttributeGuard::Restore() noexcept {
    // Only restore if we haven't been told to keep modifications
    // and if we actually modified something
    if (m_keepModified || !m_modified || m_path.empty()) {
        return;
    }
    
    if (m_originalAttributes == INVALID_FILE_ATTRIBUTES) {
        return;
    }
    
    ::SetFileAttributesW(m_path.c_str(), m_originalAttributes);
    m_modified = false;
}

// ============================================================================
// File Security Operations
// ============================================================================

DWORD ApplySecurityToPath(
    wchar_t* path,
    PSID ownerSid,
    PACL dacl,
    bool isDirectory) noexcept 
{
    if (!path || !ownerSid || !dacl) {
        return ERROR_INVALID_PARAMETER;
    }
    
    // For files, temporarily modify attributes
    FileAttributeGuard attrGuard(isDirectory ? nullptr : path);
    
    // Security information to set
    constexpr SECURITY_INFORMATION secInfo = 
        OWNER_SECURITY_INFORMATION | 
        DACL_SECURITY_INFORMATION |
        PROTECTED_DACL_SECURITY_INFORMATION;
    
    // Apply security - Windows API requires non-const pointer
    const DWORD result = ::SetNamedSecurityInfoW(
        path,
        SE_FILE_OBJECT,
        secInfo,
        ownerSid,
        nullptr,
        dacl,
        nullptr);
    
    return result;
}

bool ApplySecurityRecursive(
    const std::wstring& path,
    PSID ownerSid,
    PACL folderDacl,
    PACL fileDacl,
    int32_t* processedCount,
    int32_t* errorCount) noexcept 
{
    if (processedCount) {
        ++(*processedCount);
    }
    
    // Apply to this directory - need non-const pointer for Windows API
    std::wstring pathCopy = path;
    const DWORD result = ApplySecurityToPath(pathCopy.data(), ownerSid, folderDacl, true);
    
    if (result != ERROR_SUCCESS && errorCount) {
        ++(*errorCount);
    }
    
    // Find all items in directory
    const std::wstring searchPath = path + L"\\*";
    WIN32_FIND_DATAW findData{};
    const HANDLE hFind = ::FindFirstFileW(searchPath.c_str(), &findData);
    
    if (hFind == INVALID_HANDLE_VALUE) {
        return result == ERROR_SUCCESS;
    }
    
    do {
        // Skip . and ..
        if (wcscmp(findData.cFileName, L".") == 0 ||
            wcscmp(findData.cFileName, L"..") == 0) {
            continue;
        }
        
        const std::wstring itemPath = path + L"\\" + findData.cFileName;
        std::wstring itemPathMutable = itemPath;
        
        const bool isDir = (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        
        if (isDir) {
            // Recurse into subdirectory
            (void)ApplySecurityRecursive(
                itemPath, 
                ownerSid, 
                folderDacl, 
                fileDacl, 
                processedCount, 
                errorCount);
        } else {
            // Apply to file
            if (processedCount) {
                ++(*processedCount);
            }
            
            const DWORD fileResult = ApplySecurityToPath(
                itemPathMutable.data(), 
                ownerSid, 
                fileDacl, 
                false);
            
            if (fileResult != ERROR_SUCCESS && errorCount) {
                ++(*errorCount);
            }
        }
    } while (::FindNextFileW(hFind, &findData));
    
    ::FindClose(hFind);
    return true;
}

DWORD RepairNtuserDat(
    const std::wstring& profilePath,
    PSID ownerSid,
    PACL dacl) noexcept 
{
    // Critical files that need special attention
    constexpr std::array<const wchar_t*, 8> criticalFiles = {
        L"NTUSER.DAT",
        L"NTUSER.DAT.LOG",
        L"NTUSER.DAT.LOG1",
        L"NTUSER.DAT.LOG2",
        L"ntuser.dat.LOG1",
        L"ntuser.dat.LOG2",
        L"ntuser.ini",
        L"NTUSER.MAN"
    };
    
    DWORD lastError = ERROR_SUCCESS;
    
    for (const auto* fileName : criticalFiles) {
        const std::wstring filePath = profilePath + L"\\" + fileName;
        
        // Check if file exists
        if (const DWORD attrs = ::GetFileAttributesW(filePath.c_str()); 
            attrs == INVALID_FILE_ATTRIBUTES) {
            continue; // File doesn't exist
        }
        
        // Use keepModified=true to NOT restore Hidden/System
        // This ensures SYSTEM (GPSVC) can access the file
        FileAttributeGuard guard(filePath.c_str(), true);
        
        std::wstring filePathMutable = filePath;
        const DWORD result = ApplySecurityToPath(filePathMutable.data(), ownerSid, dacl, false);
        
        if (result != ERROR_SUCCESS) {
            lastError = result;
        }
    }
    
    return lastError;
}

} // namespace OpenWizz::Security

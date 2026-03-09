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
#include "../include/FileOperations.hpp"
#include "../include/RegistryOperations.hpp"
#include "CoreApiExports_Internal.hpp"

using namespace MigrationTool;

extern "C" {

// =========================================================================
// File Copy Operations (Native C++ Implementation)
// =========================================================================

__declspec(dllexport) int32_t __stdcall CoreApi_CopyFile(
    const wchar_t* sourcePath,
    const wchar_t* destPath,
    int32_t failIfExists,
    void* progressCallback)
{
    if (!sourcePath || !destPath) return 0;
    
    try {
        FileCopyOptions options;
        options.failIfExists = (failIfExists != 0);
        options.preserveTimestamps = true;
        options.preserveAttributes = true;
        
        if (progressCallback) {
            options.progressCallback = [progressCallback](const FileCopyProgress& progress) {
                SafeInvokeProgressCallback(
                    progressCallback,
                    progress.currentFile.c_str(),
                    progress.percentComplete);
            };
        }
        
        auto result = FileOperations::CopyFileNative(sourcePath, destPath, options);
        return result.success ? 1 : 0;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_CopyDirectory(
    const wchar_t* sourcePath,
    const wchar_t* destPath,
    int32_t copyJunctions,
    void* progressCallback)
{
    if (!sourcePath || !destPath) return 0;
    
    try {
        FileCopyOptions options;
        options.copyJunctions = (copyJunctions != 0);
        options.preserveTimestamps = true;
        
        if (progressCallback) {
            options.progressCallback = [progressCallback](const FileCopyProgress& progress) {
                SafeInvokeProgressCallback(
                    progressCallback,
                    progress.currentFile.c_str(),
                    progress.percentComplete);
            };
        }
        
        auto result = FileOperations::CopyDirectoryTree(sourcePath, destPath, options);
        return result.success ? 1 : 0;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_DeleteDirectory(
    const wchar_t* dirPath,
    int32_t deleteJunctions)
{
    if (!dirPath) return 0;
    
    try {
        bool result = FileOperations::DeleteDirectoryRecursive(
            dirPath, 
            deleteJunctions != 0);
        return result ? 1 : 0;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_MoveFile(
    const wchar_t* sourcePath,
    const wchar_t* destPath,
    int32_t replaceExisting)
{
    if (!sourcePath || !destPath) return 0;
    
    try {
        bool result = FileOperations::MoveFileNative(
            sourcePath, 
            destPath, 
            replaceExisting != 0);
        return result ? 1 : 0;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_IsJunctionPoint(
    const wchar_t* path)
{
    if (!path) return 0;
    
    try {
        return FileOperations::IsJunctionPoint(path) ? 1 : 0;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_PathExists(
    const wchar_t* path)
{
    if (!path) return 0;
    
    try {
        return FileOperations::PathExists(path) ? 1 : 0;
    }
    catch (...) {
        return 0;
    }
}

// =========================================================================
// Registry Operations (Native C++ Implementation)
// =========================================================================

__declspec(dllexport) int32_t __stdcall CoreApi_ExportUserRegistry(
    const wchar_t* userSid,
    const wchar_t* outputPath)
{
    if (!userSid || !outputPath) return 0;
    
    try {
        RegistryExportOptions options;
        options.exportPermissions = true;
        options.exportRecursive = true;
        
        auto result = RegistryOperations::ExportUserHive(userSid, outputPath, options);
        return result.success ? 1 : 0;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_ImportUserRegistry(
    const wchar_t* inputPath,
    const wchar_t* targetSid)
{
    if (!inputPath || !targetSid) return 0;
    
    try {
        auto result = RegistryOperations::ImportUserHive(inputPath, targetSid);
        return result.success ? 1 : 0;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_GetProfilePathFromRegistry(
    const wchar_t* sid,
    wchar_t* pathBuffer,
    int32_t bufferSize)
{
    if (!sid || !pathBuffer || bufferSize <= 0) return 0;
    
    try {
        auto path = RegistryOperations::GetProfilePath(sid);
        if (!path.has_value()) return 0;
        
        wcsncpy_s(pathBuffer, bufferSize, path->c_str(), _TRUNCATE);
        return 1;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_SetProfilePathInRegistry(
    const wchar_t* sid,
    const wchar_t* path)
{
    if (!sid || !path) return 0;
    
    try {
        auto result = RegistryOperations::SetProfilePath(sid, path);
        return result.success ? 1 : 0;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_RemoveProfileFromRegistry(
    const wchar_t* sid)
{
    if (!sid) return 0;
    
    try {
        auto result = RegistryOperations::RemoveProfileEntry(sid);
        return result.success ? 1 : 0;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_RemapSidInRegistry(
    const wchar_t* oldSid,
    const wchar_t* newSid)
{
    if (!oldSid || !newSid) return 0;
    
    try {
        // Open HKEY_USERS\<oldSid> and remap to newSid
        HKEY hKey = RegistryOperations::OpenKey(
            HKEY_USERS, 
            oldSid, 
            KEY_ALL_ACCESS);
        
        if (!hKey) return 0;
        
        auto result = RegistryOperations::RemapSidInRegistry(hKey, oldSid, newSid);
        ::RegCloseKey(hKey);
        
        return result.success ? 1 : 0;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_RegistryKeyExists(
    const wchar_t* keyPath)
{
    if (!keyPath) return 0;
    
    try {
        // Parse key path to get root and subkey
        std::wstring path(keyPath);
        size_t pos = path.find(L'\\');
        
        if (pos == std::wstring::npos) return 0;
        
        std::wstring root = path.substr(0, pos);
        std::wstring subkey = path.substr(pos + 1);
        
        auto hRoot = RegistryOperations::StringToHKey(root);
        if (!hRoot.has_value()) return 0;
        
        return RegistryOperations::KeyExists(hRoot.value(), subkey) ? 1 : 0;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) void __stdcall CoreApi_GetLastFileSystemError(
    wchar_t* buffer,
    int32_t bufferSize)
{
    if (!buffer || bufferSize <= 0) return;
    
    try {
        auto errorMsg = FileOperations::GetLastErrorString();
        wcsncpy_s(buffer, bufferSize, errorMsg.c_str(), _TRUNCATE);
    }
    catch (...) {
        buffer[0] = L'\0';
    }
}

} // extern "C"

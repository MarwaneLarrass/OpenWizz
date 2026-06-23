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
    if (!sourcePath || !destPath) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_CopyFile: sourcePath and destPath are required");
        return 0;
    }
    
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
        if (!result.success) {
            SetCoreApiInteropLastError(ERROR_GEN_FAILURE, result.errorMessage.empty() ? L"CoreApi_CopyFile failed" : result.errorMessage.c_str());
            return 0;
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        std::wstring error = L"CoreApi_CopyFile exception: ";
        const std::string what = ex.what();
        error.append(what.begin(), what.end());
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, error.c_str());
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_CopyDirectory(
    const wchar_t* sourcePath,
    const wchar_t* destPath,
    int32_t copyJunctions,
    void* progressCallback)
{
    if (!sourcePath || !destPath) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_CopyDirectory: sourcePath and destPath are required");
        return 0;
    }
    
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
        if (!result.success) {
            SetCoreApiInteropLastError(ERROR_GEN_FAILURE, result.errorMessage.empty() ? L"CoreApi_CopyDirectory failed" : result.errorMessage.c_str());
            return 0;
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        std::wstring error = L"CoreApi_CopyDirectory exception: ";
        const std::string what = ex.what();
        error.append(what.begin(), what.end());
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, error.c_str());
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_DeleteDirectory(
    const wchar_t* dirPath,
    int32_t deleteJunctions)
{
    if (!dirPath) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_DeleteDirectory: dirPath is required");
        return 0;
    }
    
    try {
        bool result = FileOperations::DeleteDirectoryRecursive(
            dirPath, 
            deleteJunctions != 0);

        if (!result) {
            SetCoreApiInteropLastError(ERROR_GEN_FAILURE, L"CoreApi_DeleteDirectory failed");
            return 0;
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        std::wstring error = L"CoreApi_DeleteDirectory exception: ";
        const std::string what = ex.what();
        error.append(what.begin(), what.end());
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, error.c_str());
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_MoveFile(
    const wchar_t* sourcePath,
    const wchar_t* destPath,
    int32_t replaceExisting)
{
    if (!sourcePath || !destPath) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_MoveFile: sourcePath and destPath are required");
        return 0;
    }
    
    try {
        bool result = FileOperations::MoveFileNative(
            sourcePath, 
            destPath, 
            replaceExisting != 0);

        if (!result) {
            SetCoreApiInteropLastError(ERROR_GEN_FAILURE, L"CoreApi_MoveFile failed");
            return 0;
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        std::wstring error = L"CoreApi_MoveFile exception: ";
        const std::string what = ex.what();
        error.append(what.begin(), what.end());
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, error.c_str());
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_IsJunctionPoint(
    const wchar_t* path)
{
    if (!path) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_IsJunctionPoint: path is required");
        return 0;
    }
    
    try {
        const int32_t exists = FileOperations::PathExists(path) ? 1 : 0;
        if (exists == 0) {
            SetCoreApiInteropLastError(ERROR_PATH_NOT_FOUND, L"CoreApi_IsJunctionPoint: path not found");
            return 0;
        }

        ClearCoreApiInteropLastError();
        return FileOperations::IsJunctionPoint(path) ? 1 : 0;
    }
    catch (const std::exception& ex) {
        std::wstring error = L"CoreApi_IsJunctionPoint exception: ";
        const std::string what = ex.what();
        error.append(what.begin(), what.end());
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, error.c_str());
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_PathExists(
    const wchar_t* path)
{
    if (!path) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_PathExists: path is required");
        return 0;
    }
    
    try {
        ClearCoreApiInteropLastError();
        return FileOperations::PathExists(path) ? 1 : 0;
    }
    catch (const std::exception& ex) {
        std::wstring error = L"CoreApi_PathExists exception: ";
        const std::string what = ex.what();
        error.append(what.begin(), what.end());
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, error.c_str());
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
    if (!userSid || !outputPath) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_ExportUserRegistry: userSid and outputPath are required");
        return 0;
    }
    
    try {
        RegistryExportOptions options;
        options.exportPermissions = true;
        options.exportRecursive = true;
        
        auto result = RegistryOperations::ExportUserHive(userSid, outputPath, options);
        if (!result.success) {
            SetCoreApiInteropLastError(ERROR_GEN_FAILURE, result.errorMessage.empty() ? L"CoreApi_ExportUserRegistry failed" : result.errorMessage.c_str());
            return 0;
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        std::wstring error = L"CoreApi_ExportUserRegistry exception: ";
        const std::string what = ex.what();
        error.append(what.begin(), what.end());
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, error.c_str());
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_ImportUserRegistry(
    const wchar_t* inputPath,
    const wchar_t* targetSid)
{
    if (!inputPath || !targetSid) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_ImportUserRegistry: inputPath and targetSid are required");
        return 0;
    }
    
    try {
        auto result = RegistryOperations::ImportUserHive(inputPath, targetSid);
        if (!result.success) {
            SetCoreApiInteropLastError(ERROR_GEN_FAILURE, result.errorMessage.empty() ? L"CoreApi_ImportUserRegistry failed" : result.errorMessage.c_str());
            return 0;
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        std::wstring error = L"CoreApi_ImportUserRegistry exception: ";
        const std::string what = ex.what();
        error.append(what.begin(), what.end());
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, error.c_str());
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_GetProfilePathFromRegistry(
    const wchar_t* sid,
    wchar_t* pathBuffer,
    int32_t bufferSize)
{
    if (!sid || !pathBuffer || bufferSize <= 0) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_GetProfilePathFromRegistry: sid/pathBuffer/bufferSize are invalid");
        return 0;
    }
    
    try {
        auto path = RegistryOperations::GetProfilePath(sid);
        if (!path.has_value()) {
            SetCoreApiInteropLastError(ERROR_FILE_NOT_FOUND, L"CoreApi_GetProfilePathFromRegistry: profile path not found");
            return 0;
        }
        
        wcsncpy_s(pathBuffer, bufferSize, path->c_str(), _TRUNCATE);
        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        std::wstring error = L"CoreApi_GetProfilePathFromRegistry exception: ";
        const std::string what = ex.what();
        error.append(what.begin(), what.end());
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, error.c_str());
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_SetProfilePathInRegistry(
    const wchar_t* sid,
    const wchar_t* path)
{
    if (!sid || !path) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_SetProfilePathInRegistry: sid and path are required");
        return 0;
    }
    
    try {
        auto result = RegistryOperations::SetProfilePath(sid, path);
        if (!result.success) {
            SetCoreApiInteropLastError(ERROR_GEN_FAILURE, result.errorMessage.empty() ? L"CoreApi_SetProfilePathInRegistry failed" : result.errorMessage.c_str());
            return 0;
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        std::wstring error = L"CoreApi_SetProfilePathInRegistry exception: ";
        const std::string what = ex.what();
        error.append(what.begin(), what.end());
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, error.c_str());
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_RemoveProfileFromRegistry(
    const wchar_t* sid)
{
    if (!sid) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_RemoveProfileFromRegistry: sid is required");
        return 0;
    }
    
    try {
        auto result = RegistryOperations::RemoveProfileEntry(sid);
        if (!result.success) {
            SetCoreApiInteropLastError(ERROR_GEN_FAILURE, result.errorMessage.empty() ? L"CoreApi_RemoveProfileFromRegistry failed" : result.errorMessage.c_str());
            return 0;
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        std::wstring error = L"CoreApi_RemoveProfileFromRegistry exception: ";
        const std::string what = ex.what();
        error.append(what.begin(), what.end());
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, error.c_str());
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_RemapSidInRegistry(
    const wchar_t* oldSid,
    const wchar_t* newSid)
{
    if (!oldSid || !newSid) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_RemapSidInRegistry: oldSid and newSid are required");
        return 0;
    }
    
    try {
        HKEY hKey = RegistryOperations::OpenKey(
            HKEY_USERS, 
            oldSid, 
            KEY_ALL_ACCESS);
        
        if (!hKey) {
            SetCoreApiInteropLastError(ERROR_FILE_NOT_FOUND, L"CoreApi_RemapSidInRegistry: source SID hive not found under HKEY_USERS");
            return 0;
        }
        
        auto result = RegistryOperations::RemapSidInRegistry(hKey, oldSid, newSid);
        ::RegCloseKey(hKey);

        if (!result.success) {
            SetCoreApiInteropLastError(ERROR_GEN_FAILURE, result.errorMessage.empty() ? L"CoreApi_RemapSidInRegistry failed" : result.errorMessage.c_str());
            return 0;
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        std::wstring error = L"CoreApi_RemapSidInRegistry exception: ";
        const std::string what = ex.what();
        error.append(what.begin(), what.end());
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, error.c_str());
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_RegistryKeyExists(
    const wchar_t* keyPath)
{
    if (!keyPath) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_RegistryKeyExists: keyPath is required");
        return 0;
    }
    
    try {
        std::wstring path(keyPath);
        size_t pos = path.find(L'\\');
        
        if (pos == std::wstring::npos) {
            SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_RegistryKeyExists: keyPath must include root and subkey");
            return 0;
        }
        
        std::wstring root = path.substr(0, pos);
        std::wstring subkey = path.substr(pos + 1);
        
        auto hRoot = RegistryOperations::StringToHKey(root);
        if (!hRoot.has_value()) {
            SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_RegistryKeyExists: unsupported registry root");
            return 0;
        }

        ClearCoreApiInteropLastError();
        return RegistryOperations::KeyExists(hRoot.value(), subkey) ? 1 : 0;
    }
    catch (const std::exception& ex) {
        std::wstring error = L"CoreApi_RegistryKeyExists exception: ";
        const std::string what = ex.what();
        error.append(what.begin(), what.end());
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, error.c_str());
        return 0;
    }
}

// =========================================================================
// Interop Error Handling
// =========================================================================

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

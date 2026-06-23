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
#include "../include/CoreApi.hpp"
#include <sddl.h>
#include <userenv.h>

#pragma comment(lib, "userenv.lib")

using namespace MigrationTool;

// External declaration for ACL repair function from CoreApiExports_Security.cpp
extern "C" int32_t __stdcall RepairProfileACLs_Nuclear_Simple(const wchar_t* profilePath, const wchar_t* targetUsername);

namespace {
/// <summary>
/// Helper function to get the real profile path from Windows registry
/// Falls back to C:\Users\username if registry lookup fails
/// </summary>
std::wstring GetRealProfilePath(const wchar_t* username) {
    if (!username || username[0] == L'\0') {
        return L"";
    }

    // First try to get the user's SID
    DWORD sidSize = 0;
    DWORD domainSize = 0;
    SID_NAME_USE sidType;
        
    // Get required buffer sizes
    LookupAccountNameW(nullptr, username, nullptr, &sidSize, nullptr, &domainSize, &sidType);
    if (sidSize == 0) {
        // Fallback to default path
        return std::wstring(L"C:\\Users\\") + username;
    }

    // Allocate buffers
    std::vector<BYTE> sidBuffer(sidSize);
    std::vector<wchar_t> domainBuffer(domainSize);
    PSID userSid = reinterpret_cast<PSID>(sidBuffer.data());

    if (!LookupAccountNameW(nullptr, username, userSid, &sidSize, 
                           domainBuffer.data(), &domainSize, &sidType)) {
        // Fallback to default path
        return std::wstring(L"C:\\Users\\") + username;
    }

    // Convert SID to string
    LPWSTR sidStringPtr = nullptr;
    if (!ConvertSidToStringSidW(userSid, &sidStringPtr)) {
        // Fallback to default path
        return std::wstring(L"C:\\Users\\") + username;
    }

    std::wstring sidString(sidStringPtr);
    LocalFree(sidStringPtr);
    sidStringPtr = nullptr;

    // Build registry key path: HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList\<SID>
    std::wstring regKeyPath = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList\\" + sidString;
        
    // Open registry key
    HKEY hKey = nullptr;
    LONG result = RegOpenKeyExW(HKEY_LOCAL_MACHINE, regKeyPath.c_str(), 0, KEY_READ, &hKey);
    if (result != ERROR_SUCCESS) {
        // Fallback to default path
        return std::wstring(L"C:\\Users\\") + username;
    }

    // Read ProfileImagePath value
    wchar_t profilePath[MAX_PATH] = {0};
    DWORD pathSize = sizeof(profilePath);
    DWORD valueType = 0;
        
    result = RegQueryValueExW(hKey, L"ProfileImagePath", nullptr, &valueType, 
                             reinterpret_cast<LPBYTE>(profilePath), &pathSize);
    RegCloseKey(hKey);
    hKey = nullptr;

    if (result != ERROR_SUCCESS || profilePath[0] == L'\0') {
        // Fallback to default path
        return std::wstring(L"C:\\Users\\") + username;
    }

    // Handle both REG_SZ and REG_EXPAND_SZ value types
    if (valueType == REG_EXPAND_SZ) {
        wchar_t expandedPath[MAX_PATH] = {0};
        DWORD expandedSize = ExpandEnvironmentStringsW(profilePath, expandedPath, MAX_PATH);
        if (expandedSize > 0 && expandedSize <= MAX_PATH) {
            return std::wstring(expandedPath);
        }
    }
        
    if (valueType == REG_SZ || valueType == REG_EXPAND_SZ) {
        return std::wstring(profilePath);
    }

    // Fallback to default path
    return std::wstring(L"C:\\Users\\") + username;
}

    /// <summary>
    /// Helper function to perform ACL repair after successful import
    /// Updates the result error message if ACL repair fails (as a warning)
    /// </summary>
    void PerformPostImportACLRepair(const wchar_t* destinationUser, ExportedResult* result) {
        if (!destinationUser || !result || !result->success) {
            return; // Don't repair if import failed
        }

        // Get the real profile path
        std::wstring realProfilePath = GetRealProfilePath(destinationUser);
        if (realProfilePath.empty()) {
            // ACL repair was skipped - set a warning in error message but keep success = 1
            wcsncpy_s(result->error.message, _countof(result->error.message),
                     L"Import succeeded but ACL repair skipped - profile path not found", _TRUNCATE);
            return;
        }

        // Call the ACL repair function
        int32_t repairResult = RepairProfileACLs_Nuclear_Simple(realProfilePath.c_str(), destinationUser);
        
        // Update error message based on repair outcome (for warnings)
        if (repairResult != 1) {
            // Repair failed - but don't fail the import, just warn
            wcsncpy_s(result->error.message, _countof(result->error.message),
                     L"Import succeeded but ACL repair failed - manual repair may be needed for login", _TRUNCATE);
        }
        // If repair succeeded, leave error.message empty (success case)
    }
}

namespace {
    void SyncInteropErrorFromResult(const ExportedResult& result, const wchar_t* fallbackMessage) {
        if (result.success != 0) {
            ClearCoreApiInteropLastError();
            return;
        }

        const int32_t code = (result.error.code != 0)
            ? result.error.code
            : static_cast<int32_t>(ERROR_GEN_FAILURE);

        if (result.error.message[0] != L'\0') {
            SetCoreApiInteropLastError(code, result.error.message);
        }
        else {
            SetCoreApiInteropLastError(code, fallbackMessage ? fallbackMessage : L"Operation failed");
        }
    }

    void FillUnhandledExceptionResult(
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

    class ScopedProgressCallbackReset {
    public:
        ScopedProgressCallbackReset(CoreApi* api, SimpleProgressCallback callback)
            : m_api(api)
        {
            if (m_api && callback) {
                m_api->SetProgressCallback([callback](const std::wstring& status, int percent) {
                    SafeInvokeProgressCallback(callback, status.c_str(), percent);
                });
            }
        }

        ~ScopedProgressCallbackReset() {
            if (m_api) {
                try {
                    m_api->SetProgressCallback(nullptr);
                }
                catch (...) {
                }
            }
        }

        ScopedProgressCallbackReset(const ScopedProgressCallbackReset&) = delete;
        ScopedProgressCallbackReset& operator=(const ScopedProgressCallbackReset&) = delete;

    private:
        CoreApi* m_api;
    };
}

namespace {
    void SetResultFailure(
        ExportedResult* result,
        int32_t errorCode,
        const wchar_t* message,
        const wchar_t* context)
    {
        if (!result) {
            return;
        }

        result->success = 0;
        result->error.code = errorCode;
        if (message) {
            wcsncpy_s(result->error.message, _countof(result->error.message), message, _TRUNCATE);
        }
        if (context) {
            wcsncpy_s(result->error.context, _countof(result->error.context), context, _TRUNCATE);
        }
    }

    bool TryGetCoreApi(
        void* handle,
        ExportedResult* result,
        const wchar_t* context,
        CoreApi*& api)
    {
        api = nullptr;
        if (!handle) {
            SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"Handle is null");
            SetResultFailure(result, static_cast<int32_t>(OwErrorCode::INVALID_PARAMETER), L"Handle is null", context);
            return false;
        }

        const auto* apiHandle = ToHandle(handle);
        if (!apiHandle || !apiHandle->get()) {
            SetCoreApiInteropLastError(ERROR_INVALID_HANDLE, L"Invalid API handle");
            SetResultFailure(result, static_cast<int32_t>(OwErrorCode::INVALID_PARAMETER), L"Invalid API handle", context);
            return false;
        }

        api = apiHandle->get();
        return true;
    }
}

extern "C" {

// =========================================================================
// Export Operations
// =========================================================================

/// <summary>
/// Export profile (basic version)
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_ExportProfile(
    void* handle,
    const wchar_t* username,
    const wchar_t* destinationPath,
    ExportedResult* result)
{
    if (!username || !destinationPath || !result) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_ExportProfile: invalid arguments");
        SetResultFailure(result, static_cast<int32_t>(OwErrorCode::INVALID_PARAMETER), L"Invalid arguments", L"CoreApi_ExportProfile");
        return 0;
    }

    memset(result, 0, sizeof(ExportedResult));

    try {
        CoreApi* api = nullptr;
        if (!TryGetCoreApi(handle, result, L"CoreApi_ExportProfile", api)) {
            return 0;
        }

        auto owResult = api->StartExport(username, destinationPath);
        ConvertResult(owResult, result);
        SyncInteropErrorFromResult(*result, L"CoreApi_ExportProfile failed");
        return 1;
    }
    catch (const std::exception& ex) {
        FillUnhandledExceptionResult(result, L"CoreApi_ExportProfile", &ex);
        return 0;
    }
    catch (...) {
        FillUnhandledExceptionResult(result, L"CoreApi_ExportProfile");
        return 0;
    }
}

/// <summary>
/// Export profile with extended options
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_ExportProfileEx(
    void* handle,
    const wchar_t* username,
    const wchar_t* destinationPath,
    const ExportedExportOptions* options,
    ExportedResult* result)
{
    if (!username || !destinationPath || !result) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_ExportProfileEx: invalid arguments");
        SetResultFailure(result, static_cast<int32_t>(OwErrorCode::INVALID_PARAMETER), L"Invalid arguments", L"CoreApi_ExportProfileEx");
        return 0;
    }

    memset(result, 0, sizeof(ExportedResult));

    try {
        CoreApi* api = nullptr;
        if (!TryGetCoreApi(handle, result, L"CoreApi_ExportProfileEx", api)) {
            return 0;
        }

        auto exportOpts = ConvertToExportOptions(
            reinterpret_cast<const ExportOptionsData*>(options));
        auto owResult = api->StartExport(username, destinationPath, exportOpts);
        ConvertResult(owResult, result);
        SyncInteropErrorFromResult(*result, L"CoreApi_ExportProfileEx failed");
        return 1;
    }
    catch (const std::exception& ex) {
        FillUnhandledExceptionResult(result, L"CoreApi_ExportProfileEx", &ex);
        return 0;
    }
    catch (...) {
        FillUnhandledExceptionResult(result, L"CoreApi_ExportProfileEx");
        return 0;
    }
}

/// <summary>
/// Export profile with progress callback
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_ExportProfileWithProgress(
    void* handle,
    const wchar_t* username,
    const wchar_t* destinationPath,
    SimpleProgressCallback progressCallback,
    ExportedResult* result)
{
    if (!username || !destinationPath || !result) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_ExportProfileWithProgress: invalid arguments");
        SetResultFailure(result, static_cast<int32_t>(OwErrorCode::INVALID_PARAMETER), L"Invalid arguments", L"CoreApi_ExportProfileWithProgress");
        return 0;
    }

    memset(result, 0, sizeof(ExportedResult));

    try {
        CoreApi* api = nullptr;
        if (!TryGetCoreApi(handle, result, L"CoreApi_ExportProfileWithProgress", api)) {
            return 0;
        }

        ScopedProgressCallbackReset callbackScope(api, progressCallback);

        auto owResult = api->StartExport(username, destinationPath);
        ConvertResult(owResult, result);
        SyncInteropErrorFromResult(*result, L"CoreApi_ExportProfileWithProgress failed");
        return 1;
    }
    catch (const std::exception& ex) {
        FillUnhandledExceptionResult(result, L"CoreApi_ExportProfileWithProgress", &ex);
        return 0;
    }
    catch (...) {
        FillUnhandledExceptionResult(result, L"CoreApi_ExportProfileWithProgress");
        return 0;
    }
}

/// <summary>
/// Export profile with password protection
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_ExportProfileWithPassword(
    void* handle,
    const wchar_t* username,
    const wchar_t* destinationPath,
    const wchar_t* password,
    ExportedResult* result)
{
    if (!username || !destinationPath || !result) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_ExportProfileWithPassword: invalid arguments");
        SetResultFailure(result, static_cast<int32_t>(OwErrorCode::INVALID_PARAMETER), L"Invalid arguments", L"CoreApi_ExportProfileWithPassword");
        return 0;
    }

    memset(result, 0, sizeof(ExportedResult));

    try {
        CoreApi* api = nullptr;
        if (!TryGetCoreApi(handle, result, L"CoreApi_ExportProfileWithPassword", api)) {
            return 0;
        }

        ExportOptions opts;
        opts.password = password ? password : L"";
        auto owResult = api->StartExport(username, destinationPath, opts);
        ConvertResult(owResult, result);
        SyncInteropErrorFromResult(*result, L"CoreApi_ExportProfileWithPassword failed");
        return 1;
    }
    catch (const std::exception& ex) {
        FillUnhandledExceptionResult(result, L"CoreApi_ExportProfileWithPassword", &ex);
        return 0;
    }
    catch (...) {
        FillUnhandledExceptionResult(result, L"CoreApi_ExportProfileWithPassword");
        return 0;
    }
}

/// <summary>
/// Export profile with password and progress
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_ExportProfileWithPasswordAndProgress(
    void* handle,
    const wchar_t* username,
    const wchar_t* destinationPath,
    const wchar_t* password,
    SimpleProgressCallback progressCallback,
    ExportedResult* result)
{
    if (!username || !destinationPath || !result) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_ExportProfileWithPasswordAndProgress: invalid arguments");
        SetResultFailure(result, static_cast<int32_t>(OwErrorCode::INVALID_PARAMETER), L"Invalid arguments", L"CoreApi_ExportProfileWithPasswordAndProgress");
        return 0;
    }

    memset(result, 0, sizeof(ExportedResult));

    try {
        CoreApi* api = nullptr;
        if (!TryGetCoreApi(handle, result, L"CoreApi_ExportProfileWithPasswordAndProgress", api)) {
            return 0;
        }

        ScopedProgressCallbackReset callbackScope(api, progressCallback);

        ExportOptions opts;
        opts.password = password ? password : L"";
        auto owResult = api->StartExport(username, destinationPath, opts);

        ConvertResult(owResult, result);
        SyncInteropErrorFromResult(*result, L"CoreApi_ExportProfileWithPasswordAndProgress failed");
        return 1;
    }
    catch (const std::exception& ex) {
        FillUnhandledExceptionResult(result, L"CoreApi_ExportProfileWithPasswordAndProgress", &ex);
        return 0;
    }
    catch (...) {
        FillUnhandledExceptionResult(result, L"CoreApi_ExportProfileWithPasswordAndProgress");
        return 0;
    }
}

/// <summary>
/// Export profile with password, progress, and fullCopy flag
/// This is the most complete export entry point (v3.1+)
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_ExportProfileFullEx(
    void* handle,
    const wchar_t* username,
    const wchar_t* destinationPath,
    const wchar_t* password,
    int32_t fullCopy,
    SimpleProgressCallback progressCallback,
    ExportedResult* result)
{
    if (!username || !destinationPath || !result) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_ExportProfileFullEx: invalid arguments");
        SetResultFailure(result, static_cast<int32_t>(OwErrorCode::INVALID_PARAMETER), L"Invalid arguments", L"CoreApi_ExportProfileFullEx");
        return 0;
    }

    memset(result, 0, sizeof(ExportedResult));

    try {
        CoreApi* api = nullptr;
        if (!TryGetCoreApi(handle, result, L"CoreApi_ExportProfileFullEx", api)) {
            return 0;
        }

        ScopedProgressCallbackReset callbackScope(api, progressCallback);

        ExportOptions opts;
        opts.password = password ? password : L"";
        opts.fullCopy = fullCopy != 0;
        auto owResult = api->StartExport(username, destinationPath, opts);

        ConvertResult(owResult, result);
        SyncInteropErrorFromResult(*result, L"CoreApi_ExportProfileFullEx failed");
        return 1;
    }
    catch (const std::exception& ex) {
        FillUnhandledExceptionResult(result, L"CoreApi_ExportProfileFullEx", &ex);
        return 0;
    }
    catch (...) {
        FillUnhandledExceptionResult(result, L"CoreApi_ExportProfileFullEx");
        return 0;
    }
}

// =========================================================================
// Import Operations
// =========================================================================

/// <summary>
/// Import profile (basic version)
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_ImportProfile(
    void* handle,
    const wchar_t* archivePath,
    const wchar_t* destinationUser,
    ExportedResult* result)
{
    if (!archivePath || !destinationUser || !result) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_ImportProfile: invalid arguments");
        SetResultFailure(result, static_cast<int32_t>(OwErrorCode::INVALID_PARAMETER), L"Invalid arguments", L"CoreApi_ImportProfile");
        return 0;
    }

    memset(result, 0, sizeof(ExportedResult));

    try {
        CoreApi* api = nullptr;
        if (!TryGetCoreApi(handle, result, L"CoreApi_ImportProfile", api)) {
            return 0;
        }

        auto owResult = api->StartImport(archivePath, destinationUser);
        ConvertResult(owResult, result);

        PerformPostImportACLRepair(destinationUser, result);
        SyncInteropErrorFromResult(*result, L"CoreApi_ImportProfile failed");
        return 1;
    }
    catch (const std::exception& ex) {
        FillUnhandledExceptionResult(result, L"CoreApi_ImportProfile", &ex);
        return 0;
    }
    catch (...) {
        FillUnhandledExceptionResult(result, L"CoreApi_ImportProfile");
        return 0;
    }
}

/// <summary>
/// Import profile with extended options
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_ImportProfileEx(
    void* handle,
    const wchar_t* archivePath,
    const wchar_t* destinationUser,
    const ExportedImportOptions* options,
    ExportedResult* result)
{
    if (!archivePath || !destinationUser || !result) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_ImportProfileEx: invalid arguments");
        SetResultFailure(result, static_cast<int32_t>(OwErrorCode::INVALID_PARAMETER), L"Invalid arguments", L"CoreApi_ImportProfileEx");
        return 0;
    }

    memset(result, 0, sizeof(ExportedResult));

    try {
        CoreApi* api = nullptr;
        if (!TryGetCoreApi(handle, result, L"CoreApi_ImportProfileEx", api)) {
            return 0;
        }

        auto importOpts = ConvertToImportOptions(
            reinterpret_cast<const ImportOptionsData*>(options));
        auto owResult = api->StartImport(archivePath, destinationUser, importOpts);
        ConvertResult(owResult, result);

        PerformPostImportACLRepair(destinationUser, result);
        SyncInteropErrorFromResult(*result, L"CoreApi_ImportProfileEx failed");
        return 1;
    }
    catch (const std::exception& ex) {
        FillUnhandledExceptionResult(result, L"CoreApi_ImportProfileEx", &ex);
        return 0;
    }
    catch (...) {
        FillUnhandledExceptionResult(result, L"CoreApi_ImportProfileEx");
        return 0;
    }
}

/// <summary>
/// Import profile with progress callback
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_ImportProfileWithProgress(
    void* handle,
    const wchar_t* archivePath,
    const wchar_t* destinationUser,
    SimpleProgressCallback progressCallback,
    ExportedResult* result)
{
    if (!archivePath || !destinationUser || !result) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_ImportProfileWithProgress: invalid arguments");
        SetResultFailure(result, static_cast<int32_t>(OwErrorCode::INVALID_PARAMETER), L"Invalid arguments", L"CoreApi_ImportProfileWithProgress");
        return 0;
    }

    memset(result, 0, sizeof(ExportedResult));

    try {
        CoreApi* api = nullptr;
        if (!TryGetCoreApi(handle, result, L"CoreApi_ImportProfileWithProgress", api)) {
            return 0;
        }

        ScopedProgressCallbackReset callbackScope(api, progressCallback);

        auto owResult = api->StartImport(archivePath, destinationUser);

        ConvertResult(owResult, result);
        PerformPostImportACLRepair(destinationUser, result);
        SyncInteropErrorFromResult(*result, L"CoreApi_ImportProfileWithProgress failed");
        return 1;
    }
    catch (const std::exception& ex) {
        FillUnhandledExceptionResult(result, L"CoreApi_ImportProfileWithProgress", &ex);
        return 0;
    }
    catch (...) {
        FillUnhandledExceptionResult(result, L"CoreApi_ImportProfileWithProgress");
        return 0;
    }
}

/// <summary>
/// Import profile with password
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_ImportProfileWithPassword(
    void* handle,
    const wchar_t* archivePath,
    const wchar_t* destinationUser,
    const wchar_t* password,
    ExportedResult* result)
{
    if (!archivePath || !destinationUser || !result) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_ImportProfileWithPassword: invalid arguments");
        SetResultFailure(result, static_cast<int32_t>(OwErrorCode::INVALID_PARAMETER), L"Invalid arguments", L"CoreApi_ImportProfileWithPassword");
        return 0;
    }

    memset(result, 0, sizeof(ExportedResult));

    try {
        CoreApi* api = nullptr;
        if (!TryGetCoreApi(handle, result, L"CoreApi_ImportProfileWithPassword", api)) {
            return 0;
        }

        ImportOptions opts;
        opts.password = password ? password : L"";
        auto owResult = api->StartImport(archivePath, destinationUser, opts);
        ConvertResult(owResult, result);

        PerformPostImportACLRepair(destinationUser, result);
        SyncInteropErrorFromResult(*result, L"CoreApi_ImportProfileWithPassword failed");
        return 1;
    }
    catch (const std::exception& ex) {
        FillUnhandledExceptionResult(result, L"CoreApi_ImportProfileWithPassword", &ex);
        return 0;
    }
    catch (...) {
        FillUnhandledExceptionResult(result, L"CoreApi_ImportProfileWithPassword");
        return 0;
    }
}

/// <summary>
/// Import profile with password and progress
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_ImportProfileWithPasswordAndProgress(
    void* handle,
    const wchar_t* archivePath,
    const wchar_t* destinationUser,
    const wchar_t* password,
    SimpleProgressCallback progressCallback,
    ExportedResult* result)
{
    if (!archivePath || !destinationUser || !result) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_ImportProfileWithPasswordAndProgress: invalid arguments");
        SetResultFailure(result, static_cast<int32_t>(OwErrorCode::INVALID_PARAMETER), L"Invalid arguments", L"CoreApi_ImportProfileWithPasswordAndProgress");
        return 0;
    }

    memset(result, 0, sizeof(ExportedResult));

    try {
        CoreApi* api = nullptr;
        if (!TryGetCoreApi(handle, result, L"CoreApi_ImportProfileWithPasswordAndProgress", api)) {
            return 0;
        }

        ScopedProgressCallbackReset callbackScope(api, progressCallback);

        ImportOptions opts;
        opts.password = password ? password : L"";
        auto owResult = api->StartImport(archivePath, destinationUser, opts);

        ConvertResult(owResult, result);
        PerformPostImportACLRepair(destinationUser, result);
        SyncInteropErrorFromResult(*result, L"CoreApi_ImportProfileWithPasswordAndProgress failed");
        return 1;
    }
    catch (const std::exception& ex) {
        FillUnhandledExceptionResult(result, L"CoreApi_ImportProfileWithPasswordAndProgress", &ex);
        return 0;
    }
    catch (...) {
        FillUnhandledExceptionResult(result, L"CoreApi_ImportProfileWithPasswordAndProgress");
        return 0;
    }
}

/// <summary>
/// Import profile with archive password, account password, and progress callback.
/// accountPassword is the Windows session password for the newly created account.
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_ImportProfileFull(
    void* handle,
    const wchar_t* archivePath,
    const wchar_t* destinationUser,
    const wchar_t* password,
    const wchar_t* accountPassword,
    SimpleProgressCallback progressCallback,
    ExportedResult* result)
{
    if (!archivePath || !destinationUser || !result) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_ImportProfileFull: invalid arguments");
        SetResultFailure(result, static_cast<int32_t>(OwErrorCode::INVALID_PARAMETER), L"Invalid arguments", L"CoreApi_ImportProfileFull");
        return 0;
    }

    memset(result, 0, sizeof(ExportedResult));

    try {
        CoreApi* api = nullptr;
        if (!TryGetCoreApi(handle, result, L"CoreApi_ImportProfileFull", api)) {
            return 0;
        }

        ScopedProgressCallbackReset callbackScope(api, progressCallback);

        ImportOptions opts;
        opts.password = password ? password : L"";
        opts.accountPassword = accountPassword ? accountPassword : L"";
        auto owResult = api->StartImport(archivePath, destinationUser, opts);

        ConvertResult(owResult, result);
        PerformPostImportACLRepair(destinationUser, result);
        SyncInteropErrorFromResult(*result, L"CoreApi_ImportProfileFull failed");
        return 1;
    }
    catch (const std::exception& ex) {
        FillUnhandledExceptionResult(result, L"CoreApi_ImportProfileFull", &ex);
        return 0;
    }
    catch (...) {
        FillUnhandledExceptionResult(result, L"CoreApi_ImportProfileFull");
        return 0;
    }
}

// =========================================================================
// Options Initialization
// =========================================================================

/// <summary>
/// Initialize export options with defaults
/// </summary>
__declspec(dllexport) void __stdcall CoreApi_InitExportOptions(
    ExportedExportOptions* options)
{
    if (!options) return;
    
    memset(options, 0, sizeof(ExportedExportOptions));
    options->includeDocuments = 1;
    options->includeDesktop = 1;
    options->includeDownloads = 1;
    options->includePictures = 1;
    options->includeVideos = 1;
    options->includeMusic = 1;
    options->includeAppDataRoaming = 1;
    options->includeAppDataLocal = 1;
    options->includeAppDataLocalLow = 1;
    options->includeContacts = 1;
    options->includeSavedGames = 1;
    options->includeLinks = 1;
    options->includeSearches = 1;
    options->includeRegistry = 1;
    options->compressOutput = 1;
}

/// <summary>
/// Initialize import options with defaults
/// </summary>
__declspec(dllexport) void __stdcall CoreApi_InitImportOptions(
    ExportedImportOptions* options)
{
    if (!options) return;
    
    memset(options, 0, sizeof(ExportedImportOptions));
    options->restoreDocuments = 1;
    options->restoreDesktop = 1;
    options->restoreDownloads = 1;
    options->restoreAppData = 1;
    options->restoreRegistry = 0;
    options->overwriteExisting = 0;
}

} // extern "C"

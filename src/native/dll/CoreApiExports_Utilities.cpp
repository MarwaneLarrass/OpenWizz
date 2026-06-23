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

using namespace MigrationTool;

extern "C" {

// =========================================================================
// Version Management
// =========================================================================

/// <summary>
/// Get API version string
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_GetVersion(
    wchar_t* buffer,
    int32_t bufferSize)
{
    if (!buffer || bufferSize < 1) return 0;
    
    try {
        constexpr const wchar_t* version = L"4.0.0-net10-cpp20";
        wcsncpy_s(buffer, bufferSize, version, _TRUNCATE);
        return 1;
    }
    catch (...) {
        return 0;
    }
}

/// <summary>
/// Get detailed version information
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_GetVersionInfo(
    wchar_t* version,
    int32_t versionSize,
    wchar_t* buildDate,
    int32_t buildDateSize,
    int32_t* majorVersion,
    int32_t* minorVersion,
    int32_t* patchVersion)
{
    if (!version || versionSize < 1) return 0;
    
    try {
        // Version string
        constexpr const wchar_t* versionStr = L"4.0.0";
        wcsncpy_s(version, versionSize, versionStr, _TRUNCATE);
        
        // Build date
        if (buildDate && buildDateSize > 0) {
            // Convert __DATE__ and __TIME__ macros to wide string
            const char* dateTimeStr = __DATE__ " " __TIME__;
            size_t convertedChars = 0;
            mbstowcs_s(&convertedChars, buildDate, buildDateSize, dateTimeStr, _TRUNCATE);
        }
        
        // Version components
        if (majorVersion) *majorVersion = 4;
        if (minorVersion) *minorVersion = 0;
        if (patchVersion) *patchVersion = 0;
        
        return 1;
    }
    catch (...) {
        return 0;
    }
}

/// <summary>
/// Get API capabilities flags
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_GetCapabilities() {
    try {
        constexpr int32_t capabilities =
            (1 << 0) |  // Profile export
            (1 << 1) |  // Profile import
            (1 << 2) |  // Progress callbacks
            (1 << 3) |  // Password protection
            (1 << 4) |  // User account management
            (1 << 5) |  // Registry operations
            (1 << 6) |  // Native C++ performance
            (1 << 7) |  // Multi-threading
            (1 << 8);   // Compression support
        
        return capabilities;
    }
    catch (...) {
        return 0;
    }
}

// =========================================================================
// Profile Cache Management
// =========================================================================

/// <summary>
/// Refresh profile cache
/// </summary>
__declspec(dllexport) void __stdcall CoreApi_RefreshProfiles(void* handle) {
    if (!handle) return;
    
    try {
        const auto* apiHandle = ToHandle(handle);
        if (!apiHandle || !apiHandle->get()) return;
        
        GetProfileCache().profiles = apiHandle->get()->ScanProfiles();
        GetProfileCache().cached = true;
    }
    catch (...) {
        GetProfileCache().cached = false;
    }
}

/// <summary>
/// Clear profile cache
/// </summary>
__declspec(dllexport) void __stdcall CoreApi_ClearProfileCache() {
    try {
        GetProfileCache().profiles.clear();
        GetProfileCache().cached = false;
    }
    catch (...) {
        // Silent failure
    }
}

/// <summary>
/// Check if profiles are cached
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_IsProfilesCached() {
    try {
        return GetProfileCache().cached ? 1 : 0;
    }
    catch (...) {
        return 0;
    }
}

// =========================================================================
// Diagnostic Functions
// =========================================================================

/// <summary>
/// Get last error code
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_GetLastError() {
    try {
        const int32_t interopCode = GetCoreApiInteropLastErrorCode();
        if (interopCode != ERROR_SUCCESS) {
            return interopCode;
        }

        return static_cast<int32_t>(GetLastError());
    }
    catch (...) {
        return static_cast<int32_t>(ERROR_GEN_FAILURE);
    }
}

/// <summary>
/// Get last error message
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_GetLastErrorMessage(
    wchar_t* buffer,
    int32_t bufferSize)
{
    if (!buffer || bufferSize < 1) return 0;
    
    try {
        const wchar_t* interopMessage = GetCoreApiInteropLastErrorMessage();
        const int32_t interopCode = GetCoreApiInteropLastErrorCode();
        if (interopCode != ERROR_SUCCESS && interopMessage && interopMessage[0] != L'\0') {
            wcsncpy_s(buffer, bufferSize, interopMessage, _TRUNCATE);
            return 1;
        }

        const DWORD errorCode = GetLastError();
        
        LPWSTR lpMsgBuf = nullptr;
        const DWORD result = FormatMessageW(
            FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM,
            nullptr,
            errorCode,
            MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
            reinterpret_cast<LPWSTR>(&lpMsgBuf),
            0,
            nullptr);
        
        if (result > 0 && lpMsgBuf) {
            wcsncpy_s(buffer, bufferSize, lpMsgBuf, _TRUNCATE);
            LocalFree(lpMsgBuf);
            return 1;
        }
        
        swprintf_s(buffer, bufferSize, L"Error code: %lu", errorCode);
        return 1;
    }
    catch (...) {
        return 0;
    }
}

/// <summary>
/// Check if running with administrator privileges
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_IsElevated() {
    try {
        HANDLE hToken = nullptr;
        
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) {
            return 0;
        }
        
        TOKEN_ELEVATION elevation{};
        DWORD size = sizeof(TOKEN_ELEVATION);
        
        if (!GetTokenInformation(hToken, TokenElevation, &elevation, size, &size)) {
            CloseHandle(hToken);
            return 0;
        }
        
        CloseHandle(hToken);
        return elevation.TokenIsElevated ? 1 : 0;
    }
    catch (...) {
        return 0;
    }
}

/// <summary>
/// Get system information
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_GetSystemInfo(
    wchar_t* osVersion,
    int32_t osVersionSize,
    int32_t* processorCount,
    int64_t* totalMemory)
{
    if (!osVersion || osVersionSize < 1) return 0;
    
    try {
        // OS Version
        OSVERSIONINFOEXW osvi{};
        osvi.dwOSVersionInfoSize = sizeof(OSVERSIONINFOEXW);
        
        #pragma warning(push)
        #pragma warning(disable: 4996)  // GetVersionEx is deprecated
        if (GetVersionExW(reinterpret_cast<LPOSVERSIONINFOW>(&osvi))) {
            swprintf_s(osVersion, osVersionSize, L"Windows %lu.%lu.%lu",
                      osvi.dwMajorVersion, osvi.dwMinorVersion, osvi.dwBuildNumber);
        }
        #pragma warning(pop)
        
        // Processor count
        if (processorCount) {
            SYSTEM_INFO sysInfo{};
            GetSystemInfo(&sysInfo);
            *processorCount = static_cast<int32_t>(sysInfo.dwNumberOfProcessors);
        }
        
        // Total memory
        if (totalMemory) {
            MEMORYSTATUSEX memStatus{};
            memStatus.dwLength = sizeof(MEMORYSTATUSEX);
            if (GlobalMemoryStatusEx(&memStatus)) {
                *totalMemory = static_cast<int64_t>(memStatus.ullTotalPhys);
            }
        }
        
        return 1;
    }
    catch (...) {
        return 0;
    }
}

// =========================================================================
// Performance Monitoring
// =========================================================================

/// <summary>
/// Get current memory usage
/// </summary>
__declspec(dllexport) int64_t __stdcall CoreApi_GetMemoryUsage() {
    try {
        PROCESS_MEMORY_COUNTERS_EX pmc{};
        pmc.cb = sizeof(PROCESS_MEMORY_COUNTERS_EX);
        
        if (GetProcessMemoryInfo(GetCurrentProcess(),
                                 reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc),
                                 sizeof(pmc)))
        {
            return static_cast<int64_t>(pmc.WorkingSetSize);
        }
        
        return 0;
    }
    catch (...) {
        return 0;
    }
}

/// <summary>
/// Get CPU usage percentage
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_GetCpuUsage() {
    try {
        FILETIME ftIdle, ftKernel, ftUser;
        
        static bool firstCall = true;
        static ULARGE_INTEGER prevIdle, prevKernel, prevUser;
        
        if (!GetSystemTimes(&ftIdle, &ftKernel, &ftUser)) {
            return 0;
        }
        
        ULARGE_INTEGER idle, kernel, user;
        idle.LowPart = ftIdle.dwLowDateTime;
        idle.HighPart = ftIdle.dwHighDateTime;
        kernel.LowPart = ftKernel.dwLowDateTime;
        kernel.HighPart = ftKernel.dwHighDateTime;
        user.LowPart = ftUser.dwLowDateTime;
        user.HighPart = ftUser.dwHighDateTime;
        
        if (firstCall) {
            prevIdle = idle;
            prevKernel = kernel;
            prevUser = user;
            firstCall = false;
            return 0;
        }
        
        const ULONGLONG idleDiff = idle.QuadPart - prevIdle.QuadPart;
        const ULONGLONG kernelDiff = kernel.QuadPart - prevKernel.QuadPart;
        const ULONGLONG userDiff = user.QuadPart - prevUser.QuadPart;
        const ULONGLONG totalDiff = kernelDiff + userDiff;
        
        prevIdle = idle;
        prevKernel = kernel;
        prevUser = user;
        
        if (totalDiff == 0) return 0;
        
        const int32_t usage = static_cast<int32_t>(
            ((totalDiff - idleDiff) * 100) / totalDiff);
        
        return usage;
    }
    catch (...) {
        return 0;
    }
}

// =========================================================================
// String Utilities
// =========================================================================

/// <summary>
/// Convert UTF-8 to wide string
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_Utf8ToWide(
    const char* utf8,
    wchar_t* wide,
    int32_t wideSize)
{
    if (!utf8 || !wide || wideSize < 1) return 0;
    
    try {
        const int result = MultiByteToWideChar(
            CP_UTF8, 0, utf8, -1, wide, wideSize);
        return result > 0 ? 1 : 0;
    }
    catch (...) {
        return 0;
    }
}

/// <summary>
/// Convert wide string to UTF-8
/// </summary>
__declspec(dllexport) int32_t __stdcall CoreApi_WideToUtf8(
    const wchar_t* wide,
    char* utf8,
    int32_t utf8Size)
{
    if (!wide || !utf8 || utf8Size < 1) return 0;
    
    try {
        const int result = WideCharToMultiByte(
            CP_UTF8, 0, wide, -1, utf8, utf8Size, nullptr, nullptr);
        return result > 0 ? 1 : 0;
    }
    catch (...) {
        return 0;
    }
}

// =========================================================================
// Logging (Simple)
// =========================================================================

/// <summary>
/// Enable/disable debug logging
/// </summary>
__declspec(dllexport) void __stdcall CoreApi_SetDebugLogging(int32_t enabled) {
    try {
        // TODO: Implement logging configuration
        static_cast<void>(enabled);
    }
    catch (...) {
        // Silent failure
    }
}

/// <summary>
/// Write debug message
/// </summary>
__declspec(dllexport) void __stdcall CoreApi_WriteDebugMessage(
    const wchar_t* message)
{
    if (!message) return;
    
    try {
        OutputDebugStringW(message);
        OutputDebugStringW(L"\n");
    }
    catch (...) {
        // Silent failure
    }
}

} // extern "C"

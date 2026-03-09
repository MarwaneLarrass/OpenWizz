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
#include "CoreApiExports_Security_Internal.hpp"
#include "../include/CoreAPI_Advanced.hpp"
#include <bcrypt.h>
#include <chrono>
#include <filesystem>
#include <array>
#include <vector>
#include <functional>
#include <sddl.h>
#include <aclapi.h>
#include <SetupAPI.h>
#include <devguid.h>

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "setupapi.lib")

namespace fs = std::filesystem;

// ============================================================================
// Security Engine Implementation
// ============================================================================

namespace {

/// Securely zero memory (prevents compiler optimization)
void SecureZeroInternal(void* buffer, size_t length) noexcept {
    if (buffer && length > 0) {
        SecureZeroMemory(buffer, length);
    }
}

/// Generate cryptographically secure random bytes
bool GenerateRandomBytes(uint8_t* buffer, size_t length) noexcept {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    NTSTATUS status = BCryptOpenAlgorithmProvider(&hAlg, 
        BCRYPT_RNG_ALGORITHM, nullptr, 0);
    
    if (!BCRYPT_SUCCESS(status)) return false;
    
    status = BCryptGenRandom(hAlg, buffer, static_cast<ULONG>(length), 0);
    BCryptCloseAlgorithmProvider(hAlg, 0);
    
    return BCRYPT_SUCCESS(status);
}

/// Constant-time comparison to prevent timing attacks
bool ConstantTimeCompare(const uint8_t* a, const uint8_t* b, size_t length) noexcept {
    uint8_t result = 0;
    for (size_t i = 0; i < length; ++i) {
        result |= a[i] ^ b[i];
    }
    return result == 0;
}

} // anonymous namespace

// ============================================================================
// Exported Functions
// ============================================================================

extern "C" {

// ----------------------------------------------------------------------------
// Security: Password Hashing (PBKDF2-SHA256 via BCrypt)
// ----------------------------------------------------------------------------

__declspec(dllexport) int32_t __stdcall OW_Security_HashPassword(
    const wchar_t* password,
    const uint8_t* salt,
    int32_t saltLength,
    int32_t memoryCostKB,
    int32_t timeCost,
    int32_t parallelism,
    OW_PasswordHashResult* result)
{
    if (!password || !result) return 0;
    
    std::memset(result, 0, sizeof(*result));
    
    // Generate salt if not provided
    std::array<uint8_t, 32> generatedSalt{};
    const uint8_t* actualSalt = salt;
    int32_t actualSaltLen = saltLength;
    
    if (!salt || saltLength <= 0) {
        if (!GenerateRandomBytes(generatedSalt.data(), 32)) {
            wcscpy_s(result->errorMessage, L"Failed to generate random salt");
            return 0;
        }
        actualSalt = generatedSalt.data();
        actualSaltLen = 32;
    }
    
    // Convert password to UTF-8
    std::array<char, 256> utf8Password{};
    int utf8Len = WideCharToMultiByte(CP_UTF8, 0, password, -1, 
        utf8Password.data(), static_cast<int>(utf8Password.size() - 1), nullptr, nullptr);
    
    if (utf8Len <= 0) {
        wcscpy_s(result->errorMessage, L"Failed to convert password to UTF-8");
        return 0;
    }
    
    // Use BCrypt PBKDF2
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    NTSTATUS status = BCryptOpenAlgorithmProvider(&hAlg, 
        BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG);
    
    if (!BCRYPT_SUCCESS(status)) {
        wcscpy_s(result->errorMessage, L"Failed to open BCrypt algorithm");
        return 0;
    }
    
    // Calculate iterations from timeCost (default: 100000)
    uint32_t iterations = (timeCost > 0) ? static_cast<uint32_t>(timeCost * 10000) : 100000;
    
    // Derive key using PBKDF2
    status = BCryptDeriveKeyPBKDF2(
        hAlg,
        reinterpret_cast<PUCHAR>(utf8Password.data()),
        static_cast<ULONG>(utf8Len - 1),  // Exclude null terminator
        const_cast<PUCHAR>(actualSalt),
        static_cast<ULONG>(actualSaltLen),
        iterations,
        result->hash,
        32,  // 256-bit output
        0);
    
    BCryptCloseAlgorithmProvider(hAlg, 0);
    
    // Securely clear password from memory
    SecureZeroInternal(utf8Password.data(), utf8Password.size());
    
    if (BCRYPT_SUCCESS(status)) {
        std::memcpy(result->salt, actualSalt, std::min(static_cast<size_t>(actualSaltLen), sizeof(result->salt)));
        result->hashLength = 32;
        result->saltLength = actualSaltLen;
        result->memoryCostKB = memoryCostKB > 0 ? memoryCostKB : 65536;
        result->timeCost = timeCost > 0 ? timeCost : 10;
        result->parallelism = parallelism > 0 ? parallelism : 4;
        result->success = 1;
        return 1;
    }
    
    wcscpy_s(result->errorMessage, L"PBKDF2 derivation failed");
    return 0;
}

__declspec(dllexport) int32_t __stdcall OW_Security_VerifyPassword(
    const wchar_t* password,
    const uint8_t* storedHash,
    int32_t hashLength,
    const uint8_t* salt,
    int32_t saltLength,
    OW_PasswordVerifyResult* result)
{
    if (!password || !storedHash || !salt || !result) return 0;
    
    std::memset(result, 0, sizeof(*result));
    
    auto startTime = std::chrono::high_resolution_clock::now();
    
    // Hash the provided password with the same salt
    OW_PasswordHashResult hashResult{};
    int32_t hashSuccess = OW_Security_HashPassword(
        password, salt, saltLength, 0, 10, 0, &hashResult);
    
    auto endTime = std::chrono::high_resolution_clock::now();
    result->verificationTimeNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
        endTime - startTime).count();
    
    if (!hashSuccess) {
        wcscpy_s(result->errorMessage, hashResult.errorMessage);
        return 0;
    }
    
    // Constant-time comparison
    size_t compareLen = std::min(static_cast<size_t>(hashResult.hashLength), 
                                  static_cast<size_t>(hashLength));
    result->isValid = ConstantTimeCompare(hashResult.hash, storedHash, compareLen) ? 1 : 0;
    result->success = 1;
    
    // Securely clear hash from memory
    SecureZeroInternal(&hashResult, sizeof(hashResult));
    
    return 1;
}

__declspec(dllexport) int32_t __stdcall OW_Security_GenerateSecurePassword(
    wchar_t* buffer,
    int32_t maxLength,
    int32_t desiredLength,
    int32_t includeSpecialChars)
{
    if (!buffer || maxLength < 2 || desiredLength < 8 || desiredLength >= maxLength) {
        return 0;
    }
    
    static constexpr wchar_t alphanumeric[] = 
        L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    static constexpr wchar_t withSpecial[] = 
        L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!@#$%^&*";
    
    const wchar_t* charset = includeSpecialChars ? withSpecial : alphanumeric;
    size_t charsetLen = includeSpecialChars ? 70 : 62;
    
    // Generate random bytes
    std::vector<uint8_t> randomBytes(desiredLength);
    if (!GenerateRandomBytes(randomBytes.data(), desiredLength)) {
        return 0;
    }
    
    // Convert to password characters
    for (int32_t i = 0; i < desiredLength; ++i) {
        buffer[i] = charset[randomBytes[i] % charsetLen];
    }
    buffer[desiredLength] = L'\0';
    
    // Securely clear random bytes
    SecureZeroInternal(randomBytes.data(), randomBytes.size());
    
    return desiredLength;
}

__declspec(dllexport) void __stdcall OW_Security_SecureZeroMemory(
    void* buffer,
    size_t length)
{
    SecureZeroInternal(buffer, length);
}

__declspec(dllexport) int32_t __stdcall OW_Security_IsElevated()
{
    BOOL isElevated = FALSE;
    HANDLE hToken = nullptr;
    
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) {
        TOKEN_ELEVATION elevation;
        DWORD size = sizeof(elevation);
        
        if (GetTokenInformation(hToken, TokenElevation, &elevation, sizeof(elevation), &size)) {
            isElevated = elevation.TokenIsElevated;
        }
        CloseHandle(hToken);
    }
    
    return isElevated ? 1 : 0;
}

__declspec(dllexport) int32_t __stdcall OW_Security_IsWow64()
{
    BOOL isWow64 = FALSE;
    
#ifdef _WIN64
    return 0;  // 64-bit process cannot be WOW64
#else
    if (IsWow64Process(GetCurrentProcess(), &isWow64)) {
        return isWow64 ? 1 : 0;
    }
    return 0;
#endif
}

__declspec(dllexport) int32_t __stdcall OW_Security_GetProcessArchitecture(
    wchar_t* buffer,
    int32_t maxLength)
{
    if (!buffer || maxLength < 4) return 0;
    
#ifdef _WIN64
    wcscpy_s(buffer, maxLength, L"x64");
#else
    wcscpy_s(buffer, maxLength, L"x86");
#endif
    return 1;
}

// ----------------------------------------------------------------------------
// Scanner Engine
// ----------------------------------------------------------------------------

__declspec(dllexport) int32_t __stdcall OW_Scanner_ScanDirectory(
    const wchar_t* rootPath,
    const OW_ScanOptions* options,
    OW_ProgressCallback progressCallback,
    OW_ScanResult* result)
{
    if (!rootPath || !result) return 0;
    
    std::memset(result, 0, sizeof(*result));
    wcscpy_s(result->rootPath, rootPath);
    
    auto startTime = std::chrono::high_resolution_clock::now();
    
    try {
        fs::path root(rootPath);
        if (!fs::exists(root)) {
            wcscpy_s(result->errorMessage, L"Path does not exist");
            return 0;
        }
        
        fs::directory_options dirOpts = fs::directory_options::skip_permission_denied;
        if (options && options->followSymlinks) {
            dirOpts |= fs::directory_options::follow_directory_symlink;
        }
        
        uint64_t fileCount = 0;
        uint64_t lastReportedPercent = 0;
        
        for (auto it = fs::recursive_directory_iterator(root, dirOpts);
             it != fs::recursive_directory_iterator(); ++it)
        {
            try {
                const auto& entry = *it;
                
                // Check depth limit
                if (options && options->maxDepth > 0 && it.depth() > options->maxDepth) {
                    it.disable_recursion_pending();
                    continue;
                }
                
                if (entry.is_directory()) {
                    result->totalDirectories++;
                } else if (entry.is_regular_file()) {
                    result->totalFiles++;
                    
                    std::error_code ec;
                    auto fileSize = entry.file_size(ec);
                    if (!ec) {
                        // Apply size filters
                        if (options) {
                            if (options->minFileSize > 0 && fileSize < options->minFileSize) continue;
                            if (options->maxFileSize > 0 && fileSize > options->maxFileSize) continue;
                        }
                        
                        result->totalBytes += fileSize;
                        result->accessibleBytes += fileSize;
                    } else {
                        result->inaccessibleFiles++;
                    }
                }
                
                // Progress callback (every 1000 files)
                if (progressCallback && ++fileCount % 1000 == 0) {
                    wchar_t status[260];
                    swprintf_s(status, L"Scanning: %llu files found", result->totalFiles);
                    progressCallback(status, -1);  // -1 = indeterminate progress
                }
            }
            catch (...) {
                result->inaccessibleFiles++;
            }
        }
        
        auto endTime = std::chrono::high_resolution_clock::now();
        result->scanTimeMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            endTime - startTime).count();
        
        result->success = 1;
        
        if (progressCallback) {
            progressCallback(L"Scan complete", 100);
        }
        
        return 1;
    }
    catch (const std::exception& ex) {
        size_t converted = 0;
        mbstowcs_s(&converted, result->errorMessage, 512, ex.what(), 511);
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall OW_Scanner_IsProfileInUse(const wchar_t* username)
{
    if (!username) return 0;
    
    // Check if user profile hive is loaded
    HKEY hKey = nullptr;
    std::wstring keyPath = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList";
    
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, keyPath.c_str(), 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        // Enumerate subkeys to find user SID
        wchar_t sidBuffer[256];
        DWORD sidBufferSize = 256;
        DWORD index = 0;
        
        while (RegEnumKeyExW(hKey, index++, sidBuffer, &sidBufferSize, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) {
            // Try to load the profile key to check if it's loaded
            HKEY hUserKey = nullptr;
            if (RegOpenKeyExW(HKEY_USERS, sidBuffer, 0, KEY_READ, &hUserKey) == ERROR_SUCCESS) {
                // Profile is loaded
                RegCloseKey(hUserKey);
                
                // Check if this matches our username (simplified check)
                // In production, resolve SID to username
                RegCloseKey(hKey);
                return 1;
            }
            sidBufferSize = 256;
        }
        RegCloseKey(hKey);
    }
    
    return 0;
}

__declspec(dllexport) int32_t __stdcall OW_Scanner_HasLockedFiles(const wchar_t* directoryPath)
{
    if (!directoryPath) return 0;
    
    try {
        fs::path dir(directoryPath);
        if (!fs::exists(dir)) return 0;
        
        // Check for common locked files
        std::array<std::wstring, 3> lockedFilePatterns = {
            L"NTUSER.DAT",
            L"UsrClass.dat",
            L"ntuser.dat.LOG"
        };
        
        for (const auto& entry : fs::directory_iterator(dir, fs::directory_options::skip_permission_denied)) {
            auto filename = entry.path().filename().wstring();
            
            for (const auto& pattern : lockedFilePatterns) {
                if (_wcsicmp(filename.c_str(), pattern.c_str()) == 0) {
                    // Try to open file for exclusive access
                    HANDLE hFile = CreateFileW(
                        entry.path().c_str(),
                        GENERIC_READ | GENERIC_WRITE,
                        0,  // No sharing = exclusive
                        nullptr,
                        OPEN_EXISTING,
                        FILE_ATTRIBUTE_NORMAL,
                        nullptr);
                    
                    if (hFile == INVALID_HANDLE_VALUE) {
                        // File is locked
                        return 1;
                    }
                    CloseHandle(hFile);
                }
            }
        }
    }
    catch (...) {
        // If we can't enumerate, assume there might be locked files
        return 1;
    }
    
    return 0;
}

__declspec(dllexport) int32_t __stdcall OW_Scanner_GetProfileSize(
    const wchar_t* profilePath,
    uint64_t* totalSize,
    uint64_t* accessibleSize)
{
    if (!profilePath || !totalSize || !accessibleSize) return 0;
    
    *totalSize = 0;
    *accessibleSize = 0;
    
    try {
        fs::path root(profilePath);
        if (!fs::exists(root)) return 0;
        
        for (const auto& entry : fs::recursive_directory_iterator(
            root, fs::directory_options::skip_permission_denied))
        {
            if (entry.is_regular_file()) {
                std::error_code ec;
                auto size = entry.file_size(ec);
                *totalSize += size;
                if (!ec) {
                    *accessibleSize += size;
                }
            }
        }
        
        return 1;
    }
    catch (...) {
        return 0;
    }
}

// ----------------------------------------------------------------------------
// VSS Stubs (require VSS SDK integration)
// ----------------------------------------------------------------------------

__declspec(dllexport) int32_t __stdcall OW_Vss_IsAvailable(const wchar_t* volumePath)
{
    if (!volumePath) return 0;
    
    // Check if VSS service is running
    SC_HANDLE hSCM = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!hSCM) return 0;
    
    SC_HANDLE hService = OpenServiceW(hSCM, L"VSS", SERVICE_QUERY_STATUS);
    if (!hService) {
        CloseServiceHandle(hSCM);
        return 0;
    }
    
    SERVICE_STATUS status;
    BOOL result = QueryServiceStatus(hService, &status);
    
    CloseServiceHandle(hService);
    CloseServiceHandle(hSCM);
    
    return (result && status.dwCurrentState == SERVICE_RUNNING) ? 1 : 0;
}

__declspec(dllexport) int32_t __stdcall OW_Vss_CreateSnapshot(
    const wchar_t* volumePath,
    OW_VssSnapshot* result)
{
    if (!volumePath || !result) return 0;
    
    std::memset(result, 0, sizeof(*result));
    wcscpy_s(result->volumePath, volumePath);
    
    // VSS snapshot creation requires the VSS SDK
    // This is a stub - implement with IVssBackupComponents in production
    wcscpy_s(result->errorMessage, L"VSS snapshot creation requires VSS SDK integration");
    return 0;
}

__declspec(dllexport) int32_t __stdcall OW_Vss_DeleteSnapshot(const wchar_t* snapshotId)
{
    // Stub - implement with VSS SDK
    return 0;
}

__declspec(dllexport) int32_t __stdcall OW_Vss_GetSnapshotPath(
    const wchar_t* snapshotId,
    const wchar_t* localPath,
    wchar_t* snapshotPathBuffer,
    int32_t bufferLength)
{
    // Stub - implement with VSS SDK
    return 0;
}

// ----------------------------------------------------------------------------
// System Essentials
// ----------------------------------------------------------------------------

__declspec(dllexport) int32_t __stdcall OW_System_ExtractProductKeys(
    OW_ProductKey* keysBuffer,
    int32_t maxKeys,
    int32_t* foundCount)
{
    if (!keysBuffer || maxKeys <= 0 || !foundCount) return 0;
    
    *foundCount = 0;
    
    // Extract Windows product key from registry
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, 
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
        0, KEY_READ, &hKey) == ERROR_SUCCESS)
    {
        wchar_t productId[256] = {};
        DWORD size = sizeof(productId);
        
        if (RegQueryValueExW(hKey, L"ProductId", nullptr, nullptr, 
            reinterpret_cast<LPBYTE>(productId), &size) == ERROR_SUCCESS)
        {
            if (*foundCount < maxKeys) {
                wcscpy_s(keysBuffer[*foundCount].product, L"Windows");
                wcscpy_s(keysBuffer[*foundCount].key, productId);
                wcscpy_s(keysBuffer[*foundCount].source, L"Registry");
                keysBuffer[*foundCount].isValid = 1;
                (*foundCount)++;
            }
        }
        RegCloseKey(hKey);
    }
    
    return *foundCount > 0 ? 1 : 0;
}

__declspec(dllexport) int32_t __stdcall OW_System_ListDrivers(
    OW_DriverInfo* driversBuffer,
    int32_t maxDrivers,
    int32_t* foundCount,
    int32_t includeInbox)
{
    if (!driversBuffer || maxDrivers <= 0 || !foundCount) return 0;
    
    *foundCount = 0;
    
    // Use SetupAPI to enumerate installed drivers
    HDEVINFO hDevInfo = SetupDiGetClassDevsW(
        nullptr, nullptr, nullptr,
        DIGCF_ALLCLASSES | DIGCF_PRESENT);
    
    if (hDevInfo == INVALID_HANDLE_VALUE) return 0;
    
    SP_DEVINFO_DATA devInfoData;
    devInfoData.cbSize = sizeof(SP_DEVINFO_DATA);
    
    for (DWORD i = 0; SetupDiEnumDeviceInfo(hDevInfo, i, &devInfoData) && *foundCount < maxDrivers; ++i) {
        wchar_t deviceName[256] = {};
        wchar_t manufacturer[256] = {};
        wchar_t driverVersion[64] = {};
        wchar_t infName[260] = {};
        
        // Get device description (name)
        SetupDiGetDeviceRegistryPropertyW(
            hDevInfo, &devInfoData, SPDRP_DEVICEDESC,
            nullptr, reinterpret_cast<PBYTE>(deviceName), sizeof(deviceName), nullptr);
        
        // Get manufacturer
        SetupDiGetDeviceRegistryPropertyW(
            hDevInfo, &devInfoData, SPDRP_MFG,
            nullptr, reinterpret_cast<PBYTE>(manufacturer), sizeof(manufacturer), nullptr);
        
        // Skip devices without name
        if (wcslen(deviceName) == 0) continue;
        
        // Get driver info
        SP_DRVINFO_DATA_W drvInfoData;
        drvInfoData.cbSize = sizeof(SP_DRVINFO_DATA_W);
        
        if (SetupDiBuildDriverInfoList(hDevInfo, &devInfoData, SPDIT_COMPATDRIVER)) {
            if (SetupDiEnumDriverInfoW(hDevInfo, &devInfoData, SPDIT_COMPATDRIVER, 0, &drvInfoData)) {
                // Get driver version
                swprintf_s(driverVersion, L"%d.%d.%d.%d",
                    HIWORD(drvInfoData.DriverVersion >> 32),
                    LOWORD(drvInfoData.DriverVersion >> 32),
                    HIWORD(drvInfoData.DriverVersion & 0xFFFFFFFF),
                    LOWORD(drvInfoData.DriverVersion & 0xFFFFFFFF));
                
                // Check if inbox driver (Microsoft signed, shipped with Windows)
                bool isInbox = (wcsstr(manufacturer, L"Microsoft") != nullptr);
                
                if (!includeInbox && isInbox) {
                    SetupDiDestroyDriverInfoList(hDevInfo, &devInfoData, SPDIT_COMPATDRIVER);
                    continue;
                }
                
                // Get INF file name
                SP_DRVINFO_DETAIL_DATA_W drvDetail;
                drvDetail.cbSize = sizeof(SP_DRVINFO_DETAIL_DATA_W);
                DWORD reqSize = 0;
                
                SetupDiGetDriverInfoDetailW(hDevInfo, &devInfoData, &drvInfoData,
                    &drvDetail, sizeof(drvDetail), &reqSize);
                
                wcscpy_s(infName, drvDetail.InfFileName);
            }
            SetupDiDestroyDriverInfoList(hDevInfo, &devInfoData, SPDIT_COMPATDRIVER);
        }
        
        // Add to result buffer
        OW_DriverInfo& driver = driversBuffer[*foundCount];
        wcscpy_s(driver.name, deviceName);
        wcscpy_s(driver.provider, manufacturer);
        wcscpy_s(driver.version, wcslen(driverVersion) > 0 ? driverVersion : L"N/A");
        wcscpy_s(driver.infPath, infName);
        driver.isInbox = (wcsstr(manufacturer, L"Microsoft") != nullptr) ? 1 : 0;
        driver.isThirdParty = (wcsstr(manufacturer, L"Microsoft") == nullptr) ? 1 : 0;
        
        (*foundCount)++;
    }
    
    SetupDiDestroyDeviceInfoList(hDevInfo);
    
    return *foundCount > 0 ? 1 : 0;
}

__declspec(dllexport) int32_t __stdcall OW_System_ExportDrivers(
    const wchar_t* destinationPath,
    int32_t includeInbox,
    OW_ProgressCallback callback)
{
    if (!destinationPath) return 0;
    
    // Create destination directory if it doesn't exist
    std::error_code ec;
    fs::create_directories(destinationPath, ec);
    if (ec) {
        if (callback) callback(L"Failed to create destination directory", 0);
        return 0;
    }
    
    // Use pnputil to export drivers
    std::wstring command = L"pnputil /export-driver * \"";
    command += destinationPath;
    command += L"\"";
    
    if (callback) callback(L"Exporting drivers using pnputil...", 10);
    
    // Create process to run pnputil
    STARTUPINFOW si = { sizeof(STARTUPINFOW) };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    
    PROCESS_INFORMATION pi = {};
    
    // Need to copy command to modifiable buffer
    std::vector<wchar_t> cmdBuffer(command.begin(), command.end());
    cmdBuffer.push_back(L'\0');
    
    BOOL success = CreateProcessW(
        nullptr,
        cmdBuffer.data(),
        nullptr, nullptr,
        FALSE,
        CREATE_NO_WINDOW,
        nullptr, nullptr,
        &si, &pi);
    
    if (!success) {
        if (callback) callback(L"Failed to start pnputil", 0);
        return 0;
    }
    
    // Wait for completion (with timeout)
    DWORD waitResult = WaitForSingleObject(pi.hProcess, 300000);  // 5 minute timeout
    
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    
    if (waitResult == WAIT_TIMEOUT) {
        if (callback) callback(L"Driver export timed out", 0);
        return 0;
    }
    
    if (exitCode != 0) {
        if (callback) callback(L"pnputil returned an error", 0);
        return 0;
    }
    
    if (callback) callback(L"Driver export complete", 100);
    return 1;
}

// ============================================================================
// Deep Profile Repair
// ============================================================================

__declspec(dllexport) int32_t __stdcall OW_Security_DeepRepairProfile(
    const wchar_t*       username,
    OW_DeepRepairResult* result)
{
    if (!result) return 0;
    std::memset(result, 0, sizeof(*result));

    if (!username || username[0] == L'\0') {
        result->lastWin32Error = ERROR_INVALID_PARAMETER;
        wcsncpy_s(result->errorDetails, L"Username cannot be empty", _TRUNCATE);
        return 0;
    }

    // Enable required privileges (SeBackup, SeRestore, SeTakeOwnership)
    OpenWizz::Security::EnableSecurityPrivileges();

    // ── Phase 1: Resolve SID ────────────────────────────────────────────────
    DWORD cbSid = 0, cchDomain = 0;
    SID_NAME_USE sidUse{};
    ::LookupAccountNameW(nullptr, username, nullptr, &cbSid, nullptr, &cchDomain, &sidUse);
    if (cbSid == 0) {
        result->lastWin32Error = ::GetLastError();
        _snwprintf_s(result->errorDetails, _countof(result->errorDetails), _TRUNCATE,
                     L"LookupAccountNameW failed for '%s'", username);
        return 0;
    }

    std::vector<BYTE> sidBuf(cbSid);
    std::vector<wchar_t> domBuf(cchDomain);
    if (!::LookupAccountNameW(nullptr, username,
                              reinterpret_cast<PSID>(sidBuf.data()), &cbSid,
                              domBuf.data(), &cchDomain, &sidUse)) {
        result->lastWin32Error = ::GetLastError();
        _snwprintf_s(result->errorDetails, _countof(result->errorDetails), _TRUNCATE,
                     L"SID lookup failed for '%s'", username);
        return 0;
    }

    wchar_t* strSid = nullptr;
    if (!::ConvertSidToStringSidW(reinterpret_cast<PSID>(sidBuf.data()), &strSid)) {
        result->lastWin32Error = ::GetLastError();
        wcsncpy_s(result->errorDetails, L"ConvertSidToStringSidW failed", _TRUNCATE);
        return 0;
    }
    std::wstring sidStr(strSid);
    ::LocalFree(strSid);

    // ── Phase 2: Resolve profile path from registry ─────────────────────────
    std::wstring regPath = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList\\" + sidStr;
    HKEY hKey = nullptr;
    if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE, regPath.c_str(), 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        result->lastWin32Error = ::GetLastError();
        _snwprintf_s(result->errorDetails, _countof(result->errorDetails), _TRUNCATE,
                     L"ProfileList key not found for SID %s", sidStr.c_str());
        return 0;
    }

    wchar_t profilePath[MAX_PATH] = {};
    DWORD sz = sizeof(profilePath), type = 0;
    LONG rc = ::RegQueryValueExW(hKey, L"ProfileImagePath", nullptr, &type,
                                 reinterpret_cast<LPBYTE>(profilePath), &sz);
    ::RegCloseKey(hKey);

    if (rc != ERROR_SUCCESS || profilePath[0] == L'\0') {
        result->lastWin32Error = (rc != ERROR_SUCCESS) ? static_cast<DWORD>(rc) : ERROR_NOT_FOUND;
        wcsncpy_s(result->errorDetails, L"ProfileImagePath not found in registry", _TRUNCATE);
        return 0;
    }

    // Expand environment variables if needed
    if (type == REG_EXPAND_SZ) {
        wchar_t expanded[MAX_PATH] = {};
        if (::ExpandEnvironmentStringsW(profilePath, expanded, MAX_PATH) > 0)
            wcsncpy_s(profilePath, expanded, _TRUNCATE);
    }

    wcsncpy_s(result->actualProfilePath, profilePath, _TRUNCATE);
    result->profilePathResolved = 1;

    // ── Phase 3: Clear HIDDEN/SYSTEM on NTUSER.DAT ──────────────────────────
    wchar_t ntuserPath[MAX_PATH] = {};
    _snwprintf_s(ntuserPath, _countof(ntuserPath), _TRUNCATE, L"%s\\NTUSER.DAT", profilePath);

    DWORD attrs = ::GetFileAttributesW(ntuserPath);
    if (attrs != INVALID_FILE_ATTRIBUTES) {
        constexpr DWORD badAttrs = FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM;
        if ((attrs & badAttrs) != 0) {
            DWORD cleaned = attrs & ~badAttrs;
            if (cleaned == 0) cleaned = FILE_ATTRIBUTE_NORMAL;
            if (::SetFileAttributesW(ntuserPath, cleaned))
                result->attributesCleared = 1;
        } else {
            result->attributesCleared = 1; // nothing to clear — already clean
        }
    }

    // ── Phase 4: Load hive under a temp key ─────────────────────────────────
    constexpr wchar_t TEMP_KEY[] = L"OW_DEEPREPAIR_TEMP";
    // Unload any stale mount first (best-effort)
    ::RegUnLoadKeyW(HKEY_LOCAL_MACHINE, TEMP_KEY);

    if (::RegLoadKeyW(HKEY_LOCAL_MACHINE, TEMP_KEY, ntuserPath) != ERROR_SUCCESS) {
        result->lastWin32Error = ::GetLastError();
        _snwprintf_s(result->errorDetails, _countof(result->errorDetails), _TRUNCATE,
                     L"RegLoadKeyW failed (Win32=%lu). Check privileges and that the user is logged out.",
                     result->lastWin32Error);
        return 0;
    }
    result->hiveLoaded = 1;

    // ── Phase 5: Repair ACLs on all sub-keys recursively ────────────────────
    PSID userSid  = reinterpret_cast<PSID>(sidBuf.data());
    OpenWizz::Security::UniqueLocalPtr systemSid(OpenWizz::Security::GetWellKnownSid(WinLocalSystemSid), OpenWizz::Security::LocalMemoryDeleter{});
    OpenWizz::Security::UniqueLocalPtr adminsSid(OpenWizz::Security::GetWellKnownSid(WinBuiltinAdministratorsSid), OpenWizz::Security::LocalMemoryDeleter{});

    std::function<void(HKEY)> repairKey = [&](HKEY hParent) {
        // Repair current key
        PACL pAcl = OpenWizz::Security::BuildFullControlAcl(
            userSid, systemSid.get(), adminsSid.get(), true);
        if (pAcl) {
            DWORD err = ::SetSecurityInfo(hParent, SE_REGISTRY_KEY,
                DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                nullptr, nullptr, pAcl, nullptr);
            ::LocalFree(pAcl);
            result->keysProcessed++;
            if (err == ERROR_SUCCESS) result->keysSucceeded++;
        }

        // Recurse into sub-keys
        DWORD subCount = 0;
        ::RegQueryInfoKeyW(hParent, nullptr, nullptr, nullptr, &subCount,
                           nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
        for (DWORD i = 0; i < subCount; ++i) {
            wchar_t subName[256] = {};
            DWORD subNameLen = _countof(subName);
            if (::RegEnumKeyExW(hParent, i, subName, &subNameLen,
                                nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
                continue;

            HKEY hSub = nullptr;
            if (::RegOpenKeyExW(hParent, subName, 0,
                                READ_CONTROL | WRITE_DAC, &hSub) == ERROR_SUCCESS) {
                repairKey(hSub);
                ::RegCloseKey(hSub);
            }
        }
    };

    HKEY hHive = nullptr;
    if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE, TEMP_KEY, 0,
                        READ_CONTROL | WRITE_DAC | KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE,
                        &hHive) == ERROR_SUCCESS) {
        repairKey(hHive);
        ::RegCloseKey(hHive);
    }

    // ── Phase 6: Unload hive ─────────────────────────────────────────────────
    if (::RegUnLoadKeyW(HKEY_LOCAL_MACHINE, TEMP_KEY) == ERROR_SUCCESS)
        result->hiveUnloaded = 1;

    result->success = (result->keysSucceeded > 0 || result->keysProcessed == 0) ? 1 : 0;
    if (result->success == 0) {
        result->lastWin32Error = ::GetLastError();
        wcsncpy_s(result->errorDetails, L"ACL repair completed with errors — see keysSucceeded/keysProcessed", _TRUNCATE);
    }

    return result->success;
}

// ============================================================================
// Registry ACL Repair (WOW64-aware)
// ============================================================================

__declspec(dllexport) int32_t __stdcall OW_Security_RepairRegistryAcls(
    const wchar_t*           username,
    int32_t                  registryView,
    OW_RegistryRepairResult* result)
{
    if (!result) return 0;
    std::memset(result, 0, sizeof(*result));

    if (!username || username[0] == L'\0') {
        result->lastWin32Error = ERROR_INVALID_PARAMETER;
        wcsncpy_s(result->errorMessage, L"Username cannot be empty", _TRUNCATE);
        return 0;
    }

    OpenWizz::Security::EnableSecurityPrivileges();

    // Resolve user SID
    OpenWizz::Security::UniqueLocalPtr userSid(
        OpenWizz::Security::GetUserSid(username), OpenWizz::Security::LocalMemoryDeleter{});
    if (!userSid) {
        result->lastWin32Error = ::GetLastError();
        _snwprintf_s(result->errorMessage, _countof(result->errorMessage), _TRUNCATE,
                     L"Failed to resolve SID for '%s'", username);
        return 0;
    }

    OpenWizz::Security::UniqueLocalPtr systemSid(
        OpenWizz::Security::GetWellKnownSid(WinLocalSystemSid), OpenWizz::Security::LocalMemoryDeleter{});
    OpenWizz::Security::UniqueLocalPtr adminsSid(
        OpenWizz::Security::GetWellKnownSid(WinBuiltinAdministratorsSid), OpenWizz::Security::LocalMemoryDeleter{});

    // Choose registry view flags
    REGSAM viewFlags = (registryView == 1) ? KEY_WOW64_32KEY
                     : (registryView == 2) ? KEY_WOW64_64KEY
                     : 0;

    // Roots to repair: HKCU-equivalent keys in HKEY_USERS
    wchar_t sidString[128] = {};
    {
        PSID rawSid = static_cast<PSID>(userSid.get());
        wchar_t* tmp = nullptr;
        if (::ConvertSidToStringSidW(rawSid, &tmp)) {
            wcsncpy_s(sidString, tmp, _TRUNCATE);
            ::LocalFree(tmp);
        }
    }
    if (sidString[0] == L'\0') {
        result->lastWin32Error = ERROR_INVALID_SID;
        wcsncpy_s(result->errorMessage, L"Could not convert SID to string", _TRUNCATE);
        return 0;
    }

    std::function<void(HKEY)> repairTree = [&](HKEY hParent) {
        PACL pAcl = OpenWizz::Security::BuildFullControlAcl(
            static_cast<PSID>(userSid.get()), systemSid.get(), adminsSid.get(), true);
        if (pAcl) {
            DWORD err = ::SetSecurityInfo(hParent, SE_REGISTRY_KEY,
                DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                nullptr, nullptr, pAcl, nullptr);
            ::LocalFree(pAcl);
            result->keysProcessed++;
            if (err == ERROR_SUCCESS) result->keysRepaired++;
            else { result->keysFailed++; result->lastWin32Error = err; }
        }

        DWORD subCount = 0;
        ::RegQueryInfoKeyW(hParent, nullptr, nullptr, nullptr, &subCount,
                           nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
        for (DWORD i = 0; i < subCount; ++i) {
            wchar_t name[256] = {};
            DWORD nameLen = _countof(name);
            if (::RegEnumKeyExW(hParent, i, name, &nameLen,
                                nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) continue;
            HKEY hSub = nullptr;
            REGSAM access = READ_CONTROL | WRITE_DAC | KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE;
            if (viewFlags) access |= viewFlags;
            if (::RegOpenKeyExW(hParent, name, 0, access, &hSub) == ERROR_SUCCESS) {
                repairTree(hSub);
                ::RegCloseKey(hSub);
            }
        }
    };

    HKEY hUserRoot = nullptr;
    REGSAM rootAccess = READ_CONTROL | WRITE_DAC | KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE;
    if (viewFlags) rootAccess |= viewFlags;

    if (::RegOpenKeyExW(HKEY_USERS, sidString, 0, rootAccess, &hUserRoot) == ERROR_SUCCESS) {
        repairTree(hUserRoot);
        ::RegCloseKey(hUserRoot);
    }

    result->success = (result->keysFailed == 0) ? 1 : 0;
    if (!result->success)
        _snwprintf_s(result->errorMessage, _countof(result->errorMessage), _TRUNCATE,
                     L"%d key(s) failed ACL repair", result->keysFailed);

    return result->success;
}

} // extern "C"

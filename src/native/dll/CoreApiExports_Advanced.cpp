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
#include <span>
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

void SetAdvancedInteropError(int32_t code, const wchar_t* message) {
    SetCoreApiInteropLastError(code, message ? message : L"Advanced operation failed");
}

void SetAdvancedExceptionError(const wchar_t* context, const std::exception* ex = nullptr) {
    if (ex) {
        const std::wstring msg = std::wstring(context ? context : L"Advanced operation") +
            L" exception: " + SecureCharToWString(ex->what());
        SetAdvancedInteropError(ERROR_UNHANDLED_EXCEPTION, msg.c_str());
        return;
    }

    const std::wstring msg = std::wstring(context ? context : L"Advanced operation") + L": unhandled exception";
    SetAdvancedInteropError(ERROR_UNHANDLED_EXCEPTION, msg.c_str());
}

void ClearAdvancedInteropSuccess() {
    ClearCoreApiInteropLastError();
}

/// Securely zero memory (prevents compiler optimization)
void SecureZeroInternal(std::span<std::byte> buffer) noexcept {
    if (!buffer.empty()) {
        SecureZeroMemory(buffer.data(), buffer.size());
    }
}

/// Generate cryptographically secure random bytes
bool GenerateRandomBytes(std::span<std::byte> buffer) noexcept {
     BCRYPT_ALG_HANDLE hAlg = nullptr;
     NTSTATUS status = BCryptOpenAlgorithmProvider(&hAlg,
         BCRYPT_RNG_ALGORITHM, nullptr, 0);

    if (!BCRYPT_SUCCESS(status)) {
        return false;
    }

    status = BCryptGenRandom(hAlg,
        reinterpret_cast<PUCHAR>(buffer.data()),
        static_cast<ULONG>(buffer.size()),
        0);
    BCryptCloseAlgorithmProvider(hAlg, 0);

    return BCRYPT_SUCCESS(status);
}

/// Constant-time comparison to prevent timing attacks
bool ConstantTimeCompare(std::span<const std::byte> a, std::span<const std::byte> b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }

    std::byte result{};
    for (size_t i = 0; i < a.size(); ++i) {
        result |= a[i] ^ b[i];
    }

    return result == std::byte{0};
}

template <typename TOnKeyResult>
void RepairRegistryAclTreeRecursive(
    HKEY hParent,
    PSID userSid,
    PSID systemSid,
    PSID adminsSid,
    REGSAM accessMask,
    TOnKeyResult&& onKeyResult)
{
    if (PACL pAcl = OpenWizz::Security::BuildFullControlAcl(userSid, systemSid, adminsSid, true); pAcl) {
        DWORD err = ::SetSecurityInfo(hParent, SE_REGISTRY_KEY,
            DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
            nullptr, nullptr, pAcl, nullptr);
        ::LocalFree(pAcl);
        onKeyResult(err);
    }

    DWORD subCount = 0;
    ::RegQueryInfoKeyW(hParent, nullptr, nullptr, nullptr, &subCount,
                       nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
    for (DWORD i = 0; i < subCount; ++i) {
        wchar_t subName[256] = {};
        DWORD subNameLen = _countof(subName);
        if (::RegEnumKeyExW(hParent, i, subName, &subNameLen,
                            nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) {
            continue;
        }

        HKEY hSub = nullptr;
        if (::RegOpenKeyExW(hParent, subName, 0, accessMask, &hSub) == ERROR_SUCCESS) {
            RepairRegistryAclTreeRecursive(hSub, userSid, systemSid, adminsSid, accessMask, onKeyResult);
            ::RegCloseKey(hSub);
        }
    }
}

bool TryResolveDeepRepairTarget(
    const wchar_t* username,
    OW_DeepRepairResult* result,
    std::vector<BYTE>& sidBuf,
    std::wstring& profilePath,
    std::wstring& sidStr)
{
    DWORD cbSid = 0, cchDomain = 0;
    SID_NAME_USE sidUse{};
    ::LookupAccountNameW(nullptr, username, nullptr, &cbSid, nullptr, &cchDomain, &sidUse);
    if (cbSid == 0) {
        result->lastWin32Error = ::GetLastError();
        _snwprintf_s(result->errorDetails, _countof(result->errorDetails), _TRUNCATE,
            L"LookupAccountNameW failed for '%s'", username);
        return false;
    }

    sidBuf.resize(cbSid);
    std::vector<wchar_t> domBuf(cchDomain);
    if (!::LookupAccountNameW(nullptr, username,
        reinterpret_cast<PSID>(sidBuf.data()), &cbSid,
        domBuf.data(), &cchDomain, &sidUse)) {
        result->lastWin32Error = ::GetLastError();
        _snwprintf_s(result->errorDetails, _countof(result->errorDetails), _TRUNCATE,
            L"SID lookup failed for '%s'", username);
        return false;
    }

    wchar_t* strSid = nullptr;
    if (!::ConvertSidToStringSidW(reinterpret_cast<PSID>(sidBuf.data()), &strSid)) {
        result->lastWin32Error = ::GetLastError();
        wcsncpy_s(result->errorDetails, L"ConvertSidToStringSidW failed", _TRUNCATE);
        return false;
    }

    sidStr.assign(strSid);
    ::LocalFree(strSid);

    std::wstring regPath = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList\\" + sidStr;
    HKEY hKey = nullptr;
    if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE, regPath.c_str(), 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        result->lastWin32Error = ::GetLastError();
        _snwprintf_s(result->errorDetails, _countof(result->errorDetails), _TRUNCATE,
            L"ProfileList key not found for SID %s", sidStr.c_str());
        return false;
    }

    wchar_t rawProfilePath[MAX_PATH] = {};
    DWORD sz = sizeof(rawProfilePath), type = 0;
    LONG rc = ::RegQueryValueExW(hKey, L"ProfileImagePath", nullptr, &type,
        reinterpret_cast<LPBYTE>(rawProfilePath), &sz);
    ::RegCloseKey(hKey);

    if (rc != ERROR_SUCCESS || rawProfilePath[0] == L'\0') {
        result->lastWin32Error = (rc != ERROR_SUCCESS) ? static_cast<DWORD>(rc) : ERROR_NOT_FOUND;
        wcsncpy_s(result->errorDetails, L"ProfileImagePath not found in registry", _TRUNCATE);
        return false;
    }

    if (type == REG_EXPAND_SZ) {
        wchar_t expanded[MAX_PATH] = {};
        if (::ExpandEnvironmentStringsW(rawProfilePath, expanded, MAX_PATH) > 0) {
            wcsncpy_s(rawProfilePath, expanded, _TRUNCATE);
        }
    }

    wcsncpy_s(result->actualProfilePath, rawProfilePath, _TRUNCATE);
    result->profilePathResolved = 1;
    profilePath.assign(rawProfilePath);
    return true;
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
    if (!password || !result) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"OW_Security_HashPassword: password/result are required");
        return 0;
    }

    std::memset(result, 0, sizeof(*result));

    std::array<uint8_t, 32> generatedSalt{};
    std::vector<uint8_t> saltBuffer;
    PUCHAR actualSalt = nullptr;
    int32_t actualSaltLen = 0;

    if (salt && saltLength > 0) {
        saltBuffer.assign(salt, salt + saltLength);
        actualSalt = saltBuffer.data();
        actualSaltLen = saltLength;
    }

    if (!salt || saltLength <= 0) {
        if (!GenerateRandomBytes(std::as_writable_bytes(std::span{generatedSalt}))) {
            wcscpy_s(result->errorMessage, L"Failed to generate random salt");
            SetAdvancedInteropError(ERROR_GEN_FAILURE, result->errorMessage);
            return 0;
        }
        actualSalt = generatedSalt.data();
        actualSaltLen = 32;
    }

    std::array<unsigned char, 256> utf8Password{};
    int utf8Len = WideCharToMultiByte(CP_UTF8, 0, password, -1,
        reinterpret_cast<LPSTR>(utf8Password.data()), static_cast<int>(utf8Password.size() - 1), nullptr, nullptr);

    if (utf8Len <= 0) {
        wcscpy_s(result->errorMessage, L"Failed to convert password to UTF-8");
        SetAdvancedInteropError(ERROR_NO_UNICODE_TRANSLATION, result->errorMessage);
        return 0;
    }

    BCRYPT_ALG_HANDLE hAlg = nullptr;
    NTSTATUS status = BCryptOpenAlgorithmProvider(&hAlg,
        BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG);

    if (!BCRYPT_SUCCESS(status)) {
        wcscpy_s(result->errorMessage, L"Failed to open BCrypt algorithm");
        SetAdvancedInteropError(static_cast<int32_t>(status), result->errorMessage);
        return 0;
    }

    uint32_t iterations = (timeCost > 0) ? static_cast<uint32_t>(timeCost * 10000) : 100000;

    status = BCryptDeriveKeyPBKDF2(
        hAlg,
        utf8Password.data(),
        static_cast<ULONG>(utf8Len - 1),
        actualSalt,
        static_cast<ULONG>(actualSaltLen),
        iterations,
        result->hash,
        32,
        0);

    BCryptCloseAlgorithmProvider(hAlg, 0);
    SecureZeroInternal(std::as_writable_bytes(std::span{utf8Password}));

    if (BCRYPT_SUCCESS(status)) {
        std::memcpy(result->salt, actualSalt, std::min(static_cast<size_t>(actualSaltLen), sizeof(result->salt)));
        result->hashLength = 32;
        result->saltLength = actualSaltLen;
        result->memoryCostKB = memoryCostKB > 0 ? memoryCostKB : 65536;
        result->timeCost = timeCost > 0 ? timeCost : 10;
        result->parallelism = parallelism > 0 ? parallelism : 4;
        result->success = 1;
        ClearAdvancedInteropSuccess();
        return 1;
    }

    wcscpy_s(result->errorMessage, L"PBKDF2 derivation failed");
    SetAdvancedInteropError(static_cast<int32_t>(status), result->errorMessage);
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
    if (!password || !storedHash || !salt || !result) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"OW_Security_VerifyPassword: invalid arguments");
        return 0;
    }

    std::memset(result, 0, sizeof(*result));

    auto startTime = std::chrono::high_resolution_clock::now();
    OW_PasswordHashResult hashResult{};
    int32_t hashSuccess = OW_Security_HashPassword(
        password, salt, saltLength, 0, 10, 0, &hashResult);

    auto endTime = std::chrono::high_resolution_clock::now();
    result->verificationTimeNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
        endTime - startTime).count();

    if (!hashSuccess) {
        wcsncpy_s(result->errorMessage, hashResult.errorMessage, _TRUNCATE);
        SetAdvancedInteropError(ERROR_GEN_FAILURE, result->errorMessage);
        return 0;
    }

    result->isValid = ConstantTimeCompare(
        std::as_bytes(std::span{hashResult.hash, static_cast<size_t>(hashResult.hashLength)}),
        std::as_bytes(std::span{storedHash, static_cast<size_t>(hashLength)})) ? 1 : 0;
    result->success = 1;
    SecureZeroInternal(std::as_writable_bytes(std::span{&hashResult, 1}));
    ClearAdvancedInteropSuccess();
    return 1;
}

__declspec(dllexport) int32_t __stdcall OW_Security_GenerateSecurePassword(
    wchar_t* buffer,
    int32_t maxLength,
    int32_t desiredLength,
    int32_t includeSpecialChars)
{
    if (!buffer || maxLength < 2 || desiredLength < 8 || desiredLength >= maxLength) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"OW_Security_GenerateSecurePassword: invalid arguments");
        return 0;
    }

    static constexpr wchar_t alphanumeric[] =
        L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    static constexpr wchar_t withSpecial[] =
        L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!@#$%^&*";

    const wchar_t* charset = includeSpecialChars ? withSpecial : alphanumeric;
    size_t charsetLen = includeSpecialChars ? 70 : 62;

    std::vector<std::byte> randomBytes(static_cast<size_t>(desiredLength));
    if (!GenerateRandomBytes(randomBytes)) {
        SetAdvancedInteropError(ERROR_GEN_FAILURE, L"OW_Security_GenerateSecurePassword: failed to generate random bytes");
        return 0;
    }

    for (int32_t i = 0; i < desiredLength; ++i) {
        buffer[i] = charset[std::to_integer<unsigned char>(randomBytes[static_cast<size_t>(i)]) % charsetLen];
    }
    buffer[desiredLength] = L'\0';

    SecureZeroInternal(randomBytes);
    ClearAdvancedInteropSuccess();
    return desiredLength;
}

__declspec(dllexport) void __stdcall OW_Security_SecureZeroMemory(
    void* buffer,
    size_t length)
{
    if (buffer != nullptr && length > 0) {
        SecureZeroInternal(std::as_writable_bytes(std::span{static_cast<std::byte*>(buffer), length}));
    }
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
            ClearAdvancedInteropSuccess();
        } else {
            SetAdvancedInteropError(static_cast<int32_t>(GetLastError()), L"OW_Security_IsElevated: GetTokenInformation failed");
        }
        CloseHandle(hToken);
    } else {
        SetAdvancedInteropError(static_cast<int32_t>(GetLastError()), L"OW_Security_IsElevated: OpenProcessToken failed");
    }

    return isElevated ? 1 : 0;
}

__declspec(dllexport) int32_t __stdcall OW_Security_IsWow64()
{
#ifdef _WIN64
    ClearAdvancedInteropSuccess();
    return 0;
#else
    BOOL isWow64 = FALSE;
    if (IsWow64Process(GetCurrentProcess(), &isWow64)) {
        ClearAdvancedInteropSuccess();
        return isWow64 ? 1 : 0;
    }
    SetAdvancedInteropError(static_cast<int32_t>(GetLastError()), L"OW_Security_IsWow64: IsWow64Process failed");
    return 0;
#endif
}

__declspec(dllexport) int32_t __stdcall OW_Security_GetProcessArchitecture(
    wchar_t* buffer,
    int32_t maxLength)
{
    if (!buffer || maxLength < 4) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"OW_Security_GetProcessArchitecture: invalid arguments");
        return 0;
    }

#ifdef _WIN64
    wcscpy_s(buffer, maxLength, L"x64");
#else
    wcscpy_s(buffer, maxLength, L"x86");
#endif
    ClearAdvancedInteropSuccess();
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
    if (!rootPath || !result) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"OW_Scanner_ScanDirectory: rootPath/result are required");
        return 0;
    }

    std::memset(result, 0, sizeof(*result));
    wcscpy_s(result->rootPath, rootPath);

    auto startTime = std::chrono::high_resolution_clock::now();

    try {
        fs::path root(rootPath);
        if (!fs::exists(root)) {
            wcscpy_s(result->errorMessage, L"Path does not exist");
            SetAdvancedInteropError(ERROR_PATH_NOT_FOUND, result->errorMessage);
            return 0;
        }

        fs::directory_options dirOpts = fs::directory_options::skip_permission_denied;
        if (options && options->followSymlinks) {
            dirOpts |= fs::directory_options::follow_directory_symlink;
        }

        uint64_t fileCount = 0;

        for (auto it = fs::recursive_directory_iterator(root, dirOpts);
             it != fs::recursive_directory_iterator(); ++it)
        {
            try {
                const auto& entry = *it;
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
                if (progressCallback) {
                    ++fileCount;
                    if (fileCount % 1000 == 0) {
                        wchar_t status[260];
                        swprintf_s(status, L"Scanning: %llu files found", result->totalFiles);
                        progressCallback(status, -1);
                    }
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

        ClearAdvancedInteropSuccess();
        return 1;
    }
    catch (const std::exception& ex) {
        size_t converted = 0;
        mbstowcs_s(&converted, result->errorMessage, 512, ex.what(), 511);
        SetAdvancedExceptionError(L"OW_Scanner_ScanDirectory", &ex);
        return 0;
    }
    catch (...) {
        SetAdvancedExceptionError(L"OW_Scanner_ScanDirectory");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall OW_Scanner_IsProfileInUse(const wchar_t* username)
{
    if (!username) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"OW_Scanner_IsProfileInUse: username is null");
        return 0;
    }

    HKEY hKey = nullptr;
    std::wstring keyPath = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList";

    if (HKEY hKey = nullptr; RegOpenKeyExW(HKEY_LOCAL_MACHINE, keyPath.c_str(), 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        std::array<wchar_t, 256> sidBuffer{};
        DWORD sidBufferSize = static_cast<DWORD>(sidBuffer.size());
        DWORD index = 0;

        while (RegEnumKeyExW(hKey, index++, sidBuffer.data(), &sidBufferSize, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) {
            if (HKEY hUserKey = nullptr; RegOpenKeyExW(HKEY_USERS, sidBuffer.data(), 0, KEY_READ, &hUserKey) == ERROR_SUCCESS) {
                RegCloseKey(hUserKey);
                RegCloseKey(hKey);
                ClearAdvancedInteropSuccess();
                return 1;
            }
            sidBufferSize = static_cast<DWORD>(sidBuffer.size());
        }
        RegCloseKey(hKey);
    }
    else {
        SetAdvancedInteropError(static_cast<int32_t>(GetLastError()), L"OW_Scanner_IsProfileInUse: RegOpenKeyExW failed");
    }

    ClearAdvancedInteropSuccess();
    return 0;
}

__declspec(dllexport) int32_t __stdcall OW_Scanner_HasLockedFiles(const wchar_t* directoryPath)
{
    if (!directoryPath) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"OW_Scanner_HasLockedFiles: directoryPath is null");
        return 0;
    }

    try {
        fs::path dir(directoryPath);
        if (!fs::exists(dir)) {
            SetAdvancedInteropError(ERROR_PATH_NOT_FOUND, L"OW_Scanner_HasLockedFiles: directory does not exist");
            return 0;
        }

        std::array<std::wstring, 3> lockedFilePatterns = {
            L"NTUSER.DAT",
            L"UsrClass.dat",
            L"ntuser.dat.LOG"
        };

        for (const auto& entry : fs::directory_iterator(dir, fs::directory_options::skip_permission_denied)) {
            auto filename = entry.path().filename().wstring();

            for (const auto& pattern : lockedFilePatterns) {
                if (_wcsicmp(filename.c_str(), pattern.c_str()) == 0) {
                    HANDLE hFile = CreateFileW(
                        entry.path().c_str(),
                        GENERIC_READ | GENERIC_WRITE,
                        0,
                        nullptr,
                        OPEN_EXISTING,
                        FILE_ATTRIBUTE_NORMAL,
                        nullptr);

                    if (hFile == INVALID_HANDLE_VALUE) {
                        ClearAdvancedInteropSuccess();
                        return 1;
                    }
                    CloseHandle(hFile);
                }
            }
        }
    }
    catch (const std::exception& ex) {
        SetAdvancedExceptionError(L"OW_Scanner_HasLockedFiles", &ex);
        return 1;
    }
    catch (...) {
        SetAdvancedExceptionError(L"OW_Scanner_HasLockedFiles");
        return 1;
    }

    ClearAdvancedInteropSuccess();
    return 0;
}

__declspec(dllexport) int32_t __stdcall OW_Scanner_GetProfileSize(
    const wchar_t* profilePath,
    uint64_t* totalSize,
    uint64_t* accessibleSize)
{
    if (!profilePath || !totalSize || !accessibleSize) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"OW_Scanner_GetProfileSize: invalid arguments");
        return 0;
    }

    *totalSize = 0;
    *accessibleSize = 0;

    try {
        fs::path root(profilePath);
        if (!fs::exists(root)) {
            SetAdvancedInteropError(ERROR_PATH_NOT_FOUND, L"OW_Scanner_GetProfileSize: profile path does not exist");
            return 0;
        }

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

        ClearAdvancedInteropSuccess();
        return 1;
    }
    catch (const std::exception& ex) {
        SetAdvancedExceptionError(L"OW_Scanner_GetProfileSize", &ex);
        return 0;
    }
    catch (...) {
        SetAdvancedExceptionError(L"OW_Scanner_GetProfileSize");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall OW_Vss_IsAvailable(const wchar_t* volumePath)
{
    if (!volumePath) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"OW_Vss_IsAvailable: volumePath is null");
        return 0;
    }

    SC_HANDLE hSCM = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!hSCM) {
        SetAdvancedInteropError(static_cast<int32_t>(GetLastError()), L"OW_Vss_IsAvailable: OpenSCManagerW failed");
        return 0;
    }

    SC_HANDLE hService = OpenServiceW(hSCM, L"VSS", SERVICE_QUERY_STATUS);
    if (!hService) {
        CloseServiceHandle(hSCM);
        SetAdvancedInteropError(static_cast<int32_t>(GetLastError()), L"OW_Vss_IsAvailable: OpenServiceW failed");
        return 0;
    }

    SERVICE_STATUS status;
    BOOL result = QueryServiceStatus(hService, &status);

    CloseServiceHandle(hService);
    CloseServiceHandle(hSCM);

    if (!result) {
        SetAdvancedInteropError(static_cast<int32_t>(GetLastError()), L"OW_Vss_IsAvailable: QueryServiceStatus failed");
        return 0;
    }

    ClearAdvancedInteropSuccess();
    return (status.dwCurrentState == SERVICE_RUNNING) ? 1 : 0;
}

__declspec(dllexport) int32_t __stdcall OW_Vss_CreateSnapshot(
    const wchar_t* volumePath,
    OW_VssSnapshot* result)
{
    if (!volumePath || !result) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"OW_Vss_CreateSnapshot: invalid arguments");
        return 0;
    }

    std::memset(result, 0, sizeof(*result));
    wcscpy_s(result->volumePath, volumePath);
    wcscpy_s(result->errorMessage, L"VSS snapshot creation requires VSS SDK integration");
    SetAdvancedInteropError(ERROR_NOT_SUPPORTED, result->errorMessage);
    return 0;
}

__declspec(dllexport) int32_t __stdcall OW_Vss_DeleteSnapshot([[maybe_unused]] const wchar_t* snapshotId)
{
    if (!snapshotId) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"OW_Vss_DeleteSnapshot: snapshotId is null");
        return 0;
    }
    SetAdvancedInteropError(ERROR_NOT_SUPPORTED, L"OW_Vss_DeleteSnapshot: VSS SDK integration required");
    return 0;
}

__declspec(dllexport) int32_t __stdcall OW_Vss_GetSnapshotPath(
    [[maybe_unused]] const wchar_t* snapshotId,
    [[maybe_unused]] const wchar_t* localPath,
    [[maybe_unused]] wchar_t* snapshotPathBuffer,
    [[maybe_unused]] int32_t bufferLength)
{
    if (!snapshotId || !localPath || !snapshotPathBuffer || bufferLength <= 0) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"OW_Vss_GetSnapshotPath: invalid arguments");
        return 0;
    }
    SetAdvancedInteropError(ERROR_NOT_SUPPORTED, L"OW_Vss_GetSnapshotPath: VSS SDK integration required");
    return 0;
}

__declspec(dllexport) int32_t __stdcall OW_System_ExtractProductKeys(
    OW_ProductKey* keysBuffer,
    int32_t maxKeys,
    int32_t* foundCount)
{
    if (!keysBuffer || maxKeys <= 0 || !foundCount) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"OW_System_ExtractProductKeys: invalid arguments");
        return 0;
    }

    *foundCount = 0;

    HKEY hKey = nullptr;
    if (HKEY hKey = nullptr; RegOpenKeyExW(HKEY_LOCAL_MACHINE,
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
        ClearAdvancedInteropSuccess();
        return *foundCount > 0 ? 1 : 0;
    }

    SetAdvancedInteropError(static_cast<int32_t>(GetLastError()), L"OW_System_ExtractProductKeys: registry access failed");
    return 0;
}

__declspec(dllexport) int32_t __stdcall OW_System_ListDrivers(
    OW_DriverInfo* driversBuffer,
    int32_t maxDrivers,
    int32_t* foundCount,
    int32_t includeInbox)
{
    if (!driversBuffer || maxDrivers <= 0 || !foundCount) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"OW_System_ListDrivers: invalid arguments");
        return 0;
    }

    *foundCount = 0;

    HDEVINFO hDevInfo = SetupDiGetClassDevsW(
        nullptr, nullptr, nullptr,
        DIGCF_ALLCLASSES | DIGCF_PRESENT);

    if (hDevInfo == INVALID_HANDLE_VALUE) {
        SetAdvancedInteropError(static_cast<int32_t>(GetLastError()), L"OW_System_ListDrivers: SetupDiGetClassDevsW failed");
        return 0;
    }

    SP_DEVINFO_DATA devInfoData;
    devInfoData.cbSize = sizeof(SP_DEVINFO_DATA);

    for (DWORD i = 0; SetupDiEnumDeviceInfo(hDevInfo, i, &devInfoData) && *foundCount < maxDrivers; ++i) {
        wchar_t deviceName[256] = {};
        wchar_t manufacturer[256] = {};
        wchar_t driverVersion[64] = {};
        wchar_t infName[260] = {};

        SetupDiGetDeviceRegistryPropertyW(
            hDevInfo, &devInfoData, SPDRP_DEVICEDESC,
            nullptr, reinterpret_cast<PBYTE>(deviceName), sizeof(deviceName), nullptr);

        SetupDiGetDeviceRegistryPropertyW(
            hDevInfo, &devInfoData, SPDRP_MFG,
            nullptr, reinterpret_cast<PBYTE>(manufacturer), sizeof(manufacturer), nullptr);

        if (wcslen(deviceName) == 0) continue;

        SP_DRVINFO_DATA_W drvInfoData;
        drvInfoData.cbSize = sizeof(SP_DRVINFO_DATA_W);

        if (SetupDiBuildDriverInfoList(hDevInfo, &devInfoData, SPDIT_COMPATDRIVER)) {
            if (SetupDiEnumDriverInfoW(hDevInfo, &devInfoData, SPDIT_COMPATDRIVER, 0, &drvInfoData)) {
                swprintf_s(driverVersion, L"%d.%d.%d.%d",
                    HIWORD(drvInfoData.DriverVersion >> 32),
                    LOWORD(drvInfoData.DriverVersion >> 32),
                    HIWORD(drvInfoData.DriverVersion & 0xFFFFFFFF),
                    LOWORD(drvInfoData.DriverVersion & 0xFFFFFFFF));

                bool isInbox = (wcsstr(manufacturer, L"Microsoft") != nullptr);

                if (!includeInbox && isInbox) {
                    SetupDiDestroyDriverInfoList(hDevInfo, &devInfoData, SPDIT_COMPATDRIVER);
                    continue;
                }

                SP_DRVINFO_DETAIL_DATA_W drvDetail;
                drvDetail.cbSize = sizeof(SP_DRVINFO_DETAIL_DATA_W);
                DWORD reqSize = 0;

                SetupDiGetDriverInfoDetailW(hDevInfo, &devInfoData, &drvInfoData,
                    &drvDetail, sizeof(drvDetail), &reqSize);

                wcscpy_s(infName, drvDetail.InfFileName);
            }
            SetupDiDestroyDriverInfoList(hDevInfo, &devInfoData, SPDIT_COMPATDRIVER);
        }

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
    ClearAdvancedInteropSuccess();
    return *foundCount > 0 ? 1 : 0;
}

__declspec(dllexport) int32_t __stdcall OW_System_ExportDrivers(
    const wchar_t* destinationPath,
    int32_t includeInbox,
    OW_ProgressCallback callback)
{
    if (!destinationPath) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"OW_System_ExportDrivers: destinationPath is null");
        return 0;
    }

    std::error_code ec;
    fs::create_directories(destinationPath, ec);
    if (ec) {
        if (callback) callback(L"Failed to create destination directory", 0);
        SetAdvancedInteropError(static_cast<int32_t>(ec.value()), L"OW_System_ExportDrivers: failed to create destination directory");
        return 0;
    }

    std::wstring command = L"pnputil /export-driver * \"";
    command += destinationPath;
    command += L"\"";

    if (callback) callback(L"Exporting drivers using pnputil...", 10);

    STARTUPINFOW si = { sizeof(STARTUPINFOW) };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;

    PROCESS_INFORMATION pi = {};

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
        SetAdvancedInteropError(static_cast<int32_t>(GetLastError()), L"OW_System_ExportDrivers: CreateProcessW failed");
        return 0;
    }

    DWORD waitResult = WaitForSingleObject(pi.hProcess, 300000);

    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);

    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

    if (waitResult == WAIT_TIMEOUT) {
        if (callback) callback(L"Driver export timed out", 0);
        SetAdvancedInteropError(ERROR_TIMEOUT, L"OW_System_ExportDrivers: driver export timed out");
        return 0;
    }

    if (exitCode != 0) {
        if (callback) callback(L"pnputil returned an error", 0);
        SetAdvancedInteropError(static_cast<int32_t>(exitCode), L"OW_System_ExportDrivers: pnputil returned an error");
        return 0;
    }

    if (callback) callback(L"Driver export complete", 100);
    ClearAdvancedInteropSuccess();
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

    OpenWizz::Security::EnableSecurityPrivileges();

    std::vector<BYTE> sidBuf;
    std::wstring sidStr;
    std::wstring profilePath;
    if (!TryResolveDeepRepairTarget(username, result, sidBuf, profilePath, sidStr)) {
        return 0;
    }

    constexpr wchar_t TEMP_KEY[] = L"OW_DEEPREPAIR_TEMP";
    ::RegUnLoadKeyW(HKEY_LOCAL_MACHINE, TEMP_KEY);

    if (::RegLoadKeyW(HKEY_LOCAL_MACHINE, TEMP_KEY, profilePath.c_str()) != ERROR_SUCCESS) {
        result->lastWin32Error = ::GetLastError();
        _snwprintf_s(result->errorDetails, _countof(result->errorDetails), _TRUNCATE,
            L"RegLoadKeyW failed (Win32=%lu). Check privileges and that the user is logged out.",
            result->lastWin32Error);
        return 0;
    }
    result->hiveLoaded = 1;

    PSID userSid = reinterpret_cast<PSID>(sidBuf.data());
    OpenWizz::Security::UniqueLocalPtr systemSid(OpenWizz::Security::GetWellKnownSid(WinLocalSystemSid), OpenWizz::Security::LocalMemoryDeleter{});
    OpenWizz::Security::UniqueLocalPtr adminsSid(OpenWizz::Security::GetWellKnownSid(WinBuiltinAdministratorsSid), OpenWizz::Security::LocalMemoryDeleter{});

    HKEY hHive = nullptr;
    if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE, TEMP_KEY, 0,
        READ_CONTROL | WRITE_DAC | KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE,
        &hHive) == ERROR_SUCCESS) {
        auto onKeyResult = [&](DWORD err) {
            result->keysProcessed++;
            if (err == ERROR_SUCCESS) {
                result->keysSucceeded++;
            }
        };
        RepairRegistryAclTreeRecursive(hHive, userSid, systemSid.get(), adminsSid.get(), READ_CONTROL | WRITE_DAC, onKeyResult);
        ::RegCloseKey(hHive);
    }

    if (::RegUnLoadKeyW(HKEY_LOCAL_MACHINE, TEMP_KEY) == ERROR_SUCCESS) {
        result->hiveUnloaded = 1;
    }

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
    REGSAM viewFlags = 0;
    if (registryView == 1) {
        viewFlags = KEY_WOW64_32KEY;
    }
    else if (registryView == 2) {
        viewFlags = KEY_WOW64_64KEY;
    }

    // Roots to repair: HKCU-equivalent keys in HKEY_USERS
    std::array<wchar_t, 128> sidString{};
    {
        auto rawSid = static_cast<PSID>(userSid.get());
        wchar_t* tmp = nullptr;
        if (::ConvertSidToStringSidW(rawSid, &tmp)) {
            wcsncpy_s(sidString.data(), sidString.size(), tmp, _TRUNCATE);
            ::LocalFree(tmp);
        }
    }
    if (sidString[0] == L'\0') {
        result->lastWin32Error = ERROR_INVALID_SID;
        wcsncpy_s(result->errorMessage, L"Could not convert SID to string", _TRUNCATE);
        return 0;
    }

    HKEY hUserRoot = nullptr;
    REGSAM rootAccess = READ_CONTROL | WRITE_DAC | KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE;
    if (viewFlags) rootAccess |= viewFlags;

    if (::RegOpenKeyExW(HKEY_USERS, sidString.data(), 0, rootAccess, &hUserRoot) == ERROR_SUCCESS) {
        auto onKeyResult = [&](DWORD err) {
            result->keysProcessed++;
            if (err == ERROR_SUCCESS) {
                result->keysRepaired++;
            }
            else {
                result->keysFailed++;
                result->lastWin32Error = err;
            }
        };
        RepairRegistryAclTreeRecursive(hUserRoot, static_cast<PSID>(userSid.get()), systemSid.get(), adminsSid.get(), rootAccess, onKeyResult);
        ::RegCloseKey(hUserRoot);
    }

    result->success = (result->keysFailed == 0) ? 1 : 0;
    if (!result->success)
        _snwprintf_s(result->errorMessage, _countof(result->errorMessage), _TRUNCATE,
                     L"%d key(s) failed ACL repair", result->keysFailed);

    return result->success;
}

} // extern "C"

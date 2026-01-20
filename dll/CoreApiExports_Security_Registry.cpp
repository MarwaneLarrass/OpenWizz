// ============================================================================
// CoreApiExports_Security_Registry.cpp
// Registry ProfileList verification and repair
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "pch.h"
#include "CoreApiExports_Security_Internal.hpp"
#include <sddl.h>
#include <array>
#include <cstddef>

using namespace OpenWizz::Security;

extern "C" {

/// <summary>
/// Verify and repair ProfileList registry entry
/// Ensures ProfileImagePath is correct and Flags=0
/// </summary>
__declspec(dllexport) int32_t __stdcall VerifyProfileListRegistry(
    const wchar_t* profilePath,
    const wchar_t* targetUsername)
{
    if (!profilePath || !targetUsername) {
        return 0;
    }
    
    // Resolve user SID
    UniqueLocalPtr userSid(GetUserSid(targetUsername), LocalMemoryDeleter{});
    if (!userSid) {
        userSid.reset(GetSidFromString(targetUsername));
    }
    if (!userSid) {
        return 0;
    }
    
    // Convert SID to string
    LPWSTR sidString = nullptr;
    if (!::ConvertSidToStringSidW(userSid.get(), &sidString)) {
        return 0;
    }
    
    // Build registry path
    std::array<wchar_t, 512> regPath{};
    _snwprintf_s(regPath.data(), regPath.size(), _TRUNCATE,
                L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList\\%s",
                sidString);
    ::LocalFree(sidString);
    
    // Open registry key
    HKEY hKey = nullptr;
    LONG result = ::RegOpenKeyExW(
        HKEY_LOCAL_MACHINE,
        regPath.data(),
        0,
        KEY_READ | KEY_WRITE,
        &hKey);
    
    if (result != ERROR_SUCCESS) {
        // Key doesn't exist - OK for newly created users
        return 1;
    }
    
    // Helper lambda to read registry value
    auto ReadRegValue = [hKey](const wchar_t* valueName, auto& buffer, DWORD& valueType) -> LONG {
        DWORD size = static_cast<DWORD>(sizeof(buffer));
        return ::RegQueryValueExW(hKey, valueName, nullptr, &valueType,
                                 reinterpret_cast<LPBYTE>(&buffer), &size);
    };
    
    // Helper lambda to write registry value
    auto WriteRegDWord = [hKey](const wchar_t* valueName, DWORD value) {
        return ::RegSetValueExW(hKey, valueName, 0, REG_DWORD,
                              reinterpret_cast<const BYTE*>(&value), sizeof(value));
    };
    
    // Verify/Correct ProfileImagePath
    std::array<wchar_t, MAX_PATH> currentPath{};
    DWORD valueType = 0;
    
    result = ReadRegValue(L"ProfileImagePath", currentPath, valueType);
    
    if (result == ERROR_SUCCESS && valueType == REG_SZ) {
        if (_wcsicmp(currentPath.data(), profilePath) != 0) {
            ::RegSetValueExW(hKey, L"ProfileImagePath", 0, REG_SZ,
                           reinterpret_cast<const BYTE*>(profilePath),
                           static_cast<DWORD>((wcslen(profilePath) + 1) * sizeof(wchar_t)));
        }
    }
    
    // Verify/Correct Flags (must be 0 for normal profile)
    DWORD flags = 0;
    result = ReadRegValue(L"Flags", flags, valueType);
    
    if (result == ERROR_SUCCESS && valueType == REG_DWORD && flags != 0) {
        WriteRegDWord(L"Flags", 0);
    }
    
    // Verify/Correct State (should be 0 when not loaded)
    DWORD state = 0;
    result = ReadRegValue(L"State", state, valueType);
    
    if (result == ERROR_SUCCESS && valueType == REG_DWORD && state != 0) {
        WriteRegDWord(L"State", 0);
    }
    
    // Verify/Correct RefCount (should be 0 when not in use)
    DWORD refCount = 0;
    result = ReadRegValue(L"RefCount", refCount, valueType);
    
    if (result == ERROR_SUCCESS && valueType == REG_DWORD && refCount != 0) {
        WriteRegDWord(L"RefCount", 0);
    }
    
    ::RegCloseKey(hKey);
    
    return 1;
}

} // extern "C"

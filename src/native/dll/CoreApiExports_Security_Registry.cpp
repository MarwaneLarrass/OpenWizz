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
#include <sddl.h>
#include <aclapi.h>
#include <array>
#include <cstddef>
#include <regex>
#include <format>
#include <stack>

using namespace OpenWizz::Security;

namespace {

/// <summary>
/// Detects if a profile path is an atomic/duplicate profile folder
/// These patterns indicate Windows created a new folder during profile migration conflicts
/// </summary>
[[nodiscard]] bool IsAtomicProfilePath(const wchar_t* path) noexcept {
    if (!path || path[0] == L'\0') {
        return false;
    }
    
    std::wstring pathStr(path);
    
    // Common atomic profile suffixes that indicate profile path mismatch
    // This is a critical check for GPSVC login failures
    const std::vector<std::wstring> atomicPatterns = {
        L".ATOMIQUE",
        L".MACHINE-",
        L".000",
        L".001",
        L".002",
        L".V2",
        L".bak",
        L".OLD"
    };
    
    for (const auto& pattern : atomicPatterns) {
        if (pathStr.find(pattern) != std::wstring::npos) {
            return true;
        }
    }
    
    return false;
}

/// <summary>
/// Gets the actual profile path from registry for a given SID
/// </summary>
[[nodiscard]] std::wstring GetProfilePathFromRegistry(const wchar_t* sidString) noexcept {
    if (!sidString || sidString[0] == L'\0') {
        return L"";
    }
    
    std::array<wchar_t, 512> regPath{};
    _snwprintf_s(regPath.data(), regPath.size(), _TRUNCATE,
                L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList\\%s",
                sidString);
    
    HKEY hKey = nullptr;
    if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE, regPath.data(), 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return L"";
    }
    
    std::array<wchar_t, MAX_PATH> profilePath{};
    DWORD pathSize = static_cast<DWORD>(profilePath.size() * sizeof(wchar_t));
    DWORD valueType = 0;
    
    LONG result = ::RegQueryValueExW(hKey, L"ProfileImagePath", nullptr, &valueType,
                                     reinterpret_cast<LPBYTE>(profilePath.data()), &pathSize);
    
    ::RegCloseKey(hKey);
    
    if (result == ERROR_SUCCESS && valueType == REG_SZ) {
        return std::wstring(profilePath.data());
    }
    
    return L"";
}

// ============================================================================
// NTUSER.DAT Internal SID Translation
// Fixes the "Transwiz Gap" - internal registry ACLs still pointing to source SID
// ============================================================================

/// <summary>
/// Compare two SIDs for equality
/// </summary>
[[nodiscard]] bool SidsEqual(PSID sid1, PSID sid2) noexcept {
    if (!sid1 || !sid2) return false;
    return ::EqualSid(sid1, sid2) != FALSE;
}

/// <summary>
/// Clone a SID
/// </summary>
[[nodiscard]] PSID CloneSid(PSID sourceSid) noexcept {
    if (!sourceSid || !::IsValidSid(sourceSid)) return nullptr;
    
    DWORD sidLength = ::GetLengthSid(sourceSid);
    PSID newSid = ::LocalAlloc(LPTR, sidLength);
    if (!newSid) return nullptr;
    
    if (!::CopySid(sidLength, newSid, sourceSid)) {
        ::LocalFree(newSid);
        return nullptr;
    }
    
    return newSid;
}

/// <summary>
/// Translate SIDs in an ACL from source to target
/// Returns new ACL (caller must LocalFree) or nullptr if no changes needed
/// </summary>
[[nodiscard]] PACL TranslateAclSids(PACL sourceAcl, PSID sourceSid, PSID targetSid) noexcept {
    if (!sourceAcl || !sourceSid || !targetSid) return nullptr;
    
    ACL_SIZE_INFORMATION aclSizeInfo{};
    if (!::GetAclInformation(sourceAcl, &aclSizeInfo, sizeof(aclSizeInfo), AclSizeInformation)) {
        return nullptr;
    }
    
    bool needsTranslation = false;
    
    // First pass: check if any ACE contains the source SID
    for (DWORD i = 0; i < aclSizeInfo.AceCount; ++i) {
        LPVOID ace = nullptr;
        if (!::GetAce(sourceAcl, i, &ace)) continue;
        
        auto* aceHeader = static_cast<PACE_HEADER>(ace);
        PSID aceSid = nullptr;
        
        switch (aceHeader->AceType) {
            case ACCESS_ALLOWED_ACE_TYPE:
                aceSid = &(static_cast<PACCESS_ALLOWED_ACE>(ace)->SidStart);
                break;
            case ACCESS_DENIED_ACE_TYPE:
                aceSid = &(static_cast<PACCESS_DENIED_ACE>(ace)->SidStart);
                break;
            default:
                continue;
        }
        
        if (aceSid && SidsEqual(aceSid, sourceSid)) {
            needsTranslation = true;
            break;
        }
    }
    
    if (!needsTranslation) return nullptr;
    
    // Calculate new ACL size (SIDs may have different lengths)
    DWORD sourceSidLen = ::GetLengthSid(sourceSid);
    DWORD targetSidLen = ::GetLengthSid(targetSid);
    LONG sizeDelta = static_cast<LONG>(targetSidLen) - static_cast<LONG>(sourceSidLen);
    
    DWORD sidReplacements = 0;
    for (DWORD i = 0; i < aclSizeInfo.AceCount; ++i) {
        LPVOID ace = nullptr;
        if (!::GetAce(sourceAcl, i, &ace)) continue;
        
        auto* aceHeader = static_cast<PACE_HEADER>(ace);
        PSID aceSid = nullptr;
        
        if (aceHeader->AceType == ACCESS_ALLOWED_ACE_TYPE) {
            aceSid = &(static_cast<PACCESS_ALLOWED_ACE>(ace)->SidStart);
        } else if (aceHeader->AceType == ACCESS_DENIED_ACE_TYPE) {
            aceSid = &(static_cast<PACCESS_DENIED_ACE>(ace)->SidStart);
        }
        
        if (aceSid && SidsEqual(aceSid, sourceSid)) {
            ++sidReplacements;
        }
    }
    
    // Allocate new ACL
    DWORD newAclSize = aclSizeInfo.AclBytesInUse + (sizeDelta * static_cast<LONG>(sidReplacements));
    if (newAclSize < sizeof(ACL)) newAclSize = sizeof(ACL) + 256; // Safety margin
    
    auto* newAcl = static_cast<PACL>(::LocalAlloc(LPTR, newAclSize));
    if (!newAcl) return nullptr;
    
    if (!::InitializeAcl(newAcl, newAclSize, ACL_REVISION)) {
        ::LocalFree(newAcl);
        return nullptr;
    }
    
    // Copy ACEs with SID translation
    for (DWORD i = 0; i < aclSizeInfo.AceCount; ++i) {
        LPVOID ace = nullptr;
        if (!::GetAce(sourceAcl, i, &ace)) continue;
        
        auto* aceHeader = static_cast<PACE_HEADER>(ace);
        PSID aceSid = nullptr;
        ACCESS_MASK accessMask = 0;
        
        if (aceHeader->AceType == ACCESS_ALLOWED_ACE_TYPE) {
            auto* allowedAce = static_cast<PACCESS_ALLOWED_ACE>(ace);
            aceSid = &allowedAce->SidStart;
            accessMask = allowedAce->Mask;
        } else if (aceHeader->AceType == ACCESS_DENIED_ACE_TYPE) {
            auto* deniedAce = static_cast<PACCESS_DENIED_ACE>(ace);
            aceSid = &deniedAce->SidStart;
            accessMask = deniedAce->Mask;
        } else {
            // Copy unknown ACE types as-is
            ::AddAce(newAcl, ACL_REVISION, MAXDWORD, ace, aceHeader->AceSize);
            continue;
        }
        
        // Determine which SID to use
        PSID sidToUse = aceSid;
        if (SidsEqual(aceSid, sourceSid)) {
            sidToUse = targetSid;
        }
        
        // Add the ACE with potentially translated SID
        if (aceHeader->AceType == ACCESS_ALLOWED_ACE_TYPE) {
            ::AddAccessAllowedAceEx(newAcl, ACL_REVISION, 
                aceHeader->AceFlags, accessMask, sidToUse);
        } else {
            ::AddAccessDeniedAceEx(newAcl, ACL_REVISION,
                aceHeader->AceFlags, accessMask, sidToUse);
        }
    }
    
    return newAcl;
}

/// <summary>
/// Recursively translate SIDs in registry key security descriptors
/// </summary>
void TranslateRegistryKeySecurityRecursive(
    HKEY hKey,
    PSID sourceSid,
    PSID targetSid,
    int32_t* keysProcessed,
    int32_t* keysTranslated) noexcept
{
    if (!hKey || !sourceSid || !targetSid) return;
    
    // Get current security descriptor
    DWORD sdSize = 0;
    LONG result = ::RegGetKeySecurity(hKey, 
        OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
        nullptr, &sdSize);
    
    if (result == ERROR_INSUFFICIENT_BUFFER && sdSize > 0) {
        auto sdBuffer = std::make_unique<BYTE[]>(sdSize);
        auto* pSD = reinterpret_cast<PSECURITY_DESCRIPTOR>(sdBuffer.get());
        
        result = ::RegGetKeySecurity(hKey,
            OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
            pSD, &sdSize);
        
        if (result == ERROR_SUCCESS) {
            if (keysProcessed) ++(*keysProcessed);
            
            // Check/translate owner
            PSID owner = nullptr;
            BOOL ownerDefaulted = FALSE;
            bool ownerChanged = false;
            
            if (::GetSecurityDescriptorOwner(pSD, &owner, &ownerDefaulted) && owner) {
                if (SidsEqual(owner, sourceSid)) {
                    ownerChanged = true;
                }
            }
            
            // Check/translate DACL
            PACL dacl = nullptr;
            BOOL daclPresent = FALSE;
            BOOL daclDefaulted = FALSE;
            PACL newDacl = nullptr;
            
            if (::GetSecurityDescriptorDacl(pSD, &daclPresent, &dacl, &daclDefaulted) && 
                daclPresent && dacl) {
                newDacl = TranslateAclSids(dacl, sourceSid, targetSid);
            }
            
            // Apply changes if needed
            if (ownerChanged || newDacl) {
                SECURITY_INFORMATION si = 0;
                
                if (ownerChanged) {
                    si |= OWNER_SECURITY_INFORMATION;
                }
                if (newDacl) {
                    si |= DACL_SECURITY_INFORMATION;
                }
                
                // Build new security descriptor
                SECURITY_DESCRIPTOR newSD{};
                ::InitializeSecurityDescriptor(&newSD, SECURITY_DESCRIPTOR_REVISION);
                
                if (ownerChanged) {
                    ::SetSecurityDescriptorOwner(&newSD, targetSid, FALSE);
                } else if (owner) {
                    ::SetSecurityDescriptorOwner(&newSD, owner, ownerDefaulted);
                }
                
                if (newDacl) {
                    ::SetSecurityDescriptorDacl(&newSD, TRUE, newDacl, FALSE);
                } else if (daclPresent && dacl) {
                    ::SetSecurityDescriptorDacl(&newSD, daclPresent, dacl, daclDefaulted);
                }
                
                result = ::RegSetKeySecurity(hKey, si, &newSD);
                
                if (result == ERROR_SUCCESS && keysTranslated) {
                    ++(*keysTranslated);
                }
                
                if (newDacl) {
                    ::LocalFree(newDacl);
                }
            }
        }
    }
    
    // Enumerate and process subkeys
    DWORD subKeyIndex = 0;
    std::array<wchar_t, 256> subKeyName{};
    
    while (true) {
        DWORD nameLen = static_cast<DWORD>(subKeyName.size());
        result = ::RegEnumKeyExW(hKey, subKeyIndex, subKeyName.data(), 
            &nameLen, nullptr, nullptr, nullptr, nullptr);
        
        if (result != ERROR_SUCCESS) break;
        
        HKEY hSubKey = nullptr;
        result = ::RegOpenKeyExW(hKey, subKeyName.data(), 0,
            KEY_READ | KEY_WRITE | READ_CONTROL | WRITE_OWNER | WRITE_DAC,
            &hSubKey);
        
        if (result == ERROR_SUCCESS) {
            TranslateRegistryKeySecurityRecursive(hSubKey, sourceSid, targetSid,
                keysProcessed, keysTranslated);
            ::RegCloseKey(hSubKey);
        }
        
        ++subKeyIndex;
    }
}

} // anonymous namespace

extern "C" {

/// <summary>
/// Verify and repair ProfileList registry entry
/// Ensures ProfileImagePath is correct and Flags=0
/// This is critical for fixing GPSVC login failures ("Accès refusé")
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
    
    // Check for atomic profile path mismatch
    // This is a common cause of "Échec de la connexion par le service Client de stratégie de groupe"
    std::wstring actualRegistryPath = GetProfilePathFromRegistry(sidString);
    if (!actualRegistryPath.empty() && IsAtomicProfilePath(actualRegistryPath.c_str())) {
        // Registry points to an atomic folder - this may be intentional or a problem
        // Log this for diagnostic purposes
        // The path in registry is different from expected, verify it exists
        DWORD attrs = ::GetFileAttributesW(actualRegistryPath.c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            // Registry points to non-existent atomic folder - needs correction
            // Fall through to update it
        }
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
    // This MUST point to the correct profile folder for GPSVC to work
    std::array<wchar_t, MAX_PATH> currentPath{};
    DWORD valueType = 0;
    
    result = ReadRegValue(L"ProfileImagePath", currentPath, valueType);
    
    if (result == ERROR_SUCCESS && valueType == REG_SZ) {
        // Check if paths differ (case-insensitive comparison)
        if (_wcsicmp(currentPath.data(), profilePath) != 0) {
            // Verify the provided path actually exists before updating
            DWORD attrs = ::GetFileAttributesW(profilePath);
            if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
                ::RegSetValueExW(hKey, L"ProfileImagePath", 0, REG_SZ,
                               reinterpret_cast<const BYTE*>(profilePath),
                               static_cast<DWORD>((wcslen(profilePath) + 1) * sizeof(wchar_t)));
            }
        }
    }
    
    // Verify/Correct Flags (must be 0 for normal profile)
    // Non-zero flags can prevent profile loading
    DWORD flags = 0;
    result = ReadRegValue(L"Flags", flags, valueType);
    
    if (result == ERROR_SUCCESS && valueType == REG_DWORD && flags != 0) {
        // Flag 0x01 = Temporary profile - must be cleared
        // Flag 0x02 = Mandatory profile - usually intentional
        // Flag 0x08 = Profile being deleted - must be cleared
        if (flags == 0x01 || flags == 0x08) {
            WriteRegDWord(L"Flags", 0);
        }
    }
    
    // Verify/Correct State (should be 0 when profile not loaded)
    // Non-zero state can indicate orphaned profile or loading error
    DWORD state = 0;
    result = ReadRegValue(L"State", state, valueType);
    
    if (result == ERROR_SUCCESS && valueType == REG_DWORD && state != 0) {
        // State should be 0 when user is not logged in
        // Reset to allow fresh profile load
        WriteRegDWord(L"State", 0);
    }
    
    // Verify/Correct RefCount (should be 0 when profile not in use)
    // Non-zero RefCount can prevent profile unloading/reloading
    DWORD refCount = 0;
    result = ReadRegValue(L"RefCount", refCount, valueType);
    
    if (result == ERROR_SUCCESS && valueType == REG_DWORD && refCount != 0) {
        WriteRegDWord(L"RefCount", 0);
    }
    
    // Ensure FullProfile is set (indicates complete profile, not temporary)
    DWORD fullProfile = 0;
    result = ReadRegValue(L"FullProfile", fullProfile, valueType);
    
    if (result != ERROR_SUCCESS || fullProfile != 1) {
        WriteRegDWord(L"FullProfile", 1);
    }
    
    ::RegCloseKey(hKey);
    
    return 1;
}

/// <summary>
/// Gets the actual profile path from registry for a username
/// Useful for detecting atomic folder mismatches
/// </summary>
__declspec(dllexport) int32_t __stdcall GetActualProfilePath(
    const wchar_t* targetUsername,
    wchar_t* outBuffer,
    int32_t bufferSize)
{
    if (!targetUsername || !outBuffer || bufferSize < 2) {
        return 0;
    }
    
    outBuffer[0] = L'\0';
    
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
    
    std::wstring profilePath = GetProfilePathFromRegistry(sidString);
    ::LocalFree(sidString);
    
    if (profilePath.empty()) {
        return 0;
    }
    
    // Copy to output buffer
    wcsncpy_s(outBuffer, static_cast<size_t>(bufferSize), profilePath.c_str(), _TRUNCATE);
    
    // Return 2 if it's an atomic path (potential issue), 1 if normal
    return IsAtomicProfilePath(profilePath.c_str()) ? 2 : 1;
}

// ============================================================================
// NTUSER.DAT SID Translation Export
// This fixes the "Transwiz Gap" - the critical missing piece in profile migration
// ============================================================================

#pragma pack(push, 4)
struct SidTranslationResult {
    int32_t success = 0;
    int32_t keysProcessed = 0;
    int32_t keysTranslated = 0;
    int32_t hiveLoaded = 0;
    int32_t hiveUnloaded = 0;
    std::array<wchar_t, 512> errorMessage{};
    int32_t lastWin32Error = 0;
};
#pragma pack(pop)

/// <summary>
/// Translate SIDs inside NTUSER.DAT registry hive
/// This is CRITICAL for fixing "Échec de la connexion - Accès refusé" after migration
/// 
/// The function:
/// 1. Loads the NTUSER.DAT hive with RegLoadKey
/// 2. Recursively scans all keys for security descriptors
/// 3. Replaces source SID with target SID in owners and ACLs
/// 4. Unloads and saves the hive
/// </summary>
__declspec(dllexport) int32_t __stdcall TranslateNtuserDatSids(
    const wchar_t* ntuserDatPath,
    const wchar_t* sourceSidString,
    const wchar_t* targetSidString,
    SidTranslationResult* result)
{
    if (result) {
        *result = SidTranslationResult{};
    }
    
    if (!ntuserDatPath || !sourceSidString || !targetSidString) {
        if (result) {
            result->lastWin32Error = ERROR_INVALID_PARAMETER;
            std::copy_n(L"Invalid parameters", 19, result->errorMessage.data());
        }
        return 0;
    }
    
    // Verify NTUSER.DAT exists
    const DWORD attrs = ::GetFileAttributesW(ntuserDatPath);
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        if (result) {
            result->lastWin32Error = ::GetLastError();
            std::copy_n(L"NTUSER.DAT not found", 21, result->errorMessage.data());
        }
        return 0;
    }
    
    // Enable required privileges
    EnableSecurityPrivileges();
    
    // Also enable SE_RESTORE_NAME and SE_BACKUP_NAME for RegLoadKey
    // Intentionally ignore return values - privileges are best-effort for hive operations
    (void)EnablePrivilege(SE_RESTORE_NAME);
    (void)EnablePrivilege(SE_BACKUP_NAME);
    
    // Parse SIDs
    UniqueLocalPtr sourceSid(GetSidFromString(sourceSidString), LocalMemoryDeleter{});
    UniqueLocalPtr targetSid(GetSidFromString(targetSidString), LocalMemoryDeleter{});
    
    if (!sourceSid) {
        if (result) {
            result->lastWin32Error = ::GetLastError();
            _snwprintf_s(result->errorMessage.data(), result->errorMessage.size(), _TRUNCATE,
                        L"Invalid source SID: %s", sourceSidString);
        }
        return 0;
    }
    
    if (!targetSid) {
        if (result) {
            result->lastWin32Error = ::GetLastError();
            _snwprintf_s(result->errorMessage.data(), result->errorMessage.size(), _TRUNCATE,
                        L"Invalid target SID: %s", targetSidString);
        }
        return 0;
    }
    
    // Generate unique key name for loading hive
    DWORD tickCount = ::GetTickCount();
    std::array<wchar_t, 64> tempKeyName{};
    _snwprintf_s(tempKeyName.data(), tempKeyName.size(), _TRUNCATE,
                L"OpenWizz_Temp_%u", tickCount);
    
    // Temporarily remove Hidden/System attributes from NTUSER.DAT
    DWORD originalAttrs = attrs;
    if ((attrs & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0) {
        DWORD newAttrs = attrs & ~(FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM);
        if (newAttrs == 0) newAttrs = FILE_ATTRIBUTE_NORMAL;
        ::SetFileAttributesW(ntuserDatPath, newAttrs);
    }
    
    // Load the hive
    LONG loadResult = ::RegLoadKeyW(HKEY_USERS, tempKeyName.data(), ntuserDatPath);
    
    if (loadResult != ERROR_SUCCESS) {
        // Restore attributes
        ::SetFileAttributesW(ntuserDatPath, originalAttrs);
        
        if (result) {
            result->lastWin32Error = loadResult;
            _snwprintf_s(result->errorMessage.data(), result->errorMessage.size(), _TRUNCATE,
                        L"RegLoadKey failed with error %d - hive may be in use or corrupted", loadResult);
        }
        return 0;
    }
    
    if (result) {
        result->hiveLoaded = 1;
    }
    
    // Open the loaded hive root
    HKEY hLoadedHive = nullptr;
    LONG openResult = ::RegOpenKeyExW(HKEY_USERS, tempKeyName.data(), 0,
        KEY_READ | KEY_WRITE | READ_CONTROL | WRITE_OWNER | WRITE_DAC,
        &hLoadedHive);
    
    int32_t keysProcessed = 0;
    int32_t keysTranslated = 0;
    
    if (openResult == ERROR_SUCCESS && hLoadedHive) {
        // Perform recursive SID translation
        TranslateRegistryKeySecurityRecursive(
            hLoadedHive,
            sourceSid.get(),
            targetSid.get(),
            &keysProcessed,
            &keysTranslated);
        
        ::RegCloseKey(hLoadedHive);
    }
    
    // Unload the hive (saves changes)
    LONG unloadResult = ::RegUnLoadKeyW(HKEY_USERS, tempKeyName.data());
    
    // Restore original attributes
    ::SetFileAttributesW(ntuserDatPath, originalAttrs);
    
    if (result) {
        result->keysProcessed = keysProcessed;
        result->keysTranslated = keysTranslated;
        result->hiveUnloaded = (unloadResult == ERROR_SUCCESS) ? 1 : 0;
        
        if (unloadResult != ERROR_SUCCESS) {
            result->lastWin32Error = unloadResult;
            _snwprintf_s(result->errorMessage.data(), result->errorMessage.size(), _TRUNCATE,
                        L"RegUnLoadKey failed with error %d", unloadResult);
        } else if (keysTranslated > 0) {
            result->success = 1;
            _snwprintf_s(result->errorMessage.data(), result->errorMessage.size(), _TRUNCATE,
                        L"Translated %d of %d registry keys", keysTranslated, keysProcessed);
        } else if (keysProcessed > 0) {
            result->success = 1;
            _snwprintf_s(result->errorMessage.data(), result->errorMessage.size(), _TRUNCATE,
                        L"Scanned %d keys, no SID translations needed", keysProcessed);
        } else {
            result->success = 1;
            std::copy_n(L"No registry keys found to process", 35, result->errorMessage.data());
        }
    }
    
    return (unloadResult == ERROR_SUCCESS) ? 1 : 0;
}

/// <summary>
/// Simplified version for integration - translates NTUSER.DAT using usernames
/// Automatically resolves SIDs from source and target usernames
/// </summary>
__declspec(dllexport) int32_t __stdcall TranslateNtuserDatByUsername(
    const wchar_t* profilePath,
    const wchar_t* sourceUsername,
    const wchar_t* targetUsername)
{
    if (!profilePath || !sourceUsername || !targetUsername) {
        return 0;
    }
    
    // Resolve source SID
    UniqueLocalPtr sourceSid(GetUserSid(sourceUsername), LocalMemoryDeleter{});
    if (!sourceSid) {
        return 0; // Source user doesn't exist on this machine - likely expected for migration
    }
    
    // Resolve target SID
    UniqueLocalPtr targetSid(GetUserSid(targetUsername), LocalMemoryDeleter{});
    if (!targetSid) {
        return 0; // Target user must exist
    }
    
    // Convert SIDs to strings
    LPWSTR sourceSidStr = nullptr;
    LPWSTR targetSidStr = nullptr;
    
    if (!::ConvertSidToStringSidW(sourceSid.get(), &sourceSidStr)) {
        return 0;
    }
    
    if (!::ConvertSidToStringSidW(targetSid.get(), &targetSidStr)) {
        ::LocalFree(sourceSidStr);
        return 0;
    }
    
    // Build NTUSER.DAT path
    std::wstring ntuserPath = std::wstring(profilePath) + L"\\NTUSER.DAT";
    
    // Perform translation
    SidTranslationResult result{};
    int32_t translationResult = TranslateNtuserDatSids(
        ntuserPath.c_str(),
        sourceSidStr,
        targetSidStr,
        &result);
    
    ::LocalFree(sourceSidStr);
    ::LocalFree(targetSidStr);
    
    return translationResult;
}

} // extern "C"

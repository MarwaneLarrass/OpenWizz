// ============================================================================
// CoreApiExports_Security.cpp
// Security and ACL management exports for profile migration
//
// Purpose:
// - Repair NTFS permissions on migrated user profiles
// - Fix GPSVC (Group Policy Client) access denied errors
// - Handle NTUSER.DAT ACL restoration
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "pch.h"
#include "CoreApiExports_Internal.hpp"
#include <aclapi.h>
#include <sddl.h>
#include <userenv.h>
#include <lm.h>
#include <format>
#include <array>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "userenv.lib")
#pragma comment(lib, "Netapi32.lib")

using namespace MigrationTool;

// Forward declarations
extern "C" {
    __declspec(dllexport) int32_t __stdcall VerifyProfileListRegistry(
        const wchar_t* profilePath,
        const wchar_t* targetUsername);

    __declspec(dllexport) int32_t __stdcall DeepRepairUserProfile(
        const wchar_t* targetUsername,
        DeepRepairResult* result);

    __declspec(dllexport) int32_t __stdcall DeepRepairUserProfile_Simple(
        const wchar_t* targetUsername);
}

namespace {

// ============================================================================
// Helper Structures
// ============================================================================

struct SidDeleter {
    void operator()(PSID sid) const noexcept {
        if (sid) ::FreeSid(sid);
    }
};

struct LocalMemoryDeleter {
    void operator()(void* ptr) const noexcept {
        if (ptr) ::LocalFree(ptr);
    }
};

using UniqueSid = std::unique_ptr<void, SidDeleter>;
using UniqueLocalPtr = std::unique_ptr<void, LocalMemoryDeleter>;

// ============================================================================
// SID Resolution Helpers
// ============================================================================

/// <summary>
/// Get the SID for a well-known account (SYSTEM, Administrators, etc.)
/// </summary>
[[nodiscard]] PSID GetWellKnownSid(WELL_KNOWN_SID_TYPE sidType) noexcept {
    DWORD sidSize = SECURITY_MAX_SID_SIZE;
    PSID sid = ::LocalAlloc(LPTR, sidSize);
    
    if (!sid) return nullptr;
    
    if (!::CreateWellKnownSid(sidType, nullptr, sid, &sidSize)) {
        ::LocalFree(sid);
        return nullptr;
    }
    
    return sid;
}

/// <summary>
/// Resolve username to SID
/// </summary>
[[nodiscard]] PSID GetUserSid(const wchar_t* username) noexcept {
    if (!username || username[0] == L'\0') return nullptr;
    
    // First call to get required buffer sizes
    DWORD sidSize = 0;
    DWORD domainSize = 0;
    SID_NAME_USE sidType;
    
    ::LookupAccountNameW(
        nullptr,        // Local computer
        username,
        nullptr,        // SID buffer (nullptr to get size)
        &sidSize,
        nullptr,        // Domain buffer (nullptr to get size)
        &domainSize,
        &sidType);
    
    if (sidSize == 0) return nullptr;
    
    // Allocate buffers
    PSID sid = ::LocalAlloc(LPTR, sidSize);
    auto domainBuffer = std::make_unique<wchar_t[]>(domainSize);
    
    if (!sid) return nullptr;
    
    // Actual lookup
    if (!::LookupAccountNameW(
            nullptr,
            username,
            sid,
            &sidSize,
            domainBuffer.get(),
            &domainSize,
            &sidType)) {
        ::LocalFree(sid);
        return nullptr;
    }
    
    return sid;
}

/// <summary>
/// Get SID from a SID string (S-1-5-21-...)
/// </summary>
[[nodiscard]] PSID GetSidFromString(const wchar_t* sidString) noexcept {
    if (!sidString || sidString[0] == L'\0') return nullptr;
    
    PSID sid = nullptr;
    if (!::ConvertStringSidToSidW(sidString, &sid)) {
        return nullptr;
    }
    
    return sid;
}

// ============================================================================
// ACL Construction Helpers
// ============================================================================

/// <summary>
/// Build an ACL with full control for specified SIDs
/// CRITICAL: Includes 6 SIDs for Windows 10/11 compatibility
/// - User, SYSTEM, Administrators (Full Control)
/// - Interactive, Authenticated Users (Read/Execute)
/// - ALL APPLICATION PACKAGES (Read/Execute) - Required for UWP apps
/// </summary>
[[nodiscard]] PACL BuildFullControlAcl(
    PSID userSid,
    PSID systemSid,
    PSID adminsSid,
    bool enableInheritance) noexcept 
{
    if (!userSid || !systemSid || !adminsSid) return nullptr;
    
    // ========================================================================
    // CRITICAL FIX: 6 SIDs required for Windows 10/11
    // ========================================================================
    
    // Get Interactive Users SID (S-1-5-4)
    UniqueLocalPtr interactiveSid(
        GetWellKnownSid(WinInteractiveSid), 
        LocalMemoryDeleter{});
    
    // Get Authenticated Users SID (S-1-5-11)
    UniqueLocalPtr authenticatedSid(
        GetWellKnownSid(WinAuthenticatedUserSid), 
        LocalMemoryDeleter{});
    
    // Get ALL APPLICATION PACKAGES SID (S-1-15-2-1) - CRITICAL for Windows 10/11 UWP apps!
    // Without this, Start Menu, Settings, modern apps will fail
    UniqueLocalPtr allAppPackagesSid(
        GetWellKnownSid(WinBuiltinAnyPackageSid), 
        LocalMemoryDeleter{});
    
    // Count valid SIDs - minimum 3 (User, SYSTEM, Admins)
    size_t numEntries = 3;
    if (interactiveSid) ++numEntries;
    if (authenticatedSid) ++numEntries;
    if (allAppPackagesSid) ++numEntries;
    
    // Access flags
    constexpr DWORD fullControlMask = GENERIC_ALL;
    constexpr DWORD readExecuteMask = GENERIC_READ | GENERIC_EXECUTE;
    
    // Inheritance flags for containers (folders)
    const DWORD inheritFlags = enableInheritance 
        ? (CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE) 
        : 0;
    
    // Build EXPLICIT_ACCESS entries (max 6 entries)
    constexpr size_t MAX_ACES = 6;
    std::array<EXPLICIT_ACCESS_W, MAX_ACES> ea{};
    size_t aceIndex = 0;
    
    // Entry 0: User - Full Control
    ea[aceIndex].grfAccessPermissions = fullControlMask;
    ea[aceIndex].grfAccessMode = SET_ACCESS;
    ea[aceIndex].grfInheritance = inheritFlags;
    ea[aceIndex].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea[aceIndex].Trustee.TrusteeType = TRUSTEE_IS_USER;
    ea[aceIndex].Trustee.ptstrName = static_cast<LPWSTR>(userSid);
    ++aceIndex;
    
    // Entry 1: SYSTEM - Full Control (Critical for GPSVC!)
    ea[aceIndex].grfAccessPermissions = fullControlMask;
    ea[aceIndex].grfAccessMode = SET_ACCESS;
    ea[aceIndex].grfInheritance = inheritFlags;
    ea[aceIndex].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea[aceIndex].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    ea[aceIndex].Trustee.ptstrName = static_cast<LPWSTR>(systemSid);
    ++aceIndex;
    
    // Entry 2: Administrators - Full Control
    ea[aceIndex].grfAccessPermissions = fullControlMask;
    ea[aceIndex].grfAccessMode = SET_ACCESS;
    ea[aceIndex].grfInheritance = inheritFlags;
    ea[aceIndex].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea[aceIndex].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    ea[aceIndex].Trustee.ptstrName = static_cast<LPWSTR>(adminsSid);
    ++aceIndex;
    
    // Entry 3: Interactive - Read/Execute (CRITICAL for user logon!)
    if (interactiveSid) {
        ea[aceIndex].grfAccessPermissions = readExecuteMask;
        ea[aceIndex].grfAccessMode = SET_ACCESS;
        ea[aceIndex].grfInheritance = inheritFlags;
        ea[aceIndex].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea[aceIndex].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        ea[aceIndex].Trustee.ptstrName = static_cast<LPWSTR>(interactiveSid.get());
        ++aceIndex;
    }
    
    // Entry 4: Authenticated Users - Read/Execute (CRITICAL for user logon!)
    if (authenticatedSid) {
        ea[aceIndex].grfAccessPermissions = readExecuteMask;
        ea[aceIndex].grfAccessMode = SET_ACCESS;
        ea[aceIndex].grfInheritance = inheritFlags;
        ea[aceIndex].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea[aceIndex].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        ea[aceIndex].Trustee.ptstrName = static_cast<LPWSTR>(authenticatedSid.get());
        ++aceIndex;
    }
    
    // Entry 5: ALL APPLICATION PACKAGES - Read/Execute (CRITICAL for Windows 10/11 UWP!)
    // Without this: Start Menu, Settings, Photos, Calculator won't work
    if (allAppPackagesSid) {
        ea[aceIndex].grfAccessPermissions = readExecuteMask;
        ea[aceIndex].grfAccessMode = SET_ACCESS;
        ea[aceIndex].grfInheritance = inheritFlags;
        ea[aceIndex].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea[aceIndex].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        ea[aceIndex].Trustee.ptstrName = static_cast<LPWSTR>(allAppPackagesSid.get());
        ++aceIndex;
    }
    
    // Create the ACL with actual number of entries
    PACL acl = nullptr;
    const DWORD result = ::SetEntriesInAclW(static_cast<ULONG>(aceIndex), ea.data(), nullptr, &acl);
    
    if (result != ERROR_SUCCESS) {
        return nullptr;
    }
    
    return acl;
}

// ============================================================================
// File Attribute Helpers
// ============================================================================

/// <summary>
/// RAII wrapper to temporarily remove Hidden/System attributes
/// CRITICAL FIX: Added keepModified parameter for NTUSER.DAT
/// When keepModified=true, attributes are NOT restored (fixes GPSVC access denied)
/// </summary>
class FileAttributeGuard {
public:
    explicit FileAttributeGuard(const wchar_t* path, bool keepModified = false) noexcept 
        : m_path(path ? path : L"")
        , m_originalAttributes(INVALID_FILE_ATTRIBUTES)
        , m_modified(false)
        , m_keepModified(keepModified)
    {
        if (m_path.empty()) return;
        
        m_originalAttributes = ::GetFileAttributesW(m_path.c_str());
        
        if (m_originalAttributes == INVALID_FILE_ATTRIBUTES) return;
        
        // Check if we need to modify attributes
        const DWORD problematicAttrs = FILE_ATTRIBUTE_HIDDEN | 
                                        FILE_ATTRIBUTE_SYSTEM | 
                                        FILE_ATTRIBUTE_READONLY;
        
        if (m_originalAttributes & problematicAttrs) {
            // Remove problematic attributes, keep FILE_ATTRIBUTE_NORMAL
            DWORD newAttrs = m_originalAttributes & ~problematicAttrs;
            if (newAttrs == 0) {
                newAttrs = FILE_ATTRIBUTE_NORMAL;
            }
            if (::SetFileAttributesW(m_path.c_str(), newAttrs)) {
                m_modified = true;
            }
        }
    }
    
    ~FileAttributeGuard() noexcept {
        Restore();
    }
    
    void Restore() noexcept {
        // CRITICAL FIX: Don't restore if keepModified is true (for NTUSER.DAT)
        // This ensures SYSTEM can still access the file after ACL repair
        if (!m_keepModified && m_modified && !m_path.empty() && 
            m_originalAttributes != INVALID_FILE_ATTRIBUTES) {
            ::SetFileAttributesW(m_path.c_str(), m_originalAttributes);
            m_modified = false;
        }
    }
    
    [[nodiscard]] bool WasModified() const noexcept { return m_modified; }
    
    // Non-copyable
    FileAttributeGuard(const FileAttributeGuard&) = delete;
    FileAttributeGuard& operator=(const FileAttributeGuard&) = delete;
    
private:
    std::wstring m_path;
    DWORD m_originalAttributes;
    bool m_modified;
    bool m_keepModified;  // If true, don't restore attributes in destructor
};

// ============================================================================
// Core Security Functions
// ============================================================================

/// <summary>
/// Apply security descriptor to a single path
/// </summary>
[[nodiscard]] DWORD ApplySecurityToPath(
    const wchar_t* path,
    PSID ownerSid,
    PACL dacl,
    bool isDirectory) noexcept 
{
    if (!path || !ownerSid || !dacl) {
        return ERROR_INVALID_PARAMETER;
    }
    
    // For files, temporarily modify attributes if needed
    FileAttributeGuard attrGuard(isDirectory ? nullptr : path);
    
    // Security information to set
    SECURITY_INFORMATION secInfo = 
        OWNER_SECURITY_INFORMATION | 
        DACL_SECURITY_INFORMATION |
        PROTECTED_DACL_SECURITY_INFORMATION;  // Prevent inheritance from parent
    
    // Apply security
    DWORD result = ::SetNamedSecurityInfoW(
        const_cast<LPWSTR>(path),
        isDirectory ? SE_FILE_OBJECT : SE_FILE_OBJECT,
        secInfo,
        ownerSid,
        nullptr,        // Group SID (not changing)
        dacl,
        nullptr);       // SACL (not changing)
    
    return result;
}

/// <summary>
/// Recursively apply security to directory tree
/// </summary>
[[nodiscard]] bool ApplySecurityRecursive(
    const std::wstring& path,
    PSID ownerSid,
    PACL folderDacl,
    PACL fileDacl,
    int32_t* processedCount,
    int32_t* errorCount) noexcept 
{
    if (processedCount) (*processedCount)++;
    
    // Apply to this directory
    DWORD result = ApplySecurityToPath(path.c_str(), ownerSid, folderDacl, true);
    if (result != ERROR_SUCCESS) {
        if (errorCount) (*errorCount)++;
    }
    
    // Find all items in directory
    std::wstring searchPath = path + L"\\*";
    WIN32_FIND_DATAW findData = {};
    HANDLE hFind = ::FindFirstFileW(searchPath.c_str(), &findData);
    
    if (hFind == INVALID_HANDLE_VALUE) {
        return result == ERROR_SUCCESS;
    }
    
    do {
        // Skip . and ..
        if (wcscmp(findData.cFileName, L".") == 0 ||
            wcscmp(findData.cFileName, L"..") == 0) {
            continue;
        }
        
        std::wstring itemPath = path + L"\\" + findData.cFileName;
        
        if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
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
            if (processedCount) (*processedCount)++;
            
            DWORD fileResult = ApplySecurityToPath(
                itemPath.c_str(), 
                ownerSid, 
                fileDacl, 
                false);
            
            if (fileResult != ERROR_SUCCESS) {
                if (errorCount) (*errorCount)++;
            }
        }
    } while (::FindNextFileW(hFind, &findData));
    
    ::FindClose(hFind);
    return true;
}

// ============================================================================
// Deep Registry Repair Helpers (v3.2 - Critical Fix for ATOMIQUE profiles)
// ============================================================================

/// <summary>
/// Get the REAL profile path from the registry (not guessing!)
/// Reads HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList\{SID}\ProfileImagePath
/// </summary>
/// <param name="userSid">User's SID</param>
/// <param name="outPath">Output buffer for the profile path</param>
/// <param name="outPathSize">Size of output buffer in characters</param>
/// <returns>true on success, false on failure</returns>
[[nodiscard]] bool GetProfilePathFromRegistry(
    PSID userSid,
    wchar_t* outPath,
    size_t outPathSize) noexcept
{
    if (!userSid || !outPath || outPathSize == 0) return false;

    // Convert SID to string
    LPWSTR sidString = nullptr;
    if (!::ConvertSidToStringSidW(userSid, &sidString)) {
        return false;
    }

    // Build registry path
    wchar_t regPath[512];
    _snwprintf_s(regPath, _countof(regPath), _TRUNCATE,
                L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList\\%s",
                sidString);
    ::LocalFree(sidString);

    // Open registry key (read-only)
    HKEY hKey = nullptr;
    LONG result = ::RegOpenKeyExW(
        HKEY_LOCAL_MACHINE,
        regPath,
        0,
        KEY_READ,
        &hKey);

    if (result != ERROR_SUCCESS) {
        return false;
    }

    // Read ProfileImagePath
    DWORD valueType = 0;
    DWORD dataSize = static_cast<DWORD>(outPathSize * sizeof(wchar_t));
    result = ::RegQueryValueExW(
        hKey,
        L"ProfileImagePath",
        nullptr,
        &valueType,
        reinterpret_cast<LPBYTE>(outPath),
        &dataSize);

    ::RegCloseKey(hKey);

    return (result == ERROR_SUCCESS && valueType == REG_SZ);
}

/// <summary>
/// Clear HIDDEN and SYSTEM attributes from NTUSER.DAT
/// CRITICAL: These attributes must be removed before RegLoadKey or userinit will reject the file
/// </summary>
/// <param name="ntuserDatPath">Full path to NTUSER.DAT</param>
/// <returns>true on success, false on failure</returns>
[[nodiscard]] bool ClearFileAttributes(const wchar_t* ntuserDatPath) noexcept
{
    if (!ntuserDatPath) return false;

    // Get current attributes
    DWORD attrs = ::GetFileAttributesW(ntuserDatPath);
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        return false;
    }

    // Remove HIDDEN and SYSTEM flags
    DWORD newAttrs = attrs & ~(FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM);

    // Only update if something changed
    if (newAttrs != attrs) {
        if (!::SetFileAttributesW(ntuserDatPath, newAttrs)) {
            return false;
        }
    }

    return true;
}

/// <summary>
/// Build ACL for registry keys (different from file ACLs!)
/// Registry keys use KEY_ALL_ACCESS instead of GENERIC_ALL
/// </summary>
/// <param name="userSid">User's SID</param>
/// <param name="systemSid">SYSTEM SID</param>
/// <param name="adminsSid">Administrators SID</param>
/// <returns>Pointer to ACL (caller must free with LocalFree), or nullptr on failure</returns>
[[nodiscard]] PACL BuildRegistryKeyAcl(
    PSID userSid,
    PSID systemSid,
    PSID adminsSid) noexcept
{
    if (!userSid || !systemSid || !adminsSid) return nullptr;

    // Build 3 ACEs for registry keys
    EXPLICIT_ACCESS_W ea[3] = {};

    // User: Full Control (KEY_ALL_ACCESS)
    ea[0].grfAccessPermissions = KEY_ALL_ACCESS;
    ea[0].grfAccessMode = SET_ACCESS;
    ea[0].grfInheritance = CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE;
    ea[0].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea[0].Trustee.TrusteeType = TRUSTEE_IS_USER;
    ea[0].Trustee.ptstrName = static_cast<LPWSTR>(userSid);

    // SYSTEM: Full Control (CRITICAL for GPSVC!)
    ea[1].grfAccessPermissions = KEY_ALL_ACCESS;
    ea[1].grfAccessMode = SET_ACCESS;
    ea[1].grfInheritance = CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE;
    ea[1].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea[1].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    ea[1].Trustee.ptstrName = static_cast<LPWSTR>(systemSid);

    // Administrators: Full Control
    ea[2].grfAccessPermissions = KEY_ALL_ACCESS;
    ea[2].grfAccessMode = SET_ACCESS;
    ea[2].grfInheritance = CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE;
    ea[2].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea[2].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    ea[2].Trustee.ptstrName = static_cast<LPWSTR>(adminsSid);

    // Create ACL
    PACL acl = nullptr;
    DWORD result = ::SetEntriesInAclW(3, ea, nullptr, &acl);

    if (result != ERROR_SUCCESS) {
        return nullptr;
    }

    return acl;
}

/// <summary>
/// Recursively repair ACLs on all subkeys of a registry key
/// This is the "Hive Surgery" - we open the user's registry hive and fix permissions inside
/// OPTIMIZED VERSION: Reuses ACL instead of rebuilding for each key
/// </summary>
/// <param name="hKey">Handle to registry key to process</param>
/// <param name="keyPath">Full path to key (for logging)</param>
/// <param name="keyPathLen">Current length of keyPath (for optimization)</param>
/// <param name="keyAcl">Pre-built ACL to apply (reused for all keys)</param>
/// <param name="keysProcessed">Counter for keys processed</param>
/// <param name="keysSucceeded">Counter for keys successfully repaired</param>
/// <param name="depth">Current recursion depth (for safety limit)</param>
/// <returns>true to continue, false to abort</returns>
[[nodiscard]] bool RecursiveRepairRegistryKeyAcls(
    HKEY hKey,
    wchar_t* keyPath,
    size_t keyPathLen,
    PACL keyAcl,
    int32_t& keysProcessed,
    int32_t& keysSucceeded,
    int32_t depth = 0) noexcept
{
    // Safety limits
    constexpr int32_t MAX_RECURSION_DEPTH = 100;  // Prevent stack overflow
    constexpr int32_t MAX_KEYS_PER_RUN = 50000;   // Prevent infinite loops on corruption

    if (!hKey || !keyAcl) return false;
    if (depth > MAX_RECURSION_DEPTH) return true;  // Too deep, skip
    if (keysProcessed > MAX_KEYS_PER_RUN) return true;  // Too many keys, abort

    keysProcessed++;

    // Apply ACL to this key (using pre-built ACL)
    DWORD result = ::SetNamedSecurityInfoW(
        keyPath,
        SE_REGISTRY_KEY,
        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
        nullptr,
        nullptr,
        keyAcl,
        nullptr);

    if (result == ERROR_SUCCESS) {
        keysSucceeded++;
    }

    // Enumerate subkeys
    DWORD subkeyIndex = 0;
    wchar_t subkeyName[256];
    DWORD subkeyNameLen;

    // Save current path length to restore after each iteration
    size_t savedPathLen = keyPathLen;

    while (true) {
        subkeyNameLen = _countof(subkeyName);
        LONG enumResult = ::RegEnumKeyExW(
            hKey,
            subkeyIndex,
            subkeyName,
            &subkeyNameLen,
            nullptr,
            nullptr,
            nullptr,
            nullptr);

        if (enumResult == ERROR_NO_MORE_ITEMS) {
            break;
        }

        if (enumResult != ERROR_SUCCESS) {
            subkeyIndex++;
            continue;
        }

        // Open subkey with WRITE_DAC permission
        HKEY hSubKey = nullptr;
        LONG openResult = ::RegOpenKeyExW(
            hKey,
            subkeyName,
            0,
            KEY_READ | WRITE_DAC,
            &hSubKey);

        if (openResult == ERROR_SUCCESS) {
            // Build full path for subkey (in-place, using existing buffer)
            // Restore to saved length first
            keyPath[savedPathLen] = L'\0';
            
            // Append "\subkeyname" to existing path
            size_t newPathLen = savedPathLen;
            if (newPathLen < 1024 - 2) { // Leave room for "\name\0"
                keyPath[newPathLen++] = L'\\';
                
                // Copy subkey name
                size_t i = 0;
                while (i < subkeyNameLen && newPathLen < 1023) {
                    keyPath[newPathLen++] = subkeyName[i++];
                }
                keyPath[newPathLen] = L'\0';

                // Recurse into subkey
                RecursiveRepairRegistryKeyAcls(
                    hSubKey,
                    keyPath,
                    newPathLen,
                    keyAcl,
                    keysProcessed,
                    keysSucceeded,
                    depth + 1);
            }

            ::RegCloseKey(hSubKey);
        }

        subkeyIndex++;
    }

    // Restore original path
    keyPath[savedPathLen] = L'\0';

    return true;
}

/// <summary>
/// Special handling for NTUSER.DAT and related files
/// CRITICAL FIX: keepModified=true ensures NTUSER.DAT stays accessible to SYSTEM/GPSVC
/// </summary>
[[nodiscard]] DWORD RepairNtuserDat(
    const std::wstring& profilePath,
    PSID ownerSid,
    PACL dacl) noexcept 
{
    // Files that need special attention
    const wchar_t* criticalFiles[] = {
        L"NTUSER.DAT",
        L"NTUSER.DAT.LOG",
        L"NTUSER.DAT.LOG1",
        L"NTUSER.DAT.LOG2",
        L"ntuser.dat.LOG1",
        L"ntuser.dat.LOG2",
        L"ntuser.ini",
        L"NTUSER.MAN"  // Mandatory profile
    };
    
    DWORD lastError = ERROR_SUCCESS;
    
    for (const auto* fileName : criticalFiles) {
        std::wstring filePath = profilePath + L"\\" + fileName;
        
        // Check if file exists
        DWORD attrs = ::GetFileAttributesW(filePath.c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES) {
            continue; // File doesn't exist, skip
        }
        
        // CRITICAL FIX: Use keepModified=true to NOT restore Hidden/System/ReadOnly
        // This ensures SYSTEM (GPSVC) can read NTUSER.DAT during logon
        FileAttributeGuard guard(filePath.c_str(), true);  // keepModified = true!
        
        DWORD result = ApplySecurityToPath(filePath.c_str(), ownerSid, dacl, false);
        
        if (result != ERROR_SUCCESS) {
            lastError = result;
            // Continue trying other files
        }
    }
    
    return lastError;
}

} // anonymous namespace

extern "C" {

// ============================================================================
// Exported Security Result Structure
// ============================================================================

#pragma pack(push, 4)
struct ExportedSecurityResult {
    int32_t success;
    int32_t itemsProcessed;
    int32_t errorsEncountered;
    wchar_t errorMessage[512];
    int32_t lastWin32Error;
};
#pragma pack(pop)

// ============================================================================
// Primary Export Functions
// ============================================================================

/// <summary>
/// Repair NTFS security on a user profile folder
/// Fixes GPSVC "Access Denied" errors after profile migration
/// </summary>
/// <param name="profilePath">Full path to user profile (e.g., C:\Users\John)</param>
/// <param name="targetUsername">Username to grant access (e.g., "John" or "DOMAIN\John")</param>
/// <param name="result">Output structure with operation results</param>
/// <returns>1 on success, 0 on failure</returns>
__declspec(dllexport) int32_t __stdcall RepairProfileSecurity(
    const wchar_t* profilePath,
    const wchar_t* targetUsername,
    ExportedSecurityResult* result)
{
    // Initialize result
    if (result) {
        memset(result, 0, sizeof(ExportedSecurityResult));
    }
    
    // Validate parameters
    if (!profilePath || !targetUsername || profilePath[0] == L'\0') {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ERROR_INVALID_PARAMETER;
            wcscpy_s(result->errorMessage, L"Invalid parameters: profilePath and targetUsername are required");
        }
        return 0;
    }
    
    // Verify profile path exists
    DWORD attrs = ::GetFileAttributesW(profilePath);
    if (attrs == INVALID_FILE_ATTRIBUTES || !(attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ::GetLastError();
            wcscpy_s(result->errorMessage, L"Profile path does not exist or is not a directory");
        }
        return 0;
    }
    
    // =========================================================================
    // Step 1: Resolve all required SIDs
    // =========================================================================
    
    // User SID
    UniqueLocalPtr userSid(GetUserSid(targetUsername), LocalMemoryDeleter{});
    if (!userSid) {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ::GetLastError();
            _snwprintf_s(result->errorMessage, _countof(result->errorMessage), _TRUNCATE,
                        L"Failed to resolve user SID for '%s'", targetUsername);
        }
        return 0;
    }
    
    // SYSTEM SID (Critical for GPSVC!)
    UniqueLocalPtr systemSid(
        GetWellKnownSid(WinLocalSystemSid), 
        LocalMemoryDeleter{});
    if (!systemSid) {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ::GetLastError();
            wcscpy_s(result->errorMessage, L"Failed to get SYSTEM SID");
        }
        return 0;
    }
    
    // Administrators SID
    UniqueLocalPtr adminsSid(
        GetWellKnownSid(WinBuiltinAdministratorsSid), 
        LocalMemoryDeleter{});
    if (!adminsSid) {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ::GetLastError();
            wcscpy_s(result->errorMessage, L"Failed to get Administrators SID");
        }
        return 0;
    }
    
    // =========================================================================
    // Step 2: Build ACLs
    // =========================================================================
    
    // ACL for folders (with inheritance)
    UniqueLocalPtr folderAcl(
        BuildFullControlAcl(
            userSid.get(), 
            systemSid.get(), 
            adminsSid.get(), 
            true),  // Enable inheritance
        LocalMemoryDeleter{});
    
    if (!folderAcl) {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ::GetLastError();
            wcscpy_s(result->errorMessage, L"Failed to build folder ACL");
        }
        return 0;
    }
    
    // ACL for files (no inheritance flags)
    UniqueLocalPtr fileAcl(
        BuildFullControlAcl(
            userSid.get(), 
            systemSid.get(), 
            adminsSid.get(), 
            false),  // No inheritance (it's a file)
        LocalMemoryDeleter{});
    
    if (!fileAcl) {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ::GetLastError();
            wcscpy_s(result->errorMessage, L"Failed to build file ACL");
        }
        return 0;
    }
    
    // =========================================================================
    // Step 3: Apply security to profile root
    // =========================================================================
    
    int32_t processedCount = 0;
    int32_t errorCount = 0;
    
    DWORD rootResult = ApplySecurityToPath(
        profilePath,
        userSid.get(),
        static_cast<PACL>(folderAcl.get()),
        true);
    
    if (rootResult != ERROR_SUCCESS) {
        errorCount++;
        if (result) {
            result->lastWin32Error = rootResult;
        }
    }
    processedCount++;
    
    // =========================================================================
    // Step 4: Special handling for NTUSER.DAT
    // =========================================================================
    
    DWORD ntuserResult = RepairNtuserDat(
        profilePath,
        userSid.get(),
        static_cast<PACL>(fileAcl.get()));
    
    if (ntuserResult != ERROR_SUCCESS) {
        // Non-fatal, continue
        if (result && result->lastWin32Error == 0) {
            result->lastWin32Error = ntuserResult;
        }
    }
    
    // =========================================================================
    // Step 5: Recursively apply to all subdirectories and files
    // =========================================================================
    
    (void)ApplySecurityRecursive(
        profilePath,
        userSid.get(),
        static_cast<PACL>(folderAcl.get()),
        static_cast<PACL>(fileAcl.get()),
        &processedCount,
        &errorCount);
    
    // =========================================================================
    // Step 6: Populate result
    // =========================================================================
    
    if (result) {
        result->itemsProcessed = processedCount;
        result->errorsEncountered = errorCount;
        
        if (errorCount == 0) {
            result->success = 1;
            wcscpy_s(result->errorMessage, L"Security repair completed successfully");
        } else if (errorCount < processedCount / 2) {
            // More than half succeeded, consider it a partial success
            result->success = 1;
            _snwprintf_s(result->errorMessage, _countof(result->errorMessage), _TRUNCATE,
                        L"Completed with %d errors out of %d items", 
                        errorCount, processedCount);
        } else {
            result->success = 0;
            _snwprintf_s(result->errorMessage, _countof(result->errorMessage), _TRUNCATE,
                        L"Too many errors: %d out of %d items failed", 
                        errorCount, processedCount);
        }
    }
    
    return (errorCount == 0) ? 1 : (errorCount < processedCount / 2 ? 1 : 0);
}

/// <summary>
/// Repair security using SID string instead of username
/// Useful when username resolution might fail
/// </summary>
__declspec(dllexport) int32_t __stdcall RepairProfileSecurityBySid(
    const wchar_t* profilePath,
    const wchar_t* targetSidString,
    ExportedSecurityResult* result)
{
    // Initialize result
    if (result) {
        memset(result, 0, sizeof(ExportedSecurityResult));
    }
    
    // Validate parameters
    if (!profilePath || !targetSidString || 
        profilePath[0] == L'\0' || targetSidString[0] == L'\0') {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ERROR_INVALID_PARAMETER;
            wcscpy_s(result->errorMessage, L"Invalid parameters");
        }
        return 0;
    }
    
    // Convert SID string to SID
    UniqueLocalPtr userSid(GetSidFromString(targetSidString), LocalMemoryDeleter{});
    if (!userSid) {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ::GetLastError();
            _snwprintf_s(result->errorMessage, _countof(result->errorMessage), _TRUNCATE,
                        L"Failed to convert SID string '%s'", targetSidString);
        }
        return 0;
    }
    
    // Get other SIDs
    UniqueLocalPtr systemSid(GetWellKnownSid(WinLocalSystemSid), LocalMemoryDeleter{});
    UniqueLocalPtr adminsSid(GetWellKnownSid(WinBuiltinAdministratorsSid), LocalMemoryDeleter{});
    
    if (!systemSid || !adminsSid) {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ::GetLastError();
            wcscpy_s(result->errorMessage, L"Failed to get well-known SIDs");
        }
        return 0;
    }
    
    // Build ACLs
    UniqueLocalPtr folderAcl(
        BuildFullControlAcl(userSid.get(), systemSid.get(), adminsSid.get(), true),
        LocalMemoryDeleter{});
    UniqueLocalPtr fileAcl(
        BuildFullControlAcl(userSid.get(), systemSid.get(), adminsSid.get(), false),
        LocalMemoryDeleter{});
    
    if (!folderAcl || !fileAcl) {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ::GetLastError();
            wcscpy_s(result->errorMessage, L"Failed to build ACLs");
        }
        return 0;
    }
    
    // Apply security
    int32_t processedCount = 0;
    int32_t errorCount = 0;
    
    // Root folder
    (void)ApplySecurityToPath(profilePath, userSid.get(), 
                        static_cast<PACL>(folderAcl.get()), true);
    processedCount++;
    
    // NTUSER.DAT
    (void)RepairNtuserDat(profilePath, userSid.get(), static_cast<PACL>(fileAcl.get()));
    
    // Recursive
    (void)ApplySecurityRecursive(profilePath, userSid.get(),
                          static_cast<PACL>(folderAcl.get()),
                          static_cast<PACL>(fileAcl.get()),
                          &processedCount, &errorCount);
    
    if (result) {
        result->success = (errorCount < processedCount / 2) ? 1 : 0;
        result->itemsProcessed = processedCount;
        result->errorsEncountered = errorCount;
        
        if (errorCount == 0) {
            wcscpy_s(result->errorMessage, L"Security repair completed successfully");
        } else {
            _snwprintf_s(result->errorMessage, _countof(result->errorMessage), _TRUNCATE,
                        L"Completed with %d errors out of %d items", 
                        errorCount, processedCount);
        }
    }
    
    return (errorCount < processedCount / 2) ? 1 : 0;
}

/// <summary>
/// Quick repair for NTUSER.DAT only (faster for common issues)
/// </summary>
__declspec(dllexport) int32_t __stdcall RepairNtuserDatSecurity(
    const wchar_t* profilePath,
    const wchar_t* targetUsername)
{
    if (!profilePath || !targetUsername) return 0;
    
    // Resolve SIDs
    UniqueLocalPtr userSid(GetUserSid(targetUsername), LocalMemoryDeleter{});
    UniqueLocalPtr systemSid(GetWellKnownSid(WinLocalSystemSid), LocalMemoryDeleter{});
    UniqueLocalPtr adminsSid(GetWellKnownSid(WinBuiltinAdministratorsSid), LocalMemoryDeleter{});
    
    if (!userSid || !systemSid || !adminsSid) return 0;
    
    // Build file ACL
    UniqueLocalPtr fileAcl(
        BuildFullControlAcl(userSid.get(), systemSid.get(), adminsSid.get(), false),
        LocalMemoryDeleter{});
    
    if (!fileAcl) return 0;
    
    // Repair NTUSER.DAT and related files
    DWORD result = RepairNtuserDat(
        profilePath, 
        userSid.get(), 
        static_cast<PACL>(fileAcl.get()));
    
    return (result == ERROR_SUCCESS) ? 1 : 0;
}

/// <summary>
/// Take ownership of a file or folder (requires SeRestorePrivilege/SeTakeOwnershipPrivilege)
/// </summary>
__declspec(dllexport) int32_t __stdcall TakeOwnership(
    const wchar_t* path,
    const wchar_t* newOwnerUsername)
{
    if (!path || !newOwnerUsername) return 0;
    
    // Resolve new owner SID
    UniqueLocalPtr ownerSid(GetUserSid(newOwnerUsername), LocalMemoryDeleter{});
    if (!ownerSid) {
        // Try as SID string
        ownerSid.reset(GetSidFromString(newOwnerUsername));
        if (!ownerSid) return 0;
    }
    
    // Set owner
    DWORD result = ::SetNamedSecurityInfoW(
        const_cast<LPWSTR>(path),
        SE_FILE_OBJECT,
        OWNER_SECURITY_INFORMATION,
        ownerSid.get(),
        nullptr,
        nullptr,
        nullptr);
    
    return (result == ERROR_SUCCESS) ? 1 : 0;
}

/// <summary>
/// Grant SYSTEM full access to a path (quick fix for GPSVC issues)
/// </summary>
__declspec(dllexport) int32_t __stdcall GrantSystemAccess(const wchar_t* path)
{
    if (!path) return 0;
    
    // Get current security info
    PACL currentDacl = nullptr;
    PSECURITY_DESCRIPTOR secDesc = nullptr;
    
    DWORD result = ::GetNamedSecurityInfoW(
        path,
        SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION,
        nullptr,
        nullptr,
        &currentDacl,
        nullptr,
        &secDesc);
    
    if (result != ERROR_SUCCESS) return 0;
    
    UniqueLocalPtr secDescGuard(secDesc, LocalMemoryDeleter{});
    
    // Get SYSTEM SID
    UniqueLocalPtr systemSid(GetWellKnownSid(WinLocalSystemSid), LocalMemoryDeleter{});
    if (!systemSid) return 0;
    
    // Build new ACE for SYSTEM
    EXPLICIT_ACCESS_W ea = {};
    ea.grfAccessPermissions = GENERIC_ALL;
    ea.grfAccessMode = GRANT_ACCESS;
    ea.grfInheritance = CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE;
    ea.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea.Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    ea.Trustee.ptstrName = static_cast<LPWSTR>(systemSid.get());
    
    // Merge with existing ACL
    PACL newDacl = nullptr;
    result = ::SetEntriesInAclW(1, &ea, currentDacl, &newDacl);
    
    if (result != ERROR_SUCCESS) return 0;
    
    UniqueLocalPtr newDaclGuard(newDacl, LocalMemoryDeleter{});
    
    // Apply new ACL
    result = ::SetNamedSecurityInfoW(
        const_cast<LPWSTR>(path),
        SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION,
        nullptr,
        nullptr,
        newDacl,
        nullptr);
    
    return (result == ERROR_SUCCESS) ? 1 : 0;
}

// ============================================================================
// ForceUserToAdminGroup - Language-Independent Administrator Group Addition
// ============================================================================
// 
// WHY WE USE SIDs INSTEAD OF GROUP NAMES:
// The group "Administrators" is called "Administrateurs" on French Windows,
// "Administratoren" on German Windows, etc. Using the hardcoded string
// "Administrators" WILL FAIL on non-English systems.
//
// The solution: Use CreateWellKnownSid(WinBuiltinAdministratorsSid) to get the
// correct binary SID for the Administrators group, then use 
// LOCALGROUP_MEMBERS_INFO_0 (which takes a SID) instead of 
// LOCALGROUP_MEMBERS_INFO_3 (which takes a name).
//
// ============================================================================

/// <summary>
/// Add a user to the local Administrators group using SID-only approach.
/// Works on ALL Windows languages without needing group name translation.
/// </summary>
/// <param name="username">Username to add (e.g., "John" or "DOMAIN\\John")</param>
/// <returns>
///   1 = Success (user added or already member)
///   0 = Failure
///  -1 = User SID resolution failed
///  -2 = Administrators group SID creation failed
///  -3 = NetLocalGroupAddMembers failed
/// </returns>
__declspec(dllexport) int32_t __stdcall ForceUserToAdminGroup(const wchar_t* username)
{
    if (!username || username[0] == L'\0') return 0;
    
    // =========================================================================
    // Step 1: Resolve user account to SID
    // =========================================================================
    UniqueLocalPtr userSid(GetUserSid(username), LocalMemoryDeleter{});
    if (!userSid) {
        // Failed to resolve username to SID
        return -1;
    }
    
    // =========================================================================
    // Step 2: Get the Administrators group SID (Language-Independent!)
    // =========================================================================
    // WinBuiltinAdministratorsSid = S-1-5-32-544
    // This SID is ALWAYS the same, regardless of Windows language
    BYTE adminGroupSidBuffer[SECURITY_MAX_SID_SIZE];
    DWORD adminGroupSidSize = SECURITY_MAX_SID_SIZE;
    
    if (!::CreateWellKnownSid(
            WinBuiltinAdministratorsSid, 
            nullptr,  // Domain SID (nullptr for local)
            adminGroupSidBuffer, 
            &adminGroupSidSize)) {
        return -2;
    }
    
    // =========================================================================
    // Step 3: Get the localized group name from the SID
    // =========================================================================
    // We need the name for NetLocalGroupAddMembers even though we're using SID
    WCHAR groupName[256] = {0};
    DWORD groupNameSize = _countof(groupName);
    WCHAR domainName[256] = {0};
    DWORD domainNameSize = _countof(domainName);
    SID_NAME_USE sidType;
    
    if (!::LookupAccountSidW(
            nullptr,            // Local computer
            adminGroupSidBuffer,
            groupName,
            &groupNameSize,
            domainName,
            &domainNameSize,
            &sidType)) {
        // Fallback: Try using the SID string format directly won't work for
        // NetLocalGroupAddMembers, but we can still try common names
        wcscpy_s(groupName, L"Administrators");
    }
    
    // =========================================================================
    // Step 4: Add user to group using LOCALGROUP_MEMBERS_INFO_0 (SID-based!)
    // =========================================================================
    // Using INFO_0 is KEY: it takes a SID pointer, not a name string
    // This is MORE RELIABLE than INFO_3 which takes domain\\name format
    LOCALGROUP_MEMBERS_INFO_0 memberInfo = {};
    memberInfo.lgrmi0_sid = userSid.get();
    
    NET_API_STATUS status = ::NetLocalGroupAddMembers(
        nullptr,                // Local computer
        groupName,              // Localized group name (resolved from SID)
        0,                      // Level 0 = LOCALGROUP_MEMBERS_INFO_0 (SID-based!)
        reinterpret_cast<LPBYTE>(&memberInfo),
        1                       // Adding 1 member
    );
    
    // =========================================================================
    // Step 5: Handle result codes
    // =========================================================================
    switch (status) {
        case NERR_Success:
            // Successfully added
            return 1;
            
        case ERROR_MEMBER_IN_ALIAS:
            // User is already in the group - this is NOT an error
            return 1;
            
        case ERROR_NO_SUCH_MEMBER:
            // The user SID was not found - shouldn't happen since we resolved it
            return -1;
            
        case ERROR_ACCESS_DENIED:
            // Need to run as Administrator
            return -3;
            
        default:
            // Other error
            return -3;
    }
}

// ============================================================================
// RepairProfileACLs_Nuclear - Complete NTFS Permission Repair
// ============================================================================
//
// WHY THIS FUNCTION EXISTS:
// When you copy a user profile from another computer, the NTUSER.DAT file
// (and other registry hives) have ACLs that point to the OLD user's SID.
// The GPSVC (Group Policy Client Service) runs as SYSTEM, and if SYSTEM
// doesn't have access to NTUSER.DAT, login fails with:
//   "The Group Policy Client service failed the logon. Access is denied."
//
// THE SOLUTION:
// 1. Take ownership of the file (current process must have SeRestorePrivilege)
// 2. Break inheritance (NTUSER.DAT should have explicit, not inherited ACLs)
// 3. Grant Full Control to:
//    - The TARGET user (new owner of the profile)
//    - SYSTEM (CRITICAL - this fixes GPSVC!)
//    - Administrators group
//
// WHY WE USE SIDs:
// Same as above - group names are localized, SIDs are universal.
//
// ============================================================================

#pragma pack(push, 4)
struct NuclearRepairResult {
    int32_t success;              // 1 = success, 0 = failure
    int32_t ownershipTaken;       // 1 = ownership was taken
    int32_t aclsApplied;          // 1 = ACLs were successfully applied
    int32_t filesProcessed;       // Number of critical files processed
    int32_t filesSucceeded;       // Number of files successfully repaired
    wchar_t lastError[512];       // Last error message
    int32_t lastWin32Error;       // Last Win32 error code
};
#pragma pack(pop)

/// <summary>
/// Enable a privilege in the current process token
/// </summary>
static bool EnablePrivilege(const wchar_t* privilegeName) noexcept {
    HANDLE hToken = nullptr;
    if (!::OpenProcessToken(
            ::GetCurrentProcess(), 
            TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, 
            &hToken)) {
        return false;
    }
    
    TOKEN_PRIVILEGES tp = {};
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    
    if (!::LookupPrivilegeValueW(nullptr, privilegeName, &tp.Privileges[0].Luid)) {
        ::CloseHandle(hToken);
        return false;
    }
    
    BOOL result = ::AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), nullptr, nullptr);
    DWORD err = ::GetLastError();
    
    ::CloseHandle(hToken);
    
    return result && (err != ERROR_NOT_ALL_ASSIGNED);
}

/// <summary>
/// Apply "nuclear" repair to a single file:
/// 1. Remove Hidden/System attributes temporarily
/// 2. Take ownership
/// 3. Break inheritance and apply explicit ACLs
/// 4. Restore attributes
/// </summary>
static DWORD RepairSingleFileNuclear(
    const wchar_t* filePath,
    PSID userSid,
    PSID systemSid,
    PSID adminsSid) noexcept
{
    if (!filePath || !userSid || !systemSid || !adminsSid) {
        return ERROR_INVALID_PARAMETER;
    }
    
    // =========================================================================
    // Step 1: Handle file attributes (Hidden/System files can't be modified)
    // =========================================================================
    DWORD originalAttrs = ::GetFileAttributesW(filePath);
    if (originalAttrs == INVALID_FILE_ATTRIBUTES) {
        return ::GetLastError();
    }
    
    // Temporarily remove problematic attributes
    const DWORD problematicAttrs = FILE_ATTRIBUTE_HIDDEN | 
                                   FILE_ATTRIBUTE_SYSTEM | 
                                   FILE_ATTRIBUTE_READONLY;
    bool attrsModified = false;
    
    if (originalAttrs & problematicAttrs) {
        DWORD newAttrs = originalAttrs & ~problematicAttrs;
        if (::SetFileAttributesW(filePath, newAttrs)) {
            attrsModified = true;
        }
        // If this fails, continue anyway - maybe we can still set security
    }
    
    DWORD finalResult = ERROR_SUCCESS;
    
    // =========================================================================
    // Step 2: Take ownership (set ourselves as owner first if needed)
    // =========================================================================
    // First try to take ownership with the target user
    DWORD result = ::SetNamedSecurityInfoW(
        const_cast<LPWSTR>(filePath),
        SE_FILE_OBJECT,
        OWNER_SECURITY_INFORMATION,
        userSid,
        nullptr,
        nullptr,
        nullptr);
    
    if (result != ERROR_SUCCESS) {
        // Failed - try setting owner to Administrators first (we might have that right)
        (void)::SetNamedSecurityInfoW(
            const_cast<LPWSTR>(filePath),
            SE_FILE_OBJECT,
            OWNER_SECURITY_INFORMATION,
            adminsSid,  // Try Administrators
            nullptr,
            nullptr,
            nullptr);
        
        // Then try user again
        result = ::SetNamedSecurityInfoW(
            const_cast<LPWSTR>(filePath),
            SE_FILE_OBJECT,
            OWNER_SECURITY_INFORMATION,
            userSid,
            nullptr,
            nullptr,
            nullptr);
    }
    
    if (result != ERROR_SUCCESS) {
        finalResult = result;
        // Continue anyway - ACL setting might still work
    }
    
    // =========================================================================
    // Step 3: Build new ACL with 6 entries (User + SYSTEM + Admins + Interactive + Auth Users + AppPackages)
    // =========================================================================
    // CRITICAL FIX: Add Interactive, Authenticated Users, and ALL APPLICATION PACKAGES
    // Without these, GPSVC and UWP apps (Start Menu, Settings, etc.) will fail
    
    // Get well-known SIDs
    UniqueLocalPtr interactiveSid(GetWellKnownSid(WinInteractiveSid), LocalMemoryDeleter{});
    UniqueLocalPtr authenticatedSid(GetWellKnownSid(WinAuthenticatedUserSid), LocalMemoryDeleter{});
    UniqueLocalPtr allAppPackagesSid(GetWellKnownSid(WinBuiltinAnyPackageSid), LocalMemoryDeleter{});
    
    // Count valid SIDs
    size_t numEntries = 3; // User, SYSTEM, Admins always present
    if (interactiveSid) ++numEntries;
    if (authenticatedSid) ++numEntries;
    if (allAppPackagesSid) ++numEntries;
    
    // Build EXPLICIT_ACCESS entries (max 6)
    constexpr size_t MAX_ACES = 6;
    std::array<EXPLICIT_ACCESS_W, MAX_ACES> ea{};
    size_t aceIndex = 0;
    
    // Entry 0: User - Full Control
    ea[aceIndex].grfAccessPermissions = GENERIC_ALL;
    ea[aceIndex].grfAccessMode = SET_ACCESS;
    ea[aceIndex].grfInheritance = NO_INHERITANCE;  // No inheritance for files
    ea[aceIndex].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea[aceIndex].Trustee.TrusteeType = TRUSTEE_IS_USER;
    ea[aceIndex].Trustee.ptstrName = static_cast<LPWSTR>(userSid);
    ++aceIndex;
    
    // Entry 1: SYSTEM - Full Control (CRITICAL FOR GPSVC!)
    ea[aceIndex].grfAccessPermissions = GENERIC_ALL;
    ea[aceIndex].grfAccessMode = SET_ACCESS;
    ea[aceIndex].grfInheritance = NO_INHERITANCE;
    ea[aceIndex].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea[aceIndex].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    ea[aceIndex].Trustee.ptstrName = static_cast<LPWSTR>(systemSid);
    ++aceIndex;
    
    // Entry 2: Administrators - Full Control
    ea[aceIndex].grfAccessPermissions = GENERIC_ALL;
    ea[aceIndex].grfAccessMode = SET_ACCESS;
    ea[aceIndex].grfInheritance = NO_INHERITANCE;
    ea[aceIndex].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea[aceIndex].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    ea[aceIndex].Trustee.ptstrName = static_cast<LPWSTR>(adminsSid);
    ++aceIndex;
    
    // Entry 3: INTERACTIVE - Read/Execute (CRITICAL FOR USER LOGON!)
    if (interactiveSid) {
        ea[aceIndex].grfAccessPermissions = GENERIC_READ | GENERIC_EXECUTE;
        ea[aceIndex].grfAccessMode = SET_ACCESS;
        ea[aceIndex].grfInheritance = NO_INHERITANCE;
        ea[aceIndex].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea[aceIndex].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        ea[aceIndex].Trustee.ptstrName = static_cast<LPWSTR>(interactiveSid.get());
        ++aceIndex;
    }
    
    // Entry 4: Authenticated Users - Read/Execute (CRITICAL FOR USER LOGON!)
    if (authenticatedSid) {
        ea[aceIndex].grfAccessPermissions = GENERIC_READ | GENERIC_EXECUTE;
        ea[aceIndex].grfAccessMode = SET_ACCESS;
        ea[aceIndex].grfInheritance = NO_INHERITANCE;
        ea[aceIndex].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea[aceIndex].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        ea[aceIndex].Trustee.ptstrName = static_cast<LPWSTR>(authenticatedSid.get());
        ++aceIndex;
    }
    
    // Entry 5: ALL APPLICATION PACKAGES - Read/Execute (CRITICAL FOR UWP APPS!)
    // Without this: Start Menu, Settings, Photos, Calculator won't work on Win10/11
    if (allAppPackagesSid) {
        ea[aceIndex].grfAccessPermissions = GENERIC_READ | GENERIC_EXECUTE;
        ea[aceIndex].grfAccessMode = SET_ACCESS;
        ea[aceIndex].grfInheritance = NO_INHERITANCE;
        ea[aceIndex].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea[aceIndex].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        ea[aceIndex].Trustee.ptstrName = static_cast<LPWSTR>(allAppPackagesSid.get());
        ++aceIndex;
    }
    
    // Create new ACL with actual number of entries
    PACL newDacl = nullptr;
    result = ::SetEntriesInAclW(static_cast<ULONG>(aceIndex), ea.data(), nullptr, &newDacl);
    
    if (result != ERROR_SUCCESS) {
        if (attrsModified) {
            ::SetFileAttributesW(filePath, originalAttrs);
        }
        return (finalResult != ERROR_SUCCESS) ? finalResult : result;
    }
    
    // =========================================================================
    // Step 4: Apply ACL with PROTECTED_DACL_SECURITY_INFORMATION
    // =========================================================================
    // PROTECTED_DACL_SECURITY_INFORMATION = Break inheritance!
    // This ensures our explicit ACLs are used, not inherited from parent
    result = ::SetNamedSecurityInfoW(
        const_cast<LPWSTR>(filePath),
        SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
        nullptr,
        nullptr,
        newDacl,
        nullptr);
    
    ::LocalFree(newDacl);
    
    if (result != ERROR_SUCCESS) {
        finalResult = result;
    }
    
    // =========================================================================
    // Step 5: DON'T restore file attributes for NTUSER.DAT files!
    // =========================================================================
    // CRITICAL FIX: NTUSER.DAT must remain accessible (no Hidden/System)
    // If we restore Hidden/System, GPSVC (which runs as SYSTEM) might still
    // have trouble accessing the file during logon
    // Only restore attributes if the repair failed
    if (attrsModified && finalResult != ERROR_SUCCESS) {
        // Only restore on error - if repair succeeded, keep attributes clean
        ::SetFileAttributesW(filePath, originalAttrs);
    }
    
    return finalResult;
}

/// <summary>
/// Apply "nuclear" repair to profile folder:
/// - Takes ownership of folder and NTUSER.DAT
/// - Breaks inheritance
/// - Applies explicit SYSTEM + User + Administrators ACLs
/// Fixes GPSVC "Access is denied" login errors after profile migration.
/// </summary>
/// <param name="profilePath">Full path to profile folder (e.g., C:\\Users\\John)</param>
/// <param name="targetUsername">Username or SID string of the profile owner</param>
/// <param name="result">Output structure with detailed results</param>
/// <returns>1 on success, 0 on failure</returns>
__declspec(dllexport) int32_t __stdcall RepairProfileACLs_Nuclear(
    const wchar_t* profilePath,
    const wchar_t* targetUsername,
    NuclearRepairResult* result)
{
    // Initialize result
    if (result) {
        memset(result, 0, sizeof(NuclearRepairResult));
    }
    
    // Validate parameters
    if (!profilePath || !targetUsername || 
        profilePath[0] == L'\0' || targetUsername[0] == L'\0') {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ERROR_INVALID_PARAMETER;
            wcscpy_s(result->lastError, L"profilePath and targetUsername are required");
        }
        return 0;
    }
    
    // =========================================================================
    // Step 1: Enable required privileges
    // =========================================================================
    // These are needed to take ownership and modify security
    (void)EnablePrivilege(SE_TAKE_OWNERSHIP_NAME);
    (void)EnablePrivilege(SE_RESTORE_NAME);
    (void)EnablePrivilege(SE_SECURITY_NAME);
    (void)EnablePrivilege(SE_BACKUP_NAME);
    
    // =========================================================================
    // Step 2: Resolve all SIDs
    // =========================================================================
    
    // User SID - try as username first, then as SID string
    UniqueLocalPtr userSid(GetUserSid(targetUsername), LocalMemoryDeleter{});
    if (!userSid) {
        userSid.reset(GetSidFromString(targetUsername));
    }
    
    if (!userSid) {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ::GetLastError();
            _snwprintf_s(result->lastError, _countof(result->lastError), _TRUNCATE,
                        L"Failed to resolve user '%s' to SID", targetUsername);
        }
        return 0;
    }
    
    // SYSTEM SID (S-1-5-18)
    UniqueLocalPtr systemSid(GetWellKnownSid(WinLocalSystemSid), LocalMemoryDeleter{});
    if (!systemSid) {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ::GetLastError();
            wcscpy_s(result->lastError, L"Failed to get SYSTEM SID");
        }
        return 0;
    }
    
    // Administrators SID (S-1-5-32-544)
    UniqueLocalPtr adminsSid(GetWellKnownSid(WinBuiltinAdministratorsSid), LocalMemoryDeleter{});
    if (!adminsSid) {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ::GetLastError();
            wcscpy_s(result->lastError, L"Failed to get Administrators SID");
        }
        return 0;
    }
    
    // =========================================================================
    // Step 3: Take ownership of profile root folder
    // =========================================================================
    DWORD ownerResult = ::SetNamedSecurityInfoW(
        const_cast<LPWSTR>(profilePath),
        SE_FILE_OBJECT,
        OWNER_SECURITY_INFORMATION,
        userSid.get(),
        nullptr,
        nullptr,
        nullptr);
    
    if (result) {
        result->ownershipTaken = (ownerResult == ERROR_SUCCESS) ? 1 : 0;
    }
    
    // =========================================================================
    // Step 4: Build and apply folder ACL (with inheritance flags + 6 entries)
    // =========================================================================
    // CRITICAL FIX: Add Interactive, Authenticated Users, and ALL APPLICATION PACKAGES
    
    // Get well-known SIDs
    UniqueLocalPtr interactiveSid(GetWellKnownSid(WinInteractiveSid), LocalMemoryDeleter{});
    UniqueLocalPtr authenticatedSid(GetWellKnownSid(WinAuthenticatedUserSid), LocalMemoryDeleter{});
    UniqueLocalPtr allAppPackagesSid(GetWellKnownSid(WinBuiltinAnyPackageSid), LocalMemoryDeleter{});
    
    // Count valid SIDs
    size_t numEntries = 3; // User, SYSTEM, Admins always present
    if (interactiveSid) ++numEntries;
    if (authenticatedSid) ++numEntries;
    if (allAppPackagesSid) ++numEntries;
    
    // Build EXPLICIT_ACCESS entries (max 6)
    constexpr size_t MAX_ACES = 6;
    std::array<EXPLICIT_ACCESS_W, MAX_ACES> folderEa{};
    size_t aceIndex = 0;
    
    // User - Full Control
    folderEa[aceIndex].grfAccessPermissions = GENERIC_ALL;
    folderEa[aceIndex].grfAccessMode = SET_ACCESS;
    folderEa[aceIndex].grfInheritance = CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE;
    folderEa[aceIndex].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    folderEa[aceIndex].Trustee.TrusteeType = TRUSTEE_IS_USER;
    folderEa[aceIndex].Trustee.ptstrName = static_cast<LPWSTR>(userSid.get());
    ++aceIndex;
    
    // SYSTEM - Full Control
    folderEa[aceIndex].grfAccessPermissions = GENERIC_ALL;
    folderEa[aceIndex].grfAccessMode = SET_ACCESS;
    folderEa[aceIndex].grfInheritance = CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE;
    folderEa[aceIndex].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    folderEa[aceIndex].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    folderEa[aceIndex].Trustee.ptstrName = static_cast<LPWSTR>(systemSid.get());
    ++aceIndex;
    
    // Administrators - Full Control
    folderEa[aceIndex].grfAccessPermissions = GENERIC_ALL;
    folderEa[aceIndex].grfAccessMode = SET_ACCESS;
    folderEa[aceIndex].grfInheritance = CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE;
    folderEa[aceIndex].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    folderEa[aceIndex].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    folderEa[aceIndex].Trustee.ptstrName = static_cast<LPWSTR>(adminsSid.get());
    ++aceIndex;
    
    // INTERACTIVE - Read/Execute (CRITICAL FOR USER LOGON!)
    if (interactiveSid) {
        folderEa[aceIndex].grfAccessPermissions = GENERIC_READ | GENERIC_EXECUTE;
        folderEa[aceIndex].grfAccessMode = SET_ACCESS;
        folderEa[aceIndex].grfInheritance = CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE;
        folderEa[aceIndex].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        folderEa[aceIndex].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        folderEa[aceIndex].Trustee.ptstrName = static_cast<LPWSTR>(interactiveSid.get());
        ++aceIndex;
    }
    
    // Authenticated Users - Read/Execute (CRITICAL FOR USER LOGON!)
    if (authenticatedSid) {
        folderEa[aceIndex].grfAccessPermissions = GENERIC_READ | GENERIC_EXECUTE;
        folderEa[aceIndex].grfAccessMode = SET_ACCESS;
        folderEa[aceIndex].grfInheritance = CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE;
        folderEa[aceIndex].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        folderEa[aceIndex].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        folderEa[aceIndex].Trustee.ptstrName = static_cast<LPWSTR>(authenticatedSid.get());
        ++aceIndex;
    }
    
    // ALL APPLICATION PACKAGES - Read/Execute (CRITICAL FOR UWP APPS!)
    // Without this: Start Menu, Settings, Photos, Calculator won't work on Win10/11
    if (allAppPackagesSid) {
        folderEa[aceIndex].grfAccessPermissions = GENERIC_READ | GENERIC_EXECUTE;
        folderEa[aceIndex].grfAccessMode = SET_ACCESS;
        folderEa[aceIndex].grfInheritance = CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE;
        folderEa[aceIndex].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        folderEa[aceIndex].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        folderEa[aceIndex].Trustee.ptstrName = static_cast<LPWSTR>(allAppPackagesSid.get());
        ++aceIndex;
    }
    
    PACL folderDacl = nullptr;
    DWORD aclResult = ::SetEntriesInAclW(static_cast<ULONG>(aceIndex), folderEa.data(), nullptr, &folderDacl);
    
    if (aclResult == ERROR_SUCCESS && folderDacl) {
        aclResult = ::SetNamedSecurityInfoW(
            const_cast<LPWSTR>(profilePath),
            SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
            nullptr,
            nullptr,
            folderDacl,
            nullptr);
        
        ::LocalFree(folderDacl);
        
        if (result) {
            result->aclsApplied = (aclResult == ERROR_SUCCESS) ? 1 : 0;
        }
    }
    
    // =========================================================================
    // Step 5: Process critical profile files (NTUSER.DAT and friends)
    // =========================================================================
    const wchar_t* criticalFiles[] = {
        L"NTUSER.DAT",
        L"ntuser.dat",
        L"NTUSER.DAT.LOG",
        L"ntuser.dat.LOG",
        L"NTUSER.DAT.LOG1",
        L"ntuser.dat.LOG1",
        L"NTUSER.DAT.LOG2",
        L"ntuser.dat.LOG2",
        L"ntuser.ini",
        L"NTUSER.MAN",
        // UsrClass.dat is also important
        L"AppData\\Local\\Microsoft\\Windows\\UsrClass.dat",
        L"AppData\\Local\\Microsoft\\Windows\\UsrClass.dat.LOG1",
        L"AppData\\Local\\Microsoft\\Windows\\UsrClass.dat.LOG2"
    };
    
    int filesProcessed = 0;
    int filesSucceeded = 0;
    DWORD lastError = ERROR_SUCCESS;
    
    for (const auto* fileName : criticalFiles) {
        wchar_t fullPath[MAX_PATH * 2];
        _snwprintf_s(fullPath, _countof(fullPath), _TRUNCATE, L"%s\\%s", profilePath, fileName);
        
        // Check if file exists
        DWORD attrs = ::GetFileAttributesW(fullPath);
        if (attrs == INVALID_FILE_ATTRIBUTES) {
            continue;  // File doesn't exist, skip
        }
        
        filesProcessed++;
        
        DWORD fileResult = RepairSingleFileNuclear(
            fullPath,
            userSid.get(),
            systemSid.get(),
            adminsSid.get());
        
        if (fileResult == ERROR_SUCCESS) {
            filesSucceeded++;
        } else {
            lastError = fileResult;
        }
    }
    
    // =========================================================================
    // Step 6: Populate result
    // =========================================================================
    if (result) {
        result->filesProcessed = filesProcessed;
        result->filesSucceeded = filesSucceeded;
        result->lastWin32Error = (lastError != ERROR_SUCCESS) ? static_cast<int32_t>(lastError) : 0;
        
        // Consider success if we processed all files successfully, or at least the main ones
        if (filesProcessed > 0 && filesSucceeded == filesProcessed) {
            result->success = 1;
            wcscpy_s(result->lastError, L"All critical files repaired successfully");
        } else if (filesSucceeded > 0) {
            result->success = 1;  // Partial success
            _snwprintf_s(result->lastError, _countof(result->lastError), _TRUNCATE,
                        L"Repaired %d of %d critical files", filesSucceeded, filesProcessed);
        } else if (filesProcessed == 0) {
            // No critical files found - might be OK (new profile)
            result->success = result->aclsApplied;
            wcscpy_s(result->lastError, L"No NTUSER.DAT found; folder ACLs applied");
        } else {
            result->success = 0;
            _snwprintf_s(result->lastError, _countof(result->lastError), _TRUNCATE,
                        L"Failed to repair critical files (Win32 error: %lu)", lastError);
        }
    }
    
    return (result && result->success) ? 1 : 
           (filesSucceeded > 0 || aclResult == ERROR_SUCCESS) ? 1 : 0;
}

/// <summary>
/// Simplified version that just returns success/failure
/// </summary>
__declspec(dllexport) int32_t __stdcall RepairProfileACLs_Nuclear_Simple(
    const wchar_t* profilePath,
    const wchar_t* targetUsername)
{
    NuclearRepairResult result = {};
    int32_t aclResult = RepairProfileACLs_Nuclear(profilePath, targetUsername, &result);
    
    // CRITICAL FIX: Also verify and repair ProfileList registry after ACL repair
    // This ensures the registry points to the correct path and has Flags=0
    (void)VerifyProfileListRegistry(profilePath, targetUsername);
    
    return aclResult;
}

/// <summary>
/// Verify and repair ProfileList registry entry
/// Ensures ProfileImagePath is correct and Flags=0 (not temporary profile)
/// </summary>
/// <param name="profilePath">Full path to profile (e.g., C:\Users\John)</param>
/// <param name="targetUsername">Username or SID string</param>
/// <returns>1 on success, 0 on failure</returns>
__declspec(dllexport) int32_t __stdcall VerifyProfileListRegistry(
    const wchar_t* profilePath,
    const wchar_t* targetUsername)
{
    if (!profilePath || !targetUsername) return 0;
    
    // Resolve user SID
    UniqueLocalPtr userSid(GetUserSid(targetUsername), LocalMemoryDeleter{});
    if (!userSid) {
        userSid.reset(GetSidFromString(targetUsername));
    }
    if (!userSid) return 0;
    
    // Convert SID to string
    LPWSTR sidString = nullptr;
    if (!::ConvertSidToStringSidW(userSid.get(), &sidString)) {
        return 0;
    }
    
    // Build registry path
    wchar_t regPath[512];
    _snwprintf_s(regPath, _countof(regPath), _TRUNCATE,
                L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList\\%s",
                sidString);
    ::LocalFree(sidString);
    
    // Open registry key
    HKEY hKey = nullptr;
    LONG result = ::RegOpenKeyExW(
        HKEY_LOCAL_MACHINE,
        regPath,
        0,
        KEY_READ | KEY_WRITE,
        &hKey);
    
    if (result != ERROR_SUCCESS) {
        // Key doesn't exist - this might be OK for a newly created user
        // The profile will be created on first logon
        return 1;
    }
    
    bool modified = false;
    
    // Verify/Correct ProfileImagePath
    wchar_t currentPath[MAX_PATH] = {0};
    DWORD pathSize = sizeof(currentPath);
    DWORD valueType = 0;
    
    result = ::RegQueryValueExW(hKey, L"ProfileImagePath", nullptr, &valueType,
                               reinterpret_cast<LPBYTE>(currentPath), &pathSize);
    
    if (result == ERROR_SUCCESS && valueType == REG_SZ) {
        // Compare paths (case-insensitive)
        if (_wcsicmp(currentPath, profilePath) != 0) {
            // Path mismatch - correct it
            ::RegSetValueExW(hKey, L"ProfileImagePath", 0, REG_SZ,
                           reinterpret_cast<const BYTE*>(profilePath),
                           static_cast<DWORD>((wcslen(profilePath) + 1) * sizeof(wchar_t)));
            modified = true;
        }
    }
    
    // Verify/Correct Flags (must be 0 for normal profile)
    DWORD flags = 0;
    DWORD flagsSize = sizeof(flags);
    
    result = ::RegQueryValueExW(hKey, L"Flags", nullptr, &valueType,
                               reinterpret_cast<LPBYTE>(&flags), &flagsSize);
    
    if (result == ERROR_SUCCESS && valueType == REG_DWORD && flags != 0) {
        // Flags is non-zero - this indicates a temporary profile or error
        // Set to 0 for normal profile
        flags = 0;
        ::RegSetValueExW(hKey, L"Flags", 0, REG_DWORD,
                       reinterpret_cast<const BYTE*>(&flags), sizeof(flags));
        modified = true;
    }
    
    // Verify/Correct State (should be 0 when not loaded)
    DWORD state = 0;
    DWORD stateSize = sizeof(state);
    
    result = ::RegQueryValueExW(hKey, L"State", nullptr, &valueType,
                               reinterpret_cast<LPBYTE>(&state), &stateSize);
    
    if (result == ERROR_SUCCESS && valueType == REG_DWORD && state != 0) {
        // State should be 0 when profile is not loaded
        state = 0;
        ::RegSetValueExW(hKey, L"State", 0, REG_DWORD,
                       reinterpret_cast<const BYTE*>(&state), sizeof(state));
        modified = true;
    }
    
    // Verify/Correct RefCount (should be 0 when not in use)
    DWORD refCount = 0;
    DWORD refCountSize = sizeof(refCount);
    
    result = ::RegQueryValueExW(hKey, L"RefCount", nullptr, &valueType,
                               reinterpret_cast<LPBYTE>(&refCount), &refCountSize);
    
    if (result == ERROR_SUCCESS && valueType == REG_DWORD && refCount != 0) {
        // RefCount should be 0 when profile is not in use
        refCount = 0;
        ::RegSetValueExW(hKey, L"RefCount", 0, REG_DWORD,
                       reinterpret_cast<const BYTE*>(&refCount), sizeof(refCount));
        modified = true;
    }
    
    ::RegCloseKey(hKey);
    
    return 1;  // Success
}

/// <summary>
/// Deep Registry Repair - Complete solution for ATOMIQUE profile errors
/// 
/// THIS IS THE CRITICAL FIX FOR:
/// - "Service Client de stratégie de groupe : Accès refusé" at login
/// - ATOMIQUE profile detection (reads real path from registry, not guessing)
/// - Registry hive ACL repair (fixes permissions INSIDE NTUSER.DAT)
/// 
/// WHAT IT DOES:
/// 1. Detects the REAL profile path from ProfileList registry (handles .ATOMIQUE-V2 suffixes)
/// 2. Clears HIDDEN/SYSTEM attributes on NTUSER.DAT (required for RegLoadKey)
/// 3. Loads the registry hive temporarily (mounts NTUSER.DAT as HKLM\OPWZ_TEMP_HIVE)
/// 4. Recursively repairs ALL registry key ACLs inside the hive
/// 5. Safely unloads the hive
/// 
/// SECURITY MODEL:
/// - User: Full Control (KEY_ALL_ACCESS)
/// - SYSTEM: Full Control (CRITICAL - fixes GPSVC access denied!)
/// - Administrators: Full Control
/// 
/// REQUIREMENTS:
/// - Must run with SeRestorePrivilege and SeBackupPrivilege
/// - Profile must NOT be loaded (user must be logged out)
/// - NTUSER.DAT must not be locked by another process
/// </summary>
/// <param name="targetUsername">Username or SID string of the profile owner</param>
/// <param name="result">Output structure with detailed results (can be nullptr)</param>
/// <returns>1 on success, 0 on failure</returns>
__declspec(dllexport) int32_t __stdcall DeepRepairUserProfile(
    const wchar_t* targetUsername,
    DeepRepairResult* result)
{
    // Initialize result
    if (result) {
        memset(result, 0, sizeof(DeepRepairResult));
    }

    // Validate parameters
    if (!targetUsername || targetUsername[0] == L'\0') {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ERROR_INVALID_PARAMETER;
            wcscpy_s(result->errorDetails, L"Invalid parameter: targetUsername is required");
        }
        return 0;
    }

    // =========================================================================
    // Step 1: Resolve User SID
    // =========================================================================

    UniqueLocalPtr userSid(GetUserSid(targetUsername), LocalMemoryDeleter{});
    if (!userSid) {
        // Try as SID string
        userSid.reset(GetSidFromString(targetUsername));
        if (!userSid) {
            if (result) {
                result->success = 0;
                result->lastWin32Error = ::GetLastError();
                _snwprintf_s(result->errorDetails, _countof(result->errorDetails), _TRUNCATE,
                            L"Failed to resolve user SID for '%s'", targetUsername);
            }
            return 0;
        }
    }

    // =========================================================================
    // Step 2: Get REAL Profile Path from Registry (CRITICAL - handles .ATOMIQUE)
    // =========================================================================

    wchar_t realProfilePath[MAX_PATH] = {0};
    if (!GetProfilePathFromRegistry(userSid.get(), realProfilePath, _countof(realProfilePath))) {
        if (result) {
            result->success = 0;
            result->profilePathResolved = 0;
            result->lastWin32Error = ::GetLastError();
            wcscpy_s(result->errorDetails, L"Failed to read ProfileImagePath from registry - profile may not exist");
        }
        return 0;
    }

    if (result) {
        result->profilePathResolved = 1;
        wcscpy_s(result->actualProfilePath, realProfilePath);
    }

    // Verify profile path exists
    DWORD attrs = ::GetFileAttributesW(realProfilePath);
    if (attrs == INVALID_FILE_ATTRIBUTES || !(attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ::GetLastError();
            _snwprintf_s(result->errorDetails, _countof(result->errorDetails), _TRUNCATE,
                        L"Profile path '%s' does not exist or is not accessible", realProfilePath);
        }
        return 0;
    }

    // =========================================================================
    // Step 3: Build Path to NTUSER.DAT
    // =========================================================================

    wchar_t ntuserDatPath[MAX_PATH];
    _snwprintf_s(ntuserDatPath, _countof(ntuserDatPath), _TRUNCATE,
                L"%s\\NTUSER.DAT", realProfilePath);

    // Verify NTUSER.DAT exists
    if (::GetFileAttributesW(ntuserDatPath) == INVALID_FILE_ATTRIBUTES) {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ::GetLastError();
            wcscpy_s(result->errorDetails, L"NTUSER.DAT not found in profile directory");
        }
        return 0;
    }

    // =========================================================================
    // Step 4: Clear HIDDEN/SYSTEM Attributes (Pre-Mount Fix)
    // =========================================================================

    if (!ClearFileAttributes(ntuserDatPath)) {
        if (result) {
            result->attributesCleared = 0;
            result->lastWin32Error = ::GetLastError();
            wcscpy_s(result->errorDetails, L"Failed to clear HIDDEN/SYSTEM attributes on NTUSER.DAT");
        }
        // Not critical - continue anyway
    } else {
        if (result) {
            result->attributesCleared = 1;
        }
    }

    // =========================================================================
    // Step 5: Resolve Required SIDs
    // =========================================================================

    UniqueLocalPtr systemSid(GetWellKnownSid(WinLocalSystemSid), LocalMemoryDeleter{});
    UniqueLocalPtr adminsSid(GetWellKnownSid(WinBuiltinAdministratorsSid), LocalMemoryDeleter{});

    if (!systemSid || !adminsSid) {
        if (result) {
            result->success = 0;
            result->lastWin32Error = ::GetLastError();
            wcscpy_s(result->errorDetails, L"Failed to get SYSTEM or Administrators SID");
        }
        return 0;
    }

    // =========================================================================
    // Step 6: Load Registry Hive (Mount NTUSER.DAT)
    // =========================================================================

    const wchar_t* TEMP_HIVE_NAME = L"OPWZ_TEMP_HIVE";
    LONG loadResult = ::RegLoadKeyW(HKEY_LOCAL_MACHINE, TEMP_HIVE_NAME, ntuserDatPath);

    if (loadResult != ERROR_SUCCESS) {
        if (result) {
            result->success = 0;
            result->hiveLoaded = 0;
            result->lastWin32Error = static_cast<uint32_t>(loadResult);

            if (loadResult == ERROR_SHARING_VIOLATION) {
                wcscpy_s(result->errorDetails, 
                        L"NTUSER.DAT is locked (user may be logged in or profile is loaded)");
            } else if (loadResult == ERROR_ACCESS_DENIED) {
                wcscpy_s(result->errorDetails, 
                        L"Access denied - ensure you have SeRestorePrivilege and SeBackupPrivilege");
            } else {
                _snwprintf_s(result->errorDetails, _countof(result->errorDetails), _TRUNCATE,
                            L"Failed to load registry hive (error %d)", loadResult);
            }
        }
        return 0;
    }

    if (result) {
        result->hiveLoaded = 1;
    }

    // =========================================================================
    // Step 7: Open Mounted Hive Root
    // =========================================================================

    wchar_t hiveRootPath[512];
    _snwprintf_s(hiveRootPath, _countof(hiveRootPath), _TRUNCATE,
                L"MACHINE\\%s", TEMP_HIVE_NAME);

    HKEY hHiveRoot = nullptr;
    LONG openResult = ::RegOpenKeyExW(
        HKEY_LOCAL_MACHINE,
        TEMP_HIVE_NAME,
        0,
        KEY_READ | WRITE_DAC,
        &hHiveRoot);

    if (openResult != ERROR_SUCCESS) {
        // Failed to open - must unload hive
        ::RegUnLoadKeyW(HKEY_LOCAL_MACHINE, TEMP_HIVE_NAME);

        if (result) {
            result->success = 0;
            result->lastWin32Error = static_cast<uint32_t>(openResult);
            wcscpy_s(result->errorDetails, L"Failed to open mounted hive root key");
        }
        return 0;
    }

    // =========================================================================
    // Step 8: Build ACL Once (Performance Optimization)
    // =========================================================================

    // Build registry key ACL once and reuse for all keys
    UniqueLocalPtr registryKeyAcl(
        BuildRegistryKeyAcl(userSid.get(), systemSid.get(), adminsSid.get()),
        LocalMemoryDeleter{});

    if (!registryKeyAcl) {
        // Failed to build ACL - abort
        ::RegCloseKey(hHiveRoot);
        ::RegUnLoadKeyW(HKEY_LOCAL_MACHINE, TEMP_HIVE_NAME);

        if (result) {
            result->success = 0;
            result->lastWin32Error = ::GetLastError();
            wcscpy_s(result->errorDetails, L"Failed to build registry ACL");
        }
        return 0;
    }

    // =========================================================================
    // Step 9: Recursive ACL Repair (Hive Surgery!)
    // =========================================================================

    int32_t keysProcessed = 0;
    int32_t keysSucceeded = 0;

    // Use a fixed-size buffer for key paths (avoids string allocations)
    wchar_t keyPathBuffer[1024];
    _snwprintf_s(keyPathBuffer, _countof(keyPathBuffer), _TRUNCATE,
                L"MACHINE\\%s", TEMP_HIVE_NAME);
    size_t keyPathLen = wcslen(keyPathBuffer);

    RecursiveRepairRegistryKeyAcls(
        hHiveRoot,
        keyPathBuffer,
        keyPathLen,
        static_cast<PACL>(registryKeyAcl.get()),
        keysProcessed,
        keysSucceeded);

    if (result) {
        result->keysProcessed = keysProcessed;
        result->keysSucceeded = keysSucceeded;
    }

    ::RegCloseKey(hHiveRoot);

    // =========================================================================
    // Step 10: Unload Hive (Critical Cleanup!)
    // =========================================================================

    // Force flush before unload
    ::RegFlushKey(HKEY_LOCAL_MACHINE);

    LONG unloadResult = ::RegUnLoadKeyW(HKEY_LOCAL_MACHINE, TEMP_HIVE_NAME);

    if (unloadResult != ERROR_SUCCESS) {
        if (result) {
            result->hiveUnloaded = 0;
            result->lastWin32Error = static_cast<uint32_t>(unloadResult);
            _snwprintf_s(result->errorDetails, _countof(result->errorDetails), _TRUNCATE,
                        L"Warning: Hive unload failed (error %d) - may require reboot", unloadResult);
        }
        // This is a warning, not a fatal error - the ACLs were still fixed
    } else {
        if (result) {
            result->hiveUnloaded = 1;
        }
    }

    // =========================================================================
    // Success!
    // =========================================================================

    if (result) {
        result->success = 1;
        _snwprintf_s(result->errorDetails, _countof(result->errorDetails), _TRUNCATE,
                    L"Deep repair completed: %d/%d keys repaired in profile '%s'",
                    keysSucceeded, keysProcessed, realProfilePath);
    }

    return 1;
}

/// <summary>
/// Simplified version of DeepRepairUserProfile that just returns success/failure
/// Also calls the existing RepairProfileACLs_Nuclear to fix file-level ACLs
/// </summary>
/// <param name="targetUsername">Username or SID string</param>
/// <returns>1 on success, 0 on failure</returns>
__declspec(dllexport) int32_t __stdcall DeepRepairUserProfile_Simple(
    const wchar_t* targetUsername)
{
    // First, get the real profile path
    DeepRepairResult deepResult = {};
    int32_t deepRepairSuccess = DeepRepairUserProfile(targetUsername, &deepResult);

    if (!deepRepairSuccess || !deepResult.profilePathResolved) {
        return 0;
    }

    // Also repair file-level ACLs on NTUSER.DAT and profile folder
    // This ensures both registry AND file permissions are correct
    NuclearRepairResult fileResult = {};
    (void)RepairProfileACLs_Nuclear(
        deepResult.actualProfilePath,
        targetUsername,
        &fileResult);

    // Finally, verify/repair ProfileList registry
    (void)VerifyProfileListRegistry(deepResult.actualProfilePath, targetUsername);

    return deepRepairSuccess;
}

} // extern "C"

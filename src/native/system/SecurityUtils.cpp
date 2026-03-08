// ============================================================================
// SecurityUtils.cpp - Low-Level Windows Security Helpers Implementation
// OpenWizz Profile Migration Tool
//
// Purpose:
// - Modular security primitives for SID resolution, ACL construction
// - RAII wrappers for file attributes and privileges
// - DRY helpers to avoid code duplication across security modules
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "../include/SecurityUtils.hpp"
#include "../include/Logging.hpp"
#include <format>
#include <array>

#pragma comment(lib, "advapi32.lib")

namespace MigrationTool::Security {

// ============================================================================
// FileAttributeGuard Implementation
// ============================================================================

FileAttributeGuard::FileAttributeGuard(const wchar_t* path) noexcept
    : m_path(path ? path : L"")
    , m_originalAttributes(INVALID_FILE_ATTRIBUTES)
    , m_modified(false)
{
    if (m_path.empty()) return;

    m_originalAttributes = ::GetFileAttributesW(m_path.c_str());
    if (m_originalAttributes == INVALID_FILE_ATTRIBUTES) return;

    // Attributes that prevent ACL modification
    constexpr DWORD problematicAttrs = 
        FILE_ATTRIBUTE_HIDDEN | 
        FILE_ATTRIBUTE_SYSTEM | 
        FILE_ATTRIBUTE_READONLY;

    if (m_originalAttributes & problematicAttrs) {
        DWORD newAttrs = m_originalAttributes & ~problematicAttrs;
        
        // Ensure we keep at least FILE_ATTRIBUTE_NORMAL if nothing else
        if (newAttrs == 0) {
            newAttrs = FILE_ATTRIBUTE_NORMAL;
        }

        if (::SetFileAttributesW(m_path.c_str(), newAttrs)) {
            m_modified = true;
            OwLog::Debug(
                std::format(L"FileAttributeGuard: Removed attrs 0x{:X} from '{}'", 
                    m_originalAttributes & problematicAttrs, m_path),
                L"SecurityUtils");
        } else {
            OwLog::Warn(
                std::format(L"FileAttributeGuard: Failed to modify attrs on '{}' (err: {})", 
                    m_path, ::GetLastError()),
                L"SecurityUtils");
        }
    }
}

FileAttributeGuard::~FileAttributeGuard() noexcept {
    Restore();
}

void FileAttributeGuard::Restore() noexcept {
    if (m_modified && !m_path.empty() && 
        m_originalAttributes != INVALID_FILE_ATTRIBUTES) {
        if (::SetFileAttributesW(m_path.c_str(), m_originalAttributes)) {
            OwLog::Debug(
                std::format(L"FileAttributeGuard: Restored attrs 0x{:X} on '{}'", 
                    m_originalAttributes, m_path),
                L"SecurityUtils");
        }
        m_modified = false;
    }
}

// ============================================================================
// PrivilegeGuard Implementation
// ============================================================================

PrivilegeGuard::PrivilegeGuard(const wchar_t* privilegeName) noexcept
    : m_hToken(INVALID_HANDLE_VALUE)
    , m_previousState{}
    , m_enabled(false)
{
    if (!privilegeName) return;

    if (!::OpenProcessToken(::GetCurrentProcess(), 
        TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &m_hToken)) {
        return;
    }

    TOKEN_PRIVILEGES tp = {};
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

    if (!::LookupPrivilegeValueW(nullptr, privilegeName, &tp.Privileges[0].Luid)) {
        ::CloseHandle(m_hToken);
        m_hToken = INVALID_HANDLE_VALUE;
        return;
    }

    DWORD returnLength = 0;
    m_enabled = ::AdjustTokenPrivileges(m_hToken, FALSE, &tp, 
        sizeof(TOKEN_PRIVILEGES), &m_previousState, &returnLength) != 0;
    
    if (m_enabled && ::GetLastError() == ERROR_NOT_ALL_ASSIGNED) {
        m_enabled = false;
    }

    if (m_enabled) {
        OwLog::Debug(std::format(L"PrivilegeGuard: Enabled {}", privilegeName), L"SecurityUtils");
    }
}

PrivilegeGuard::~PrivilegeGuard() noexcept {
    if (m_hToken != INVALID_HANDLE_VALUE) {
        if (m_enabled) {
            // Restore previous privilege state
            ::AdjustTokenPrivileges(m_hToken, FALSE, &m_previousState, 0, nullptr, nullptr);
        }
        // Always close the token handle to prevent handle leak (SonarQube: S2095)
        ::CloseHandle(m_hToken);
    }
}

// ============================================================================
// SID Resolution Functions
// ============================================================================

PSID GetWellKnownSid(WELL_KNOWN_SID_TYPE sidType) noexcept {
    DWORD sidSize = SECURITY_MAX_SID_SIZE;
    PSID sid = ::LocalAlloc(LPTR, sidSize);
    
    if (!sid) return nullptr;

    if (!::CreateWellKnownSid(sidType, nullptr, sid, &sidSize)) {
        ::LocalFree(sid);
        return nullptr;
    }

    return sid;
}

PSID GetSidFromUsername(const wchar_t* username) noexcept {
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

PSID GetSidFromString(const wchar_t* sidString) noexcept {
    if (!sidString || sidString[0] == L'\0') return nullptr;

    PSID sid = nullptr;
    if (!::ConvertStringSidToSidW(sidString, &sid)) {
        return nullptr;
    }

    return sid;
}

std::wstring SidToString(PSID sid) noexcept {
    if (!sid || !::IsValidSid(sid)) return L"";

    LPWSTR sidString = nullptr;
    if (::ConvertSidToStringSidW(sid, &sidString)) {
        std::wstring result = sidString;
        ::LocalFree(sidString);
        return result;
    }
    return L"";
}

PSID WaitForUserSid(
    const wchar_t* username, 
    int maxRetries, 
    DWORD retryDelayMs) noexcept 
{
    if (!username || username[0] == L'\0') return nullptr;

    for (int attempt = 0; attempt < maxRetries; ++attempt) {
        PSID sid = GetSidFromUsername(username);
        if (sid) {
            OwLog::Debug(
                std::format(L"WaitForUserSid: Found SID for '{}' on attempt {}", 
                    username, attempt + 1),
                L"SecurityUtils");
            return sid;
        }

        if (attempt < maxRetries - 1) {
            OwLog::Debug(
                std::format(L"WaitForUserSid: Attempt {} failed for '{}', retrying in {}ms...", 
                    attempt + 1, username, retryDelayMs),
                L"SecurityUtils");
            ::Sleep(retryDelayMs);
        }
    }

    OwLog::Warn(
        std::format(L"WaitForUserSid: Exhausted {} retries for '{}'", 
            maxRetries, username),
        L"SecurityUtils");
    return nullptr;
}

// ============================================================================
// ACL Construction Functions
// ============================================================================

PACL BuildTrinityAcl(
    PSID userSid,
    PSID systemSid,
    PSID adminsSid,
    bool enableInheritance) noexcept 
{
    if (!userSid || !systemSid || !adminsSid) return nullptr;

    // ========================================================================
    // CRITICAL FIX: Add Interactive and Authenticated Users for successful logon
    // Without these, the user will experience instant disconnect after login.
    // ========================================================================
    
    // Get Interactive Users SID (S-1-5-4)
    UniqueLocalPtr interactiveSid(
        GetWellKnownSid(WinInteractiveSid), 
        LocalMemoryDeleter{});
    
    // Get Authenticated Users SID (S-1-5-11)
    UniqueLocalPtr authenticatedSid(
        GetWellKnownSid(WinAuthenticatedUserSid), 
        LocalMemoryDeleter{});
    
    if (!interactiveSid || !authenticatedSid) {
        OwLog::Warn(L"BuildTrinityAcl: Failed to get Interactive/Authenticated Users SIDs", 
            L"SecurityUtils");
        // Continue anyway - better to have partial ACL than none
    }

    // Access flags
    constexpr DWORD fullControlMask = GENERIC_ALL;
    constexpr DWORD readExecuteMask = GENERIC_READ | GENERIC_EXECUTE;

    // Inheritance flags for containers (folders)
    const DWORD inheritFlags = enableInheritance 
        ? (CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE) 
        : NO_INHERITANCE;

    // Build EXPLICIT_ACCESS entries (now 5 entries instead of 3)
    std::array<EXPLICIT_ACCESS_W, 5> ea{};

    // Entry 1: User - Full Control
    ea[0].grfAccessPermissions = fullControlMask;
    ea[0].grfAccessMode = SET_ACCESS;
    ea[0].grfInheritance = inheritFlags;
    ea[0].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea[0].Trustee.TrusteeType = TRUSTEE_IS_USER;
    ea[0].Trustee.ptstrName = static_cast<LPWSTR>(userSid);

    // Entry 2: SYSTEM - Full Control (CRITICAL for GPSVC!)
    ea[1].grfAccessPermissions = fullControlMask;
    ea[1].grfAccessMode = SET_ACCESS;
    ea[1].grfInheritance = inheritFlags;
    ea[1].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea[1].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    ea[1].Trustee.ptstrName = static_cast<LPWSTR>(systemSid);

    // Entry 3: Administrators - Full Control
    ea[2].grfAccessPermissions = fullControlMask;
    ea[2].grfAccessMode = SET_ACCESS;
    ea[2].grfInheritance = inheritFlags;
    ea[2].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea[2].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    ea[2].Trustee.ptstrName = static_cast<LPWSTR>(adminsSid);

    // Entry 4: Interactive - Read/Execute (CRITICAL for user logon!)
    ea[3].grfAccessPermissions = readExecuteMask;
    ea[3].grfAccessMode = SET_ACCESS;
    ea[3].grfInheritance = inheritFlags;
    ea[3].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea[3].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    ea[3].Trustee.ptstrName = static_cast<LPWSTR>(interactiveSid.get());

    // Entry 5: Authenticated Users - Read/Execute (CRITICAL for user logon!)
    ea[4].grfAccessPermissions = readExecuteMask;
    ea[4].grfAccessMode = SET_ACCESS;
    ea[4].grfInheritance = inheritFlags;
    ea[4].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea[4].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    ea[4].Trustee.ptstrName = static_cast<LPWSTR>(authenticatedSid.get());

    // Create the ACL with all 5 entries
    PACL acl = nullptr;
    DWORD result = ::SetEntriesInAclW(5, ea.data(), nullptr, &acl);

    if (result != ERROR_SUCCESS) {
        OwLog::Error(std::format(L"BuildTrinityAcl: SetEntriesInAcl failed: {}", result), 
            L"SecurityUtils");
        return nullptr;
    }

    OwLog::Debug(L"BuildTrinityAcl: Created ACL with User, SYSTEM, Admins, Interactive, and Authenticated Users", 
        L"SecurityUtils");
    
    return acl;
}

SecurityResult ApplySecurityToPath(
    const wchar_t* path,
    PSID ownerSid,
    PACL dacl,
    bool isDirectory,
    bool protectDacl) noexcept 
{
    if (!path || path[0] == L'\0') {
        return SecurityResult::Fail(
            SecurityError::InvalidParameter, 
            ERROR_INVALID_PARAMETER, 
            L"Path is empty");
    }

    if (!dacl) {
        return SecurityResult::Fail(
            SecurityError::InvalidParameter, 
            ERROR_INVALID_PARAMETER, 
            L"DACL is null");
    }

    // For files, temporarily modify attributes if needed
    FileAttributeGuard attrGuard(isDirectory ? nullptr : path);

    // Build security information flags
    SECURITY_INFORMATION secInfo = DACL_SECURITY_INFORMATION;
    
    if (ownerSid) {
        secInfo |= OWNER_SECURITY_INFORMATION;
    }
    
    if (protectDacl) {
        secInfo |= PROTECTED_DACL_SECURITY_INFORMATION;
    }

    // Apply security
    std::wstring mutablePath(path);
    DWORD result = ::SetNamedSecurityInfoW(
        mutablePath.data(),
        SE_FILE_OBJECT,
        secInfo,
        ownerSid,
        nullptr,        // Group SID (not changing)
        dacl,
        nullptr);       // SACL (not changing)

    if (result != ERROR_SUCCESS) {
        return SecurityResult::Fail(
            SecurityError::PermissionApplyFailed,
            result,
            std::format(L"SetNamedSecurityInfo failed on '{}': error {}", path, result));
    }

    return SecurityResult::Ok(
        std::format(L"Security applied to '{}'", path));
}

// ============================================================================
// Privilege Management
// ============================================================================

bool EnablePrivilege(const wchar_t* privilegeName) noexcept {
    if (!privilegeName) return false;

    HANDLE hToken;
    if (!::OpenProcessToken(::GetCurrentProcess(), 
        TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
        return false;
    }

    TOKEN_PRIVILEGES tp = {};
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

    if (!::LookupPrivilegeValueW(nullptr, privilegeName, &tp.Privileges[0].Luid)) {
        ::CloseHandle(hToken);
        return false;
    }

    bool success = ::AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), nullptr, nullptr) != 0
        && ::GetLastError() != ERROR_NOT_ALL_ASSIGNED;

    ::CloseHandle(hToken);
    return success;
}

void EnableSecurityPrivileges() noexcept {
    (void)EnablePrivilege(SE_TAKE_OWNERSHIP_NAME);
    (void)EnablePrivilege(SE_RESTORE_NAME);
    (void)EnablePrivilege(SE_SECURITY_NAME);
    (void)EnablePrivilege(SE_BACKUP_NAME);
    
    OwLog::Debug(L"Enabled security privileges (TakeOwnership, Restore, Security, Backup)", 
        L"SecurityUtils");
}

// ============================================================================
// Registry Hive Security Functions
// ============================================================================

SecurityResult RepairInternalRegistryACLs(
    const wchar_t* ntuserDatPath,
    PSID userSid,
    PSID systemSid,
    PSID adminsSid) noexcept 
{
    if (!ntuserDatPath || ntuserDatPath[0] == L'\0') {
        return SecurityResult::Fail(
            SecurityError::InvalidParameter, 
            ERROR_INVALID_PARAMETER, 
            L"NTUSER.DAT path is empty");
    }

    if (!userSid || !systemSid || !adminsSid) {
        return SecurityResult::Fail(
            SecurityError::InvalidParameter, 
            ERROR_INVALID_PARAMETER, 
            L"One or more SIDs are null");
    }

    OwLog::Info(L"Repairing internal registry ACLs for: " + std::wstring(ntuserDatPath), 
        L"SecurityUtils");

    // Ensure we have the required privileges
    EnableSecurityPrivileges();
    (void)EnablePrivilege(SE_RESTORE_NAME);
    (void)EnablePrivilege(SE_BACKUP_NAME);

    // Generate unique mount point name to avoid conflicts
    ULONGLONG tickCount = ::GetTickCount64();
    std::wstring mountPoint = std::format(L"OPENWIZZ_HIVE_REPAIR_{}", tickCount);

    OwLog::Debug(L"Mounting hive at: HKLM\\" + mountPoint, L"SecurityUtils");

    // Load the hive
    LONG loadResult = ::RegLoadKeyW(HKEY_LOCAL_MACHINE, mountPoint.c_str(), ntuserDatPath);
    if (loadResult != ERROR_SUCCESS) {
        return SecurityResult::Fail(
            SecurityError::PermissionApplyFailed,
            loadResult,
            std::format(L"RegLoadKey failed: error {}", loadResult));
    }

    // Ensure we unload the hive on exit
    struct HiveUnloader {
        std::wstring mountPt;
        ~HiveUnloader() {
            if (!mountPt.empty()) {
                // Wait a bit before unloading
                ::Sleep(100);
                
                // Retry unload up to 5 times
                for (int attempt = 0; attempt < 5; ++attempt) {
                    LONG result = ::RegUnLoadKeyW(HKEY_LOCAL_MACHINE, mountPt.c_str());
                    if (result == ERROR_SUCCESS) {
                        OwLog::Debug(L"Hive unloaded successfully", L"SecurityUtils");
                        return;
                    }
                    if (attempt < 4) {
                        ::Sleep(500);
                    }
                }
                OwLog::Warn(L"Failed to unload hive - may require system restart", L"SecurityUtils");
            }
        }
    };
    HiveUnloader unloader{ mountPoint };

    // Open the mounted hive
    std::wstring mountKeyPath = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList";
    std::wstring fullMountPath = mountPoint;
    
    HKEY hMountedHive = nullptr;
    LONG openResult = ::RegOpenKeyExW(
        HKEY_LOCAL_MACHINE, 
        fullMountPath.c_str(), 
        0, 
        KEY_READ | KEY_WRITE | WRITE_DAC | WRITE_OWNER | READ_CONTROL,
        &hMountedHive);

    if (openResult != ERROR_SUCCESS) {
        return SecurityResult::Fail(
            SecurityError::PermissionApplyFailed,
            openResult,
            std::format(L"RegOpenKeyEx on mounted hive failed: error {}", openResult));
    }

    // RAII for hive key
    struct KeyCloser {
        HKEY key;
        ~KeyCloser() { if (key) ::RegCloseKey(key); }
    };
    KeyCloser closer{ hMountedHive };

    OwLog::Debug(L"Mounted hive opened, applying ACLs to root key...", L"SecurityUtils");

    // Build the ACL (no inheritance for registry keys)
    UniqueLocalPtr acl(BuildTrinityAcl(userSid, systemSid, adminsSid, false), LocalMemoryDeleter{});
    if (!acl) {
        return SecurityResult::Fail(
            SecurityError::AclConstructionFailed,
            ::GetLastError(),
            L"Failed to build ACL for registry key");
    }

    // Set ownership to the target user
    DWORD secResult = ::SetSecurityInfo(
        hMountedHive,
        SE_REGISTRY_KEY,
        OWNER_SECURITY_INFORMATION,
        userSid,
        nullptr, nullptr, nullptr);

    if (secResult != ERROR_SUCCESS) {
        OwLog::Warn(std::format(L"SetSecurityInfo (OWNER) failed: {}", secResult), L"SecurityUtils");
        // Continue anyway - not fatal
    } else {
        OwLog::Debug(L"Set registry key owner to target user", L"SecurityUtils");
    }

    // Apply the DACL to the registry key
    secResult = ::SetSecurityInfo(
        hMountedHive,
        SE_REGISTRY_KEY,
        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
        nullptr, nullptr,
        static_cast<PACL>(acl.get()),
        nullptr);

    if (secResult != ERROR_SUCCESS) {
        return SecurityResult::Fail(
            SecurityError::PermissionApplyFailed,
            secResult,
            std::format(L"SetSecurityInfo (DACL) on registry key failed: error {}", secResult));
    }

    OwLog::Success(L"Internal registry ACLs repaired successfully", L"SecurityUtils");
    
    return SecurityResult::Ok(L"Internal registry ACLs repaired");
}

SecurityResult NormalizeNtuserDatAttributes(
    const wchar_t* ntuserDatPath) noexcept 
{
    if (!ntuserDatPath || ntuserDatPath[0] == L'\0') {
        return SecurityResult::Fail(
            SecurityError::InvalidParameter, 
            ERROR_INVALID_PARAMETER, 
            L"NTUSER.DAT path is empty");
    }

    OwLog::Debug(L"Normalizing NTUSER.DAT attributes: " + std::wstring(ntuserDatPath), 
        L"SecurityUtils");

    // Get current attributes
    DWORD attrs = ::GetFileAttributesW(ntuserDatPath);
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        DWORD err = ::GetLastError();
        return SecurityResult::Fail(
            SecurityError::PathNotFound,
            err,
            std::format(L"GetFileAttributes failed: error {}", err));
    }

    // Check if problematic attributes are set
    const DWORD problematicAttrs = FILE_ATTRIBUTE_HIDDEN | 
                                    FILE_ATTRIBUTE_SYSTEM | 
                                    FILE_ATTRIBUTE_READONLY;

    if ((attrs & problematicAttrs) == 0) {
        OwLog::Debug(L"NTUSER.DAT attributes already normalized", L"SecurityUtils");
        return SecurityResult::Ok(L"Attributes already normalized");
    }

    OwLog::Info(std::format(L"Removing problematic attributes: 0x{:X}", attrs & problematicAttrs), 
        L"SecurityUtils");

    // Remove problematic attributes permanently
    DWORD newAttrs = attrs & ~problematicAttrs;
    
    // Ensure at least ARCHIVE is set (standard for user files)
    if (newAttrs == 0) {
        newAttrs = FILE_ATTRIBUTE_ARCHIVE;
    }

    if (!::SetFileAttributesW(ntuserDatPath, newAttrs)) {
        DWORD err = ::GetLastError();
        return SecurityResult::Fail(
            SecurityError::FileAttributeChangeFailed,
            err,
            std::format(L"SetFileAttributes failed: error {}", err));
    }

    OwLog::Success(std::format(L"NTUSER.DAT attributes normalized: 0x{:X} -> 0x{:X}", 
        attrs, newAttrs), L"SecurityUtils");
    
    return SecurityResult::Ok(L"Attributes normalized successfully");
}

} // namespace MigrationTool::Security

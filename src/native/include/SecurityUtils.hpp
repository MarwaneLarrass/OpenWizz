// ============================================================================
// SecurityUtils.hpp - Low-Level Windows Security Helpers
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

#pragma once

#include <Windows.h>
#include <AclAPI.h>
#include <Sddl.h>
#include <string>
#include <vector>
#include <memory>

namespace MigrationTool::Security {

// ============================================================================
// Error Codes - Specific return codes for security operations
// ============================================================================

enum class SecurityError : uint32_t {
    Success = 0,
    InvalidParameter = 1,
    SidResolutionFailed = 2,
    AclConstructionFailed = 3,
    PermissionApplyFailed = 4,
    OwnershipChangeFailed = 5,
    PrivilegeEnableFailed = 6,
    FileAttributeChangeFailed = 7,
    AccessDenied = 8,
    PathNotFound = 9,
    UserNotFound = 10,
    GroupNotFound = 11,
    RetryExhausted = 12
};

/// <summary>
/// Result structure for security operations with detailed error information
/// </summary>
struct SecurityResult {
    bool success = false;
    SecurityError errorCode = SecurityError::Success;
    DWORD win32Error = 0;
    std::wstring message;

    static SecurityResult Ok(const std::wstring& msg = L"Success") {
        return { true, SecurityError::Success, 0, msg };
    }

    static SecurityResult Fail(SecurityError code, DWORD win32Err, const std::wstring& msg) {
        return { false, code, win32Err, msg };
    }
};

// ============================================================================
// RAII Wrappers
// ============================================================================

/// <summary>
/// RAII wrapper for LocalAlloc/LocalFree memory
/// </summary>
struct LocalMemoryDeleter {
    void operator()(void* ptr) const noexcept {
        if (ptr) ::LocalFree(ptr);
    }
};

using UniqueLocalPtr = std::unique_ptr<void, LocalMemoryDeleter>;

/// <summary>
/// RAII wrapper for SIDs allocated with AllocateAndInitializeSid
/// </summary>
struct SidDeleter {
    void operator()(PSID sid) const noexcept {
        if (sid) ::FreeSid(sid);
    }
};

using UniqueSid = std::unique_ptr<void, SidDeleter>;

/// <summary>
/// RAII wrapper to temporarily remove Hidden/System/ReadOnly attributes
/// Automatically restores attributes on destruction
/// </summary>
class FileAttributeGuard {
public:
    /// <summary>
    /// Constructor - removes problematic file attributes
    /// </summary>
    /// <param name="path">Path to the file</param>
    explicit FileAttributeGuard(const wchar_t* path) noexcept;
    
    /// <summary>
    /// Destructor - restores original attributes
    /// </summary>
    ~FileAttributeGuard() noexcept;

    /// <summary>
    /// Manually restore original attributes (called automatically in destructor)
    /// </summary>
    void Restore() noexcept;

    /// <summary>
    /// Check if attributes were modified
    /// </summary>
    [[nodiscard]] bool WasModified() const noexcept { return m_modified; }

    /// <summary>
    /// Get the original file attributes
    /// </summary>
    [[nodiscard]] DWORD GetOriginalAttributes() const noexcept { return m_originalAttributes; }

    // Non-copyable, non-movable
    FileAttributeGuard(const FileAttributeGuard&) = delete;
    FileAttributeGuard& operator=(const FileAttributeGuard&) = delete;
    FileAttributeGuard(FileAttributeGuard&&) = delete;
    FileAttributeGuard& operator=(FileAttributeGuard&&) = delete;

private:
    std::wstring m_path;
    DWORD m_originalAttributes;
    bool m_modified;
};

/// <summary>
/// RAII wrapper to enable a Windows privilege for the current process
/// Automatically disables the privilege on destruction
/// </summary>
class PrivilegeGuard {
public:
    /// <summary>
    /// Constructor - enables the specified privilege
    /// </summary>
    /// <param name="privilegeName">Privilege constant (e.g., SE_TAKE_OWNERSHIP_NAME)</param>
    explicit PrivilegeGuard(const wchar_t* privilegeName) noexcept;
    
    /// <summary>
    /// Destructor - disables the privilege
    /// </summary>
    ~PrivilegeGuard() noexcept;

    /// <summary>
    /// Check if privilege was successfully enabled
    /// </summary>
    [[nodiscard]] bool IsEnabled() const noexcept { return m_enabled; }

    // Non-copyable
    PrivilegeGuard(const PrivilegeGuard&) = delete;
    PrivilegeGuard& operator=(const PrivilegeGuard&) = delete;

private:
    HANDLE m_hToken;
    TOKEN_PRIVILEGES m_previousState;
    bool m_enabled;
};

// ============================================================================
// SID Resolution Functions
// ============================================================================

/// <summary>
/// Get a well-known SID (SYSTEM, Administrators, Users, etc.)
/// </summary>
/// <param name="sidType">Type of well-known SID</param>
/// <returns>Allocated SID (caller must LocalFree), or nullptr on failure</returns>
[[nodiscard]] PSID GetWellKnownSid(WELL_KNOWN_SID_TYPE sidType) noexcept;

/// <summary>
/// Resolve a username to its SID
/// </summary>
/// <param name="username">Username (can be "DOMAIN\\user" or just "user")</param>
/// <returns>Allocated SID (caller must LocalFree), or nullptr on failure</returns>
[[nodiscard]] PSID GetSidFromUsername(const wchar_t* username) noexcept;

/// <summary>
/// Convert a SID string (S-1-5-21-...) to a SID
/// </summary>
/// <param name="sidString">String representation of SID</param>
/// <returns>Allocated SID (caller must LocalFree), or nullptr on failure</returns>
[[nodiscard]] PSID GetSidFromString(const wchar_t* sidString) noexcept;

/// <summary>
/// Convert a SID to its string representation
/// </summary>
/// <param name="sid">SID to convert</param>
/// <returns>SID string, or empty string on failure</returns>
[[nodiscard]] std::wstring SidToString(PSID sid) noexcept;

/// <summary>
/// Wait for a user SID to become available after account creation
/// </summary>
/// <param name="username">Username to resolve</param>
/// <param name="maxRetries">Maximum number of retry attempts</param>
/// <param name="retryDelayMs">Delay between retries in milliseconds</param>
/// <returns>Allocated SID, or nullptr if all retries exhausted</returns>
[[nodiscard]] PSID WaitForUserSid(
    const wchar_t* username, 
    int maxRetries = 10, 
    DWORD retryDelayMs = 100) noexcept;

// ============================================================================
// ACL Construction Functions
// ============================================================================

/// <summary>
/// Build an ACL granting Full Control to User, SYSTEM, and Administrators
/// This is the "Trinity" ACL required for proper profile folder access
/// </summary>
/// <param name="userSid">User SID</param>
/// <param name="systemSid">SYSTEM SID</param>
/// <param name="adminsSid">Administrators SID</param>
/// <param name="enableInheritance">Enable inheritance for containers</param>
/// <returns>Allocated ACL (caller must LocalFree), or nullptr on failure</returns>
[[nodiscard]] PACL BuildTrinityAcl(
    PSID userSid,
    PSID systemSid,
    PSID adminsSid,
    bool enableInheritance) noexcept;

/// <summary>
/// Apply a DACL and optional owner to a file or directory
/// </summary>
/// <param name="path">Path to the file/directory</param>
/// <param name="ownerSid">New owner SID (can be nullptr to not change)</param>
/// <param name="dacl">DACL to apply</param>
/// <param name="isDirectory">True if path is a directory</param>
/// <param name="protectDacl">Disable inheritance from parent</param>
/// <returns>SecurityResult with operation status</returns>
[[nodiscard]] SecurityResult ApplySecurityToPath(
    const wchar_t* path,
    PSID ownerSid,
    PACL dacl,
    bool isDirectory,
    bool protectDacl = true) noexcept;

// ============================================================================
// Privilege Management
// ============================================================================

/// <summary>
/// Enable a privilege for the current process
/// </summary>
/// <param name="privilegeName">Privilege constant (e.g., SE_TAKE_OWNERSHIP_NAME)</param>
/// <returns>true if privilege was enabled</returns>
[[nodiscard]] bool EnablePrivilege(const wchar_t* privilegeName) noexcept;

/// <summary>
/// Enable all privileges needed for security operations
/// </summary>
void EnableSecurityPrivileges() noexcept;

// ============================================================================
// Registry Hive Security Functions
// ============================================================================

/// <summary>
/// Repairs internal registry ACLs in NTUSER.DAT by mounting the hive
/// and fixing permissions on the root keys. This addresses the "Transwiz Gap"
/// where old SID references remain inside the registry hive even after
/// fixing external NTFS permissions.
/// </summary>
/// <param name="ntuserDatPath">Full path to NTUSER.DAT file</param>
/// <param name="userSid">Target user SID</param>
/// <param name="systemSid">SYSTEM SID</param>
/// <param name="adminsSid">Administrators SID</param>
/// <returns>SecurityResult with operation status</returns>
[[nodiscard]] SecurityResult RepairInternalRegistryACLs(
    const wchar_t* ntuserDatPath,
    PSID userSid,
    PSID systemSid,
    PSID adminsSid) noexcept;

/// <summary>
/// Normalizes NTUSER.DAT file attributes to ensure Windows can load it.
/// Removes Hidden, System, and ReadOnly attributes permanently.
/// This prevents GPSVC from failing when trying to mount the hive.
/// </summary>
/// <param name="ntuserDatPath">Full path to NTUSER.DAT file</param>
/// <returns>SecurityResult with operation status</returns>
[[nodiscard]] SecurityResult NormalizeNtuserDatAttributes(
    const wchar_t* ntuserDatPath) noexcept;

} // namespace MigrationTool::Security

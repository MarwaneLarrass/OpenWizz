// ============================================================================
// CoreApiExports_Security_Internal.hpp
// Internal helpers and types for security operations
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#pragma once

#include <Windows.h>
#include <aclapi.h>
#include <sddl.h>
#include <memory>
#include <array>
#include <cstddef>
#include <string>

namespace OpenWizz::Security {

// ============================================================================
// Smart Pointer Deleters
// ============================================================================

struct LocalMemoryDeleter {
    void operator()(void* ptr) const noexcept {
        if (ptr) ::LocalFree(ptr);
    }
};

struct SidDeleter {
    void operator()(PSID sid) const noexcept {
        if (sid) ::FreeSid(sid);
    }
};

// ============================================================================
// Type Aliases
// ============================================================================

using UniqueLocalPtr = std::unique_ptr<void, LocalMemoryDeleter>;
using UniqueSid = std::unique_ptr<void, SidDeleter>;

// Maximum number of ACEs we support (User, SYSTEM, Admins, Interactive, AuthUsers, AppPackages)
constexpr size_t MAX_ACE_ENTRIES = 6;

// ============================================================================
// SID Resolution Functions
// ============================================================================

/// <summary>
/// Get well-known SID (SYSTEM, Administrators, etc.)
/// </summary>
[[nodiscard]] PSID GetWellKnownSid(WELL_KNOWN_SID_TYPE sidType) noexcept;

/// <summary>
/// Resolve username to SID
/// </summary>
[[nodiscard]] PSID GetUserSid(const wchar_t* username) noexcept;

/// <summary>
/// Get SID from string representation (S-1-5-21-...)
/// </summary>
[[nodiscard]] PSID GetSidFromString(const wchar_t* sidString) noexcept;

// ============================================================================
// ACL Building Functions
// ============================================================================

/// <summary>
/// Build ACL with 6 SIDs for Windows 10/11 compatibility
/// Returns nullptr on failure
/// </summary>
[[nodiscard]] PACL BuildFullControlAcl(
    PSID userSid,
    PSID systemSid,
    PSID adminsSid,
    bool enableInheritance) noexcept;

// ============================================================================
// File Security Operations
// ============================================================================

/// <summary>
/// Apply security to a single path (file or directory)
/// Uses non-const wchar_t* for Windows API compatibility
/// </summary>
[[nodiscard]] DWORD ApplySecurityToPath(
    wchar_t* path,
    PSID ownerSid,
    PACL dacl,
    bool isDirectory) noexcept;

/// <summary>
/// Recursively apply security to directory tree
/// </summary>
[[nodiscard]] bool ApplySecurityRecursive(
    const std::wstring& path,
    PSID ownerSid,
    PACL folderDacl,
    PACL fileDacl,
    int32_t* processedCount,
    int32_t* errorCount) noexcept;

/// <summary>
/// Repair NTUSER.DAT and related critical files
/// </summary>
[[nodiscard]] DWORD RepairNtuserDat(
    const std::wstring& profilePath,
    PSID ownerSid,
    PACL dacl) noexcept;

// ============================================================================
// File Attribute Guard (RAII)
// ============================================================================

/// <summary>
/// RAII wrapper to temporarily remove Hidden/System/ReadOnly attributes
/// </summary>
class FileAttributeGuard {
public:
    explicit FileAttributeGuard(const wchar_t* path, bool keepModified = false) noexcept;
    ~FileAttributeGuard() noexcept;
    
    // Non-copyable, movable
    FileAttributeGuard(const FileAttributeGuard&) = delete;
    FileAttributeGuard& operator=(const FileAttributeGuard&) = delete;
    FileAttributeGuard(FileAttributeGuard&&) noexcept = default;
    FileAttributeGuard& operator=(FileAttributeGuard&&) noexcept = default;
    
    void Restore() noexcept;
    [[nodiscard]] bool WasModified() const noexcept { return m_modified; }
    
private:
    std::wstring m_path;
    DWORD m_originalAttributes = INVALID_FILE_ATTRIBUTES;
    bool m_modified = false;
    bool m_keepModified = false;
};

// ============================================================================
// Privilege Management
// ============================================================================

/// <summary>
/// Enable a specific privilege in current process token
/// </summary>
[[nodiscard]] bool EnablePrivilege(const wchar_t* privilegeName) noexcept;

/// <summary>
/// Enable all security-related privileges
/// </summary>
void EnableSecurityPrivileges() noexcept;

} // namespace OpenWizz::Security

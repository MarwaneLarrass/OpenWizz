// ============================================================================
// TranswizMigration.hpp
// Transwiz-Style SID Translation & Modern ProfSvc Registration
//
// Purpose:
// Part 1 - Transwiz-Style Registry Migration:
//   - Mount NTUSER.DAT via RegLoadKeyW into HKU\OW_TEMP_MOUNT
//   - Recursive SID replace in all value types (SZ, EXPAND_SZ, BINARY)
//   - Apply SetSecurityInfo for ownership + Full Control on mounted hive
//
// Part 2 - Modern Windows 10/11 ProfSvc Logic:
//   - ProfileList registration under HKLM
//   - RefCount / State initialization for clean first-login
//   - KnownFolders alignment via SHGetKnownFolderPath
//
// Technical Details:
//   - Uses std::expected<void, OwErrorCode> for each migration step
//   - Requires SE_RESTORE_NAME and SE_BACKUP_NAME privileges
//   - Uses std::span<uint8_t> and C++23 algorithms for binary scanning
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <expected>
#include <span>
#include <functional>
#include <Windows.h>
#include <AclAPI.h>

#include "ErrorHandling.hpp"
#include "SidTranslation.hpp"

namespace MigrationTool {

    // =========================================================================
    // Progress callback for Transwiz migration
    // =========================================================================

    using TranswizProgress = std::function<void(
        int percentComplete,
        uint64_t keysProcessed,
        const std::wstring& currentKey
    )>;

    // =========================================================================
    // Transwiz migration statistics
    // =========================================================================

    struct TranswizStats {
        uint64_t keysProcessed = 0;
        uint64_t valuesScanned = 0;
        uint64_t valuesReplaced = 0;
        uint64_t binaryValuesScanned = 0;
        uint64_t binaryValuesReplaced = 0;
        uint64_t aclsUpdated = 0;
        uint64_t errors = 0;
        std::vector<std::wstring> failedKeys;
    };

    // =========================================================================
    // ProfileList entry information
    // =========================================================================

    struct ProfileListEntry {
        std::wstring sid;
        std::wstring profileImagePath;
        DWORD state = 0;
        DWORD refCount = 0;
        DWORD flags = 0;
        bool exists = false;
    };

    // =========================================================================
    // KnownFolder alignment result
    // =========================================================================

    struct KnownFolderCheck {
        std::wstring folderName;
        std::wstring expectedPath;
        std::wstring actualPath;
        bool aligned = false;
    };

    // =========================================================================
    // Part 1: Transwiz-Style Registry Migration Engine
    // =========================================================================

    class TranswizEngine {
    public:
        static constexpr const wchar_t* MOUNT_KEY_NAME = L"OW_TEMP_MOUNT";

        TranswizEngine();
        ~TranswizEngine();

        TranswizEngine(const TranswizEngine&) = delete;
        TranswizEngine& operator=(const TranswizEngine&) = delete;

        /// <summary>
        /// Mount an NTUSER.DAT hive into HKEY_USERS\OW_TEMP_MOUNT
        /// </summary>
        std::expected<void, OwErrorCode> MountHive(const std::wstring& hivePath);

        /// <summary>
        /// Unmount the previously mounted hive
        /// </summary>
        std::expected<void, OwErrorCode> UnmountHive();

        /// <summary>
        /// Perform recursive SID replacement in all string and binary values
        /// </summary>
        std::expected<TranswizStats, OwErrorCode> ReplaceSidRecursive(
            const std::wstring& sourceSid,
            const std::wstring& targetSid,
            TranswizProgress progress = nullptr);

        /// <summary>
        /// Apply ownership and Full Control ACL for the target SID on the mounted hive root
        /// </summary>
        std::expected<void, OwErrorCode> ApplyHivePermissions(const std::wstring& targetSid);

        /// <summary>
        /// Full Transwiz-style migration: mount, replace SIDs, fix permissions, unmount
        /// </summary>
        std::expected<TranswizStats, OwErrorCode> MigrateHive(
            const std::wstring& hivePath,
            const std::wstring& sourceSid,
            const std::wstring& targetSid,
            TranswizProgress progress = nullptr);

        /// <summary>
        /// Check if a hive is currently mounted
        /// </summary>
        bool IsMounted() const { return m_mounted; }

    private:
        bool m_mounted = false;
        std::wstring m_hivePath;

        /// Enable SE_BACKUP_NAME and SE_RESTORE_NAME
        std::expected<void, OwErrorCode> EnsurePrivileges();

        /// Recursively enumerate keys and replace SID in values
        void ProcessKeyRecursive(
            HKEY hKey,
            const std::wstring& keyPath,
            const std::wstring& sourceSid,
            const std::wstring& targetSid,
            TranswizStats& stats,
            TranswizProgress& progress);

        /// Replace SID string occurrences in a REG_SZ / REG_EXPAND_SZ value
        bool ReplaceSidInStringValue(
            HKEY hKey,
            const std::wstring& valueName,
            DWORD valueType,
            const std::wstring& sourceSid,
            const std::wstring& targetSid);

        /// Scan and replace SID byte pattern in REG_BINARY values using std::span
        bool ReplaceSidInBinaryValue(
            HKEY hKey,
            const std::wstring& valueName,
            const std::wstring& sourceSid,
            const std::wstring& targetSid);
    };

    // =========================================================================
    // Part 2: Modern ProfSvc Registration
    // =========================================================================

    class ProfSvcManager {
    public:
        ProfSvcManager() = default;
        ~ProfSvcManager() = default;

        /// <summary>
        /// Verify/create ProfileList entry for the given SID
        /// </summary>
        std::expected<void, OwErrorCode> EnsureProfileListEntry(
            const std::wstring& sid,
            const std::wstring& profileImagePath);

        /// <summary>
        /// Read current ProfileList entry
        /// </summary>
        std::expected<ProfileListEntry, OwErrorCode> ReadProfileListEntry(
            const std::wstring& sid);

        /// <summary>
        /// Initialize RefCount and State to 0 for a clean first-login session
        /// </summary>
        std::expected<void, OwErrorCode> ResetSessionState(const std::wstring& sid);

        /// <summary>
        /// Verify KnownFolders (Desktop, Documents, AppData) point to the correct profile path
        /// </summary>
        std::expected<std::vector<KnownFolderCheck>, OwErrorCode> VerifyKnownFolders(
            const std::wstring& profilePath,
            const std::wstring& hivePath);

        /// <summary>
        /// Fix KnownFolder paths in the mounted hive to point to the new profile location
        /// </summary>
        std::expected<void, OwErrorCode> AlignKnownFolders(
            const std::wstring& oldProfilePath,
            const std::wstring& newProfilePath,
            const std::wstring& hivePath);

    private:
        static constexpr const wchar_t* PROFILE_LIST_KEY =
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList";

        static constexpr const wchar_t* SHELL_FOLDERS_KEY =
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\User Shell Folders";
    };

} // namespace MigrationTool

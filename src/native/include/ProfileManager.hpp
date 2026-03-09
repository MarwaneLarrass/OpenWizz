// ============================================================================
// ProfileManager.hpp - User Profile Migration Manager
// OpenWizz Profile Migration Tool
// Enhanced with security features
//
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

#pragma once

#include <string>
#include <vector>
#include <functional>
#include <windows.h>
#include "ErrorHandling.hpp"
#include "CoreApi.hpp"

namespace MigrationTool {

// Forward declarations
class VssHelper;
struct UserManifest;  // Forward declaration for helper methods
struct ExportOptions;
struct ImportOptions;

// =========================================================================
// Profile Info (enumeration result)
// =========================================================================

struct ProfileInfo {
    std::wstring username;
    std::wstring sid;
    std::wstring profilePath;         // e.g. C:\Users\Bob
    bool isLocal = true;              // local vs domain account
    bool isBuiltIn = false;           // SYSTEM, LocalService, NetworkService
    bool isActive = false;            // currently logged-on
    uint64_t profileSizeBytes = 0;    // 0 = not yet calculated
    std::wstring lastUseTime;         // ISO 8601 or empty
};

// =========================================================================
// Profile Exclusion Filter
// =========================================================================

class ProfileExclusionFilter {
public:
    void AddExcludedPath(const std::wstring& glob);
    void AddExcludedExtension(const std::wstring& ext);
    void SetMaxFileSize(uint64_t bytes);
    void SetExcludeJunctions(bool exclude);
    void SetExcludeTempFiles(bool exclude);
    void SetExcludeBrowserCache(bool exclude);

    /// <summary>
    /// Returns true if the given path should be excluded from export.
    /// </summary>
    bool ShouldExclude(const std::wstring& relativePath,
                       uint64_t fileSize,
                       DWORD attributes) const;

    /// <summary>
    /// Builds a filter from ExportOptions flags.
    /// </summary>
    static ProfileExclusionFilter FromExportOptions(const struct ExportOptions& opts);

private:
    std::vector<std::wstring> m_excludedPaths;
    std::vector<std::wstring> m_excludedExtensions;
    uint64_t m_maxFileSize = 0;  // 0 = no limit
    bool m_excludeJunctions = true;
    bool m_excludeTempFiles = true;
    bool m_excludeBrowserCache = true;

    static bool MatchGlob(const std::wstring& pattern, const std::wstring& path);
};

    // =========================================================================
    // Security Options (detailed settings)
    // =========================================================================

    struct MigrationSecurityOptions {
        // Encryption
        bool enableEncryption = false;
        bool generateRecoveryKey = false;
        std::wstring recoveryKeyPath;     // Where to save recovery key info

        // Integrity
        bool enableIntegrityManifest = true;
        bool verifyAfterWrite = true;
        bool useMerkleTree = true;

        // ACL/Permissions
        bool preserveSddl = true;          // Export SDDL during backup
        bool restoreSddl = true;           // Restore SDDL during import
        bool translateSids = true;         // Translate SIDs during import

        // VSS
        bool requireVss = true;            // Require VSS for export
        bool atomicRestore = true;         // Use atomic restoration

        // Privacy/Sanitization
        bool enableSanitization = false;
        bool excludeTempFiles = true;
        bool excludeBrowserCache = true;
        bool excludeCookies = false;       // Security risk if moved
        bool excludePasswords = false;     // Security risk if moved
        bool secureDeleteAfterTransfer = false;

        ~MigrationSecurityOptions() {
            if (!recoveryKeyPath.empty()) {
                SecureZeroMemory(recoveryKeyPath.data(), recoveryKeyPath.size() * sizeof(wchar_t));
            }
        }
        MigrationSecurityOptions() = default;
        MigrationSecurityOptions(const MigrationSecurityOptions&) = default;
        MigrationSecurityOptions& operator=(const MigrationSecurityOptions&) = default;
        MigrationSecurityOptions(MigrationSecurityOptions&&) = default;
        MigrationSecurityOptions& operator=(MigrationSecurityOptions&&) = default;
    };

    // =========================================================================
    // Export/Import Options
    // =========================================================================

    struct ExportOptions {
        // Basic folders
        bool includeDocuments = true;
        bool includeDesktop = true;
        bool includeDownloads = true;
        bool includePictures = true;
        bool includeVideos = true;
        bool includeMusic = true;

        // AppData
        bool includeAppData = true;  // Legacy
        bool includeAppDataRoaming = true;
        bool includeAppDataLocal = true;
        bool includeAppDataLocalLow = true;

        // Special folders
        bool includeContacts = true;
        bool includeSavedGames = true;
        bool includeLinks = true;
        bool includeSearches = true;
        bool includeOneDrive = true;
        bool includeSource = true;
        bool includeHiddenFolders = true;
        bool includeVendorFolders = true;

        // Registry
        bool includeRegistry = true;

        // Archive - ALWAYS outputs .wizz.zst (Zstandard compressed TAR)
        bool compressOutput = true;  // true = compress, false = store mode (no compression)
        bool useZstdCompression = true;  // DEPRECATED: Always true now, kept for compatibility
        std::wstring password = L"";

        // Advanced features (v2.3.0)
        bool useSmartFilter = false;
        bool includeSystemEssentials = false;
        bool includeProductKeys = true;
        bool includeDrivers = false;

        // Full copy mode (v3.1) - Disables all exclusions for 1:1 copy
        bool fullCopy = false;  // true = no exclusions (temp, cache, junctions copied)
        bool copyJunctions = false;  // true = copy junction point targets

        // Smart filter settings
        std::vector<std::wstring> excludedPaths;
        std::vector<std::wstring> excludedExtensions;
        uint64_t maxFileSizeBytes = 0;  // 0 = no limit

        // WiFi Export Options (v3.2)
        bool includeWiFiProfiles = true;             // Enable/disable WiFi export
        bool wifiIncludeClearPasswords = false;      // Export WiFi passwords in plain text

        // NEW: Security options (v3.0)
        MigrationSecurityOptions security;

        ~ExportOptions() {
            if (!password.empty()) {
                SecureZeroMemory(password.data(), password.size() * sizeof(wchar_t));
                password.clear();
            }
        }
        ExportOptions() = default;
        ExportOptions(const ExportOptions&) = default;
        ExportOptions& operator=(const ExportOptions&) = default;
        ExportOptions(ExportOptions&&) = default;
        ExportOptions& operator=(ExportOptions&&) = default;
    };

    struct ImportOptions {
        bool restoreDocuments = true;
        bool restoreDesktop = true;
        bool restoreDownloads = true;
        bool restoreAppData = true;
        bool restoreRegistry = false;
        bool overwriteExisting = true;
        std::wstring password = L"";           // Archive decryption password
        std::wstring accountPassword = L"";     // Windows account password to set

        // Advanced features (v2.3.0)
        bool repairAppX = true;  // Auto-repair Windows Store apps

        // Full import mode (v3.1) - Disables all exclusions for 1:1 copy
        bool fullImport = false;  // true = no exclusions, exact replica
        bool copyJunctions = false;  // true = copy junction point targets

        // NEW: Security options (v3.0)
        MigrationSecurityOptions security;
        std::wstring recoveryKey;         // Use recovery key instead of password
        bool useRecoveryKey = false;

        ~ImportOptions() {
            if (!password.empty()) {
                SecureZeroMemory(password.data(), password.size() * sizeof(wchar_t));
                password.clear();
            }
            if (!accountPassword.empty()) {
                SecureZeroMemory(accountPassword.data(), accountPassword.size() * sizeof(wchar_t));
                accountPassword.clear();
            }
            if (!recoveryKey.empty()) {
                SecureZeroMemory(recoveryKey.data(), recoveryKey.size() * sizeof(wchar_t));
                recoveryKey.clear();
            }
        }
        ImportOptions() = default;
        ImportOptions(const ImportOptions&) = default;
        ImportOptions& operator=(const ImportOptions&) = default;
        ImportOptions(ImportOptions&&) = default;
        ImportOptions& operator=(ImportOptions&&) = default;
    };

    // =========================================================================
    // Migration Result with Security Info
    // =========================================================================

    struct MigrationResult {
        bool success = false;
        std::wstring errorMessage;
        
        // Statistics
        uint64_t totalFiles = 0;
        uint64_t filesTransferred = 0;
        uint64_t totalBytes = 0;
        uint64_t bytesTransferred = 0;
        
        // Security results
        bool encrypted = false;
        bool integrityVerified = false;
        std::wstring recoveryKey;          // If generated
        std::wstring manifestPath;         // Path to integrity manifest
        std::wstring sddlManifestPath;     // Path to SDDL manifest
        
        // ACL results
        uint64_t aclsPreserved = 0;
        uint64_t aclsRestored = 0;
        uint64_t aclsFailed = 0;
    };

    // =========================================================================
    // User Deletion Options
    // =========================================================================

    struct UserDeletionOptions {
        bool forceLogoff = true;               // Force logoff if user is connected
        bool killProcesses = true;             // Kill user processes if logoff fails
        bool deleteSamAccount = true;          // Delete account from SAM database
        bool deleteRegistryProfile = true;     // Delete profile from registry
        bool deleteProfileFolder = true;       // Delete C:\Users\username and variations
        bool deleteRelatedFolders = true;      // Delete folders with username.SUFFIX
        bool secureErase = false;              // Use secure deletion (slower)
        bool createBackup = false;             // Create backup before deletion
        std::wstring backupPath;               // Backup destination if createBackup=true
        bool dryRun = false;                   // Simulate without actual deletion
    };

    // =========================================================================
    // User Trace Information (Radar Detection Results)
    // =========================================================================

    struct UserTraceInfo {
        std::wstring username;
        bool foundInSam = false;               // Found in SAM database
        bool foundInRegistry = false;          // Found in ProfileList registry
        std::vector<std::wstring> registrySids;// All SIDs found in registry for this user
        std::vector<std::wstring> diskFolders; // All folders found on disk (including .SUFFIX)
        bool isCurrentUser = false;            // Is the currently logged in user
        bool isSystemAccount = false;          // Is a protected system account
        bool isConnected = false;              // Has active session
        DWORD sessionId = 0;                   // Session ID if connected
        std::vector<DWORD> processIds;         // List of process IDs owned by user
        std::wstring primaryProfilePath;       // Main profile path (C:\Users\username)
    };

    // =========================================================================
    // User Deletion Result
    // =========================================================================

    struct UserDeletionResult {
        bool success = false;
        std::wstring errorMessage;
        
        // Detection phase
        UserTraceInfo tracesFound;
        
        // Deletion statistics
        bool samAccountDeleted = false;
        uint32_t registryKeysDeleted = 0;
        uint32_t foldersDeleted = 0;
        uint64_t bytesDeleted = 0;
        
        // Process cleanup
        bool userLoggedOff = false;
        uint32_t processesKilled = 0;
        
        // Safety checks
        bool safetyChecksPassed = false;
        std::vector<std::wstring> warnings;
        
        // Backup info
        bool backupCreated = false;
        std::wstring backupPath;
    };

    // =========================================================================
    // Profile Manager
    // Note: Uses ProgressCallback from CoreApi.hpp (status, percent)
    // =========================================================================

    class ProfileManager {
    public:
        ProfileManager();
        ~ProfileManager() = default;

        // =================================================================
        // Profile Enumeration
        // =================================================================

        /// <summary>
        /// Enumerates all user profiles registered on this machine.
        /// Reads HKLM\...\ProfileList and cross-references C:\Users.
        /// </summary>
        OwResultT<std::vector<ProfileInfo>> EnumerateProfiles() const;

        /// <summary>
        /// Exports a user profile to an archive
        /// </summary>
        /// <param name="username">Username to export</param>
        /// <param name="destinationPath">Destination folder or archive path</param>
        /// <param name="vss">VSS helper for locked file access (optional)</param>
        /// <param name="options">Export options</param>
        /// <param name="progress">Progress callback (optional)</param>
        /// <returns>Operation result</returns>
        OwResult ExportProfile(
            const std::wstring& username,
            const std::wstring& destinationPath,
            VssHelper* vss = nullptr,
            const ExportOptions& options = ExportOptions(),
            const ProgressCallback& progress = nullptr);

        /// <summary>
        /// Imports a user profile from an archive
        /// </summary>
        /// <param name="archivePath">Source archive path</param>
        /// <param name="targetUser">Target username</param>
        /// <param name="options">Import options</param>
        /// <param name="progress">Progress callback (optional)</param>
        /// <returns>Operation result</returns>
        OwResult ImportProfile(
            const std::wstring& archivePath,
            const std::wstring& targetUser,
            const ImportOptions& options = ImportOptions(),
            const ProgressCallback& progress = nullptr);

        /// <summary>
        /// Completely deletes a user account and all traces from the system
        /// CRITICAL: Uses multi-source detection (SAM + Registry + Disk) to find all traces
        /// including orphaned profiles and .SUFFIX folders
        /// </summary>
        /// <param name="username">Username to delete</param>
        /// <param name="options">Deletion options</param>
        /// <param name="progress">Progress callback (optional)</param>
        /// <returns>Deletion result with detailed statistics</returns>
        UserDeletionResult DeleteUserCompletely(
            const std::wstring& username,
            const UserDeletionOptions& options = UserDeletionOptions(),
            const ProgressCallback& progress = nullptr);

        /// <summary>
        /// Detects all traces of a user without deleting (dry run mode)
        /// Useful for preview before deletion
        /// </summary>
        /// <param name="username">Username to scan for</param>
        /// <returns>Trace information</returns>
        UserTraceInfo DetectUserTraces(const std::wstring& username);

        /// <summary>
        /// Sets global progress callback
        /// </summary>
        void SetProgressCallback(const ProgressCallback& callback);

        /// <summary>
        /// Get last migration result with detailed info
        /// </summary>
        const MigrationResult& GetLastResult() const { return m_lastResult; }

        /// <summary>
        /// Static helper: Get profile path for username (for modules)
        /// </summary>
        static std::wstring GetProfilePathStatic(const std::wstring& username);

    private:
        ProgressCallback m_progressCallback;
        MigrationResult m_lastResult;

        void ReportProgress(int percent, const std::wstring& status) const;

        OwResult ExportUserFiles(const std::wstring& profilePath, 
                                 const std::wstring& destPath,
                                 VssHelper* vss,
                                 const ExportOptions& options);

        OwResult ImportUserFiles(const std::wstring& sourcePath,
                                 const std::wstring& profilePath,
                                 const ImportOptions& options);

        std::wstring GetProfilePath(const std::wstring& username) const;
        
        // Export helpers (reduce cognitive complexity S3776)
        UserManifest CreateExportManifest(const std::wstring& username, 
                                         const ExportOptions& options) const;
        std::wstring CreateExportStagingDirectory(const std::wstring& username) const;
        bool ExportWiFiProfilesHelper(const std::wstring& stagingDir, 
                                     UserManifest& manifest,
                                     const ExportOptions& options) const;
        
        // Import helpers (reduce cognitive complexity S3776)
        UserManifest LoadImportManifest(const std::wstring& extractDir) const;
        bool RestoreUserFilesHelper(const std::wstring& extractDir,
                                   const std::wstring& profilePath,
                                   const ImportOptions& options,
                                   uint64_t& filesRestored,
                                   uint64_t& bytesRestored) const;
        
        // NEW: Security-related methods
        bool ExportSddlManifest(const std::wstring& profilePath, 
                                const std::wstring& manifestPath,
                                const std::wstring& username);
        bool RestoreSddlWithMapping(const std::wstring& profilePath,
                                    const std::wstring& manifestPath,
                                    const std::wstring& sourceUser,
                                    const std::wstring& targetUser);
        bool ApplySanitizationFilter(std::vector<std::wstring>& paths,
                                     const MigrationSecurityOptions& options);
    };

} // namespace MigrationTool

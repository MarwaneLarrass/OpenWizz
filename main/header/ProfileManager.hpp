// ============================================================================
// ProfileManager.hpp - User Profile Migration Manager
// OpenWizz Profile Migration Tool
// Enhanced with security features
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <functional>
#include "ErrorHandling.hpp"
#include "CoreApi.hpp"

namespace MigrationTool {

    // Forward declarations
    class VssHelper;
    struct UserManifest;  // Forward declaration for helper methods
    struct ExportOptions;
    struct ImportOptions;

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
        
        // Archive
        bool compressOutput = true;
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
        
        // NEW: Security options (v3.0)
        MigrationSecurityOptions security;
    };

    struct ImportOptions {
        bool restoreDocuments = true;
        bool restoreDesktop = true;
        bool restoreDownloads = true;
        bool restoreAppData = true;
        bool restoreRegistry = false;
        bool overwriteExisting = false;
        std::wstring password = L"";
        
        // Advanced features (v2.3.0)
        bool repairAppX = true;  // Auto-repair Windows Store apps
        
        // Full import mode (v3.1) - Disables all exclusions for 1:1 copy
        bool fullImport = false;  // true = no exclusions, exact replica
        bool copyJunctions = false;  // true = copy junction point targets
        
        // NEW: Security options (v3.0)
        MigrationSecurityOptions security;
        std::wstring recoveryKey;         // Use recovery key instead of password
        bool useRecoveryKey = false;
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
    // Profile Manager
    // Note: Uses ProgressCallback from CoreApi.hpp (status, percent)
    // =========================================================================

    class ProfileManager {
    public:
        ProfileManager();
        ~ProfileManager() = default;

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
                                     UserManifest& manifest) const;
        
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

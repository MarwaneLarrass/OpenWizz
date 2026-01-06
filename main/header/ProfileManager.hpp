// ============================================================================
// ProfileManager.hpp - User Profile Migration Manager
// OpenWizz Profile Migration Tool
// ============================================================================

#pragma once

#include <string>
#include <functional>
#include "ErrorHandling.hpp"
#include "CoreApi.hpp"

namespace MigrationTool {

    // Forward declarations
    class VssHelper;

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
        
        // NEW: Advanced features (v2.3.0)
        bool useSmartFilter = false;
        bool includeSystemEssentials = false;
        bool includeProductKeys = true;
        bool includeDrivers = false;
        
        // Smart filter settings
        std::vector<std::wstring> excludedPaths;
        std::vector<std::wstring> excludedExtensions;
        uint64_t maxFileSizeBytes = 0;  // 0 = no limit
    };

    struct ImportOptions {
        bool restoreDocuments = true;
        bool restoreDesktop = true;
        bool restoreDownloads = true;
        bool restoreAppData = true;
        bool restoreRegistry = false;
        bool overwriteExisting = false;
        std::wstring password = L"";
        
        // NEW: Advanced features (v2.3.0)
        bool repairAppX = true;  // Auto-repair Windows Store apps
    };

    // =========================================================================
    // Progress Callback
    // =========================================================================

    using ProgressCallback = std::function<void(int percent, const std::wstring& status)>;

    // =========================================================================
    // Profile Manager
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
            ProgressCallback progress = nullptr);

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
            ProgressCallback progress = nullptr);

        /// <summary>
        /// Sets global progress callback
        /// </summary>
        void SetProgressCallback(ProgressCallback callback);

    private:
        ProgressCallback m_progressCallback;

        void ReportProgress(int percent, const std::wstring& status);

        OwResult ExportUserFiles(const std::wstring& profilePath, 
                                 const std::wstring& destPath,
                                 VssHelper* vss,
                                 const ExportOptions& options);

        OwResult ImportUserFiles(const std::wstring& sourcePath,
                                 const std::wstring& profilePath,
                                 const ImportOptions& options);

        std::wstring GetProfilePath(const std::wstring& username);
    };

} // namespace MigrationTool

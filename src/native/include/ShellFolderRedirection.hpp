// ============================================================================
// ShellFolderRedirection.hpp
// Shell Folder Redirection for Profile Migration
//
// Purpose:
// - Redirect Windows shell folders to new profile location
// - Update special folder paths (Documents, Desktop, AppData, etc.)
// - Handle folder redirection policies
// - Support both legacy and modern folder locations
//
// Technical Details:
// - Updates Shell Folders and User Shell Folders registry keys
// - Handles environment variable expansion (%USERPROFILE%, etc.)
// - Preserves folder redirection to network paths
// - Supports both local and roaming AppData
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <map>
#include <functional>
#include <Windows.h>
#include <ShlObj.h>
#include <KnownFolders.h>

namespace MigrationTool {

    // =========================================================================
    // Shell Folder Types
    // =========================================================================

    /// <summary>
    /// Standard Windows shell folder types
    /// </summary>
    enum class ShellFolderType {
        Desktop,
        Documents,
        Downloads,
        Music,
        Pictures,
        Videos,
        AppDataLocal,
        AppDataRoaming,
        AppDataLocalLow,
        Templates,
        Favorites,
        Links,
        SavedGames,
        Searches,
        Contacts,
        StartMenu,
        Programs,
        Startup,
        SendTo,
        Recent,
        NetHood,
        PrintHood,
        Cookies,
        History,
        Cache,
        Fonts,
        Personal,  // My Documents alias
        MyMusic,
        MyPictures,
        MyVideo
    };

    /// <summary>
    /// Shell folder information
    /// </summary>
    struct ShellFolderInfo {
        ShellFolderType type = ShellFolderType::Desktop;
        std::wstring registryValueName;     // Value name in Shell Folders key
        std::wstring defaultPath;           // Default relative path from profile
        KNOWNFOLDERID knownFolderId{};      // GUID for modern APIs
        bool isRedirectable = false;        // Can be redirected via Group Policy
        bool requiresExpansion = false;     // Contains environment variables
    };

    /// <summary>
    /// Current state of a shell folder
    /// </summary>
    struct ShellFolderState {
        ShellFolderType type = ShellFolderType::Desktop;
        std::wstring currentPath;           // Current folder path
        std::wstring expandedPath;          // Path with env vars expanded
        bool isRedirected = false;          // Redirected to non-default location
        bool isNetworkPath = false;         // Redirected to network share
        bool exists = false;                // Physical folder exists
    };

    /// <summary>
    /// Redirection options
    /// </summary>
    struct ShellRedirectionOptions {
        std::wstring sourceProfilePath;     // Old profile path
        std::wstring targetProfilePath;     // New profile path
        std::wstring sourceUsername;        // Old username
        std::wstring targetUsername;        // New username
        bool preserveNetworkRedirections = true;   // Keep network folder redirections
        bool createMissingFolders = true;          // Create folders that don't exist
        bool updateEnvironmentVariables = true;    // Update USERPROFILE, etc.
        std::vector<ShellFolderType> foldersToRedirect;  // Specific folders (empty = all)
    };

    /// <summary>
    /// Result of shell folder redirection
    /// </summary>
    struct ShellRedirectionResult {
        bool success = false;
        int foldersProcessed = 0;
        int foldersRedirected = 0;
        int foldersFailed = 0;
        std::wstring errorMessage;
        std::map<ShellFolderType, std::wstring> newPaths;
        std::vector<std::wstring> errors;
    };

    /// <summary>
    /// Progress callback
    /// </summary>
    using ShellRedirectionProgress = std::function<void(
        int percentComplete,
        ShellFolderType currentFolder,
        const std::wstring& folderName
    )>;

    // =========================================================================
    // Shell Folder Database
    // =========================================================================

    /// <summary>
    /// Database of known shell folders and their properties
    /// </summary>
    class ShellFolderDatabase {
    public:
        /// <summary>
        /// Get information about a specific folder type
        /// </summary>
        static const ShellFolderInfo& GetFolderInfo(ShellFolderType type);

        /// <summary>
        /// Get all known folder types
        /// </summary>
        static std::vector<ShellFolderType> GetAllFolderTypes();

        /// <summary>
        /// Get folder type from registry value name
        /// </summary>
        static ShellFolderType GetFolderTypeByRegistryName(const std::wstring& name);

        /// <summary>
        /// Get folder type from known folder GUID
        /// </summary>
        static ShellFolderType GetFolderTypeByKnownFolderId(const KNOWNFOLDERID& id);

        /// <summary>
        /// Get display name for folder type
        /// </summary>
        static std::wstring GetFolderDisplayName(ShellFolderType type);

    private:
        static void InitializeDatabase();
        static std::map<ShellFolderType, ShellFolderInfo> s_database;
        static bool s_initialized;
    };

    // =========================================================================
    // Shell Folder Redirector
    // =========================================================================

    /// <summary>
    /// Main class for shell folder redirection
    /// </summary>
    class ShellFolderRedirector {
    public:
        ShellFolderRedirector();
        ~ShellFolderRedirector();

        // Non-copyable
        ShellFolderRedirector(const ShellFolderRedirector&) = delete;
        ShellFolderRedirector& operator=(const ShellFolderRedirector&) = delete;

        /// <summary>
        /// Initialize with redirection options
        /// </summary>
        bool Initialize(const ShellRedirectionOptions& options);

        /// <summary>
        /// Get current state of shell folders in a profile
        /// </summary>
        std::vector<ShellFolderState> GetFolderStates(const std::wstring& profilePath);

        /// <summary>
        /// Get current state from registry hive (offline)
        /// </summary>
        std::vector<ShellFolderState> GetFolderStatesFromHive(const std::wstring& hivePath);

        /// <summary>
        /// Redirect shell folders for migration
        /// </summary>
        ShellRedirectionResult RedirectFolders(ShellRedirectionProgress progress = nullptr);

        /// <summary>
        /// Redirect folders in an offline registry hive
        /// </summary>
        ShellRedirectionResult RedirectFoldersInHive(
            const std::wstring& hivePath,
            ShellRedirectionProgress progress = nullptr);

        /// <summary>
        /// Redirect a single folder
        /// </summary>
        bool RedirectSingleFolder(
            ShellFolderType type,
            const std::wstring& newPath);

        /// <summary>
        /// Create shell folders structure in new profile
        /// </summary>
        bool CreateFolderStructure(const std::wstring& profilePath);

        /// <summary>
        /// Cancel ongoing operation
        /// </summary>
        void Cancel() { m_cancelled = true; }
        bool IsCancelled() const { return m_cancelled; }

    private:
        ShellRedirectionOptions m_options;
        bool m_initialized = false;
        bool m_cancelled = false;

        // Internal methods
        std::wstring CalculateNewPath(
            ShellFolderType type,
            const std::wstring& currentPath);
        
        bool UpdateRegistryValue(
            HKEY hKey,
            const std::wstring& valueName,
            const std::wstring& newPath);
        
        bool IsNetworkPath(const std::wstring& path);
        std::wstring ExpandEnvironmentPath(const std::wstring& path);
        std::wstring CollapseEnvironmentPath(
            const std::wstring& path,
            const std::wstring& profilePath);
    };

    // =========================================================================
    // Environment Variable Manager
    // =========================================================================

    /// <summary>
    /// Manages user environment variables for profile migration
    /// </summary>
    class EnvironmentVariableManager {
    public:
        /// <summary>
        /// User environment variables relevant to profiles
        /// </summary>
        struct UserEnvironment {
            std::wstring userProfile;       // %USERPROFILE%
            std::wstring appData;           // %APPDATA%
            std::wstring localAppData;      // %LOCALAPPDATA%
            std::wstring temp;              // %TEMP%
            std::wstring tmp;               // %TMP%
            std::wstring homeDrive;         // %HOMEDRIVE%
            std::wstring homePath;          // %HOMEPATH%
            std::wstring userName;          // %USERNAME%
            std::wstring userDomain;        // %USERDOMAIN%
        };

        /// <summary>
        /// Read environment variables from a registry hive
        /// </summary>
        static UserEnvironment ReadFromHive(const std::wstring& hivePath);

        /// <summary>
        /// Write environment variables to a registry hive
        /// </summary>
        static bool WriteToHive(
            const std::wstring& hivePath,
            const UserEnvironment& env);

        /// <summary>
        /// Calculate new environment variables for migration
        /// </summary>
        static UserEnvironment CalculateMigratedEnvironment(
            const std::wstring& newProfilePath,
            const std::wstring& newUsername,
            const std::wstring& newDomain = L"");

        /// <summary>
        /// Update environment variables in registry
        /// </summary>
        static bool UpdateEnvironment(
            HKEY hKey,
            const UserEnvironment& oldEnv,
            const UserEnvironment& newEnv);
    };

    // =========================================================================
    // Profile Folder Migration Helper
    // =========================================================================

    /// <summary>
    /// High-level helper for complete folder migration
    /// </summary>
    class ProfileFolderMigration {
    public:
        struct MigrationOptions {
            std::wstring sourceProfilePath;
            std::wstring targetProfilePath;
            std::wstring sourceUsername;
            std::wstring targetUsername;
            std::wstring sourceDomain;
            std::wstring targetDomain;
            bool redirectShellFolders = true;
            bool updateEnvironment = true;
            bool createFolders = true;
            bool preserveNetworkRedirections = true;
        };

        struct MigrationResult {
            bool success = false;
            ShellRedirectionResult shellResult;
            bool environmentUpdated = false;
            std::wstring errorMessage;
        };

        /// <summary>
        /// Perform complete folder migration
        /// </summary>
        static MigrationResult MigrateFolders(
            const MigrationOptions& options,
            ShellRedirectionProgress progress = nullptr);

        /// <summary>
        /// Migrate folders in offline hive
        /// </summary>
        static MigrationResult MigrateFoldersOffline(
            const std::wstring& hivePath,
            const MigrationOptions& options,
            ShellRedirectionProgress progress = nullptr);
    };

} // namespace MigrationTool

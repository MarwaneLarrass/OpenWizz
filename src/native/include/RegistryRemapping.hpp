// ============================================================================
// RegistryRemapping.hpp
// Registry Hive Remapping for Profile Migration
//
// Purpose:
// - Load and modify offline NTUSER.DAT registry hives
// - Remap absolute paths to new profile location
// - Update user-specific registry keys and values
// - Handle domain/username changes in registry data
//
// Technical Details:
// - Uses RegLoadKey/RegUnLoadKey for offline hive access
// - Scans for hardcoded paths and username references
// - Preserves registry structure while updating values
// - Handles REG_SZ, REG_EXPAND_SZ, and REG_MULTI_SZ types
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <functional>
#include <map>
#include <set>
#include <regex>
#include <Windows.h>

namespace MigrationTool {

    // =========================================================================
    // Registry Remapping Structures
    // =========================================================================

    /// <summary>
    /// Path mapping for registry remapping
    /// </summary>
    struct PathMapping {
        std::wstring oldPath;       // Original path (e.g., C:\Users\olduser)
        std::wstring newPath;       // New path (e.g., C:\Users\newuser)
        bool caseInsensitive = true;       // Case-insensitive matching
    };

    /// <summary>
    /// Username mapping for registry remapping
    /// </summary>
    struct UsernameMapping {
        std::wstring oldUsername;   // Original username
        std::wstring newUsername;   // New username
        std::wstring oldDomain;     // Original domain
        std::wstring newDomain;     // New domain
        std::wstring oldSid;        // Original SID string
        std::wstring newSid;        // New SID string
    };

    /// <summary>
    /// Registry remapping options
    /// </summary>
    struct RegistryRemapOptions {
        std::vector<PathMapping> pathMappings;
        std::vector<UsernameMapping> usernameMappings;
        bool remapPaths = true;           // Remap absolute paths
        bool remapUsernames = true;       // Remap username references
        bool remapSids = true;            // Remap SID strings
        bool preserveTimestamps = false;  // Preserve last write times
        bool backupOriginal = true;       // Create backup before modifying
        std::set<std::wstring> excludeKeys;  // Keys to exclude from processing
    };

    /// <summary>
    /// Result of registry remapping
    /// </summary>
    struct RegistryRemapResult {
        bool success = false;
        uint64_t keysProcessed = 0;
        uint64_t valuesProcessed = 0;
        uint64_t valuesModified = 0;
        uint64_t errorCount = 0;
        std::wstring errorMessage;
        std::vector<std::wstring> modifiedPaths;
        std::vector<std::wstring> errors;
    };

    /// <summary>
    /// Progress callback for registry operations
    /// </summary>
    using RegistryRemapProgress = std::function<void(
        int percentComplete,
        uint64_t keysProcessed,
        const std::wstring& currentKey
    )>;

    // =========================================================================
    // Known Registry Paths for User Profiles
    // =========================================================================

    /// <summary>
    /// Common registry paths that contain user-specific data
    /// </summary>
    class UserRegistryPaths {
    public:
        // Paths that commonly contain absolute profile paths
        static const std::vector<std::wstring>& GetPathContainingKeys();
        
        // Paths that contain username references
        static const std::vector<std::wstring>& GetUsernameContainingKeys();
        
        // Paths to exclude from remapping (system paths)
        static const std::set<std::wstring>& GetExcludedKeys();
        
        // Environment variable keys that may need updating
        static const std::vector<std::wstring>& GetEnvironmentKeys();
    };

    // =========================================================================
    // Registry Remapping Engine
    // =========================================================================

    /// <summary>
    /// Main class for registry hive remapping
    /// </summary>
    class RegistryRemapper {
    public:
        RegistryRemapper();
        ~RegistryRemapper();

        // Non-copyable
        RegistryRemapper(const RegistryRemapper&) = delete;
        RegistryRemapper& operator=(const RegistryRemapper&) = delete;

        /// <summary>
        /// Initialize remapper with options
        /// </summary>
        bool Initialize(const RegistryRemapOptions& options);

        /// <summary>
        /// Remap an offline registry hive (NTUSER.DAT)
        /// </summary>
        /// <param name="hivePath">Path to the registry hive file</param>
        /// <param name="progress">Progress callback</param>
        /// <returns>Remapping result</returns>
        RegistryRemapResult RemapHive(
            const std::wstring& hivePath,
            const RegistryRemapProgress& progress = nullptr);

        /// <summary>
        /// Remap a loaded registry key recursively
        /// </summary>
        /// <param name="hKey">Handle to the registry key</param>
        /// <param name="progress">Progress callback</param>
        /// <returns>Remapping result</returns>
        RegistryRemapResult RemapKey(
            HKEY hKey,
            const RegistryRemapProgress& progress = nullptr);

        /// <summary>
        /// Preview changes without applying them
        /// </summary>
        RegistryRemapResult PreviewChanges(
            const std::wstring& hivePath,
            const RegistryRemapProgress& progress = nullptr);

        /// <summary>
        /// Cancel ongoing operation
        /// </summary>
        void Cancel() { m_cancelled = true; }
        bool IsCancelled() const { return m_cancelled; }

        /// <summary>
        /// Get statistics from last operation
        /// </summary>
        const RegistryRemapResult& GetLastResult() const { return m_lastResult; }

    private:
        RegistryRemapOptions m_options;
        RegistryRemapResult m_lastResult;
        bool m_initialized = false;
        bool m_cancelled = false;
        bool m_previewMode = false;

        // Internal methods
        void ProcessKeyRecursive(
            HKEY hKey,
            const std::wstring& keyPath,
            RegistryRemapResult& result,
            const RegistryRemapProgress& progress);
        
        bool ProcessValue(
            HKEY hKey,
            const std::wstring& valueName,
            DWORD valueType,
            const std::vector<BYTE>& data,
            std::vector<BYTE>& newData);
        
        std::wstring RemapString(const std::wstring& input) const;
        std::wstring RemapPath(const std::wstring& path) const;
        std::wstring RemapUsername(const std::wstring& text) const;
        bool ContainsMappableContent(const std::wstring& text) const;

        bool BackupHive(const std::wstring& hivePath) const;
        bool EnablePrivileges();
    };

    // =========================================================================
    // Registry Hive Loader
    // =========================================================================

    /// <summary>
    /// RAII wrapper for loading/unloading registry hives
    /// </summary>
    class RegistryHiveLoader {
    public:
        RegistryHiveLoader();
        ~RegistryHiveLoader();

        // Non-copyable, movable
        RegistryHiveLoader(const RegistryHiveLoader&) = delete;
        RegistryHiveLoader& operator=(const RegistryHiveLoader&) = delete;
        RegistryHiveLoader(RegistryHiveLoader&& other) noexcept;
        RegistryHiveLoader& operator=(RegistryHiveLoader&& other) noexcept;

        /// <summary>
        /// Load a registry hive from file
        /// </summary>
        /// <param name="hivePath">Path to the hive file</param>
        /// <param name="baseKey">Base key to load under (HKEY_USERS or HKEY_LOCAL_MACHINE)</param>
        /// <returns>True on success</returns>
        bool Load(const std::wstring& hivePath, HKEY baseKey = HKEY_USERS);

        /// <summary>
        /// Unload the currently loaded hive
        /// </summary>
        bool Unload();

        /// <summary>
        /// Get the loaded hive's key handle
        /// </summary>
        HKEY GetKey() const { return m_hKey; }

        /// <summary>
        /// Get the key name under which the hive is loaded
        /// </summary>
        const std::wstring& GetKeyName() const { return m_keyName; }

        /// <summary>
        /// Check if a hive is currently loaded
        /// </summary>
        bool IsLoaded() const { return m_loaded; }

        /// <summary>
        /// Get last error message
        /// </summary>
        const std::wstring& GetError() const { return m_error; }

    private:
        HKEY m_baseKey = nullptr;
        HKEY m_hKey = nullptr;
        std::wstring m_keyName;
        std::wstring m_error;
        bool m_loaded = false;

        bool EnableBackupPrivilege() const;
        std::wstring GenerateUniqueName();
    };

    // =========================================================================
    // Registry Value Analyzer
    // =========================================================================

    /// <summary>
    /// Analyzes registry values for path and username references
    /// </summary>
    class RegistryValueAnalyzer {
    public:
        struct AnalysisResult {
            bool containsPath = false;
            bool containsUsername = false;
            bool containsSid = false;
            std::vector<std::wstring> foundPaths;
            std::vector<std::wstring> foundUsernames;
            std::vector<std::wstring> foundSids;
        };

        /// <summary>
        /// Analyze a string value for remappable content
        /// </summary>
        static AnalysisResult AnalyzeString(
            const std::wstring& value,
            const std::wstring& oldUsername,
            const std::wstring& oldPath);

        /// <summary>
        /// Analyze binary data for embedded strings
        /// </summary>
        static AnalysisResult AnalyzeBinary(
            const std::vector<BYTE>& data,
            const std::wstring& oldUsername,
            const std::wstring& oldPath);

        /// <summary>
        /// Check if a path looks like a user profile path
        /// </summary>
        static bool IsProfilePath(const std::wstring& path);

        /// <summary>
        /// Extract paths from a string
        /// </summary>
        static std::vector<std::wstring> ExtractPaths(const std::wstring& text);
    };

    // =========================================================================
    // Profile Registry Migration Helper
    // =========================================================================

    /// <summary>
    /// High-level helper for complete registry migration
    /// </summary>
    class ProfileRegistryMigration {
    public:
        struct MigrationOptions {
            std::wstring sourceUsername;
            std::wstring targetUsername;
            std::wstring sourceProfilePath;
            std::wstring targetProfilePath;
            std::wstring sourceDomain;
            std::wstring targetDomain;
            std::wstring sourceSid;
            std::wstring targetSid;
            bool backupOriginal = true;
        };

        /// <summary>
        /// Migrate registry hive for profile
        /// </summary>
        static RegistryRemapResult MigrateRegistry(
            const MigrationOptions& options,
            const RegistryRemapProgress& progress = nullptr);

        /// <summary>
        /// Create path mappings from migration options
        /// </summary>
        static std::vector<PathMapping> CreatePathMappings(
            const MigrationOptions& options);

        /// <summary>
        /// Create username mappings from migration options
        /// </summary>
        static std::vector<UsernameMapping> CreateUsernameMappings(
            const MigrationOptions& options);
    };

} // namespace MigrationTool

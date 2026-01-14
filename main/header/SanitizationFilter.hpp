// ============================================================================
// SanitizationFilter.hpp
// Privacy Sanitization and Junk Filter Module for OpenWizz
//
// Purpose:
// - Filter out junk/cache data during export
// - Exclude sensitive data (cookies, passwords, tracking)
// - Secure delete functionality
// - Customizable exclusion rules
//
// Privacy Features:
// - Browser cache/cookie exclusion
// - Temp folder exclusion
// - Tracking data removal
// - Secure file deletion (overwrite)
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <set>
#include <functional>
#include <cstdint>
#include <regex>
#include <map>
#include <windows.h>

// Undefine Windows macros that conflict with our method names
#ifdef DeleteFile
#undef DeleteFile
#endif

namespace MigrationTool {
namespace Privacy {

    // =========================================================================
    // Filter Categories
    // =========================================================================

    enum class FilterCategory {
        None = 0,
        TempFiles = 1 << 0,           // Temporary files and folders
        BrowserCache = 1 << 1,        // Browser cache
        BrowserCookies = 1 << 2,      // Browser cookies (security risk)
        BrowserPasswords = 1 << 3,    // Saved passwords (security risk)
        BrowserHistory = 1 << 4,      // Browsing history
        SystemCache = 1 << 5,         // Windows system cache
        ThumbnailCache = 1 << 6,      // Windows thumbnail cache
        LogFiles = 1 << 7,            // Log files
        CrashDumps = 1 << 8,          // Crash dump files
        UpdateCache = 1 << 9,         // Windows Update cache
        PackageCache = 1 << 10,       // NuGet/npm/pip cache
        
        // Composite categories
        AllTemp = TempFiles | SystemCache | ThumbnailCache | CrashDumps,
        AllBrowser = BrowserCache | BrowserCookies | BrowserPasswords | BrowserHistory,
        SecurityRisks = BrowserCookies | BrowserPasswords,
        RecommendedExclusions = AllTemp | BrowserCache | LogFiles | UpdateCache
    };

    inline FilterCategory operator|(FilterCategory a, FilterCategory b) {
        return static_cast<FilterCategory>(static_cast<int>(a) | static_cast<int>(b));
    }

    inline FilterCategory operator&(FilterCategory a, FilterCategory b) {
        return static_cast<FilterCategory>(static_cast<int>(a) & static_cast<int>(b));
    }

    // =========================================================================
    // Filter Rule
    // =========================================================================

    enum class RuleType {
        PathContains,        // Path contains substring
        PathEndsWith,        // Path ends with string
        PathStartsWith,      // Path starts with string
        PathRegex,           // Path matches regex
        ExtensionEquals,     // File extension equals
        FileNameEquals,      // File name equals
        DirectoryNameEquals, // Directory name equals
        FileSizeGreater,     // File size > N bytes
        FileSizeLess,        // File size < N bytes
        Custom               // Custom callback
    };

    struct FilterRule {
        RuleType type;
        std::wstring pattern;
        uint64_t sizeThreshold = 0;
        FilterCategory category = FilterCategory::None;
        bool exclude = true;  // true = exclude, false = include
        std::wstring description;
    };

    // =========================================================================
    // Secure Delete Options
    // =========================================================================

    enum class SecureDeleteMethod {
        Simple,              // Single pass with zeros
        DoD3Pass,            // DoD 5220.22-M (3 passes)
        DoD7Pass,            // DoD 5220.22-M ECE (7 passes)
        Gutmann35Pass,       // Gutmann method (35 passes)
        Random1Pass,         // Single pass with random data
        Random3Pass          // Three passes with random data
    };

    struct SecureDeleteOptions {
        SecureDeleteMethod method = SecureDeleteMethod::Random3Pass;
        bool deleteEmptyDirectories = true;
        bool verifyDeletion = true;
    };

    struct SecureDeleteResult {
        bool success = false;
        uint64_t filesDeleted = 0;
        uint64_t bytesOverwritten = 0;
        uint64_t directoriesDeleted = 0;
        std::wstring errorMessage;
        std::vector<std::wstring> failedPaths;
    };

    // =========================================================================
    // Filter Statistics
    // =========================================================================

    struct FilterStatistics {
        uint64_t totalFiles = 0;
        uint64_t filteredFiles = 0;
        uint64_t totalBytes = 0;
        uint64_t filteredBytes = 0;
        uint64_t tempFilesFiltered = 0;
        uint64_t cacheFilesFiltered = 0;
        uint64_t securityRiskFilesFiltered = 0;
        std::map<FilterCategory, uint64_t> byCategory;
    };

    /// <summary>
    /// Progress callback for filtering operations
    /// </summary>
    using FilterProgress = std::function<void(
        int percentComplete,
        const std::wstring& currentPath,
        uint64_t bytesProcessed
    )>;

    // =========================================================================
    // SanitizationFilter Class
    // =========================================================================

    /// <summary>
    /// Main class for content sanitization and filtering
    /// </summary>
    class SanitizationFilter {
    public:
        SanitizationFilter();
        ~SanitizationFilter();

        /// <summary>
        /// Enable built-in filter categories
        /// </summary>
        void EnableCategories(FilterCategory categories);

        /// <summary>
        /// Disable filter categories
        /// </summary>
        void DisableCategories(FilterCategory categories);

        /// <summary>
        /// Add custom filter rule
        /// </summary>
        void AddRule(const FilterRule& rule);

        /// <summary>
        /// Add path to exclude
        /// </summary>
        void ExcludePath(const std::wstring& path);

        /// <summary>
        /// Add extension to exclude
        /// </summary>
        void ExcludeExtension(const std::wstring& extension);

        /// <summary>
        /// Add directory name to exclude
        /// </summary>
        void ExcludeDirectory(const std::wstring& dirName);

        /// <summary>
        /// Clear all rules
        /// </summary>
        void ClearRules();

        /// <summary>
        /// Load default rules for common exclusions
        /// </summary>
        void LoadDefaultRules();

        /// <summary>
        /// Check if a path should be excluded
        /// </summary>
        /// <param name="path">Path to check</param>
        /// <param name="isDirectory">Is the path a directory</param>
        /// <param name="fileSize">File size (0 for directories)</param>
        /// <returns>true if path should be excluded</returns>
        bool ShouldExclude(
            const std::wstring& path, 
            bool isDirectory = false,
            uint64_t fileSize = 0) const;

        /// <summary>
        /// Get the reason for exclusion
        /// </summary>
        std::wstring GetExclusionReason(const std::wstring& path) const;

        /// <summary>
        /// Get list of files to exclude from a directory
        /// </summary>
        std::vector<std::wstring> GetExcludedFiles(
            const std::wstring& rootPath,
            FilterProgress progress = nullptr);

        /// <summary>
        /// Get filter statistics
        /// </summary>
        const FilterStatistics& GetStatistics() const { return m_stats; }

        /// <summary>
        /// Reset statistics
        /// </summary>
        void ResetStatistics() { m_stats = FilterStatistics(); }

        /// <summary>
        /// Get all rules
        /// </summary>
        const std::vector<FilterRule>& GetRules() const { return m_rules; }

        /// <summary>
        /// Get enabled categories
        /// </summary>
        FilterCategory GetEnabledCategories() const { return m_enabledCategories; }

    private:
        std::vector<FilterRule> m_rules;
        FilterCategory m_enabledCategories = FilterCategory::None;
        FilterStatistics m_stats;
        
        std::set<std::wstring> m_excludedPaths;
        std::set<std::wstring> m_excludedExtensions;
        std::set<std::wstring> m_excludedDirectories;

        void AddBuiltInRulesForCategory(FilterCategory category);
        bool MatchesRule(const FilterRule& rule, const std::wstring& path, 
                        bool isDirectory, uint64_t fileSize) const;
    };

    // =========================================================================
    // SecureDeleter Class
    // =========================================================================

    /// <summary>
    /// Secure file deletion with overwrite
    /// </summary>
    class SecureDeleter {
    public:
        SecureDeleter();
        explicit SecureDeleter(const SecureDeleteOptions& options);
        ~SecureDeleter();

        /// <summary>
        /// Securely delete a file (overwrite then delete)
        /// </summary>
        bool DeleteFile(const std::wstring& filePath);

        /// <summary>
        /// Securely delete a directory and all contents
        /// </summary>
        SecureDeleteResult DeleteDirectory(
            const std::wstring& directoryPath,
            FilterProgress progress = nullptr);

        /// <summary>
        /// Securely delete an archive after successful transfer
        /// </summary>
        bool DeleteArchive(const std::wstring& archivePath);

        /// <summary>
        /// Get options
        /// </summary>
        const SecureDeleteOptions& GetOptions() const { return m_options; }

        /// <summary>
        /// Set options
        /// </summary>
        void SetOptions(const SecureDeleteOptions& options) { m_options = options; }

        /// <summary>
        /// Cancel ongoing operation
        /// </summary>
        void Cancel() { m_cancelled = true; }

    private:
        SecureDeleteOptions m_options;
        bool m_cancelled = false;

        bool OverwriteFile(const std::wstring& path);
        void OverwritePass(HANDLE hFile, uint64_t fileSize, uint8_t pattern);
        void OverwritePassRandom(HANDLE hFile, uint64_t fileSize);
        int GetPassCount() const;
    };

    // =========================================================================
    // Browser Data Paths
    // =========================================================================

    /// <summary>
    /// Known browser data paths
    /// </summary>
    class BrowserPaths {
    public:
        struct BrowserInfo {
            std::wstring name;
            std::wstring cachePath;
            std::wstring cookiesPath;
            std::wstring historyPath;
            std::wstring passwordsPath;
            std::wstring sessionPath;
        };

        /// <summary>
        /// Get paths for all detected browsers
        /// </summary>
        static std::vector<BrowserInfo> GetInstalledBrowsers(const std::wstring& profilePath);

        /// <summary>
        /// Get Chrome-based browser paths
        /// </summary>
        static BrowserInfo GetChromePaths(const std::wstring& profilePath);

        /// <summary>
        /// Get Firefox paths
        /// </summary>
        static BrowserInfo GetFirefoxPaths(const std::wstring& profilePath);

        /// <summary>
        /// Get Edge paths
        /// </summary>
        static BrowserInfo GetEdgePaths(const std::wstring& profilePath);

        /// <summary>
        /// Get all cache directories across browsers
        /// </summary>
        static std::vector<std::wstring> GetAllCachePaths(const std::wstring& profilePath);

        /// <summary>
        /// Get all cookie paths across browsers
        /// </summary>
        static std::vector<std::wstring> GetAllCookiePaths(const std::wstring& profilePath);
    };

    // =========================================================================
    // Convenience Functions
    // =========================================================================

    /// <summary>
    /// Quick filter with recommended exclusions
    /// </summary>
    std::vector<std::wstring> QuickFilterProfile(
        const std::wstring& profilePath,
        FilterCategory categories = FilterCategory::RecommendedExclusions);

    /// <summary>
    /// Calculate space savings from filtering
    /// </summary>
    uint64_t CalculateFilterSavings(
        const std::wstring& profilePath,
        FilterCategory categories);

    /// <summary>
    /// Get human-readable size string
    /// </summary>
    std::wstring FormatSize(uint64_t bytes);

} // namespace Privacy
} // namespace MigrationTool

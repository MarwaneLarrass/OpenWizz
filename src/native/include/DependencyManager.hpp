// ============================================================================
// DependencyManager.hpp
// Automatic dependency installation and update system for OpenWizz
// 
// Responsibilities:
// - Check for required dependencies (7-Zip, tar, etc.)
// - Install missing dependencies via winget/chocolatey
// - Update existing dependencies to latest versions
// - User notification about internet requirements
// - Silent/interactive installation modes
//
// Copyright (c) 2025 - OpenWizz
// ============================================================================

#pragma once

#include "Common.hpp"
#include "ErrorHandling.hpp"
#include <string>
#include <vector>
#include <functional>

namespace MigrationTool {

    // =========================================================================
    // Dependency Information
    // =========================================================================

    enum class DependencyStatus {
        NotInstalled,       // Not found on system
        Installed,          // Found, version unknown
        UpToDate,          // Latest version installed
        UpdateAvailable,   // Newer version available
        CheckFailed        // Could not determine status
    };

    enum class PackageManager {
        Winget,            // Windows Package Manager (Windows 10 1809+)
        Chocolatey,        // Chocolatey package manager
        DirectDownload,    // Direct download and install
        None               // No package manager available
    };

    struct DependencyInfo {
        std::wstring name;              // Display name (e.g., "7-Zip")
        std::wstring executable;        // Executable name (e.g., "7z.exe")
        std::wstring wingetId;          // Winget package ID
        std::wstring chocoId;           // Chocolatey package ID
        std::wstring downloadUrl;       // Direct download URL (fallback)
        std::wstring installerArgs;     // Silent install arguments
        std::wstring version;           // Installed version (if detected)
        DependencyStatus status = DependencyStatus::NotInstalled;        // Current status
        bool required = false;          // Is this dependency required?
        bool internetRequired = false;  // Does installation require internet?
    };

    struct DependencyCheckResult {
        bool success = false;
        std::vector<DependencyInfo> dependencies;
        PackageManager availableManager = PackageManager::None;
        std::wstring message;
        bool internetAvailable = false;
    };

    struct DependencyInstallResult {
        bool success = false;
        int installed = 0;
        int updated = 0;
        int failed = 0;
        std::vector<std::wstring> errors;
        std::wstring message;
    };

    // =========================================================================
    // Progress Callback
    // =========================================================================

    using DependencyProgressCallback = std::function<void(
        const std::wstring& operation,  // Current operation
        int current,                     // Current item
        int total,                       // Total items
        int progressPercent              // Progress percentage
    )>;

    // =========================================================================
    // Dependency Manager Class
    // =========================================================================

    class DependencyManager {
    public:
        DependencyManager();
        ~DependencyManager();

        /// <summary>
        /// Check all required dependencies and their status
        /// </summary>
        DependencyCheckResult CheckDependencies();

        /// <summary>
        /// Install all missing dependencies
        /// </summary>
        /// <param name="interactive">Show user prompts and confirmations</param>
        /// <param name="updateExisting">Also update already installed packages</param>
        DependencyInstallResult InstallDependencies(
            bool interactive = true,
            bool updateExisting = false);

        /// <summary>
        /// Install or update a specific dependency
        /// </summary>
        OwResult InstallDependency(
            const std::wstring& dependencyName,
            bool forceUpdate = false);

        /// <summary>
        /// Check if internet connection is available
        /// </summary>
        bool IsInternetAvailable();

        /// <summary>
        /// Get the best available package manager
        /// </summary>
        PackageManager GetAvailablePackageManager();

        /// <summary>
        /// Set progress callback for installation operations
        /// </summary>
        void SetProgressCallback(DependencyProgressCallback callback);

        /// <summary>
        /// Get list of all known dependencies
        /// </summary>
        std::vector<DependencyInfo> GetKnownDependencies() const;

    private:
        // Progress callback
        DependencyProgressCallback m_progressCallback;

        // Package manager detection
        bool IsWingetAvailable();
        bool IsChocolateyAvailable();

        // Dependency checks
        DependencyInfo CheckSevenZip();
        DependencyInfo CheckTar();
        
        // Installation methods
        OwResult InstallViaWinget(const DependencyInfo& dep, bool update);
        OwResult InstallViaChocolatey(const DependencyInfo& dep, bool update);
        OwResult InstallViaDirect(const DependencyInfo& dep);

        // Version detection
        std::wstring GetInstalledVersion(const std::wstring& executable);
        std::wstring Get7ZipVersion();
        std::wstring GetTarVersion();

        // Path utilities
        bool IsExecutableInPath(const std::wstring& executable);
        std::wstring FindExecutablePath(const std::wstring& executable);

        // User interaction
        bool PromptUserForInstallation(
            const std::vector<DependencyInfo>& deps,
            bool updateMode);

        // Progress reporting
        void ReportProgress(
            const std::wstring& operation,
            int current,
            int total,
            int percent);

        // Execute command with output capture
        OwResult ExecuteCommand(
            const std::wstring& command,
            std::wstring& output,
            DWORD timeoutMs = 300000);
    };

    // =========================================================================
    // Helper Functions
    // =========================================================================

    /// <summary>
    /// Perform first-launch dependency check and installation
    /// Shows user-friendly UI with internet warning
    /// </summary>
    DependencyInstallResult PerformFirstLaunchSetup(bool silent = false);

    /// <summary>
    /// Quick check if all required dependencies are satisfied
    /// </summary>
    bool AreAllDependenciesSatisfied();

    /// <summary>
    /// Get user-friendly status message for dependency
    /// </summary>
    std::wstring GetDependencyStatusMessage(const DependencyInfo& dep);

} // namespace MigrationTool

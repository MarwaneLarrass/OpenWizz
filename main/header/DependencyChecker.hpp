// ============================================================================
// DependencyChecker.hpp
// Runtime dependency detection and management
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <map>

namespace MigrationTool {

    enum class DependencyStatus {
        Available,      // Dependency is installed and working
        Missing,        // Dependency is not installed
        Outdated,       // Dependency version is too old
        InstallPending  // Installation in progress
    };

    enum class DependencyType {
        Required,       // Critical - app won't work without it
        Optional,       // Nice to have - features will be disabled
        Recommended     // Should have - warnings shown but app works
    };

    struct DependencyInfo {
        std::wstring name;
        std::wstring description;
        std::wstring version;
        DependencyStatus status;
        DependencyType type;
        std::wstring installInstructions;
        bool canAutoInstall;
        std::wstring featureAffected;  // What feature needs this dependency
    };

    class DependencyChecker {
    public:
        /// <summary>
        /// Check all dependencies at application startup
        /// </summary>
        static std::vector<DependencyInfo> CheckAllDependencies();

        /// <summary>
        /// Check if zstd compression library is available
        /// </summary>
        static DependencyInfo CheckZstdLibrary();

        /// <summary>
        /// Check if Visual C++ Runtime is installed
        /// </summary>
        static DependencyInfo CheckVCRuntime();

        /// <summary>
        /// Check if .NET Runtime is installed (for UI)
        /// </summary>
        static DependencyInfo CheckDotNetRuntime();

        /// <summary>
        /// Check if admin privileges are available
        /// </summary>
        static DependencyInfo CheckAdminRights();

        /// <summary>
        /// Get missing or problematic dependencies
        /// </summary>
        static std::vector<DependencyInfo> GetMissingDependencies();

        /// <summary>
        /// Get optional dependencies that are missing
        /// </summary>
        static std::vector<DependencyInfo> GetOptionalDependencies();

        /// <summary>
        /// Check if a specific feature is available based on dependencies
        /// </summary>
        static bool IsFeatureAvailable(const std::wstring& featureName);

    private:
        static std::map<std::wstring, DependencyInfo> s_dependencyCache;
        static bool s_initialized;

        static void InitializeCache();
        static DependencyStatus CheckLibraryFile(const std::wstring& libraryPath);
        static std::wstring GetExpectedLibraryPath(const std::wstring& libraryName);
    };

} // namespace MigrationTool

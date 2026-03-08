// ============================================================================
// RegistryEngine.hpp
// Windows registry path correction engine
//
// Responsibilities:
// - Load NTUSER.DAT hives
// - Recursive user path correction
// - Dry-run mode support
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include <string>
#include <Windows.h>

namespace MigrationTool {

    // =========================================================================
    // Structures
    // =========================================================================

    /// <summary>
    /// Statistics for the fixup operation
    /// </summary>
    struct RegistryFixupStats {
        uint64_t keysVisited = 0;      // Number of keys visited
        uint64_t valuesScanned = 0;    // Number of values scanned
        uint64_t valuesModified = 0;   // Number of values modified
        uint64_t errors = 0;           // Number of errors encountered
    };

    // =========================================================================
    // RegistryEngine Class
    // =========================================================================

    /// <summary>
    /// Windows registry path correction engine
    /// </summary>
    class RegistryEngine {
    public:
        RegistryEngine();
        ~RegistryEngine();

        // Non-copyable
        RegistryEngine(const RegistryEngine&) = delete;
        RegistryEngine& operator=(const RegistryEngine&) = delete;

        /// <summary>
        /// Enable simulation mode (dry-run)
        /// </summary>
        /// <param name="enabled">true to enable, false to disable</param>
        void SetDryRun(bool enabled);

        /// <summary>
        /// Execute user path correction in NTUSER.DAT
        /// </summary>
        /// <param name="profileDir">User profile folder (containing NTUSER.DAT)</param>
        /// <param name="oldUsername">Old username</param>
        /// <param name="newUsername">New username</param>
        /// <returns>true if successful, false on error</returns>
        bool PerformFixup(
            const std::wstring& profileDir,
            const std::wstring& oldUsername,
            const std::wstring& newUsername);

        /// <summary>
        /// Returns statistics from the last operation
        /// </summary>
        /// <returns>Statistics structure</returns>
        const RegistryFixupStats& GetStats() const { return m_stats; }

    private:
        bool m_dryRun = false;
        std::wstring m_tempMountName;
        RegistryFixupStats m_stats;

        // Private helpers
        void EnablePrivileges() const;
        std::wstring BuildProfilePath(const std::wstring& username) const;
        std::wstring ToLower(const std::wstring& str) const;
        std::wstring ReplaceAll(std::wstring str, const std::wstring& from, const std::wstring& to) const;
        void FixRegistryPathsRecursive(HKEY hKey, const std::wstring& oldPath, const std::wstring& newPath);

        // Logging
        static void LogInfo(const std::wstring& msg);
        static void LogVerbose(const std::wstring& msg);
        static void LogError(const std::wstring& msg);
    };

} // namespace MigrationTool

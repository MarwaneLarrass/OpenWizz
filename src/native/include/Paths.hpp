// ============================================================================
// Paths.hpp (OPTIMIZED)
// Project path management - Removed unnecessary wrappers
//
// Changes:
// - Removed Exists(), IsDirectory(), IsFile() (use std::filesystem directly)
// - Removed Normalize() (use fs::path().make_preferred())
// - Removed StripQuotes(), GetCurrentDirectoryW(), UserHivePath(), IsValidPathString()
// - Kept business path construction APIs
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include <string>

namespace MigrationTool {
    namespace OwPath {

        // Constants
        constexpr size_t MAX_PATH_LEN = 32767; // Long Path Support

        // =========================================================
        // Normalization & Transformation
        // =========================================================

        /// <summary>
        /// Add the \\?\ prefix if necessary for long paths
        /// Alternative: use OwCommon::EnsureLongPath()
        /// </summary>
        std::wstring ToLongPath(const std::wstring& path);

        /// <summary>
        /// Ensure the path ends with a backslash (except for C:\)
        /// </summary>
        std::wstring EnsureTrailingBackslash(const std::wstring& path);

        /// <summary>
        /// Remove trailing backslash (except for C:\)
        /// </summary>
        std::wstring RemoveTrailingBackslash(const std::wstring& path);

        // =========================================================
        // Business Path Construction (Factory)
        // =========================================================

        /// <summary>
        /// Build the user profile root path
        /// </summary>
        std::wstring UserProfileRoot(const std::wstring& username, const std::wstring& drive = L"C:");

        /// <summary>
        /// Generate a dated backup folder: D:\Backup\Bob_2025-12-30_140000
        /// </summary>
        std::wstring UserBackupRoot(const std::wstring& backupRoot, const std::wstring& username);

        /// <summary>
        /// Specific backup subfolders
        /// </summary>
        std::wstring WifiConfigFolder(const std::wstring& backupRoot);
        std::wstring FilesFolder(const std::wstring& backupRoot);
        std::wstring RegistryFolder(const std::wstring& backupRoot);
        std::wstring MetadataFilePath(const std::wstring& backupRoot);

        // =========================================================
        // System Paths
        // =========================================================

        std::wstring GetTempDirectory();
        std::wstring GetProgramDataDirectory();

    } // namespace OwPath
} // namespace MigrationTool
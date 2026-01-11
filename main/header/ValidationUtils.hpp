// ============================================================================
// ValidationUtils.hpp
// Utilities for input validation and path sanitization
//
// Role:
// - Windows path validation
// - Access permission verification
// - Filename sanitization
// - User profile validation
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <optional>

namespace MigrationTool {
    namespace ValidationUtils {

        // =========================================================================
        // Path Validation
        // =========================================================================

        /// <summary>
        /// Check if a path is valid according to Windows rules
        /// </summary>
        bool IsValidPath(const std::wstring& path);

        /// <summary>
        /// Check if a path is accessible (read/write)
        /// </summary>
        bool IsPathAccessible(const std::wstring& path, bool requireWrite = false);

        /// <summary>
        /// Check if a path is an existing directory
        /// </summary>
        bool IsValidDirectory(const std::wstring& path);

        /// <summary>
        /// Check if a path is an existing file
        /// </summary>
        bool IsValidFile(const std::wstring& path);

        /// <summary>
        /// Normalize a path (remove quotes, unify separators)
        /// </summary>
        std::wstring NormalizePath(const std::wstring& path);

        // =========================================================================
        // Name Validation
        // =========================================================================

        /// <summary>
        /// Check if a filename is valid (no forbidden characters)
        /// </summary>
        bool IsValidFileName(const std::wstring& name);

        /// <summary>
        /// Check if a username exists on the system
        /// </summary>
        bool IsValidUsername(const std::wstring& username);

        /// <summary>
        /// Get a list of local users on the system
        /// </summary>
        std::vector<std::wstring> GetLocalUsers();

        // =========================================================================
        // Content Validation
        // =========================================================================

        /// <summary>
        /// Check if a ZIP/7z file is valid
        /// </summary>
        bool IsValidArchive(const std::wstring& filePath);

        /// <summary>
        /// Check if an archive contains required files for import
        /// </summary>
        bool IsValidBackupArchive(const std::wstring& filePath);

        /// <summary>
        /// Get information about an archive
        /// </summary>
        struct ArchiveInfo {
            uint64_t uncompressedSize = 0;
            uint64_t compressedSize = 0;
            int fileCount = 0;
            std::wstring format;  // "zip", "7z", etc
        };

        std::optional<ArchiveInfo> GetArchiveInfo(const std::wstring& filePath);

        // =========================================================================
        // System Validation
        // =========================================================================

        /// <summary>
        /// Check if available disk space is sufficient
        /// </summary>
        bool HasSufficientDiskSpace(const std::wstring& drivePath, uint64_t requiredBytes);

        /// <summary>
        /// Get available disk space (in bytes)
        /// </summary>
        std::optional<uint64_t> GetAvailableDiskSpace(const std::wstring& drivePath);

    } // namespace ValidationUtils
} // namespace MigrationTool

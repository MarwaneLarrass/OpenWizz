// ============================================================================
// ConflictResolution.hpp
// File conflict detection and resolution for import operations
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <chrono>

namespace MigrationTool {

    /// <summary>
    /// Resolution action for a file conflict
    /// </summary>
    enum class ConflictAction {
        Skip,           // Keep existing file, skip import
        Overwrite,      // Replace existing with imported
        KeepBoth,       // Rename imported file (add suffix)
        KeepNewer,      // Keep whichever is newer
        KeepLarger,     // Keep whichever is larger
        Merge,          // For directories, merge contents
        Undefined       // Not yet decided
    };

    /// <summary>
    /// Type of conflict detected
    /// </summary>
    enum class ConflictType {
        FileExists,         // Regular file already exists
        DirectoryExists,    // Directory already exists
        TypeMismatch,       // File vs directory conflict
        PermissionDenied,   // Cannot write to destination
        ReadOnly,           // Destination is read-only
        SystemFile          // System/protected file
    };

    /// <summary>
    /// Information about a single file conflict
    /// </summary>
    struct FileConflict {
        std::wstring sourcePath;
        std::wstring destinationPath;
        std::wstring relativePath;

        ConflictType type = ConflictType::FileExists;
        ConflictAction action = ConflictAction::Undefined;

        // Source file info
        uint64_t sourceSize = 0;
        int64_t sourceModifiedTime = 0;   // Unix timestamp ms
        bool sourceIsDirectory = false;

        // Destination file info (existing)
        uint64_t destSize = 0;
        int64_t destModifiedTime = 0;     // Unix timestamp ms
        bool destIsDirectory = false;

        // Comparison helpers
        bool IsSourceNewer() const { return sourceModifiedTime > destModifiedTime; }
        bool IsSourceLarger() const { return sourceSize > destSize; }
        bool IsSameSize() const { return sourceSize == destSize; }
    };

    /// <summary>
    /// Summary of all conflicts for an import operation
    /// </summary>
    struct ConflictSummary {
        std::vector<FileConflict> conflicts;
        
        uint32_t totalConflicts = 0;
        uint32_t fileConflicts = 0;
        uint32_t directoryConflicts = 0;
        uint32_t permissionConflicts = 0;
        
        uint64_t totalSourceBytes = 0;
        uint64_t totalDestBytes = 0;
        
        bool hasUnresolved() const;
        void applyAction(ConflictAction action);  // Apply to all unresolved
    };

    /// <summary>
    /// Result of conflict resolution
    /// </summary>
    struct ConflictResolutionResult {
        bool success = false;
        uint32_t filesSkipped = 0;
        uint32_t filesOverwritten = 0;
        uint32_t filesRenamed = 0;
        uint32_t filesMerged = 0;
        uint32_t errors = 0;
        std::wstring errorMessage;
    };

    /// <summary>
    /// Conflict resolver class
    /// </summary>
    class ConflictResolver {
    public:
        ConflictResolver() = default;
        ~ConflictResolver() = default;

        /// <summary>
        /// Scan for conflicts between source and destination
        /// </summary>
        /// <param name="sourcePath">Source directory or archive</param>
        /// <param name="destPath">Destination directory</param>
        /// <returns>Summary of all detected conflicts</returns>
        ConflictSummary ScanForConflicts(
            const std::wstring& sourcePath,
            const std::wstring& destPath);

        /// <summary>
        /// Scan archive contents against destination
        /// </summary>
        ConflictSummary ScanArchiveConflicts(
            const std::wstring& archivePath,
            const std::wstring& destPath);

        /// <summary>
        /// Apply resolutions to the conflicts
        /// </summary>
        ConflictResolutionResult ApplyResolutions(
            const ConflictSummary& conflicts);

        /// <summary>
        /// Generate unique filename for KeepBoth action
        /// </summary>
        static std::wstring GenerateUniqueFilename(const std::wstring& path);

        /// <summary>
        /// Check if a path is a system/protected path
        /// </summary>
        static bool IsSystemPath(const std::wstring& path);

        /// <summary>
        /// Get file info (size, modified time)
        /// </summary>
        static bool GetFileInfo(
            const std::wstring& path,
            uint64_t& size,
            int64_t& modifiedTime,
            bool& isDirectory);

    private:
        void ScanDirectory(
            const std::wstring& sourceDir,
            const std::wstring& destDir,
            const std::wstring& relativePath,
            ConflictSummary& summary);

        FileConflict CreateConflict(
            const std::wstring& sourcePath,
            const std::wstring& destPath,
            const std::wstring& relativePath);
    };

    // =========================================================================
    // Exported C API for DLL
    // =========================================================================

    struct ExportedFileConflict {
        wchar_t sourcePath[512];
        wchar_t destinationPath[512];
        wchar_t relativePath[256];
        int32_t type;           // ConflictType
        int32_t action;         // ConflictAction
        uint64_t sourceSize;
        int64_t sourceModifiedTime;
        int32_t sourceIsDirectory;
        uint64_t destSize;
        int64_t destModifiedTime;
        int32_t destIsDirectory;
    };

    struct ExportedConflictSummary {
        int32_t totalConflicts;
        int32_t fileConflicts;
        int32_t directoryConflicts;
        int32_t permissionConflicts;
        uint64_t totalSourceBytes;
        uint64_t totalDestBytes;
    };

} // namespace MigrationTool

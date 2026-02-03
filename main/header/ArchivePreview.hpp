// ============================================================================
// ArchivePreview.hpp
// Preview archive contents without extraction
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <functional>
#include <map>

namespace MigrationTool {

    /// <summary>
    /// Entry type in archive
    /// </summary>
    enum class ArchiveEntryType {
        File,
        Directory,
        SymLink,
        HardLink,
        Unknown
    };

    /// <summary>
    /// Information about a single entry in an archive
    /// </summary>
    struct ArchivePreviewEntry {
        std::wstring path;
        std::wstring name;
        ArchiveEntryType type = ArchiveEntryType::File;
        uint64_t size = 0;
        uint64_t compressedSize = 0;
        int64_t modifiedTime = 0;
        uint32_t attributes = 0;
        bool isEncrypted = false;
        std::wstring linkTarget;        // For symlinks
    };

    /// <summary>
    /// Summary of archive contents
    /// </summary>
    struct ArchivePreviewSummary {
        std::wstring archivePath;
        std::wstring archiveType;       // "zst", "zip", "tar", etc.
        
        uint64_t archiveSize = 0;
        uint64_t uncompressedSize = 0;
        double compressionRatio = 0.0;
        
        uint32_t totalEntries = 0;
        uint32_t fileCount = 0;
        uint32_t directoryCount = 0;
        uint32_t symlinkCount = 0;
        
        bool isEncrypted = false;
        bool hasPassword = false;
        bool isValid = false;
        
        std::wstring profileName;       // Detected from filename/contents
        std::wstring createdDate;
        
        std::wstring errorMessage;
    };

    /// <summary>
    /// Folder node for tree view
    /// </summary>
    struct FolderNode {
        std::wstring name;
        std::wstring fullPath;
        uint64_t totalSize = 0;
        uint32_t fileCount = 0;
        std::vector<FolderNode> subfolders;
        std::vector<ArchivePreviewEntry> files;
    };

    /// <summary>
    /// Full preview result
    /// </summary>
    struct ArchivePreviewResult {
        bool success = false;
        ArchivePreviewSummary summary;
        std::vector<ArchivePreviewEntry> entries;
        FolderNode rootFolder;
        
        // Top-level statistics
        std::vector<std::pair<std::wstring, uint64_t>> largestFiles;  // Top 10
        std::vector<std::pair<std::wstring, uint32_t>> folderCounts;   // Files per folder
        std::map<std::wstring, uint64_t> sizeByExtension;
    };

    /// <summary>
    /// Progress callback for preview
    /// </summary>
    using PreviewProgressCallback = std::function<void(
        uint32_t entriesRead, const std::wstring& currentEntry)>;

    /// <summary>
    /// Archive previewer class
    /// </summary>
    class ArchivePreviewer {
    public:
        ArchivePreviewer() = default;
        ~ArchivePreviewer() = default;

        /// <summary>
        /// Get quick summary without reading all entries
        /// </summary>
        ArchivePreviewSummary GetQuickSummary(const std::wstring& archivePath);

        /// <summary>
        /// Get full preview with all entries
        /// </summary>
        ArchivePreviewResult GetFullPreview(
            const std::wstring& archivePath,
            PreviewProgressCallback progressCallback = nullptr);

        /// <summary>
        /// Get folder tree structure
        /// </summary>
        FolderNode GetFolderTree(const std::wstring& archivePath);

        /// <summary>
        /// List entries in a specific folder
        /// </summary>
        std::vector<ArchivePreviewEntry> ListFolder(
            const std::wstring& archivePath,
            const std::wstring& folderPath);

        /// <summary>
        /// Search for entries matching pattern
        /// </summary>
        std::vector<ArchivePreviewEntry> SearchEntries(
            const std::wstring& archivePath,
            const std::wstring& searchPattern);

        /// <summary>
        /// Check if archive requires password
        /// </summary>
        bool RequiresPassword(const std::wstring& archivePath);

        /// <summary>
        /// Detect archive format
        /// </summary>
        static std::wstring DetectFormat(const std::wstring& archivePath);

        /// <summary>
        /// Extract profile name from archive
        /// </summary>
        static std::wstring ExtractProfileName(const std::wstring& archivePath);

    private:
        bool PreviewZstArchive(const std::wstring& archivePath, ArchivePreviewResult& result,
            PreviewProgressCallback progressCallback);
        bool PreviewTarArchive(const std::wstring& tarPath, ArchivePreviewResult& result,
            PreviewProgressCallback progressCallback);
        
        void BuildFolderTree(ArchivePreviewResult& result);
        void CalculateStatistics(ArchivePreviewResult& result);
        
        std::wstring m_lastError;
    };

    // =========================================================================
    // Exported C API for DLL
    // =========================================================================

    struct ExportedPreviewEntry {
        wchar_t path[512];
        wchar_t name[256];
        int32_t type;           // ArchiveEntryType
        uint64_t size;
        uint64_t compressedSize;
        int64_t modifiedTime;
        int32_t isEncrypted;
    };

    struct ExportedPreviewSummary {
        wchar_t archivePath[512];
        wchar_t archiveType[32];
        uint64_t archiveSize;
        uint64_t uncompressedSize;
        double compressionRatio;
        int32_t totalEntries;
        int32_t fileCount;
        int32_t directoryCount;
        int32_t isEncrypted;
        int32_t isValid;
        wchar_t profileName[128];
        wchar_t errorMessage[512];
    };

} // namespace MigrationTool

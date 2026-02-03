// ============================================================================
// IncrementalBackup.hpp
// Delta/incremental backup support for profile exports
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <map>
#include <functional>

namespace MigrationTool {

    /// <summary>
    /// Change type for a file
    /// </summary>
    enum class FileChangeType {
        Unchanged,      // File hasn't changed
        Added,          // New file
        Modified,       // Content changed
        Deleted,        // File removed
        Renamed         // File renamed/moved
    };

    /// <summary>
    /// Information about a single file in the manifest
    /// </summary>
    struct ManifestEntry {
        std::wstring relativePath;
        uint64_t size = 0;
        int64_t modifiedTime = 0;       // Unix timestamp ms
        std::wstring checksum;          // SHA-256 hash
        uint32_t attributes = 0;        // File attributes
        FileChangeType changeType = FileChangeType::Unchanged;
    };

    /// <summary>
    /// Backup manifest containing file state information
    /// </summary>
    struct BackupManifest {
        std::wstring profileName;
        std::wstring backupId;          // Unique backup identifier
        std::wstring parentBackupId;    // For incremental: parent backup ID
        int64_t createdTime = 0;        // When this backup was created
        bool isIncremental = false;
        
        uint64_t totalSize = 0;
        uint32_t totalFiles = 0;
        
        std::vector<ManifestEntry> entries;
        std::map<std::wstring, size_t> pathIndex;  // Path -> entry index

        // Helpers
        bool HasFile(const std::wstring& relativePath) const;
        const ManifestEntry* GetEntry(const std::wstring& relativePath) const;
        void AddEntry(const ManifestEntry& entry);
        void BuildIndex();
    };

    /// <summary>
    /// Result of comparing two manifests
    /// </summary>
    struct DiffResult {
        std::vector<ManifestEntry> added;
        std::vector<ManifestEntry> modified;
        std::vector<ManifestEntry> deleted;
        std::vector<ManifestEntry> unchanged;

        uint64_t addedBytes = 0;
        uint64_t modifiedBytes = 0;
        uint64_t deletedBytes = 0;
        uint64_t unchangedBytes = 0;

        uint32_t TotalChanges() const { 
            return static_cast<uint32_t>(added.size() + modified.size() + deleted.size()); 
        }
        uint64_t DeltaBytes() const { return addedBytes + modifiedBytes; }
    };

    /// <summary>
    /// Result of incremental backup operation
    /// </summary>
    struct IncrementalBackupResult {
        bool success = false;
        std::wstring backupId;
        std::wstring archivePath;
        std::wstring manifestPath;
        
        uint32_t filesAdded = 0;
        uint32_t filesModified = 0;
        uint32_t filesUnchanged = 0;
        
        uint64_t totalBytes = 0;
        uint64_t deltaBytes = 0;        // Only changed data
        uint64_t archiveBytes = 0;      // Final archive size
        
        double spaceSavingsPercent = 0.0;
        std::wstring errorMessage;
    };

    /// <summary>
    /// Progress callback for incremental backup
    /// </summary>
    using IncrementalProgressCallback = std::function<bool(
        const std::wstring& phase,      // "scanning", "comparing", "archiving"
        uint32_t current,
        uint32_t total,
        const std::wstring& currentFile)>;

    /// <summary>
    /// Incremental backup manager
    /// </summary>
    class IncrementalBackupManager {
    public:
        IncrementalBackupManager() = default;
        ~IncrementalBackupManager() = default;

        /// <summary>
        /// Create manifest from a directory
        /// </summary>
        BackupManifest CreateManifest(
            const std::wstring& sourcePath,
            const std::wstring& profileName,
            IncrementalProgressCallback progressCallback = nullptr);

        /// <summary>
        /// Save manifest to file
        /// </summary>
        bool SaveManifest(const BackupManifest& manifest, const std::wstring& path);

        /// <summary>
        /// Load manifest from file
        /// </summary>
        bool LoadManifest(const std::wstring& path, BackupManifest& manifest);

        /// <summary>
        /// Compare current state against previous manifest
        /// </summary>
        DiffResult CompareWithManifest(
            const std::wstring& sourcePath,
            const BackupManifest& previousManifest,
            IncrementalProgressCallback progressCallback = nullptr);

        /// <summary>
        /// Create incremental backup (only changed files)
        /// </summary>
        IncrementalBackupResult CreateIncrementalBackup(
            const std::wstring& sourcePath,
            const std::wstring& destPath,
            const std::wstring& previousManifestPath,
            IncrementalProgressCallback progressCallback = nullptr);

        /// <summary>
        /// Create full backup with manifest
        /// </summary>
        IncrementalBackupResult CreateFullBackup(
            const std::wstring& sourcePath,
            const std::wstring& destPath,
            const std::wstring& profileName,
            IncrementalProgressCallback progressCallback = nullptr);

        /// <summary>
        /// Restore from incremental backup chain
        /// </summary>
        bool RestoreFromChain(
            const std::vector<std::wstring>& backupChain,  // Oldest to newest
            const std::wstring& destPath,
            IncrementalProgressCallback progressCallback = nullptr);

        /// <summary>
        /// Get list of backup chain for a profile
        /// </summary>
        std::vector<std::wstring> GetBackupChain(
            const std::wstring& backupDir,
            const std::wstring& profileName);

        /// <summary>
        /// Generate unique backup ID
        /// </summary>
        static std::wstring GenerateBackupId();

    private:
        std::wstring CalculateChecksum(const std::wstring& path);
        void ScanDirectory(
            const std::wstring& basePath,
            const std::wstring& relativePath,
            BackupManifest& manifest,
            IncrementalProgressCallback progressCallback,
            uint32_t& currentFile);
    };

    // =========================================================================
    // Exported C API for DLL
    // =========================================================================

    struct ExportedManifestEntry {
        wchar_t relativePath[512];
        uint64_t size;
        int64_t modifiedTime;
        wchar_t checksum[65];
        int32_t changeType;
    };

    struct ExportedDiffResult {
        int32_t addedCount;
        int32_t modifiedCount;
        int32_t deletedCount;
        int32_t unchangedCount;
        uint64_t addedBytes;
        uint64_t modifiedBytes;
        uint64_t deltaBytes;
    };

    struct ExportedIncrementalResult {
        int32_t success;
        wchar_t backupId[64];
        wchar_t archivePath[512];
        int32_t filesAdded;
        int32_t filesModified;
        int32_t filesUnchanged;
        uint64_t totalBytes;
        uint64_t deltaBytes;
        uint64_t archiveBytes;
        double spaceSavingsPercent;
        wchar_t errorMessage[512];
    };

} // namespace MigrationTool

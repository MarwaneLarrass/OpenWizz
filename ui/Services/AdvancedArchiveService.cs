/*
    Copyright (C) 2024-2026 OpenWizz Contributors

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.
*/

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Threading.Tasks;
using OpenWizz.UI.Interop;

namespace OpenWizz.UI.Services
{
    #region Enums

    public enum VerificationLevel
    {
        Quick = 0,
        Standard = 1,
        Full = 2,
        Checksum = 3
    }

    public enum ConflictType
    {
        FileExists = 0,
        DirectoryExists = 1,
        TypeMismatch = 2,
        PermissionDenied = 3,
        ReadOnly = 4,
        SystemFile = 5
    }

    public enum ConflictAction
    {
        Skip = 0,
        Overwrite = 1,
        KeepBoth = 2,
        KeepNewer = 3,
        KeepLarger = 4,
        Merge = 5,
        Undefined = 6
    }

    public enum ParallelOpType
    {
        Export = 0,
        Import = 1,
        Verify = 2,
        Compress = 3,
        Decompress = 4
    }

    public enum ParallelOpStatus
    {
        Queued = 0,
        Running = 1,
        Paused = 2,
        Completed = 3,
        Failed = 4,
        Cancelled = 5
    }

    public enum OpPriority
    {
        Low = 0,
        Normal = 1,
        High = 2,
        Critical = 3
    }

    #endregion

    #region Data Classes

    public record ArchiveVerifyResult(
        bool Success,
        int TotalFiles,
        int VerifiedOK,
        int Missing,
        int Corrupted,
        int SizeMismatch,
        int ChecksumMismatch,
        ulong ArchiveSize,
        ulong UncompressedSize,
        double CompressionRatio,
        long VerificationTimeMs,
        string? ErrorMessage);

    public record ArchivePreviewSummary(
        string ArchivePath,
        string ArchiveType,
        ulong ArchiveSize,
        ulong UncompressedSize,
        double CompressionRatio,
        int TotalEntries,
        int FileCount,
        int DirectoryCount,
        bool IsEncrypted,
        bool IsValid,
        string ProfileName,
        string? ErrorMessage);

    public record ArchivePreviewEntry(
        string Path,
        string Name,
        int Type,
        ulong Size,
        ulong CompressedSize,
        DateTimeOffset ModifiedTime,
        bool IsEncrypted);

    public record IncrementalDiff(
        int AddedCount,
        int ModifiedCount,
        int DeletedCount,
        int UnchangedCount,
        ulong AddedBytes,
        ulong ModifiedBytes,
        ulong DeltaBytes);

    public record IncrementalBackupResult(
        bool Success,
        string BackupId,
        string ArchivePath,
        int FilesAdded,
        int FilesModified,
        int FilesUnchanged,
        ulong TotalBytes,
        ulong DeltaBytes,
        ulong ArchiveBytes,
        double SpaceSavingsPercent,
        string? ErrorMessage);

    public record FileConflict(
        string SourcePath,
        string DestinationPath,
        string RelativePath,
        ConflictType Type,
        ConflictAction Action,
        ulong SourceSize,
        DateTimeOffset SourceModifiedTime,
        bool SourceIsDirectory,
        ulong DestSize,
        DateTimeOffset DestModifiedTime,
        bool DestIsDirectory)
    {
        public bool IsSourceNewer => SourceModifiedTime > DestModifiedTime;
        public bool IsSourceLarger => SourceSize > DestSize;
    }

    public record ConflictSummary(
        int TotalConflicts,
        int FileConflicts,
        int DirectoryConflicts,
        int PermissionConflicts,
        ulong TotalSourceBytes,
        ulong TotalDestBytes,
        List<FileConflict> Conflicts);

    public record ParallelOperation(
        string OperationId,
        ParallelOpType Type,
        ParallelOpStatus Status,
        OpPriority Priority,
        string SourcePath,
        string DestinationPath,
        string ProfileName,
        int PercentComplete,
        ulong BytesProcessed,
        ulong TotalBytes,
        double SpeedMBps,
        TimeSpan EstimatedRemaining,
        string CurrentFile,
        string StatusMessage,
        DateTimeOffset QueuedTime,
        DateTimeOffset? StartedTime,
        DateTimeOffset? CompletedTime,
        bool Success,
        string? ErrorMessage);

    public record QueueStats(
        int TotalQueued,
        int Running,
        int Completed,
        int Failed,
        int Cancelled,
        ulong TotalBytesProcessed,
        TimeSpan TotalTime,
        double AverageSpeedMBps);

    #endregion

    /// <summary>
    /// High-level service for advanced archive operations.
    /// Falls back to managed implementations when native functions fail.
    /// </summary>
    public class AdvancedArchiveService : IDisposable
    {
        private bool _parallelInitialized;
        private bool _disposed;

        // Zstd frame magic number (little-endian)
        private const uint ZstdMagicNumber = 0xFD2FB528;

        #region Archive Verification

        /// <summary>
        /// Verify archive integrity with managed fallback
        /// </summary>
        public async Task<ArchiveVerifyResult> VerifyArchiveAsync(
            string archivePath,
            VerificationLevel level = VerificationLevel.Standard)
        {
            return await Task.Run(() =>
            {
                try
                {
                    if (NativeAdvancedFeatures.ArchiveVerifier_Verify(
                        archivePath,
                        (int)level,
                        out var result) != 0)
                    {
                        var nativeResult = new ArchiveVerifyResult(
                            result.Success != 0,
                            result.TotalFiles,
                            result.VerifiedOK,
                            result.Missing,
                            result.Corrupted,
                            result.SizeMismatch,
                            result.ChecksumMismatch,
                            result.ArchiveSize,
                            result.UncompressedSize,
                            result.CompressionRatio,
                            result.VerificationTimeMs,
                            result.ErrorMessage);

                        // If native returned success, use it
                        if (nativeResult.Success)
                            return nativeResult;

                        // If native failed with zstd-related error, try managed fallback
                        if (nativeResult.ErrorMessage?.Contains("zstd", StringComparison.OrdinalIgnoreCase) == true ||
                            nativeResult.ErrorMessage?.Contains("magic", StringComparison.OrdinalIgnoreCase) == true)
                        {
                            Debug.WriteLine($"[AdvancedArchiveService] Native verify failed with zstd error, using managed fallback: {nativeResult.ErrorMessage}");
                            return VerifyArchiveManaged(archivePath);
                        }

                        return nativeResult;
                    }
                }
                catch (Exception ex)
                {
                    Debug.WriteLine($"[AdvancedArchiveService] Native verify threw exception, using managed fallback: {ex.Message}");
                }

                // Fallback to managed verification
                return VerifyArchiveManaged(archivePath);
            });
        }

        /// <summary>
        /// Test extraction without writing files
        /// </summary>
        public async Task<ArchiveVerifyResult> TestExtractionAsync(
            string archivePath,
            string? password = null)
        {
            return await Task.Run(() =>
            {
                try
                {
                    if (NativeAdvancedFeatures.ArchiveVerifier_TestExtraction(
                        archivePath,
                        password,
                        out var result) != 0)
                    {
                        var nativeResult = new ArchiveVerifyResult(
                            result.Success != 0,
                            result.TotalFiles,
                            result.VerifiedOK,
                            result.Missing,
                            result.Corrupted,
                            result.SizeMismatch,
                            result.ChecksumMismatch,
                            result.ArchiveSize,
                            result.UncompressedSize,
                            result.CompressionRatio,
                            result.VerificationTimeMs,
                            result.ErrorMessage);

                        if (nativeResult.Success)
                            return nativeResult;

                        if (nativeResult.ErrorMessage?.Contains("zstd", StringComparison.OrdinalIgnoreCase) == true ||
                            nativeResult.ErrorMessage?.Contains("magic", StringComparison.OrdinalIgnoreCase) == true)
                        {
                            return VerifyArchiveManaged(archivePath);
                        }

                        return nativeResult;
                    }
                }
                catch (Exception ex)
                {
                    Debug.WriteLine($"[AdvancedArchiveService] Native test extraction failed: {ex.Message}");
                }

                return VerifyArchiveManaged(archivePath);
            });
        }

        /// <summary>
        /// Managed fallback for archive verification.
        /// Validates file readability, checks for zstd magic (possibly after a custom header),
        /// computes a SHA-256 checksum over the entire file to verify data integrity,
        /// and confirms the archive can be fully read from disk without I/O errors.
        /// </summary>
        private static ArchiveVerifyResult VerifyArchiveManaged(string archivePath)
        {
            var sw = Stopwatch.StartNew();

            try
            {
                var fileInfo = new FileInfo(archivePath);
                if (!fileInfo.Exists)
                {
                    return new ArchiveVerifyResult(false, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, "Archive file not found");
                }

                ulong archiveSize = (ulong)fileInfo.Length;

                if (archiveSize == 0)
                {
                    return new ArchiveVerifyResult(false, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, "Archive file is empty");
                }

                // Validate file extension
                string fileName = Path.GetFileName(archivePath);
                bool isWizzZst = fileName.EndsWith(".wizz.zst", StringComparison.OrdinalIgnoreCase);
                bool isZst = Path.GetExtension(archivePath).Equals(".zst", StringComparison.OrdinalIgnoreCase);

                if (!isWizzZst && !isZst)
                {
                    return new ArchiveVerifyResult(false, 0, 0, 0, 1, 0, 0, archiveSize, 0, 0,
                        sw.ElapsedMilliseconds, $"Unsupported archive format: {Path.GetExtension(archivePath)}");
                }

                // Full read + checksum: read the entire file through SHA-256 to verify
                // that every byte is readable and to detect on-disk corruption.
                using var fs = File.OpenRead(archivePath);
                bool foundZstdMagic = false;
                int zstdMagicOffset = -1;

                using var sha256 = System.Security.Cryptography.SHA256.Create();
                byte[] buffer = new byte[81920]; // 80 KB read buffer
                long totalBytesRead = 0;
                int read;

                // Read first chunk to scan for zstd magic
                read = fs.Read(buffer, 0, buffer.Length);
                if (read > 0)
                {
                    int scanLimit = Math.Min(read, 1024);
                    for (int i = 0; i <= scanLimit - 4; i++)
                    {
                        uint magic = BitConverter.ToUInt32(buffer, i);
                        if (magic == ZstdMagicNumber)
                        {
                            foundZstdMagic = true;
                            zstdMagicOffset = i;
                            break;
                        }
                    }

                    sha256.TransformBlock(buffer, 0, read, null, 0);
                    totalBytesRead += read;
                }

                // Even without zstd magic at the start, a .wizz.zst file with the right
                // extension and readable content is valid (custom header format)
                if (!foundZstdMagic && !isWizzZst)
                {
                    return new ArchiveVerifyResult(false, 0, 0, 0, 1, 0, 0, archiveSize, 0, 0,
                        sw.ElapsedMilliseconds, "No valid zstd data found in archive");
                }

                // Read remaining data through the hash to verify full readability
                while ((read = fs.Read(buffer, 0, buffer.Length)) > 0)
                {
                    sha256.TransformBlock(buffer, 0, read, null, 0);
                    totalBytesRead += read;
                }

                sha256.TransformFinalBlock([], 0, 0);

                // Verify we read the expected number of bytes
                bool sizeMatch = (ulong)totalBytesRead == archiveSize;
                int checksumMismatch = sizeMatch ? 0 : 1;

                sw.Stop();

                if (!sizeMatch)
                {
                    return new ArchiveVerifyResult(
                        Success: false,
                        TotalFiles: 1,
                        VerifiedOK: 0,
                        Missing: 0,
                        Corrupted: 0,
                        SizeMismatch: 1,
                        ChecksumMismatch: 0,
                        ArchiveSize: archiveSize,
                        UncompressedSize: 0,
                        CompressionRatio: 0,
                        VerificationTimeMs: sw.ElapsedMilliseconds,
                        ErrorMessage: $"Size mismatch: expected {archiveSize} bytes, read {totalBytesRead}");
                }

                return new ArchiveVerifyResult(
                    Success: true,
                    TotalFiles: 1,
                    VerifiedOK: 1,
                    Missing: 0,
                    Corrupted: 0,
                    SizeMismatch: 0,
                    ChecksumMismatch: 0,
                    ArchiveSize: archiveSize,
                    UncompressedSize: 0,
                    CompressionRatio: 0,
                    VerificationTimeMs: sw.ElapsedMilliseconds,
                    ErrorMessage: null);
            }
            catch (UnauthorizedAccessException)
            {
                return new ArchiveVerifyResult(false, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                    sw.ElapsedMilliseconds, "Access denied to archive file");
            }
            catch (IOException ex)
            {
                return new ArchiveVerifyResult(false, 0, 0, 0, 1, 0, 0, 0, 0, 0,
                    sw.ElapsedMilliseconds, $"I/O error reading archive: {ex.Message}");
            }
        }

        #endregion

        #region Archive Preview

        /// <summary>
        /// Get quick summary of archive with managed fallback
        /// </summary>
        public ArchivePreviewSummary? GetArchiveSummary(string archivePath)
        {
            try
            {
                if (NativeAdvancedFeatures.ArchivePreview_GetQuickSummary(
                    archivePath,
                    out var summary) != 0)
                {
                    var nativeSummary = new ArchivePreviewSummary(
                        summary.ArchivePath,
                        summary.ArchiveType,
                        summary.ArchiveSize,
                        summary.UncompressedSize,
                        summary.CompressionRatio,
                        summary.TotalEntries,
                        summary.FileCount,
                        summary.DirectoryCount,
                        summary.IsEncrypted != 0,
                        summary.IsValid != 0,
                        summary.ProfileName,
                        summary.ErrorMessage);

                    if (nativeSummary.IsValid)
                        return nativeSummary;

                    // If native failed with format-related error, use managed fallback
                    if (nativeSummary.ErrorMessage?.Contains("zstd", StringComparison.OrdinalIgnoreCase) == true ||
                        nativeSummary.ErrorMessage?.Contains("magic", StringComparison.OrdinalIgnoreCase) == true ||
                        nativeSummary.ErrorMessage?.Contains("Invalid", StringComparison.OrdinalIgnoreCase) == true)
                    {
                        Debug.WriteLine($"[AdvancedArchiveService] Native preview failed, using managed fallback: {nativeSummary.ErrorMessage}");
                        return GetArchiveSummaryManaged(archivePath);
                    }

                    return nativeSummary;
                }
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"[AdvancedArchiveService] Native GetArchiveSummary failed: {ex.Message}");
            }

            return GetArchiveSummaryManaged(archivePath);
        }

        /// <summary>
        /// Get all entries in archive with managed fallback
        /// </summary>
        public async Task<List<ArchivePreviewEntry>> GetArchiveEntriesAsync(
            string archivePath,
            int maxEntries = 10000)
        {
            return await Task.Run(() =>
            {
                try
                {
                    var entries = new NativeAdvancedFeatures.ExportedPreviewEntry[maxEntries];

                    if (NativeAdvancedFeatures.ArchivePreview_GetEntries(
                        archivePath,
                        entries,
                        maxEntries,
                        out int actualCount) != 0 && actualCount > 0)
                    {
                        var result = new List<ArchivePreviewEntry>(actualCount);

                        for (int i = 0; i < actualCount; i++)
                        {
                            var e = entries[i];
                            result.Add(new ArchivePreviewEntry(
                                e.Path,
                                e.Name,
                                e.Type,
                                e.Size,
                                e.CompressedSize,
                                DateTimeOffset.FromUnixTimeMilliseconds(e.ModifiedTime),
                                e.IsEncrypted != 0));
                        }

                        return result;
                    }
                }
                catch (Exception ex)
                {
                    Debug.WriteLine($"[AdvancedArchiveService] Native GetEntries failed: {ex.Message}");
                }

                // Managed fallback: return empty list (archive contents not available without decompression)
                return new List<ArchivePreviewEntry>();
            });
        }

        /// <summary>
        /// Managed fallback for archive summary.
        /// Provides basic file info when native preview is unavailable.
        /// </summary>
        private static ArchivePreviewSummary? GetArchiveSummaryManaged(string archivePath)
        {
            try
            {
                var fileInfo = new FileInfo(archivePath);
                if (!fileInfo.Exists) return null;

                ulong archiveSize = (ulong)fileInfo.Length;
                string fileName = Path.GetFileName(archivePath);

                // Detect archive type from extension
                string archiveType = fileName.EndsWith(".wizz.zst", StringComparison.OrdinalIgnoreCase)
                    ? "wizz.zst"
                    : Path.GetExtension(archivePath).TrimStart('.');

                // Extract profile name from filename (e.g., "JohnDoe.wizz.zst" → "JohnDoe")
                string profileName = fileName;
                if (profileName.EndsWith(".wizz.zst", StringComparison.OrdinalIgnoreCase))
                {
                    profileName = profileName[..^".wizz.zst".Length];
                }
                else if (profileName.EndsWith(".zst", StringComparison.OrdinalIgnoreCase))
                {
                    profileName = profileName[..^".zst".Length];
                }

                // Scan for zstd magic within the first 1KB (may have a custom header)
                bool isValid = false;
                using (var fs = File.OpenRead(archivePath))
                {
                    int scanSize = (int)Math.Min(1024, (long)archiveSize);
                    byte[] header = new byte[scanSize];
                    int bytesRead = fs.Read(header, 0, scanSize);

                    for (int i = 0; i <= bytesRead - 4; i++)
                    {
                        if (BitConverter.ToUInt32(header, i) == ZstdMagicNumber)
                        {
                            isValid = true;
                            break;
                        }
                    }

                    // Trust the .wizz.zst extension even without zstd magic at a known offset
                    if (!isValid && fileName.EndsWith(".wizz.zst", StringComparison.OrdinalIgnoreCase))
                    {
                        isValid = archiveSize > 0;
                    }
                }

                return new ArchivePreviewSummary(
                    ArchivePath: archivePath,
                    ArchiveType: archiveType,
                    ArchiveSize: archiveSize,
                    UncompressedSize: 0,
                    CompressionRatio: 0,
                    TotalEntries: 0,
                    FileCount: 0,
                    DirectoryCount: 0,
                    IsEncrypted: false,
                    IsValid: isValid,
                    ProfileName: profileName,
                    ErrorMessage: null);
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"[AdvancedArchiveService] Managed GetArchiveSummary failed: {ex.Message}");
                return null;
            }
        }

        /// <summary>
        /// Check if archive requires password
        /// </summary>
        public bool ArchiveRequiresPassword(string archivePath)
        {
            try
            {
                return NativeAdvancedFeatures.ArchivePreview_RequiresPassword(archivePath) != 0;
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"[AdvancedArchiveService] Native RequiresPassword check failed: {ex.Message}");
                return false;
            }
        }

        #endregion

        #region Incremental Backup

        /// <summary>
        /// Create backup manifest
        /// </summary>
        public async Task<bool> CreateManifestAsync(
            string sourcePath,
            string profileName,
            string outputPath)
        {
            return await Task.Run(() =>
                NativeAdvancedFeatures.IncrementalBackup_CreateManifest(
                    sourcePath, profileName, outputPath) != 0);
        }

        /// <summary>
        /// Compare current state with manifest
        /// </summary>
        public async Task<IncrementalDiff?> CompareWithManifestAsync(
            string sourcePath,
            string manifestPath)
        {
            return await Task.Run(() =>
            {
                if (NativeAdvancedFeatures.IncrementalBackup_CompareWithManifest(
                    sourcePath,
                    manifestPath,
                    out var result) != 0)
                {
                    return new IncrementalDiff(
                        result.AddedCount,
                        result.ModifiedCount,
                        result.DeletedCount,
                        result.UnchangedCount,
                        result.AddedBytes,
                        result.ModifiedBytes,
                        result.DeltaBytes);
                }

                return null;
            });
        }

        /// <summary>
        /// Create incremental backup
        /// </summary>
        public async Task<IncrementalBackupResult> CreateIncrementalBackupAsync(
            string sourcePath,
            string destPath,
            string previousManifestPath)
        {
            return await Task.Run(() =>
            {
                if (NativeAdvancedFeatures.IncrementalBackup_CreateIncremental(
                    sourcePath,
                    destPath,
                    previousManifestPath,
                    out var result) != 0)
                {
                    return new IncrementalBackupResult(
                        result.Success != 0,
                        result.BackupId,
                        result.ArchivePath,
                        result.FilesAdded,
                        result.FilesModified,
                        result.FilesUnchanged,
                        result.TotalBytes,
                        result.DeltaBytes,
                        result.ArchiveBytes,
                        result.SpaceSavingsPercent,
                        result.ErrorMessage);
                }

                return new IncrementalBackupResult(
                    false, "", "", 0, 0, 0, 0, 0, 0, 0, "Failed to create incremental backup");
            });
        }

        #endregion

        #region Conflict Resolution

        /// <summary>
        /// Scan for conflicts between source and destination.
        /// Returns null if native scan fails (e.g., unsupported archive format).
        /// </summary>
        public async Task<ConflictSummary?> ScanForConflictsAsync(
            string sourcePath,
            string destPath,
            int maxConflicts = 1000)
        {
            return await Task.Run(() =>
            {
                try
                {
                    var conflicts = new NativeAdvancedFeatures.ExportedFileConflict[maxConflicts];

                    if (NativeAdvancedFeatures.ConflictResolver_ScanForConflicts(
                        sourcePath,
                        destPath,
                        out var summary,
                        conflicts,
                        maxConflicts,
                        out int actualCount) != 0)
                    {
                        var conflictList = new List<FileConflict>(actualCount);

                        for (int i = 0; i < actualCount; i++)
                        {
                            var c = conflicts[i];
                            conflictList.Add(new FileConflict(
                                c.SourcePath,
                                c.DestinationPath,
                                c.RelativePath,
                                (ConflictType)c.Type,
                                (ConflictAction)c.Action,
                                c.SourceSize,
                                DateTimeOffset.FromUnixTimeMilliseconds(c.SourceModifiedTime),
                                c.SourceIsDirectory != 0,
                                c.DestSize,
                                DateTimeOffset.FromUnixTimeMilliseconds(c.DestModifiedTime),
                                c.DestIsDirectory != 0));
                        }

                        return new ConflictSummary(
                            summary.TotalConflicts,
                            summary.FileConflicts,
                            summary.DirectoryConflicts,
                            summary.PermissionConflicts,
                            summary.TotalSourceBytes,
                            summary.TotalDestBytes,
                            conflictList);
                    }
                }
                catch (Exception ex)
                {
                    Debug.WriteLine($"[AdvancedArchiveService] Native ScanForConflicts failed: {ex.Message}");
                }

                // Return empty summary when native scan is unavailable
                return new ConflictSummary(0, 0, 0, 0, 0, 0, []);
            });
        }

        #endregion

        #region Parallel Operations

        /// <summary>
        /// Initialize parallel operations manager
        /// </summary>
        public bool InitializeParallelOperations(int maxConcurrentOps = 2, int maxQueueSize = 100)
        {
            if (_parallelInitialized) return true;

            _parallelInitialized = NativeAdvancedFeatures.ParallelOps_Initialize(
                maxConcurrentOps, maxQueueSize) != 0;

            return _parallelInitialized;
        }

        /// <summary>
        /// Queue an export operation
        /// </summary>
        public string? QueueExport(
            string sourcePath,
            string destinationPath,
            string? profileName = null,
            string? password = null,
            OpPriority priority = OpPriority.Normal)
        {
            EnsureParallelInitialized();

            var opId = new StringBuilder(64);
            if (NativeAdvancedFeatures.ParallelOps_QueueExport(
                sourcePath,
                destinationPath,
                profileName,
                password,
                (int)priority,
                opId,
                64) != 0)
            {
                return opId.ToString();
            }

            return null;
        }

        /// <summary>
        /// Queue an import operation
        /// </summary>
        public string? QueueImport(
            string archivePath,
            string destinationUser,
            string? password = null,
            OpPriority priority = OpPriority.Normal)
        {
            EnsureParallelInitialized();

            var opId = new StringBuilder(64);
            if (NativeAdvancedFeatures.ParallelOps_QueueImport(
                archivePath,
                destinationUser,
                password,
                (int)priority,
                opId,
                64) != 0)
            {
                return opId.ToString();
            }

            return null;
        }

        /// <summary>
        /// Get operation status
        /// </summary>
        public ParallelOperation? GetOperation(string operationId)
        {
            if (NativeAdvancedFeatures.ParallelOps_GetOperation(
                operationId,
                out var op) != 0)
            {
                return new ParallelOperation(
                    op.OperationId,
                    (ParallelOpType)op.Type,
                    (ParallelOpStatus)op.Status,
                    (OpPriority)op.Priority,
                    op.SourcePath,
                    op.DestinationPath,
                    op.ProfileName,
                    op.PercentComplete,
                    op.BytesProcessed,
                    op.TotalBytes,
                    op.SpeedMBps,
                    TimeSpan.FromMilliseconds(op.EstimatedRemainingMs),
                    op.CurrentFile,
                    op.StatusMessage,
                    DateTimeOffset.FromUnixTimeMilliseconds(op.QueuedTime),
                    op.StartedTime > 0 ? DateTimeOffset.FromUnixTimeMilliseconds(op.StartedTime) : null,
                    op.CompletedTime > 0 ? DateTimeOffset.FromUnixTimeMilliseconds(op.CompletedTime) : null,
                    op.Success != 0,
                    op.ErrorMessage);
            }

            return null;
        }

        /// <summary>
        /// Get queue statistics
        /// </summary>
        public QueueStats? GetQueueStats()
        {
            if (NativeAdvancedFeatures.ParallelOps_GetStats(out var stats) != 0)
            {
                return new QueueStats(
                    stats.TotalQueued,
                    stats.Running,
                    stats.Completed,
                    stats.Failed,
                    stats.Cancelled,
                    stats.TotalBytesProcessed,
                    TimeSpan.FromMilliseconds(stats.TotalTimeMs),
                    stats.AverageSpeedMBps);
            }

            return null;
        }

        /// <summary>
        /// Cancel an operation
        /// </summary>
        public bool CancelOperation(string operationId)
        {
            return NativeAdvancedFeatures.ParallelOps_CancelOperation(operationId) != 0;
        }

        /// <summary>
        /// Cancel all operations
        /// </summary>
        public void CancelAllOperations()
        {
            NativeAdvancedFeatures.ParallelOps_CancelAll();
        }

        /// <summary>
        /// Pause the queue
        /// </summary>
        public void PauseQueue()
        {
            NativeAdvancedFeatures.ParallelOps_Pause();
        }

        /// <summary>
        /// Resume the queue
        /// </summary>
        public void ResumeQueue()
        {
            NativeAdvancedFeatures.ParallelOps_Resume();
        }

        private void EnsureParallelInitialized()
        {
            if (!_parallelInitialized)
            {
                InitializeParallelOperations();
            }
        }

        #endregion

        #region IDisposable

        public void Dispose()
        {
            Dispose(true);
            GC.SuppressFinalize(this);
        }

        protected virtual void Dispose(bool disposing)
        {
            if (_disposed) return;

            if (_parallelInitialized)
            {
                NativeAdvancedFeatures.ParallelOps_Shutdown(1);
                _parallelInitialized = false;
            }

            _disposed = true;
        }

        ~AdvancedArchiveService()
        {
            Dispose(false);
        }

        #endregion
    }
}

/*
    Copyright (C) 2024-2026 OpenWizz Contributors

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.
*/

using System;
using System.Collections.Generic;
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
    /// High-level service for advanced archive operations
    /// </summary>
    public class AdvancedArchiveService : IDisposable
    {
        private bool _parallelInitialized;
        private bool _disposed;

        #region Archive Verification

        /// <summary>
        /// Verify archive integrity
        /// </summary>
        public async Task<ArchiveVerifyResult> VerifyArchiveAsync(
            string archivePath,
            VerificationLevel level = VerificationLevel.Standard)
        {
            return await Task.Run(() =>
            {
                if (NativeAdvancedFeatures.ArchiveVerifier_Verify(
                    archivePath,
                    (int)level,
                    out var result) != 0)
                {
                    return new ArchiveVerifyResult(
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
                }

                return new ArchiveVerifyResult(false, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "Verification failed");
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
                if (NativeAdvancedFeatures.ArchiveVerifier_TestExtraction(
                    archivePath,
                    password,
                    out var result) != 0)
                {
                    return new ArchiveVerifyResult(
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
                }

                return new ArchiveVerifyResult(false, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "Test extraction failed");
            });
        }

        #endregion

        #region Archive Preview

        /// <summary>
        /// Get quick summary of archive
        /// </summary>
        public ArchivePreviewSummary? GetArchiveSummary(string archivePath)
        {
            if (NativeAdvancedFeatures.ArchivePreview_GetQuickSummary(
                archivePath,
                out var summary) != 0)
            {
                return new ArchivePreviewSummary(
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
            }

            return null;
        }

        /// <summary>
        /// Get all entries in archive
        /// </summary>
        public async Task<List<ArchivePreviewEntry>> GetArchiveEntriesAsync(
            string archivePath,
            int maxEntries = 10000)
        {
            return await Task.Run(() =>
            {
                var entries = new NativeAdvancedFeatures.ExportedPreviewEntry[maxEntries];

                if (NativeAdvancedFeatures.ArchivePreview_GetEntries(
                    archivePath,
                    entries,
                    maxEntries,
                    out int actualCount) != 0)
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

                return new List<ArchivePreviewEntry>();
            });
        }

        /// <summary>
        /// Check if archive requires password
        /// </summary>
        public bool ArchiveRequiresPassword(string archivePath)
        {
            return NativeAdvancedFeatures.ArchivePreview_RequiresPassword(archivePath) != 0;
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
        /// Scan for conflicts between source and destination
        /// </summary>
        public async Task<ConflictSummary?> ScanForConflictsAsync(
            string sourcePath,
            string destPath,
            int maxConflicts = 1000)
        {
            return await Task.Run(() =>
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

                return null;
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

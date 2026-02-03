/*
    Copyright (C) 2024-2026 OpenWizz Contributors

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.
*/

using System;
using System.Runtime.InteropServices;

namespace OpenWizz.UI.Interop
{
    /// <summary>
    /// P/Invoke declarations for advanced features from native DLL
    /// </summary>
    public static partial class NativeAdvancedFeatures
    {
        private const string DllName = "OpenWizz.Core.dll";

        #region Progress Tracking

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern IntPtr ProgressTracker_Create();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void ProgressTracker_Destroy(IntPtr tracker);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void ProgressTracker_Start(
            IntPtr tracker,
            ulong totalBytes,
            int isCompressing);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern void ProgressTracker_Update(
            IntPtr tracker,
            ulong bytesProcessed,
            [MarshalAs(UnmanagedType.LPWStr)] string? currentFile);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int ProgressTracker_GetProgress(
            IntPtr tracker,
            out int percentComplete,
            out ulong bytesProcessed,
            out ulong totalBytes,
            out double speedMBps,
            out long estimatedRemainingMs);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void ProgressTracker_Cancel(IntPtr tracker);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int ProgressTracker_IsCancelled(IntPtr tracker);

        #endregion

        #region Archive Verification

        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        public struct ExportedVerifyResult
        {
            public int Success;
            public int TotalFiles;
            public int VerifiedOK;
            public int Missing;
            public int Corrupted;
            public int SizeMismatch;
            public int ChecksumMismatch;
            public ulong ArchiveSize;
            public ulong UncompressedSize;
            public double CompressionRatio;
            public long VerificationTimeMs;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
            public string ErrorMessage;
        }

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int ArchiveVerifier_Verify(
            [MarshalAs(UnmanagedType.LPWStr)] string archivePath,
            int verificationLevel,
            out ExportedVerifyResult result);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int ArchiveVerifier_TestExtraction(
            [MarshalAs(UnmanagedType.LPWStr)] string archivePath,
            [MarshalAs(UnmanagedType.LPWStr)] string? password,
            out ExportedVerifyResult result);

        #endregion

        #region Archive Preview

        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        public struct ExportedPreviewSummary
        {
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
            public string ArchivePath;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)]
            public string ArchiveType;
            public ulong ArchiveSize;
            public ulong UncompressedSize;
            public double CompressionRatio;
            public int TotalEntries;
            public int FileCount;
            public int DirectoryCount;
            public int IsEncrypted;
            public int IsValid;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
            public string ProfileName;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
            public string ErrorMessage;
        }

        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        public struct ExportedPreviewEntry
        {
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
            public string Path;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
            public string Name;
            public int Type;
            public ulong Size;
            public ulong CompressedSize;
            public long ModifiedTime;
            public int IsEncrypted;
        }

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int ArchivePreview_GetQuickSummary(
            [MarshalAs(UnmanagedType.LPWStr)] string archivePath,
            out ExportedPreviewSummary summary);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int ArchivePreview_GetEntries(
            [MarshalAs(UnmanagedType.LPWStr)] string archivePath,
            [Out] ExportedPreviewEntry[] entries,
            int maxEntries,
            out int actualCount);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int ArchivePreview_RequiresPassword(
            [MarshalAs(UnmanagedType.LPWStr)] string archivePath);

        #endregion

        #region Incremental Backup

        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        public struct ExportedDiffResult
        {
            public int AddedCount;
            public int ModifiedCount;
            public int DeletedCount;
            public int UnchangedCount;
            public ulong AddedBytes;
            public ulong ModifiedBytes;
            public ulong DeltaBytes;
        }

        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        public struct ExportedIncrementalResult
        {
            public int Success;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)]
            public string BackupId;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
            public string ArchivePath;
            public int FilesAdded;
            public int FilesModified;
            public int FilesUnchanged;
            public ulong TotalBytes;
            public ulong DeltaBytes;
            public ulong ArchiveBytes;
            public double SpaceSavingsPercent;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
            public string ErrorMessage;
        }

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int IncrementalBackup_CreateManifest(
            [MarshalAs(UnmanagedType.LPWStr)] string sourcePath,
            [MarshalAs(UnmanagedType.LPWStr)] string profileName,
            [MarshalAs(UnmanagedType.LPWStr)] string outputPath);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int IncrementalBackup_CompareWithManifest(
            [MarshalAs(UnmanagedType.LPWStr)] string sourcePath,
            [MarshalAs(UnmanagedType.LPWStr)] string manifestPath,
            out ExportedDiffResult result);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int IncrementalBackup_CreateIncremental(
            [MarshalAs(UnmanagedType.LPWStr)] string sourcePath,
            [MarshalAs(UnmanagedType.LPWStr)] string destPath,
            [MarshalAs(UnmanagedType.LPWStr)] string previousManifestPath,
            out ExportedIncrementalResult result);

        #endregion

        #region Parallel Operations

        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        public struct ExportedParallelOperation
        {
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)]
            public string OperationId;
            public int Type;
            public int Status;
            public int Priority;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
            public string SourcePath;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
            public string DestinationPath;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
            public string ProfileName;
            public int PercentComplete;
            public ulong BytesProcessed;
            public ulong TotalBytes;
            public double SpeedMBps;
            public long EstimatedRemainingMs;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
            public string CurrentFile;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
            public string StatusMessage;
            public long QueuedTime;
            public long StartedTime;
            public long CompletedTime;
            public int Success;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
            public string ErrorMessage;
        }

        [StructLayout(LayoutKind.Sequential)]
        public struct ExportedQueueStats
        {
            public int TotalQueued;
            public int Running;
            public int Completed;
            public int Failed;
            public int Cancelled;
            public ulong TotalBytesProcessed;
            public long TotalTimeMs;
            public double AverageSpeedMBps;
        }

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int ParallelOps_Initialize(int maxConcurrentOps, int maxQueueSize);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void ParallelOps_Shutdown(int waitForCompletion);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int ParallelOps_QueueExport(
            [MarshalAs(UnmanagedType.LPWStr)] string sourcePath,
            [MarshalAs(UnmanagedType.LPWStr)] string destinationPath,
            [MarshalAs(UnmanagedType.LPWStr)] string? profileName,
            [MarshalAs(UnmanagedType.LPWStr)] string? password,
            int priority,
            [MarshalAs(UnmanagedType.LPWStr)] System.Text.StringBuilder operationIdOut,
            int operationIdSize);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int ParallelOps_QueueImport(
            [MarshalAs(UnmanagedType.LPWStr)] string archivePath,
            [MarshalAs(UnmanagedType.LPWStr)] string destinationUser,
            [MarshalAs(UnmanagedType.LPWStr)] string? password,
            int priority,
            [MarshalAs(UnmanagedType.LPWStr)] System.Text.StringBuilder operationIdOut,
            int operationIdSize);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int ParallelOps_GetOperation(
            [MarshalAs(UnmanagedType.LPWStr)] string operationId,
            out ExportedParallelOperation operation);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int ParallelOps_GetStats(out ExportedQueueStats stats);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int ParallelOps_CancelOperation(
            [MarshalAs(UnmanagedType.LPWStr)] string operationId);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void ParallelOps_CancelAll();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void ParallelOps_Pause();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void ParallelOps_Resume();

        #endregion

        #region Conflict Resolution

        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        public struct ExportedFileConflict
        {
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
            public string SourcePath;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
            public string DestinationPath;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
            public string RelativePath;
            public int Type;
            public int Action;
            public ulong SourceSize;
            public long SourceModifiedTime;
            public int SourceIsDirectory;
            public ulong DestSize;
            public long DestModifiedTime;
            public int DestIsDirectory;
        }

        [StructLayout(LayoutKind.Sequential)]
        public struct ExportedConflictSummary
        {
            public int TotalConflicts;
            public int FileConflicts;
            public int DirectoryConflicts;
            public int PermissionConflicts;
            public ulong TotalSourceBytes;
            public ulong TotalDestBytes;
        }

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int ConflictResolver_ScanForConflicts(
            [MarshalAs(UnmanagedType.LPWStr)] string sourcePath,
            [MarshalAs(UnmanagedType.LPWStr)] string destPath,
            out ExportedConflictSummary summary,
            [Out] ExportedFileConflict[]? conflicts,
            int maxConflicts,
            out int actualCount);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int ConflictResolver_ApplyResolutions(
            [In, Out] ExportedFileConflict[] conflicts,
            int conflictCount,
            out int filesSkipped,
            out int filesOverwritten,
            out int filesRenamed,
            out int errors);

        #endregion
    }
}

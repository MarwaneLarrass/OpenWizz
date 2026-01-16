// ============================================================================
// PerformanceInterop.cs
// High-Performance P/Invoke Wrappers for Optimized C++ Functions
//
// Purpose:
// - Provide C# interface to optimized C++ performance functions
// - Minimize P/Invoke overhead with bulk operations
// - Use span/memory for zero-copy marshaling where possible
// - Provide async wrappers for long-running operations
//
// Performance Features:
// 1. Bulk profile fetching (single P/Invoke for all profiles)
// 2. Parallel directory size calculation
// 3. Batch file enumeration
// 4. Quick file hash for change detection
// 5. Batched progress callbacks
// 6. ITERATION 6: Parallel file copy with disk-aware optimization
// 7. ITERATION 6: Disk type detection for adaptive parallelism
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

using System;
using System.Buffers;
using System.Collections.Generic;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;
using OpenWizz.UI.Models;

namespace OpenWizz.UI.Interop
{
    #region Native Structures

    /// <summary>
    /// Directory size calculation result from C++
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 8)]
    public struct DirectorySizeResult
    {
        public ulong TotalSize;
        public ulong FileCount;
        public ulong DirCount;
        public ulong AccessDeniedCount;
        public int Success;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string ErrorMessage;

        public bool IsSuccess => Success != 0;

        public string FormattedSize
        {
            get
            {
                const ulong KB = 1024;
                const ulong MB = KB * 1024;
                const ulong GB = MB * 1024;

                return TotalSize switch
                {
                    >= GB => $"{TotalSize / (double)GB:F1} GB",
                    >= MB => $"{TotalSize / (double)MB:F0} MB",
                    >= KB => $"{TotalSize / (double)KB:F0} KB",
                    _ => $"{TotalSize} B"
                };
            }
        }
    }

    /// <summary>
    /// Batch file information from C++
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    public struct BatchFileInfo
    {
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string RelativePath;
        
        public ulong FileSize;
        public ulong LastWriteTime;
        public int IsDirectory;
        public int Attributes;

        public bool IsDir => IsDirectory != 0;
        
        public DateTime LastModified => DateTime.FromFileTime((long)LastWriteTime);
    }

    /// <summary>
    /// Progress information for batch operations
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    public struct ScanProgress
    {
        public int PercentComplete;
        public ulong BytesScanned;
        public ulong FilesScanned;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string CurrentPath;
    }

    #endregion

    #region ITERATION 6: File Copy Structures

    /// <summary>
    /// File copy task for batch operations
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 8)]
    public struct FileCopyTask
    {
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string SourcePath;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string DestPath;
        
        public int TaskId;
        public int Priority;
    }

    /// <summary>
    /// Result for a single file copy
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 8)]
    public struct FileCopyTaskResult
    {
        public int TaskId;
        public int Success;
        public ulong BytesCopied;
        public uint ErrorCode;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string ErrorMessage;

        public bool IsSuccess => Success != 0;
    }

    /// <summary>
    /// Batch copy result summary
    /// </summary>
    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    public struct BatchCopyResult
    {
        public int TotalTasks;
        public int Succeeded;
        public int Failed;
        public ulong TotalBytesCopied;
        public double ElapsedSeconds;
        public double ThroughputMBps;

        public bool IsFullySuccessful => Failed == 0 && TotalTasks > 0;
        
        public string FormattedThroughput => ThroughputMBps > 0 
            ? $"{ThroughputMBps:F1} MB/s" 
            : "N/A";
    }

    /// <summary>
    /// Single file copy result
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 8)]
    public struct FileCopyResult
    {
        public int Success;
        public ulong BytesCopied;
        public uint ErrorCode;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string ErrorMessage;

        public bool IsSuccess => Success != 0;
    }

    /// <summary>
    /// Disk type enumeration
    /// </summary>
    public enum DiskType
    {
        Unknown = 0,
        HDD = 1,
        SSD = 2,
        NVMe = 3,
        Network = 4,
        Removable = 5
    }

    #endregion

    #region Native Imports

    /// <summary>
    /// Low-level P/Invoke declarations for performance functions
    /// </summary>
    internal static class PerformanceNative
    {
        private const string DllName = "OpenWizz.dll";

        // Progress callback delegate
        [UnmanagedFunctionPointer(CallingConvention.StdCall)]
        public delegate void BatchProgressCallback(ref ScanProgress progress);

        // Batch copy progress callback
        [UnmanagedFunctionPointer(CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public delegate void BatchCopyProgressCallback(
            int completedTasks,
            int totalTasks,
            ulong bytesCopied,
            [MarshalAs(UnmanagedType.LPWStr)] string currentFile);

        // =====================================================================
        // Bulk Profile Operations
        // =====================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int CoreApi_GetProfilesBulk(
            IntPtr handle,
            IntPtr profilesBuffer,
            int maxCount,
            out int actualCount);

        // =====================================================================
        // Directory Size Calculation
        // =====================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Performance_CalculateDirectorySize(
            [MarshalAs(UnmanagedType.LPWStr)] string directoryPath,
            out DirectorySizeResult result,
            BatchProgressCallback? progressCallback);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int Performance_CalculateMultipleDirectorySizes(
            IntPtr directoryPaths,
            int pathCount,
            [Out] ulong[] sizes,
            [Out] int[] results);

        // =====================================================================
        // File Enumeration
        // =====================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Performance_EnumerateFiles(
            [MarshalAs(UnmanagedType.LPWStr)] string directoryPath,
            [Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 2)] BatchFileInfo[] files,
            int maxFiles,
            out int actualCount,
            int recursive);

        // =====================================================================
        // Quick File Hash
        // =====================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern ulong Performance_GetFileQuickHash(
            [MarshalAs(UnmanagedType.LPWStr)] string filePath);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int Performance_GetFileQuickHashBatch(
            IntPtr filePaths,
            int fileCount,
            [Out] ulong[] hashes);

        // =====================================================================
        // Progress Management
        // =====================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void Performance_InitProgress(int reportInterval);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int Performance_UpdateProgress(
            int percent,
            ulong bytes,
            ulong files,
            BatchProgressCallback? callback);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void Performance_CancelOperation();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int Performance_IsCancelled();

        // =====================================================================
        // Capability Check
        // =====================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int Performance_GetCapabilities(
            out int version,
            out int capabilities);

        // =====================================================================
        // ITERATION 6: Disk Type Detection
        // =====================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Performance_GetDiskTypeForPath(
            [MarshalAs(UnmanagedType.LPWStr)] string path);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Performance_GetOptimalCopyThreads(
            [MarshalAs(UnmanagedType.LPWStr)] string sourcePath,
            [MarshalAs(UnmanagedType.LPWStr)] string destPath);

        // =====================================================================
        // ITERATION 6: Batch File Copy
        // =====================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int Performance_BatchCopyFiles(
            [In, MarshalAs(UnmanagedType.LPArray)] FileCopyTask[] tasks,
            int taskCount,
            [Out, MarshalAs(UnmanagedType.LPArray)] FileCopyTaskResult[] results,
            out BatchCopyResult summary,
            BatchCopyProgressCallback? progressCallback);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void Performance_CancelBatchCopy();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Performance_CopyFileWithProgress(
            [MarshalAs(UnmanagedType.LPWStr)] string sourcePath,
            [MarshalAs(UnmanagedType.LPWStr)] string destPath,
            out FileCopyResult result,
            BatchCopyProgressCallback? progressCallback);
    }

    #endregion

    #region High-Level Managed Wrappers

    /// <summary>
    /// High-performance directory operations using C++ native code
    /// </summary>
    public static class PerformanceApi
    {
        private static readonly bool _isAvailable;
        private static readonly int _capabilities;
        private static readonly int _version;

        static PerformanceApi()
        {
            try
            {
                int version, caps;
                _isAvailable = PerformanceNative.Performance_GetCapabilities(out version, out caps) != 0;
                _capabilities = caps;
                _version = version;
            }
            catch (DllNotFoundException)
            {
                _isAvailable = false;
                _capabilities = 0;
                _version = 0;
            }
            catch (EntryPointNotFoundException)
            {
                _isAvailable = false;
                _capabilities = 0;
                _version = 0;
            }
        }

        /// <summary>
        /// Check if performance functions are available
        /// </summary>
        public static bool IsAvailable => _isAvailable;

        /// <summary>
        /// Get the native performance module version
        /// </summary>
        public static int Version => _version;

        /// <summary>
        /// Check if specific capability is available
        /// </summary>
        public static bool HasCapability(PerformanceCapabilities capability) =>
            (_capabilities & (int)capability) != 0;

        /// <summary>
        /// Calculate directory size using optimized C++ parallel scanning
        /// Much faster than C# Directory.EnumerateFiles
        /// </summary>
        /// <param name="directoryPath">Path to scan</param>
        /// <param name="progress">Optional progress callback</param>
        /// <param name="cancellationToken">Cancellation token</param>
        /// <returns>Directory size result</returns>
        public static async Task<DirectorySizeResult> CalculateDirectorySizeAsync(
            string directoryPath,
            IProgress<int>? progress = null,
            CancellationToken cancellationToken = default)
        {
            if (!_isAvailable)
            {
                return new DirectorySizeResult 
                { 
                    Success = 0, 
                    ErrorMessage = "Performance API not available" 
                };
            }

            return await Task.Run(() =>
            {
                PerformanceNative.BatchProgressCallback? nativeCallback = null;
                
                if (progress != null)
                {
                    nativeCallback = (ref ScanProgress p) =>
                    {
                        if (!cancellationToken.IsCancellationRequested)
                        {
                            progress.Report(p.PercentComplete);
                        }
                    };
                }

                // Register cancellation
                using var registration = cancellationToken.Register(() =>
                {
                    PerformanceNative.Performance_CancelOperation();
                });

                PerformanceNative.Performance_InitProgress(5);
                
                DirectorySizeResult result;
                PerformanceNative.Performance_CalculateDirectorySize(
                    directoryPath, out result, nativeCallback);

                return result;
            }, cancellationToken);
        }

        /// <summary>
        /// Calculate sizes for multiple directories in parallel
        /// </summary>
        public static async Task<Dictionary<string, ulong>> CalculateMultipleSizesAsync(
            IReadOnlyList<string> directories,
            CancellationToken cancellationToken = default)
        {
            if (!_isAvailable || directories.Count == 0)
            {
                return new Dictionary<string, ulong>();
            }

            return await Task.Run(() =>
            {
                var results = new Dictionary<string, ulong>();
                int count = directories.Count;

                // Allocate native string array
                var handles = new GCHandle[count];
                var ptrs = new IntPtr[count];

                try
                {
                    for (int i = 0; i < count; i++)
                    {
                        var str = directories[i] + '\0';
                        handles[i] = GCHandle.Alloc(str, GCHandleType.Pinned);
                        ptrs[i] = handles[i].AddrOfPinnedObject();
                    }

                    var ptrArray = GCHandle.Alloc(ptrs, GCHandleType.Pinned);
                    
                    try
                    {
                        var sizes = new ulong[count];
                        var success = new int[count];

                        PerformanceNative.Performance_CalculateMultipleDirectorySizes(
                            ptrArray.AddrOfPinnedObject(),
                            count,
                            sizes,
                            success);

                        for (int i = 0; i < count; i++)
                        {
                            if (success[i] != 0)
                            {
                                results[directories[i]] = sizes[i];
                            }
                        }
                    }
                    finally
                    {
                        ptrArray.Free();
                    }
                }
                finally
                {
                    for (int i = 0; i < count; i++)
                    {
                        if (handles[i].IsAllocated)
                        {
                            handles[i].Free();
                        }
                    }
                }

                return results;
            }, cancellationToken);
        }

        /// <summary>
        /// Enumerate files in a directory using optimized C++ code
        /// </summary>
        /// <param name="directoryPath">Path to enumerate</param>
        /// <param name="recursive">Include subdirectories</param>
        /// <param name="maxFiles">Maximum files to return</param>
        /// <returns>List of file information</returns>
        public static IReadOnlyList<BatchFileInfo> EnumerateFiles(
            string directoryPath,
            bool recursive = false,
            int maxFiles = 10000)
        {
            if (!_isAvailable)
            {
                return Array.Empty<BatchFileInfo>();
            }

            var files = new BatchFileInfo[maxFiles];
            int actualCount;

            int result = PerformanceNative.Performance_EnumerateFiles(
                directoryPath,
                files,
                maxFiles,
                out actualCount,
                recursive ? 1 : 0);

            if (result == 0 || actualCount == 0)
            {
                return Array.Empty<BatchFileInfo>();
            }

            if (actualCount < maxFiles)
            {
                Array.Resize(ref files, actualCount);
            }

            return files;
        }

        /// <summary>
        /// Get quick hash for file change detection
        /// Uses file size + modification time, not content
        /// </summary>
        [MethodImpl(MethodImplOptions.AggressiveInlining)]
        public static ulong GetFileQuickHash(string filePath)
        {
            if (!_isAvailable)
            {
                return 0;
            }

            return PerformanceNative.Performance_GetFileQuickHash(filePath);
        }

        /// <summary>
        /// Get quick hashes for multiple files in batch
        /// </summary>
        public static ulong[] GetFileQuickHashBatch(IReadOnlyList<string> filePaths)
        {
            if (!_isAvailable || filePaths.Count == 0)
            {
                return Array.Empty<ulong>();
            }

            int count = filePaths.Count;
            var hashes = new ulong[count];

            // For small batches, just call one by one
            if (count < 10)
            {
                for (int i = 0; i < count; i++)
                {
                    hashes[i] = PerformanceNative.Performance_GetFileQuickHash(filePaths[i]);
                }
                return hashes;
            }

            // For larger batches, use native batch function
            var handles = new GCHandle[count];
            var ptrs = new IntPtr[count];

            try
            {
                for (int i = 0; i < count; i++)
                {
                    var str = filePaths[i] + '\0';
                    handles[i] = GCHandle.Alloc(str, GCHandleType.Pinned);
                    ptrs[i] = handles[i].AddrOfPinnedObject();
                }

                var ptrArray = GCHandle.Alloc(ptrs, GCHandleType.Pinned);
                
                try
                {
                    PerformanceNative.Performance_GetFileQuickHashBatch(
                        ptrArray.AddrOfPinnedObject(),
                        count,
                        hashes);
                }
                finally
                {
                    ptrArray.Free();
                }
            }
            finally
            {
                for (int i = 0; i < count; i++)
                {
                    if (handles[i].IsAllocated)
                    {
                        handles[i].Free();
                    }
                }
            }

            return hashes;
        }

        /// <summary>
        /// Cancel the current operation
        /// </summary>
        public static void CancelOperation()
        {
            if (_isAvailable)
            {
                PerformanceNative.Performance_CancelOperation();
            }
        }
    }

    #endregion

    #region ITERATION 6: File Copy API

    /// <summary>
    /// High-performance file copy operations using native C++ code
    /// </summary>
    public static class FileCopyApi
    {
        /// <summary>
        /// Check if batch copy is available
        /// </summary>
        public static bool IsAvailable => 
            PerformanceApi.IsAvailable && 
            PerformanceApi.HasCapability(PerformanceCapabilities.BatchCopy);

        /// <summary>
        /// Get disk type for a path (SSD, HDD, Network, etc.)
        /// </summary>
        public static DiskType GetDiskType(string path)
        {
            if (!PerformanceApi.IsAvailable) return DiskType.Unknown;
            
            try
            {
                return (DiskType)PerformanceNative.Performance_GetDiskTypeForPath(path);
            }
            catch
            {
                return DiskType.Unknown;
            }
        }

        /// <summary>
        /// Get optimal thread count for copying between two paths
        /// </summary>
        public static int GetOptimalThreadCount(string sourcePath, string destPath)
        {
            if (!PerformanceApi.IsAvailable) return 1;
            
            try
            {
                return PerformanceNative.Performance_GetOptimalCopyThreads(sourcePath, destPath);
            }
            catch
            {
                return 1;
            }
        }

        /// <summary>
        /// Copy multiple files in parallel with progress reporting
        /// </summary>
        public static async Task<BatchCopyResult> CopyFilesAsync(
            IReadOnlyList<(string Source, string Dest)> filePairs,
            IProgress<FileCopyProgress>? progress = null,
            CancellationToken cancellationToken = default)
        {
            if (!IsAvailable || filePairs.Count == 0)
            {
                return new BatchCopyResult { TotalTasks = filePairs.Count, Failed = filePairs.Count };
            }

            return await Task.Run(() =>
            {
                // Prepare tasks
                var tasks = new FileCopyTask[filePairs.Count];
                for (int i = 0; i < filePairs.Count; i++)
                {
                    tasks[i] = new FileCopyTask
                    {
                        SourcePath = filePairs[i].Source,
                        DestPath = filePairs[i].Dest,
                        TaskId = i,
                        Priority = 0
                    };
                }

                var results = new FileCopyTaskResult[filePairs.Count];

                // Setup progress callback
                PerformanceNative.BatchCopyProgressCallback? nativeCallback = null;
                if (progress != null)
                {
                    nativeCallback = (completed, total, bytes, currentFile) =>
                    {
                        if (!cancellationToken.IsCancellationRequested)
                        {
                            progress.Report(new FileCopyProgress
                            {
                                CompletedFiles = completed,
                                TotalFiles = total,
                                BytesCopied = bytes,
                                CurrentFile = currentFile ?? string.Empty,
                                PercentComplete = total > 0 ? (int)(completed * 100 / total) : 0
                            });
                        }
                    };
                }

                // Register cancellation
                using var registration = cancellationToken.Register(() =>
                {
                    PerformanceNative.Performance_CancelBatchCopy();
                });

                // Execute batch copy
                BatchCopyResult summary;
                PerformanceNative.Performance_BatchCopyFiles(
                    tasks,
                    tasks.Length,
                    results,
                    out summary,
                    nativeCallback);

                return summary;
            }, cancellationToken);
        }

        /// <summary>
        /// Copy a single file with progress reporting
        /// </summary>
        public static async Task<FileCopyResult> CopyFileAsync(
            string sourcePath,
            string destPath,
            IProgress<FileCopyProgress>? progress = null,
            CancellationToken cancellationToken = default)
        {
            if (!IsAvailable)
            {
                return new FileCopyResult 
                { 
                    Success = 0, 
                    ErrorMessage = "Performance API not available" 
                };
            }

            return await Task.Run(() =>
            {
                PerformanceNative.BatchCopyProgressCallback? nativeCallback = null;
                if (progress != null)
                {
                    nativeCallback = (completed, total, bytes, currentFile) =>
                    {
                        progress.Report(new FileCopyProgress
                        {
                            CompletedFiles = completed,
                            TotalFiles = total,
                            BytesCopied = bytes,
                            CurrentFile = currentFile ?? string.Empty,
                            PercentComplete = 100
                        });
                    };
                }

                FileCopyResult result;
                PerformanceNative.Performance_CopyFileWithProgress(
                    sourcePath,
                    destPath,
                    out result,
                    nativeCallback);

                return result;
            }, cancellationToken);
        }

        /// <summary>
        /// Cancel any ongoing batch copy operation
        /// </summary>
        public static void CancelBatchCopy()
        {
            if (PerformanceApi.IsAvailable)
            {
                PerformanceNative.Performance_CancelBatchCopy();
            }
        }
    }

    /// <summary>
    /// Progress information for file copy operations
    /// </summary>
    public struct FileCopyProgress
    {
        public int CompletedFiles { get; set; }
        public int TotalFiles { get; set; }
        public ulong BytesCopied { get; set; }
        public string CurrentFile { get; set; }
        public int PercentComplete { get; set; }

        public string FormattedBytes
        {
            get
            {
                const ulong KB = 1024;
                const ulong MB = KB * 1024;
                const ulong GB = MB * 1024;

                return BytesCopied switch
                {
                    >= GB => $"{BytesCopied / (double)GB:F1} GB",
                    >= MB => $"{BytesCopied / (double)MB:F0} MB",
                    >= KB => $"{BytesCopied / (double)KB:F0} KB",
                    _ => $"{BytesCopied} B"
                };
            }
        }
    }

    #endregion

    #region Performance Capability Flags

    /// <summary>
    /// Performance capability flags
    /// </summary>
    [Flags]
    public enum PerformanceCapabilities
    {
        None = 0,
        BulkProfileFetch = 0x01,
        ParallelDirectoryScan = 0x02,
        BatchFileEnumeration = 0x04,
        QuickFileHash = 0x08,
        BatchedProgress = 0x10,
        FastFileCopy = 0x20,
        ParallelFileCopy = 0x40,
        DiskTypeDetection = 0x80,
        BatchCopy = 0x100,
        All = BulkProfileFetch | ParallelDirectoryScan | BatchFileEnumeration | 
              QuickFileHash | BatchedProgress | FastFileCopy | ParallelFileCopy |
              DiskTypeDetection | BatchCopy
    }

    #endregion

    #region Extension Methods for Integration

    /// <summary>
    /// Extension methods for integrating performance API with existing code
    /// </summary>
    public static class PerformanceExtensions
    {
        /// <summary>
        /// Calculate profile size using optimized C++ if available, fallback to C#
        /// </summary>
        public static async Task<long> CalculateSizeOptimizedAsync(
            this UserProfile profile,
            CancellationToken cancellationToken = default)
        {
            if (!PerformanceApi.IsAvailable || string.IsNullOrEmpty(profile.Path))
            {
                // Fallback: use existing C# implementation
                return profile.ProfileSize;
            }

            try
            {
                var result = await PerformanceApi.CalculateDirectorySizeAsync(
                    profile.Path, null, cancellationToken);

                if (result.IsSuccess)
                {
                    return (long)result.TotalSize;
                }
            }
            catch (OperationCanceledException)
            {
                throw;
            }
            catch
            {
                // Fallback on any error
            }

            return profile.ProfileSize;
        }

        /// <summary>
        /// Get files with sizes optimized
        /// </summary>
        public static IReadOnlyList<(string Path, long Size)> GetFilesWithSizes(
            string directoryPath,
            bool recursive = true)
        {
            if (!PerformanceApi.IsAvailable)
            {
                return Array.Empty<(string, long)>();
            }

            var files = PerformanceApi.EnumerateFiles(directoryPath, recursive);
            var result = new List<(string, long)>(files.Count);

            foreach (var file in files)
            {
                if (!file.IsDir)
                {
                    result.Add((file.RelativePath, (long)file.FileSize));
                }
            }

            return result;
        }

        /// <summary>
        /// Check if path is on SSD (supports parallel I/O)
        /// </summary>
        public static bool IsOnSSD(this string path)
        {
            var diskType = FileCopyApi.GetDiskType(path);
            return diskType == DiskType.SSD || diskType == DiskType.NVMe;
        }

        /// <summary>
        /// Check if path is on HDD (avoid parallel I/O)
        /// </summary>
        public static bool IsOnHDD(this string path)
        {
            return FileCopyApi.GetDiskType(path) == DiskType.HDD;
        }
    }

    #endregion
}

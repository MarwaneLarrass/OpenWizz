/*
    Copyright (C) 2026 Sartome

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

using System;
using System.Collections.Generic;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;

namespace OpenWizz.UI.Interop
{
    #region Native Structures - MUST MATCH C++ EXACTLY

    /// <summary>
    /// Folder information from SmartFilter scan
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    public struct NativeFolderInfo
    {
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string Name;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string FullPath;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string RelativePath;
        
        public ulong SizeBytes;
        public ulong FileCount;
        public int IsSelectedInt;
        public int IsAccessibleInt;
        public int IsJunctionInt;
        public int ChildCount;
        
        // Helper properties
        public bool IsSelected => IsSelectedInt != 0;
        public bool IsAccessible => IsAccessibleInt != 0;
        public bool IsJunction => IsJunctionInt != 0;
        
        public string FormattedSize
        {
            get
            {
                const ulong KB = 1024;
                const ulong MB = KB * 1024;
                const ulong GB = MB * 1024;
                
                return SizeBytes switch
                {
                    >= GB => $"{SizeBytes / (double)GB:F1} GB",
                    >= MB => $"{SizeBytes / (double)MB:F0} MB",
                    >= KB => $"{SizeBytes / (double)KB:F0} KB",
                    _ => $"{SizeBytes} B"
                };
            }
        }
    }

    /// <summary>
    /// Scan result statistics from SmartFilter
    /// </summary>
    [StructLayout(LayoutKind.Sequential, Pack = 4)]
    public struct NativeScanResult
    {
        public ulong TotalSizeBytes;
        public ulong SelectedSizeBytes;
        public ulong FileCount;
        public ulong SelectedFileCount;
        public ulong FolderCount;
        public ulong ExcludedCount;
        
        public string TotalSizeFormatted => FormatSize(TotalSizeBytes);
        public string SelectedSizeFormatted => FormatSize(SelectedSizeBytes);
        
        public double SelectedPercent => TotalSizeBytes > 0 
            ? (SelectedSizeBytes * 100.0 / TotalSizeBytes) 
            : 0;
            
        public ulong SavedBytes => TotalSizeBytes - SelectedSizeBytes;
        public string SavedSizeFormatted => FormatSize(SavedBytes);
        
        private static string FormatSize(ulong bytes)
        {
            const ulong KB = 1024;
            const ulong MB = KB * 1024;
            const ulong GB = MB * 1024;
            
            return bytes switch
            {
                >= GB => $"{bytes / (double)GB:F1} GB",
                >= MB => $"{bytes / (double)MB:F0} MB",
                >= KB => $"{bytes / (double)KB:F0} KB",
                _ => $"{bytes} B"
            };
        }
    }

    /// <summary>
    /// Filter profile information
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    public struct NativeFilterProfile
    {
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)]
        public string Name;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string Description;
        
        public int ExcludedFolderCount;
        public int ExcludedExtensionCount;
        public ulong MaxFileSizeBytes;
    }

    /// <summary>
    /// Disk information from DeadDiskRecovery
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    public struct NativeDiskInfo
    {
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 8)]
        public string DriveLetter;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string VolumeLabel;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)]
        public string FileSystem;
        
        public ulong TotalSizeBytes;
        public ulong FreeSpaceBytes;
        public int IsRemovableInt;
        public int HasWindowsInstallInt;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)]
        public string WindowsVersion;
        
        public bool IsRemovable => IsRemovableInt != 0;
        public bool HasWindowsInstall => HasWindowsInstallInt != 0;
        
        public string TotalSizeFormatted => $"{TotalSizeBytes / 1024.0 / 1024.0 / 1024.0:F1} GB";
        public string FreeSpaceFormatted => $"{FreeSpaceBytes / 1024.0 / 1024.0 / 1024.0:F1} GB";
        
        public string DisplayName => string.IsNullOrEmpty(VolumeLabel) 
            ? DriveLetter 
            : $"{VolumeLabel} ({DriveLetter})";
    }

    /// <summary>
    /// Offline profile information from DeadDiskRecovery
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    public struct NativeOfflineProfile
    {
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string Username;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string Sid;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string ProfilePath;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string OriginalPath;
        
        public ulong SizeBytes;
        public int IsAccessibleInt;
        public int HasNtuserDatInt;
        public int HasAppDataInt;
        
        public bool IsAccessible => IsAccessibleInt != 0;
        public bool HasNtuserDat => HasNtuserDatInt != 0;
        public bool HasAppData => HasAppDataInt != 0;
        
        public string SizeFormatted => $"{SizeBytes / 1024.0 / 1024.0:F0} MB";
    }

    /// <summary>
    /// Export result from DeadDiskRecovery
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    public struct NativeOfflineExportResult
    {
        public int SuccessInt;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
        public string Message;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string ArchivePath;
        
        public ulong TotalBytesExported;
        public int FilesExported;
        public int ProfilesExported;
        
        public bool Success => SuccessInt != 0;
    }

    #endregion

    #region Native API Declarations

    /// <summary>
    /// Progress callback delegate for advanced operations
    /// </summary>
    [UnmanagedFunctionPointer(CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public delegate void AdvancedProgressCallback(
        [MarshalAs(UnmanagedType.LPWStr)] string status,
        int percent);

    /// <summary>
    /// Low-level P/Invoke declarations for advanced features
    /// </summary>
    internal static class AdvancedNative
    {
        private const string DllName = "OpenWizz.dll";

        // =====================================================================
        // SmartFilter API
        // =====================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern IntPtr SmartFilter_Create();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void SmartFilter_Destroy(IntPtr handle);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int SmartFilter_ScanProfile(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string profilePath,
            AdvancedProgressCallback? progressCallback);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int SmartFilter_GetFolderCount(IntPtr handle);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int SmartFilter_GetFolder(
            IntPtr handle,
            int index,
            out NativeFolderInfo folderInfo);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int SmartFilter_GetRootInfo(
            IntPtr handle,
            out NativeFolderInfo folderInfo);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int SmartFilter_CalculateSize(
            IntPtr handle,
            out NativeScanResult result);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int SmartFilter_ApplyProfile(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string profileName);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int SmartFilter_ExcludeFolder(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string relativePath);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int SmartFilter_SelectAll(
            IntPtr handle,
            int selected);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int SmartFilter_GetFilterProfile(
            [MarshalAs(UnmanagedType.LPWStr)] string profileName,
            out NativeFilterProfile profile);

        // =====================================================================
        // DeadDiskRecovery API
        // =====================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern IntPtr DeadDiskRecovery_Create();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void DeadDiskRecovery_Destroy(IntPtr handle);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int DeadDiskRecovery_ListDisks(
            IntPtr handle,
            AdvancedProgressCallback? progressCallback);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int DeadDiskRecovery_GetDisk(
            IntPtr handle,
            int index,
            out NativeDiskInfo disk);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int DeadDiskRecovery_ScanProfiles(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string diskRoot,
            AdvancedProgressCallback? progressCallback);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int DeadDiskRecovery_GetProfile(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string diskRoot,
            int index,
            out NativeOfflineProfile profile);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int DeadDiskRecovery_ExportProfile(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string profilePath,
            [MarshalAs(UnmanagedType.LPWStr)] string destinationPath,
            int includeRegistry,
            int includeWiFi,
            out NativeOfflineExportResult result,
            AdvancedProgressCallback? progressCallback);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int DeadDiskRecovery_ValidateWindowsInstall(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string diskRoot);
    }

    #endregion

    #region Managed Wrappers with Proper Resource Management

    /// <summary>
    /// Managed wrapper for SmartFilter with IDisposable pattern
    /// </summary>
    public sealed class ManagedSmartFilter : IDisposable
    {
        private IntPtr _handle;
        private bool _disposed;
        private readonly object _lock = new();

        public ManagedSmartFilter()
        {
            _handle = AdvancedNative.SmartFilter_Create();
            if (_handle == IntPtr.Zero)
            {
                throw new InvalidOperationException("Failed to create SmartFilter instance");
            }
        }

        /// <summary>
        /// Scan a profile directory and build folder tree
        /// </summary>
        /// <param name="profilePath">Path to user profile</param>
        /// <param name="progress">Progress callback</param>
        /// <returns>Number of top-level folders found</returns>
        public int ScanProfile(string profilePath, IProgress<(string Status, int Percent)>? progress = null)
        {
            ThrowIfDisposed();
            ArgumentException.ThrowIfNullOrWhiteSpace(profilePath);

            lock (_lock)
            {
                AdvancedProgressCallback? callback = null;
                if (progress != null)
                {
                    callback = (status, percent) => progress.Report((status, percent));
                }

                return AdvancedNative.SmartFilter_ScanProfile(_handle, profilePath, callback);
            }
        }

        /// <summary>
        /// Scan profile asynchronously
        /// </summary>
        public Task<int> ScanProfileAsync(
            string profilePath,
            IProgress<(string Status, int Percent)>? progress = null,
            CancellationToken cancellationToken = default)
        {
            return Task.Run(() => ScanProfile(profilePath, progress), cancellationToken);
        }

        /// <summary>
        /// Get root folder information
        /// </summary>
        public NativeFolderInfo? GetRootInfo()
        {
            ThrowIfDisposed();

            lock (_lock)
            {
                if (AdvancedNative.SmartFilter_GetRootInfo(_handle, out var info) != 0)
                {
                    return info;
                }
                return null;
            }
        }

        /// <summary>
        /// Get all top-level folders
        /// </summary>
        public List<NativeFolderInfo> GetFolders()
        {
            ThrowIfDisposed();

            lock (_lock)
            {
                var folders = new List<NativeFolderInfo>();
                int count = AdvancedNative.SmartFilter_GetFolderCount(_handle);

                for (int i = 0; i < count; i++)
                {
                    if (AdvancedNative.SmartFilter_GetFolder(_handle, i, out var info) != 0)
                    {
                        folders.Add(info);
                    }
                }

                return folders;
            }
        }

        /// <summary>
        /// Calculate size statistics for current selection
        /// </summary>
        public NativeScanResult? CalculateSize()
        {
            ThrowIfDisposed();

            lock (_lock)
            {
                if (AdvancedNative.SmartFilter_CalculateSize(_handle, out var result) != 0)
                {
                    return result;
                }
                return null;
            }
        }

        /// <summary>
        /// Apply a predefined filter profile
        /// </summary>
        /// <param name="profileName">One of: Minimal, Standard, Complete, NoCache</param>
        public bool ApplyProfile(string profileName)
        {
            ThrowIfDisposed();
            ArgumentException.ThrowIfNullOrWhiteSpace(profileName);

            lock (_lock)
            {
                return AdvancedNative.SmartFilter_ApplyProfile(_handle, profileName) != 0;
            }
        }

        /// <summary>
        /// Exclude a specific folder by relative path
        /// </summary>
        public bool ExcludeFolder(string relativePath)
        {
            ThrowIfDisposed();
            ArgumentException.ThrowIfNullOrWhiteSpace(relativePath);

            lock (_lock)
            {
                return AdvancedNative.SmartFilter_ExcludeFolder(_handle, relativePath) != 0;
            }
        }

        /// <summary>
        /// Select or deselect all folders
        /// </summary>
        public bool SelectAll(bool selected)
        {
            ThrowIfDisposed();

            lock (_lock)
            {
                return AdvancedNative.SmartFilter_SelectAll(_handle, selected ? 1 : 0) != 0;
            }
        }

        /// <summary>
        /// Get information about a filter profile
        /// </summary>
        public static NativeFilterProfile? GetFilterProfile(string profileName)
        {
            if (AdvancedNative.SmartFilter_GetFilterProfile(profileName, out var profile) != 0)
            {
                return profile;
            }
            return null;
        }

        private void ThrowIfDisposed()
        {
            ObjectDisposedException.ThrowIf(_disposed, this);
        }

        public void Dispose()
        {
            if (!_disposed)
            {
                if (_handle != IntPtr.Zero)
                {
                    AdvancedNative.SmartFilter_Destroy(_handle);
                    _handle = IntPtr.Zero;
                }
                _disposed = true;
            }
        }
    }

    /// <summary>
    /// Managed wrapper for DeadDiskRecovery with IDisposable pattern
    /// </summary>
    public sealed class ManagedDeadDiskRecovery : IDisposable
    {
        private IntPtr _handle;
        private bool _disposed;
        private readonly object _lock = new();
        private string? _currentDiskRoot;

        public ManagedDeadDiskRecovery()
        {
            _handle = AdvancedNative.DeadDiskRecovery_Create();
            if (_handle == IntPtr.Zero)
            {
                throw new InvalidOperationException("Failed to create DeadDiskRecovery instance");
            }
        }

        /// <summary>
        /// List all available disks that might contain Windows installations
        /// </summary>
        public List<NativeDiskInfo> ListDisks(IProgress<(string Status, int Percent)>? progress = null)
        {
            ThrowIfDisposed();

            lock (_lock)
            {
                AdvancedProgressCallback? callback = null;
                if (progress != null)
                {
                    callback = (status, percent) => progress.Report((status, percent));
                }

                int count = AdvancedNative.DeadDiskRecovery_ListDisks(_handle, callback);
                var disks = new List<NativeDiskInfo>(count);

                for (int i = 0; i < count; i++)
                {
                    if (AdvancedNative.DeadDiskRecovery_GetDisk(_handle, i, out var disk) != 0)
                    {
                        disks.Add(disk);
                    }
                }

                return disks;
            }
        }

        /// <summary>
        /// List disks asynchronously
        /// </summary>
        public Task<List<NativeDiskInfo>> ListDisksAsync(
            IProgress<(string Status, int Percent)>? progress = null,
            CancellationToken cancellationToken = default)
        {
            return Task.Run(() => ListDisks(progress), cancellationToken);
        }

        /// <summary>
        /// Scan for user profiles on an offline Windows disk
        /// </summary>
        /// <param name="diskRoot">Root path of the disk (e.g., "D:\")</param>
        /// <param name="progress">Progress callback</param>
        /// <returns>List of found profiles</returns>
        public List<NativeOfflineProfile> ScanProfiles(
            string diskRoot,
            IProgress<(string Status, int Percent)>? progress = null)
        {
            ThrowIfDisposed();
            ArgumentException.ThrowIfNullOrWhiteSpace(diskRoot);

            lock (_lock)
            {
                _currentDiskRoot = diskRoot;

                AdvancedProgressCallback? callback = null;
                if (progress != null)
                {
                    callback = (status, percent) => progress.Report((status, percent));
                }

                int count = AdvancedNative.DeadDiskRecovery_ScanProfiles(_handle, diskRoot, callback);
                var profiles = new List<NativeOfflineProfile>(count);

                for (int i = 0; i < count; i++)
                {
                    if (AdvancedNative.DeadDiskRecovery_GetProfile(_handle, diskRoot, i, out var profile) != 0)
                    {
                        profiles.Add(profile);
                    }
                }

                return profiles;
            }
        }

        /// <summary>
        /// Scan profiles asynchronously
        /// </summary>
        public Task<List<NativeOfflineProfile>> ScanProfilesAsync(
            string diskRoot,
            IProgress<(string Status, int Percent)>? progress = null,
            CancellationToken cancellationToken = default)
        {
            return Task.Run(() => ScanProfiles(diskRoot, progress), cancellationToken);
        }

        /// <summary>
        /// Export an offline profile to an archive
        /// </summary>
        public NativeOfflineExportResult ExportProfile(
            string profilePath,
            string destinationPath,
            bool includeRegistry = true,
            bool includeWiFi = true,
            IProgress<(string Status, int Percent)>? progress = null)
        {
            ThrowIfDisposed();
            ArgumentException.ThrowIfNullOrWhiteSpace(profilePath);
            ArgumentException.ThrowIfNullOrWhiteSpace(destinationPath);

            lock (_lock)
            {
                AdvancedProgressCallback? callback = null;
                if (progress != null)
                {
                    callback = (status, percent) => progress.Report((status, percent));
                }

                AdvancedNative.DeadDiskRecovery_ExportProfile(
                    _handle,
                    profilePath,
                    destinationPath,
                    includeRegistry ? 1 : 0,
                    includeWiFi ? 1 : 0,
                    out var result,
                    callback);

                return result;
            }
        }

        /// <summary>
        /// Export profile asynchronously
        /// </summary>
        public Task<NativeOfflineExportResult> ExportProfileAsync(
            string profilePath,
            string destinationPath,
            bool includeRegistry = true,
            bool includeWiFi = true,
            IProgress<(string Status, int Percent)>? progress = null,
            CancellationToken cancellationToken = default)
        {
            return Task.Run(() => ExportProfile(profilePath, destinationPath, includeRegistry, includeWiFi, progress), cancellationToken);
        }

        /// <summary>
        /// Check if a disk contains a valid Windows installation
        /// </summary>
        public bool ValidateWindowsInstall(string diskRoot)
        {
            ThrowIfDisposed();
            ArgumentException.ThrowIfNullOrWhiteSpace(diskRoot);

            lock (_lock)
            {
                return AdvancedNative.DeadDiskRecovery_ValidateWindowsInstall(_handle, diskRoot) != 0;
            }
        }

        private void ThrowIfDisposed()
        {
            ObjectDisposedException.ThrowIf(_disposed, this);
        }

        public void Dispose()
        {
            if (!_disposed)
            {
                if (_handle != IntPtr.Zero)
                {
                    AdvancedNative.DeadDiskRecovery_Destroy(_handle);
                    _handle = IntPtr.Zero;
                }
                _disposed = true;
            }
        }
    }

    #endregion

    #region Managed Data Models

    /// <summary>
    /// Managed folder node for UI binding
    /// </summary>
    public class FolderNode
    {
        public string Name { get; set; } = string.Empty;
        public string FullPath { get; set; } = string.Empty;
        public string RelativePath { get; set; } = string.Empty;
        public ulong SizeBytes { get; set; }
        public ulong FileCount { get; set; }
        public bool IsSelected { get; set; } = true;
        public bool IsAccessible { get; set; } = true;
        public bool IsJunction { get; set; }
        public List<FolderNode> Children { get; set; } = new();

        public string FormattedSize
        {
            get
            {
                const ulong KB = 1024;
                const ulong MB = KB * 1024;
                const ulong GB = MB * 1024;
                
                return SizeBytes switch
                {
                    >= GB => $"{SizeBytes / (double)GB:F1} GB",
                    >= MB => $"{SizeBytes / (double)MB:F0} MB",
                    >= KB => $"{SizeBytes / (double)KB:F0} KB",
                    _ => $"{SizeBytes} B"
                };
            }
        }

        public static FolderNode FromNative(NativeFolderInfo info) => new()
        {
            Name = info.Name ?? string.Empty,
            FullPath = info.FullPath ?? string.Empty,
            RelativePath = info.RelativePath ?? string.Empty,
            SizeBytes = info.SizeBytes,
            FileCount = info.FileCount,
            IsSelected = info.IsSelected,
            IsAccessible = info.IsAccessible,
            IsJunction = info.IsJunction
        };
    }

    /// <summary>
    /// Managed scan result for UI
    /// </summary>
    public class ScanResultInfo
    {
        public ulong TotalSizeBytes { get; set; }
        public ulong SelectedSizeBytes { get; set; }
        public ulong FileCount { get; set; }
        public ulong SelectedFileCount { get; set; }
        public ulong FolderCount { get; set; }
        public ulong ExcludedCount { get; set; }

        public string TotalSizeFormatted => FormatSize(TotalSizeBytes);
        public string SelectedSizeFormatted => FormatSize(SelectedSizeBytes);
        public string SavedSizeFormatted => FormatSize(TotalSizeBytes - SelectedSizeBytes);
        
        public double SelectedPercent => TotalSizeBytes > 0 
            ? (SelectedSizeBytes * 100.0 / TotalSizeBytes) 
            : 0;
        
        public double SavedPercent => TotalSizeBytes > 0
            ? ((TotalSizeBytes - SelectedSizeBytes) * 100.0 / TotalSizeBytes)
            : 0;

        private static string FormatSize(ulong bytes)
        {
            const ulong KB = 1024;
            const ulong MB = KB * 1024;
            const ulong GB = MB * 1024;
            
            return bytes switch
            {
                >= GB => $"{bytes / (double)GB:F1} GB",
                >= MB => $"{bytes / (double)MB:F0} MB",
                >= KB => $"{bytes / (double)KB:F0} KB",
                _ => $"{bytes} B"
            };
        }

        public static ScanResultInfo FromNative(NativeScanResult result) => new()
        {
            TotalSizeBytes = result.TotalSizeBytes,
            SelectedSizeBytes = result.SelectedSizeBytes,
            FileCount = result.FileCount,
            SelectedFileCount = result.SelectedFileCount,
            FolderCount = result.FolderCount,
            ExcludedCount = result.ExcludedCount
        };
    }

    /// <summary>
    /// Managed disk info for UI
    /// </summary>
    public class DiskInfoModel
    {
        public string DriveLetter { get; set; } = string.Empty;
        public string VolumeLabel { get; set; } = string.Empty;
        public string FileSystem { get; set; } = string.Empty;
        public ulong TotalSizeBytes { get; set; }
        public ulong FreeSpaceBytes { get; set; }
        public bool IsRemovable { get; set; }
        public bool HasWindowsInstall { get; set; }
        public string WindowsVersion { get; set; } = string.Empty;

        public string DisplayName => string.IsNullOrEmpty(VolumeLabel) 
            ? DriveLetter 
            : $"{VolumeLabel} ({DriveLetter})";
            
        public string TotalSizeFormatted => $"{TotalSizeBytes / 1024.0 / 1024.0 / 1024.0:F1} GB";
        public string FreeSpaceFormatted => $"{FreeSpaceBytes / 1024.0 / 1024.0 / 1024.0:F1} GB";

        public static DiskInfoModel FromNative(NativeDiskInfo info) => new()
        {
            DriveLetter = info.DriveLetter ?? string.Empty,
            VolumeLabel = info.VolumeLabel ?? string.Empty,
            FileSystem = info.FileSystem ?? string.Empty,
            TotalSizeBytes = info.TotalSizeBytes,
            FreeSpaceBytes = info.FreeSpaceBytes,
            IsRemovable = info.IsRemovable,
            HasWindowsInstall = info.HasWindowsInstall,
            WindowsVersion = info.WindowsVersion ?? string.Empty
        };
    }

    /// <summary>
    /// Managed offline profile for UI
    /// </summary>
    public class OfflineProfileModel
    {
        public string Username { get; set; } = string.Empty;
        public string Sid { get; set; } = string.Empty;
        public string ProfilePath { get; set; } = string.Empty;
        public string OriginalPath { get; set; } = string.Empty;
        public ulong SizeBytes { get; set; }
        public bool IsAccessible { get; set; }
        public bool HasNtuserDat { get; set; }
        public bool HasAppData { get; set; }

        public string SizeFormatted => $"{SizeBytes / 1024.0 / 1024.0:F0} MB";

        public static OfflineProfileModel FromNative(NativeOfflineProfile profile) => new()
        {
            Username = profile.Username ?? string.Empty,
            Sid = profile.Sid ?? string.Empty,
            ProfilePath = profile.ProfilePath ?? string.Empty,
            OriginalPath = profile.OriginalPath ?? string.Empty,
            SizeBytes = profile.SizeBytes,
            IsAccessible = profile.IsAccessible,
            HasNtuserDat = profile.HasNtuserDat,
            HasAppData = profile.HasAppData
        };
    }

    #endregion
}

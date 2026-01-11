using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;
using OpenWizz.UI.Interop;

namespace OpenWizz.UI.Services
{
    // =========================================================================
    // Advanced Export Options
    // =========================================================================

    public class AdvancedExportOptions
    {
        // Basic folders
        public bool IncludeDocuments { get; set; } = true;
        public bool IncludeDesktop { get; set; } = true;
        public bool IncludeDownloads { get; set; } = true;
        public bool IncludePictures { get; set; } = true;
        public bool IncludeVideos { get; set; } = true;
        public bool IncludeMusic { get; set; } = true;
        public bool IncludeFavorites { get; set; } = true;

        // AppData
        public bool IncludeAppDataRoaming { get; set; } = true;
        public bool IncludeAppDataLocal { get; set; } = true;
        public bool IncludeAppDataLocalLow { get; set; } = true;

        // Special folders
        public bool IncludeContacts { get; set; } = true;
        public bool IncludeSavedGames { get; set; } = true;
        public bool IncludeLinks { get; set; } = true;
        public bool IncludeSearches { get; set; } = true;
        public bool IncludeOneDrive { get; set; } = true;

        // Developer folders
        public bool IncludeSourceCode { get; set; } = true;
        public bool IncludeHiddenFolders { get; set; } = true;
        public bool IncludeVendorFolders { get; set; } = true;

        // Registry
        public bool IncludeRegistry { get; set; } = true;

        // System essentials
        public bool IncludeDrivers { get; set; } = false;
        public bool IncludeProductKeys { get; set; } = true;
        public bool IncludeWiFiProfiles { get; set; } = true;

        // Smart filtering
        public bool UseSmartFilter { get; set; } = false;
        public string FilterProfileName { get; set; } = "Standard";
        public List<string> ExcludedPaths { get; set; } = new();
        public List<string> ExcludedExtensions { get; set; } = new();
        public long MaxFileSizeBytes { get; set; } = 0;

        // Archive options
        public bool CompressOutput { get; set; } = true;
        public string Password { get; set; } = string.Empty;
    }

    // =========================================================================
    // Advanced Import Options
    // =========================================================================

    public class AdvancedImportOptions
    {
        public bool RestoreDocuments { get; set; } = true;
        public bool RestoreDesktop { get; set; } = true;
        public bool RestoreDownloads { get; set; } = true;
        public bool RestoreAppData { get; set; } = true;
        public bool RestoreRegistry { get; set; } = false;
        public bool OverwriteExisting { get; set; } = false;
        public bool RepairAppX { get; set; } = true;
        public string Password { get; set; } = string.Empty;
    }

    // =========================================================================
    // Smart Filter Models (keep for backward compatibility)
    // =========================================================================

    public class FolderNode
    {
        public string Name { get; set; } = string.Empty;
        public string FullPath { get; set; } = string.Empty;
        public string RelativePath { get; set; } = string.Empty;
        public long SizeBytes { get; set; }
        public int FileCount { get; set; }
        public bool IsSelected { get; set; } = true;
        public bool IsExpanded { get; set; }
        public bool IsAccessible { get; set; } = true;
        public bool IsJunction { get; set; }
        public List<FolderNode> Children { get; set; } = new();

        public string FormattedSize
        {
            get
            {
                if (SizeBytes < 1024) return $"{SizeBytes} B";
                if (SizeBytes < 1024 * 1024) return $"{SizeBytes / 1024} KB";
                if (SizeBytes < 1024 * 1024 * 1024) return $"{SizeBytes / 1024 / 1024} MB";
                return $"{SizeBytes / 1024.0 / 1024.0 / 1024.0:F1} GB";
            }
        }
    }

    public class FilterProfile
    {
        public string Name { get; set; } = string.Empty;
        public string Description { get; set; } = string.Empty;
        public List<string> ExcludedFolders { get; set; } = new();
        public List<string> ExcludedExtensions { get; set; } = new();
        public long MaxFileSizeBytes { get; set; }
    }

    public class ScanResult
    {
        public long TotalSizeBytes { get; set; }
        public long SelectedSizeBytes { get; set; }
        public int FileCount { get; set; }
        public int SelectedFileCount { get; set; }
        public int FolderCount { get; set; }
        public int ExcludedCount { get; set; }

        public string FormattedTotalSize => FormatSize(TotalSizeBytes);
        public string FormattedSelectedSize => FormatSize(SelectedSizeBytes);

        private static string FormatSize(long bytes)
        {
            if (bytes < 1024) return $"{bytes} B";
            if (bytes < 1024 * 1024) return $"{bytes / 1024} KB";
            if (bytes < 1024 * 1024 * 1024) return $"{bytes / 1024 / 1024} MB";
            return $"{bytes / 1024.0 / 1024.0 / 1024.0:F1} GB";
        }
    }

    // =========================================================================
    // System Essentials Models
    // =========================================================================

    public class ProductKey
    {
        public string Product { get; set; } = string.Empty;
        public string Key { get; set; } = string.Empty;
        public string Source { get; set; } = string.Empty;
        public string Edition { get; set; } = string.Empty;
        public bool IsValid { get; set; }
    }

    public class DriverInfo
    {
        public string ProviderName { get; set; } = string.Empty;
        public string Description { get; set; } = string.Empty;
        public string ClassName { get; set; } = string.Empty;
        public string Version { get; set; } = string.Empty;
        public bool IsInbox { get; set; }
    }

    public class AppXInfo
    {
        public string PackageName { get; set; } = string.Empty;
        public string Version { get; set; } = string.Empty;
        public string InstallLocation { get; set; } = string.Empty;
        public bool IsFramework { get; set; }
        public bool IsRegistered { get; set; }
    }

    // =========================================================================
    // Forensic Mode Models (keep for backward compatibility)
    // =========================================================================

    public class DiskInfo
    {
        public string DriveLetter { get; set; } = string.Empty;
        public string VolumeLabel { get; set; } = string.Empty;
        public string FileSystem { get; set; } = string.Empty;
        public long TotalSizeBytes { get; set; }
        public long FreeSpaceBytes { get; set; }
        public bool IsRemovable { get; set; }
        public bool HasWindowsInstall { get; set; }
        public string WindowsVersion { get; set; } = string.Empty;

        public string FormattedSize => $"{TotalSizeBytes / 1024.0 / 1024.0 / 1024.0:F1} GB";
        public string FormattedFreeSpace => $"{FreeSpaceBytes / 1024.0 / 1024.0 / 1024.0:F1} GB";
    }

    public class OfflineProfile
    {
        public string Username { get; set; } = string.Empty;
        public string Sid { get; set; } = string.Empty;
        public string ProfilePath { get; set; } = string.Empty;
        public string OriginalPath { get; set; } = string.Empty;
        public long SizeBytes { get; set; }
        public bool IsAccessible { get; set; } = true;
        public bool HasNtuserDat { get; set; }
        public bool HasAppData { get; set; }

        public string FormattedSize => $"{SizeBytes / 1024.0 / 1024.0:F0} MB";
    }

    // =========================================================================
    // P2P Transfer Models
    // =========================================================================

    public class P2PConfig
    {
        public string BindIP { get; set; } = "0.0.0.0";
        public int Port { get; set; } = 58888;
        public string Password { get; set; } = string.Empty;
        public bool UseTLS { get; set; }
    }

    public class P2PProgress
    {
        public long BytesSent { get; set; }
        public long BytesReceived { get; set; }
        public long BytesTotal { get; set; }
        public int FilesTransferred { get; set; }
        public int FilesTotal { get; set; }
        public double SpeedMBps { get; set; }
        public string CurrentFile { get; set; } = string.Empty;
        public string Status { get; set; } = string.Empty;
        public int PercentComplete { get; set; }
        public bool IsRunning { get; set; }

        public string FormattedSpeed => $"{SpeedMBps:F1} MB/s";
        public string FormattedProgress => $"{BytesSent / 1024.0 / 1024.0:F1} / {BytesTotal / 1024.0 / 1024.0:F1} MB";
    }

    public class P2PResult
    {
        public bool Success { get; set; }
        public string Message { get; set; } = string.Empty;
        public long BytesTransferred { get; set; }
        public int FilesTransferred { get; set; }
        public double ElapsedSeconds { get; set; }
        public double AverageSpeedMBps { get; set; }
    }

    // =========================================================================
    // Extended Core API Service Interface
    // =========================================================================

    public interface IAdvancedCoreApiService : ICoreApiService
    {
        // Smart Filter
        FolderNode ScanProfileForFilter(string profilePath);
        ScanResult CalculateSelectedSize(FolderNode root);
        List<FilterProfile> GetFilterProfiles();

        // System Essentials
        List<ProductKey> ExtractProductKeys();
        List<DriverInfo> GetInstalledDrivers();
        bool ExportDrivers(string outputFolder);
        bool RepairAppXApps();
        List<AppXInfo> GetInstalledApps();

        // Forensic Mode
        List<DiskInfo> ListAvailableDisks();
        List<OfflineProfile> ScanOfflineProfiles(string diskRoot);
        OperationResult ExportOfflineProfile(OfflineProfile profile, string destinationPath);

        // P2P Transfer
        bool StartP2PServer(P2PConfig config);
        void StopP2PServer();
        bool IsP2PServerRunning { get; }
        string GetServerConnectionString();
        bool ConnectToP2PServer(string serverIP, int port, string password);
        void DisconnectP2PServer();
        OperationResult SendProfileP2P(string username, string profilePath, IProgress<P2PProgress>? progress = null);
        OperationResult ReceiveProfileP2P(string targetPath, IProgress<P2PProgress>? progress = null);
    }

    // =========================================================================
    // REAL Implementation using C++ native code
    // =========================================================================

    /// <summary>
    /// Real implementation of IAdvancedCoreApiService using native C++ exports
    /// </summary>
    public class RealAdvancedCoreApiService : CoreApiService, IAdvancedCoreApiService
    {
        private ManagedSmartFilter? _smartFilter;
        private ManagedDeadDiskRecovery? _deadDiskRecovery;
        private readonly object _filterLock = new();
        private readonly object _recoveryLock = new();
        
        public bool IsP2PServerRunning { get; private set; }

        // =====================================================================
        // SmartFilter - Real Implementation
        // =====================================================================

        public FolderNode ScanProfileForFilter(string profilePath)
        {
            return ScanProfileForFilterAsync(profilePath, null).GetAwaiter().GetResult();
        }

        public async Task<FolderNode> ScanProfileForFilterAsync(
            string profilePath, 
            IProgress<(string Status, int Percent)>? progress = null,
            CancellationToken cancellationToken = default)
        {
            lock (_filterLock)
            {
                _smartFilter?.Dispose();
                _smartFilter = new ManagedSmartFilter();
            }

            return await Task.Run(() =>
            {
                try
                {
                    int folderCount = _smartFilter.ScanProfile(profilePath, progress);
                    
                    if (folderCount < 0)
                    {
                        return new FolderNode
                        {
                            Name = System.IO.Path.GetFileName(profilePath),
                            FullPath = profilePath,
                            IsAccessible = false
                        };
                    }

                    // Get root info
                    var rootInfo = _smartFilter.GetRootInfo();
                    if (!rootInfo.HasValue)
                    {
                        return new FolderNode { Name = "Error", IsAccessible = false };
                    }

                    var root = ConvertToFolderNode(rootInfo.Value);
                    
                    // Get children
                    var folders = _smartFilter.GetFolders();
                    foreach (var folder in folders)
                    {
                        root.Children.Add(ConvertToFolderNode(folder));
                    }

                    return root;
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"ScanProfileForFilter error: {ex.Message}");
                    return new FolderNode
                    {
                        Name = System.IO.Path.GetFileName(profilePath),
                        FullPath = profilePath,
                        IsAccessible = false
                    };
                }
            }, cancellationToken);
        }

        private static FolderNode ConvertToFolderNode(NativeFolderInfo info)
        {
            return new FolderNode
            {
                Name = info.Name ?? string.Empty,
                FullPath = info.FullPath ?? string.Empty,
                RelativePath = info.RelativePath ?? string.Empty,
                SizeBytes = (long)info.SizeBytes,
                FileCount = (int)info.FileCount,
                IsSelected = info.IsSelected,
                IsAccessible = info.IsAccessible,
                IsJunction = info.IsJunction
            };
        }

        public ScanResult CalculateSelectedSize(FolderNode root)
        {
            if (_smartFilter == null)
            {
                return CalculateSelectedSizeLocal(root);
            }

            try
            {
                var result = _smartFilter.CalculateSize();
                if (result.HasValue)
                {
                    return new ScanResult
                    {
                        TotalSizeBytes = (long)result.Value.TotalSizeBytes,
                        SelectedSizeBytes = (long)result.Value.SelectedSizeBytes,
                        FileCount = (int)result.Value.FileCount,
                        SelectedFileCount = (int)result.Value.SelectedFileCount,
                        FolderCount = (int)result.Value.FolderCount,
                        ExcludedCount = (int)result.Value.ExcludedCount
                    };
                }
            }
            catch { }

            return CalculateSelectedSizeLocal(root);
        }

        private ScanResult CalculateSelectedSizeLocal(FolderNode root)
        {
            long totalSize = 0;
            long selectedSize = 0;
            int fileCount = 0;
            int selectedFileCount = 0;
            int folderCount = 0;
            int excludedCount = 0;

            void CalculateRecursive(FolderNode node)
            {
                folderCount++;
                totalSize += node.SizeBytes;
                fileCount += node.FileCount;

                if (node.IsSelected && !node.IsJunction)
                {
                    selectedSize += node.SizeBytes;
                    selectedFileCount += node.FileCount;
                }
                else
                {
                    excludedCount++;
                }

                foreach (var child in node.Children)
                {
                    CalculateRecursive(child);
                }
            }

            CalculateRecursive(root);

            return new ScanResult
            {
                TotalSizeBytes = totalSize,
                SelectedSizeBytes = selectedSize,
                FileCount = fileCount,
                SelectedFileCount = selectedFileCount,
                FolderCount = folderCount,
                ExcludedCount = excludedCount
            };
        }

        /// <summary>
        /// Apply a filter profile to the current scan
        /// </summary>
        public bool ApplyFilterProfile(string profileName)
        {
            if (_smartFilter == null) return false;
            
            try
            {
                return _smartFilter.ApplyProfile(profileName);
            }
            catch
            {
                return false;
            }
        }

        /// <summary>
        /// Exclude a specific folder
        /// </summary>
        public bool ExcludeFolder(string relativePath)
        {
            if (_smartFilter == null) return false;
            
            try
            {
                return _smartFilter.ExcludeFolder(relativePath);
            }
            catch
            {
                return false;
            }
        }

        public List<FilterProfile> GetFilterProfiles()
        {
            var profiles = new List<FilterProfile>();
            
            string[] profileNames = { "Minimal", "Standard", "Complete", "NoCache" };
            
            foreach (var name in profileNames)
            {
                try
                {
                    var native = ManagedSmartFilter.GetFilterProfile(name);
                    if (native.HasValue)
                    {
                        profiles.Add(new FilterProfile
                        {
                            Name = native.Value.Name ?? name,
                            Description = native.Value.Description ?? string.Empty,
                            MaxFileSizeBytes = (long)native.Value.MaxFileSizeBytes
                        });
                    }
                }
                catch
                {
                    // Use fallback profiles
                    profiles.Add(name switch
                    {
                        "Minimal" => new FilterProfile { Name = "Minimal", Description = "Documents and settings only", MaxFileSizeBytes = 500L * 1024 * 1024 },
                        "Standard" => new FilterProfile { Name = "Standard", Description = "All documents, no large media", MaxFileSizeBytes = 2L * 1024 * 1024 * 1024 },
                        "Complete" => new FilterProfile { Name = "Complete", Description = "Everything except games", MaxFileSizeBytes = 0 },
                        _ => new FilterProfile { Name = "No Cache", Description = "Everything except temp/cache", MaxFileSizeBytes = 0 }
                    });
                }
            }

            return profiles;
        }

        // =====================================================================
        // DeadDiskRecovery - Real Implementation
        // =====================================================================

        public List<DiskInfo> ListAvailableDisks()
        {
            return ListAvailableDisksAsync(null).GetAwaiter().GetResult();
        }

        public async Task<List<DiskInfo>> ListAvailableDisksAsync(
            IProgress<(string Status, int Percent)>? progress = null,
            CancellationToken cancellationToken = default)
        {
            EnsureDeadDiskRecovery();

            return await Task.Run(() =>
            {
                try
                {
                    var nativeDisks = _deadDiskRecovery!.ListDisks(progress);
                    var disks = new List<DiskInfo>(nativeDisks.Count);

                    foreach (var nd in nativeDisks)
                    {
                        disks.Add(new DiskInfo
                        {
                            DriveLetter = nd.DriveLetter ?? string.Empty,
                            VolumeLabel = nd.VolumeLabel ?? string.Empty,
                            FileSystem = nd.FileSystem ?? string.Empty,
                            TotalSizeBytes = (long)nd.TotalSizeBytes,
                            FreeSpaceBytes = (long)nd.FreeSpaceBytes,
                            IsRemovable = nd.IsRemovable,
                            HasWindowsInstall = nd.HasWindowsInstall,
                            WindowsVersion = nd.WindowsVersion ?? string.Empty
                        });
                    }

                    return disks;
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"ListAvailableDisks error: {ex.Message}");
                    return FallbackListDisks();
                }
            }, cancellationToken);
        }

        private List<DiskInfo> FallbackListDisks()
        {
            var disks = new List<DiskInfo>();

            foreach (var drive in System.IO.DriveInfo.GetDrives())
            {
                if (drive.DriveType == System.IO.DriveType.Fixed || drive.DriveType == System.IO.DriveType.Removable)
                {
                    try
                    {
                        disks.Add(new DiskInfo
                        {
                            DriveLetter = drive.Name.TrimEnd('\\'),
                            VolumeLabel = drive.VolumeLabel,
                            FileSystem = drive.DriveFormat,
                            TotalSizeBytes = drive.TotalSize,
                            FreeSpaceBytes = drive.AvailableFreeSpace,
                            IsRemovable = drive.DriveType == System.IO.DriveType.Removable,
                            HasWindowsInstall = System.IO.Directory.Exists(System.IO.Path.Combine(drive.Name, "Windows"))
                        });
                    }
                    catch { }
                }
            }

            return disks;
        }

        public List<OfflineProfile> ScanOfflineProfiles(string diskRoot)
        {
            return ScanOfflineProfilesAsync(diskRoot, null).GetAwaiter().GetResult();
        }

        public async Task<List<OfflineProfile>> ScanOfflineProfilesAsync(
            string diskRoot,
            IProgress<(string Status, int Percent)>? progress = null,
            CancellationToken cancellationToken = default)
        {
            EnsureDeadDiskRecovery();

            return await Task.Run(() =>
            {
                try
                {
                    var nativeProfiles = _deadDiskRecovery!.ScanProfiles(diskRoot, progress);
                    var profiles = new List<OfflineProfile>(nativeProfiles.Count);

                    foreach (var np in nativeProfiles)
                    {
                        profiles.Add(new OfflineProfile
                        {
                            Username = np.Username ?? string.Empty,
                            Sid = np.Sid ?? string.Empty,
                            ProfilePath = np.ProfilePath ?? string.Empty,
                            OriginalPath = np.OriginalPath ?? string.Empty,
                            SizeBytes = (long)np.SizeBytes,
                            IsAccessible = np.IsAccessible,
                            HasNtuserDat = np.HasNtuserDat,
                            HasAppData = np.HasAppData
                        });
                    }

                    return profiles;
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"ScanOfflineProfiles error: {ex.Message}");
                    return FallbackScanProfiles(diskRoot);
                }
            }, cancellationToken);
        }

        private List<OfflineProfile> FallbackScanProfiles(string diskRoot)
        {
            var profiles = new List<OfflineProfile>();
            var usersPath = System.IO.Path.Combine(diskRoot, "Users");

            if (!System.IO.Directory.Exists(usersPath)) return profiles;

            foreach (var dir in System.IO.Directory.GetDirectories(usersPath))
            {
                var username = System.IO.Path.GetFileName(dir);
                if (username == "Public" || username == "Default" || username == "Default User" || username == "All Users")
                    continue;

                var ntuserPath = System.IO.Path.Combine(dir, "NTUSER.DAT");
                if (System.IO.File.Exists(ntuserPath))
                {
                    profiles.Add(new OfflineProfile
                    {
                        Username = username,
                        ProfilePath = dir,
                        OriginalPath = $"C:\\Users\\{username}",
                        HasNtuserDat = true,
                        HasAppData = System.IO.Directory.Exists(System.IO.Path.Combine(dir, "AppData"))
                    });
                }
            }

            return profiles;
        }

        public OperationResult ExportOfflineProfile(OfflineProfile profile, string destinationPath)
        {
            return ExportOfflineProfileAsync(profile, destinationPath, true, true, null).GetAwaiter().GetResult();
        }

        public async Task<OperationResult> ExportOfflineProfileAsync(
            OfflineProfile profile,
            string destinationPath,
            bool includeRegistry = true,
            bool includeWiFi = true,
            IProgress<(string Status, int Percent)>? progress = null,
            CancellationToken cancellationToken = default)
        {
            EnsureDeadDiskRecovery();

            return await Task.Run(() =>
            {
                try
                {
                    var result = _deadDiskRecovery!.ExportProfile(
                        profile.ProfilePath,
                        destinationPath,
                        includeRegistry,
                        includeWiFi,
                        progress);

                    return new OperationResult
                    {
                        Success = result.Success,
                        ErrorMessage = result.Success ? string.Empty : (result.Message ?? "Export failed")
                    };
                }
                catch (Exception ex)
                {
                    return OperationResult.Failed($"Export failed: {ex.Message}");
                }
            }, cancellationToken);
        }

        private void EnsureDeadDiskRecovery()
        {
            lock (_recoveryLock)
            {
                _deadDiskRecovery ??= new ManagedDeadDiskRecovery();
            }
        }

        // =====================================================================
        // System Essentials - Placeholder (future implementation)
        // =====================================================================

        public List<ProductKey> ExtractProductKeys()
        {
            // TODO: Implement via SystemEssentials C++ module
            return new List<ProductKey>
            {
                new() { Product = "Feature not yet implemented", Key = "N/A", IsValid = false }
            };
        }

        public List<DriverInfo> GetInstalledDrivers()
        {
            // TODO: Implement via SystemEssentials C++ module
            return new List<DriverInfo>();
        }

        public bool ExportDrivers(string outputFolder)
        {
            // TODO: Implement via SystemEssentials C++ module
            return false;
        }

        public bool RepairAppXApps()
        {
            // TODO: Implement via SystemEssentials C++ module
            return false;
        }

        public List<AppXInfo> GetInstalledApps()
        {
            // TODO: Implement via SystemEssentials C++ module
            return new List<AppXInfo>();
        }

        // =====================================================================
        // P2P Transfer - Placeholder (Phase 2)
        // =====================================================================

        public bool StartP2PServer(P2PConfig config)
        {
            // TODO: Phase 2 implementation
            IsP2PServerRunning = false;
            return false;
        }

        public void StopP2PServer()
        {
            IsP2PServerRunning = false;
        }

        public string GetServerConnectionString()
        {
            return "Not implemented";
        }

        public bool ConnectToP2PServer(string serverIP, int port, string password)
        {
            return false;
        }

        public void DisconnectP2PServer() { }

        public OperationResult SendProfileP2P(string username, string profilePath, IProgress<P2PProgress>? progress = null)
        {
            return OperationResult.Failed("P2P not implemented");
        }

        public OperationResult ReceiveProfileP2P(string targetPath, IProgress<P2PProgress>? progress = null)
        {
            return OperationResult.Failed("P2P not implemented");
        }

        // =====================================================================
        // Cleanup
        // =====================================================================

        public override void Dispose()
        {
            lock (_filterLock)
            {
                _smartFilter?.Dispose();
                _smartFilter = null;
            }

            lock (_recoveryLock)
            {
                _deadDiskRecovery?.Dispose();
                _deadDiskRecovery = null;
            }

            base.Dispose();
        }
    }

    // =========================================================================
    // Mock Implementation for UI Testing (keep for backward compatibility)
    // =========================================================================

    public class MockAdvancedCoreApiService : CoreApiService, IAdvancedCoreApiService
    {
        public bool IsP2PServerRunning { get; private set; }

        public FolderNode ScanProfileForFilter(string profilePath)
        {
            // Mock implementation
            return new FolderNode
            {
                Name = System.IO.Path.GetFileName(profilePath),
                FullPath = profilePath,
                SizeBytes = 1024L * 1024 * 1024 * 5, // 5 GB mock
                FileCount = 10000,
                IsSelected = true,
                Children = new List<FolderNode>
                {
                    new() { Name = "Desktop", SizeBytes = 1024L * 1024 * 100, FileCount = 50, IsSelected = true },
                    new() { Name = "Documents", SizeBytes = 1024L * 1024 * 500, FileCount = 200, IsSelected = true },
                    new() { Name = "Downloads", SizeBytes = 1024L * 1024 * 1024 * 2, FileCount = 100, IsSelected = false },
                    new() { Name = "Pictures", SizeBytes = 1024L * 1024 * 800, FileCount = 500, IsSelected = true },
                    new() { Name = "Videos", SizeBytes = 1024L * 1024 * 1024 * 1, FileCount = 20, IsSelected = false },
                    new() { Name = "AppData", SizeBytes = 1024L * 1024 * 1024 * 1, FileCount = 5000, IsSelected = true },
                }
            };
        }

        public ScanResult CalculateSelectedSize(FolderNode root)
        {
            long totalSize = 0;
            long selectedSize = 0;
            int fileCount = 0;
            int selectedFileCount = 0;

            void CalculateRecursive(FolderNode node)
            {
                totalSize += node.SizeBytes;
                fileCount += node.FileCount;

                if (node.IsSelected)
                {
                    selectedSize += node.SizeBytes;
                    selectedFileCount += node.FileCount;
                }

                foreach (var child in node.Children)
                {
                    CalculateRecursive(child);
                }
            }

            CalculateRecursive(root);

            return new ScanResult
            {
                TotalSizeBytes = totalSize,
                SelectedSizeBytes = selectedSize,
                FileCount = fileCount,
                SelectedFileCount = selectedFileCount
            };
        }

        public List<FilterProfile> GetFilterProfiles()
        {
            return new List<FilterProfile>
            {
                new() { Name = "Minimal", Description = "Documents and settings only", MaxFileSizeBytes = 500L * 1024 * 1024 },
                new() { Name = "Standard", Description = "All documents, no large media", MaxFileSizeBytes = 2L * 1024 * 1024 * 1024 },
                new() { Name = "Complete", Description = "Everything except games", MaxFileSizeBytes = 0 },
                new() { Name = "No Cache", Description = "Everything except temp/cache", MaxFileSizeBytes = 0 }
            };
        }

        public List<ProductKey> ExtractProductKeys()
        {
            return new List<ProductKey>
            {
                new() { Product = "Windows 11 Pro", Key = "XXXXX-XXXXX-XXXXX-XXXXX-XXXXX", Source = "Registry", IsValid = true },
                new() { Product = "Microsoft Office 2021", Key = "XXXXX-XXXXX-XXXXX-XXXXX-XXXXX", Source = "Registry", IsValid = true }
            };
        }

        public List<DriverInfo> GetInstalledDrivers()
        {
            return new List<DriverInfo>
            {
                new() { ProviderName = "Intel", Description = "Intel UHD Graphics 620", ClassName = "Display", IsInbox = false },
                new() { ProviderName = "Realtek", Description = "Realtek High Definition Audio", ClassName = "Audio", IsInbox = false },
                new() { ProviderName = "Microsoft", Description = "Microsoft Basic Display", ClassName = "Display", IsInbox = true }
            };
        }

        public bool ExportDrivers(string outputFolder) => true;

        public bool RepairAppXApps() => true;

        public List<AppXInfo> GetInstalledApps()
        {
            return new List<AppXInfo>
            {
                new() { PackageName = "Microsoft.WindowsCalculator", Version = "11.0.0.0", IsRegistered = true },
                new() { PackageName = "Microsoft.Windows.Photos", Version = "2023.0.0.0", IsRegistered = true },
                new() { PackageName = "Microsoft.WindowsStore", Version = "22000.0.0.0", IsRegistered = true }
            };
        }

        public List<DiskInfo> ListAvailableDisks()
        {
            var disks = new List<DiskInfo>();

            foreach (var drive in System.IO.DriveInfo.GetDrives())
            {
                if (drive.DriveType == System.IO.DriveType.Fixed || drive.DriveType == System.IO.DriveType.Removable)
                {
                    try
                    {
                        disks.Add(new DiskInfo
                        {
                            DriveLetter = drive.Name.TrimEnd('\\'),
                            VolumeLabel = drive.VolumeLabel,
                            FileSystem = drive.DriveFormat,
                            TotalSizeBytes = drive.TotalSize,
                            FreeSpaceBytes = drive.AvailableFreeSpace,
                            IsRemovable = drive.DriveType == System.IO.DriveType.Removable,
                            HasWindowsInstall = System.IO.Directory.Exists(System.IO.Path.Combine(drive.Name, "Windows"))
                        });
                    }
                    catch { }
                }
            }

            return disks;
        }

        public List<OfflineProfile> ScanOfflineProfiles(string diskRoot)
        {
            var profiles = new List<OfflineProfile>();
            var usersPath = System.IO.Path.Combine(diskRoot, "Users");

            if (!System.IO.Directory.Exists(usersPath)) return profiles;

            foreach (var dir in System.IO.Directory.GetDirectories(usersPath))
            {
                var username = System.IO.Path.GetFileName(dir);
                if (username == "Public" || username == "Default" || username == "Default User" || username == "All Users")
                    continue;

                var ntuserPath = System.IO.Path.Combine(dir, "NTUSER.DAT");
                if (System.IO.File.Exists(ntuserPath))
                {
                    profiles.Add(new OfflineProfile
                    {
                        Username = username,
                        ProfilePath = dir,
                        OriginalPath = $"C:\\Users\\{username}",
                        HasNtuserDat = true,
                        HasAppData = System.IO.Directory.Exists(System.IO.Path.Combine(dir, "AppData")),
                        SizeBytes = 1024L * 1024 * 500 // Mock
                    });
                }
            }

            return profiles;
        }

        public OperationResult ExportOfflineProfile(OfflineProfile profile, string destinationPath)
        {
            return new OperationResult { Success = true };
        }

        public bool StartP2PServer(P2PConfig config)
        {
            IsP2PServerRunning = true;
            return true;
        }

        public void StopP2PServer()
        {
            IsP2PServerRunning = false;
        }

        public string GetServerConnectionString()
        {
            return "192.168.1.100:58888";
        }

        public bool ConnectToP2PServer(string serverIP, int port, string password)
        {
            return true;
        }

        public void DisconnectP2PServer() { }

        public OperationResult SendProfileP2P(string username, string profilePath, IProgress<P2PProgress>? progress = null)
        {
            return new OperationResult { Success = true };
        }

        public OperationResult ReceiveProfileP2P(string targetPath, IProgress<P2PProgress>? progress = null)
        {
            return new OperationResult { Success = true };
        }
    }
}

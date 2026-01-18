// ============================================================================
// AdvancedModels.cs - Advanced API Models and Options
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================
using System.Collections.Generic;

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
        public List<string> ExcludedPaths { get; set; } = [];
        public List<string> ExcludedExtensions { get; set; } = [];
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
    // Smart Filter Models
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
        public List<FolderNode> Children { get; set; } = [];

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
        public List<string> ExcludedFolders { get; set; } = [];
        public List<string> ExcludedExtensions { get; set; } = [];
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
    // Forensic Mode Models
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
}

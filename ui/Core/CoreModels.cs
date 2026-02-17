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

namespace OpenWizz.Core;

#region Profile Models

/// <summary>
/// Represents the status of a user profile
/// </summary>
public enum ProfileState
{
    Unknown,
    Active,         // Currently logged in
    Loaded,         // Profile hive is loaded
    Available,      // Ready for migration
    Locked,         // Files are locked
    Corrupted,      // Profile appears damaged
    SystemProfile   // System account, not migratable
}

/// <summary>
/// Represents a discovered user profile
/// </summary>
public sealed record ProfileInfo
{
    public required string Username { get; init; }
    public required string ProfilePath { get; init; }
    public required string Sid { get; init; }
    public ProfileState State { get; init; } = ProfileState.Unknown;
    public bool IsDomainAccount { get; init; }
    public bool IsSystemProfile { get; init; }
    public long SizeBytes { get; init; }
    public DateTime LastModified { get; init; }
    public string? DomainName { get; init; }
    
    /// <summary>
    /// Full account name (DOMAIN\Username or .\Username)
    /// </summary>
    public string FullAccountName => IsDomainAccount && !string.IsNullOrEmpty(DomainName)
        ? $"{DomainName}\\{Username}"
        : Username;
}

/// <summary>
/// Options for profile scanning
/// </summary>
public sealed record ProfileScanOptions
{
    public bool IncludeSystemProfiles { get; init; } = false;
    public bool CalculateSizes { get; init; } = false;
    public bool CheckLockedStatus { get; init; } = true;
    public IReadOnlyList<string>? ExcludeUsernames { get; init; }
}

#endregion

#region VSS Models

/// <summary>
/// Represents a VSS snapshot
/// </summary>
public sealed record VssSnapshot : IDisposable
{
    public required Guid SnapshotId { get; init; }
    public required Guid SnapshotSetId { get; init; }
    public required string OriginalVolume { get; init; }
    public required string SnapshotDevicePath { get; init; }
    public DateTime CreatedAt { get; init; } = DateTime.UtcNow;
    
    private bool _disposed;
    private Action? _disposeCallback;
    
    internal void SetDisposeCallback(Action callback) => _disposeCallback = callback;
    
    public void Dispose()
    {
        if (!_disposed)
        {
            _disposeCallback?.Invoke();
            _disposed = true;
        }
        GC.SuppressFinalize(this);
    }
    
    ~VssSnapshot() => Dispose();
}

/// <summary>
/// VSS service status
/// </summary>
public enum VssServiceStatus
{
    Unknown,
    Available,
    ServiceStopped,
    ServiceDisabled,
    AccessDenied,
    InsufficientSpace,
    NotSupported
}

/// <summary>
/// Result of VSS availability check
/// </summary>
public sealed record VssAvailabilityResult
{
    public bool IsAvailable { get; init; }
    public VssServiceStatus Status { get; init; }
    public string? ErrorMessage { get; init; }
    public long FreeSpaceBytes { get; init; }
}

#endregion

#region Privilege Models

/// <summary>
/// Well-known Windows privilege names
/// </summary>
public static class WindowsPrivileges
{
    public const string Backup = "SeBackupPrivilege";
    public const string Restore = "SeRestorePrivilege";
    public const string Debug = "SeDebugPrivilege";
    public const string TakeOwnership = "SeTakeOwnershipPrivilege";
    public const string Security = "SeSecurityPrivilege";
}

/// <summary>
/// State of a Windows privilege
/// </summary>
public sealed record PrivilegeInfo
{
    public required string Name { get; init; }
    public bool IsPresent { get; init; }
    public bool IsEnabled { get; init; }
}

/// <summary>
/// Result of privilege enablement operation
/// </summary>
public sealed record PrivilegeEnablementResult
{
    public bool Success { get; init; }
    public bool IsAdministrator { get; init; }
    public bool BackupPrivilegeEnabled { get; init; }
    public bool RestorePrivilegeEnabled { get; init; }
    public string? ErrorMessage { get; init; }
    public int Win32ErrorCode { get; init; }
    
    /// <summary>
    /// Can read files bypassing ACLs (required for export)
    /// </summary>
    public bool CanBypassReadAcl => BackupPrivilegeEnabled;
    
    /// <summary>
    /// Can write files bypassing ACLs (required for import)
    /// </summary>
    public bool CanBypassWriteAcl => RestorePrivilegeEnabled;
}

#endregion

#region Migration Models

/// <summary>
/// Migration operation type
/// </summary>
public enum MigrationOperation
{
    Export,
    Import
}

/// <summary>
/// Current phase of the migration
/// </summary>
public enum MigrationPhase
{
    Initializing,
    EnablingPrivileges,
    CreatingSnapshot,
    ScanningFiles,
    CopyingFiles,
    CopyingRegistry,
    Compressing,
    Decompressing,
    ApplyingPermissions,
    Verifying,
    Cleanup,
    Completed,
    Failed,
    Cancelled
}

/// <summary>
/// Options for export operation
/// </summary>
public sealed record ExportOptions
{
    public required string SourceUsername { get; init; }
    public required string DestinationPath { get; init; }
    public string? ArchivePassword { get; init; }
    public bool UseVssSnapshot { get; init; } = true;
    public bool IncludeRegistry { get; init; } = true;
    public bool CompressArchive { get; init; } = true;
    public CompressionLevel CompressionLevel { get; init; } = CompressionLevel.Normal;
    public bool VerifyAfterExport { get; init; } = true;
    public IReadOnlyList<string>? ExcludePaths { get; init; }
    public IReadOnlyList<string>? ExcludePatterns { get; init; }

    // WiFi Export Options
    public bool IncludeWifiProfiles { get; init; } = true;
    public bool WifiIncludeClearPasswords { get; init; } = false;

    // Network Drive Export Options
    public bool IncludeNetworkDrives { get; init; } = true;
}

/// <summary>
/// Options for import operation
/// </summary>
public sealed record ImportOptions
{
    public required string ArchivePath { get; init; }
    public required string TargetUsername { get; init; }
    public string? ArchivePassword { get; init; }
    public bool MergeWithExisting { get; init; } = false;
    public bool RestoreRegistry { get; init; } = true;
    public bool ApplyPermissions { get; init; } = true;
    public bool VerifyAfterImport { get; init; } = true;
    public bool RestoreNetworkDrives { get; init; } = true;
}

/// <summary>
/// Result of a migration operation
/// </summary>
public sealed record MigrationResult
{
    public bool Success { get; init; }
    public MigrationOperation Operation { get; init; }
    public MigrationPhase FinalPhase { get; init; }
    public string? ArchivePath { get; init; }
    public long BytesProcessed { get; init; }
    public int FilesProcessed { get; init; }
    public TimeSpan Duration { get; init; }
    public string? ErrorMessage { get; init; }
    public Exception? Exception { get; init; }
    public IReadOnlyList<string>? FailedFiles { get; init; }
    public IReadOnlyList<string>? Warnings { get; init; }
}

#endregion

#region Archive Models

/// <summary>
/// Compression level for archives
/// </summary>
public enum CompressionLevel
{
    None = 0,
    Fastest = 1,
    Fast = 3,
    Normal = 5,
    Maximum = 7,
    Ultra = 9
}

/// <summary>
/// Archive format
/// </summary>
public enum ArchiveFormat
{
    Zip,
    SevenZip,
    WizzSecure  // Custom encrypted format
}

/// <summary>
/// Options for archive creation
/// </summary>
public sealed record ArchiveOptions
{
    public ArchiveFormat Format { get; init; } = ArchiveFormat.Zip;
    public CompressionLevel Level { get; init; } = CompressionLevel.Normal;
    public string? Password { get; init; }
    public bool EncryptFileNames { get; init; } = true;
    public int ThreadCount { get; init; } = 0;  // 0 = auto
}

/// <summary>
/// Information about an archive
/// </summary>
public sealed record ArchiveInfo
{
    public required string Path { get; init; }
    public ArchiveFormat Format { get; init; }
    public bool IsEncrypted { get; init; }
    public bool IsValid { get; init; }
    public long CompressedSize { get; init; }
    public long UncompressedSize { get; init; }
    public int FileCount { get; init; }
    public DateTime CreatedAt { get; init; }
    public string? OriginalUsername { get; init; }
    public string? OriginalMachine { get; init; }
}

#endregion

#region Progress Models

/// <summary>
/// Progress information for long-running operations
/// </summary>
public sealed record OperationProgress
{
    public MigrationPhase Phase { get; init; }
    public int PercentComplete { get; init; }
    public string? CurrentItem { get; init; }
    public long BytesProcessed { get; init; }
    public long TotalBytes { get; init; }
    public int FilesProcessed { get; init; }
    public int TotalFiles { get; init; }
    public TimeSpan Elapsed { get; init; }
    public TimeSpan? EstimatedRemaining { get; init; }
    public double? SpeedBytesPerSecond { get; init; }
}

#endregion

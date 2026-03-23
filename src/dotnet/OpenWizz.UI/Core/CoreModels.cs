// ============================================================================
// Copyright (C) 2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY, without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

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

#region Network Drive Models

/// <summary>
/// Represents a single mapped network drive
/// </summary>
public sealed record NetworkDriveEntry
{
    public required char DriveLetter { get; init; }
    public required string RemotePath { get; init; }
    public string ProviderName { get; init; } = string.Empty;
    public bool IsPersistent { get; init; }
}

/// <summary>
/// Options for network drive export
/// </summary>
public sealed record NetworkDriveExportOptions
{
    public string? UserSid { get; init; }
    public bool DryRun { get; init; }
}

/// <summary>
/// Options for network drive import
/// </summary>
public sealed record NetworkDriveImportOptions
{
    public bool DryRun { get; init; }
    public bool SkipExisting { get; init; } = true;
}

/// <summary>
/// Result of a network drive export operation
/// </summary>
public sealed record NetworkDriveExportResult
{
    public bool Success { get; init; }
    public string Message { get; init; } = string.Empty;
    public int DriveCount { get; init; }
    public string ExportFilePath { get; init; } = string.Empty;
}

/// <summary>
/// Result of a network drive import operation
/// </summary>
public sealed record NetworkDriveImportResult
{
    public bool Success { get; init; }
    public string Message { get; init; } = string.Empty;
    public IReadOnlyList<string> RestoredDrives { get; init; } = [];
    public IReadOnlyList<string> FailedDrives { get; init; } = [];
}

#endregion

#region P2P Transfer Models

/// <summary>
/// Configuration for P2P transfer
/// </summary>
public sealed record P2PTransferConfig
{
    public string BindIP { get; init; } = "0.0.0.0";
    public ushort Port { get; init; } = 58888;
    public string Password { get; init; } = string.Empty;
    public int BufferSize { get; init; } = 1024 * 1024;
    public int ConnectionTimeoutMs { get; init; } = 30_000;
}

/// <summary>
/// P2P transfer progress information
/// </summary>
public sealed record P2PTransferProgress
{
    public long BytesSent { get; init; }
    public long BytesReceived { get; init; }
    public long BytesTotal { get; init; }
    public int FilesTransferred { get; init; }
    public int FilesTotal { get; init; }
    public double SpeedMBps { get; init; }
    public string CurrentFile { get; init; } = string.Empty;
    public string Status { get; init; } = string.Empty;
    public int PercentComplete { get; init; }
    public bool IsRunning { get; init; }
}

/// <summary>
/// Result of a P2P transfer operation
/// </summary>
public sealed record P2PTransferResult
{
    public bool Success { get; init; }
    public string Message { get; init; } = string.Empty;
    public long BytesTransferred { get; init; }
    public int FilesTransferred { get; init; }
    public double ElapsedSeconds { get; init; }
    public double AverageSpeedMBps { get; init; }
}

/// <summary>
/// Information about the P2P server session
/// </summary>
public sealed record P2PSessionInfo
{
    public string ServerIP { get; init; } = string.Empty;
    public ushort Port { get; init; }
    public string ConnectionString { get; init; } = string.Empty;
    public string Password { get; init; } = string.Empty;
}

/// <summary>
/// P2P transfer mode
/// </summary>
public enum P2PTransferMode
{
    Send,
    Receive
}

#endregion

#region Registry Migration Models

/// <summary>
/// Options for registry SID migration
/// </summary>
public sealed record RegistryMigrationOptions
{
    public bool DryRun { get; init; }
    public bool IncludeAclUpdate { get; init; } = true;
    public bool IncludeProfileListRegistration { get; init; } = true;
    public bool AlignKnownFolders { get; init; } = true;
    public string? NewProfilePath { get; init; }
}

/// <summary>
/// Statistics from a registry migration operation
/// </summary>
public sealed record RegistryMigrationStats
{
    public long KeysProcessed { get; init; }
    public long ValuesScanned { get; init; }
    public long ValuesReplaced { get; init; }
    public long BinaryValuesScanned { get; init; }
    public long BinaryValuesReplaced { get; init; }
    public long AclsUpdated { get; init; }
    public long Errors { get; init; }
    public IReadOnlyList<string> FailedKeys { get; init; } = [];
}

/// <summary>
/// Progress for registry migration
/// </summary>
public sealed record RegistryMigrationProgress
{
    public int PercentComplete { get; init; }
    public long KeysProcessed { get; init; }
    public string CurrentKey { get; init; } = string.Empty;
}

/// <summary>
/// Result of a registry migration operation
/// </summary>
public sealed record RegistryMigrationResult
{
    public bool Success { get; init; }
    public string Message { get; init; } = string.Empty;
    public RegistryMigrationStats Stats { get; init; } = new();
    public TimeSpan Duration { get; init; }
}

/// <summary>
/// Information about a KnownFolder alignment check
/// </summary>
public sealed record KnownFolderCheckResult
{
    public string FolderName { get; init; } = string.Empty;
    public string ExpectedPath { get; init; } = string.Empty;
    public string ActualPath { get; init; } = string.Empty;
    public bool IsAligned { get; init; }
}

#endregion

#region Transwiz Compatibility Models

/// <summary>
/// Detected format of the Transwiz archive
/// </summary>
public enum TranswizArchiveFormat
{
    Unknown,
    MicrosoftCabinet,
    Zip
}

/// <summary>
/// Information about a Transwiz archive
/// </summary>
public sealed record TranswizArchiveInfo
{
    public bool IsValid { get; init; }
    public TranswizArchiveFormat Format { get; init; }
    public string SourceUsername { get; init; } = string.Empty;
    public string SourceSid { get; init; } = string.Empty;
    public string SourceOsVersion { get; init; } = string.Empty;
    public string SourceProfilePath { get; init; } = string.Empty;
    public long CompressedSize { get; init; }
    public long UncompressedSize { get; init; }
    public int FileCount { get; init; }
    public bool IsEncrypted { get; init; }
    public bool HasRegistryHive { get; init; }
    public string? ValidationMessage { get; init; }
}

/// <summary>
/// Options for Transwiz import
/// </summary>
public sealed record TranswizImportOptions
{
    public required string ArchivePath { get; init; }
    public required string TargetUsername { get; init; }
    public string? ArchivePassword { get; init; }
    public bool RestoreRegistry { get; init; } = true;
    public bool TranslateSids { get; init; } = true;
    public bool MergeWithExisting { get; init; }

    /// <summary>
    /// Repair NTFS ACLs (ownership + DACL) on the target profile folder
    /// after file import, matching the TransWiz post-migration model.
    /// </summary>
    public bool RestoreAcls { get; init; } = true;

    /// <summary>
    /// Create or update the ProfileList registry entry for the target SID
    /// and reset session state so the next logon behaves as a first login.
    /// </summary>
    public bool RegisterProfile { get; init; } = true;

    /// <summary>
    /// Realign Shell KnownFolder paths inside the imported hive to match
    /// the actual target profile path.
    /// </summary>
    public bool AlignKnownFolders { get; init; } = true;

    /// <summary>
    /// Perform a test-load of NTUSER.DAT after import to verify hive integrity.
    /// </summary>
    public bool ValidateHive { get; init; } = true;
}

/// <summary>
/// Result of a Transwiz import operation
/// </summary>
public sealed record TranswizImportResult
{
    public bool Success { get; init; }
    public string Message { get; init; } = string.Empty;
    public long BytesExtracted { get; init; }
    public int FilesExtracted { get; init; }
    public RegistryMigrationStats? RegistryStats { get; init; }
    public TimeSpan Duration { get; init; }
    public IReadOnlyList<string> Warnings { get; init; } = [];

    /// <summary>
    /// Number of filesystem items whose ACLs were repaired.
    /// </summary>
    public int AclItemsProcessed { get; init; }

    /// <summary>
    /// Whether the ProfileList entry was successfully registered.
    /// </summary>
    public bool ProfileRegistered { get; init; }

    /// <summary>
    /// Whether Shell KnownFolder paths were realigned inside the hive.
    /// </summary>
    public bool KnownFoldersAligned { get; init; }

    /// <summary>
    /// Whether the NTUSER.DAT test-load passed after import.
    /// </summary>
    public bool HiveValidationPassed { get; init; }
}

#endregion

#region Profile Migration Models

/// <summary>
/// Phase of the profile migration pipeline.
/// </summary>
public enum ProfileMigrationPhase
{
    /// <summary>Not started.</summary>
    NotStarted,

    /// <summary>Phase 1: Resolving AD identity (SID lookup).</summary>
    IdentityResolution,

    /// <summary>Phase 2: Cleaning ProfileList registry entries.</summary>
    RegistryCleanup,

    /// <summary>Phase 3: Updating filesystem ACLs (ownership + DACL).</summary>
    FileSystemAcl,

    /// <summary>Phase 4: Validating hive integrity via test load.</summary>
    HiveValidation,

    /// <summary>Migration completed successfully.</summary>
    Completed,

    /// <summary>Migration failed.</summary>
    Failed
}

/// <summary>
/// Configuration for a full profile migration operation.
/// </summary>
public sealed record ProfileMigrationOptions
{
    /// <summary>
    /// AD account name in DOMAIN\username format (e.g., "CONTOSO\marwane.elarrass").
    /// </summary>
    public required string TargetAccountName { get; init; }

    /// <summary>
    /// Full path to the existing user profile folder (e.g., "C:\Users\marwane.temp").
    /// </summary>
    public required string SourceProfilePath { get; init; }

    /// <summary>
    /// Optional domain controller name for SID resolution. Null uses default lookup.
    /// </summary>
    public string? DomainController { get; init; }

    /// <summary>
    /// If true, no changes are written — only validation is performed.
    /// </summary>
    public bool DryRun { get; init; }

    /// <summary>
    /// Apply ACL changes recursively to all children of the profile folder.
    /// </summary>
    public bool ApplyAclRecursively { get; init; } = true;

    /// <summary>
    /// Attempt hive test-load as the final validation step.
    /// </summary>
    public bool ValidateHive { get; init; } = true;
}

/// <summary>
/// Progress information reported during profile migration.
/// </summary>
public sealed record ProfileMigrationProgress
{
    public ProfileMigrationPhase Phase { get; init; }
    public int PercentComplete { get; init; }
    public string StatusMessage { get; init; } = string.Empty;
}

/// <summary>
/// Result of SID resolution against Active Directory.
/// </summary>
public sealed record IdentityResolutionResult
{
    public bool Success { get; init; }
    public string SidString { get; init; } = string.Empty;
    public string ResolvedDomain { get; init; } = string.Empty;
    public string ResolvedUsername { get; init; } = string.Empty;
    public string? ErrorMessage { get; init; }
}

/// <summary>
/// Detailed result of a full profile migration.
/// </summary>
public sealed record ProfileMigrationResult
{
    public bool Success { get; init; }
    public ProfileMigrationPhase FinalPhase { get; init; }
    public string Message { get; init; } = string.Empty;
    public TimeSpan Duration { get; init; }

    /// <summary>SID resolved for the target AD account.</summary>
    public string? ResolvedSid { get; init; }

    /// <summary>Whether the .bak registry key was removed.</summary>
    public bool BakKeyRemoved { get; init; }

    /// <summary>Whether the ProfileList entry was created/updated.</summary>
    public bool ProfileListUpdated { get; init; }

    /// <summary>Number of filesystem items whose ACLs were updated.</summary>
    public int AclItemsProcessed { get; init; }

    /// <summary>Whether the hive test-load succeeded.</summary>
    public bool HiveValidationPassed { get; init; }

    /// <summary>Warnings collected during the migration (non-fatal).</summary>
    public IReadOnlyList<string> Warnings { get; init; } = [];
}

#endregion

#region External Engine Orchestrator Models

/// <summary>
/// Overwrite behavior when restoring a profile via Transwiz.exe.
/// </summary>
public enum ExternalEngineOverwriteMode
{
    /// <summary>Overwrite existing profile data in-place.</summary>
    Overwrite,

    /// <summary>Non-destructive: place data in "Transferred Documents" subfolder.</summary>
    NonDestructive
}

/// <summary>
/// Configuration for a Transwiz.exe operation.
/// The orchestrator generates Transwiz.config XML from this record before each run.
/// </summary>
public sealed record ExternalEngineConfig
{
    /// <summary>Full path to the Transwiz.exe executable.</summary>
    public required string TranswizExePath { get; init; }

    /// <summary>Silent mode — hides the GUI during execution.</summary>
    public bool Silent { get; init; } = true;

    /// <summary>Prevent Transwiz from rebooting the machine.</summary>
    public bool NoReboot { get; init; } = true;

    /// <summary>
    /// Glob patterns for files to exclude from the archive.
    /// Always includes "*.ost" to avoid crashes with locked Outlook caches.
    /// </summary>
    public IReadOnlyList<string> ExcludePatterns { get; init; } = ["*.ost"];

    /// <summary>Monolithic Zip64 archive (no spanning).</summary>
    public bool SpanDisabled { get; init; } = true;

    /// <summary>Overwrite behavior for restore operations.</summary>
    public ExternalEngineOverwriteMode OverwriteMode { get; init; } = ExternalEngineOverwriteMode.NonDestructive;

    /// <summary>Optional encryption key for domain admin passwords.</summary>
    public string? EncryptionKey { get; init; }

    /// <summary>Optional target account name (tells the engine to map SIDs to this new user).</summary>
    public string? AssignTo { get; init; }
}

/// <summary>
/// Options for a Transwiz backup (export) operation.
/// </summary>
public sealed record ExternalEngineExportOptions
{
    /// <summary>
    /// Account name as it appears in the registry ProfileList
    /// (Domain\Username format, never a local path).
    /// </summary>
    public required string SourceAccount { get; init; }

    /// <summary>Full path for the output .trans.zip archive.</summary>
    public required string TransferFilePath { get; init; }

    /// <summary>Full path for the Transwiz log file.</summary>
    public required string LogFilePath { get; init; }

    /// <summary>Configuration overrides for this operation.</summary>
    public ExternalEngineConfig? Config { get; init; }
}

/// <summary>
/// Options for a Transwiz restore (import) operation.
/// </summary>
public sealed record ExternalEngineRestoreOptions
{
    /// <summary>Full path to the .trans.zip archive to restore.</summary>
    public required string TransferFilePath { get; init; }

    /// <summary>Full path for the Transwiz log file.</summary>
    public required string LogFilePath { get; init; }

    /// <summary>Configuration overrides for this operation.</summary>
    public ExternalEngineConfig? Config { get; init; }

    /// <summary>Domain admin account for domain-join scenarios.</summary>
    public string? DomainAdmin { get; init; }

    /// <summary>Domain admin password (encrypted via /KEY).</summary>
    public string? DomainPassword { get; init; }

    /// <summary>
    /// Target account name (e.g., "test1").
    /// If specified, the orchestrator tells the engine to map the source SIDs to this new user.
    /// </summary>
    public string? TargetAccountName { get; init; }
}

/// <summary>
/// Mapped result of a Transwiz process exit code.
/// </summary>
public sealed record ExternalEngineExitInfo
{
    /// <summary>Raw process exit code.</summary>
    public int ExitCode { get; init; }

    /// <summary>Win32 error category name (e.g., "ERROR_ACCESS_DENIED").</summary>
    public string CategoryName { get; init; } = string.Empty;

    /// <summary>Human-readable explanation of the exit code.</summary>
    public string Description { get; init; } = string.Empty;

    /// <summary>Whether the operation completed successfully.</summary>
    public bool IsSuccess { get; init; }
}

/// <summary>
/// Result of parsing a Transwiz log file.
/// </summary>
public sealed record ExternalEngineLogAnalysis
{
    /// <summary>Whether the log confirms SID merge success ("Merge complete!").</summary>
    public bool MergeCompleted { get; init; }

    /// <summary>Error lines extracted from the log.</summary>
    public IReadOnlyList<string> ErrorLines { get; init; } = [];

    /// <summary>Warning lines extracted from the log.</summary>
    public IReadOnlyList<string> WarningLines { get; init; } = [];

    /// <summary>Total number of lines parsed.</summary>
    public int TotalLinesParsed { get; init; }
}

/// <summary>
/// Combined result of a Transwiz orchestrator operation.
/// </summary>
public sealed record ExternalEngineOperationResult
{
    public bool Success { get; init; }
    public string Message { get; init; } = string.Empty;
    public ExternalEngineExitInfo ExitInfo { get; init; } = new();
    public ExternalEngineLogAnalysis? LogAnalysis { get; init; }
    public TimeSpan Duration { get; init; }
    public IReadOnlyList<string> Warnings { get; init; } = [];

    /// <summary>Post-restore healing results (null for export operations).</summary>
    public PostRestoreHealingResult? HealingResult { get; init; }
}

/// <summary>
/// Result of the post-restore healing routines.
/// </summary>
public sealed record PostRestoreHealingResult
{
    /// <summary>Whether the UsrClass.dat file was successfully handled.</summary>
    public bool UsrClassDatHandled { get; init; }

    /// <summary>Whether OneDrive Known Folder redirection was detected and handled.</summary>
    public bool OneDriveRedirectionChecked { get; init; }

    /// <summary>Whether the ProfileList registry entry was successfully repaired.</summary>
    public bool ProfileRegistryRepaired { get; init; }

    /// <summary>Warnings from healing routines.</summary>
    public IReadOnlyList<string> Warnings { get; init; } = [];
}

#endregion

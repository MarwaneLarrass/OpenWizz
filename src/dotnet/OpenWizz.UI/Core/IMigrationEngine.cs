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

/// <summary>
/// Event arguments for migration progress updates.
/// </summary>
public sealed class MigrationProgressEventArgs : EventArgs
{
    public required OperationProgress Progress { get; init; }
}

/// <summary>
/// Event arguments for migration phase changes.
/// </summary>
public sealed class MigrationPhaseChangedEventArgs : EventArgs
{
    public MigrationPhase PreviousPhase { get; init; }
    public required MigrationPhase CurrentPhase { get; init; }
    public string? PhaseDescription { get; init; }
}

/// <summary>
/// Event arguments for migration warnings (non-fatal issues).
/// </summary>
public sealed class MigrationWarningEventArgs : EventArgs
{
    public required string Message { get; init; }
    public string? FilePath { get; init; }
    public Exception? Exception { get; init; }
}

/// <summary>
/// Interface for the migration engine that handles export and import operations.
/// </summary>
/// <remarks>
/// <para>
/// The migration engine is the high-level orchestrator that coordinates:
/// - Privilege management
/// - VSS snapshot creation
/// - File copying with progress reporting
/// - Registry hive handling
/// - Archive compression/decompression
/// - Permission restoration
/// </para>
/// <para>
/// It depends on:
/// - <see cref="IPrivilegeManager"/> for enabling backup/restore privileges
/// - <see cref="IVssController"/> for accessing locked files
/// - <see cref="IArchiveService"/> for compression/decompression
/// - <see cref="IProfileScanner"/> for profile discovery
/// </para>
/// <para>
/// <b>Thread Safety:</b> Implementations should be thread-safe for event handlers
/// but only one migration operation should run at a time.
/// </para>
/// </remarks>
public interface IMigrationEngine : IDisposable
{
    #region Events

    /// <summary>
    /// Raised when progress is updated (percent, bytes, files, etc.).
    /// </summary>
    /// <remarks>
    /// This event may be raised frequently during file copy operations.
    /// UI handlers should use throttling to avoid performance issues.
    /// </remarks>
    event EventHandler<MigrationProgressEventArgs>? ProgressChanged;

    /// <summary>
    /// Raised when the migration phase changes.
    /// </summary>
    event EventHandler<MigrationPhaseChangedEventArgs>? PhaseChanged;

    /// <summary>
    /// Raised when a non-fatal warning occurs (e.g., file couldn't be copied but migration continues).
    /// </summary>
    event EventHandler<MigrationWarningEventArgs>? Warning;

    #endregion

    #region Properties

    /// <summary>
    /// Gets the current migration phase.
    /// </summary>
    MigrationPhase CurrentPhase { get; }

    /// <summary>
    /// Gets whether a migration operation is currently in progress.
    /// </summary>
    bool IsBusy { get; }

    /// <summary>
    /// Gets the current progress information.
    /// </summary>
    OperationProgress? CurrentProgress { get; }

    #endregion

    #region Export Operations

    /// <summary>
    /// Export a user profile to an archive file.
    /// </summary>
    /// <param name="options">Export configuration options</param>
    /// <param name="cancellationToken">Cancellation token</param>
    /// <returns>Result of the export operation</returns>
    /// <exception cref="InvalidOperationException">If another operation is in progress</exception>
    /// <exception cref="UnauthorizedAccessException">If privileges cannot be obtained</exception>
    /// <remarks>
    /// <para>
    /// The export process follows these steps:
    /// 1. Enable SeBackupPrivilege
    /// 2. Create VSS snapshot (if enabled)
    /// 3. Scan profile for files
    /// 4. Copy files to temp location (using snapshot paths for locked files)
    /// 5. Export registry hive (NTUSER.DAT)
    /// 6. Compress to archive
    /// 7. Verify archive integrity
    /// 8. Cleanup temp files and snapshot
    /// </para>
    /// </remarks>
    Task<MigrationResult> ExportProfileAsync(
        ExportOptions options,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Validate export options before starting the operation.
    /// </summary>
    /// <param name="options">Export options to validate</param>
    /// <returns>Validation result with any errors</returns>
    ValidationResult ValidateExportOptions(ExportOptions options);

    #endregion

    #region Import Operations

    /// <summary>
    /// Import a user profile from an archive file.
    /// </summary>
    /// <param name="options">Import configuration options</param>
    /// <param name="cancellationToken">Cancellation token</param>
    /// <returns>Result of the import operation</returns>
    /// <exception cref="InvalidOperationException">If another operation is in progress</exception>
    /// <exception cref="UnauthorizedAccessException">If privileges cannot be obtained</exception>
    /// <remarks>
    /// <para>
    /// The import process follows these steps:
    /// 1. Enable SeRestorePrivilege
    /// 2. Validate archive integrity
    /// 3. Extract archive to temp location
    /// 4. Create/verify target user account exists
    /// 5. Copy files to profile folder
    /// 6. Import registry hive (NTUSER.DAT)
    /// 7. Apply NTFS permissions
    /// 8. Verify import integrity
    /// 9. Cleanup temp files
    /// </para>
    /// </remarks>
    Task<MigrationResult> ImportProfileAsync(
        ImportOptions options,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Validate import options before starting the operation.
    /// </summary>
    /// <param name="options">Import options to validate</param>
    /// <returns>Validation result with any errors</returns>
    ValidationResult ValidateImportOptions(ImportOptions options);

    #endregion

    #region Control Operations

    /// <summary>
    /// Request cancellation of the current operation.
    /// </summary>
    /// <remarks>
    /// Cancellation is cooperative - the operation will stop at the next
    /// safe point and perform cleanup before returning.
    /// </remarks>
    void RequestCancellation();

    /// <summary>
    /// Get an estimate of the time remaining for the current operation.
    /// </summary>
    /// <returns>Estimated time remaining or null if not calculable</returns>
    TimeSpan? GetEstimatedTimeRemaining();

    #endregion
}

/// <summary>
/// Result of validation operations.
/// </summary>
public sealed record ValidationResult
{
    public bool IsValid { get; init; }
    public IReadOnlyList<string>? Errors { get; init; }
    public IReadOnlyList<string>? Warnings { get; init; }

    public static ValidationResult Success() => new() { IsValid = true };

    public static ValidationResult Failure(params string[] errors) => new()
    {
        IsValid = false,
        Errors = errors
    };

    public static ValidationResult WithWarnings(params string[] warnings) => new()
    {
        IsValid = true,
        Warnings = warnings
    };
}

/// <summary>
/// Extension methods for IMigrationEngine
/// </summary>
public static class MigrationEngineExtensions
{
    /// <summary>
    /// Export with a simple progress callback (0-100%).
    /// </summary>
    public static async Task<MigrationResult> ExportProfileAsync(
        this IMigrationEngine engine,
        ExportOptions options,
        IProgress<int>? progress,
        CancellationToken cancellationToken = default)
    {
        if (progress != null)
        {
            engine.ProgressChanged += (_, e) => progress.Report(e.Progress.PercentComplete);
        }

        return await engine.ExportProfileAsync(options, cancellationToken);
    }

    /// <summary>
    /// Import with a simple progress callback (0-100%).
    /// </summary>
    public static async Task<MigrationResult> ImportProfileAsync(
        this IMigrationEngine engine,
        ImportOptions options,
        IProgress<int>? progress,
        CancellationToken cancellationToken = default)
    {
        if (progress != null)
        {
            engine.ProgressChanged += (_, e) => progress.Report(e.Progress.PercentComplete);
        }

        return await engine.ImportProfileAsync(options, cancellationToken);
    }
}

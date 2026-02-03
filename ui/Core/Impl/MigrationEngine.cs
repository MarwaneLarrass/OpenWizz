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
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.Threading;
using System.Threading.Tasks;
using OpenWizz.Core.Native;

namespace OpenWizz.Core.Impl;

/// <summary>
/// High-performance migration engine that delegates all file operations to native code.
/// </summary>
/// <remarks>
/// <para>
/// <b>Thread Safety:</b>
/// - Only one migration operation can run at a time
/// - Progress callbacks come from native worker thread
/// - Events are marshaled to the synchronization context (UI thread)
/// </para>
/// <para>
/// <b>Performance:</b>
/// - Zero-copy structs for configuration and status
/// - Native code handles all file enumeration and copying
/// - Progress throttling to avoid UI thread flooding
/// </para>
/// </remarks>
public sealed class MigrationEngine : IMigrationEngine
{
    #region Constants

    private const int ProgressThrottleMs = 50;  // Max 20 updates/second
    private const int DefaultBufferSizeKb = 1024; // 1MB default buffer

    #endregion

    #region Fields

    private readonly SynchronizationContext? _syncContext;
    private readonly Lock _operationLock = new();
    private readonly Stopwatch _stopwatch = new();
    private readonly ConcurrentQueue<string> _warnings = [];
    private readonly List<string> _failedFiles = [];

    private IntPtr _currentOperationHandle = IntPtr.Zero;
    private CancellationTokenSource? _cancellationSource;
    private MigrationPhase _currentPhase = MigrationPhase.Initializing;
    private OperationProgress? _currentProgress;
    private long _lastProgressTicks;
    private bool _disposed;

    // Prevent GC from collecting delegates while native code holds pointers
    private MigrationProgressCallback? _progressCallbackRef;
    private MigrationWarningCallback? _warningCallbackRef;

    #endregion

    #region Events

    public event EventHandler<MigrationProgressEventArgs>? ProgressChanged;
    public event EventHandler<MigrationPhaseChangedEventArgs>? PhaseChanged;
    public event EventHandler<MigrationWarningEventArgs>? Warning;

    #endregion

    #region Properties

    public MigrationPhase CurrentPhase => _currentPhase;
    public bool IsBusy => _currentOperationHandle != IntPtr.Zero;
    public OperationProgress? CurrentProgress => _currentProgress;

    #endregion

    #region Constructor

    public MigrationEngine()
    {
        // Capture UI thread's sync context for marshaling events
        _syncContext = SynchronizationContext.Current;
    }

    #endregion

    #region Export Operations

    public async Task<MigrationResult> ExportProfileAsync(
        ExportOptions options,
        CancellationToken cancellationToken = default)
    {
        ThrowIfDisposed();
        ThrowIfBusy();

        // Validate first
        var validation = ValidateExportOptions(options);
        if (!validation.IsValid)
        {
            return CreateFailedResult(MigrationOperation.Export, 
                string.Join("; ", validation.Errors ?? []));
        }

        return await ExecuteMigrationAsync(
            MigrationOperation.Export,
            options.SourceUsername,
            options.DestinationPath,
            options,
            cancellationToken);
    }

    public ValidationResult ValidateExportOptions(ExportOptions options)
    {
        var errors = new List<string>();

        if (string.IsNullOrWhiteSpace(options.SourceUsername))
        {
            errors.Add("Source username is required");
        }
        
        if (string.IsNullOrWhiteSpace(options.DestinationPath))
        {
            errors.Add("Destination path is required");
        }

        // Let native code do deeper validation
        if (errors.Count == 0)
        {
            unsafe
            {
                var config = CreateNativeConfig(options);
                if (NativeMethods.Migration_ValidateExportConfig(ref config, out var result) == 0)
                {
                    var errorMsg = NativeStructExtensions.ReadString(result.ErrorMessage, 512);
                    if (!string.IsNullOrEmpty(errorMsg))
                    {
                        errors.Add(errorMsg);
                    }
                }
            }
        }

        return errors.Count > 0 
            ? ValidationResult.Failure([.. errors]) 
            : ValidationResult.Success();
    }

    #endregion

    #region Import Operations

    public async Task<MigrationResult> ImportProfileAsync(
        ImportOptions options,
        CancellationToken cancellationToken = default)
    {
        ThrowIfDisposed();
        ThrowIfBusy();

        var validation = ValidateImportOptions(options);
        if (!validation.IsValid)
        {
            return CreateFailedResult(MigrationOperation.Import,
                string.Join("; ", validation.Errors ?? []));
        }

        return await ExecuteMigrationAsync(
            MigrationOperation.Import,
            options.ArchivePath,
            options.TargetUsername,
            options,
            cancellationToken);
    }

    public ValidationResult ValidateImportOptions(ImportOptions options)
    {
        var errors = new List<string>();

        if (string.IsNullOrWhiteSpace(options.ArchivePath))
        {
            errors.Add("Archive path is required");
        }
        
        if (string.IsNullOrWhiteSpace(options.TargetUsername))
        {
            errors.Add("Target username is required");
        }

        if (!System.IO.File.Exists(options.ArchivePath))
        {
            errors.Add($"Archive file not found: {options.ArchivePath}");
        }

        // Let native code do deeper validation
        if (errors.Count == 0)
        {
            unsafe
            {
                var config = CreateNativeConfig(options);
                if (NativeMethods.Migration_ValidateImportConfig(ref config, out var result) == 0)
                {
                    var errorMsg = NativeStructExtensions.ReadString(result.ErrorMessage, 512);
                    if (!string.IsNullOrEmpty(errorMsg))
                    {
                        errors.Add(errorMsg);
                    }
                }
            }
        }

        return errors.Count > 0
            ? ValidationResult.Failure([.. errors])
            : ValidationResult.Success();
    }

    #endregion

    #region Control Operations

    public void RequestCancellation()
    {
        _cancellationSource?.Cancel();
        
        var handle = _currentOperationHandle;
        if (handle != IntPtr.Zero)
        {
            _ = NativeMethods.Migration_RequestCancel(handle);
        }
    }

    public TimeSpan? GetEstimatedTimeRemaining()
    {
        var progress = _currentProgress;
        if (progress?.EstimatedRemaining != null)
        {
            return progress.EstimatedRemaining;
        }
        return null;
    }

    #endregion

    #region Core Execution

    /// <summary>
    /// Core migration execution - spawns native worker via Task.Run() for non-blocking UI.
    /// </summary>
    private async Task<MigrationResult> ExecuteMigrationAsync(
        MigrationOperation operation,
        string _,
        string _1,
        object options,
        CancellationToken cancellationToken)
    {
        lock (_operationLock)
        {
            if (IsBusy)
            {
                throw new InvalidOperationException("A migration operation is already in progress");
            }
        }

        _cancellationSource = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
        _warnings.Clear();
        _failedFiles.Clear();
        _stopwatch.Restart();

        try
        {
            SetPhase(MigrationPhase.Initializing);

            // Execute native operation on thread pool (non-blocking UI)
            var result = await Task.Run(() => ExecuteNativeOperation(operation, options), _cancellationSource.Token);

            _stopwatch.Stop();

            return ConvertNativeResult(operation, result);
        }
        catch (OperationCanceledException)
        {
            SetPhase(MigrationPhase.Cancelled);
            return CreateCancelledResult(operation);
        }
        catch (Exception ex)
        {
            SetPhase(MigrationPhase.Failed);
            return CreateFailedResult(operation, ex.Message, ex);
        }
        finally
        {
            ReleaseCurrentOperation();
            _cancellationSource?.Dispose();
            _cancellationSource = null;
        }
    }

    /// <summary>
    /// Execute native operation - runs on thread pool, NOT UI thread.
    /// </summary>
    private unsafe NativeMigrationResult ExecuteNativeOperation(
        MigrationOperation operation,
        object options)
    {
        // Create and pin callbacks to prevent GC collection during native execution
        _progressCallbackRef = OnNativeProgress;
        _warningCallbackRef = OnNativeWarning;

        NativeMigrationConfig config;
        NativeMigrationResult result;

        if (operation == MigrationOperation.Export)
        {
            config = CreateNativeConfig((ExportOptions)options);
            _currentOperationHandle = NativeMethods.Migration_ExportProfile(
                ref config,
                _progressCallbackRef,
                _warningCallbackRef,
                out result);
        }
        else
        {
            config = CreateNativeConfig((ImportOptions)options);
            _currentOperationHandle = NativeMethods.Migration_ImportProfile(
                ref config,
                _progressCallbackRef,
                _warningCallbackRef,
                out result);
        }

        // Wait for completion (operation runs in native thread)
        if (_currentOperationHandle != IntPtr.Zero)
        {
            _ = NativeMethods.Migration_WaitForCompletion(_currentOperationHandle, -1);
        }

        return result;
    }

    #endregion

    #region Native Callbacks (Called from C++ Worker Thread)

    /// <summary>
    /// Progress callback - called from native worker thread.
    /// Must be FAST: copy data, post to UI, return immediately.
    /// </summary>
    private unsafe int OnNativeProgress(NativeMigrationStatus* status)
    {
        // Check for cancellation
        if (_cancellationSource?.IsCancellationRequested == true)
        {
            return 1; // Signal cancellation to native code
        }

        // Throttle UI updates
        long currentTicks = Stopwatch.GetTimestamp();
        long elapsedMs = (currentTicks - _lastProgressTicks) * 1000 / Stopwatch.Frequency;
        
        if (elapsedMs < ProgressThrottleMs && status->PercentComplete < 100)
        {
            return 0; // Skip this update, continue operation
        }
        _lastProgressTicks = currentTicks;

        // Read status (zero-copy via pointer)
        var phase = (MigrationPhase)status->Phase;
        var progress = new OperationProgress
        {
            Phase = phase,
            PercentComplete = status->PercentComplete,
            BytesProcessed = status->BytesProcessed,
            TotalBytes = status->TotalBytes,
            FilesProcessed = status->FilesProcessed,
            TotalFiles = status->TotalFiles,
            Elapsed = TimeSpan.FromMilliseconds(status->ElapsedMilliseconds),
            EstimatedRemaining = status->EstimatedRemainingMilliseconds >= 0
                ? TimeSpan.FromMilliseconds(status->EstimatedRemainingMilliseconds)
                : null,
            SpeedBytesPerSecond = status->SpeedBytesPerSecond,
            CurrentItem = NativeStructExtensions.ReadString(status->CurrentItem, 520)
        };

        _currentProgress = progress;

        // Update phase if changed
        if (phase != _currentPhase)
        {
            SetPhase(phase);
        }

        // Post to UI thread (non-blocking)
        PostToSyncContext(() => ProgressChanged?.Invoke(this, new MigrationProgressEventArgs { Progress = progress }));

        return 0; // Continue operation
    }

    /// <summary>
    /// Warning callback - called from native worker thread for non-fatal errors.
    /// </summary>
    private void OnNativeWarning(string filePath, string message, int errorCode)
    {
        _warnings.Enqueue($"{filePath}: {message}");
        _failedFiles.Add(filePath);

        // Post to UI thread
        PostToSyncContext(() => Warning?.Invoke(this, new MigrationWarningEventArgs
        {
            Message = message,
            FilePath = filePath
        }));
    }

    #endregion

    #region Native Config Creation

    /// <summary>
    /// Create native config for export - converts managed options to blittable struct.
    /// </summary>
    private static unsafe NativeMigrationConfig CreateNativeConfig(ExportOptions options)
    {
        var config = new NativeMigrationConfig();
        
        // Get profile path from username
        var profilePath = GetProfilePath(options.SourceUsername);
        
        // Copy strings into fixed-size buffers
        CopyToFixedBuffer(config.SourcePath, 520, profilePath);
        CopyToFixedBuffer(config.DestinationPath, 520, options.DestinationPath);
        CopyToFixedBuffer(config.TempPath, 520, GetTempPath());
        CopyToFixedBuffer(config.Password, 256, options.ArchivePassword ?? string.Empty);
        
        var patterns = options.ExcludePatterns != null 
            ? string.Join(";", options.ExcludePatterns) 
            : string.Empty;
        CopyToFixedBuffer(config.ExcludePatterns, 2048, patterns);

        config.OperationType = 0; // Export
        config.UseVssSnapshot = options.UseVssSnapshot ? 1 : 0;
        config.IncludeRegistry = options.IncludeRegistry ? 1 : 0;
        config.CompressArchive = options.CompressArchive ? 1 : 0;
        config.CompressionLevel = (int)options.CompressionLevel;
        config.VerifyAfterOperation = options.VerifyAfterExport ? 1 : 0;
        config.ThreadCount = 0; // Auto
        config.BufferSizeKb = DefaultBufferSizeKb;

        return config;
    }

    /// <summary>
    /// Create native config for import - converts managed options to blittable struct.
    /// </summary>
    private static unsafe NativeMigrationConfig CreateNativeConfig(ImportOptions options)
    {
        var config = new NativeMigrationConfig();

        var targetProfilePath = GetProfilePath(options.TargetUsername);

        // Copy strings into fixed-size buffers
        CopyToFixedBuffer(config.SourcePath, 520, options.ArchivePath);
        CopyToFixedBuffer(config.DestinationPath, 520, targetProfilePath);
        CopyToFixedBuffer(config.TempPath, 520, GetTempPath());
        CopyToFixedBuffer(config.Password, 256, options.ArchivePassword ?? string.Empty);

        config.OperationType = 1; // Import
        config.MergeWithExisting = options.MergeWithExisting ? 1 : 0;
        config.IncludeRegistry = options.RestoreRegistry ? 1 : 0;
        config.ApplyPermissions = options.ApplyPermissions ? 1 : 0;
        config.VerifyAfterOperation = options.VerifyAfterImport ? 1 : 0;
        config.ThreadCount = 0; // Auto
        config.BufferSizeKb = DefaultBufferSizeKb;

        return config;
    }

    #endregion

    #region Result Conversion

    private unsafe MigrationResult ConvertNativeResult(
        MigrationOperation operation,
        NativeMigrationResult native)
    {
        string? archivePath = NativeStructExtensions.ReadString(native.ArchivePath, 520);
        string? errorMessage = NativeStructExtensions.ReadString(native.ErrorMessage, 512);

        var warnings = new List<string>();
        while (_warnings.TryDequeue(out var warning))
        {
            warnings.Add(warning);
        }

        return new MigrationResult
        {
            Success = native.Success != 0,
            Operation = operation,
            FinalPhase = (MigrationPhase)native.FinalPhase,
            ArchivePath = string.IsNullOrEmpty(archivePath) ? null : archivePath,
            BytesProcessed = native.BytesProcessed,
            FilesProcessed = native.FilesProcessed,
            Duration = TimeSpan.FromMilliseconds(native.DurationMilliseconds),
            ErrorMessage = native.Success == 0 ? errorMessage : null,
            FailedFiles = _failedFiles.Count > 0 ? _failedFiles.ToArray() : null,
            Warnings = warnings.Count > 0 ? warnings.ToArray() : null
        };
    }

    private MigrationResult CreateFailedResult(
        MigrationOperation operation,
        string error,
        Exception? exception = null)
    {
        return new MigrationResult
        {
            Success = false,
            Operation = operation,
            FinalPhase = MigrationPhase.Failed,
            Duration = _stopwatch.Elapsed,
            ErrorMessage = error,
            Exception = exception
        };
    }

    private MigrationResult CreateCancelledResult(MigrationOperation operation)
    {
        return new MigrationResult
        {
            Success = false,
            Operation = operation,
            FinalPhase = MigrationPhase.Cancelled,
            Duration = _stopwatch.Elapsed,
            ErrorMessage = "Operation was cancelled"
        };
    }

    #endregion

    #region Helper Methods

    private void SetPhase(MigrationPhase newPhase)
    {
        var oldPhase = _currentPhase;
        _currentPhase = newPhase;

        PostToSyncContext(() => PhaseChanged?.Invoke(this, new MigrationPhaseChangedEventArgs
        {
            PreviousPhase = oldPhase,
            CurrentPhase = newPhase,
            PhaseDescription = GetPhaseDescription(newPhase)
        }));
    }

    private static string GetPhaseDescription(MigrationPhase phase) => phase switch
    {
        MigrationPhase.Initializing => "Initializing...",
        MigrationPhase.EnablingPrivileges => "Enabling security privileges...",
        MigrationPhase.CreatingSnapshot => "Creating volume snapshot...",
        MigrationPhase.ScanningFiles => "Scanning files...",
        MigrationPhase.CopyingFiles => "Copying files...",
        MigrationPhase.CopyingRegistry => "Copying registry...",
        MigrationPhase.Compressing => "Compressing archive...",
        MigrationPhase.Decompressing => "Extracting archive...",
        MigrationPhase.ApplyingPermissions => "Applying permissions...",
        MigrationPhase.Verifying => "Verifying integrity...",
        MigrationPhase.Cleanup => "Cleaning up...",
        MigrationPhase.Completed => "Completed",
        MigrationPhase.Failed => "Failed",
        MigrationPhase.Cancelled => "Cancelled",
        _ => "Processing..."
    };

    private void PostToSyncContext(Action action)
    {
        if (_syncContext != null)
        {
            _syncContext.Post(_ => action(), null);
        }
        else
        {
            action();
        }
    }

    private static string GetProfilePath(string username)
    {
        // Standard Windows profile path
        var usersFolder = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
        var usersRoot = System.IO.Path.GetDirectoryName(usersFolder) ?? @"C:\Users";
        return System.IO.Path.Combine(usersRoot, username);
    }

    private static string GetTempPath()
    {
        var temp = System.IO.Path.Combine(
            System.IO.Path.GetTempPath(),
            "OpenWizz",
            Guid.NewGuid().ToString("N")[..8]);
        return temp;
    }

    private void ReleaseCurrentOperation()
    {
        lock (_operationLock)
        {
            if (_currentOperationHandle != IntPtr.Zero)
            {
                NativeMethods.Migration_ReleaseHandle(_currentOperationHandle);
                _currentOperationHandle = IntPtr.Zero;
            }

            _progressCallbackRef = null;
            _warningCallbackRef = null;
        }
    }

    private void ThrowIfDisposed() => ObjectDisposedException.ThrowIf(_disposed, this);

    private void ThrowIfBusy()
    {
        if (IsBusy)
        {
            throw new InvalidOperationException(
                "A migration operation is already in progress. " +
                "Wait for completion or cancel before starting another.");
        }
    }

    /// <summary>
    /// Copies a string into a fixed-size buffer safely.
    /// </summary>
    private static unsafe void CopyToFixedBuffer(char* buffer, int bufferLength, string? source)
    {
        if (buffer == null || bufferLength <= 0)
        {
            return;
        }

        var src = source ?? string.Empty;
        var copyLength = Math.Min(src.Length, bufferLength - 1);
        
        for (int i = 0; i < copyLength; i++)
        {
            buffer[i] = src[i];
        }
        buffer[copyLength] = '\0';
    }

    #endregion

    #region IDisposable

    public void Dispose()
    {
        if (!_disposed)
        {
            RequestCancellation();
            ReleaseCurrentOperation();
            _cancellationSource?.Dispose();
            _disposed = true;
        }
    }

    #endregion
}

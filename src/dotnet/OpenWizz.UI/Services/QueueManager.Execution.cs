// ============================================================================
// QueueManager.Execution.cs
// Execution pipeline methods for QueueManager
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

using OpenWizz.UI.Resources;
using System.Runtime.InteropServices;

namespace OpenWizz.UI.Services;

public partial class QueueManager
{
    /// <summary>
    /// Start processing the queue
    /// Note: Operations are processed sequentially to ensure UI thread safety
    /// with WPF's ObservableCollection bindings
    /// </summary>
    public async Task<bool> StartQueueAsync(Func<ExportOperation, string?>? getDestinationCallback = null)
    {
        if (!CanStartQueue)
        {
            return false;
        }

        var pendingOperations = _queue.Where(op => op.Status == OperationStatus.Pending).ToList();

        // Validate import operations (log warnings only)
        ValidateImportOperations(pendingOperations);

        // Validate and setup export destinations
        if (!ValidateAndSetupExportDestinations(pendingOperations, getDestinationCallback))
        {
            return false;
        }

        // Refresh pending operations list after validation
        var operationsToProcess = _queue.Where(op => op.Status == OperationStatus.Pending).ToList();

        if (operationsToProcess.Count == 0)
        {
            return false;
        }

        // Initialize processing state
        IsProcessing = true;
        _cancellationTokenSource = new CancellationTokenSource();
        TotalOperations = operationsToProcess.Count;
        CompletedOperations = 0;
        FailedOperations = 0;

        try
        {
            return await ProcessQueueOperationsAsync(operationsToProcess, _cancellationTokenSource.Token);
        }
        finally
        {
            IsProcessing = false;
            _cancellationTokenSource?.Dispose();
            _cancellationTokenSource = null;
            QueueCompleted?.Invoke(this, EventArgs.Empty);

            // Play completion sound (the QueuePanel handles the summary popup)
            if (CompletedOperations > 0 || FailedOperations > 0)
            {
                if (FailedOperations > 0)
                    NotificationService.PlayErrorSound();
                else
                    NotificationService.PlayCompletionSound();
            }
        }
    }

    /// <summary>
    /// Check if a Windows user account exists on the system
    /// </summary>
    private static bool UserAccountExists(string username)
    {
        try
        {
            // Use native Windows API instead of System.DirectoryServices.AccountManagement
            // for better performance and no additional dependencies
            const int NERR_Success = 0;

            int result = NetUserGetInfo(null, username, 0, out IntPtr bufPtr);

            if (bufPtr != IntPtr.Zero)
            {
                _ = NetApiBufferFree(bufPtr);
            }

            return result == NERR_Success;
        }
        catch (ExternalException)
        {
            // Native API call failed - return false to be safe
            return false;
        }
    }

    // Native Windows API declarations for user account checking
    [LibraryImport("netapi32.dll", StringMarshalling = StringMarshalling.Utf16)]
    internal static partial int NetUserGetInfo(
        [MarshalAs(UnmanagedType.LPWStr)] string? servername,
        [MarshalAs(UnmanagedType.LPWStr)] string username,
        int level,
        out IntPtr bufptr);

    [LibraryImport("netapi32.dll")]
    internal static partial int NetApiBufferFree(IntPtr buffer);

    /// <summary>
    /// Cancel queue processing
    /// </summary>
    public void CancelQueue() => _cancellationTokenSource?.Cancel();

    /// <summary>
    /// Export a profile immediately - adds to queue and starts processing
    /// </summary>
    /// <param name="username">Username to export</param>
    /// <param name="destinationPath">Destination folder</param>
    /// <param name="profileSize">Profile size in bytes</param>
    /// <param name="progress">Progress callback</param>
    /// <param name="password">Optional encryption password (null = no encryption)</param>
    public async Task<QueueOperationResult> ExportNow(string username, string destinationPath, long profileSize, IProgress<int>? progress = null, string? password = null)
    {
        try
        {
            // Create export operation
            var operation = new ExportOperation
            {
                Username = username,
                DestinationPath = destinationPath,
                ProfileSize = profileSize
            };

            // Add to queue (on UI thread)
            await Application.Current.Dispatcher.InvokeAsync(() =>
            {
                _queue.Add(operation);
                OnPropertyChanged(nameof(CanStartQueue));
            });

            // Mark as processing
            IsProcessing = true;
            _cancellationTokenSource = new CancellationTokenSource();

            TotalOperations = 1;
            CompletedOperations = 0;
            FailedOperations = 0;

            // Process the operation with password
            await ProcessOperationAsync(operation, _cancellationTokenSource.Token, progress, password);

            // Return result
            return new QueueOperationResult
            {
                Success = operation.Status == OperationStatus.Completed,
                ErrorMessage = operation.ErrorMessage,
                Operation = operation
            };
        }
        catch (Exception ex)
        {
            return new QueueOperationResult
            {
                Success = false,
                ErrorMessage = ex.Message,
                Operation = null
            };
        }
        finally
        {
            IsProcessing = false;
            _cancellationTokenSource?.Dispose();
            _cancellationTokenSource = null;
        }
    }

    /// <summary>
    /// Import a profile immediately - adds to queue and starts processing
    /// </summary>
    /// <param name="archivePath">Archive to import</param>
    /// <param name="targetUsername">Target username</param>
    /// <param name="archiveSize">Archive size in bytes</param>
    /// <param name="configuredOperation">Optional pre-configured operation</param>
    /// <param name="progress">Progress callback</param>
    /// <param name="password">Optional decryption password (null = no password)</param>
    public async Task<QueueOperationResult> ImportNow(string archivePath, string targetUsername, long archiveSize, ImportOperation? configuredOperation = null, IProgress<int>? progress = null, string? password = null)
    {
        try
        {
            // Use provided operation or create new one
            ImportOperation operation = configuredOperation ?? new ImportOperation
            {
                ArchivePath = archivePath,
                TargetUsername = targetUsername,
                ArchiveSize = archiveSize
            };

            // Add to queue (on UI thread)
            await Application.Current.Dispatcher.InvokeAsync(() =>
            {
                _queue.Add(operation);
                OnPropertyChanged(nameof(CanStartQueue));
            });

            // Mark as processing
            IsProcessing = true;
            _cancellationTokenSource = new CancellationTokenSource();

            TotalOperations = 1;
            CompletedOperations = 0;
            FailedOperations = 0;

            // Process the operation with password
            await ProcessOperationAsync(operation, _cancellationTokenSource.Token, progress, password);

            // Return result
            return new QueueOperationResult
            {
                Success = operation.Status == OperationStatus.Completed,
                ErrorMessage = operation.ErrorMessage,
                Operation = operation
            };
        }
        catch (Exception ex)
        {
            return new QueueOperationResult
            {
                Success = false,
                ErrorMessage = ex.Message,
                Operation = null
            };
        }
        finally
        {
            IsProcessing = false;
            _cancellationTokenSource?.Dispose();
            _cancellationTokenSource = null;
        }
    }

    private async Task ProcessOperationAsync(QueuedOperation operation, CancellationToken cancellationToken, IProgress<int>? externalProgress = null, string? password = null)
    {
        operation.Status = OperationStatus.InProgress;
        operation.StartedAt = DateTime.Now;
        operation.Progress = 0;

        bool isExport = operation is ExportOperation;
        InitializeOperationProgress(operation, isExport);

        try
        {
            cancellationToken.ThrowIfCancellationRequested();

            // Create progress reporter
            var stopwatch = Stopwatch.StartNew();
            var progress = CreateProgressReporter(
                operation,
                isExport,
                password,
                externalProgress,
                stopwatch);

            // Execute the operation
            OpenWizz.UI.Models.OperationResult result = await ExecuteOperation(operation, progress, password, cancellationToken);

            // Finalize with UI updates
            await FinalizeOperationAsync(operation, result);
        }
        catch (OperationCanceledException)
        {
            await HandleOperationCancellationAsync(operation);
            throw;
        }
        catch (Exception ex)
        {
            await HandleOperationFailureAsync(operation, ex);
        }
    }

    #region Private Helper Methods for StartQueueAsync

    /// <summary>
    /// Validate import operations and log warnings for missing users
    /// </summary>
    private static void ValidateImportOperations(List<QueuedOperation> pendingOperations)
    {
        var importOperations = pendingOperations.OfType<ImportOperation>().ToList();
        if (importOperations.Count == 0)
        {
            return;
        }

        var missingUsers = importOperations
            .Where(importOp => !UserAccountExists(importOp.TargetUsername))
            .Select(importOp =>
            {
                System.Diagnostics.Debug.WriteLine(
                    $"Warning: Target user '{importOp.TargetUsername}' may need to be created during import");
                return importOp.TargetUsername;
            })
            .ToList();

        if (missingUsers.Count > 0)
        {
            System.Diagnostics.Debug.WriteLine(
                $"Import queue contains operations with missing target users: {string.Join(", ", missingUsers)}");
        }
    }

    /// <summary>
    /// Validate and setup export destinations using callback if needed
    /// </summary>
    private static bool ValidateAndSetupExportDestinations(
        List<QueuedOperation> pendingOperations,
        Func<ExportOperation, string?>? getDestinationCallback)
    {
        var exportsWithoutDestination = pendingOperations
            .OfType<ExportOperation>()
            .Where(op => string.IsNullOrEmpty(op.DestinationPath))
            .ToList();

        if (exportsWithoutDestination.Count == 0)
        {
            return true;
        }

        if (getDestinationCallback == null)
        {
            foreach (var exportOp in exportsWithoutDestination)
            {
                exportOp.Status = OperationStatus.Failed;
                exportOp.ErrorMessage = ErrorDestinationNotSet;
            }
            return false;
        }

        foreach (var exportOp in exportsWithoutDestination)
        {
            string? destination = getDestinationCallback(exportOp);
            if (string.IsNullOrEmpty(destination))
            {
                exportOp.Status = OperationStatus.Cancelled;
                exportOp.ErrorMessage = ErrorUserCancelledSelection;
                return false;
            }

            if (!System.IO.Directory.Exists(destination) && !CreateDestinationDirectory(destination, exportOp))
            {
                return false;
            }

            exportOp.DestinationPath = destination;
        }

        return true;
    }

    /// <summary>
    /// Create destination directory with error handling
    /// </summary>
    private static bool CreateDestinationDirectory(string destination, ExportOperation exportOp)
    {
        try
        {
            _ = System.IO.Directory.CreateDirectory(destination);
            return true;
        }
        catch (Exception ex)
        {
            exportOp.Status = OperationStatus.Failed;
            exportOp.ErrorMessage = string.Format(ErrorCannotCreateDirectory, ex.Message);
            return false;
        }
    }

    /// <summary>
    /// Process all operations in the queue sequentially
    /// </summary>
    private async Task<bool> ProcessQueueOperationsAsync(List<QueuedOperation> operationsToProcess, CancellationToken cancellationToken)
    {
        try
        {
            foreach (var operation in operationsToProcess)
            {
                if (cancellationToken.IsCancellationRequested)
                {
                    operation.Status = OperationStatus.Cancelled;
                    continue;
                }

                // Extract archive password from operation (export or import)
                string? archivePassword = operation switch
                {
                    ExportOperation expOp => expOp.ArchivePassword,
                    ImportOperation impOp => impOp.ArchivePassword,
                    _ => null
                };

                await ProcessOperationAsync(operation, cancellationToken, password: archivePassword);
            }

            return true;
        }
        catch (OperationCanceledException)
        {
            foreach (QueuedOperation op in operationsToProcess.Where(o => o.Status == OperationStatus.Pending))
            {
                op.Status = OperationStatus.Cancelled;
            }
            return false;
        }
    }

    #endregion

    #region Private Helper Methods for ProcessOperationAsync

    /// <summary>
    /// Initialize progress tracking for an operation
    /// </summary>
    private void InitializeOperationProgress(QueuedOperation operation, bool isExport)
    {
        _detailedProgress.Reset();

        if (isExport && operation is ExportOperation exportOp)
        {
            _detailedProgress.CurrentOperation = $"Exporting '{exportOp.Username}'...";
            _detailedProgress.TotalBytes = exportOp.ProfileSize;
        }
        else if (operation is ImportOperation importOp)
        {
            _detailedProgress.CurrentOperation = $"Importing to '{importOp.TargetUsername}'...";
            _detailedProgress.TotalBytes = importOp.ArchiveSize;
        }

        _detailedProgress.TotalStages = TotalStagesCount;
        _detailedProgress.CurrentStageNumber = 1;
        _detailedProgress.CurrentStage = StagePreparing;
    }

    /// <summary>
    /// Update progress metrics (speed, ETA, bytes processed)
    /// </summary>
    private void UpdateProgressMetrics(int progressValue, double elapsedSeconds)
    {
        if (_detailedProgress.TotalBytes <= 0 || elapsedSeconds <= 0 || progressValue <= 0)
        {
            return;
        }

        _detailedProgress.BytesProcessed = (long)(_detailedProgress.TotalBytes * progressValue / 100.0);
        _detailedProgress.SpeedMBps = _detailedProgress.BytesProcessed / (1024.0 * 1024.0) / elapsedSeconds;

        if (progressValue < 100)
        {
            long remainingBytes = _detailedProgress.TotalBytes - _detailedProgress.BytesProcessed;
            double bytesPerSecond = _detailedProgress.BytesProcessed / elapsedSeconds;

            if (bytesPerSecond > 0)
            {
                _detailedProgress.EstimatedSecondsRemaining = (int)(remainingBytes / bytesPerSecond);
            }
        }
        else
        {
            _detailedProgress.EstimatedSecondsRemaining = 0;
        }
    }

    /// <summary>
    /// Update stage description based on progress value
    /// </summary>
    private void UpdateStageForProgress(int progressValue, bool isExport, string? password)
    {
        if (isExport)
        {
            UpdateExportStage(progressValue, password);
        }
        else
        {
            UpdateImportStage(progressValue, password);
        }
    }

    /// <summary>
    /// Update stage for export operation
    /// </summary>
    private void UpdateExportStage(int progressValue, string? password)
    {
        switch (progressValue)
        {
            case < 5:
                _detailedProgress.CurrentStageNumber = 1;
                _detailedProgress.CurrentStage = StagePreparingExport;
                break;
            case < 15:
                _detailedProgress.CurrentStageNumber = 2;
                _detailedProgress.CurrentStage = StageScanningFolders;
                break;
            case < 75:
                _detailedProgress.CurrentStageNumber = 3;
                _detailedProgress.CurrentStage = StageCopyingFiles;
                break;
            case < 95:
                _detailedProgress.CurrentStageNumber = 4;
                _detailedProgress.CurrentStage = !string.IsNullOrEmpty(password)
                    ? StageCompressingEncrypting
                    : StageCompressing;
                break;
            default:
                _detailedProgress.CurrentStageNumber = 5;
                _detailedProgress.CurrentStage = StageFinalizingExport;
                break;
        }
    }

    /// <summary>
    /// Update stage for import operation
    /// </summary>
    private void UpdateImportStage(int progressValue, string? password)
    {
        switch (progressValue)
        {
            case < 5:
                _detailedProgress.CurrentStageNumber = 1;
                _detailedProgress.CurrentStage = StagePreparingImport;
                break;
            case < 25:
                _detailedProgress.CurrentStageNumber = 2;
                _detailedProgress.CurrentStage = !string.IsNullOrEmpty(password)
                    ? StageDecryptingExtracting
                    : StageExtracting;
                break;
            case < 80:
                _detailedProgress.CurrentStageNumber = 3;
                _detailedProgress.CurrentStage = StageCopyingToProfile;
                break;
            case < 95:
                _detailedProgress.CurrentStageNumber = 4;
                _detailedProgress.CurrentStage = StageApplyingSettings;
                break;
            default:
                _detailedProgress.CurrentStageNumber = 5;
                _detailedProgress.CurrentStage = StageFinalizingImport;
                break;
        }
    }

    /// <summary>
    /// Create progress reporter with metrics updates.
    /// Uses BeginInvoke (async) to avoid blocking worker threads while UI updates.
    /// </summary>
    private Progress<int> CreateProgressReporter(
        QueuedOperation operation,
        bool isExport,
        string? password,
        IProgress<int>? externalProgress,
        Stopwatch stopwatch)
    {
        int localLastReported = 0;

        return new Progress<int>(value =>
        {
            // Only update if progress changed meaningfully (reduces UI updates)
            // Use >= 2% threshold to further reduce update frequency for smoother performance
            if (Math.Abs(value - localLastReported) < 2 && value != 100 && value != 0)
            {
                return;
            }

            // Capture current values for the closure
            int capturedValue = value;
            double elapsedSeconds = stopwatch.Elapsed.TotalSeconds;

            // Use BeginInvoke (async) instead of Invoke (sync) to avoid blocking worker threads
            // This prevents the native C++ I/O threads from waiting on UI thread availability
            Application.Current.Dispatcher.BeginInvoke(() =>
            {
                operation.Progress = capturedValue;
                localLastReported = capturedValue;

                // Update metrics and stage
                UpdateProgressMetrics(capturedValue, elapsedSeconds);
                UpdateStageForProgress(capturedValue, isExport, password);

                // Report to external progress handler if provided
                externalProgress?.Report(capturedValue);

                // Update overall progress
                OnPropertyChanged(nameof(OverallProgress));
            }, System.Windows.Threading.DispatcherPriority.DataBind);
        });
    }

    /// <summary>
    /// Execute the core API operation (export or import)
    /// </summary>
    private async Task<OpenWizz.UI.Models.OperationResult> ExecuteOperation(
        QueuedOperation operation,
        IProgress<int> progress,
        string? password,
        CancellationToken cancellationToken)
    {
        // Status callback to update DetailedProgress.CurrentFile with C++ status messages
        Action<string> statusCallback = status =>
            Application.Current.Dispatcher.BeginInvoke(() =>
                _detailedProgress.CurrentFile = status,
                System.Windows.Threading.DispatcherPriority.DataBind);

        if (operation is ExportOperation expOp)
        {
            if (string.IsNullOrEmpty(expOp.DestinationPath))
            {
                throw new InvalidOperationException($"Export operation for '{expOp.Username}' has no destination path set");
            }

            return await Task.Run(() =>
                _coreApi.ExportProfile(expOp.Username, expOp.DestinationPath!, progress, password, statusCallback, expOp.FullCopy),
                cancellationToken);
        }

        if (operation is ImportOperation impOp)
        {
            return await Task.Run(() =>
                _coreApi.ImportProfile(impOp.ArchivePath, impOp.TargetUsername, progress, password, impOp.AccountPassword, statusCallback),
                cancellationToken);
        }

        throw new NotSupportedException($"Operation type {operation.GetType().Name} is not supported");
    }

    /// <summary>
    /// Finalize operation and update UI status
    /// </summary>
    private async Task FinalizeOperationAsync(QueuedOperation operation, OpenWizz.UI.Models.OperationResult result)
    {
        // Offload heavy I/O operations to background thread to prevent UI freezing
        if (result.Success && operation is ImportOperation importOpBg)
        {
            await Task.Run(() =>
            {
                VerifyImportSecurity(importOpBg);
                CleanupPostImportFiles(importOpBg.TargetUsername);
            });
        }

        await Application.Current.Dispatcher.InvokeAsync(() =>
        {
            operation.CompletedAt = DateTime.Now;
            _detailedProgress.CurrentStageNumber = _detailedProgress.TotalStages;
            _detailedProgress.CurrentStage = result.Success ? StatusCompleteExclamation : StatusFailed;
            _detailedProgress.CurrentOperation = result.Success ? StatusComplete : StatusFailed;
            _detailedProgress.EstimatedSecondsRemaining = 0;

            if (result.Success)
            {
                operation.Status = OperationStatus.Completed;
                operation.Progress = 100;
                CompletedOperations++;
                OperationCompleted?.Invoke(this, operation);

                // CRITICAL: Show warning if temporary password was set (fallback scenario)
                if (operation is ImportOperation importOpTemp && result.TemporaryPasswordSet)
                {
                    var tempLoc = LocalizationManager.Instance;
                    string message = string.Format(
                        tempLoc["Shared.Message_TempPassword_Body"],
                        importOpTemp.TargetUsername,
                        result.TemporaryPassword);

                    Views.ThemedMessageBoxWindow.Show(
                        message,
                        tempLoc["Shared.Message_TempPassword_Title"],
                        System.Windows.MessageBoxButton.OK,
                        System.Windows.MessageBoxImage.Warning);
                }
            }
            else
            {
                operation.Status = OperationStatus.Failed;
                operation.ErrorMessage = result.ErrorMessage ?? ErrorUnknown;
                operation.Progress = 0;
                FailedOperations++;
                OperationFailed?.Invoke(this, operation);
            }
        });
    }

    /// <summary>
    /// Handle operation cancellation
    /// </summary>
    private async Task HandleOperationCancellationAsync(QueuedOperation operation)
    {
        await Application.Current.Dispatcher.InvokeAsync(() =>
        {
            operation.Status = OperationStatus.Cancelled;
            operation.CompletedAt = DateTime.Now;
            operation.Progress = 0;
            _detailedProgress.CurrentStage = StatusCancelled;
            _detailedProgress.CurrentOperation = StatusCancelled;
        });
    }

    /// <summary>
    /// Handle operation failure
    /// </summary>
    private async Task HandleOperationFailureAsync(QueuedOperation operation, Exception ex)
    {
        await Application.Current.Dispatcher.InvokeAsync(() =>
        {
            operation.Status = OperationStatus.Failed;
            operation.ErrorMessage = ex.Message;
            operation.CompletedAt = DateTime.Now;
            operation.Progress = 0;
            _detailedProgress.CurrentStage = StatusFailed;
            _detailedProgress.CurrentOperation = StatusFailed;
            FailedOperations++;
            OperationFailed?.Invoke(this, operation);
        });
    }

    #endregion
}

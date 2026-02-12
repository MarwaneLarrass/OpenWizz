// ============================================================================
// QueueManager.cs
// Service for managing operation queues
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

using System.Runtime.InteropServices;
using OpenWizz.UI.Resources;

namespace OpenWizz.UI.Services;

// DetailedProgress and QueueOperationResult have been moved to QueueTypes.cs

/// <summary>
/// Manages queues for export and import operations
/// </summary>
public partial class QueueManager(ICoreApiService coreApi) : INotifyPropertyChanged
{
    // Status constants
    private const string StatusFailed = "Failed";
    private const string StatusComplete = "Complete";
    private const string StatusCompleteExclamation = "Complete!";
    private const string StatusCancelled = "Cancelled";
    
    // Error messages
    private const string ErrorDestinationNotSet = "Destination path not set. Please configure export destination before starting queue.";
    private const string ErrorUserCancelledSelection = "User cancelled destination selection";
    private const string ErrorCannotCreateDirectory = "Cannot create destination directory: {0}";
    private const string ErrorUnknown = "Unknown error";
    
    // Stage descriptions
    private const int TotalStagesCount = 5;
    private const string StagePreparing = "Preparing...";
    private const string StagePreparingExport = "Preparing export...";
    private const string StagePreparingImport = "Preparing import...";
    private const string StageScanningFolders = "Scanning profile folders...";
    private const string StageCopyingFiles = "Copying files...";
    private const string StageCopyingToProfile = "Copying files to profile...";
    private const string StageCompressing = "Compressing archive...";
    private const string StageCompressingEncrypting = "Compressing and encrypting archive...";
    private const string StageExtracting = "Extracting archive...";
    private const string StageDecryptingExtracting = "Decrypting and extracting archive...";
    private const string StageApplyingSettings = "Applying settings...";
    private const string StageFinalizingExport = "Finalizing export...";
    private const string StageFinalizingImport = "Finalizing import...";
        
    private readonly ICoreApiService _coreApi = coreApi ?? throw new ArgumentNullException(nameof(coreApi));
        private readonly ObservableCollection<QueuedOperation> _queue = [];
        private bool _isProcessing;
        private CancellationTokenSource? _cancellationTokenSource;
        private int _totalOperations;
        private int _completedOperations;
        private int _failedOperations;
        private readonly DetailedProgress _detailedProgress = new();

        public ObservableCollection<QueuedOperation> Queue => _queue;

        /// <summary>
        /// Detailed progress information for the current operation
        /// </summary>
        public DetailedProgress DetailedProgress => _detailedProgress;

        public bool IsProcessing
        {
            get => _isProcessing;
            private set
            {
                if (_isProcessing != value)
                {
                    _isProcessing = value;
                    OnPropertyChanged(nameof(IsProcessing));
                    OnPropertyChanged(nameof(CanAddOperation));
                    OnPropertyChanged(nameof(CanStartQueue));
                    OnPropertyChanged(nameof(CanCancelQueue));
                }
            }
        }

        public int TotalOperations
        {
            get => _totalOperations;
            private set
            {
                _totalOperations = value;
                OnPropertyChanged(nameof(TotalOperations));
            }
        }

        public int CompletedOperations
        {
            get => _completedOperations;
            private set
            {
                _completedOperations = value;
                OnPropertyChanged(nameof(CompletedOperations));
                OnPropertyChanged(nameof(OverallProgress));
            }
        }

        public int FailedOperations
        {
            get => _failedOperations;
            private set
            {
                _failedOperations = value;
                OnPropertyChanged(nameof(FailedOperations));
                OnPropertyChanged(nameof(OverallProgress)); // Also update progress when failures change
            }
        }

    public int OverallProgress
    {
        get
        {
            if (TotalOperations == 0)
            {
                return 0;
            }
            // Include both completed and failed operations in progress calculation
            int processedCount = CompletedOperations + FailedOperations;
            return (int)((processedCount / (double)TotalOperations) * 100);
        }
    }

        public bool CanAddOperation => !IsProcessing;
        
        public bool CanStartQueue => !IsProcessing && Queue.Any(op => op.Status == OperationStatus.Pending);
        
        public bool CanCancelQueue => IsProcessing;

        public event PropertyChangedEventHandler? PropertyChanged;
        public event EventHandler<QueuedOperation>? OperationCompleted;
        public event EventHandler<QueuedOperation>? OperationFailed;
        public event EventHandler? QueueCompleted;

        /// <summary>
        /// Check if a profile is already in the export queue
        /// </summary>
        public bool IsProfileInQueue(string username)
        {
            return _queue.OfType<ExportOperation>()
                .Any(op => op.Username.Equals(username, StringComparison.OrdinalIgnoreCase) 
                    && (op.Status == OperationStatus.Pending || op.Status == OperationStatus.InProgress));
        }

    /// <summary>
    /// Add an export operation to the queue
    /// </summary>
    public void AddExportOperation(string username, string? destinationPath, long profileSize)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(username);
        
        if (!CanAddOperation)
        {
            throw new InvalidOperationException("Cannot add operations while queue is processing");
        }

        // Check for duplicate
        if (IsProfileInQueue(username))
        {
            throw new InvalidOperationException($"Profile '{username}' is already in the queue");
        }

        var operation = new ExportOperation
        {
            Username = username,
            DestinationPath = destinationPath, // Can be null - will be set before execution
            ProfileSize = profileSize
        };

        _queue.Add(operation);
        OnPropertyChanged(nameof(CanStartQueue));
    }

    /// <summary>
    /// Add an import operation to the queue with validation
    /// </summary>
    public void AddImportOperation(string archivePath, string targetUsername, long archiveSize, ImportOperation? existingOperation = null)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(archivePath);
        ArgumentException.ThrowIfNullOrWhiteSpace(targetUsername);
        
        if (!CanAddOperation)
        {
            throw new InvalidOperationException("Cannot add operations while queue is processing");
        }
        
        // Validate archive file exists
        if (!System.IO.File.Exists(archivePath))
        {
            throw new FileNotFoundException($"Archive file not found: {archivePath}", archivePath);
        }
        
        // NOTE: User validation removed - accounts will be created automatically if needed
        // The UI handles account creation before adding to queue

        ImportOperation operation = existingOperation ?? new ImportOperation
        {
            ArchivePath = archivePath,
            TargetUsername = targetUsername,
            ArchiveSize = archiveSize
        };

        _queue.Add(operation);
        OnPropertyChanged(nameof(CanStartQueue));
    }

        /// <summary>
        /// Remove an operation from the queue
        /// </summary>
    public void RemoveOperation(QueuedOperation operation)
    {
        if (!CanAddOperation)
        {
            throw new InvalidOperationException("Cannot remove operations while queue is processing");
        }

        if (operation.Status == OperationStatus.InProgress)
        {
            throw new InvalidOperationException("Cannot remove operation that is currently in progress");
        }

        _ = _queue.Remove(operation);
        OnPropertyChanged(nameof(CanStartQueue));
    }

        /// <summary>
        /// Clear all pending operations
        /// </summary>
    public void ClearPending()
    {
        if (!CanAddOperation)
        {
            throw new InvalidOperationException("Cannot clear queue while processing");
        }

        var pending = _queue.Where(op => op.Status == OperationStatus.Pending).ToList();
        foreach (var op in pending)
        {
            _ = _queue.Remove(op);
        }
        OnPropertyChanged(nameof(CanStartQueue));
    }

        /// <summary>
        /// Clear completed and failed operations
        /// </summary>
    public void ClearCompleted()
    {
        var completed = _queue.Where(op => 
            op.Status is OperationStatus.Completed or OperationStatus.Failed or OperationStatus.Cancelled).ToList();
        
        foreach (var op in completed)
        {
            _ = _queue.Remove(op);
        }
        }

        /// <summary>
        /// Move operation up in the queue
        /// </summary>
    public void MoveUp(QueuedOperation operation)
    {
        if (!CanAddOperation || operation.Status != OperationStatus.Pending)
        {
            return;
        }

        int index = _queue.IndexOf(operation);
        if (index > 0)
        {
            _queue.Move(index, index - 1);
        }
    }

        /// <summary>
        /// Move operation down in the queue
        /// </summary>
    public void MoveDown(QueuedOperation operation)
    {
        if (!CanAddOperation || operation.Status != OperationStatus.Pending)
        {
            return;
        }

        int index = _queue.IndexOf(operation);
        if (index < _queue.Count - 1)
        {
            _queue.Move(index, index + 1);
        }
    }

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
            
            // Show queue completion notification
            if (CompletedOperations > 0 || FailedOperations > 0)
            {
                string title = "Queue Processing Complete";
                string message = CompletedOperations > 0 && FailedOperations == 0
                    ? $"All {CompletedOperations} operation(s) completed successfully."
                    : FailedOperations > 0 && CompletedOperations == 0
                    ? $"All {FailedOperations} operation(s) failed."
                    : $"Queue complete: {CompletedOperations} succeeded, {FailedOperations} failed.";
                
                NotificationService.ShowNotification(title, message, playSound: true);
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
            catch (System.Runtime.InteropServices.ExternalException)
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

                await ProcessOperationAsync(operation, cancellationToken);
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
        if (operation is ExportOperation expOp)
        {
            if (string.IsNullOrEmpty(expOp.DestinationPath))
            {
                throw new InvalidOperationException($"Export operation for '{expOp.Username}' has no destination path set");
            }
            
            return await Task.Run(() => 
                _coreApi.ExportProfile(expOp.Username, expOp.DestinationPath!, progress, password),
                cancellationToken);
        }
        
        if (operation is ImportOperation impOp)
        {
            return await Task.Run(() => 
                _coreApi.ImportProfile(impOp.ArchivePath, impOp.TargetUsername, progress, password),
                cancellationToken);
        }
        
        throw new NotSupportedException($"Operation type {operation.GetType().Name} is not supported");
    }
    
    /// <summary>
    /// Finalize operation and update UI status
    /// </summary>
    private async Task FinalizeOperationAsync(QueuedOperation operation, OpenWizz.UI.Models.OperationResult result)
    {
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
                
                // Show notification for completed operation
                var loc = LocalizationManager.Instance;
                string notificationTitle = operation is ExportOperation 
                    ? loc["Queue.Queue_ExportComplete"] 
                    : loc["Queue.Queue_ImportComplete"];
                string notificationMessage = operation is ExportOperation exportOp
                    ? string.Format(loc["Queue.Queue_ExportSuccess"], exportOp.Username)
                    : string.Format(loc["Queue.Queue_ImportSuccess"], ((ImportOperation)operation).TargetUsername);
                
                NotificationService.ShowNotification(notificationTitle, notificationMessage, playSound: true);
                
                // CRITICAL: Verify SYSTEM access after import
                if (operation is ImportOperation importOp)
                {
                    VerifyImportSecurity(importOp);
                    CleanupPostImportFiles(importOp.TargetUsername);
                }
                
                // CRITICAL: Show warning if temporary password was set (fallback scenario)
                if (operation is ImportOperation importOpTemp && result.TemporaryPasswordSet)
                {
                    string message = string.Format(
                        loc["Shared.Message_TempPassword_Body"],
                        importOpTemp.TargetUsername,
                        result.TemporaryPassword);

                    Views.ThemedMessageBoxWindow.Show(
                        message,
                        loc["Shared.Message_TempPassword_Title"],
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
                
                // Show notification for failed operation
                var failLoc = LocalizationManager.Instance;
                string notificationTitle = operation is ExportOperation 
                    ? failLoc["Queue.Queue_ExportFailed"] 
                    : failLoc["Queue.Queue_ImportFailed"];
                string notificationMessage = operation is ExportOperation exportOp
                    ? string.Format(failLoc["Queue.Queue_ExportFailedMessage"], exportOp.Username, result.ErrorMessage)
                    : string.Format(failLoc["Queue.Queue_ImportFailedMessage"], result.ErrorMessage);
                
                NotificationService.ShowNotification(notificationTitle, notificationMessage, playSound: true);
                NotificationService.PlayErrorSound();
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
    
    /// <summary>
    /// Verify SYSTEM access to imported profile (critical for GPSVC)
    /// </summary>
    private void VerifyImportSecurity(ImportOperation importOp)
    {
        try
        {
            // Construct profile path properly (avoid ".." in path for clean display)
            // User profiles are typically at C:\Users\<username>
            string usersFolder = System.IO.Path.GetDirectoryName(
                Environment.GetFolderPath(Environment.SpecialFolder.UserProfile)) 
                ?? @"C:\Users";
            string profilePath = System.IO.Path.Combine(usersFolder, importOp.TargetUsername);
            
            // Normalize the path to remove any ".." artifacts
            profilePath = System.IO.Path.GetFullPath(profilePath);
            
            if (!System.IO.Directory.Exists(profilePath))
            {
                Debug.WriteLine($"Cannot verify security: profile path not found: {profilePath}");
                return;
            }
            
            Debug.WriteLine($"Verifying SYSTEM access for imported profile: {profilePath}");
            
            // Call the native security verification/repair
            var verifyResult = OpenWizz.UI.Interop.ProfileSecurityManager.RepairProfilePermissions(
                profilePath,
                importOp.TargetUsername);
            
            // Only show warning if both Success is false AND VerificationPassed is false
            // If Success is true but VerificationPassed is false, permissions were set but 
            // verification couldn't confirm (e.g., due to timing or registry hive being loaded)
            if (!verifyResult.Success && !verifyResult.VerificationPassed)
            {
                string ntuserPath = System.IO.Path.Combine(profilePath, "NTUSER.DAT");
                var secLoc = LocalizationManager.Instance;
                string warningMessage = string.Format(
                    secLoc["Shared.Message_SecurityWarning_Body"],
                    importOp.TargetUsername,
                    ntuserPath);

                Debug.WriteLine($"SECURITY VERIFICATION FAILED: {warningMessage}");

                Application.Current.Dispatcher.Invoke(() =>
                {
                    Views.ThemedMessageBoxWindow.Show(
                        warningMessage,
                        secLoc["Shared.Message_SecurityWarning_Title"],
                        System.Windows.MessageBoxButton.OK,
                        System.Windows.MessageBoxImage.Warning);
                });
            }
            else if (!verifyResult.VerificationPassed && verifyResult.Success)
            {
                // Permissions were set but verification couldn't confirm - log but don't warn user
                Debug.WriteLine($"SECURITY: Permissions applied but verification could not confirm SYSTEM access. " +
                    $"This may happen if the user is currently logged in or registry hive is loaded. " +
                    $"Items processed: {verifyResult.ItemsProcessed}");
            }
            else
            {
                Debug.WriteLine($"SECURITY VERIFICATION PASSED: SYSTEM has proper access to profile ({verifyResult.ItemsProcessed} items processed)");
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Error during security verification: {ex.Message}");
            // Don't show popup for exceptions - just log them
        }
    }

    /// <summary>
    /// Cleans up migration report files and desktop.ini from the imported profile.
    /// </summary>
    private static void CleanupPostImportFiles(string targetUsername)
    {
        try
        {
            string usersFolder = System.IO.Path.GetDirectoryName(
                Environment.GetFolderPath(Environment.SpecialFolder.UserProfile))
                ?? @"C:\Users";
            string profilePath = System.IO.Path.Combine(usersFolder, targetUsername);
            profilePath = System.IO.Path.GetFullPath(profilePath);

            if (!System.IO.Directory.Exists(profilePath))
            {
                return;
            }

            string[] unwantedPatterns =
            [
                "MigrationReport*.html",
                "MigrationReport*.txt",
                "MigrationReport*.log",
                "migration_report*.*"
            ];

            int cleanedCount = 0;

            // Clean profile root
            foreach (var pattern in unwantedPatterns)
            {
                try
                {
                    var files = System.IO.Directory.GetFiles(profilePath, pattern, System.IO.SearchOption.TopDirectoryOnly);
                    foreach (var file in files)
                    {
                        try
                        {
                            System.IO.File.SetAttributes(file, System.IO.FileAttributes.Normal);
                            System.IO.File.Delete(file);
                            cleanedCount++;
                        }
                        catch (Exception ex)
                        {
                            Debug.WriteLine($"Failed to delete {file}: {ex.Message}");
                        }
                    }
                }
                catch (Exception ex)
                {
                    Debug.WriteLine($"Error enumerating {pattern}: {ex.Message}");
                }
            }

            // Clean desktop.ini from Desktop folder if recently created
            string desktopPath = System.IO.Path.Combine(profilePath, "Desktop");
            if (System.IO.Directory.Exists(desktopPath))
            {
                string desktopIni = System.IO.Path.Combine(desktopPath, "desktop.ini");
                if (System.IO.File.Exists(desktopIni))
                {
                    var fi = new System.IO.FileInfo(desktopIni);
                    if (fi.LastWriteTime > DateTime.Now.AddHours(-1))
                    {
                        try
                        {
                            System.IO.File.SetAttributes(desktopIni, System.IO.FileAttributes.Normal);
                            System.IO.File.Delete(desktopIni);
                            cleanedCount++;
                        }
                        catch (Exception ex)
                        {
                            Debug.WriteLine($"Failed to delete desktop.ini: {ex.Message}");
                        }
                    }
                }
            }

            if (cleanedCount > 0)
            {
                Debug.WriteLine($"Post-import cleanup: removed {cleanedCount} artifact(s) from {targetUsername}'s profile");
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Error during post-import file cleanup: {ex.Message}");
        }
    }

    protected void OnPropertyChanged(string propertyName) => PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
}

// QueueOperationResult has been moved to QueueTypes.cs

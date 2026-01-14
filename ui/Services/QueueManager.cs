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

using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using OpenWizz.UI.Models;

namespace OpenWizz.UI.Services
{
    /// <summary>
    /// Detailed progress information for operations
    /// </summary>
    public class DetailedProgress : INotifyPropertyChanged
    {
        private string _currentOperation = string.Empty;
        private string _currentFile = string.Empty;
        private long _bytesProcessed;
        private long _totalBytes;
        private int _filesProcessed;
        private int _totalFiles;
        private double _speedMBps;
        private int _estimatedSecondsRemaining = -1;
        private string _currentStage = string.Empty;
        private int _currentStageNumber;
        private int _totalStages;
        
        public string CurrentOperation
        {
            get => _currentOperation;
            set { _currentOperation = value; OnPropertyChanged(nameof(CurrentOperation)); }
        }
        
        public string CurrentFile
        {
            get => _currentFile;
            set { _currentFile = value; OnPropertyChanged(nameof(CurrentFile)); OnPropertyChanged(nameof(CurrentFileName)); }
        }
        
        public string CurrentFileName => string.IsNullOrEmpty(CurrentFile) 
            ? string.Empty 
            : System.IO.Path.GetFileName(CurrentFile);
        
        public long BytesProcessed
        {
            get => _bytesProcessed;
            set { _bytesProcessed = value; OnPropertyChanged(nameof(BytesProcessed)); OnPropertyChanged(nameof(BytesProgressText)); }
        }
        
        public long TotalBytes
        {
            get => _totalBytes;
            set { _totalBytes = value; OnPropertyChanged(nameof(TotalBytes)); OnPropertyChanged(nameof(BytesProgressText)); }
        }
        
        public string BytesProgressText
        {
            get
            {
                if (TotalBytes <= 0) return "Calculating...";
                return $"{FormatSize(BytesProcessed)} / {FormatSize(TotalBytes)}";
            }
        }
        
        public int FilesProcessed
        {
            get => _filesProcessed;
            set { _filesProcessed = value; OnPropertyChanged(nameof(FilesProcessed)); OnPropertyChanged(nameof(FilesProgressText)); }
        }
        
        public int TotalFiles
        {
            get => _totalFiles;
            set { _totalFiles = value; OnPropertyChanged(nameof(TotalFiles)); OnPropertyChanged(nameof(FilesProgressText)); }
        }
        
        public string FilesProgressText => TotalFiles > 0 
            ? $"{FilesProcessed:N0} / {TotalFiles:N0} files" 
            : "Processing...";
        
        public double SpeedMBps
        {
            get => _speedMBps;
            set { _speedMBps = value; OnPropertyChanged(nameof(SpeedMBps)); OnPropertyChanged(nameof(SpeedText)); }
        }
        
        public string SpeedText => SpeedMBps > 0 ? $"{SpeedMBps:F1} MB/s" : string.Empty;
        
        public int EstimatedSecondsRemaining
        {
            get => _estimatedSecondsRemaining;
            set { _estimatedSecondsRemaining = value; OnPropertyChanged(nameof(EstimatedSecondsRemaining)); OnPropertyChanged(nameof(TimeRemainingText)); }
        }
        
        public string TimeRemainingText
        {
            get
            {
                if (EstimatedSecondsRemaining < 0) return string.Empty;
                if (EstimatedSecondsRemaining < 60) return $"{EstimatedSecondsRemaining}s remaining";
                if (EstimatedSecondsRemaining < 3600) return $"{EstimatedSecondsRemaining / 60}m remaining";
                return $"{EstimatedSecondsRemaining / 3600}h {(EstimatedSecondsRemaining % 3600) / 60}m remaining";
            }
        }
        
        public string CurrentStage
        {
            get => _currentStage;
            set { _currentStage = value; OnPropertyChanged(nameof(CurrentStage)); OnPropertyChanged(nameof(StageText)); }
        }
        
        public int CurrentStageNumber
        {
            get => _currentStageNumber;
            set { _currentStageNumber = value; OnPropertyChanged(nameof(CurrentStageNumber)); OnPropertyChanged(nameof(StageText)); }
        }
        
        public int TotalStages
        {
            get => _totalStages;
            set { _totalStages = value; OnPropertyChanged(nameof(TotalStages)); OnPropertyChanged(nameof(StageText)); }
        }
        
        public string StageText => TotalStages > 0 
            ? $"Stage {CurrentStageNumber}/{TotalStages}: {CurrentStage}" 
            : CurrentStage;
        
        private static string FormatSize(long bytes)
        {
            const long KB = 1024;
            const long MB = KB * 1024;
            const long GB = MB * 1024;
            
            return bytes switch
            {
                >= GB => $"{bytes / (double)GB:F1} GB",
                >= MB => $"{bytes / (double)MB:F1} MB",
                >= KB => $"{bytes / (double)KB:F0} KB",
                _ => $"{bytes} B"
            };
        }
        
        public void Reset()
        {
            CurrentOperation = string.Empty;
            CurrentFile = string.Empty;
            BytesProcessed = 0;
            TotalBytes = 0;
            FilesProcessed = 0;
            TotalFiles = 0;
            SpeedMBps = 0;
            EstimatedSecondsRemaining = -1;
            CurrentStage = string.Empty;
            CurrentStageNumber = 0;
            TotalStages = 0;
        }
        
        public event PropertyChangedEventHandler? PropertyChanged;
        
        protected void OnPropertyChanged(string propertyName)
        {
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
        }
    }

    /// <summary>
    /// Manages queues for export and import operations
    /// </summary>
    public class QueueManager : INotifyPropertyChanged
    {
        private readonly ICoreApiService _coreApi;
        private readonly ObservableCollection<QueuedOperation> _queue = new();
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
                if (TotalOperations == 0) return 0;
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

        public QueueManager(ICoreApiService coreApi)
        {
            _coreApi = coreApi ?? throw new ArgumentNullException(nameof(coreApi));
        }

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
            if (!CanAddOperation)
                throw new InvalidOperationException("Cannot add operations while queue is processing");

            // Check for duplicate
            if (IsProfileInQueue(username))
                throw new InvalidOperationException($"Profile '{username}' is already in the queue");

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
            if (!CanAddOperation)
                throw new InvalidOperationException("Cannot add operations while queue is processing");
            
            // Validate archive file exists
            if (!System.IO.File.Exists(archivePath))
                throw new InvalidOperationException($"Archive file not found: {archivePath}");
            
            // NOTE: User validation removed - accounts will be created automatically if needed
            // The UI handles account creation before adding to queue

            var operation = existingOperation ?? new ImportOperation
            {
                ArchivePath = archivePath,
                TargetUsername = targetUsername,
                ArchiveSize = archiveSize
            };

            _queue.Add(operation);
            OnPropertyChanged(nameof(CanStartQueue));
        }
        
        /// <summary>
        /// Get list of all local user accounts
        /// </summary>
        private List<string> GetLocalUserAccounts()
        {
            var users = new List<string>();
            
            try
            {
                using (var context = new System.DirectoryServices.AccountManagement.PrincipalContext(
                    System.DirectoryServices.AccountManagement.ContextType.Machine))
                {
                    using (var searcher = new System.DirectoryServices.AccountManagement.PrincipalSearcher(
                        new System.DirectoryServices.AccountManagement.UserPrincipal(context)))
                    {
                        foreach (var result in searcher.FindAll())
                        {
                            if (result is System.DirectoryServices.AccountManagement.UserPrincipal user && 
                                !string.IsNullOrEmpty(user.Name))
                            {
                                users.Add(user.Name);
                            }
                        }
                    }
                }
            }
            catch
            {
                // Return empty list if we can't enumerate users
            }
            
            return users;
        }

        /// <summary>
        /// Remove an operation from the queue
        /// </summary>
        public void RemoveOperation(QueuedOperation operation)
        {
            if (!CanAddOperation)
                throw new InvalidOperationException("Cannot remove operations while queue is processing");

            if (operation.Status == OperationStatus.InProgress)
                throw new InvalidOperationException("Cannot remove operation that is currently in progress");

            _queue.Remove(operation);
            OnPropertyChanged(nameof(CanStartQueue));
        }

        /// <summary>
        /// Clear all pending operations
        /// </summary>
        public void ClearPending()
        {
            if (!CanAddOperation)
                throw new InvalidOperationException("Cannot clear queue while processing");

            var pending = _queue.Where(op => op.Status == OperationStatus.Pending).ToList();
            foreach (var op in pending)
            {
                _queue.Remove(op);
            }
            OnPropertyChanged(nameof(CanStartQueue));
        }

        /// <summary>
        /// Clear completed and failed operations
        /// </summary>
        public void ClearCompleted()
        {
            var completed = _queue.Where(op => 
                op.Status == OperationStatus.Completed || 
                op.Status == OperationStatus.Failed ||
                op.Status == OperationStatus.Cancelled).ToList();
            
            foreach (var op in completed)
            {
                _queue.Remove(op);
            }
        }

        /// <summary>
        /// Move operation up in the queue
        /// </summary>
        public void MoveUp(QueuedOperation operation)
        {
            if (!CanAddOperation || operation.Status != OperationStatus.Pending)
                return;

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
                return;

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
                return false;

            var pendingOperations = _queue.Where(op => op.Status == OperationStatus.Pending).ToList();
            
            // Check for import operations with non-existent users (log warning but don't fail)
            var importOperations = pendingOperations.OfType<ImportOperation>().ToList();
            if (importOperations.Count > 0)
            {
                var missingUsers = new List<string>();
                foreach (var importOp in importOperations)
                {
                    if (!UserAccountExists(importOp.TargetUsername))
                    {
                        missingUsers.Add(importOp.TargetUsername);
                        // Just log a warning - accounts should have been created by UI
                        System.Diagnostics.Debug.WriteLine(
                            $"Warning: Target user '{importOp.TargetUsername}' may need to be created during import");
                    }
                }
                
                if (missingUsers.Count > 0)
                {
                    System.Diagnostics.Debug.WriteLine(
                        $"Import queue contains operations with missing target users: {string.Join(", ", missingUsers)}");
                    // Don't fail the operations - let the import process handle account creation
                }
            }
            
            // Check if any export operations are missing destinations
            var exportsWithoutDestination = pendingOperations
                .OfType<ExportOperation>()
                .Where(op => string.IsNullOrEmpty(op.DestinationPath))
                .ToList();

            if (exportsWithoutDestination.Count != 0)
            {
                if (getDestinationCallback == null)
                {
                    foreach (var exportOp in exportsWithoutDestination)
                    {
                        exportOp.Status = OperationStatus.Failed;
                        exportOp.ErrorMessage = "Destination path not set. Please configure export destination before starting queue.";
                    }
                    return false;
                }

                foreach (var exportOp in exportsWithoutDestination)
                {
                    var destination = getDestinationCallback(exportOp);
                    if (string.IsNullOrEmpty(destination))
                    {
                        exportOp.Status = OperationStatus.Cancelled;
                        exportOp.ErrorMessage = "User cancelled destination selection";
                        return false;
                    }
                    
                    if (!System.IO.Directory.Exists(destination))
                    {
                        try
                        {
                            System.IO.Directory.CreateDirectory(destination);
                        }
                        catch (Exception ex)
                        {
                            exportOp.Status = OperationStatus.Failed;
                            exportOp.ErrorMessage = $"Cannot create destination directory: {ex.Message}";
                            return false;
                        }
                    }
                    
                    exportOp.DestinationPath = destination;
                }
            }
            
            // Refresh pending operations list after validation
            var operationsToProcess = _queue.Where(op => op.Status == OperationStatus.Pending).ToList();

            IsProcessing = true;
            _cancellationTokenSource = new CancellationTokenSource();

            TotalOperations = operationsToProcess.Count;
            CompletedOperations = 0;
            FailedOperations = 0;

            if (operationsToProcess.Count == 0)
            {
                IsProcessing = false;
                return false;
            }

            try
            {
                // Process operations sequentially to maintain UI thread safety
                foreach (var operation in operationsToProcess)
                {
                    if (_cancellationTokenSource.Token.IsCancellationRequested)
                    {
                        operation.Status = OperationStatus.Cancelled;
                        continue;
                    }

                    await ProcessOperationAsync(operation, _cancellationTokenSource.Token);
                }

                return true;
            }
            catch (OperationCanceledException)
            {
                foreach (var op in operationsToProcess.Where(o => o.Status == OperationStatus.Pending))
                {
                    op.Status = OperationStatus.Cancelled;
                }
                return false;
            }
            finally
            {
                IsProcessing = false;
                _cancellationTokenSource?.Dispose();
                _cancellationTokenSource = null;
                QueueCompleted?.Invoke(this, EventArgs.Empty);
            }
        }
        
        /// <summary>
        /// Check if a Windows user account exists on the system
        /// </summary>
        private bool UserAccountExists(string username)
        {
            try
            {
                using (var context = new System.DirectoryServices.AccountManagement.PrincipalContext(
                    System.DirectoryServices.AccountManagement.ContextType.Machine))
                {
                    var user = System.DirectoryServices.AccountManagement.UserPrincipal.FindByIdentity(
                        context, username);
                    return user != null;
                }
            }
            catch
            {
                // If we can't check, return false to be safe
                return false;
            }
        }

        /// <summary>
        /// Cancel queue processing
        /// </summary>
        public void CancelQueue()
        {
            _cancellationTokenSource?.Cancel();
        }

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
                var operation = configuredOperation ?? new ImportOperation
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

            // Reset and initialize detailed progress with operation-specific stages
            _detailedProgress.Reset();
            
            bool isExport = operation is ExportOperation;
            if (isExport)
            {
                var exportOp = (ExportOperation)operation;
                _detailedProgress.CurrentOperation = $"Exporting '{exportOp.Username}'...";
                _detailedProgress.TotalBytes = exportOp.ProfileSize;
                _detailedProgress.TotalStages = 5;
            }
            else if (operation is ImportOperation importOp)
            {
                _detailedProgress.CurrentOperation = $"Importing to '{importOp.TargetUsername}'...";
                _detailedProgress.TotalBytes = importOp.ArchiveSize;
                _detailedProgress.TotalStages = 5;
            }
            
            _detailedProgress.CurrentStageNumber = 1;
            _detailedProgress.CurrentStage = "Preparing...";

            try
            {
                // Check cancellation before starting
                cancellationToken.ThrowIfCancellationRequested();
                
                // Progress reporter that updates operation progress in UI-friendly increments
                var lastReportedProgress = 0;
                var startTime = DateTime.Now;
                var progress = new Progress<int>(value =>
                {
                    // Only update if progress changed meaningfully (reduces UI updates)
                    if (Math.Abs(value - lastReportedProgress) >= 1 || value == 100)
                    {
                        operation.Progress = value;
                        lastReportedProgress = value;
                        
                        // Update detailed progress
                        if (_detailedProgress.TotalBytes > 0)
                        {
                            _detailedProgress.BytesProcessed = (long)(_detailedProgress.TotalBytes * value / 100.0);
                            
                            // Calculate speed and ETA
                            var elapsed = (DateTime.Now - startTime).TotalSeconds;
                            if (elapsed > 0 && value > 0)
                            {
                                _detailedProgress.SpeedMBps = _detailedProgress.BytesProcessed / (1024.0 * 1024.0) / elapsed;
                                
                                if (value < 100)
                                {
                                    var remainingBytes = _detailedProgress.TotalBytes - _detailedProgress.BytesProcessed;
                                    var bytesPerSecond = _detailedProgress.BytesProcessed / elapsed;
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
                        }
                        
                        // Update stage based on progress with operation-specific stages
                        if (isExport)
                        {
                            // Export stages: Preparing -> Scanning -> Copying files -> Compressing -> Finalizing
                            if (value < 5)
                            {
                                _detailedProgress.CurrentStageNumber = 1;
                                _detailedProgress.CurrentStage = "Preparing export...";
                            }
                            else if (value < 15)
                            {
                                _detailedProgress.CurrentStageNumber = 2;
                                _detailedProgress.CurrentStage = "Scanning profile folders...";
                            }
                            else if (value < 75)
                            {
                                _detailedProgress.CurrentStageNumber = 3;
                                _detailedProgress.CurrentStage = "Copying files...";
                            }
                            else if (value < 95)
                            {
                                _detailedProgress.CurrentStageNumber = 4;
                                _detailedProgress.CurrentStage = !string.IsNullOrEmpty(password) 
                                    ? "Compressing and encrypting archive..." 
                                    : "Compressing archive...";
                            }
                            else
                            {
                                _detailedProgress.CurrentStageNumber = 5;
                                _detailedProgress.CurrentStage = "Finalizing export...";
                            }
                        }
                        else
                        {
                            // Import stages: Preparing -> Extracting -> Copying files -> Applying settings -> Finalizing
                            if (value < 5)
                            {
                                _detailedProgress.CurrentStageNumber = 1;
                                _detailedProgress.CurrentStage = "Preparing import...";
                            }
                            else if (value < 25)
                            {
                                _detailedProgress.CurrentStageNumber = 2;
                                _detailedProgress.CurrentStage = !string.IsNullOrEmpty(password)
                                    ? "Decrypting and extracting archive..."
                                    : "Extracting archive...";
                            }
                            else if (value < 80)
                            {
                                _detailedProgress.CurrentStageNumber = 3;
                                _detailedProgress.CurrentStage = "Copying files to profile...";
                            }
                            else if (value < 95)
                            {
                                _detailedProgress.CurrentStageNumber = 4;
                                _detailedProgress.CurrentStage = "Applying settings...";
                            }
                            else
                            {
                                _detailedProgress.CurrentStageNumber = 5;
                                _detailedProgress.CurrentStage = "Finalizing import...";
                            }
                        }
                        
                        // Report to external progress handler if provided
                        externalProgress?.Report(value);
                        
                        // Also update overall progress
                        OnPropertyChanged(nameof(OverallProgress));
                    }
                });

                OpenWizz.UI.Services.OperationResult result;

                if (operation is ExportOperation expOp)
                {
                    // Ensure destination path is set before export
                    if (string.IsNullOrEmpty(expOp.DestinationPath))
                    {
                        throw new InvalidOperationException($"Export operation for '{expOp.Username}' has no destination path set");
                    }
                    
                    // Pass password to export operation
                    result = await Task.Run(() => 
                        _coreApi.ExportProfile(expOp.Username, expOp.DestinationPath!, progress, password),
                        cancellationToken);
                }
                else if (operation is ImportOperation impOp)
                {
                    // Pass password to import operation
                    result = await Task.Run(() => 
                        _coreApi.ImportProfile(impOp.ArchivePath, impOp.TargetUsername, progress, password),
                        cancellationToken);
                }
                else
                {
                    throw new NotSupportedException($"Operation type {operation.GetType().Name} is not supported");
                }

                // Ensure we're on UI thread for status updates
                await Application.Current.Dispatcher.InvokeAsync(() =>
                {
                    operation.CompletedAt = DateTime.Now;
                    _detailedProgress.CurrentStageNumber = _detailedProgress.TotalStages;
                    _detailedProgress.CurrentStage = result.Success ? "Complete!" : "Failed";
                    _detailedProgress.CurrentOperation = result.Success ? "Complete" : "Failed";
                    _detailedProgress.EstimatedSecondsRemaining = 0;

                    if (result.Success)
                    {
                        operation.Status = OperationStatus.Completed;
                        operation.Progress = 100;
                        CompletedOperations++;
                        OperationCompleted?.Invoke(this, operation);
                    }
                    else
                    {
                        operation.Status = OperationStatus.Failed;
                        operation.ErrorMessage = result.ErrorMessage ?? "Unknown error";
                        operation.Progress = 0; // Reset progress on failure
                        FailedOperations++;
                        OperationFailed?.Invoke(this, operation);
                    }
                });
            }
            catch (OperationCanceledException)
            {
                await Application.Current.Dispatcher.InvokeAsync(() =>
                {
                    operation.Status = OperationStatus.Cancelled;
                    operation.CompletedAt = DateTime.Now;
                    operation.Progress = 0;
                    _detailedProgress.CurrentStage = "Cancelled";
                    _detailedProgress.CurrentOperation = "Cancelled";
                });
                throw; // Re-throw to signal cancellation to the caller
            }
            catch (Exception ex)
            {
                await Application.Current.Dispatcher.InvokeAsync(() =>
                {
                    operation.Status = OperationStatus.Failed;
                    operation.ErrorMessage = ex.Message;
                    operation.CompletedAt = DateTime.Now;
                    operation.Progress = 0; // Reset progress on failure
                    _detailedProgress.CurrentStage = "Failed";
                    _detailedProgress.CurrentOperation = "Failed";
                    FailedOperations++;
                    OperationFailed?.Invoke(this, operation);
                });
            }
        }

        protected void OnPropertyChanged(string propertyName)
        {
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
        }
    }
    
    /// <summary>
    /// Result of a queue operation execution
    /// </summary>
    public class QueueOperationResult
    {
        public bool Success { get; set; }
        public string? ErrorMessage { get; set; }
        public QueuedOperation? Operation { get; set; }
    }
}

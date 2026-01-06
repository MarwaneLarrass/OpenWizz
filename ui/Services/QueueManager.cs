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
using OpenWizz.UI.Models;

namespace OpenWizz.UI.Services
{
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

        public ObservableCollection<QueuedOperation> Queue => _queue;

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
            }
        }

        public int OverallProgress
        {
            get
            {
                if (TotalOperations == 0) return 0;
                return (int)((CompletedOperations / (double)TotalOperations) * 100);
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
        /// Add an import operation to the queue
        /// </summary>
        public void AddImportOperation(string archivePath, string targetUsername, long archiveSize)
        {
            if (!CanAddOperation)
                throw new InvalidOperationException("Cannot add operations while queue is processing");

            var operation = new ImportOperation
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
        /// </summary>
        public async Task<bool> StartQueueAsync(Func<ExportOperation, string?>? getDestinationCallback = null)
        {
            if (!CanStartQueue)
                return false;

            var pendingOperations = _queue.Where(op => op.Status == OperationStatus.Pending).ToList();
            
            // Check if any export operations are missing destinations
            var exportsWithoutDestination = pendingOperations
                .OfType<ExportOperation>()
                .Where(op => string.IsNullOrEmpty(op.DestinationPath))
                .ToList();

            if (exportsWithoutDestination.Any())
            {
                if (getDestinationCallback == null)
                {
                    // Mark these operations as failed - missing required destination
                    foreach (var exportOp in exportsWithoutDestination)
                    {
                        exportOp.Status = OperationStatus.Failed;
                        exportOp.ErrorMessage = "Destination path not set. Please configure export destination before starting queue.";
                    }
                    return false;
                }

                // Ask for destinations before starting
                foreach (var exportOp in exportsWithoutDestination)
                {
                    var destination = getDestinationCallback(exportOp);
                    if (string.IsNullOrEmpty(destination))
                    {
                        // User cancelled - mark operation as cancelled and don't start queue
                        exportOp.Status = OperationStatus.Cancelled;
                        exportOp.ErrorMessage = "User cancelled destination selection";
                        return false;
                    }
                    
                    // Validate destination exists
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

            IsProcessing = true;
            _cancellationTokenSource = new CancellationTokenSource();

            // Re-filter to only process operations that are still pending
            var operationsToProcess = _queue.Where(op => op.Status == OperationStatus.Pending).ToList();
            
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
            finally
            {
                IsProcessing = false;
                _cancellationTokenSource?.Dispose();
                _cancellationTokenSource = null;
                QueueCompleted?.Invoke(this, EventArgs.Empty);
            }
        }

        /// <summary>
        /// Cancel queue processing
        /// </summary>
        public void CancelQueue()
        {
            _cancellationTokenSource?.Cancel();
        }

        private async Task ProcessOperationAsync(QueuedOperation operation, CancellationToken cancellationToken)
        {
            operation.Status = OperationStatus.InProgress;
            operation.StartedAt = DateTime.Now;
            operation.Progress = 0;

            try
            {
                var progress = new Progress<int>(value => operation.Progress = value);

                OperationResult result;

                if (operation is ExportOperation exportOp)
                {
                    // Ensure destination path is set before export
                    if (string.IsNullOrEmpty(exportOp.DestinationPath))
                    {
                        throw new InvalidOperationException($"Export operation for '{exportOp.Username}' has no destination path set");
                    }
                    
                    result = await Task.Run(() => 
                        _coreApi.ExportProfile(exportOp.Username, exportOp.DestinationPath!, progress),
                        cancellationToken);
                }
                else if (operation is ImportOperation importOp)
                {
                    result = await Task.Run(() => 
                        _coreApi.ImportProfile(importOp.ArchivePath, importOp.TargetUsername, progress),
                        cancellationToken);
                }
                else
                {
                    throw new NotSupportedException($"Operation type {operation.GetType().Name} is not supported");
                }

                operation.CompletedAt = DateTime.Now;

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
                    operation.ErrorMessage = result.ErrorMessage;
                    FailedOperations++;
                    OperationFailed?.Invoke(this, operation);
                }
            }
            catch (OperationCanceledException)
            {
                operation.Status = OperationStatus.Cancelled;
                operation.CompletedAt = DateTime.Now;
            }
            catch (Exception ex)
            {
                operation.Status = OperationStatus.Failed;
                operation.ErrorMessage = ex.Message;
                operation.CompletedAt = DateTime.Now;
                FailedOperations++;
                OperationFailed?.Invoke(this, operation);
            }
        }

        protected void OnPropertyChanged(string propertyName)
        {
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
        }
    }
}

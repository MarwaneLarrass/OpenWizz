// ============================================================================
// QueuePanel.xaml.cs
// Code-behind for Queue Panel user control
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
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using OpenWizz.UI.Models;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.Views
{
    /// <summary>
    /// Interaction logic for QueuePanel.xaml
    /// </summary>
    public partial class QueuePanel : UserControl
    {
        private QueueManager? _queueManager;
        private DateTime _operationStartTime;
        private System.Windows.Threading.DispatcherTimer? _progressTimer;

        public QueuePanel()
        {
            InitializeComponent();
        }

        public void Initialize(QueueManager queueManager)
        {
            _queueManager = queueManager ?? throw new ArgumentNullException(nameof(queueManager));
            
            QueueItemsControl.ItemsSource = _queueManager.Queue;
            
            // Subscribe to events
            _queueManager.PropertyChanged += QueueManager_PropertyChanged;
            _queueManager.Queue.CollectionChanged += Queue_CollectionChanged;
            _queueManager.OperationCompleted += QueueManager_OperationCompleted;
            _queueManager.OperationFailed += QueueManager_OperationFailed;
            _queueManager.QueueCompleted += QueueManager_QueueCompleted;

            UpdateUI();
        }

        private void QueueManager_PropertyChanged(object? sender, System.ComponentModel.PropertyChangedEventArgs e)
        {
            Dispatcher.Invoke(() =>
            {
                if (e.PropertyName == nameof(QueueManager.IsProcessing))
                {
                    UpdateProcessingState();
                    if (_queueManager?.IsProcessing == true)
                    {
                        _operationStartTime = DateTime.Now;
                        StartProgressTimer();
                    }
                    else
                    {
                        StopProgressTimer();
                    }
                }
                else if (e.PropertyName == nameof(QueueManager.CompletedOperations) ||
                         e.PropertyName == nameof(QueueManager.TotalOperations))
                {
                    UpdateProgress();
                }
                
                UpdateUI();
            });
        }

        private void StartProgressTimer()
        {
            // Update progress UI every 500ms to show live time elapsed and estimated time remaining
            _progressTimer = new System.Windows.Threading.DispatcherTimer
            {
                Interval = TimeSpan.FromMilliseconds(500)
            };
            _progressTimer.Tick += ProgressTimer_Tick;
            _progressTimer.Start();
        }

        private void StopProgressTimer()
        {
            if (_progressTimer != null)
            {
                _progressTimer.Stop();
                _progressTimer.Tick -= ProgressTimer_Tick;
                _progressTimer = null;
            }
        }

        private void ProgressTimer_Tick(object? sender, EventArgs e)
        {
            if (_queueManager == null || !_queueManager.IsProcessing) return;

            var elapsed = DateTime.Now - _operationStartTime;
            var progress = _queueManager.OverallProgress;

            // Calculate estimated time remaining
            string timeInfo;
            if (progress > 0 && progress < 100)
            {
                var estimatedTotal = elapsed.TotalSeconds / (progress / 100.0);
                var remaining = estimatedTotal - elapsed.TotalSeconds;
                timeInfo = $"Elapsed: {FormatTimeRemaining(elapsed.TotalSeconds)} • Remaining: ~{FormatTimeRemaining(remaining)}";
            }
            else
            {
                timeInfo = $"Elapsed: {FormatTimeRemaining(elapsed.TotalSeconds)}";
            }

            // Update status with time info
            if (!StatusText.Text.Contains("Failed") && !StatusText.Text.Contains("Completed"))
            {
                var currentOp = _queueManager.Queue.FirstOrDefault(op => op.Status == OperationStatus.InProgress);
                if (currentOp != null)
                {
                    StatusText.Text = $"Processing: {currentOp.Description} • {timeInfo}";
                }
                else
                {
                    StatusText.Text = $"Processing queue... • {timeInfo}";
                }
            }
        }

        private void Queue_CollectionChanged(object? sender, System.Collections.Specialized.NotifyCollectionChangedEventArgs e)
        {
            Dispatcher.Invoke(UpdateUI);
        }

        private void QueueManager_OperationCompleted(object? sender, QueuedOperation e)
        {
            Dispatcher.Invoke(() =>
            {
                StatusText.Text = $"Completed: {e.Description}";
            });
        }

        private void QueueManager_OperationFailed(object? sender, QueuedOperation e)
        {
            Dispatcher.Invoke(() =>
            {
                StatusText.Text = $"Failed: {e.Description}";
            });
        }

        private void QueueManager_QueueCompleted(object? sender, EventArgs e)
        {
            Dispatcher.Invoke(() =>
            {
                if (_queueManager == null) return;

                var elapsed = DateTime.Now - _operationStartTime;
                StatusText.Text = $"Queue completed in {FormatTimeRemaining(elapsed.TotalSeconds)}";
                
                MessageBox.Show(
                    $"Queue processing completed!\n\n" +
                    $"Completed: {_queueManager.CompletedOperations}\n" +
                    $"Failed: {_queueManager.FailedOperations}\n" +
                    $"Duration: {FormatTimeRemaining(elapsed.TotalSeconds)}",
                    "Queue Complete",
                    MessageBoxButton.OK,
                    _queueManager.FailedOperations > 0 ? MessageBoxImage.Warning : MessageBoxImage.Information);
            });
        }

        private void UpdateUI()
        {
            if (_queueManager == null) return;

            var pendingCount = _queueManager.Queue.Count(op => op.Status == OperationStatus.Pending);
            var totalCount = _queueManager.Queue.Count;

            // Update empty state
            EmptyState.Visibility = totalCount == 0 ? Visibility.Visible : Visibility.Collapsed;
            QueueScroller.Visibility = totalCount > 0 ? Visibility.Visible : Visibility.Collapsed;

            // Update summary
            QueueSummaryText.Text = totalCount == 0 
                ? "No operations queued" 
                : $"{totalCount} operation{(totalCount != 1 ? "s" : "")} • {pendingCount} pending";

            // Update buttons
            StartQueueButton.IsEnabled = _queueManager.CanStartQueue;
            ClearPendingButton.IsEnabled = _queueManager.CanAddOperation && pendingCount > 0;
            ClearCompletedButton.IsEnabled = _queueManager.Queue.Any(op => 
                op.Status == OperationStatus.Completed || 
                op.Status == OperationStatus.Failed ||
                op.Status == OperationStatus.Cancelled);
        }

        private void UpdateProcessingState()
        {
            if (_queueManager == null) return;

            if (_queueManager.IsProcessing)
            {
                StartQueueButton.Visibility = Visibility.Collapsed;
                CancelQueueButton.Visibility = Visibility.Visible;
                ProgressPanel.Visibility = Visibility.Visible;
                StatusText.Text = "Processing queue...";
                OverallProgressBar.Value = 0;
            }
            else
            {
                StartQueueButton.Visibility = Visibility.Visible;
                CancelQueueButton.Visibility = Visibility.Collapsed;
                ProgressPanel.Visibility = Visibility.Collapsed;
                StatusText.Text = "Ready to process queue";
            }
        }

        private void UpdateProgress()
        {
            if (_queueManager == null) return;

            ProgressText.Text = $"{_queueManager.CompletedOperations} / {_queueManager.TotalOperations} operations";
            OverallProgressBar.Value = _queueManager.OverallProgress;
        }

        private string FormatTimeRemaining(double seconds)
        {
            if (double.IsNaN(seconds) || double.IsInfinity(seconds) || seconds < 0)
                return "calculating...";

            if (seconds < 1) return "<1s";
            if (seconds < 60) return $"{(int)seconds}s";
            if (seconds < 3600) 
            {
                int minutes = (int)(seconds / 60);
                int remainingSecs = (int)(seconds % 60);
                return remainingSecs > 0 ? $"{minutes}m {remainingSecs}s" : $"{minutes}m";
            }
            
            int hours = (int)(seconds / 3600);
            int remainingMins = (int)((seconds % 3600) / 60);
            return remainingMins > 0 ? $"{hours}h {remainingMins}m" : $"{hours}h";
        }

        private async void StartQueueButton_Click(object sender, RoutedEventArgs e)
        {
            if (_queueManager == null) return;

            try
            {
                // Callback to ask for destination if needed
                string? GetDestination(ExportOperation exportOp)
                {
                    // Generate proper default filename for the export
                    string defaultFileName = ArchiveSettings.GetExportFileName(exportOp.Username);
                    
                    var dialog = new Microsoft.Win32.SaveFileDialog
                    {
                        Title = $"Select destination for '{exportOp.Username}'",
                        FileName = defaultFileName,
                        Filter = ArchiveSettings.FileFilter,
                        AddExtension = true,
                        OverwritePrompt = true
                    };

                    if (dialog.ShowDialog() == true)
                    {
                        return System.IO.Path.GetDirectoryName(dialog.FileName);
                    }

                    return null;
                }

                var started = await _queueManager.StartQueueAsync(GetDestination);
                
                if (!started)
                {
                    StatusText.Text = "Queue start cancelled - missing destinations";
                }
            }
            catch (Exception ex)
            {
                MessageBox.Show(
                    $"Error processing queue: {ex.Message}",
                    "Queue Error",
                    MessageBoxButton.OK,
                    MessageBoxImage.Error);
            }
        }

        private void CancelQueueButton_Click(object sender, RoutedEventArgs e)
        {
            if (_queueManager == null) return;

            var result = MessageBox.Show(
                "Are you sure you want to stop queue processing?\n\nCurrent operation will be cancelled.",
                "Stop Queue",
                MessageBoxButton.YesNo,
                MessageBoxImage.Question);

            if (result == MessageBoxResult.Yes)
            {
                _queueManager.CancelQueue();
                StatusText.Text = "Queue cancelled";
            }
        }

        private void ClearPendingButton_Click(object sender, RoutedEventArgs e)
        {
            if (_queueManager == null) return;

            var pendingCount = _queueManager.Queue.Count(op => op.Status == OperationStatus.Pending);
            
            var result = MessageBox.Show(
                $"Remove all {pendingCount} pending operation{(pendingCount != 1 ? "s" : "")} from queue?",
                "Clear Pending",
                MessageBoxButton.YesNo,
                MessageBoxImage.Question);

            if (result == MessageBoxResult.Yes)
            {
                _queueManager.ClearPending();
                StatusText.Text = $"Removed {pendingCount} pending operation{(pendingCount != 1 ? "s" : "")}";
            }
        }

        private void ClearCompletedButton_Click(object sender, RoutedEventArgs e)
        {
            if (_queueManager == null) return;

            var completedCount = _queueManager.Queue.Count(op => 
                op.Status == OperationStatus.Completed || 
                op.Status == OperationStatus.Failed ||
                op.Status == OperationStatus.Cancelled);

            _queueManager.ClearCompleted();
            StatusText.Text = $"Removed {completedCount} completed operation{(completedCount != 1 ? "s" : "")}";
        }

        private void RemoveButton_Click(object sender, RoutedEventArgs e)
        {
            if (_queueManager == null) return;
            
            if (sender is Button button && button.Tag is QueuedOperation operation)
            {
                try
                {
                    _queueManager.RemoveOperation(operation);
                    StatusText.Text = $"Removed: {operation.Description}";
                }
                catch (InvalidOperationException ex)
                {
                    MessageBox.Show(ex.Message, "Cannot Remove", MessageBoxButton.OK, MessageBoxImage.Warning);
                }
            }
        }

        private void MoveUpButton_Click(object sender, RoutedEventArgs e)
        {
            if (_queueManager == null) return;
            
            if (sender is Button button && button.Tag is QueuedOperation operation)
            {
                _queueManager.MoveUp(operation);
            }
        }

        private void MoveDownButton_Click(object sender, RoutedEventArgs e)
        {
            if (_queueManager == null) return;
            
            if (sender is Button button && button.Tag is QueuedOperation operation)
            {
                _queueManager.MoveDown(operation);
            }
        }
    }
}

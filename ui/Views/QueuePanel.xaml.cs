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
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Resources;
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
        private readonly LocalizationManager _loc = LocalizationManager.Instance;

        // Localization shortcut
        private string L(string key) => _loc[key];
        private string L(string key, params object[] args)
        {
            var format = _loc[key];
            try { return string.Format(format, args); } catch { return format; }
        }

        public QueuePanel()
        {
            System.Diagnostics.Debug.WriteLine("[QueuePanel] Constructor started");
            
            try
            {
                InitializeComponent();
                System.Diagnostics.Debug.WriteLine("[QueuePanel] InitializeComponent completed");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[QueuePanel] InitializeComponent FAILED: {ex.Message}");
                System.Diagnostics.Debug.WriteLine($"[QueuePanel] Inner: {ex.InnerException?.Message}");
                throw;
            }
            System.Diagnostics.Debug.WriteLine("[QueuePanel] Constructor completed");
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
            
            // Subscribe to detailed progress updates
            _queueManager.DetailedProgress.PropertyChanged += DetailedProgress_PropertyChanged;

            UpdateUI();
        }

        private void DetailedProgress_PropertyChanged(object? sender, System.ComponentModel.PropertyChangedEventArgs e)
        {
            // Since DetailedProgress already uses BeginInvoke, we may already be on the UI thread
            // Use BeginInvoke for consistency and to batch UI updates
            Dispatcher.BeginInvoke(() =>
            {
                if (_queueManager == null) return;
                
                var dp = _queueManager.DetailedProgress;
                
                // Update detailed progress UI elements based on property changes
                switch (e.PropertyName)
                {
                    case nameof(DetailedProgress.CurrentFileName):
                        CurrentFileText.Text = string.IsNullOrEmpty(dp.CurrentFileName) 
                            ? (string.IsNullOrEmpty(dp.CurrentStage) ? "-" : dp.CurrentStage)
                            : dp.CurrentFileName;
                        break;
                        
                    case nameof(DetailedProgress.BytesProgressText):
                        DataProgressText.Text = dp.BytesProgressText;
                        break;
                        
                    case nameof(DetailedProgress.SpeedText):
                    case nameof(DetailedProgress.TimeRemainingText):
                        var speedPart = string.IsNullOrEmpty(dp.SpeedText) ? "-" : dp.SpeedText;
                        var etaPart = string.IsNullOrEmpty(dp.TimeRemainingText) ? "" : $" / {dp.TimeRemainingText}";
                        SpeedEtaText.Text = speedPart + etaPart;
                        break;
                        
                    case nameof(DetailedProgress.StageText):
                    case nameof(DetailedProgress.CurrentStage):
                        ProgressStageText.Text = dp.StageText;
                        // Also update current file text with stage info when no file-level info is available
                        if (string.IsNullOrEmpty(dp.CurrentFileName))
                        {
                            CurrentFileText.Text = string.IsNullOrEmpty(dp.CurrentStage) ? "-" : dp.CurrentStage;
                        }
                        break;
                }
            }, System.Windows.Threading.DispatcherPriority.DataBind);
        }

        private void QueueManager_PropertyChanged(object? sender, System.ComponentModel.PropertyChangedEventArgs e)
        {
            Dispatcher.BeginInvoke(() =>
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
            }, System.Windows.Threading.DispatcherPriority.DataBind);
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

            var elapsed = DateTime.UtcNow - _operationStartTime;
            var progress = _queueManager.OverallProgress;

            string timeInfo;
            if (progress > 0 && progress < 100)
            {
                var estimatedTotal = elapsed.TotalSeconds / (progress / 100.0);
                var remaining = estimatedTotal - elapsed.TotalSeconds;
                timeInfo = $"{L("Shared.Status_Elapsed")}: {FormatTimeRemaining(elapsed.TotalSeconds)} - {L("Shared.Status_Remaining")}: ~{FormatTimeRemaining(remaining)}";
            }
            else
            {
                timeInfo = $"{L("Shared.Status_Elapsed")}: {FormatTimeRemaining(elapsed.TotalSeconds)}";
            }

            if (!StatusText.Text.Contains(L("Shared.Operation_Failed")) && !StatusText.Text.Contains(L("Shared.Operation_Completed")))
            {
                var currentOp = _queueManager.Queue.FirstOrDefault(op => op.Status == OperationStatus.InProgress);
                if (currentOp != null)
                {
                    StatusText.Text = $"{L("Queue.Queue_Processing")}: {currentOp.Description} - {timeInfo}";
                }
                else
                {
                    StatusText.Text = $"{L("Queue.Queue_Processing")}... - {timeInfo}";
                }
            }
            
            // Update percentage display
            ProgressPercentText.Text = $"{progress}%";
        }

        private void Queue_CollectionChanged(object? sender, System.Collections.Specialized.NotifyCollectionChangedEventArgs e)
        {
            Dispatcher.BeginInvoke(UpdateUI, System.Windows.Threading.DispatcherPriority.DataBind);
        }

        private void QueueManager_OperationCompleted(object? sender, QueuedOperation e)
        {
            Dispatcher.BeginInvoke(() =>
            {
                StatusText.Text = $"{L("Shared.Operation_Completed")}: {e.Description}";
            });
        }

        private void QueueManager_OperationFailed(object? sender, QueuedOperation e)
        {
            Dispatcher.BeginInvoke(() =>
            {
                StatusText.Text = $"{L("Shared.Operation_Failed")}: {e.Description}";
                
                // If this was the last operation, stop the timer immediately
                if (_queueManager != null && !_queueManager.Queue.Any(op => op.Status == OperationStatus.InProgress || op.Status == OperationStatus.Pending))
                {
                    StopProgressTimer();
                }
            });
        }

        private void QueueManager_QueueCompleted(object? sender, EventArgs e)
        {
            Dispatcher.BeginInvoke(() =>
            {
                if (_queueManager == null) return;

                var elapsed = DateTime.UtcNow - _operationStartTime;
                StatusText.Text = L("Queue.Queue_Completed", FormatTimeRemaining(elapsed.TotalSeconds));

                var ownerWindow = Window.GetWindow(this);
                ThemedMessageBoxWindow.Show(
                    L("Shared.Message_QueueComplete", _queueManager.CompletedOperations, _queueManager.FailedOperations, FormatTimeRemaining(elapsed.TotalSeconds)),
                    L("Queue.Queue_Title"),
                    MessageBoxButton.OK,
                    _queueManager.FailedOperations > 0 ? MessageBoxImage.Warning : MessageBoxImage.Information,
                    ownerWindow);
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
                ? L("Queue.Queue_Empty")
                : L("Queue.Queue_Summary", totalCount, pendingCount);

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
                DetailedProgressGrid.Visibility = Visibility.Visible;
                StatusText.Text = L("Queue.Queue_Processing") + "...";
                OverallProgressBar.Value = 0;
                ProgressPercentText.Text = "0%";

                // Reset detailed progress display
                CurrentFileText.Text = "-";
                DataProgressText.Text = L("Shared.Status_Calculating");
                SpeedEtaText.Text = "-";
                ProgressStageText.Text = L("Shared.Status_Preparing");
            }
            else
            {
                StartQueueButton.Visibility = Visibility.Visible;
                CancelQueueButton.Visibility = Visibility.Collapsed;
                ProgressPanel.Visibility = Visibility.Collapsed;
                DetailedProgressGrid.Visibility = Visibility.Collapsed;
                StatusText.Text = L("Shared.Status_Ready");
            }
        }

        private void UpdateProgress()
        {
            if (_queueManager == null) return;

            ProgressText.Text = $"{_queueManager.CompletedOperations} / {_queueManager.TotalOperations}";
            OverallProgressBar.Value = _queueManager.OverallProgress;
            ProgressPercentText.Text = $"{_queueManager.OverallProgress}%";
        }

        private static string FormatTimeRemaining(double seconds)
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
                        Title = L("Queue.Queue_SetDestination") + $" '{exportOp.Username}'",
                        FileName = defaultFileName,
                        Filter = ArchiveSettings.FileFilter,
                        AddExtension = true,
                        OverwritePrompt = true
                    };

                    if (dialog.ShowDialog() == true)
                    {
                        // Return the full file path, not just the directory
                        // The C++ backend expects a directory path and will generate the filename
                        // So we return the directory containing the user's chosen location
                        var directory = System.IO.Path.GetDirectoryName(dialog.FileName);
                        
                        // Store the custom filename if user changed it (for future use)
                        var customFileName = System.IO.Path.GetFileName(dialog.FileName);
                        if (!string.IsNullOrEmpty(customFileName) && 
                            customFileName != defaultFileName)
                        {
                            // User provided custom name - store it in the operation for reference
                            // The backend C++ handles the actual filename generation
                            System.Diagnostics.Debug.WriteLine($"Custom export filename requested: {customFileName}");
                        }
                        
                        return directory;
                    }

                    return null;
                }

                var started = await _queueManager.StartQueueAsync(GetDestination);
                
                if (!started)
                {
                    StatusText.Text = L("Queue.Queue_MissingDestination");
                }
            }
            catch (Exception ex)
            {
                ThemedMessageBoxWindow.Show(
                    $"{L("Shared.Common_Error")}: {ex.Message}",
                    L("Shared.Common_Error"),
                    MessageBoxButton.OK,
                    MessageBoxImage.Error,
                    Window.GetWindow(this));
            }
        }

        private void CancelQueueButton_Click(object sender, RoutedEventArgs e)
        {
            if (_queueManager == null) return;

            var result = ThemedMessageBoxWindow.Show(
                L("Queue.Queue_StopConfirm"),
                L("Shared.Message_Confirm"),
                MessageBoxButton.YesNo,
                MessageBoxImage.Question,
                Window.GetWindow(this));

            if (result == MessageBoxResult.Yes)
            {
                _queueManager.CancelQueue();
                StatusText.Text = L("Queue.Queue_Cancelled");
            }
        }

        private void ClearPendingButton_Click(object sender, RoutedEventArgs e)
        {
            if (_queueManager == null) return;

            var pendingCount = _queueManager.Queue.Count(op => op.Status == OperationStatus.Pending);
            
            var result = ThemedMessageBoxWindow.Show(
                L("Shared.Message_ClearPending", pendingCount),
                L("Shared.Message_Confirm"),
                MessageBoxButton.YesNo,
                MessageBoxImage.Question,
                Window.GetWindow(this));

            if (result == MessageBoxResult.Yes)
            {
                _queueManager.ClearPending();
                StatusText.Text = L("Shared.Queue_Cleared");
            }
        }

        private void ClearCompletedButton_Click(object sender, RoutedEventArgs e)
        {
            if (_queueManager == null) return;

            _queueManager.ClearCompleted();
            StatusText.Text = L("Shared.Queue_Cleared");
        }

        private void RemoveButton_Click(object sender, RoutedEventArgs e)
        {
            if (_queueManager == null) return;
            
            if (sender is Button button && button.Tag is QueuedOperation operation)
            {
                try
                {
                    _queueManager.RemoveOperation(operation);
                    StatusText.Text = $"{L("Shared.Common_Removed")}: {operation.Description}";
                }
                catch (InvalidOperationException ex)
                {
                    ThemedMessageBoxWindow.Show(ex.Message, L("Shared.Message_Warning"), MessageBoxButton.OK, MessageBoxImage.Warning, Window.GetWindow(this));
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

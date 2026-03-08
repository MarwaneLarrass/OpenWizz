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
using System.ComponentModel;
using System.Threading;
using System.Windows;
using OpenWizz.UI.Resources;

namespace OpenWizz.UI.Views;

/// <summary>
/// Dialog for showing download/installation progress
/// </summary>
public partial class ProgressDialog : Window
{
    private readonly LocalizationManager _loc = LocalizationManager.Instance;
    private CancellationTokenSource? _cancellationTokenSource;
    private bool _isComplete;
    
    // Throttling for high-frequency updates
    private int _lastReportedPercent = -1;
    private long _lastReportedBytes;
    private DateTime _lastBytesUpdate = DateTime.MinValue;
    private static readonly TimeSpan _bytesUpdateInterval = TimeSpan.FromMilliseconds(100);

        public ProgressDialog()
        {
            InitializeComponent();
            _cancellationTokenSource = new CancellationTokenSource();
        }

        /// <summary>
        /// Gets the cancellation token for canceling the operation
        /// </summary>
        public CancellationToken CancellationToken => _cancellationTokenSource?.Token ?? CancellationToken.None;

        /// <summary>
        /// Gets or sets the main title text (hides inherited Window.Title)
        /// </summary>
        public new string Title
        {
            get => TitleText.Text;
            set => TitleText.Text = value;
        }

        /// <summary>
        /// Gets or sets the subtitle text
        /// </summary>
        public string Subtitle
        {
            get => SubtitleText.Text;
            set
            {
                SubtitleText.Text = value;
                SubtitleText.Visibility = string.IsNullOrWhiteSpace(value) ? Visibility.Collapsed : Visibility.Visible;
            }
        }

        /// <summary>
        /// Gets or sets the status message
        /// </summary>
        public string Message
        {
            get => MessageText.Text;
            set => MessageText.Text = value;
        }

        /// <summary>
        /// Gets or sets whether to show indeterminate progress
        /// </summary>
        public bool IsIndeterminate
        {
            get => IndeterminateProgressBar.Visibility == Visibility.Visible;
            set
            {
                if (value)
                {
                    IndeterminateProgressBar.Visibility = Visibility.Visible;
                    DeterminateProgressBar.Visibility = Visibility.Collapsed;
                    ProgressText.Text = _loc["Shared.Common_PleaseWait"];
                }
                else
                {
                    IndeterminateProgressBar.Visibility = Visibility.Collapsed;
                    DeterminateProgressBar.Visibility = Visibility.Visible;
                }
            }
        }

        /// <summary>
        /// Updates the progress bar value (0-100)
        /// </summary>
        public void UpdateProgress(int percentage)
        {
            // Throttle updates - only update if changed by at least 1% or at 100%
            if (percentage != 100 && Math.Abs(percentage - _lastReportedPercent) < 1)
            {
                return;
            }
            _lastReportedPercent = percentage;
            
            // Use BeginInvoke for non-blocking UI update
            Dispatcher.BeginInvoke(() =>
            {
                DeterminateProgressBar.Value = Math.Clamp(percentage, 0, 100);
                ProgressText.Text = $"{percentage}%";
            });
        }

        /// <summary>
        /// Updates the progress with bytes downloaded
        /// </summary>
        public void UpdateProgress(long bytesDownloaded, long totalBytes)
        {
        // Throttle bytes updates to avoid UI flooding
        var now = DateTime.UtcNow;
        if (bytesDownloaded < totalBytes && now - _lastBytesUpdate < _bytesUpdateInterval)
        {
            return;
        }
            _lastBytesUpdate = now;
            _lastReportedBytes = bytesDownloaded;
            
            // Capture values for closure
            long capturedBytesDownloaded = bytesDownloaded;
            long capturedTotalBytes = totalBytes;
            
            // Use BeginInvoke for non-blocking UI update
            Dispatcher.BeginInvoke(() =>
            {
                if (capturedTotalBytes > 0)
                {
                    int percentage = (int)((capturedBytesDownloaded * 100) / capturedTotalBytes);
                    DeterminateProgressBar.Value = percentage;
                    
                    string downloadedStr = FormatBytes(capturedBytesDownloaded);
                    string totalStr = FormatBytes(capturedTotalBytes);
                    ProgressText.Text = $"{percentage}% ({downloadedStr} / {totalStr})";
                }
                else
                {
                    ProgressText.Text = FormatBytes(capturedBytesDownloaded);
                }
            });
        }

        /// <summary>
        /// Updates the status message
        /// </summary>
        public void UpdateStatus(string status)
        {
            Dispatcher.BeginInvoke(() => MessageText.Text = status);
        }

        /// <summary>
        /// Adds a detailed status line (shown in scrollable area)
        /// </summary>
        public void AppendDetailedStatus(string line)
        {
            Dispatcher.BeginInvoke(() =>
            {
                if (DetailedStatusText.Visibility == Visibility.Collapsed)
                {
                    DetailedStatusText.Visibility = Visibility.Visible;
                }

                DetailedStatusText.Text += line + Environment.NewLine;
            });
        }

        /// <summary>
        /// Marks the operation as complete without changing the UI.
        /// Use before calling Close() to bypass the cancel confirmation dialog.
        /// </summary>
        public void SetComplete()
        {
            _isComplete = true;
        }

        /// <summary>
        /// Marks the operation as complete.
        /// Note: Uses synchronous Invoke to ensure dialog state is updated immediately.
        /// </summary>
        public void MarkComplete(bool success, string message = "")
        {
            Dispatcher.BeginInvoke(() =>
            {
                _isComplete = true;
                CancelButton.Visibility = Visibility.Collapsed;
                CloseButton.Visibility = Visibility.Visible;

                if (success)
                {
                    TitleText.Text = "Installation Complete";
                    MessageText.Text = string.IsNullOrWhiteSpace(message) 
                        ? "The dependency was installed successfully." 
                        : message;
                    DeterminateProgressBar.Value = 100;
                    ProgressText.Text = "100%";
                }
                else
                {
                    TitleText.Text = "Installation Failed";
                    MessageText.Text = string.IsNullOrWhiteSpace(message) 
                        ? "An error occurred during installation." 
                        : message;
                }

                IsIndeterminate = false;
            });
        }

        private void CancelButton_Click(object sender, RoutedEventArgs e)
        {
            if (!_isComplete)
            {
                _cancellationTokenSource?.Cancel();
                MessageText.Text = _loc["Shared.Status_Cancelling"];
                CancelButton.IsEnabled = false;
            }
        }

        private void CloseButton_Click(object sender, RoutedEventArgs e)
        {
            DialogResult = _isComplete;
            Close();
        }

        protected override void OnClosing(CancelEventArgs e)
        {
            // If not complete and not canceled, ask for confirmation
            if (!_isComplete && _cancellationTokenSource?.IsCancellationRequested == false)
            {
                var result = ThemedMessageBoxWindow.Show(
                    _loc["Shared.Dialog_CancelOperation_Message"],
                    _loc["Shared.Dialog_CancelOperation_Title"],
                    MessageBoxButton.YesNo,
                    MessageBoxImage.Warning);

                if (result == MessageBoxResult.No)
                {
                    e.Cancel = true;
                    return;
                }

                _cancellationTokenSource?.Cancel();
            }

            base.OnClosing(e);
        }

        protected override void OnClosed(EventArgs e)
        {
            _cancellationTokenSource?.Dispose();
            base.OnClosed(e);
        }

        private static string FormatBytes(long bytes)
        {
            string[] sizes = { "B", "KB", "MB", "GB" };
            double len = bytes;
            int order = 0;

            while (len >= 1024 && order < sizes.Length - 1)
            {
                order++;
                len /= 1024;
            }

        return $"{len:0.##} {sizes[order]}";
    }
}

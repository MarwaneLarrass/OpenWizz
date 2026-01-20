// ============================================================================
// ProgressDialog.xaml.cs
// Code-behind for progress dialog showing download/install status
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

using System;
using System.ComponentModel;
using System.Threading;
using System.Windows;

namespace OpenWizz.UI.Views
{
    /// <summary>
    /// Dialog for showing download/installation progress
    /// </summary>
    public partial class ProgressDialog : Window
    {
        private CancellationTokenSource? _cancellationTokenSource;
        private bool _isComplete;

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
                    ProgressText.Text = "Please wait...";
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
            Dispatcher.Invoke(() =>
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
            Dispatcher.Invoke(() =>
            {
                if (totalBytes > 0)
                {
                    int percentage = (int)((bytesDownloaded * 100) / totalBytes);
                    DeterminateProgressBar.Value = percentage;
                    
                    string downloadedStr = FormatBytes(bytesDownloaded);
                    string totalStr = FormatBytes(totalBytes);
                    ProgressText.Text = $"{percentage}% ({downloadedStr} / {totalStr})";
                }
                else
                {
                    ProgressText.Text = FormatBytes(bytesDownloaded);
                }
            });
        }

        /// <summary>
        /// Updates the status message
        /// </summary>
        public void UpdateStatus(string status)
        {
            Dispatcher.Invoke(() => MessageText.Text = status);
        }

        /// <summary>
        /// Adds a detailed status line (shown in scrollable area)
        /// </summary>
        public void AppendDetailedStatus(string line)
        {
            Dispatcher.Invoke(() =>
            {
                if (DetailedStatusText.Visibility == Visibility.Collapsed)
                {
                    DetailedStatusText.Visibility = Visibility.Visible;
                }

                DetailedStatusText.Text += line + Environment.NewLine;
            });
        }

        /// <summary>
        /// Marks the operation as complete
        /// </summary>
        public void MarkComplete(bool success, string message = "")
        {
            Dispatcher.Invoke(() =>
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
                MessageText.Text = "Canceling...";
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
                var result = MessageBox.Show(
                    "An operation is in progress. Are you sure you want to cancel?",
                    "Cancel Operation",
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
}

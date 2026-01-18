// ============================================================================
// DashboardView.xaml.cs
// Smart Dashboard - Single-View Interface Code-Behind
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
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using Microsoft.Win32;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Models;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.Views
{
    /// <summary>
    /// Smart Dashboard - Single-view interface for Export/Import operations
    /// </summary>
    public partial class DashboardView : UserControl
    {
        private readonly LocalizationService? _loc;
        private ICoreApiService? _coreApi;
        private QueueManager? _queueManager;
        
        private List<UserProfile> _profiles = [];
        private CancellationTokenSource? _cancellationTokenSource;
        private bool _isOperationRunning = false;
        private bool _isExportMode = true;
        private bool _isLoaded = false;
        
        // State tracking for validation
        private UserProfile? _selectedProfile;
        private string _exportDestination = string.Empty;
        private string _importArchivePath = string.Empty;
        private string _selectedTargetAccount = string.Empty;
        private bool _isArchiveEncrypted = false;

        // Helper to get localized string with fallback
        private string L(string key) => _loc?.GetString(key) ?? key;
        
        public DashboardView()
        {
            System.Diagnostics.Debug.WriteLine("[DashboardView] Constructor started");
            
            // Initialize localization service first
            try
            {
                _loc = LocalizationService.Instance;
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[DashboardView] LocalizationService init failed: {ex.Message}");
            }
            
            try
            {
                InitializeComponent();
                System.Diagnostics.Debug.WriteLine("[DashboardView] InitializeComponent completed");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[DashboardView] InitializeComponent failed: {ex.Message}");
                System.Diagnostics.Debug.WriteLine($"[DashboardView] Inner: {ex.InnerException?.Message}");
                throw;
            }
            Loaded += DashboardView_Loaded;
            System.Diagnostics.Debug.WriteLine("[DashboardView] Constructor completed");
        }

        /// <summary>
        /// Initialize the dashboard with a CoreApiService and QueueManager
        /// </summary>
        public void Initialize(ICoreApiService coreApi, QueueManager queueManager)
        {
            _coreApi = coreApi;
            _queueManager = queueManager;
        }

        private async void DashboardView_Loaded(object sender, RoutedEventArgs e)
        {
            // Initialize core API if not already done
            if (_coreApi == null)
            {
                try
                {
                    _coreApi = new CoreApiService();
                    _queueManager = new QueueManager(_coreApi);
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"CoreAPI initialization failed: {ex.Message}");
                }
            }
            
            await LoadProfilesAsync();
            LoadTargetAccounts();
            
            // Set default export destination
            SetDefaultExportDestination();
            
            UpdateValidationState();
            
            // Mark as loaded to allow event handlers to execute
            _isLoaded = true;
        }
        
        /// <summary>
        /// Sets a default export destination path
        /// </summary>
        private void SetDefaultExportDestination()
        {
            try
            {
                if (ExportDestinationBox == null) return;
                
                // Use user's Desktop or Documents folder as default
                string defaultPath = Environment.GetFolderPath(Environment.SpecialFolder.Desktop);
                if (string.IsNullOrEmpty(defaultPath))
                {
                    defaultPath = Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments);
                }
                
                // Create OpenWizz subfolder path
                if (!string.IsNullOrEmpty(defaultPath))
                {
                    defaultPath = Path.Combine(defaultPath, "OpenWizz Exports");
                    ExportDestinationBox.Text = defaultPath;
                    _exportDestination = defaultPath;
                }
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[DashboardView] Failed to set default destination: {ex.Message}");
            }
        }

        #region Profile Loading

        private async Task LoadProfilesAsync()
        {
            try
            {
                if (_coreApi == null)
                {
                    System.Diagnostics.Debug.WriteLine("[DashboardView] LoadProfilesAsync: _coreApi is null");
                    return;
                }

                System.Diagnostics.Debug.WriteLine("[DashboardView] Initializing CoreAPI...");
                await Task.Run(() => _coreApi.Initialize());
                
                System.Diagnostics.Debug.WriteLine("[DashboardView] Fetching profiles...");
                var allProfiles = await Task.Run(() => _coreApi.GetProfiles());
                
                if (allProfiles == null)
                {
                    System.Diagnostics.Debug.WriteLine("[DashboardView] GetProfiles returned null");
                    _profiles = [];
                }
                else
                {
                    _profiles = [.. allProfiles
                        .Where(p => p != null && p.CanExport && !p.IsSystemProfile)
                        .OrderBy(p => p.Username)];
                    System.Diagnostics.Debug.WriteLine($"[DashboardView] Loaded {_profiles.Count} profiles");
                }

                if (ProfileCombo != null)
                {
                    ProfileCombo.ItemsSource = _profiles;
                    
                    if (_profiles.Count > 0)
                    {
                        ProfileCombo.SelectedIndex = 0;
                    }
                }
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[DashboardView] Failed to load profiles: {ex.Message}");
                System.Diagnostics.Debug.WriteLine($"[DashboardView] Stack trace: {ex.StackTrace}");
            }
        }

        private void LoadTargetAccounts()
        {
            try
            {
                if (TargetAccountCombo == null) return;
                
                var accounts = new List<string>();
                
                // Add existing profiles as targets
                if (_profiles.Count > 0)
                {
                    accounts.AddRange(_profiles.Select(p => p.Username));
                }
                
                // Add current user if not in list
                var currentUser = Environment.UserName;
                if (!accounts.Contains(currentUser, StringComparer.OrdinalIgnoreCase))
                {
                    accounts.Insert(0, currentUser);
                }

                TargetAccountCombo.ItemsSource = accounts;
                
                if (accounts.Count > 0)
                {
                    TargetAccountCombo.SelectedIndex = 0;
                }
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[DashboardView] Failed to load target accounts: {ex.Message}");
            }
        }

        #endregion

        #region Mode Switching

        private void OperationMode_Changed(object sender, RoutedEventArgs e)
        {

            // Prevent running before controls are loaded
            if (!_isLoaded)
                return;
            // Null checks for all referenced UI elements
            if (ExportModeRadio == null || ExportSourcePanel == null || ImportSourcePanel == null ||
                ExportOptionsPanel == null || ImportOptionsPanel == null || StartButtonText == null || _loc == null)
            {
                System.Diagnostics.Debug.WriteLine("[DashboardView] OperationMode_Changed: One or more UI elements are null.");
                return;
            }

            _isExportMode = ExportModeRadio.IsChecked == true;

            // Toggle panels
            ExportSourcePanel.Visibility = _isExportMode ? Visibility.Visible : Visibility.Collapsed;
            ImportSourcePanel.Visibility = _isExportMode ? Visibility.Collapsed : Visibility.Visible;
            ExportOptionsPanel.Visibility = _isExportMode ? Visibility.Visible : Visibility.Collapsed;
            ImportOptionsPanel.Visibility = _isExportMode ? Visibility.Collapsed : Visibility.Visible;

            // Update button text
            StartButtonText.Text = _isExportMode
                ? L("Dashboard.StartExport")
                : L("Dashboard.StartImport");

            UpdateValidationState();
        }

        #endregion

        #region Export Mode Handlers

        private void ProfileCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (!_isLoaded || ProfileCombo == null) return;
            _selectedProfile = ProfileCombo.SelectedItem as UserProfile;
            UpdateValidationState();
        }

        private void DestinationBox_TextChanged(object sender, TextChangedEventArgs e)
        {
            if (!_isLoaded || ExportDestinationBox == null) return;
            _exportDestination = ExportDestinationBox.Text?.Trim() ?? string.Empty;
            UpdateValidationState();
        }

        private void BrowseExportDestination_Click(object sender, RoutedEventArgs e)
        {
            // Use WPF-compatible folder browser using OpenFileDialog with directory selection
            var dialog = new OpenFolderDialog
            {
                Title = L("Dialog.SelectDestination")
            };

            if (dialog.ShowDialog() == true && ExportDestinationBox != null)
            {
                ExportDestinationBox.Text = dialog.FolderName;
            }
        }

        private void EncryptCheck_Changed(object sender, RoutedEventArgs e)
        {
            if (!_isLoaded) return;
            if (EncryptExportCheck == null || ExportPasswordPanel == null) return;
            
            bool isEncryptEnabled = EncryptExportCheck.IsChecked == true;
            ExportPasswordPanel.Visibility = isEncryptEnabled ? Visibility.Visible : Visibility.Collapsed;
            
            if (!isEncryptEnabled)
            {
                ExportPasswordBox?.Clear();
                ExportConfirmPasswordBox?.Clear();
                if (PasswordMatchText is not null)
                    PasswordMatchText.Visibility = Visibility.Collapsed;
            }
            
            UpdateValidationState();
        }

        private void PasswordBox_PasswordChanged(object sender, RoutedEventArgs e)
        {
            if (!_isLoaded) return;
            UpdatePasswordMatchIndicator();
            UpdateValidationState();
        }

        private void UpdatePasswordMatchIndicator()
        {
            if (EncryptExportCheck?.IsChecked != true) return;
            if (ExportPasswordBox == null || ExportConfirmPasswordBox == null || PasswordMatchText == null) return;

            var password = ExportPasswordBox.Password;
            var confirm = ExportConfirmPasswordBox.Password;

            if (string.IsNullOrEmpty(password) && string.IsNullOrEmpty(confirm))
            {
                PasswordMatchText.Visibility = Visibility.Collapsed;
                return;
            }

            PasswordMatchText.Visibility = Visibility.Visible;

            if (password == confirm)
            {
                PasswordMatchText.Text = L("Settings.PasswordsMatch");
                PasswordMatchText.Foreground = FindResource("SuccessBrush") as Brush ?? Brushes.Green;
            }
            else
            {
                PasswordMatchText.Text = L("Settings.PasswordsNoMatch");
                PasswordMatchText.Foreground = FindResource("DangerBrush") as Brush ?? Brushes.Red;
            }
        }

        #endregion

        #region Import Mode Handlers

        private void ImportArchivePath_TextChanged(object sender, TextChangedEventArgs e)
        {
            if (!_isLoaded || ImportArchivePathBox == null) return;
            
            _importArchivePath = ImportArchivePathBox.Text?.Trim() ?? string.Empty;
            
            if (!string.IsNullOrEmpty(_importArchivePath) && File.Exists(_importArchivePath))
            {
                UpdateArchiveInfo(_importArchivePath);
                if (ArchiveInfoBorder != null)
                    ArchiveInfoBorder.Visibility = Visibility.Visible;
            }
            else
            {
                if (ArchiveInfoBorder != null)
                    ArchiveInfoBorder.Visibility = Visibility.Collapsed;
            }

            UpdateValidationState();
        }

        private void BrowseImportArchive_Click(object sender, RoutedEventArgs e)
        {
            var dialog = new OpenFileDialog
            {
                Title = L("Dialog.SelectArchive"),
                Filter = "Profile Archives (*.wizz;*.wizz.zip;*.zip;*.7z)|*.wizz;*.wizz.zip;*.zip;*.7z|All Files (*.*)|*.*",
                CheckFileExists = true
            };

            if (dialog.ShowDialog() == true && ImportArchivePathBox != null)
            {
                ImportArchivePathBox.Text = dialog.FileName;
            }
        }

        private void ImportArchive_DragOver(object sender, DragEventArgs e)
        {
            if (e.Data.GetDataPresent(DataFormats.FileDrop))
            {
                e.Effects = DragDropEffects.Copy;
            }
            else
            {
                e.Effects = DragDropEffects.None;
            }
            e.Handled = true;
        }

        private void ImportArchive_Drop(object sender, DragEventArgs e)
        {
            if (e.Data.GetDataPresent(DataFormats.FileDrop))
            {
                string[]? files = e.Data.GetData(DataFormats.FileDrop) as string[];
                if (files?.Length > 0 && ImportArchivePathBox != null)
                {
                    ImportArchivePathBox.Text = files[0];
                }
            }
        }

        private void UpdateArchiveInfo(string archivePath)
        {
            try
            {
                if (ArchiveSizeText == null || ArchiveFormatText == null || ArchiveCreatedText == null)
                    return;
                
                var fileInfo = new FileInfo(archivePath);
                
                ArchiveSizeText.Text = FormatSize(fileInfo.Length);
                ArchiveCreatedText.Text = fileInfo.CreationTime.ToString("MMM dd, yyyy");

                var ext = Path.GetExtension(archivePath).ToLowerInvariant();
                _isArchiveEncrypted = ext == ".7z" || archivePath.EndsWith(".wizz.7z", StringComparison.OrdinalIgnoreCase);
                
                if (_isArchiveEncrypted)
                {
                    ArchiveFormatText.Text = "7-Zip (Encrypted)";
                    if (ImportPasswordPanel != null)
                        ImportPasswordPanel.Visibility = Visibility.Visible;
                }
                else if (ext == ".zip" || archivePath.EndsWith(".wizz.zip", StringComparison.OrdinalIgnoreCase))
                {
                    ArchiveFormatText.Text = "ZIP";
                    if (ImportPasswordPanel != null)
                        ImportPasswordPanel.Visibility = Visibility.Collapsed;
                }
                else
                {
                    ArchiveFormatText.Text = "OpenWizz";
                    if (ImportPasswordPanel != null)
                        ImportPasswordPanel.Visibility = Visibility.Collapsed;
                }
            }
            catch
            {
                if (ArchiveSizeText != null)
                    ArchiveSizeText.Text = "-";
                if (ArchiveFormatText != null)
                    ArchiveFormatText.Text = "-";
                if (ArchiveCreatedText != null)
                    ArchiveCreatedText.Text = "-";
            }
        }

        private void TargetAccountCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (!_isLoaded || TargetAccountCombo == null) return;
            _selectedTargetAccount = TargetAccountCombo.SelectedItem?.ToString() ?? string.Empty;
            UpdateValidationState();
        }

        private void ImportPasswordBox_PasswordChanged(object sender, RoutedEventArgs e)
        {
            if (!_isLoaded) return;
            UpdateValidationState();
        }

        #endregion

        #region Validation & Button State

        private void UpdateValidationState()
        {
            // Guard against running before UI is fully initialized
            if (!_isLoaded || StartButton == null || ValidationText == null || ValidationIcon == null) return;
            
            var (canStart, message, icon, brush) = _isExportMode 
                ? ValidateExportState() 
                : ValidateImportState();

            // Update UI
            StartButton.IsEnabled = canStart && !_isOperationRunning;
            ValidationText.Text = message;
            ValidationIcon.Text = icon;
            ValidationIcon.Foreground = brush;
        }

        private (bool canStart, string message, string icon, Brush brush) ValidateExportState()
        {
            string icon = "\uE946"; // Info icon
            Brush brush = FindResource("TextSecondaryBrush") as Brush ?? Brushes.Gray;

            if (_selectedProfile == null)
                return (false, L("Dashboard.SelectProfileToStart"), icon, brush);

            if (string.IsNullOrWhiteSpace(_exportDestination))
                return (false, L("Dashboard.SelectDestinationToStart"), icon, brush);

            if (!Directory.Exists(_exportDestination))
                return (false, L("Dashboard.DestinationNotFound"), "\uE7BA", 
                    FindResource("WarningBrush") as Brush ?? Brushes.Orange);

            if (EncryptExportCheck?.IsChecked != true)
            {
                return (true, L("Dashboard.ReadyToExport"), "\uE73E", 
                    FindResource(StringConstants.SuccessBrush) as Brush ?? Brushes.Green);
            }

            // Validate encryption password
            if (string.IsNullOrEmpty(ExportPasswordBox?.Password))
                return (false, L("Dashboard.EnterPasswordToStart"), icon, brush);

            if (ExportPasswordBox.Password != ExportConfirmPasswordBox?.Password)
                return (false, L("Dashboard.PasswordsMustMatch"), "\uE7BA", 
                    FindResource("WarningBrush") as Brush ?? Brushes.Orange);

            return (true, L("Dashboard.ReadyToExport"), "\uE73E", 
                FindResource(StringConstants.SuccessBrush) as Brush ?? Brushes.Green);
        }

        private (bool canStart, string message, string icon, Brush brush) ValidateImportState()
        {
            string icon = "\uE946"; // Info icon
            Brush brush = FindResource("TextSecondaryBrush") as Brush ?? Brushes.Gray;

            if (string.IsNullOrWhiteSpace(_importArchivePath))
                return (false, L("Dashboard.SelectArchiveToStart"), icon, brush);

            if (!File.Exists(_importArchivePath))
                return (false, L("Dashboard.ArchiveNotFound"), "\uE7BA", 
                    FindResource(StringConstants.DangerBrush) as Brush ?? Brushes.Red);

            if (string.IsNullOrWhiteSpace(_selectedTargetAccount))
                return (false, L("Dashboard.SelectTargetAccountToStart"), icon, brush);

            if (_isArchiveEncrypted && string.IsNullOrEmpty(ImportPasswordBox?.Password))
                return (false, L("Dashboard.EnterArchivePasswordToStart"), "\uE72E", 
                    FindResource("WarningBrush") as Brush ?? Brushes.Orange);

            return (true, L("Dashboard.ReadyToImport"), "\uE73E", 
                FindResource(StringConstants.SuccessBrush) as Brush ?? Brushes.Green);
        }

        #endregion

        #region Operation Execution

        private async void StartButton_Click(object sender, RoutedEventArgs e)
        {
            if (_isOperationRunning) return;

            _isOperationRunning = true;
            _cancellationTokenSource = new CancellationTokenSource();

            // Update UI for operation mode
            SetOperationUIState(true);

            try
            {
                if (_isExportMode)
                {
                    await ExecuteExportAsync(_cancellationTokenSource.Token);
                }
                else
                {
                    await ExecuteImportAsync(_cancellationTokenSource.Token);
                }
            }
            catch (OperationCanceledException)
            {
                UpdateProgress(0, L("Operation.Cancelled"), string.Empty);
            }
            catch (Exception ex)
            {
                ShowError(L("Message.Error") + ": " + ex.Message);
                UpdateProgress(0, L("Status.Error"), ex.Message);
            }
            finally
            {
                _isOperationRunning = false;
                _cancellationTokenSource?.Dispose();
                _cancellationTokenSource = null;
                SetOperationUIState(false);
            }
        }

        private async Task ExecuteExportAsync(CancellationToken cancellationToken)
        {
            if (_selectedProfile == null || _coreApi == null) return;

            var username = _selectedProfile.Username;
            var destination = _exportDestination;
            var password = (EncryptExportCheck?.IsChecked == true && ExportPasswordBox != null) 
                ? ExportPasswordBox.Password 
                : null;

            UpdateProgress(0, _loc?.GetString("Status.Exporting", username) ?? $"Exporting {username}...", string.Empty);

            // Execute export
            var result = await Task.Run(() =>
            {
                return _coreApi.ExportProfile(username, destination, null, password);
            }, cancellationToken);

            if (result.Success)
            {
                UpdateProgress(100, L("Status.Complete"), string.Empty);
                ShowSuccess(_loc?.GetString("Message.ExportSuccess", destination) ?? "Export completed!");
            }
            else
            {
                throw new InvalidOperationException(result.ErrorMessage ?? L("Error.ExportFailed"));
            }
        }

        private async Task ExecuteImportAsync(CancellationToken cancellationToken)
        {
            if (_coreApi == null) return;

            var archivePath = _importArchivePath;
            var targetUser = _selectedTargetAccount;
            var password = (_isArchiveEncrypted && ImportPasswordBox != null) 
                ? ImportPasswordBox.Password 
                : null;

            UpdateProgress(0, _loc?.GetString("Status.Importing", targetUser) ?? $"Importing to {targetUser}...", string.Empty);

            // Execute import
            var result = await Task.Run(() =>
            {
                return _coreApi.ImportProfile(archivePath, targetUser, null, password);
            }, cancellationToken);

            if (result.Success)
            {
                UpdateProgress(100, L("Status.Complete"), string.Empty);
                ShowSuccess(_loc?.GetString("Message.ImportSuccess", targetUser) ?? "Import completed!");
            }
            else
            {
                throw new InvalidOperationException(result.ErrorMessage ?? L("Error.ImportFailed"));
            }
        }

        private void CancelButton_Click(object sender, RoutedEventArgs e)
        {
            if (_cancellationTokenSource != null && !_cancellationTokenSource.IsCancellationRequested)
            {
                _cancellationTokenSource.Cancel();
                UpdateProgress(0, L("Status.Cancelling"), string.Empty);
            }
        }

        #endregion

        #region UI Updates

        private void SetOperationUIState(bool isRunning)
        {
            Dispatcher.Invoke(() =>
            {
                if (ProgressArea != null)
                    ProgressArea.Visibility = isRunning ? Visibility.Visible : Visibility.Collapsed;
                if (CancelButton != null)
                    CancelButton.Visibility = isRunning ? Visibility.Visible : Visibility.Collapsed;
                if (StartButton != null)
                    StartButton.IsEnabled = !isRunning;
                
                // Disable inputs during operation
                if (ProfileCombo != null)
                    ProfileCombo.IsEnabled = !isRunning;
                if (ExportDestinationBox != null)
                    ExportDestinationBox.IsEnabled = !isRunning;
                if (ImportArchivePathBox != null)
                    ImportArchivePathBox.IsEnabled = !isRunning;
                if (TargetAccountCombo != null)
                    TargetAccountCombo.IsEnabled = !isRunning;
                if (ExportModeRadio != null)
                    ExportModeRadio.IsEnabled = !isRunning;
                if (ImportModeRadio != null)
                    ImportModeRadio.IsEnabled = !isRunning;
            });
        }

        private void UpdateProgress(int percent, string status, string currentFile)
        {
            Dispatcher.Invoke(() =>
            {
                if (OperationProgressBar != null)
                    OperationProgressBar.Value = percent;
                if (ProgressPercentText != null)
                    ProgressPercentText.Text = $"{percent}%";
                if (ProgressStatusText != null)
                    ProgressStatusText.Text = status;
                if (CurrentFileText != null)
                    CurrentFileText.Text = currentFile;
            });
        }

        private void ShowError(string message)
        {
            ThemedMessageBoxWindow.Show(message, L("Message.Error"), MessageBoxButton.OK, MessageBoxImage.Error, Window.GetWindow(this));
        }

        private void ShowSuccess(string message)
        {
            ThemedMessageBoxWindow.Show(message, L("Message.Success"), MessageBoxButton.OK, MessageBoxImage.Information, Window.GetWindow(this));
        }

        private static string FormatSize(long bytes)
        {
            const long KB = 1024;
            const long MB = KB * 1024;
            const long GB = MB * 1024;

            if (bytes >= GB) return $"{bytes / (double)GB:F1} GB";
            if (bytes >= MB) return $"{bytes / (double)MB:F0} MB";
            if (bytes >= KB) return $"{bytes / (double)KB:F0} KB";
            return $"{bytes} B";
        }

        #endregion
    }

    /// <summary>
    /// Export operation options
    /// </summary>
    public class ExportOptions
    {
        public bool IncludeDocuments { get; set; } = true;
        public bool IncludeDesktop { get; set; } = true;
        public bool IncludeDownloads { get; set; } = true;
        public bool IncludeAppData { get; set; } = true;
        public bool Encrypt { get; set; }
        public string? Password { get; set; }
    }
}

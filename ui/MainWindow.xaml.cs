// ============================================================================
// MainWindow.xaml.cs
// Main window logic for OpenWizz Profile Migration Tool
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
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Data;
using System.Windows.Media;
using Microsoft.Win32;
using OpenWizz.UI.Services;

namespace OpenWizz.UI
{
    public partial class MainWindow : Window
    {
        private readonly ICoreApiService? _coreApi;
        private readonly QueueManager? _queueManager;
        private ObservableCollection<UserProfile> _allProfiles = new();
        private UserProfile? _selectedProfile;
        private bool _isInitialized = false;

        public MainWindow()
        {
            InitializeComponent();

            try
            {
                _coreApi = new CoreApiService();
                _queueManager = new QueueManager(_coreApi);
                
                // Initialize Queue Panel after component initialization
                Loaded += async (s, e) => 
                {
                    try
                    {
                        QueuePanelControl.Initialize(_queueManager);
                    }
                    catch (Exception ex)
                    {
                        ShowWarning($"Could not initialize queue panel: {ex.Message}");
                    }
                    
                    // Auto-load profiles on startup
                    await InitializeAndLoadProfilesAsync();
                };
            }
            catch (Exception ex)
            {
                ShowWarning($"Could not create core service: {ex.Message}");
            }
        }

        private async Task InitializeAndLoadProfilesAsync()
        {
            SetStatus("Initializing...", true);
            
            try
            {
                // Ensure CoreApi is initialized
                if (_coreApi != null)
                {
                    bool initialized = await Task.Run(() => _coreApi.Initialize());
                    if (!initialized)
                    {
                        // Silently continue with mock data - don't show warning
                        // The UI will still work with mock profile data
                        System.Diagnostics.Debug.WriteLine("Core API initialization failed - using mock data");
                        SetStatus("Using local profile discovery", false);
                    }
                }
                else
                {
                    ShowError("Core API service is not available. Please restart the application.");
                    SetStatus("No API service", false, true);
                    return;
                }

                await RefreshProfilesAsync();
                _isInitialized = true;
            }
            catch (Exception ex)
            {
                // Log error but continue with mock data
                System.Diagnostics.Debug.WriteLine($"Startup error: {ex.Message}");
                SetStatus("Ready - using local profile discovery", false);
                _isInitialized = true; // Allow UI interaction even on error
                await RefreshProfilesAsync(); // Try to load mock profiles
            }
        }

        #region Profile Management

        private async Task RefreshProfilesAsync()
        {
            try
            {
                SetStatus("Scanning profiles...", true);

                if (_coreApi == null)
                {
                    SetStatus("Core API not initialized", false, true);
                    ShowError("Core API service is not initialized. The native library may not have loaded correctly.");
                    return;
                }

                List<UserProfile>? profiles = null;
                Exception? error = null;

                await Task.Run(() =>
                {
                    try
                    {
                        profiles = _coreApi.GetProfiles();
                    }
                    catch (Exception ex)
                    {
                        error = ex;
                    }
                });

                if (error != null)
                {
                    SetStatus($"Error loading profiles: {error.Message}", false, true);
                    ShowError($"Failed to load profiles:\n\n{error.Message}");
                    _allProfiles = new ObservableCollection<UserProfile>();
                    return;
                }

                _allProfiles = new ObservableCollection<UserProfile>(profiles ?? new List<UserProfile>());

                if (_allProfiles.Count == 0)
                {
                    SetStatus("No profiles found", false, true);
                }
                else
                {
                    // Show profiles immediately (sizes will show "Calculating...")
                    UpdateProfileDisplay();
                    UpdateStats();
                    SetStatus($"Found {_allProfiles.Count} profile(s) - calculating sizes...", true);

                    // Start background size calculation
                    await CalculateSizesInBackgroundAsync();
                }
            }
            catch (Exception ex)
            {
                SetStatus($"Error: {ex.Message}", false, true);
                ShowError($"An error occurred while refreshing profiles:\n\n{ex.Message}");
                _allProfiles = new ObservableCollection<UserProfile>();
            }
        }

        private async Task CalculateSizesInBackgroundAsync()
        {
            if (_coreApi == null) return;

            var profilesToCalculate = _allProfiles.Where(p => p.IsSizeCalculating).ToList();
            if (profilesToCalculate.Count == 0)
            {
                SetStatus($"Ready - {_allProfiles.Count} profile(s) found", false);
                return;
            }

            var progress = new Progress<UserProfile>(profile =>
            {
                // Update stats as each profile size is calculated
                UpdateStats();
                
                // Refresh the DataGrid to show updated sizes
                ProfilesDataGrid.Items.Refresh();
            });

            await _coreApi.CalculateProfileSizesAsync(profilesToCalculate, progress);

            SetStatus($"Ready - {_allProfiles.Count} profile(s) found", false);
            UpdateStats();
        }

        private void UpdateProfileDisplay()
        {
            var filtered = FilterProfiles(_allProfiles.ToList());
            ProfilesDataGrid.ItemsSource = filtered;
        }

        private List<UserProfile> FilterProfiles(List<UserProfile> profiles)
        {
            if (profiles == null) return new List<UserProfile>();
            
            var result = profiles.AsEnumerable();

            // Apply search filter
            var searchText = SearchBox?.Text?.ToLower() ?? "";
            if (!string.IsNullOrWhiteSpace(searchText))
            {
                result = result.Where(p => 
                    (p.Username?.ToLower().Contains(searchText) ?? false) ||
                    (p.Path?.ToLower().Contains(searchText) ?? false) ||
                    (p.DomainName?.ToLower().Contains(searchText) ?? false));
            }

            // Apply type filter
            if (FilterCombo?.SelectedIndex > 0)
            {
                switch (FilterCombo.SelectedIndex)
                {
                    case 1: // Active Only
                        result = result.Where(p => p.IsActive);
                        break;
                    case 2: // Inactive Only
                        result = result.Where(p => !p.IsActive && !p.IsDisabled);
                        break;
                    case 3: // Domain Only
                        result = result.Where(p => p.IsDomain);
                        break;
                    case 4: // Local Only
                        result = result.Where(p => !p.IsDomain);
                        break;
                    case 5: // Disabled Only
                        result = result.Where(p => p.IsDisabled);
                        break;
                }
            }

            // Sort: Active first, then by username
            return result
                .OrderByDescending(p => p.IsActive)
                .ThenByDescending(p => p.IsLoaded)
                .ThenBy(p => p.Username)
                .ToList();
        }

        private void UpdateStats()
        {
            if (TotalProfilesText == null || ActiveProfilesText == null || 
                DomainProfilesText == null || TotalSizeText == null)
                return;

            TotalProfilesText.Text = _allProfiles.Count.ToString();
            ActiveProfilesText.Text = _allProfiles.Count(p => p.IsActive).ToString();
            DomainProfilesText.Text = _allProfiles.Count(p => p.IsDomain).ToString();

            var totalBytes = _allProfiles.Where(p => !p.IsSizeCalculating).Sum(p => p.ProfileSize);
            var calculatingCount = _allProfiles.Count(p => p.IsSizeCalculating);
            
            if (calculatingCount > 0)
            {
                TotalSizeText.Text = $"{FormatSize(totalBytes)}+";
            }
            else
            {
                TotalSizeText.Text = FormatSize(totalBytes);
            }
        }

        private string FormatSize(long bytes)
        {
            const long KB = 1024;
            const long MB = KB * 1024;
            const long GB = MB * 1024;
            const long TB = GB * 1024;

            if (bytes >= TB) return $"{bytes / (double)TB:F1} TB";
            if (bytes >= GB) return $"{bytes / (double)GB:F1} GB";
            if (bytes >= MB) return $"{bytes / (double)MB:F0} MB";
            if (bytes >= KB) return $"{bytes / (double)KB:F0} KB";
            return $"{bytes} B";
        }

        #endregion

        #region Event Handlers

        private void RefreshButton_Click(object sender, RoutedEventArgs e)
        {
            _ = RefreshProfilesAsync();
        }

        private void SettingsButton_Click(object sender, RoutedEventArgs e)
        {
            MainTabControl.SelectedIndex = 4; // Settings tab (Profiles=0, Import=1, Queue=2, Advanced=3, Settings=4)
        }

        private void SearchBox_TextChanged(object sender, TextChangedEventArgs e)
        {
            if (!_isInitialized) return;
            UpdateProfileDisplay();
        }

        private void FilterCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (!_isInitialized) return;
            UpdateProfileDisplay();
        }

        private void ProfilesDataGrid_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (!_isInitialized) return;
            
            _selectedProfile = ProfilesDataGrid.SelectedItem as UserProfile;
            
            bool hasSelection = _selectedProfile != null;
            bool canExport = hasSelection && (_selectedProfile?.CanExport ?? false);
            
            QuickExportButton.IsEnabled = canExport;
            AddToExportQueueButton.IsEnabled = canExport;

            if (_selectedProfile != null)
            {
                var typeInfo = _selectedProfile.IsDomain 
                    ? $" • {_selectedProfile.DomainName}" 
                    : " • Local";
                SelectedProfileText.Text = $"Selected: {_selectedProfile.Username}{typeInfo} ({_selectedProfile.FormattedSize})";
            }
            else
            {
                SelectedProfileText.Text = "Select a profile for quick actions";
            }
        }

        private void QuickExportButton_Click(object sender, RoutedEventArgs e)
        {
            if (_selectedProfile == null) return;

            var dialog = new SaveFileDialog
            {
                Title = "Select export destination",
                FileName = ArchiveSettings.GetExportFileName(_selectedProfile.Username),
                Filter = ArchiveSettings.FileFilter,
                DefaultExt = ArchiveSettings.Extension
            };

            if (dialog.ShowDialog() == true)
            {
                var destination = Path.GetDirectoryName(dialog.FileName);
                if (!string.IsNullOrEmpty(destination))
                {
                    _ = ExecuteExportNowAsync(_selectedProfile.Username, destination);
                }
            }
        }

        private void AddToExportQueueButton_Click(object sender, RoutedEventArgs e)
        {
            if (_selectedProfile == null) return;

            try
            {
                // Check if already in queue
                if (_queueManager?.IsProfileInQueue(_selectedProfile.Username) == true)
                {
                    ShowWarning($"'{_selectedProfile.Username}' is already in the queue.");
                    // Still redirect to show the queue
                    MainTabControl.SelectedIndex = 2;
                    return;
                }

                _queueManager?.AddExportOperation(
                    _selectedProfile.Username, 
                    null,
                    _selectedProfile.ProfileSize);
                
                // Redirect to Queue tab immediately
                MainTabControl.SelectedIndex = 2;
                
                // Show non-blocking status message
                SetStatus($"Added '{_selectedProfile.Username}' to export queue", false);
            }
            catch (Exception ex)
            {
                ShowError($"Could not add to queue: {ex.Message}");
            }
        }

        private void ConfigureImportButton_Click(object sender, RoutedEventArgs e)
        {
            MainTabControl.SelectedIndex = 1;
        }

        private void BrowseImportArchive_Click(object sender, RoutedEventArgs e)
        {
            var dialog = new OpenFileDialog
            {
                Title = "Select profile archive",
                Filter = ArchiveSettings.FileFilter,
                CheckFileExists = true
            };

            if (dialog.ShowDialog() == true)
            {
                ImportArchiveBox.Text = dialog.FileName;
            }
        }

        // Stub methods for old XAML references - to be removed when XAML is updated
        private void StartImport_Click(object sender, RoutedEventArgs e)
        {
            // This method is referenced in XAML but no longer used
            ShowWarning("Import functionality has been moved. Please use the Queue tab.");
        }

        private void AddImportToQueueButton_Click(object sender, RoutedEventArgs e)
        {
            // This method is referenced in XAML but no longer used
            ShowWarning("Import functionality has been moved. Please use the Queue tab.");
        }

        private async Task ExecuteExportNowAsync(string username, string destination)
        {
            if (!Directory.Exists(destination))
            {
                try
                {
                    Directory.CreateDirectory(destination);
                }
                catch (Exception ex)
                {
                    ShowError($"Could not create destination folder: {ex.Message}");
                    return;
                }
            }

            try
            {
                SetStatus($"Exporting {username}...", true);

                OperationResult? result = null;
                await Task.Run(() =>
                {
                    result = _coreApi?.ExportProfile(username, destination, null);
                });

                if (result?.Success == true)
                {
                    SetStatus("Export completed", false);
                    ShowSuccess($"Profile '{username}' exported successfully to:\n{destination}");
                }
                else
                {
                    SetStatus("Export failed", false, true);
                    ShowError($"Export failed: {result?.ErrorMessage}");
                }
            }
            catch (Exception ex)
            {
                SetStatus("Export error", false, true);
                ShowError($"Export error: {ex.Message}");
            }
        }

        private void OpenLogFolder_Click(object sender, RoutedEventArgs e)
        {
            try
            {
                var logPath = Path.GetDirectoryName(System.Reflection.Assembly.GetExecutingAssembly().Location);
                if (!string.IsNullOrEmpty(logPath))
                {
                    System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo
                    {
                        FileName = logPath,
                        UseShellExecute = true,
                        Verb = "open"
                    });
                }
            }
            catch (Exception ex)
            {
                ShowError($"Could not open log folder: {ex.Message}");
            }
        }

        private async void ExecuteAdvancedCommand_Click(object sender, RoutedEventArgs e)
        {
            var command = AdvancedCommandBox.Text.Trim();
            
            if (string.IsNullOrWhiteSpace(command))
            {
                AppendToAdvancedOutput("? Error: No command specified.\n");
                return;
            }

            AppendToAdvancedOutput($"\n> {command}\n");
            AppendToAdvancedOutput("Executing...\n");

            try
            {
                await Task.Run(() =>
                {
                    var startInfo = new System.Diagnostics.ProcessStartInfo
                    {
                        FileName = "cmd.exe",
                        Arguments = $"/c {command}",
                        RedirectStandardOutput = true,
                        RedirectStandardError = true,
                        UseShellExecute = false,
                        CreateNoWindow = true,
                        StandardOutputEncoding = System.Text.Encoding.UTF8,
                        StandardErrorEncoding = System.Text.Encoding.UTF8
                    };

                    using var process = System.Diagnostics.Process.Start(startInfo);
                    if (process != null)
                    {
                        var output = process.StandardOutput.ReadToEnd();
                        var error = process.StandardError.ReadToEnd();
                        
                        process.WaitForExit();

                        Dispatcher.Invoke(() =>
                        {
                            if (!string.IsNullOrEmpty(output))
                            {
                                AppendToAdvancedOutput($"{output}\n");
                            }

                            if (!string.IsNullOrEmpty(error))
                            {
                                AppendToAdvancedOutput($"? Error Output:\n{error}\n");
                            }

                            AppendToAdvancedOutput($"? Command completed with exit code: {process.ExitCode}\n");
                        });
                    }
                    else
                    {
                        Dispatcher.Invoke(() => AppendToAdvancedOutput("? Failed to start process.\n"));
                    }
                });
            }
            catch (Exception ex)
            {
                AppendToAdvancedOutput($"? Exception: {ex.Message}\n");
            }
        }

        private void ClearAdvancedOutput_Click(object sender, RoutedEventArgs e)
        {
            AdvancedOutputBox.Text = "Ready. Enter a command above and click Execute.";
        }

        private void AppendToAdvancedOutput(string text)
        {
            if (AdvancedOutputBox.Text == "Ready. Enter a command above and click Execute.")
            {
                AdvancedOutputBox.Text = text;
            }
            else
            {
                AdvancedOutputBox.Text += text;
            }
            // Scroll to end
            AdvancedOutputBox.ScrollToEnd();
        }

        #endregion

        #region Helper Methods

        private void SetStatus(string text, bool working, bool error = false)
        {
            StatusText.Text = text;
            
            if (error)
            {
                StatusIndicator.Fill = (Brush)FindResource("DangerBrush");
            }
            else if (working)
            {
                StatusIndicator.Fill = (Brush)FindResource("WarningBrush");
            }
            else
            {
                StatusIndicator.Fill = (Brush)FindResource("SuccessBrush");
            }
        }

        private void ShowError(string message)
        {
            MessageBox.Show(message, "Error", MessageBoxButton.OK, MessageBoxImage.Error);
        }

        private void ShowWarning(string message)
        {
            MessageBox.Show(message, "Warning", MessageBoxButton.OK, MessageBoxImage.Warning);
        }

        private void ShowSuccess(string message)
        {
            MessageBox.Show(message, "Success", MessageBoxButton.OK, MessageBoxImage.Information);
        }

        #endregion

        protected override void OnClosed(EventArgs e)
        {
            base.OnClosed(e);
            _coreApi?.Dispose();
        }
    }
}

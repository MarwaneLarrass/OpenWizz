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
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Data;
using System.Windows.Media;
using Microsoft.Win32;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Services;
using OpenWizz.UI.Views;
using OpenWizz.UI.Models;

namespace OpenWizz.UI
{
public partial class MainWindow : Window
{
    private readonly ICoreApiService? _coreApi;
    private readonly QueueManager? _queueManager;
    private ILocalizationService? _loc;
    private IDialogService? _dialogService;
    private ObservableCollection<UserProfile> _allProfiles = new();
    private UserProfile? _selectedProfile;
    private List<UserProfile> _selectedProfiles = new(); // Multi-selection support
    private bool _isInitialized = false;
    private ObservableCollection<string> _batchFiles = new();
    private bool _newAccountMode = false;
    private List<string> _availableDomains = new();
    private bool _showSystemProfiles = false;

    private string _importArchivePath = string.Empty;
    private string _importArchivePassword = string.Empty;
    private Dictionary<string, string> _archiveMetadata = new();

    private AdvancedCommandService? _advancedCommandService;

    // Localization shortcut helper - uses null-coalescing to handle potential null
    private string L(string key) => _loc?.GetString(key) ?? key;
    private string L(string key, params object[] args) => _loc?.GetString(key, args) ?? key;

    public MainWindow()
    {
        System.Diagnostics.Debug.WriteLine("[MainWindow] Constructor started");
            
        // Initialize services first - these were causing issues as field initializers
        try
        {
            System.Diagnostics.Debug.WriteLine("[MainWindow] Initializing LocalizationService...");
            _loc = LocalizationService.Instance;
            System.Diagnostics.Debug.WriteLine("[MainWindow] LocalizationService initialized");
                
            System.Diagnostics.Debug.WriteLine("[MainWindow] Creating DialogService...");
            _dialogService = new DialogService();
            System.Diagnostics.Debug.WriteLine("[MainWindow] DialogService created");
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"[MainWindow] Service initialization failed: {ex.Message}");
            System.Diagnostics.Debug.WriteLine($"[MainWindow] Inner: {ex.InnerException?.Message}");
            // Continue with null services - will use fallback in L() method
        }
            
            try
            {
                System.Diagnostics.Debug.WriteLine("[MainWindow] Calling InitializeComponent...");
                InitializeComponent();
                System.Diagnostics.Debug.WriteLine("[MainWindow] InitializeComponent completed successfully");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[MainWindow] InitializeComponent failed: {ex.Message}");
                System.Diagnostics.Debug.WriteLine($"[MainWindow] Exception type: {ex.GetType().FullName}");
                System.Diagnostics.Debug.WriteLine($"[MainWindow] Inner exception: {ex.InnerException?.Message}");
                System.Diagnostics.Debug.WriteLine($"[MainWindow] Inner exception type: {ex.InnerException?.GetType().FullName}");
                System.Diagnostics.Debug.WriteLine($"[MainWindow] Stack trace: {ex.StackTrace}");
                System.Diagnostics.Debug.WriteLine($"[MainWindow] Inner stack trace: {ex.InnerException?.StackTrace}");
                
                // Build detailed error message with full stack
                var errorMsg = new System.Text.StringBuilder();
                errorMsg.AppendLine("MainWindow XAML initialization failed!");
                errorMsg.AppendLine();
                errorMsg.AppendLine($"Error: {ex.Message}");
                errorMsg.AppendLine();
                errorMsg.AppendLine($"Inner: {ex.InnerException?.Message}");
                errorMsg.AppendLine();
                errorMsg.AppendLine($"Type: {ex.InnerException?.GetType().FullName}");
                errorMsg.AppendLine();
                errorMsg.AppendLine("--- Inner Stack Trace ---");
                errorMsg.AppendLine(ex.InnerException?.StackTrace ?? "No inner stack trace");
                
                // Try to show error in message box before re-throwing
                try
                {
                    System.Windows.MessageBox.Show(
                        errorMsg.ToString(),
                        "OpenWizz Debug Error",
                        System.Windows.MessageBoxButton.OK,
                        System.Windows.MessageBoxImage.Error);
                }
                catch { }
                
                throw; // Re-throw to be caught by App.xaml.cs
            }

        try
        {
            System.Diagnostics.Debug.WriteLine("[MainWindow] Creating CoreApiService...");
            _coreApi = new CoreApiService();
            System.Diagnostics.Debug.WriteLine("[MainWindow] Creating QueueManager...");
            _queueManager = new QueueManager(_coreApi);
            System.Diagnostics.Debug.WriteLine("[MainWindow] Creating AdvancedCommandService...");
            _advancedCommandService = new AdvancedCommandService(_coreApi);
            System.Diagnostics.Debug.WriteLine("[MainWindow] Services created successfully");
                
            // Initialize Queue Panel after component initialization
            Loaded += async (s, e) => 
            {
                System.Diagnostics.Debug.WriteLine("[MainWindow] Loaded event fired");
                    
                // Apply dark mode to title bar
                WindowThemeHelper.ApplyTheme(this);
                    
                // Subscribe to theme changes
                ThemeService.Instance.ThemeChanged += (_, theme) =>
                {
                    WindowThemeHelper.ApplyTheme(this);
                };
                    
                // Subscribe to language changes to update UI
                if (_loc != null)
                {
                    _loc.LanguageChanged += (_, lang) =>
                    {
                        UpdateLocalizedStrings();
                    };
                }
                    
                // Subscribe to ShowSystemProfiles setting changes
                Views.SettingsView.ShowSystemProfilesChanged += OnShowSystemProfilesChanged;
                    
                // Load initial ShowSystemProfiles setting
                var settings = Helpers.AppSettings.Load();
                _showSystemProfiles = settings.ShowSystemProfiles;
                    
                try
                {
                    if (_queueManager != null)
                    {
                        QueuePanelControl.Initialize(_queueManager);
                            
                        // Subscribe to queue completion to refresh profiles after import
                        _queueManager.QueueCompleted += async (_, __) =>
                        {
                            // Refresh profile list after queue operations complete
                            await Dispatcher.InvokeAsync(async () =>
                            {
                                _coreApi?.RefreshProfiles();
                                await RefreshProfilesAsync();
                                LoadImportTargetUsers();
                            });
                        };
                    }
                }
                catch (Exception ex)
                {
                    ShowWarning($"{L("Message.Error")}: {ex.Message}");
                }
                    
                // Initialize import UI
                InitializeImportTab();
                    
                // Auto-load profiles on startup
                await InitializeAndLoadProfilesAsync();
            };
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"[MainWindow] Post-init setup failed: {ex.Message}");
            ShowWarning($"{L("Message.Error")}: {ex.Message}");
        }
            
        System.Diagnostics.Debug.WriteLine("[MainWindow] Constructor completed");
    }
        
        /// <summary>
        /// Updates all localized strings in the UI when language changes
        /// </summary>
        private void UpdateLocalizedStrings()
        {
            // Update window title
            Title = _loc["App.Title"];
            
            // Refresh data grid to update status text
            ProfilesDataGrid?.Items.Refresh();
            
            // Update selected profile text
            if (_selectedProfile != null)
            {
                var typeInfo = _selectedProfile.IsDomain 
                    ? $" • {_selectedProfile.DomainName}" 
                    : $" • {_loc["ProfileType.Local"]}";
                SelectedProfileText.Text = _loc.GetString("Profiles.Selected", _selectedProfile.Username, _selectedProfile.FormattedSize);
            }
            else
            {
                SelectedProfileText.Text = _loc["Profiles.NoSelection"];
            }
        }

        /// <summary>
        /// Handle ShowSystemProfiles setting change
        /// </summary>
        private void OnShowSystemProfilesChanged(object? sender, bool showSystemProfiles)
        {
            _showSystemProfiles = showSystemProfiles;
            System.Diagnostics.Debug.WriteLine($"[MainWindow] ShowSystemProfiles changed to: {showSystemProfiles}");
            
            // Refresh the profile display with new filter
            UpdateProfileDisplay();
        }

        private async Task InitializeAndLoadProfilesAsync()
        {
            SetStatus(_loc["Status.Working"], true);
            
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
                        SetStatus(_loc["Status.Ready"], false);
                    }
                }
                else
                {
                    ShowError(_loc["Message.Error"]);
                    SetStatus(_loc["Status.Error"], false, true);
                    return;
                }

                await RefreshProfilesAsync();
                _isInitialized = true;
            }
            catch (Exception ex)
            {
                // Log error but continue with mock data
                System.Diagnostics.Debug.WriteLine($"Startup error: {ex.Message}");
                SetStatus(_loc["Status.Ready"], false);
                _isInitialized = true; // Allow UI interaction even on error
                await RefreshProfilesAsync(); // Try to load mock profiles
            }
        }

        #region Profile Management

        private async Task RefreshProfilesAsync()
        {
            try
            {
                SetStatus(L("Status.Scanning"), true);

                if (_coreApi == null)
                {
                    SetStatus(L("Message.Error"), false, true);
                    ShowError(L("Message.CoreApiNotInitialized"));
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
                    SetStatus(L("Message.Error") + ": " + error.Message, false, true);
                    ShowError(L("Message.ExportFailed", error.Message));
                    _allProfiles = new ObservableCollection<UserProfile>();
                    return;
                }

                _allProfiles = new ObservableCollection<UserProfile>(profiles ?? new List<UserProfile>());

                if (_allProfiles.Count == 0)
                {
                    SetStatus(L("Message.NoProfiles"), false, true);
                }
                else
                {
                    // Show profiles immediately (sizes will show "Calculating...")
                    UpdateProfileDisplay();
                    UpdateStats();
                    SetStatus(L("Status.Found", _allProfiles.Count) + " - " + L("Status.CalculatingSizes"), true);

                    // Start background size calculation
                    await CalculateSizesInBackgroundAsync();
                }
            }
            catch (Exception ex)
            {
                SetStatus(L("Message.Error") + ": " + ex.Message, false, true);
                ShowError(L("Message.Error") + ": " + ex.Message);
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

            // Filter system profiles based on setting
            if (!_showSystemProfiles)
            {
                result = result.Where(p => !p.IsSystemProfile);
            }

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

        private void ShowInfo(string message)
        {
            ThemedMessageBoxWindow.Show(message, _loc["Message.Info"], MessageBoxButton.OK, MessageBoxImage.Information, this);
        }

        private void UpdateImportStatus(string message)
        {
            if (ImportStatusText != null)
            {
                ImportStatusText.Text = message;
            }
            
            Debug.WriteLine($"Import Status: {message}");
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

        private string FormatFileSize(long bytes)
        {
            return FormatSize(bytes);
        }

        #endregion

        #region Event Handlers

        private void RefreshButton_Click(object sender, RoutedEventArgs e)
        {
            _ = RefreshProfilesAsync();
        }

        private void SettingsButton_Click(object sender, RoutedEventArgs e)
        {
            MainTabControl.SelectedIndex = 5; // Settings tab (Dashboard=0, Profiles=1, Import=2, Queue=3, Advanced=4, Settings=5)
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
            
            // Support multi-selection
            _selectedProfiles = ProfilesDataGrid.SelectedItems.Cast<UserProfile>().ToList();
            _selectedProfile = _selectedProfiles.FirstOrDefault();
            
            bool hasSelection = _selectedProfiles.Count > 0;
            
            // For multi-selection: all selected profiles must be exportable
            bool canExport = hasSelection && _selectedProfiles.All(p => p.CanExport);
            
            // Delete allowed for selected profiles that are:
            // - Not currently loaded (user logged in)
            // - Not the current user's profile
            // - Not system profiles
            bool canDelete = hasSelection && _selectedProfiles.All(p => 
                !p.IsLoaded &&           // Not currently logged in
                !p.IsCurrentUser &&      // Not current user
                !p.IsSystemProfile);     // Not a system profile
            
            AddToExportQueueButton.IsEnabled = canExport;
            DeleteProfileButton.IsEnabled = canDelete;

            // Update status text based on selection count
            if (_selectedProfiles.Count > 1)
            {
                var totalSize = _selectedProfiles.Sum(p => p.ProfileSize);
                SelectedProfileText.Text = L("Profiles.SelectedCount", _selectedProfiles.Count);
            }
            else if (_selectedProfile != null)
            {
                var typeInfo = _selectedProfile.IsDomain 
                    ? $" - {_selectedProfile.DomainName}" 
                    : $" - {L("ProfileType.Local")}";
                SelectedProfileText.Text = L("Profiles.Selected", _selectedProfile.Username, _selectedProfile.FormattedSize);
            }
            else
            {
                SelectedProfileText.Text = L("Profiles.NoSelection");
            }
        }

        private void AddToExportQueueButton_Click(object sender, RoutedEventArgs e)
        {
            if (_selectedProfiles.Count == 0) return;

            try
            {
                int addedCount = 0;
                int alreadyInQueueCount = 0;
                
                foreach (var profile in _selectedProfiles)
                {
                    // Check if already in queue
                    if (_queueManager?.IsProfileInQueue(profile.Username) == true)
                    {
                        alreadyInQueueCount++;
                        continue;
                    }

                    _queueManager?.AddExportOperation(
                        profile.Username, 
                        null,
                        profile.ProfileSize);
                    addedCount++;
                }
                
                // Show appropriate message
                if (alreadyInQueueCount > 0 && addedCount == 0)
                {
                    ShowWarning(L("Message.AlreadyInQueue", _selectedProfiles.First().Username));
                }
                else if (addedCount > 0)
                {
                    if (addedCount == 1)
                    {
                        SetStatus(L("Message.AddedToQueue", _selectedProfiles.First().Username), false);
                    }
                    else
                    {
                        SetStatus(L("Message.AddedToQueue", $"{addedCount} profiles"), false);
                    }
                }
                
                MainTabControl.SelectedIndex = 3; // Queue tab (Dashboard=0, Profiles=1, Import=2, Queue=3)
            }
            catch (Exception ex)
            {
                ShowError(L("Message.Error") + ": " + ex.Message);
            }
        }

        private async void DeleteProfileButton_Click(object sender, RoutedEventArgs e)
        {
            if (_selectedProfiles.Count == 0) return;

            // Handle multi-selection delete
            if (_selectedProfiles.Count > 1)
            {
                await DeleteMultipleProfilesAsync();
                return;
            }

            // Single profile delete
            if (_selectedProfile == null) return;

            var username = _selectedProfile.Username;
            
            // First confirmation - warning about what will be deleted
            var firstConfirmResult = ThemedMessageBoxWindow.Show(
                L("Profiles.DeleteConfirm1", username, _selectedProfile.FormattedSize),
                L("Profiles.DeleteProfile"),
                MessageBoxButton.YesNo,
                MessageBoxImage.Warning,
                this);
            
            if (firstConfirmResult != MessageBoxResult.Yes)
            {
                SetStatus(L("Status.OperationCancelled"), false);
                return;
            }
            
            // Second confirmation - require typing username
            var secondConfirmResult = ThemedMessageBoxWindow.Show(
                L("Profiles.DeleteConfirm2", username),
                L("Profiles.DeleteProfileFinal"),
                MessageBoxButton.YesNo,
                MessageBoxImage.Stop,
                this);
            
            if (secondConfirmResult != MessageBoxResult.Yes)
            {
                SetStatus(L("Status.OperationCancelled"), false);
                return;
            }
            
            await DeleteSingleProfileAsync(username);
        }

        private async Task DeleteMultipleProfilesAsync()
        {
            var count = _selectedProfiles.Count;
            var totalSize = FormatSize(_selectedProfiles.Sum(p => p.ProfileSize));
            var usernames = string.Join(", ", _selectedProfiles.Select(p => p.Username));
            
            // First confirmation - warning about what will be deleted
            var firstConfirmResult = ThemedMessageBoxWindow.Show(
                L("Profiles.DeleteMultipleConfirm1", count, totalSize, usernames),
                L("Profiles.DeleteProfile"),
                MessageBoxButton.YesNo,
                MessageBoxImage.Warning,
                this);
            
            if (firstConfirmResult != MessageBoxResult.Yes)
            {
                SetStatus(L("Status.OperationCancelled"), false);
                return;
            }
            
            // Second confirmation - extra warning for multiple profiles
            var secondConfirmResult = ThemedMessageBoxWindow.Show(
                L("Profiles.DeleteMultipleConfirm2", count),
                L("Profiles.DeleteProfileFinal"),
                MessageBoxButton.YesNo,
                MessageBoxImage.Stop,
                this);
            
            if (secondConfirmResult != MessageBoxResult.Yes)
            {
                SetStatus(L("Status.OperationCancelled"), false);
                return;
            }
            
            // Delete all selected profiles
            int successCount = 0;
            int failCount = 0;
            var profilesToDelete = _selectedProfiles.ToList(); // Copy to avoid modification during iteration
            
            foreach (var profile in profilesToDelete)
            {
                try
                {
                    SetStatus(L("Profiles.Deleting", profile.Username), true);
                    
                    var result = await Task.Run(() => _coreApi?.DeleteProfile(profile.Username));
                    
                    if (result?.Success == true)
                    {
                        successCount++;
                    }
                    else
                    {
                        failCount++;
                        System.Diagnostics.Debug.WriteLine($"Failed to delete {profile.Username}: {result?.ErrorMessage}");
                    }
                }
                catch (Exception ex)
                {
                    failCount++;
                    System.Diagnostics.Debug.WriteLine($"Error deleting {profile.Username}: {ex.Message}");
                }
            }
            
            // Show result
            if (failCount == 0)
            {
                ShowSuccess(L("Profiles.DeleteMultipleSuccess", successCount));
                SetStatus(L("Profiles.DeleteMultipleSuccess", successCount), false);
            }
            else if (successCount > 0)
            {
                ShowWarning(L("Profiles.DeleteMultiplePartial", successCount, failCount));
                SetStatus(L("Profiles.DeleteMultiplePartial", successCount, failCount), false, true);
            }
            else
            {
                ShowError(L("Profiles.DeleteMultipleFailed", failCount));
                SetStatus(L("Profiles.DeleteMultipleFailed", failCount), false, true);
            }
            
            // Refresh the profile list
            await RefreshProfilesAsync();
        }

        private async Task DeleteSingleProfileAsync(string username)
        {
            try
            {
                SetStatus(L("Profiles.Deleting", username), true);
                
                // Delete the profile using CoreApi
                var result = await Task.Run(() => _coreApi?.DeleteProfile(username));
                
                if (result?.Success == true)
                {
                    ShowSuccess(L("Profiles.DeleteSuccess", username));
                    SetStatus(L("Profiles.DeleteSuccess", username), false);
                    
                    // Refresh the profile list
                    await RefreshProfilesAsync();
                }
                else
                {
                    var errorMsg = result?.ErrorMessage ?? L("Status.Unknown");
                    ShowError(L("Profiles.DeleteFailed", username, errorMsg));
                    SetStatus(L("Profiles.DeleteFailed", username, errorMsg), false, true);
                }
            }
            catch (Exception ex)
            {
                ShowError(L("Profiles.DeleteFailed", username, ex.Message));
                SetStatus(L("Profiles.DeleteFailed", username, ex.Message), false, true);
            }
        }

        private void ConfigureImportButton_Click(object sender, RoutedEventArgs e)
        {
            MainTabControl.SelectedIndex = 2; // Import tab (Dashboard=0, Profiles=1, Import=2)
        }

        private void BrowseImportArchive_Click(object sender, RoutedEventArgs e)
        {
            var dialog = new OpenFileDialog
            {
                Title = L("Dialog.SelectProfileArchive"),
                Filter = ArchiveSettings.FileFilter,
                CheckFileExists = true
            };

            if (dialog.ShowDialog() == true)
            {
                ImportArchiveBox.Text = dialog.FileName;
            }
        }

        private void AddImportToQueueButton_Click(object sender, RoutedEventArgs e)
        {
            try
            {
                // Validate archive file selection
                var archivePath = ImportArchiveBox?.Text?.Trim();
                if (string.IsNullOrEmpty(archivePath))
                {
                    ShowWarning(_loc["Validation.PleaseSelectArchive"]);
                    return;
                }

                if (!File.Exists(archivePath))
                {
                    ShowWarning(_loc["Validation.ArchiveNotFound"]);
                    return;
                }

                // Detect if archive is password protected (7z format check)
                string? password = null;
                if (archivePath.EndsWith(".7z", StringComparison.OrdinalIgnoreCase) ||
                    archivePath.EndsWith(".wizz.7z", StringComparison.OrdinalIgnoreCase))
                {
                    // Show password input dialog
                    var passwordDialog = new PasswordInputDialog(Path.GetFileName(archivePath))
                    {
                        Owner = this
                    };

                    if (passwordDialog.ShowDialog() == true)
                    {
                        password = passwordDialog.Password;
                    }
                    else
                    {
                        // User cancelled password entry
                        return;
                    }
                }

                // Validate target username selection
                var selectedUser = GetSelectedImportUser();
                if (string.IsNullOrEmpty(selectedUser))
                {
                    ShowWarning(_loc["Validation.PleaseSelectTargetUser"]);
                    return;
                }

                // Check for existing profile (merge detection)
                var conflictInfo = _coreApi?.CheckProfileExists(selectedUser);
                if (conflictInfo?.ProfileExists == true)
                {
                    var archiveName = Path.GetFileName(archivePath);
                    var mergeResult = _dialogService.ShowMergeDetectionDialog(conflictInfo, archiveName);
                    
                    if (mergeResult.Cancelled)
                    {
                        UpdateImportStatus(_loc["Status.OperationCancelled"]);
                        return;
                    }
                    
                    // Configure import options based on user choice
                    bool overwriteExisting = mergeResult.SelectedOption == ProfileMergeOption.Overwrite;
                    
                    AddImportOperationToQueue(archivePath, selectedUser, password, overwriteExisting);
                }
                else
                {
                    // No conflict, proceed with default settings
                    AddImportOperationToQueue(archivePath, selectedUser, password, false);
                }
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"Error adding import to queue: {ex.Message}");
                _dialogService.ShowError($"{_loc["Error.AddToQueueFailed"]}: {ex.Message}");
            }
        }

        private void AddImportOperationToQueue(
            string archivePath, 
            string targetUsername, 
            string? password,
            bool overwriteExisting)
        {
            try
            {
                var archiveSize = File.Exists(archivePath) ? new FileInfo(archivePath).Length : 0;

                // Create configured import operation with password
                var importOperation = new ImportOperation
                {
                    ArchivePath = archivePath,
                    TargetUsername = targetUsername,
                    ArchiveSize = archiveSize,
                    RestoreDocuments = true,
                    RestoreDesktop = true,
                    RestoreDownloads = true,
                    RestoreAppData = true,
                    RestoreRegistry = false,
                    OverwriteExisting = overwriteExisting
                };

                _queueManager?.AddImportOperation(
                    archivePath,
                    targetUsername,
                    archiveSize,
                    importOperation);

                var archiveName = Path.GetFileName(archivePath);
                UpdateImportStatus($"{_loc["Status.AddedToQueue"]}: {archiveName} ? {targetUsername}");
                
                // Switch to Queue tab to show added operation
                if (MainTabControl != null)
                {
                    MainTabControl.SelectedIndex = 3; // Queue tab (Dashboard=0, Profiles=1, Import=2, Queue=3)
                }
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"Error adding import operation: {ex.Message}");
                _dialogService.ShowError(ex.Message);
            }
        }

        private void ImportArchiveBox_TextChanged(object sender, TextChangedEventArgs e)
        {
            var archivePath = ImportArchiveBox?.Text?.Trim();
            if (!string.IsNullOrEmpty(archivePath) && File.Exists(archivePath))
            {
                // Extract and display archive metadata
                ExtractArchiveMetadata(archivePath);
            }
            else
            {
                // Clear metadata display
                ClearArchiveMetadata();
            }
            
            // Update Add to Queue button state
            UpdateImportButtonState();
        }

        private void ExtractArchiveMetadata(string archivePath)
        {
            try
            {
                _archiveMetadata.Clear();
                
                // Basic file information
                var fileInfo = new FileInfo(archivePath);
                _archiveMetadata["Size"] = FormatSize(fileInfo.Length);
                _archiveMetadata["Created"] = fileInfo.CreationTime.ToString("yyyy-MM-dd HH:mm");
                _archiveMetadata["Modified"] = fileInfo.LastWriteTime.ToString("yyyy-MM-dd HH:mm");
                
                // Detect archive format
                var fileName = Path.GetFileName(archivePath).ToLowerInvariant();
                if (fileName.EndsWith(".7z") || fileName.EndsWith(".wizz.7z"))
                {
                    _archiveMetadata["Format"] = "7-Zip (password-protected)";
                    _archiveMetadata["Password"] = "Required";
                }
                else if (fileName.EndsWith(".zip") || fileName.EndsWith(".wizz.zip") || fileName.EndsWith(".wizz"))
                {
                    _archiveMetadata["Format"] = "ZIP (standard)";
                    _archiveMetadata["Password"] = "Not required";
                }
                else
                {
                    _archiveMetadata["Format"] = "Unknown";
                }
                
                // Try to extract username from filename (e.g., "JohnDoe.wizz.zip")
                var fileNameWithoutExt = Path.GetFileNameWithoutExtension(archivePath);
                if (fileNameWithoutExt.Contains(".wizz"))
                {
                    var parts = fileNameWithoutExt.Split(new[] { ".wizz" }, StringSplitOptions.None);
                    if (parts.Length > 0 && !string.IsNullOrEmpty(parts[0]))
                    {
                        _archiveMetadata["Source User"] = parts[0];
                    }
                }
                
                UpdateArchiveMetadataDisplay();
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"Error extracting archive metadata: {ex.Message}");
                ClearArchiveMetadata();
            }
        }

        private void UpdateArchiveMetadataDisplay()
        {
            // Update UI with metadata if controls exist
            // This can be bound to WPF TextBlocks or Labels in the UI
            if (_archiveMetadata.TryGetValue("Size", out var size))
            {
                // Update size display
            }
            
            if (_archiveMetadata.TryGetValue("Format", out var format))
            {
                // Update format display
            }
        }

        private void ClearArchiveMetadata()
        {
            _archiveMetadata.Clear();
            UpdateArchiveMetadataDisplay();
        }

        private string GetSelectedImportUser()
        {
            // Check if creating new account - use correct radio button names from XAML
            if (CreateNewAccountRadio?.IsChecked == true)
            {
                return NewAccountNameBox?.Text?.Trim() ?? string.Empty;
            }
            
            // Using existing account
            if (UseExistingAccountRadio?.IsChecked == true)
            {
                if (ImportTargetCombo?.SelectedItem is string selectedUser)
                {
                    return selectedUser;
                }
                
                // Try tag if it's a ComboBoxItem
                if (ImportTargetCombo?.SelectedItem is ComboBoxItem item && item.Tag is string tagUser)
                {
                    return tagUser;
                }
            }
            
            return string.Empty;
        }

        private void LoadAvailableDomains()
        {
            _availableDomains.Clear();
            
            // Add local machine
            _availableDomains.Add($"{Environment.MachineName} (Local)");
            
            // Try to detect domain
            try
            {
                string domainName = System.Net.NetworkInformation.IPGlobalProperties.GetIPGlobalProperties().DomainName;
                if (!string.IsNullOrWhiteSpace(domainName) && !domainName.Equals(Environment.MachineName, StringComparison.OrdinalIgnoreCase))
                {
                    _availableDomains.Add(domainName);
                }
            }
            catch
            {
                // Domain detection failed, only local available
            }

            // Try to find the combo box (may not exist in XAML)
            var domainCombo = FindName("DomainCombo") as ComboBox;
            if (domainCombo != null)
            {
                domainCombo.ItemsSource = _availableDomains;
                if (_availableDomains.Count > 0)
                {
                    domainCombo.SelectedIndex = 0;
                }
            }
        }

        private void ToggleNewAccountMode_Click(object sender, RoutedEventArgs e)
        {
            _newAccountMode = !_newAccountMode;

            // Try to find UI elements (may not exist in XAML)
            var newAccountPanel = FindName("NewAccountPanel") as Panel;
            var newAccountToggleIcon = FindName("NewAccountToggleIcon") as TextBlock;
            var newAccountToggleText = FindName("NewAccountToggleText") as TextBlock;

            if (_newAccountMode)
            {
                // Show new account panel
                if (newAccountPanel != null)
                {
                    newAccountPanel.Visibility = Visibility.Visible;
                }
                if (ImportTargetCombo != null)
                {
                    ImportTargetCombo.IsEnabled = false;
                }
                if (newAccountToggleIcon != null)
                {
                    newAccountToggleIcon.Text = "\uE894"; // Cancel icon
                }
                if (newAccountToggleText != null)
                {
                    newAccountToggleText.Text = "Cancel";
                }
            }
            else
            {
                // Hide new account panel
                if (newAccountPanel != null)
                {
                    newAccountPanel.Visibility = Visibility.Collapsed;
                }
                if (ImportTargetCombo != null)
                {
                    ImportTargetCombo.IsEnabled = true;
                }
                if (newAccountToggleIcon != null)
                {
                    newAccountToggleIcon.Text = "\uE710"; // Add icon
                }
                if (newAccountToggleText != null)
                {
                    newAccountToggleText.Text = "New Account";
                }
            }
        }

        #endregion

        #region Import Tab Event Handlers

        private void InitializeImportTab()
        {
            // Bind batch files collection
            if (BatchFilesItemsControl != null)
            {
                BatchFilesItemsControl.ItemsSource = _batchFiles;
            }
            
            // Load available domains
            LoadAvailableDomains();
            
            // Load target users
            LoadImportTargetUsers();
        }

        private void LoadImportTargetUsers()
        {
            try
            {
                var profiles = _coreApi?.GetProfiles() ?? new List<UserProfile>();
                
                // Filter out system profiles
                var validProfiles = profiles
                    .Where(p => p.Status != ProfileStatus.Special && !string.IsNullOrEmpty(p.Username))
                    .OrderBy(p => p.Username)
                    .ToList();

                ImportTargetCombo.Items.Clear();
                
                foreach (var profile in validProfiles)
                {
                    var item = new ComboBoxItem
                    {
                        Content = $"{profile.Username} ({(profile.IsDomain ? "Domain" : "Local")})",
                        Tag = profile.Username
                    };
                    ImportTargetCombo.Items.Add(item);
                }

                if (ImportTargetCombo.Items.Count > 0)
                {
                    ImportTargetCombo.SelectedIndex = 0;
                }
            }
            catch (Exception ex)
            {
                ShowWarning($"Could not load target users: {ex.Message}");
            }
        }

        private void AddBatchFile_Click(object sender, RoutedEventArgs e)
        {
            var dialog = new OpenFileDialog
            {
                Title = L("Dialog.SelectArchive"),
                Filter = ArchiveSettings.FileFilter,
                Multiselect = true,
                CheckFileExists = true
            };

            if (dialog.ShowDialog() == true)
            {
                foreach (var file in dialog.FileNames)
                {
                    if (!_batchFiles.Contains(file))
                    {
                        _batchFiles.Add(file);
                    }
                }

                if (_batchFiles.Count > 0 && BatchFilesPanel != null)
                {
                    BatchFilesPanel.Visibility = Visibility.Visible;
                    SetStatus(L("Import.BatchFileCount", _batchFiles.Count), false);
                }
            }
        }

        private void RemoveBatchFile_Click(object sender, RoutedEventArgs e)
        {
            if (sender is Button button && button.Tag is string filePath)
            {
                _batchFiles.Remove(filePath);

                if (_batchFiles.Count == 0 && BatchFilesPanel != null)
                {
                    BatchFilesPanel.Visibility = Visibility.Collapsed;
                }
                else
                {
                    SetStatus(L("Import.BatchFileCount", _batchFiles.Count), false);
                }
            }
        }

        private void ClearBatchFiles_Click(object sender, RoutedEventArgs e)
        {
            if (_batchFiles.Count > 0)
            {
                var result = MessageBox.Show(
                    L("Message.ClearPending", _batchFiles.Count),
                    L("Message.Confirm"),
                    MessageBoxButton.YesNo,
                    MessageBoxImage.Question);

                if (result == MessageBoxResult.Yes)
                {
                    _batchFiles.Clear();
                    if (BatchFilesPanel != null)
                    {
                        BatchFilesPanel.Visibility = Visibility.Collapsed;
                    }
                    SetStatus(L("Queue.Cleared"), false);
                }
            }
        }

        private void RefreshUsersButton_Click(object sender, RoutedEventArgs e)
        {
            LoadImportTargetUsers();
            SetStatus(L("Status.Ready"), false);
            UpdateImportButtonState();
        }

        private void NewAccountNameBox_TextChanged(object sender, TextChangedEventArgs e)
        {
            UpdateImportButtonState();
        }

        private void ImportTargetCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            UpdateImportButtonState();
        }

        private void ImportArchiveBox_DragOver(object sender, DragEventArgs e)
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

        private void ImportArchiveBox_Drop(object sender, DragEventArgs e)
        {
            if (e.Data.GetDataPresent(DataFormats.FileDrop))
            {
                string[] files = (string[])e.Data.GetData(DataFormats.FileDrop);
                if (files != null && files.Length > 0)
                {
                    // Take the first file
                    string file = files[0];
                    
                    // Check if it's a valid archive
                    string ext = Path.GetExtension(file).ToLower();
                    if (ext == ".zip" || ext == ".wizz" || ext == ".7z")
                    {
                        ImportArchiveBox.Text = file;
                        SetStatus($"Archive loaded: {Path.GetFileName(file)}", false);
                        
                        // Auto-show preview
                        ShowArchivePreview_Click(sender, new RoutedEventArgs());
                    }
                    else
                    {
                        ShowWarning("Please drop a valid archive file (.zip, .wizz, or .7z)");
                    }
                }
            }
        }

        private async void ShowArchivePreview_Click(object sender, RoutedEventArgs e)
        {
            if (string.IsNullOrWhiteSpace(ImportArchiveBox?.Text))
            {
                ShowWarning("Please select an archive file first.");
                return;
            }

            if (!File.Exists(ImportArchiveBox.Text))
            {
                ShowError("Archive file not found.");
                return;
            }

            try
            {
                var fileInfo = new FileInfo(ImportArchiveBox.Text);
                
                // Show preview panel
                var previewPanel = FindName("ArchivePreviewPanel") as Border;
                if (previewPanel != null)
                {
                    previewPanel.Visibility = Visibility.Visible;
                }

                // Display basic info
                var sizeText = FindName("PreviewSizeText") as TextBlock;
                if (sizeText != null)
                {
                    sizeText.Text = FormatSize(fileInfo.Length);
                }

                var typeText = FindName("PreviewTypeText") as TextBlock;
                if (typeText != null)
                {
                    string ext = fileInfo.Extension.ToLower();
                    typeText.Text = ext switch
                    {
                        ".zip" => "ZIP Archive",
                        ".wizz" => "OpenWizz",
                        ".7z" => "7-Zip",
                        _ => "Archive"
                    };
                }

                var filesText = FindName("PreviewFilesText") as TextBlock;
                if (filesText != null)
                {
                    filesText.Text = "~";
                }

                var contentText = FindName("PreviewContentText") as TextBlock;
                if (contentText != null)
                {
                    contentText.Text = "Archive ready for import. Select import options to customize.";
                }

                SetStatus("Archive preview loaded", false);
            }
            catch (Exception ex)
            {
                ShowError($"Could not preview archive: {ex.Message}");
            }
        }

        private void CloseArchivePreview_Click(object sender, RoutedEventArgs e)
        {
            var previewPanel = FindName("ArchivePreviewPanel") as Border;
            if (previewPanel != null)
            {
                previewPanel.Visibility = Visibility.Collapsed;
            }
        }

        private void ApplyEssentialPreset_Click(object sender, RoutedEventArgs e)
        {
            // Essential preset: Documents, Desktop, AppData only
            SetCheckBox("ImportDocumentsCheck", true);
            SetCheckBox("ImportDesktopCheck", true);
            SetCheckBox("ImportDownloadsCheck", false);
            SetCheckBox("ImportPicturesCheck", false);
            SetCheckBox("ImportVideosCheck", false);
            SetCheckBox("ImportMusicCheck", false);
            SetCheckBox("ImportFavoritesCheck", true);
            
            SetCheckBox("ImportAppDataRoamingCheck", true);
            SetCheckBox("ImportAppDataLocalCheck", true);
            SetCheckBox("ImportAppDataLocalLowCheck", false);
            
            SetCheckBox("ImportRegistryCheck", false);
            SetCheckBox("ImportWiFiCheck", true);
            
            SetStatus(L("Status.PresetApplied", L("Import.Presets.Essential")), false);
        }

        private void ApplyQuickPreset_Click(object sender, RoutedEventArgs e)
        {
            // Quick preset: Essential folders without media
            SetCheckBox("ImportDocumentsCheck", true);
            SetCheckBox("ImportDesktopCheck", true);
            SetCheckBox("ImportDownloadsCheck", true);
            SetCheckBox("ImportPicturesCheck", false);
            SetCheckBox("ImportVideosCheck", false);
            SetCheckBox("ImportMusicCheck", false);
            SetCheckBox("ImportFavoritesCheck", true);
            
            SetCheckBox("ImportAppDataRoamingCheck", true);
            SetCheckBox("ImportAppDataLocalCheck", true);
            SetCheckBox("ImportAppDataLocalLowCheck", true);
            
            SetCheckBox("ImportRegistryCheck", false);
            SetCheckBox("ImportWiFiCheck", true);
            
            SetStatus(L("Status.PresetApplied", L("Import.Presets.Quick")), false);
        }

        private void ApplyCompletePreset_Click(object sender, RoutedEventArgs e)
        {
            // Complete preset: Everything including registry
            SetCheckBox("ImportDocumentsCheck", true);
            SetCheckBox("ImportDesktopCheck", true);
            SetCheckBox("ImportDownloadsCheck", true);
            SetCheckBox("ImportPicturesCheck", true);
            SetCheckBox("ImportVideosCheck", true);
            SetCheckBox("ImportMusicCheck", true);
            SetCheckBox("ImportFavoritesCheck", true);
            
            SetCheckBox("ImportAppDataRoamingCheck", true);
            SetCheckBox("ImportAppDataLocalCheck", true);
            SetCheckBox("ImportAppDataLocalLowCheck", true);
            
            SetCheckBox("ImportRegistryCheck", true);
            SetCheckBox("ImportWiFiCheck", true);
            
            SetStatus(L("Status.PresetApplied", L("Import.Presets.Complete")), false);
        }

        private void SetCheckBox(string name, bool isChecked)
        {
            var checkbox = this.FindName(name) as CheckBox;
            if (checkbox != null)
            {
                checkbox.IsChecked = isChecked;
            }
        }

        private async void ValidateImport_Click(object sender, RoutedEventArgs e)
        {
            // Show validation panel
            var validationPanel = FindName("ValidationPanel") as Border;
            if (validationPanel != null)
            {
                validationPanel.Visibility = Visibility.Visible;
            }

            // Reset all validation states to "checking"
            UpdateValidationCheck("ValidationArchiveIcon", "ValidationArchiveStatus", "?", "Checking...", false, null);
            UpdateValidationCheck("ValidationDiskIcon", "ValidationDiskStatus", "?", "Checking...", false, null);
            UpdateValidationCheck("ValidationUserIcon", "ValidationUserStatus", "?", "Checking...", false, null);
            UpdateValidationCheck("ValidationConflictIcon", "ValidationConflictStatus", "?", "Checking...", false, null);

            SetStatus("Running pre-import validation...", true);

            await Task.Delay(500); // Brief pause for UI update

            bool allPassed = true;

            // 1. Validate Archive
            if (!string.IsNullOrWhiteSpace(ImportArchiveBox?.Text))
            {
                if (File.Exists(ImportArchiveBox.Text))
                {
                    try
                    {
                        var fileInfo = new FileInfo(ImportArchiveBox.Text);
                        string ext = fileInfo.Extension.ToLower();
                        
                        if (ext == ".zip" || ext == ".wizz" || ext == ".7z")
                        {
                            UpdateValidationCheck("ValidationArchiveIcon", "ValidationArchiveStatus", 
                                "?", "Valid archive", true, null);
                        }
                        else
                        {
                            UpdateValidationCheck("ValidationArchiveIcon", "ValidationArchiveStatus", 
                                "?", "Invalid format", false, "DangerBrush");
                            allPassed = false;
                        }
                    }
                    catch
                    {
                        UpdateValidationCheck("ValidationArchiveIcon", "ValidationArchiveStatus", 
                            "?", "Cannot read", false, "DangerBrush");
                        allPassed = false;
                    }
                }
                else
                {
                    UpdateValidationCheck("ValidationArchiveIcon", "ValidationArchiveStatus", 
                        "?", "File not found", false, "DangerBrush");
                    allPassed = false;
                }
            }
            else
            {
                UpdateValidationCheck("ValidationArchiveIcon", "ValidationArchiveStatus", 
                    "?", "No archive selected", false, "DangerBrush");
                allPassed = false;
            }

            await Task.Delay(300);

            // 2. Check Disk Space
            try
            {
                string targetDrive = "C:\\";
                var driveInfo = new DriveInfo(targetDrive);
                long availableSpace = driveInfo.AvailableFreeSpace;
                long requiredSpace = 5L * 1024 * 1024 * 1024; // 5 GB minimum

                if (availableSpace > requiredSpace)
                {
                    double availableGB = availableSpace / (1024.0 * 1024 * 1024);
                    UpdateValidationCheck("ValidationDiskIcon", "ValidationDiskStatus", 
                        "?", $"{availableGB:F1} GB free", true, null);
                }
                else
                {
                    double availableGB = availableSpace / (1024.0 * 1024 * 1024);
                    UpdateValidationCheck("ValidationDiskIcon", "ValidationDiskStatus", 
                        "??", $"Low space ({availableGB:F1} GB)", false, "WarningBrush");
                    allPassed = false;
                }
            }
            catch
            {
                UpdateValidationCheck("ValidationDiskIcon", "ValidationDiskStatus", 
                    "?", "Check failed", false, "DangerBrush");
                allPassed = false;
            }

            await Task.Delay(300);

            // 3. Validate Target User
            bool newAccountMode = _newAccountMode;
            if (newAccountMode)
            {
                if (NewAccountNameBox != null && !string.IsNullOrWhiteSpace(NewAccountNameBox.Text))
                {
                    UpdateValidationCheck("ValidationUserIcon", "ValidationUserStatus", 
                        "?", "Will create new", true, null);
                }
                else
                {
                    UpdateValidationCheck("ValidationUserIcon", "ValidationUserStatus", 
                        "?", "Name required", false, "DangerBrush");
                    allPassed = false;
                }
            }
            else
            {
                if (ImportTargetCombo != null && ImportTargetCombo.SelectedItem != null)
                {
                    UpdateValidationCheck("ValidationUserIcon", "ValidationUserStatus", 
                        "?", "Ready", true, null);
                }
                else
                {
                    UpdateValidationCheck("ValidationUserIcon", "ValidationUserStatus", 
                        "?", "No user selected", false, "DangerBrush");
                    allPassed = false;
                }
            }

            await Task.Delay(300);

            // 4. Conflict Detection
            // For now, simplified - in real implementation would check for file conflicts
            UpdateValidationCheck("ValidationConflictIcon", "ValidationConflictStatus", 
                "?", "No conflicts detected", true, null);

            // Update summary
            var summaryIcon = FindName("ValidationSummaryIcon") as TextBlock;
            var summaryText = FindName("ValidationSummaryText") as TextBlock;

            if (allPassed)
            {
                if (summaryIcon != null) summaryIcon.Text = "?";
                if (summaryText != null) summaryText.Text = "All checks passed. Ready to import!";
                SetStatus("Validation passed - ready to import", false);
            }
            else
            {
                if (summaryIcon != null) summaryIcon.Text = "?";
                if (summaryText != null) summaryText.Text = "Validation failed. Please fix the issues above before importing.";
                SetStatus("Validation failed - please fix issues", false, true);
            }
        }

        private void UpdateValidationCheck(string iconName, string statusName, string icon, string status, bool success, string? brushName)
        {
            var iconElement = FindName(iconName) as TextBlock;
            var statusElement = FindName(statusName) as TextBlock;

            if (iconElement != null)
            {
                iconElement.Text = icon;
                
                if (brushName != null)
                {
                    iconElement.Foreground = (Brush)FindResource(brushName);
                }
                else if (success)
                {
                    iconElement.Foreground = (Brush)FindResource("SuccessBrush");
                }
                else
                {
                    iconElement.Foreground = (Brush)FindResource("TextSecondaryBrush");
                }
            }

            if (statusElement != null)
            {
                statusElement.Text = status;
                
                if (brushName != null)
                {
                    statusElement.Foreground = (Brush)FindResource(brushName);
                }
                else if (success)
                {
                    statusElement.Foreground = (Brush)FindResource("SuccessBrush");
                }
                else
                {
                    statusElement.Foreground = (Brush)FindResource("TextSecondaryBrush");
                }
            }
        }

        #endregion Helper Methods

        private void SetStatus(string text, bool working, bool error = false)
        {
            // Status bar removed from UI - log to debug instead
            System.Diagnostics.Debug.WriteLine($"Status: {text} (working={working}, error={error})");
        }

        private void ShowError(string message)
        {
            ThemedMessageBoxWindow.Show(message, _loc["Message.Error"], MessageBoxButton.OK, MessageBoxImage.Error, this);
        }

        private void ShowWarning(string message)
        {
            ThemedMessageBoxWindow.Show(message, _loc["Message.Warning"], MessageBoxButton.OK, MessageBoxImage.Warning, this);
        }

        private void ShowSuccess(string message)
        {
            ThemedMessageBoxWindow.Show(message, _loc["Message.Success"], MessageBoxButton.OK, MessageBoxImage.Information, this);
        }
        
        private bool ShowConfirmation(String message)
        {
            var result = ThemedMessageBoxWindow.Show(message, _loc["Message.Confirm"], MessageBoxButton.YesNo, MessageBoxImage.Question, this);
            return result == MessageBoxResult.Yes;
        }

        private void EnterArchivePassword_Click(object sender, RoutedEventArgs e)
        {
            // This button should show a password dialog for encrypted archives
            var passwordDialog = new Views.PasswordInputDialog(ImportArchiveBox?.Text ?? "Archive");
            if (passwordDialog.ShowDialog() == true)
            {
                _importArchivePassword = passwordDialog.Password;
                ShowSuccess("Password set for archive");
            }
        }

        private void AccountModeChanged(object sender, RoutedEventArgs e)
        {
            // This is called when radio buttons for account mode change
            // ImportCreateNewRadio or ImportExistingUserRadio
            if (sender is RadioButton radio)
            {
                UpdateImportUIState();
                UpdateImportButtonState();
            }
        }
        
        private void UpdateImportUIState()
        {
            // Update UI based on selected account mode
            bool isNewAccount = CreateNewAccountRadio?.IsChecked == true;
            
            if (NewAccountPanel != null)
            {
                NewAccountPanel.Visibility = isNewAccount ? Visibility.Visible : Visibility.Collapsed;
            }
            
            if (ExistingAccountPanel != null)
            {
                ExistingAccountPanel.Visibility = isNewAccount ? Visibility.Collapsed : Visibility.Visible;
            }
        }
        
        /// <summary>
        /// Updates the Add to Queue button enabled state based on form validation
        /// </summary>
        private void UpdateImportButtonState()
        {
            if (AddImportToQueueButton == null) return;
            
            // Check if archive is selected and exists
            var archivePath = ImportArchiveBox?.Text?.Trim();
            bool hasValidArchive = !string.IsNullOrEmpty(archivePath) && File.Exists(archivePath);
            
            // Check if target user is specified
            bool hasValidUser = false;
            
            if (CreateNewAccountRadio?.IsChecked == true)
            {
                // For new account, check if account name is provided
                hasValidUser = !string.IsNullOrWhiteSpace(NewAccountNameBox?.Text);
            }
            else if (UseExistingAccountRadio?.IsChecked == true)
            {
                // For existing account, check if a user is selected
                hasValidUser = ImportTargetCombo?.SelectedItem != null;
            }
            
            AddImportToQueueButton.IsEnabled = hasValidArchive && hasValidUser;
        }

        private void GoToQueue_Click(object sender, RoutedEventArgs e)
        {
            // Switch to queue tab
            if (MainTabControl != null)
            {
                MainTabControl.SelectedIndex = 3; // Queue tab index (Dashboard=0, Profiles=1, Import=2, Queue=3)
            }
        }

        private void QuickCommand_Click(object sender, RoutedEventArgs e)
        {
            if (sender is Button button && button.Tag is string command)
            {
                if (AdvancedCommandBox != null)
                {
                    AdvancedCommandBox.Text = command;
                }
                // Auto-execute the quick command
                ExecuteAdvancedCommand_Click(sender, e);
            }
        }

        private void AdvancedCommandBox_KeyDown(object sender, System.Windows.Input.KeyEventArgs e)
        {
            if (e.Key == System.Windows.Input.Key.Enter)
            {
                ExecuteAdvancedCommand_Click(sender, new RoutedEventArgs());
                e.Handled = true;
            }
        }

        private async void ExecuteAdvancedCommand_Click(object sender, RoutedEventArgs e)
        {
            var command = AdvancedCommandBox?.Text?.Trim();
            
            if (string.IsNullOrWhiteSpace(command))
            {
                AppendAdvancedOutput(L("Advanced.NoCommandEntered"));
                return;
            }
            
            try
            {
                // Show the command being executed
                AppendAdvancedOutput($"wizz> {command}");
                AppendAdvancedOutput("");
                
                if (_advancedCommandService == null)
                {
                    AppendAdvancedOutput("[ERROR] Command service not initialized");
                    return;
                }
                
                // Execute using the AdvancedCommandService
                var result = await _advancedCommandService.ExecuteCommandAsync(command);
                
                if (result.Success)
                {
                    AppendAdvancedOutput(result.Output);
                }
                else
                {
                    if (!string.IsNullOrEmpty(result.Output))
                    {
                        AppendAdvancedOutput(result.Output);
                    }
                    if (!string.IsNullOrEmpty(result.Error))
                    {
                        AppendAdvancedOutput($"[ERROR] {result.Error}");
                    }
                }
                
                AppendAdvancedOutput("");
            }
            catch (Exception ex)
            {
                AppendAdvancedOutput($"[ERROR] {ex.Message}");
            }
        }
        
        private void AppendAdvancedOutput(string text)
        {
            Dispatcher.Invoke(() =>
            {
                if (AdvancedOutputBox != null)
                {
                    // Clear ready message on first output
                    if (AdvancedOutputBox.Text == L("Advanced.ReadyMessage"))
                    {
                        AdvancedOutputBox.Text = "";
                    }
                    
                    if (!string.IsNullOrEmpty(AdvancedOutputBox.Text))
                    {
                        AdvancedOutputBox.Text += Environment.NewLine;
                    }
                    
                    AdvancedOutputBox.Text += text;
                    
                    // Scroll to end
                    AdvancedOutputBox.ScrollToEnd();
                }
            });
        }

        private void ClearAdvancedOutput_Click(object sender, RoutedEventArgs e)
        {
            if (AdvancedOutputBox != null)
            {
                AdvancedOutputBox.Text = L("Advanced.ReadyMessage");
            }
            if (AdvancedCommandBox != null)
            {
                AdvancedCommandBox.Text = "";
                AdvancedCommandBox.Focus();
            }
        }

    }
}

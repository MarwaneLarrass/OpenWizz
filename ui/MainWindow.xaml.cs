// ============================================================================
// MainWindow.xaml.cs
// Main window logic for OpenWizz Profile Migration Tool
// This is the core partial class - additional functionality in:
//   - MainWindow.Profiles.cs  (Profile management)
//   - MainWindow.Import.cs    (Import tab functionality)
//   - MainWindow.Events.cs    (Event handlers)
//   - MainWindow.Helpers.cs   (Utility methods)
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
using System.Threading.Tasks;
using System.Windows;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Services;
using OpenWizz.UI.Models;

namespace OpenWizz.UI
{
    /// <summary>
    /// Main application window for OpenWizz Profile Migration Tool.
    /// This partial class contains core initialization and fields.
    /// </summary>
    public partial class MainWindow : Window
    {
        #region Fields

        private readonly CoreApiService? _coreApi;
        private readonly QueueManager? _queueManager;
        private LocalizationService? _loc;
        private DialogService? _dialogService;
        private ObservableCollection<UserProfile> _allProfiles = [];
        private UserProfile? _selectedProfile;
        private List<UserProfile> _selectedProfiles = []; // Multi-selection support
        private bool _isInitialized = false;
        private ObservableCollection<string> _batchFiles = [];
        private bool _newAccountMode = false;
        private List<string> _availableDomains = [];
        private bool _showSystemProfiles = false;

        // Password for encrypted archive imports (used by import operations)
        private string _importArchivePassword = string.Empty;
        private Dictionary<string, string> _archiveMetadata = [];

        private AdvancedCommandService? _advancedCommandService;

        #endregion

        #region Localization Helpers

        // Localization shortcut helper - uses null-coalescing to handle potential null
        private string L(string key) => _loc?.GetString(key) ?? key;
        private string L(string key, params object[] args) => _loc?.GetString(key, args) ?? key;

        #endregion

        #region Constructor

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
                catch 
                { 
                    // Swallow exception - we're already in error handling mode and about to re-throw
                }
                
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
                if (_loc is not null)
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
                    if (_queueManager is not null)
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
                    
                    // Initialize AdvancedView with CoreApiService
                    if (_coreApi is not null)
                    {
                        AdvancedViewControl.Initialize(_coreApi);
                    }
                }
                catch (Exception ex)
                {
                    ShowWarning($"{L("Message.Error")}: {ex.Message}");
                }
                    
                // Initialize preset manager
                InitializePresetManager();
                    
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
            Title = L("App.Title");
            
            // Refresh data grid to update status text
            ProfilesDataGrid?.Items.Refresh();
            
            // Update selected profile text
            if (_selectedProfile is not null && SelectedProfileText is not null)
            {
                SelectedProfileText.Text = L("Profiles.Selected", _selectedProfile.Username, _selectedProfile.FormattedSize);
            }
            else if (SelectedProfileText is not null)
            {
                SelectedProfileText.Text = L("Profiles.NoSelection");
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
            SetStatus(L("Status.Working"), true);
            
            try
            {
                // Ensure CoreApi is initialized
                if (_coreApi is not null)
                {
                    bool initialized = await Task.Run(() => _coreApi.Initialize());
                    if (!initialized)
                    {
                        // Silently continue with mock data - don't show warning
                        // The UI will still work with mock profile data
                        System.Diagnostics.Debug.WriteLine("Core API initialization failed - using mock data");
                        SetStatus(L("Status.Ready"), false);
                    }
                }
                else
                {
                    ShowError(L("Message.Error"));
                    SetStatus(L("Status.Error"), false, true);
                    return;
                }

                await RefreshProfilesAsync();
                _isInitialized = true;
            }
            catch (Exception ex)
            {
                // Log error but continue with mock data
                System.Diagnostics.Debug.WriteLine($"Startup error: {ex.Message}");
                SetStatus(L("Status.Ready"), false);
                _isInitialized = true; // Allow UI interaction even on error
                await RefreshProfilesAsync(); // Try to load mock profiles
            }
        }

        protected override void OnClosed(EventArgs e)
        {
            base.OnClosed(e);
        }

        #endregion
    }
}

// ============================================================================
// SettingsView.xaml.cs
// Code-behind for Settings view with proper localization handling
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
using System.IO;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.Views
{
    public partial class SettingsView : UserControl
    {
        private bool _isInitializing = true;
        
        /// <summary>
        /// Event raised when ShowSystemProfiles setting changes
        /// </summary>
        public static event EventHandler<bool>? ShowSystemProfilesChanged;
        
        public SettingsView()
        {
            System.Diagnostics.Debug.WriteLine("[SettingsView] Constructor started");
            try
            {
                InitializeComponent();
                System.Diagnostics.Debug.WriteLine("[SettingsView] InitializeComponent completed");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[SettingsView] InitializeComponent FAILED: {ex.Message}");
                System.Diagnostics.Debug.WriteLine($"[SettingsView] Inner: {ex.InnerException?.Message}");
                throw;
            }
            Loaded += SettingsView_Loaded;
            Unloaded += SettingsView_Unloaded;
            System.Diagnostics.Debug.WriteLine("[SettingsView] Constructor completed");
        }

        private void SettingsView_Loaded(object sender, RoutedEventArgs e)
        {
            _isInitializing = true;
            LoadCurrentSettings();
            _isInitializing = false;
            
            // Subscribe to service events
            LocalizationService.Instance.LanguageChanged += OnLanguageChanged;
            ThemeService.Instance.ThemeChanged += OnThemeChanged;
        }

        private void SettingsView_Unloaded(object sender, RoutedEventArgs e)
        {
            // Unsubscribe to prevent memory leaks
            LocalizationService.Instance.LanguageChanged -= OnLanguageChanged;
            ThemeService.Instance.ThemeChanged -= OnThemeChanged;
        }

        private void OnLanguageChanged(object? sender, string newLanguage)
        {
            Dispatcher.Invoke(() =>
            {
                System.Diagnostics.Debug.WriteLine($"[SettingsView] Language changed event received: {newLanguage}");
                // UI will update automatically through bindings
            });
        }

        private static void OnThemeChanged(object? sender, AppTheme newTheme)
        {
            System.Diagnostics.Debug.WriteLine($"[SettingsView] Theme changed to: {newTheme}");
        }

        private void LoadCurrentSettings()
        {
            try
            {
                System.Diagnostics.Debug.WriteLine("[SettingsView] Loading current settings...");
                
                // Force reload from disk to get latest values
                AppSettings.InvalidateCache();
                var settings = AppSettings.Load();
                
                // Load theme setting
                var currentTheme = ThemeService.Instance.CurrentTheme;
                ThemeCombo.SelectedIndex = currentTheme switch
                {
                    AppTheme.System => 0,
                    AppTheme.Light => 1,
                    AppTheme.Dark => 2,
                    _ => 0
                };
                System.Diagnostics.Debug.WriteLine($"[SettingsView] Theme set to index: {ThemeCombo.SelectedIndex} ({currentTheme})");

                // Load language setting from saved preferences
                var savedLang = settings.Language?.ToLowerInvariant()?.Trim() ?? "auto";
                System.Diagnostics.Debug.WriteLine($"[SettingsView] Saved language from settings: '{savedLang}'");
                
                // Map language code to ComboBox index
                int langIndex = savedLang switch
                {
                    "auto" => 0,
                    "en" => 1,
                    "fr" => 2,
                    "de" => 3,
                    "es" => 4,
                    _ => 0 // Default to auto
                };
                
                LanguageCombo.SelectedIndex = langIndex;
                System.Diagnostics.Debug.WriteLine($"[SettingsView] Language ComboBox set to index: {langIndex}");

                // Load ShowSystemProfiles setting
                if (ShowSystemProfilesCheck != null)
                {
                    ShowSystemProfilesCheck.IsChecked = settings.ShowSystemProfiles;
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] ShowSystemProfiles: {settings.ShowSystemProfiles}");
                }
                
                // Load compression setting
                if (CompressionCombo != null)
                {
                    var compressionLevel = settings.CompressionLevel?.Trim() ?? "Normal";
                    int compressionIndex = compressionLevel switch
                    {
                        "None" => 0,
                        "Fast" => 1,
                        "Normal" => 2,
                        "Maximum" => 3,
                        _ => 2 // Default to Normal
                    };
                    CompressionCombo.SelectedIndex = compressionIndex;
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] CompressionLevel: {compressionLevel} (index: {compressionIndex})");
                }
                
                // Load create archive setting
                if (CreateArchiveCheck != null)
                {
                    CreateArchiveCheck.IsChecked = settings.CreateArchive;
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] CreateArchive: {settings.CreateArchive}");
                }

                // Set log path display
                var logPath = Path.Combine(
                    Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                    "OpenWizz", "logs");
                LogPathText.Text = logPath;
                
                // Update dependency status
                _ = UpdateDependencyStatusAsync();
                
                System.Diagnostics.Debug.WriteLine($"[SettingsView] Settings loaded - Theme: {currentTheme}, Language: {savedLang}, CurrentServiceLang: {LocalizationService.Instance.CurrentLanguage}");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[SettingsView] Settings load error: {ex.Message}");
            }
        }

        private void ThemeCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (_isInitializing || !IsLoaded) return;
            
            if (ThemeCombo.SelectedItem is ComboBoxItem item)
            {
                var themeTag = item.Tag?.ToString() ?? "System";
                var theme = themeTag switch
                {
                    "Light" => AppTheme.Light,
                    "Dark" => AppTheme.Dark,
                    _ => AppTheme.System
                };
                
                try
                {
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Theme selection changed to: {themeTag}");
                    
                    // Save to settings
                    var settings = AppSettings.Load();
                    settings.Theme = themeTag;
                    settings.Save();
                    
                    // Apply theme immediately
                    ThemeService.Instance.SetTheme(theme);
                    
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Theme saved and applied: {themeTag}");
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Theme change error: {ex.Message}");
                    ThemedMessageBoxWindow.Show(
                        L("Message.ThemeChangeFailed", ex.Message), 
                        L("Message.Error"), 
                        MessageBoxButton.OK, 
                        MessageBoxImage.Warning,
                        Window.GetWindow(this));
                }
            }
        }

        private void LanguageCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (_isInitializing || !IsLoaded) return;
            
            if (LanguageCombo.SelectedItem is ComboBoxItem item)
            {
                var langCode = item.Tag?.ToString()?.ToLowerInvariant()?.Trim();
                if (string.IsNullOrEmpty(langCode)) 
                {
                    System.Diagnostics.Debug.WriteLine("[SettingsView] Language selection - empty tag, ignoring");
                    return;
                }

                try
                {
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Language selection changed to: '{langCode}'");
                    
                    // Load current settings, update language, and save
                    var settings = AppSettings.Load();
                    var previousLang = settings.Language;
                    settings.Language = langCode;
                    settings.Save();
                    
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Language saved: '{previousLang}' -> '{langCode}'");
                    
                    // Verify save was successful
                    AppSettings.InvalidateCache();
                    var verifySettings = AppSettings.Load();
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Verification - saved language: '{verifySettings.Language}'");
                    
                    // Apply language
                    string actualLang;
                    if (langCode == "auto")
                    {
                        actualLang = LocalizationService.Instance.DetectSystemLanguage();
                        LocalizationService.Instance.SetLanguage(actualLang);
                        System.Diagnostics.Debug.WriteLine($"[SettingsView] Auto-detect applied: {actualLang}");
                    }
                    else
                    {
                        LocalizationService.Instance.SetLanguage(langCode);
                        System.Diagnostics.Debug.WriteLine($"[SettingsView] Specific language applied: {langCode}");
                    }
                    
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Current service language: {LocalizationService.Instance.CurrentLanguage}");
                    
                    // Ask user if they want to restart for complete effect - use ThemedMessageBoxWindow
                    var result = ThemedMessageBoxWindow.Show(
                        L("Message.LanguageChanged"),
                        L("Message.RestartRequired"),
                        MessageBoxButton.YesNo,
                        MessageBoxImage.Question,
                        Window.GetWindow(this));
                    
                    if (result == MessageBoxResult.Yes)
                    {
                        RestartApplication();
                    }
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Language change error: {ex.Message}");
                    ThemedMessageBoxWindow.Show(
                        L("Message.LanguageChangeFailed", ex.Message), 
                        L("Message.Error"), 
                        MessageBoxButton.OK, 
                        MessageBoxImage.Warning,
                        Window.GetWindow(this));
                }
            }
        }

        private void ShowSystemProfilesCheck_Changed(object sender, RoutedEventArgs e)
        {
            if (_isInitializing || !IsLoaded) return;
            
            try
            {
                var showSystemProfiles = ShowSystemProfilesCheck?.IsChecked ?? false;
                System.Diagnostics.Debug.WriteLine($"[SettingsView] ShowSystemProfiles changed to: {showSystemProfiles}");
                
                // Save to settings
                var settings = AppSettings.Load();
                settings.ShowSystemProfiles = showSystemProfiles;
                settings.Save();
                
                // Notify listeners (MainWindow) about the change
                ShowSystemProfilesChanged?.Invoke(null, showSystemProfiles);
                
                System.Diagnostics.Debug.WriteLine($"[SettingsView] ShowSystemProfiles saved and event raised");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[SettingsView] ShowSystemProfiles change error: {ex.Message}");
            }
        }

        private void CompressionCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (_isInitializing || !IsLoaded) return;
            
            if (CompressionCombo.SelectedItem is ComboBoxItem item)
            {
                var compressionLevel = item.Tag?.ToString() ?? "Normal";
                
                try
                {
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Compression level changed to: {compressionLevel}");
                    
                    // Save to settings
                    var settings = AppSettings.Load();
                    settings.CompressionLevel = compressionLevel;
                    settings.Save();
                    
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Compression level saved: {compressionLevel}");
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Compression level change error: {ex.Message}");
                }
            }
        }

        private void CreateArchiveCheck_Changed(object sender, RoutedEventArgs e)
        {
            if (_isInitializing || !IsLoaded) return;
            
            try
            {
                var createArchive = CreateArchiveCheck?.IsChecked ?? true;
                System.Diagnostics.Debug.WriteLine($"[SettingsView] CreateArchive changed to: {createArchive}");
                
                // Save to settings
                var settings = AppSettings.Load();
                settings.CreateArchive = createArchive;
                settings.Save();
                
                System.Diagnostics.Debug.WriteLine($"[SettingsView] CreateArchive saved: {createArchive}");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[SettingsView] CreateArchive change error: {ex.Message}");
            }
        }

        private static void RestartApplication()
        {
            try
            {
                var exePath = Environment.ProcessPath;
                if (!string.IsNullOrEmpty(exePath))
                {
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Restarting application: {exePath}");
                    System.Diagnostics.Process.Start(exePath);
                    Application.Current.Shutdown();
                }
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[SettingsView] Failed to restart: {ex.Message}");
            }
        }

        private void SaveSettings_Click(object sender, RoutedEventArgs e)
        {
            try
            {
                // Save all settings
                var settings = AppSettings.Load();
                
                // Save compression setting
                if (CompressionCombo?.SelectedItem is ComboBoxItem compressionItem)
                {
                    settings.CompressionLevel = compressionItem.Tag?.ToString() ?? "Normal";
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Saving CompressionLevel: {settings.CompressionLevel}");
                }
                
                // Save create archive setting
                if (CreateArchiveCheck != null)
                {
                    settings.CreateArchive = CreateArchiveCheck.IsChecked ?? true;
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Saving CreateArchive: {settings.CreateArchive}");
                }
                
                settings.Save();

                ThemedMessageBoxWindow.Show(
                    L("Settings.SavedSuccessfully"), 
                    L("Settings.Title"), 
                    MessageBoxButton.OK, 
                    MessageBoxImage.Information,
                    Window.GetWindow(this));
            }
            catch (Exception ex)
            {
                ThemedMessageBoxWindow.Show(
                    L("Settings.SaveFailed", ex.Message), 
                    L("Message.Error"), 
                    MessageBoxButton.OK, 
                    MessageBoxImage.Error,
                    Window.GetWindow(this));
            }
        }

        private void ResetSettings_Click(object sender, RoutedEventArgs e)
        {
            var result = ThemedMessageBoxWindow.Show(
                L("Settings.ResetConfirm"),
                L("Settings.Reset"),
                MessageBoxButton.YesNo,
                MessageBoxImage.Question,
                Window.GetWindow(this));

            if (result == MessageBoxResult.Yes)
            {
                try
                {
                    _isInitializing = true;
                    
                    // Reset theme
                    ThemeService.Instance.SetTheme(AppTheme.System);
                    ThemeCombo.SelectedIndex = 0;

                    // Reset language to auto-detect
                    LocalizationService.Instance.DetectAndSetSystemLanguage();
                    LanguageCombo.SelectedIndex = 0;

                    // Reset ShowSystemProfiles
                    if (ShowSystemProfilesCheck != null)
                    {
                        ShowSystemProfilesCheck.IsChecked = false;
                    }

                    // Reset compression settings
                    if (CompressionCombo != null)
                    {
                        CompressionCombo.SelectedIndex = 2; // Normal
                    }
                    
                    if (CreateArchiveCheck != null)
                    {
                        CreateArchiveCheck.IsChecked = true;
                    }

                    // Save default settings
                    var settings = new AppSettings();
                    settings.Save();

                    _isInitializing = false;
                    
                    // Notify listeners about ShowSystemProfiles reset
                    ShowSystemProfilesChanged?.Invoke(null, false);
                    
                    ThemedMessageBoxWindow.Show(
                        L("Settings.ResetComplete"), 
                        L("Settings.Title"), 
                        MessageBoxButton.OK, 
                        MessageBoxImage.Information,
                        Window.GetWindow(this));
                }
                catch (Exception ex)
                {
                    _isInitializing = false;
                    ThemedMessageBoxWindow.Show(
                        L("Settings.ResetFailed", ex.Message), 
                        L("Message.Error"), 
                        MessageBoxButton.OK, 
                        MessageBoxImage.Error,
                        Window.GetWindow(this));
                }
            }
        }

        /// <summary>
        /// Helper method to get localized strings.
        /// </summary>
        private static string L(string key) => LocalizationService.Instance?.GetString(key) ?? key;
        
        /// <summary>
        /// Helper method to get localized strings with parameters.
        /// </summary>
        private static string L(string key, params object[] args) => LocalizationService.Instance?.GetString(key, args) ?? key;
        
        // ============================================================================
        // Dependency Management
        // ============================================================================
        
        private async void RefreshDependencies_Click(object sender, RoutedEventArgs e)
        {
            await UpdateDependencyStatusAsync();
        }
        
        private async void InstallDependencies_Click(object sender, RoutedEventArgs e)
        {
            var missingDeps = await DependencyManagerService.GetMissingOptionalDependenciesAsync();
            
            if (missingDeps.Count == 0)
            {
                ThemedMessageBoxWindow.Show(
                    L("Settings.AllDependenciesInstalled"),
                    L("Settings.DependencyStatus"),
                    MessageBoxButton.OK,
                    MessageBoxImage.Information);
                return;
            }
            
            // Show confirmation dialog
            string depsText = string.Join("\n• ", missingDeps.Select(d => d.Name));
            string message = $"{L("Settings.InstallDependenciesConfirm")}\n\n• {depsText}\n\n{L("Settings.RestartRequired")}";
            
            var result = ThemedMessageBoxWindow.Show(
                message,
                L("Settings.InstallDependencies"),
                MessageBoxButton.YesNo,
                MessageBoxImage.Question);
            
            if (result == MessageBoxResult.Yes)
            {
                bool anyInstalled = false;
                
                foreach (var dep in missingDeps)
                {
                    bool installed = await DependencyManagerService.NotifyUserAboutMissingDependencyAsync(dep, Window.GetWindow(this));
                    if (installed)
                    {
                        anyInstalled = true;
                    }
                }
                
                if (anyInstalled)
                {
                    // Ask for restart
                    var restartResult = ThemedMessageBoxWindow.Show(
                        L("Settings.RestartNowPrompt"),
                        L("Settings.InstallComplete"),
                        MessageBoxButton.YesNo,
                        MessageBoxImage.Information);
                    
                    if (restartResult == MessageBoxResult.Yes)
                    {
                        // Restart application
                        System.Diagnostics.Process.Start(Application.ResourceAssembly.Location);
                        Application.Current.Shutdown();
                    }
                    else
                    {
                        await UpdateDependencyStatusAsync();
                    }
                }
            }
        }
        
        private async System.Threading.Tasks.Task UpdateDependencyStatusAsync()
        {
            try
            {
                var allDeps = await DependencyManagerService.CheckAllDependenciesAsync();
                
                // Find Zstd
                bool zstdAvailable = false;
                var zstdDep = allDeps.FirstOrDefault(d => d.Name.Contains("Zstandard", StringComparison.OrdinalIgnoreCase));
                if (zstdDep != null)
                {
                    zstdAvailable = zstdDep.Status == Services.DependencyStatus.Available;
                    UpdateDependencyUI(
                        ZstdStatusIcon,
                        ZstdStatusText,
                        zstdAvailable,
                        zstdAvailable ? "Available" : "Missing");
                }
                
                // Find VC++ Runtime
                var vcDep = allDeps.FirstOrDefault(d => d.Name.Contains("Visual C++", StringComparison.OrdinalIgnoreCase));
                if (vcDep != null)
                {
                    UpdateDependencyUI(
                        VCRuntimeStatusIcon,
                        VCRuntimeStatusText,
                        vcDep.Status == Services.DependencyStatus.Available,
                        vcDep.Status == Services.DependencyStatus.Available ? "Available" : "Missing");
                }
                
                // Show/hide install button
                bool anyMissing = allDeps.Any(d => d.Status == Services.DependencyStatus.Missing && d.Type == Services.DependencyType.Optional);
                InstallDependenciesButton.Visibility = anyMissing ? Visibility.Visible : Visibility.Collapsed;
                
                // Enable/disable compression options based on Zstandard availability
                UpdateCompressionOptionsState(zstdAvailable);
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[SettingsView] Failed to update dependency status: {ex.Message}");
            }
        }
        
        private void UpdateCompressionOptionsState(bool zstdAvailable)
        {
            Dispatcher.Invoke(() =>
            {
                if (CompressionCombo == null) return;
                
                if (!zstdAvailable)
                {
                    // Zstandard is missing - disable compression options except "None"
                    // Set to "None" if currently on a compression level
                    if (CompressionCombo.SelectedIndex != 0)
                    {
                        _isInitializing = true;
                        CompressionCombo.SelectedIndex = 0; // "None"
                        _isInitializing = false;
                        
                        // Save the setting
                        var settings = AppSettings.Load();
                        settings.CompressionLevel = "None";
                        settings.Save();
                    }
                    
                    // Disable compression level items (Fast, Normal, Maximum)
                    for (int i = 1; i < CompressionCombo.Items.Count; i++)
                    {
                        if (CompressionCombo.Items[i] is ComboBoxItem item)
                        {
                            item.IsEnabled = false;
                            item.ToolTip = L("Settings.DependencyRequired");
                        }
                    }
                    
                    CompressionCombo.ToolTip = L("Settings.CompressionRequiresDependency");
                }
                else
                {
                    // Zstandard is available - enable all compression options
                    for (int i = 0; i < CompressionCombo.Items.Count; i++)
                    {
                        if (CompressionCombo.Items[i] is ComboBoxItem item)
                        {
                            item.IsEnabled = true;
                            item.ClearValue(ToolTipProperty);
                        }
                    }
                    
                    CompressionCombo.ClearValue(ToolTipProperty);
                }
            });
        }
        
        private void UpdateDependencyUI(TextBlock iconBlock, TextBlock statusTextBlock, bool isAvailable, string statusText)
        {
            Dispatcher.Invoke(() =>
            {
                if (isAvailable)
                {
                    iconBlock.Text = "\uE73E"; // Checkmark
                    iconBlock.Foreground = new System.Windows.Media.SolidColorBrush(System.Windows.Media.Color.FromRgb(16, 185, 129)); // Green
                    statusTextBlock.Text = L("Settings.Available");
                    statusTextBlock.Foreground = new System.Windows.Media.SolidColorBrush(System.Windows.Media.Color.FromRgb(16, 185, 129));
                }
                else
                {
                    iconBlock.Text = "\uE783"; // Warning
                    iconBlock.Foreground = new System.Windows.Media.SolidColorBrush(System.Windows.Media.Color.FromRgb(245, 158, 11)); // Orange
                    statusTextBlock.Text = L("Settings.Missing");
                    statusTextBlock.Foreground = new System.Windows.Media.SolidColorBrush(System.Windows.Media.Color.FromRgb(245, 158, 11));
                }
            });
        }
    }
}

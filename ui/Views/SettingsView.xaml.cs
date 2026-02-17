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
using OpenWizz.UI.Resources;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.Views;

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
            LocalizationManager.Instance.PropertyChanged += OnLocalizationChanged;
            ThemeService.Instance.ThemeChanged += OnThemeChanged;
        }

        private void SettingsView_Unloaded(object sender, RoutedEventArgs e)
        {
            // Unsubscribe to prevent memory leaks
            LocalizationManager.Instance.PropertyChanged -= OnLocalizationChanged;
            ThemeService.Instance.ThemeChanged -= OnThemeChanged;
        }

        private void OnLocalizationChanged(object? sender, System.ComponentModel.PropertyChangedEventArgs e)
        {
            if (string.IsNullOrEmpty(e.PropertyName) || e.PropertyName == "CurrentCulture")
            {
                Dispatcher.BeginInvoke(() =>
                {
                    var culture = LocalizationManager.Instance.CurrentCulture;
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Language changed event received: {culture.Name}");
                    // UI will update automatically through bindings
                });
            }
        }

        private static void OnThemeChanged(object? sender, AppTheme newTheme) =>
            System.Diagnostics.Debug.WriteLine($"[SettingsView] Theme changed to: {newTheme}");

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

                // Load EnableAnimations setting
                if (EnableAnimationsCheck != null)
                {
                    EnableAnimationsCheck.IsChecked = settings.EnableAnimations;
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] EnableAnimations: {settings.EnableAnimations}");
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

                // Load WiFi export settings
                if (IncludeWifiProfilesCheck != null)
                {
                    IncludeWifiProfilesCheck.IsChecked = settings.IncludeWifiProfiles;
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] IncludeWifiProfiles: {settings.IncludeWifiProfiles}");
                }

                if (WifiIncludeClearPasswordsCheck != null)
                {
                    WifiIncludeClearPasswordsCheck.IsChecked = settings.WifiIncludeClearPasswords;
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] WifiIncludeClearPasswords: {settings.WifiIncludeClearPasswords}");
                }

                // Load advanced export settings
                if (IncludeAppDataLocalCheck != null)
                {
                    IncludeAppDataLocalCheck.IsChecked = settings.IncludeAppDataLocal;
                }

                if (IncludeAppDataLocalLowCheck != null)
                {
                    IncludeAppDataLocalLowCheck.IsChecked = settings.IncludeAppDataLocalLow;
                }

                if (IncludeOneDriveCheck != null)
                {
                    IncludeOneDriveCheck.IsChecked = settings.IncludeOneDrive;
                }

                if (IncludeHiddenFoldersCheck != null)
                {
                    IncludeHiddenFoldersCheck.IsChecked = settings.IncludeHiddenFolders;
                }

                if (UseSmartFilterCheck != null)
                {
                    UseSmartFilterCheck.IsChecked = settings.UseSmartFilter;
                }

                if (IncludeProductKeysCheck != null)
                {
                    IncludeProductKeysCheck.IsChecked = settings.IncludeProductKeys;
                }

                if (IncludeDriversCheck != null)
                {
                    IncludeDriversCheck.IsChecked = settings.IncludeDrivers;
                }

                if (IncludeSystemEssentialsCheck != null)
                {
                    IncludeSystemEssentialsCheck.IsChecked = settings.IncludeSystemEssentials;
                }

                if (IncludeNetworkDrivesCheck != null)
                {
                    IncludeNetworkDrivesCheck.IsChecked = settings.IncludeNetworkDrives;
                }

                if (FullCopyModeCheck != null)
                {
                    FullCopyModeCheck.IsChecked = settings.FullCopyMode;
                }

                // Load advanced import settings
                if (RepairAppXCheck != null)
                {
                    RepairAppXCheck.IsChecked = settings.RepairAppX;
                }

                // Load system settings
                if (VssEnabledCheck != null)
                {
                    VssEnabledCheck.IsChecked = settings.VssEnabled;
                }

                if (PreserveAclCheck != null)
                {
                    PreserveAclCheck.IsChecked = settings.PreserveAcl;
                }

                // Set log path display
                var logPath = Path.Combine(
                    Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                    "OpenWizz", "logs");
                LogPathText.Text = logPath;
                
                // Update dependency status
                _ = UpdateDependencyStatusAsync();
                
                System.Diagnostics.Debug.WriteLine($"[SettingsView] Settings loaded - Theme: {currentTheme}, Language: {savedLang}, CurrentServiceLang: {LocalizationManager.Instance.CurrentCulture.Name}");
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
                        L("Shared.Message_ThemeChangeFailed", ex.Message), 
                        L("Shared.Message_Error"), 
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
                        actualLang = System.Globalization.CultureInfo.CurrentUICulture.TwoLetterISOLanguageName;
                        LocalizationManager.Instance.SetCulture(actualLang);
                        System.Diagnostics.Debug.WriteLine($"[SettingsView] Auto-detect applied: {actualLang}");
                    }
                    else
                    {
                        LocalizationManager.Instance.SetCulture(langCode);
                        System.Diagnostics.Debug.WriteLine($"[SettingsView] Specific language applied: {langCode}");
                    }
                    
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Current service language: {LocalizationManager.Instance.CurrentCulture.Name}");
                    
                    
                    // Ask user if they want to restart for complete effect - use ThemedMessageBoxWindow
                    var result = ThemedMessageBoxWindow.Show(
                        L("Shared.Message_LanguageChanged"),
                        L("Shared.Message_RestartRequired"),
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
                        L("Shared.Message_LanguageChangeFailed", ex.Message), 
                        L("Shared.Message_Error"), 
                        MessageBoxButton.OK, 
                        MessageBoxImage.Warning,
                        Window.GetWindow(this));
                }
            }
        }

        private void ShowSystemProfilesCheck_Changed(object sender, RoutedEventArgs e)
        {
            if (_isInitializing || !IsLoaded)
            {
                return;
            }

            try
            {
                bool showSystemProfiles = ShowSystemProfilesCheck?.IsChecked ?? false;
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

        private void EnableAnimationsCheck_Changed(object sender, RoutedEventArgs e)
        {
            if (_isInitializing || !IsLoaded)
            {
                return;
            }

            try
            {
                bool enableAnimations = EnableAnimationsCheck?.IsChecked ?? true;
                System.Diagnostics.Debug.WriteLine($"[SettingsView] EnableAnimations changed to: {enableAnimations}");

                // Save to settings
                var settings = AppSettings.Load();
                settings.EnableAnimations = enableAnimations;
                settings.Save();

                System.Diagnostics.Debug.WriteLine($"[SettingsView] EnableAnimations saved");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[SettingsView] EnableAnimations change error: {ex.Message}");
            }
        }

        private void CompressionCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (_isInitializing || !IsLoaded)
            {
                return;
            }
            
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
            if (_isInitializing || !IsLoaded)
            {
                return;
            }

            try
            {
                bool createArchive = CreateArchiveCheck?.IsChecked ?? true;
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

        private void IncludeWifiProfilesCheck_Changed(object sender, RoutedEventArgs e)
        {
            if (_isInitializing || !IsLoaded)
            {
                return;
            }

            try
            {
                bool includeWifi = IncludeWifiProfilesCheck?.IsChecked ?? true;
                System.Diagnostics.Debug.WriteLine($"[SettingsView] IncludeWifiProfiles changed to: {includeWifi}");

                var settings = AppSettings.Load();
                settings.IncludeWifiProfiles = includeWifi;
                settings.Save();

                System.Diagnostics.Debug.WriteLine($"[SettingsView] IncludeWifiProfiles saved: {includeWifi}");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[SettingsView] IncludeWifiProfiles change error: {ex.Message}");
            }
        }

        private void WifiIncludeClearPasswordsCheck_Changed(object sender, RoutedEventArgs e)
        {
            if (_isInitializing || !IsLoaded)
            {
                return;
            }

            try
            {
                bool includeClear = WifiIncludeClearPasswordsCheck?.IsChecked ?? false;
                System.Diagnostics.Debug.WriteLine($"[SettingsView] WifiIncludeClearPasswords changed to: {includeClear}");

                var settings = AppSettings.Load();
                settings.WifiIncludeClearPasswords = includeClear;
                settings.Save();

                System.Diagnostics.Debug.WriteLine($"[SettingsView] WifiIncludeClearPasswords saved: {includeClear}");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[SettingsView] WifiIncludeClearPasswords change error: {ex.Message}");
            }
        }

        private void AdvancedExportOption_Changed(object sender, RoutedEventArgs e)
        {
            if (_isInitializing || !IsLoaded)
            {
                return;
            }

            try
            {
                var settings = AppSettings.Load();
                settings.IncludeAppDataLocal = IncludeAppDataLocalCheck?.IsChecked ?? true;
                settings.IncludeAppDataLocalLow = IncludeAppDataLocalLowCheck?.IsChecked ?? true;
                settings.IncludeOneDrive = IncludeOneDriveCheck?.IsChecked ?? true;
                settings.IncludeHiddenFolders = IncludeHiddenFoldersCheck?.IsChecked ?? true;
                settings.UseSmartFilter = UseSmartFilterCheck?.IsChecked ?? false;
                settings.IncludeProductKeys = IncludeProductKeysCheck?.IsChecked ?? true;
                settings.IncludeDrivers = IncludeDriversCheck?.IsChecked ?? false;
                settings.IncludeSystemEssentials = IncludeSystemEssentialsCheck?.IsChecked ?? false;
                settings.IncludeNetworkDrives = IncludeNetworkDrivesCheck?.IsChecked ?? true;
                settings.FullCopyMode = FullCopyModeCheck?.IsChecked ?? false;
                settings.Save();

                System.Diagnostics.Debug.WriteLine("[SettingsView] Advanced export options saved");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[SettingsView] Advanced export option change error: {ex.Message}");
            }
        }

        private void AdvancedImportOption_Changed(object sender, RoutedEventArgs e)
        {
            if (_isInitializing || !IsLoaded)
            {
                return;
            }

            try
            {
                var settings = AppSettings.Load();
                settings.RepairAppX = RepairAppXCheck?.IsChecked ?? true;
                settings.Save();

                System.Diagnostics.Debug.WriteLine($"[SettingsView] RepairAppX saved: {settings.RepairAppX}");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[SettingsView] Advanced import option change error: {ex.Message}");
            }
        }

        private void VssOption_Changed(object sender, RoutedEventArgs e)
        {
            if (_isInitializing || !IsLoaded)
            {
                return;
            }

            try
            {
                var settings = AppSettings.Load();
                settings.VssEnabled = VssEnabledCheck?.IsChecked ?? true;
                settings.Save();

                System.Diagnostics.Debug.WriteLine($"[SettingsView] VssEnabled saved: {settings.VssEnabled}");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[SettingsView] VSS option change error: {ex.Message}");
            }
        }

        private void CopyOption_Changed(object sender, RoutedEventArgs e)
        {
            if (_isInitializing || !IsLoaded)
            {
                return;
            }

            try
            {
                var settings = AppSettings.Load();
                settings.PreserveAcl = PreserveAclCheck?.IsChecked ?? true;
                settings.Save();

                System.Diagnostics.Debug.WriteLine($"[SettingsView] PreserveAcl saved: {settings.PreserveAcl}");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[SettingsView] Copy option change error: {ex.Message}");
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
                    L("Settings.Settings_SavedSuccessfully"), 
                    L("Settings.Settings_Title"), 
                    MessageBoxButton.OK, 
                    MessageBoxImage.Information,
                    Window.GetWindow(this));
            }
            catch (Exception ex)
            {
                ThemedMessageBoxWindow.Show(
                    L("Settings.Settings_SaveFailed", ex.Message), 
                    L("Shared.Message_Error"), 
                    MessageBoxButton.OK, 
                    MessageBoxImage.Error,
                    Window.GetWindow(this));
            }
        }

        private void ResetSettings_Click(object sender, RoutedEventArgs e)
        {
            var result = ThemedMessageBoxWindow.Show(
                L("Settings.Settings_ResetConfirm"),
                L("Settings.Settings_Reset"),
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
                    var systemLang = System.Globalization.CultureInfo.CurrentUICulture.TwoLetterISOLanguageName;
                    LocalizationManager.Instance.SetCulture(systemLang);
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

                    // Reset advanced export options
                    if (IncludeAppDataLocalCheck != null)
                    {
                        IncludeAppDataLocalCheck.IsChecked = true;
                    }

                    if (IncludeAppDataLocalLowCheck != null)
                    {
                        IncludeAppDataLocalLowCheck.IsChecked = true;
                    }

                    if (IncludeOneDriveCheck != null)
                    {
                        IncludeOneDriveCheck.IsChecked = true;
                    }

                    if (IncludeHiddenFoldersCheck != null)
                    {
                        IncludeHiddenFoldersCheck.IsChecked = true;
                    }

                    if (UseSmartFilterCheck != null)
                    {
                        UseSmartFilterCheck.IsChecked = false;
                    }

                    if (IncludeProductKeysCheck != null)
                    {
                        IncludeProductKeysCheck.IsChecked = true;
                    }

                    if (IncludeDriversCheck != null)
                    {
                        IncludeDriversCheck.IsChecked = false;
                    }

                    if (IncludeSystemEssentialsCheck != null)
                    {
                        IncludeSystemEssentialsCheck.IsChecked = false;
                    }

                    if (FullCopyModeCheck != null)
                    {
                        FullCopyModeCheck.IsChecked = false;
                    }

                    // Reset advanced import options
                    if (RepairAppXCheck != null)
                    {
                        RepairAppXCheck.IsChecked = true;
                    }

                    // Reset system options
                    if (VssEnabledCheck != null)
                    {
                        VssEnabledCheck.IsChecked = true;
                    }

                    if (PreserveAclCheck != null)
                    {
                        PreserveAclCheck.IsChecked = true;
                    }

                    // Save default settings
                    var settings = new AppSettings();
                    settings.Save();

                    _isInitializing = false;
                    
                    // Notify listeners about ShowSystemProfiles reset
                    ShowSystemProfilesChanged?.Invoke(null, false);
                    
                    ThemedMessageBoxWindow.Show(
                        L("Settings.Settings_ResetComplete"), 
                        L("Settings.Settings_Title"), 
                        MessageBoxButton.OK, 
                        MessageBoxImage.Information,
                        Window.GetWindow(this));
                }
                catch (Exception ex)
                {
                    _isInitializing = false;
                    ThemedMessageBoxWindow.Show(
                        L("Settings.Settings_ResetFailed", ex.Message), 
                        L("Shared.Message_Error"), 
                        MessageBoxButton.OK, 
                        MessageBoxImage.Error,
                        Window.GetWindow(this));
                }
            }
        }

        /// <summary>
        /// Helper method to get localized strings.
        /// </summary>
        private static string L(string key) => LocalizationManager.Instance[key];
        
        /// <summary>
        /// Helper method to get localized strings with parameters.
        /// </summary>
        private static string L(string key, params object[] args)
        {
            var format = LocalizationManager.Instance[key];
            try { return string.Format(format, args); } catch { return format; }
        }
        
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
                
                // Zstandard is always bundled - show as available
                UpdateDependencyUI(
                    ZstdStatusIcon,
                    ZstdStatusText,
                    true,
                    "Available");
                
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
                
                // Show/hide install button - only for VC++ Runtime (Zstd is always bundled)
                bool anyMissing = allDeps.Any(d => 
                    d.Status == Services.DependencyStatus.Missing && 
                    d.Type == Services.DependencyType.Optional &&
                    !d.Name.Contains("Zstandard", StringComparison.OrdinalIgnoreCase));
                InstallDependenciesButton.Visibility = anyMissing ? Visibility.Visible : Visibility.Collapsed;
                
                // Compression options are always enabled since Zstandard is bundled
                UpdateCompressionOptionsState(true);
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[SettingsView] Failed to update dependency status: {ex.Message}");
            }
        }
        
        private void UpdateCompressionOptionsState(bool zstdAvailable)
        {
            // Zstandard is bundled with the application - all compression options are always enabled
            Dispatcher.BeginInvoke(() =>
            {
                if (CompressionCombo == null) return;
                
                for (int i = 0; i < CompressionCombo.Items.Count; i++)
                {
                    if (CompressionCombo.Items[i] is ComboBoxItem item)
                    {
                        item.IsEnabled = true;
                        item.ClearValue(ToolTipProperty);
                    }
                }
                
                CompressionCombo.ClearValue(ToolTipProperty);
            });
        }
        
        private void UpdateDependencyUI(TextBlock iconBlock, TextBlock statusTextBlock, bool isAvailable, string _)
        {
            Dispatcher.BeginInvoke(() =>
            {
                if (isAvailable)
                {
                    iconBlock.Text = "\uE73E"; // Checkmark
                    iconBlock.Foreground = new System.Windows.Media.SolidColorBrush(System.Windows.Media.Color.FromRgb(16, 185, 129)); // Green
                    statusTextBlock.Text = L("Settings.Settings_Available");
                    statusTextBlock.Foreground = new System.Windows.Media.SolidColorBrush(System.Windows.Media.Color.FromRgb(16, 185, 129));
                }
                else
                {
                    iconBlock.Text = "\uE783"; // Warning
                    iconBlock.Foreground = new System.Windows.Media.SolidColorBrush(System.Windows.Media.Color.FromRgb(245, 158, 11)); // Orange
                    statusTextBlock.Text = L("Settings.Settings_Missing");
                    statusTextBlock.Foreground = new System.Windows.Media.SolidColorBrush(System.Windows.Media.Color.FromRgb(245, 158, 11));
                }
            });
        }
    }

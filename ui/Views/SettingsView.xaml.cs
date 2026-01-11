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
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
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
            InitializeComponent();
            Loaded += SettingsView_Loaded;
            Unloaded += SettingsView_Unloaded;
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

        private void OnThemeChanged(object? sender, AppTheme newTheme)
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
                        actualLang = langCode;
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
                ShowSystemProfilesChanged?.Invoke(this, showSystemProfiles);
                
                System.Diagnostics.Debug.WriteLine($"[SettingsView] ShowSystemProfiles saved and event raised");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[SettingsView] ShowSystemProfiles change error: {ex.Message}");
            }
        }

        private void RestartApplication()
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

        private void PasswordProtectCheck_Checked(object sender, RoutedEventArgs e)
        {
            if (PasswordPanel != null)
                PasswordPanel.Visibility = Visibility.Visible;
        }

        private void PasswordProtectCheck_Unchecked(object sender, RoutedEventArgs e)
        {
            if (PasswordPanel != null)
            {
                PasswordPanel.Visibility = Visibility.Collapsed;
                ArchivePasswordBox?.Clear();
                ArchivePasswordConfirmBox?.Clear();
                if (PasswordMatchText != null)
                    PasswordMatchText.Visibility = Visibility.Collapsed;
            }
        }

        private void ArchivePasswordBox_PasswordChanged(object sender, RoutedEventArgs e)
        {
            ValidatePasswordMatch();
        }

        private void ArchivePasswordConfirmBox_PasswordChanged(object sender, RoutedEventArgs e)
        {
            ValidatePasswordMatch();
        }

        private void ValidatePasswordMatch()
        {
            if (ArchivePasswordBox == null || ArchivePasswordConfirmBox == null || PasswordMatchText == null)
                return;

            var password = ArchivePasswordBox.Password;
            var confirmPassword = ArchivePasswordConfirmBox.Password;

            if (string.IsNullOrEmpty(password) && string.IsNullOrEmpty(confirmPassword))
            {
                PasswordMatchText.Visibility = Visibility.Collapsed;
                return;
            }

            if (string.IsNullOrEmpty(confirmPassword))
            {
                PasswordMatchText.Visibility = Visibility.Collapsed;
                return;
            }

            if (password == confirmPassword)
            {
                // Use checkmark symbol + text
                PasswordMatchText.Text = "? " + L("Settings.PasswordsMatch");
                PasswordMatchText.Foreground = new System.Windows.Media.SolidColorBrush(
                    System.Windows.Media.Color.FromRgb(34, 197, 94));
                PasswordMatchText.Visibility = Visibility.Visible;
            }
            else
            {
                // Use X symbol + text
                PasswordMatchText.Text = "? " + L("Settings.PasswordsNoMatch");
                PasswordMatchText.Foreground = new System.Windows.Media.SolidColorBrush(
                    System.Windows.Media.Color.FromRgb(239, 68, 68));
                PasswordMatchText.Visibility = Visibility.Visible;
            }
        }

        private void PasswordPreviewDown(object sender, MouseButtonEventArgs e)
        {
            if (PasswordEyeIcon != null)
                PasswordEyeIcon.Text = "\uE7B4"; // Hide icon
        }

        private void PasswordPreviewUp(object sender, MouseButtonEventArgs e)
        {
            if (PasswordEyeIcon != null)
                PasswordEyeIcon.Text = "\uE7B3"; // RedEye icon (show)
        }

        private void PasswordConfirmPreviewDown(object sender, MouseButtonEventArgs e)
        {
            if (PasswordConfirmEyeIcon != null)
                PasswordConfirmEyeIcon.Text = "\uE7B4"; // Hide icon
        }

        private void PasswordConfirmPreviewUp(object sender, MouseButtonEventArgs e)
        {
            if (PasswordConfirmEyeIcon != null)
                PasswordConfirmEyeIcon.Text = "\uE7B3"; // RedEye icon (show)
        }

        private void SaveSettings_Click(object sender, RoutedEventArgs e)
        {
            try
            {
                // Validate password if protection is enabled
                if (PasswordProtectCheck.IsChecked == true)
                {
                    var password = ArchivePasswordBox?.Password ?? "";
                    var confirmPassword = ArchivePasswordConfirmBox?.Password ?? "";
                    
                    if (string.IsNullOrEmpty(password))
                    {
                        ThemedMessageBoxWindow.Show(
                            L("Settings.EnterPassword"), 
                            L("Message.Validation"), 
                            MessageBoxButton.OK, 
                            MessageBoxImage.Warning,
                            Window.GetWindow(this));
                        return;
                    }
                    
                    if (password != confirmPassword)
                    {
                        ThemedMessageBoxWindow.Show(
                            L("Settings.PasswordsNoMatch"), 
                            L("Message.Validation"), 
                            MessageBoxButton.OK, 
                            MessageBoxImage.Warning,
                            Window.GetWindow(this));
                        return;
                    }
                }
                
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
                    
                    if (PasswordProtectCheck != null)
                    {
                        PasswordProtectCheck.IsChecked = false;
                    }

                    // Save default settings
                    var settings = new AppSettings();
                    settings.Save();

                    _isInitializing = false;
                    
                    // Notify listeners about ShowSystemProfiles reset
                    ShowSystemProfilesChanged?.Invoke(this, false);
                    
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
        private static string L(string key) => LocalizationService.Instance.GetString(key);
        
        /// <summary>
        /// Helper method to get localized strings with parameters.
        /// </summary>
        private static string L(string key, params object[] args) => LocalizationService.Instance.GetString(key, args);
    }
}

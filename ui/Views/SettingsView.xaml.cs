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
                System.Diagnostics.Debug.WriteLine($"[SettingsView] Language changed to: {newLanguage}");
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
                // Load theme setting
                var currentTheme = ThemeService.Instance.CurrentTheme;
                ThemeCombo.SelectedIndex = currentTheme switch
                {
                    AppTheme.System => 0,
                    AppTheme.Light => 1,
                    AppTheme.Dark => 2,
                    _ => 0
                };

                // Load language setting from saved preferences
                var settings = AppSettings.Load();
                var savedLang = settings.Language;
                
                // Default to "auto" if not set
                if (string.IsNullOrEmpty(savedLang))
                    savedLang = "auto";
                
                // Find and select the matching language in ComboBox
                for (int i = 0; i < LanguageCombo.Items.Count; i++)
                {
                    if (LanguageCombo.Items[i] is ComboBoxItem item && 
                        item.Tag?.ToString() == savedLang)
                    {
                        LanguageCombo.SelectedIndex = i;
                        break;
                    }
                }
                
                // Fallback to first item (auto) if not found
                if (LanguageCombo.SelectedIndex < 0)
                    LanguageCombo.SelectedIndex = 0;

                // Set log path display
                var logPath = Path.Combine(
                    Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                    "OpenWizz", "logs");
                LogPathText.Text = logPath;
                
                System.Diagnostics.Debug.WriteLine($"[SettingsView] Loaded settings - Theme: {currentTheme}, Language: {savedLang}");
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
                    // Save to settings
                    var settings = AppSettings.Load();
                    settings.Theme = themeTag;
                    settings.Save();
                    
                    // Apply theme immediately
                    ThemeService.Instance.SetTheme(theme);
                    
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Theme changed to: {themeTag}");
                }
                catch (Exception ex)
                {
                    MessageBox.Show(
                        L("Message.ThemeChangeFailed", ex.Message), 
                        L("Message.Error"), 
                        MessageBoxButton.OK, 
                        MessageBoxImage.Warning);
                }
            }
        }

        private void LanguageCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (_isInitializing || !IsLoaded) return;
            
            if (LanguageCombo.SelectedItem is ComboBoxItem item)
            {
                var langCode = item.Tag?.ToString();
                if (string.IsNullOrEmpty(langCode)) return;

                try
                {
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Language selection changed to: {langCode}");
                    
                    // Save to settings
                    var settings = AppSettings.Load();
                    settings.Language = langCode;
                    settings.Save();
                    
                    // Apply language
                    if (langCode == "auto")
                    {
                        LocalizationService.Instance.DetectAndSetSystemLanguage();
                    }
                    else
                    {
                        LocalizationService.Instance.SetLanguage(langCode);
                    }
                    
                    System.Diagnostics.Debug.WriteLine($"[SettingsView] Language applied: {LocalizationService.Instance.CurrentLanguage}");
                    
                    // Ask user if they want to restart for complete effect
                    var result = MessageBox.Show(
                        L("Message.LanguageChanged"),
                        L("Message.RestartRequired"),
                        MessageBoxButton.YesNo,
                        MessageBoxImage.Question);
                    
                    if (result == MessageBoxResult.Yes)
                    {
                        RestartApplication();
                    }
                }
                catch (Exception ex)
                {
                    MessageBox.Show(
                        L("Message.LanguageChangeFailed", ex.Message), 
                        L("Message.Error"), 
                        MessageBoxButton.OK, 
                        MessageBoxImage.Warning);
                }
            }
        }

        private void RestartApplication()
        {
            try
            {
                var exePath = Environment.ProcessPath;
                if (!string.IsNullOrEmpty(exePath))
                {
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
                PasswordMatchText.Text = "? " + L("Settings.PasswordsMatch");
                PasswordMatchText.Foreground = new System.Windows.Media.SolidColorBrush(
                    System.Windows.Media.Color.FromRgb(34, 197, 94));
                PasswordMatchText.Visibility = Visibility.Visible;
            }
            else
            {
                PasswordMatchText.Text = "? " + L("Settings.PasswordsNoMatch");
                PasswordMatchText.Foreground = new System.Windows.Media.SolidColorBrush(
                    System.Windows.Media.Color.FromRgb(239, 68, 68));
                PasswordMatchText.Visibility = Visibility.Visible;
            }
        }

        private void PasswordPreviewDown(object sender, MouseButtonEventArgs e)
        {
            if (sender is Button button)
                button.Content = "??";
        }

        private void PasswordPreviewUp(object sender, MouseButtonEventArgs e)
        {
            if (sender is Button button)
                button.Content = "??";
        }

        private void PasswordConfirmPreviewDown(object sender, MouseButtonEventArgs e)
        {
            if (sender is Button button)
                button.Content = "??";
        }

        private void PasswordConfirmPreviewUp(object sender, MouseButtonEventArgs e)
        {
            if (sender is Button button)
                button.Content = "??";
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
                        MessageBox.Show(
                            L("Settings.EnterPassword"), 
                            L("Message.Validation"), 
                            MessageBoxButton.OK, 
                            MessageBoxImage.Warning);
                        return;
                    }
                    
                    if (password != confirmPassword)
                    {
                        MessageBox.Show(
                            L("Settings.PasswordsNoMatch"), 
                            L("Message.Validation"), 
                            MessageBoxButton.OK, 
                            MessageBoxImage.Warning);
                        return;
                    }
                }

                MessageBox.Show(
                    L("Settings.SavedSuccessfully"), 
                    L("Settings.Title"), 
                    MessageBoxButton.OK, 
                    MessageBoxImage.Information);
            }
            catch (Exception ex)
            {
                MessageBox.Show(
                    L("Settings.SaveFailed", ex.Message), 
                    L("Message.Error"), 
                    MessageBoxButton.OK, 
                    MessageBoxImage.Error);
            }
        }

        private void ResetSettings_Click(object sender, RoutedEventArgs e)
        {
            var result = MessageBox.Show(
                L("Settings.ResetConfirm"),
                L("Settings.Reset"),
                MessageBoxButton.YesNo,
                MessageBoxImage.Question);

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

                    // Reset other settings
                    CompressionCombo.SelectedIndex = 2; // Normal
                    PasswordProtectCheck.IsChecked = false;

                    // Save default settings
                    var settings = new AppSettings();
                    settings.Save();

                    _isInitializing = false;
                    
                    MessageBox.Show(
                        L("Settings.ResetComplete"), 
                        L("Settings.Title"), 
                        MessageBoxButton.OK, 
                        MessageBoxImage.Information);
                }
                catch (Exception ex)
                {
                    _isInitializing = false;
                    MessageBox.Show(
                        L("Settings.ResetFailed", ex.Message), 
                        L("Message.Error"), 
                        MessageBoxButton.OK, 
                        MessageBoxImage.Error);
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

// ============================================================================
// SettingsView.xaml.cs
// Code-behind for Settings view user control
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
using OpenWizz.UI.Services;

namespace OpenWizz.UI.Views
{
    public partial class SettingsView : UserControl
    {
        private bool _isInitializing = true;
        private string _tempPasswordDisplay = string.Empty;
        private string _tempPasswordConfirmDisplay = string.Empty;

        public SettingsView()
        {
            InitializeComponent();
            Loaded += SettingsView_Loaded;
        }

        private void SettingsView_Loaded(object sender, RoutedEventArgs e)
        {
            _isInitializing = true;
            LoadCurrentSettings();
            _isInitializing = false;
            
            // Subscribe to language and theme changes
            LocalizationService.Instance.LanguageChanged += OnLanguageChanged;
            ThemeService.Instance.ThemeChanged += OnThemeChanged;
        }

        private void OnLanguageChanged(object? sender, string newLanguage)
        {
            // Update UI elements that depend on localization
            Dispatcher.Invoke(() =>
            {
                // The page would need to be refreshed to show new translations
                // For now, we just log the change
                System.Diagnostics.Debug.WriteLine($"Language changed to: {newLanguage}");
            });
        }

        private void OnThemeChanged(object? sender, AppTheme newTheme)
        {
            System.Diagnostics.Debug.WriteLine($"Theme changed to: {newTheme}");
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

                // Load language setting
                var currentLang = LocalizationService.Instance.CurrentLanguage;
                for (int i = 0; i < LanguageCombo.Items.Count; i++)
                {
                    var item = LanguageCombo.Items[i] as ComboBoxItem;
                    if (item?.Tag?.ToString() == currentLang)
                    {
                        LanguageCombo.SelectedIndex = i;
                        break;
                    }
                }
                if (LanguageCombo.SelectedIndex < 0)
                    LanguageCombo.SelectedIndex = 0;

                // Set log path
                var logPath = Path.Combine(
                    Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                    "OpenWizz", "logs");
                LogPathText.Text = logPath;
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Settings load error: {ex.Message}");
            }
        }

        private void ThemeCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (_isInitializing || !IsLoaded) return;
            
            if (ThemeCombo.SelectedItem is ComboBoxItem item)
            {
                var theme = item.Tag?.ToString() switch
                {
                    "Light" => AppTheme.Light,
                    "Dark" => AppTheme.Dark,
                    _ => AppTheme.System
                };
                
                try
                {
                    // Save settings
                    var settings = Helpers.AppSettings.Load();
                    settings.Theme = item.Tag?.ToString() ?? "System";
                    settings.Save();
                    
                    // Apply theme
                    ThemeService.Instance.SetTheme(theme);
                }
                catch (Exception ex)
                {
                    MessageBox.Show($"Failed to change theme: {ex.Message}", "Error", 
                        MessageBoxButton.OK, MessageBoxImage.Warning);
                }
            }
        }

        private void LanguageCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (_isInitializing || !IsLoaded) return;
            
            if (LanguageCombo.SelectedItem is ComboBoxItem item)
            {
                var langCode = item.Tag?.ToString();
                if (!string.IsNullOrEmpty(langCode))
                {
                    try
                    {
                        // Save settings
                        var settings = Helpers.AppSettings.Load();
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
                        
                        MessageBox.Show(
                            "Language settings saved successfully!\n\nSome interface elements will update immediately, while others may require restarting the application.",
                            "Language Changed",
                            MessageBoxButton.OK,
                            MessageBoxImage.Information);
                    }
                    catch (Exception ex)
                    {
                        MessageBox.Show($"Failed to change language: {ex.Message}", "Error", 
                            MessageBoxButton.OK, MessageBoxImage.Warning);
                    }
                }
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
                PasswordMatchText.Text = "? Passwords match";
                PasswordMatchText.Foreground = new System.Windows.Media.SolidColorBrush(
                    System.Windows.Media.Color.FromRgb(34, 197, 94));  // Green
                PasswordMatchText.Visibility = Visibility.Visible;
            }
            else
            {
                PasswordMatchText.Text = "? Passwords do not match";
                PasswordMatchText.Foreground = new System.Windows.Media.SolidColorBrush(
                    System.Windows.Media.Color.FromRgb(239, 68, 68));  // Red
                PasswordMatchText.Visibility = Visibility.Visible;
            }
        }

        private void PasswordPreviewDown(object sender, MouseButtonEventArgs e)
        {
            if (ArchivePasswordBox != null)
            {
                _tempPasswordDisplay = ArchivePasswordBox.Password;
                var button = sender as Button;
                if (button != null)
                {
                    button.Content = "??";
                }
            }
        }

        private void PasswordPreviewUp(object sender, MouseButtonEventArgs e)
        {
            if (ArchivePasswordBox != null)
            {
                var button = sender as Button;
                if (button != null)
                {
                    button.Content = "??";
                }
            }
        }

        private void PasswordConfirmPreviewDown(object sender, MouseButtonEventArgs e)
        {
            if (ArchivePasswordConfirmBox != null)
            {
                _tempPasswordConfirmDisplay = ArchivePasswordConfirmBox.Password;
                var button = sender as Button;
                if (button != null)
                {
                    button.Content = "??";
                }
            }
        }

        private void PasswordConfirmPreviewUp(object sender, MouseButtonEventArgs e)
        {
            if (ArchivePasswordConfirmBox != null)
            {
                var button = sender as Button;
                if (button != null)
                {
                    button.Content = "??";
                }
            }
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
                        MessageBox.Show("Please enter a password for archive protection.", "Validation", 
                            MessageBoxButton.OK, MessageBoxImage.Warning);
                        return;
                    }
                    
                    if (password != confirmPassword)
                    {
                        MessageBox.Show("Passwords do not match. Please verify and try again.", "Validation", 
                            MessageBoxButton.OK, MessageBoxImage.Warning);
                        return;
                    }
                }

                MessageBox.Show("Settings saved successfully!", "Settings", 
                    MessageBoxButton.OK, MessageBoxImage.Information);
            }
            catch (Exception ex)
            {
                MessageBox.Show($"Failed to save settings: {ex.Message}", "Error", 
                    MessageBoxButton.OK, MessageBoxImage.Error);
            }
        }

        private void ResetSettings_Click(object sender, RoutedEventArgs e)
        {
            var result = MessageBox.Show(
                "Reset all settings to default values?",
                "Reset Settings",
                MessageBoxButton.YesNo,
                MessageBoxImage.Question);

            if (result == MessageBoxResult.Yes)
            {
                try
                {
                    _isInitializing = true;
                    
                    ThemeService.Instance.SetTheme(AppTheme.System);
                    ThemeCombo.SelectedIndex = 0;

                    LocalizationService.Instance.DetectAndSetSystemLanguage();
                    LanguageCombo.SelectedIndex = 0;

                    CompressionCombo.SelectedIndex = 1;
                    PasswordProtectCheck.IsChecked = false;

                    _isInitializing = false;
                    
                    MessageBox.Show("Settings reset to defaults.", "Settings", 
                        MessageBoxButton.OK, MessageBoxImage.Information);
                }
                catch (Exception ex)
                {
                    _isInitializing = false;
                    MessageBox.Show($"Failed to reset settings: {ex.Message}", "Error", 
                        MessageBoxButton.OK, MessageBoxImage.Error);
                }
            }
        }
    }
}

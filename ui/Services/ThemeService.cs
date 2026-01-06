// ============================================================================
// ThemeService.cs
// Provides theme management services with system theme detection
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
using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Media;
using Microsoft.Win32;

namespace OpenWizz.UI.Services
{
    /// <summary>
    /// Provides theme management services with system theme detection.
    /// Supports Light, Dark, and System (auto-detect) themes.
    /// </summary>
    public class ThemeService : IThemeService
    {
        private static ThemeService? _instance;
        private static readonly object _lock = new();

        private AppTheme _currentTheme = AppTheme.System;
        private bool _isSystemDark;

        /// <summary>
        /// Gets the singleton instance of the theme service
        /// </summary>
        public static ThemeService Instance
        {
            get
            {
                if (_instance == null)
                {
                    lock (_lock)
                    {
                        _instance ??= new ThemeService();
                    }
                }
                return _instance;
            }
        }

        /// <summary>
        /// Event raised when theme changes
        /// </summary>
        public event EventHandler<AppTheme>? ThemeChanged;

        /// <summary>
        /// Gets the current theme setting
        /// </summary>
        public AppTheme CurrentTheme => _currentTheme;

        /// <summary>
        /// Gets whether the effective theme is dark
        /// </summary>
        public bool IsDarkMode => _currentTheme == AppTheme.Dark || 
                                  (_currentTheme == AppTheme.System && _isSystemDark);

        private ThemeService()
        {
            // Detect system theme
            _isSystemDark = DetectSystemDarkMode();
            
            // Register for system theme changes
            SystemEvents.UserPreferenceChanged += OnSystemPreferenceChanged;
        }

        /// <summary>
        /// Sets the application theme
        /// </summary>
        /// <param name="theme">Theme to apply</param>
        public void SetTheme(AppTheme theme)
        {
            _currentTheme = theme;
            ApplyTheme(theme);
            ThemeChanged?.Invoke(this, theme);
        }

        /// <summary>
        /// Toggles between light and dark mode
        /// </summary>
        public void ToggleTheme()
        {
            if (_currentTheme == AppTheme.System)
            {
                SetTheme(_isSystemDark ? AppTheme.Light : AppTheme.Dark);
            }
            else
            {
                SetTheme(_currentTheme == AppTheme.Light ? AppTheme.Dark : AppTheme.Light);
            }
        }

        /// <summary>
        /// Detects if Windows is using dark mode
        /// </summary>
        public bool DetectSystemDarkMode()
        {
            try
            {
                using var key = Registry.CurrentUser.OpenSubKey(
                    @"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize");
                
                if (key != null)
                {
                    var value = key.GetValue("AppsUseLightTheme");
                    if (value is int intValue)
                    {
                        return intValue == 0; // 0 = dark mode
                    }
                }
            }
            catch
            {
                // Ignore registry access errors
            }

            return false; // Default to light mode
        }

        private void ApplyTheme(AppTheme theme)
        {
            var isDark = theme == AppTheme.Dark || (theme == AppTheme.System && _isSystemDark);
            
            Application.Current?.Dispatcher.Invoke(() =>
            {
                var app = Application.Current;
                if (app == null) return;

                // Apply new theme colors directly to app resources
                if (isDark)
                {
                    ApplyDarkTheme(app.Resources);
                }
                else
                {
                    ApplyLightTheme(app.Resources);
                }
            });
        }

        private void ApplyDarkTheme(ResourceDictionary resources)
        {
            // Dark theme colors
            var primaryColor = Color.FromRgb(59, 130, 246);  // Blue
            var primaryDarkColor = Color.FromRgb(37, 99, 235);
            var secondaryColor = Color.FromRgb(100, 116, 139);
            var successColor = Color.FromRgb(34, 197, 94);
            var warningColor = Color.FromRgb(251, 191, 36);
            var dangerColor = Color.FromRgb(239, 68, 68);
            var backgroundColor = Color.FromRgb(15, 23, 42);  // Dark slate
            var surfaceColor = Color.FromRgb(30, 41, 59);  // Darker slate
            var borderColor = Color.FromRgb(51, 65, 85);  // Border
            var textPrimaryColor = Color.FromRgb(248, 250, 252);  // Light text
            var textSecondaryColor = Color.FromRgb(148, 163, 184);  // Gray text

            // Update Colors
            resources["PrimaryColor"] = primaryColor;
            resources["PrimaryDarkColor"] = primaryDarkColor;
            resources["SecondaryColor"] = secondaryColor;
            resources["SuccessColor"] = successColor;
            resources["WarningColor"] = warningColor;
            resources["DangerColor"] = dangerColor;
            resources["BackgroundColor"] = backgroundColor;
            resources["SurfaceColor"] = surfaceColor;
            resources["BorderColor"] = borderColor;
            resources["TextPrimaryColor"] = textPrimaryColor;
            resources["TextSecondaryColor"] = textSecondaryColor;

            // Update Brushes (must be frozen for cross-thread access)
            resources["PrimaryBrush"] = CreateFrozenBrush(primaryColor);
            resources["PrimaryDarkBrush"] = CreateFrozenBrush(primaryDarkColor);
            resources["SecondaryBrush"] = CreateFrozenBrush(secondaryColor);
            resources["SuccessBrush"] = CreateFrozenBrush(successColor);
            resources["WarningBrush"] = CreateFrozenBrush(warningColor);
            resources["DangerBrush"] = CreateFrozenBrush(dangerColor);
            resources["BackgroundBrush"] = CreateFrozenBrush(backgroundColor);
            resources["SurfaceBrush"] = CreateFrozenBrush(surfaceColor);
            resources["BorderBrush"] = CreateFrozenBrush(borderColor);
            resources["TextPrimaryBrush"] = CreateFrozenBrush(textPrimaryColor);
            resources["TextSecondaryBrush"] = CreateFrozenBrush(textSecondaryColor);
        }

        private void ApplyLightTheme(ResourceDictionary resources)
        {
            // Light theme colors
            var primaryColor = Color.FromRgb(37, 99, 235);  // Blue
            var primaryDarkColor = Color.FromRgb(29, 78, 216);
            var secondaryColor = Color.FromRgb(100, 116, 139);
            var successColor = Color.FromRgb(16, 185, 129);
            var warningColor = Color.FromRgb(245, 158, 11);
            var dangerColor = Color.FromRgb(239, 68, 68);
            var backgroundColor = Color.FromRgb(248, 250, 252);  // Light gray
            var surfaceColor = Color.FromRgb(255, 255, 255);  // White
            var borderColor = Color.FromRgb(226, 232, 240);  // Light border
            var textPrimaryColor = Color.FromRgb(30, 41, 59);  // Dark text
            var textSecondaryColor = Color.FromRgb(100, 116, 139);  // Gray text

            // Update Colors
            resources["PrimaryColor"] = primaryColor;
            resources["PrimaryDarkColor"] = primaryDarkColor;
            resources["SecondaryColor"] = secondaryColor;
            resources["SuccessColor"] = successColor;
            resources["WarningColor"] = warningColor;
            resources["DangerColor"] = dangerColor;
            resources["BackgroundColor"] = backgroundColor;
            resources["SurfaceColor"] = surfaceColor;
            resources["BorderColor"] = borderColor;
            resources["TextPrimaryColor"] = textPrimaryColor;
            resources["TextSecondaryColor"] = textSecondaryColor;

            // Update Brushes (must be frozen for cross-thread access)
            resources["PrimaryBrush"] = CreateFrozenBrush(primaryColor);
            resources["PrimaryDarkBrush"] = CreateFrozenBrush(primaryDarkColor);
            resources["SecondaryBrush"] = CreateFrozenBrush(secondaryColor);
            resources["SuccessBrush"] = CreateFrozenBrush(successColor);
            resources["WarningBrush"] = CreateFrozenBrush(warningColor);
            resources["DangerBrush"] = CreateFrozenBrush(dangerColor);
            resources["BackgroundBrush"] = CreateFrozenBrush(backgroundColor);
            resources["SurfaceBrush"] = CreateFrozenBrush(surfaceColor);
            resources["BorderBrush"] = CreateFrozenBrush(borderColor);
            resources["TextPrimaryBrush"] = CreateFrozenBrush(textPrimaryColor);
            resources["TextSecondaryBrush"] = CreateFrozenBrush(textSecondaryColor);
        }

        private static SolidColorBrush CreateFrozenBrush(Color color)
        {
            var brush = new SolidColorBrush(color);
            brush.Freeze();
            return brush;
        }

        private void OnSystemPreferenceChanged(object sender, UserPreferenceChangedEventArgs e)
        {
            if (e.Category == UserPreferenceCategory.General)
            {
                var wasSystemDark = _isSystemDark;
                _isSystemDark = DetectSystemDarkMode();
                
                // Only re-apply if using system theme and it changed
                if (_currentTheme == AppTheme.System && wasSystemDark != _isSystemDark)
                {
                    ApplyTheme(_currentTheme);
                    ThemeChanged?.Invoke(this, _currentTheme);
                }
            }
        }

        /// <summary>
        /// Cleanup resources
        /// </summary>
        public void Dispose()
        {
            SystemEvents.UserPreferenceChanged -= OnSystemPreferenceChanged;
        }
    }

    /// <summary>
    /// Interface for theme service
    /// </summary>
    public interface IThemeService
    {
        AppTheme CurrentTheme { get; }
        bool IsDarkMode { get; }
        event EventHandler<AppTheme>? ThemeChanged;
        void SetTheme(AppTheme theme);
        void ToggleTheme();
        bool DetectSystemDarkMode();
    }

    /// <summary>
    /// Available application themes
    /// </summary>
    public enum AppTheme
    {
        /// <summary>
        /// Follow system theme setting
        /// </summary>
        System,
        
        /// <summary>
        /// Light theme
        /// </summary>
        Light,
        
        /// <summary>
        /// Dark theme
        /// </summary>
        Dark
    }
}

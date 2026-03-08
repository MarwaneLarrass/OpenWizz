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
    public sealed class ThemeService : IThemeService, IDisposable
    {
        private static ThemeService? _instance;
        private static readonly Lock _lock = new();

        private AppTheme _currentTheme = AppTheme.System;
        private bool _isSystemDark;
        private bool _disposed;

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
            if (_disposed) return;
            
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
            
            var app = Application.Current;
            if (app?.Dispatcher == null) return;
            
            app.Dispatcher.Invoke(() =>
            {
                if (app.Resources == null) return;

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
            // Dark theme colors - Windows 11 inspired
            var primaryColor = Color.FromRgb(59, 130, 246);       // #3B82F6 Blue
            var primaryDarkColor = Color.FromRgb(37, 99, 235);    // #2563EB
            var primaryLightColor = Color.FromRgb(96, 165, 250);  // #60A5FA Lighter blue for hover
            var secondaryColor = Color.FromRgb(100, 116, 139);    // #64748B Slate
            var secondaryDarkColor = Color.FromRgb(71, 85, 105);  // #475569
            var successColor = Color.FromRgb(34, 197, 94);        // #22C55E Green
            var successDarkColor = Color.FromRgb(22, 163, 74);    // #16A34A
            var successLightColor = Color.FromRgb(34, 84, 61);    // #22543D Dark green bg for icons
            var warningColor = Color.FromRgb(251, 191, 36);       // #FBBF24 Amber
            var warningDarkColor = Color.FromRgb(217, 119, 6);    // #D97706
            var warningLightColor = Color.FromRgb(92, 59, 18);    // #5C3B12 Dark amber bg for icons
            var dangerColor = Color.FromRgb(239, 68, 68);         // #EF4444 Red
            var dangerDarkColor = Color.FromRgb(220, 38, 38);     // #DC2626
            var dangerLightColor = Color.FromRgb(87, 29, 29);     // #571D1D Dark red bg for icons
            var backgroundColor = Color.FromRgb(15, 23, 42);      // #0F172A Dark slate
            var surfaceColor = Color.FromRgb(30, 41, 59);         // #1E293B Darker slate
            var borderColor = Color.FromRgb(51, 65, 85);          // #334155 Border
            var textPrimaryColor = Color.FromRgb(248, 250, 252);  // #F8FAFC Light text
            var textSecondaryColor = Color.FromRgb(148, 163, 184);// #94A3B8 Gray text
            var shadowColor = Colors.Black;                        // Shadow color

            UpdateThemeResources(resources, 
                primaryColor, primaryDarkColor, primaryLightColor,
                secondaryColor, secondaryDarkColor,
                successColor, successDarkColor, successLightColor,
                warningColor, warningDarkColor, warningLightColor,
                dangerColor, dangerDarkColor, dangerLightColor,
                backgroundColor, surfaceColor, borderColor,
                textPrimaryColor, textSecondaryColor, shadowColor);
        }

        private void ApplyLightTheme(ResourceDictionary resources)
        {
            // Light theme colors - Clean and bright
            var primaryColor = Color.FromRgb(37, 99, 235);        // #2563EB Blue
            var primaryDarkColor = Color.FromRgb(29, 78, 216);    // #1D4ED8
            var primaryLightColor = Color.FromRgb(59, 130, 246);  // #3B82F6 Lighter blue for hover
            var secondaryColor = Color.FromRgb(100, 116, 139);    // #64748B Slate
            var secondaryDarkColor = Color.FromRgb(71, 85, 105);  // #475569
            var successColor = Color.FromRgb(16, 185, 129);       // #10B981 Emerald
            var successDarkColor = Color.FromRgb(5, 150, 105);    // #059669
            var successLightColor = Color.FromRgb(209, 250, 229); // #D1FAE5 Light green bg
            var warningColor = Color.FromRgb(245, 158, 11);       // #F59E0B Amber
            var warningDarkColor = Color.FromRgb(217, 119, 6);    // #D97706
            var warningLightColor = Color.FromRgb(254, 243, 199); // #FEF3C7 Light amber bg
            var dangerColor = Color.FromRgb(239, 68, 68);         // #EF4444 Red
            var dangerDarkColor = Color.FromRgb(220, 38, 38);     // #DC2626
            var dangerLightColor = Color.FromRgb(254, 226, 226);  // #FEE2E2 Light red bg
            var backgroundColor = Color.FromRgb(248, 250, 252);   // #F8FAFC Light gray
            var surfaceColor = Color.FromRgb(255, 255, 255);      // #FFFFFF White
            var borderColor = Color.FromRgb(226, 232, 240);       // #E2E8F0 Light border
            var textPrimaryColor = Color.FromRgb(30, 41, 59);     // #1E293B Dark text
            var textSecondaryColor = Color.FromRgb(100, 116, 139);// #64748B Gray text
            var shadowColor = Colors.Black;                        // Shadow color

            UpdateThemeResources(resources, 
                primaryColor, primaryDarkColor, primaryLightColor,
                secondaryColor, secondaryDarkColor,
                successColor, successDarkColor, successLightColor,
                warningColor, warningDarkColor, warningLightColor,
                dangerColor, dangerDarkColor, dangerLightColor,
                backgroundColor, surfaceColor, borderColor,
                textPrimaryColor, textSecondaryColor, shadowColor);
        }

        private static void UpdateThemeResources(ResourceDictionary resources,
            Color primaryColor, Color primaryDarkColor, Color primaryLightColor,
            Color secondaryColor, Color secondaryDarkColor,
            Color successColor, Color successDarkColor, Color successLightColor,
            Color warningColor, Color warningDarkColor, Color warningLightColor,
            Color dangerColor, Color dangerDarkColor, Color dangerLightColor,
            Color backgroundColor, Color surfaceColor, Color borderColor,
            Color textPrimaryColor, Color textSecondaryColor, Color shadowColor)
        {
            // Update Colors
            resources["PrimaryColor"] = primaryColor;
            resources["PrimaryDarkColor"] = primaryDarkColor;
            resources["PrimaryLightColor"] = primaryLightColor;
            resources["SecondaryColor"] = secondaryColor;
            resources["SecondaryDarkColor"] = secondaryDarkColor;
            resources["SuccessColor"] = successColor;
            resources["SuccessDarkColor"] = successDarkColor;
            resources["SuccessLightColor"] = successLightColor;
            resources["WarningColor"] = warningColor;
            resources["WarningDarkColor"] = warningDarkColor;
            resources["WarningLightColor"] = warningLightColor;
            resources["DangerColor"] = dangerColor;
            resources["DangerDarkColor"] = dangerDarkColor;
            resources["DangerLightColor"] = dangerLightColor;
            resources["BackgroundColor"] = backgroundColor;
            resources["SurfaceColor"] = surfaceColor;
            resources["BorderColor"] = borderColor;
            resources["TextPrimaryColor"] = textPrimaryColor;
            resources["TextSecondaryColor"] = textSecondaryColor;
            resources["ShadowColor"] = shadowColor;

            // Update Brushes (must be frozen for cross-thread access)
            resources["PrimaryBrush"] = CreateFrozenBrush(primaryColor);
            resources["PrimaryDarkBrush"] = CreateFrozenBrush(primaryDarkColor);
            resources["PrimaryLightBrush"] = CreateFrozenBrush(primaryLightColor);
            resources["SecondaryBrush"] = CreateFrozenBrush(secondaryColor);
            resources["SecondaryDarkBrush"] = CreateFrozenBrush(secondaryDarkColor);
            resources["SuccessBrush"] = CreateFrozenBrush(successColor);
            resources["SuccessDarkBrush"] = CreateFrozenBrush(successDarkColor);
            resources["SuccessLightBrush"] = CreateFrozenBrush(successLightColor);
            resources["WarningBrush"] = CreateFrozenBrush(warningColor);
            resources["WarningDarkBrush"] = CreateFrozenBrush(warningDarkColor);
            resources["WarningLightBrush"] = CreateFrozenBrush(warningLightColor);
            resources["DangerBrush"] = CreateFrozenBrush(dangerColor);
            resources["DangerDarkBrush"] = CreateFrozenBrush(dangerDarkColor);
            resources["DangerLightBrush"] = CreateFrozenBrush(dangerLightColor);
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
            if (_disposed) return;
            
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
            if (!_disposed)
            {
                SystemEvents.UserPreferenceChanged -= OnSystemPreferenceChanged;
                _disposed = true;
            }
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

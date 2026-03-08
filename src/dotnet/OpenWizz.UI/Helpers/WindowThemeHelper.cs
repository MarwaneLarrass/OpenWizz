// ============================================================================
// WindowThemeHelper.cs
// Helper class for Windows 11 dark mode title bar support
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
using System.Windows.Interop;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.Helpers
{
    /// <summary>
    /// Helper class to enable Windows 11 dark mode for window title bar
    /// </summary>
    public static class WindowThemeHelper
    {
        [DllImport("dwmapi.dll", PreserveSig = true)]
        private static extern int DwmSetWindowAttribute(IntPtr hwnd, int attr, ref int attrValue, int attrSize);

        [DllImport("dwmapi.dll")]
        private static extern int DwmSetWindowAttribute(IntPtr hwnd, DwmWindowAttribute dwAttribute, ref bool pvAttribute, int cbAttribute);
        
        [DllImport("dwmapi.dll")]
        private static extern int DwmSetWindowAttribute(IntPtr hwnd, DwmWindowAttribute dwAttribute, ref uint pvAttribute, int cbAttribute);

        // DWMWA_USE_IMMERSIVE_DARK_MODE = 20 (Windows 11 22000+)
        // DWMWA_USE_IMMERSIVE_DARK_MODE_BEFORE_20H1 = 19 (Windows 10 before 20H1)
        private const int DWMWA_USE_IMMERSIVE_DARK_MODE = 20;
        private const int DWMWA_USE_IMMERSIVE_DARK_MODE_BEFORE_20H1 = 19;

        private enum DwmWindowAttribute : int
        {
            DWMWA_USE_IMMERSIVE_DARK_MODE_BEFORE_20H1 = 19,
            DWMWA_USE_IMMERSIVE_DARK_MODE = 20,
            DWMWA_WINDOW_CORNER_PREFERENCE = 33,
            DWMWA_BORDER_COLOR = 34,
            DWMWA_CAPTION_COLOR = 35,
            DWMWA_TEXT_COLOR = 36,
            DWMWA_VISIBLE_FRAME_BORDER_THICKNESS = 37,
            DWMWA_SYSTEMBACKDROP_TYPE = 38,
            DWMWA_MICA_EFFECT = 1029,
            DWMWA_LAST = 39
        }

        /// <summary>
        /// Applies theme to the window based on the app's current theme setting
        /// </summary>
        /// <param name="window">The WPF window</param>
        public static void ApplyTheme(Window window)
        {
            if (window == null) return;
            
            var themeService = ThemeService.Instance;
            bool useDarkMode = themeService.CurrentTheme == AppTheme.Dark ||
                              (themeService.CurrentTheme == AppTheme.System && IsSystemDarkMode());
            
            ApplyDarkMode(window, useDarkMode);
        }

        /// <summary>
        /// Applies dark mode to the window title bar
        /// Works on Windows 10 build 18985+ and Windows 11
        /// </summary>
        /// <param name="window">The WPF window to apply dark mode to</param>
        /// <param name="useDarkMode">True for dark mode, false for light mode</param>
        /// <returns>True if successful, false otherwise</returns>
        public static bool ApplyDarkMode(Window window, bool useDarkMode = true)
        {
            if (window == null)
                return false;

            try
            {
                // Get window handle
                var helper = new WindowInteropHelper(window);
                IntPtr hwnd = helper.Handle;

                if (hwnd == IntPtr.Zero)
                {
                    // If window is not yet loaded, subscribe to Loaded event
                    window.Loaded += (s, e) => ApplyDarkMode(window, useDarkMode);
                    return false;
                }

                // Check Windows version
                if (!IsWindows10Build18985OrGreater())
                {
                    System.Diagnostics.Debug.WriteLine("Dark mode title bar requires Windows 10 build 18985 or later");
                    return false;
                }

                int attributeValue = useDarkMode ? 1 : 0;
                int result;

                // Try Windows 11 attribute first (build 22000+)
                if (IsWindows11OrGreater())
                {
                    result = DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, ref attributeValue, sizeof(int));
                    
                    if (result == 0)
                    {
                        // Also set caption color for Windows 11
                        if (useDarkMode)
                        {
                            SetCaptionColor(hwnd, 0x001E1E1E); // Dark background color
                        }
                        
                        System.Diagnostics.Debug.WriteLine($"Dark mode {(useDarkMode ? "enabled" : "disabled")} for window title bar (Windows 11)");
                        return true;
                    }
                }

                // Fallback to Windows 10 attribute
                result = DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE_BEFORE_20H1, ref attributeValue, sizeof(int));

                if (result == 0)
                {
                    System.Diagnostics.Debug.WriteLine($"Dark mode {(useDarkMode ? "enabled" : "disabled")} for window title bar (Windows 10)");
                    return true;
                }

                System.Diagnostics.Debug.WriteLine($"Failed to set dark mode. Error code: {result}");
                return false;
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Error applying dark mode: {ex.Message}");
                return false;
            }
        }

        /// <summary>
        /// Sets the caption (title bar) color for Windows 11
        /// </summary>
        /// <param name="hwnd">Window handle</param>
        /// <param name="color">Color in BGR format (0x00BBGGRR)</param>
        private static void SetCaptionColor(IntPtr hwnd, uint color)
        {
            try
            {
                DwmSetWindowAttribute(hwnd, DwmWindowAttribute.DWMWA_CAPTION_COLOR, ref color, sizeof(uint));
            }
            catch
            {
                // Ignore errors - caption color is optional
            }
        }

        /// <summary>
        /// Sets the border color for Windows 11
        /// </summary>
        /// <param name="window">The WPF window</param>
        /// <param name="color">Color in BGR format (0x00BBGGRR)</param>
        public static void SetBorderColor(Window window, uint color)
        {
            if (window == null || !IsWindows11OrGreater()) return;
            
            try
            {
                var helper = new WindowInteropHelper(window);
                IntPtr hwnd = helper.Handle;
                
                if (hwnd != IntPtr.Zero)
                {
                    DwmSetWindowAttribute(hwnd, DwmWindowAttribute.DWMWA_BORDER_COLOR, ref color, sizeof(uint));
                }
            }
            catch
            {
                // Ignore errors
            }
        }

        /// <summary>
        /// Applies dark mode to the window based on system theme
        /// </summary>
        /// <param name="window">The WPF window</param>
        public static void ApplySystemTheme(Window window)
        {
            bool useSystemDarkMode = IsSystemDarkMode();
            ApplyDarkMode(window, useSystemDarkMode);
        }

        /// <summary>
        /// Checks if Windows is using dark mode
        /// </summary>
        /// <returns>True if dark mode is enabled, false otherwise</returns>
        public static bool IsSystemDarkMode()
        {
            try
            {
                using (var key = Microsoft.Win32.Registry.CurrentUser.OpenSubKey(
                    @"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize"))
                {
                    if (key != null)
                    {
                        var value = key.GetValue("AppsUseLightTheme");
                        if (value != null && value is int intValue)
                        {
                            // 0 = dark mode, 1 = light mode
                            return intValue == 0;
                        }
                    }
                }
            }
            catch
            {
                // Ignore errors, default to light mode
            }

            return false;
        }

        /// <summary>
        /// Checks if current Windows version is Windows 10 build 18985 or greater
        /// </summary>
        private static bool IsWindows10Build18985OrGreater()
        {
            try
            {
                var version = Environment.OSVersion.Version;
                // Windows 10 = 10.0.xxxxx
                if (version.Major == 10 && version.Minor == 0)
                {
                    return version.Build >= 18985;
                }
                // Windows 11 and later
                return version.Major >= 10;
            }
            catch
            {
                return false;
            }
        }

        /// <summary>
        /// Checks if current Windows version is Windows 11 or greater
        /// </summary>
        public static bool IsWindows11OrGreater()
        {
            try
            {
                var version = Environment.OSVersion.Version;
                // Windows 11 starts at build 22000
                if (version.Major == 10 && version.Minor == 0)
                {
                    return version.Build >= 22000;
                }
                return version.Major > 10;
            }
            catch
            {
                return false;
            }
        }

        /// <summary>
        /// Sets window corner preference for Windows 11
        /// </summary>
        /// <param name="window">The WPF window</param>
        /// <param name="preference">Corner preference (0=Default, 1=DoNotRound, 2=Round, 3=RoundSmall)</param>
        public static void SetWindowCornerPreference(Window window, int preference)
        {
            if (window == null || !IsWindows11OrGreater())
                return;

            try
            {
                var helper = new WindowInteropHelper(window);
                IntPtr hwnd = helper.Handle;

                if (hwnd != IntPtr.Zero)
                {
                    DwmSetWindowAttribute(hwnd, (int)DwmWindowAttribute.DWMWA_WINDOW_CORNER_PREFERENCE, ref preference, sizeof(int));
                }
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Error setting window corner preference: {ex.Message}");
            }
        }
        
        /// <summary>
        /// Enables Mica effect for Windows 11 (if supported)
        /// </summary>
        /// <param name="window">The WPF window</param>
        /// <param name="enable">True to enable, false to disable</param>
        public static void EnableMicaEffect(Window window, bool enable = true)
        {
            if (window == null || !IsWindows11OrGreater())
                return;

            try
            {
                var helper = new WindowInteropHelper(window);
                IntPtr hwnd = helper.Handle;

                if (hwnd != IntPtr.Zero)
                {
                    int value = enable ? 2 : 0; // 2 = Mica, 0 = None
                    DwmSetWindowAttribute(hwnd, (int)DwmWindowAttribute.DWMWA_SYSTEMBACKDROP_TYPE, ref value, sizeof(int));
                }
            }
            catch
            {
                // Mica might not be supported on all Windows 11 versions
            }
        }
    }
}

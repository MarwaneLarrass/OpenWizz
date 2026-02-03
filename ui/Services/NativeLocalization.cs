/*
    Copyright (C) 2026 Sartome

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;

namespace OpenWizz.UI.Services
{
    /// <summary>
    /// Native localization functions using C++ for maximum performance
    /// </summary>
    internal static partial class NativeLocalization
    {
        private const string DllName = "OpenWizz.dll";

        [LibraryImport(DllName, EntryPoint = "Localization_Initialize", StringMarshalling = StringMarshalling.Utf16)]
        internal static partial int Initialize(string languagesFolder, string languageCode);

        [LibraryImport(DllName, EntryPoint = "Localization_GetString", StringMarshalling = StringMarshalling.Utf16)]
        internal static partial int GetString(string key, [Out] char[] buffer, int bufferSize);

        [LibraryImport(DllName, EntryPoint = "Localization_HasKey", StringMarshalling = StringMarshalling.Utf16)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static partial bool HasKey(string key);

        [LibraryImport(DllName, EntryPoint = "Localization_GetCurrentLanguage", StringMarshalling = StringMarshalling.Utf16)]
        internal static partial int GetCurrentLanguage([Out] char[] buffer, int bufferSize);

        [LibraryImport(DllName, EntryPoint = "Localization_SetLanguage", StringMarshalling = StringMarshalling.Utf16)]
        internal static partial int SetLanguage(string languagesFolder, string languageCode);

        [LibraryImport(DllName, EntryPoint = "Localization_GetKeyCount")]
        internal static partial int GetKeyCount();

        [LibraryImport(DllName, EntryPoint = "Localization_Clear")]
        internal static partial void Clear();
    }

    /// <summary>
    /// High-level wrapper for native localization with fallback to managed implementation
    /// </summary>
    public static class FastLocalization
    {
        private static bool _nativeAvailable = false;
        private static bool _initialized = false;
        private static string _languagesFolder = string.Empty;
        private static readonly char[] _buffer = new char[4096];
        private static readonly object _lock = new();

        /// <summary>
        /// Initialize native localization
        /// </summary>
        /// <param name="languageCode">Two-letter language code</param>
        /// <returns>True if native initialization succeeded</returns>
        public static bool Initialize(string languageCode = "en")
        {
            lock (_lock)
            {
                if (_initialized) return _nativeAvailable;

                try
                {
                    // Find Languages folder
                    _languagesFolder = FindLanguagesFolder();
                    
                    if (string.IsNullOrEmpty(_languagesFolder))
                    {
                        System.Diagnostics.Debug.WriteLine("[FastLoc] Languages folder not found");
                        _nativeAvailable = false;
                        _initialized = true;
                        return false;
                    }

                    // Try native initialization
                    int keyCount = NativeLocalization.Initialize(_languagesFolder, languageCode);
                    _nativeAvailable = keyCount > 0;
                    
                    System.Diagnostics.Debug.WriteLine($"[FastLoc] Native init: {keyCount} keys loaded from {_languagesFolder}");
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"[FastLoc] Native init failed: {ex.Message}");
                    _nativeAvailable = false;
                }

                _initialized = true;
                return _nativeAvailable;
            }
        }

        /// <summary>
        /// Get a localized string by key using native code
        /// </summary>
        public static string GetString(string key)
        {
            if (string.IsNullOrEmpty(key)) return string.Empty;

            if (!_nativeAvailable)
            {
                // Fallback to managed LocalizationService
                return LocalizationService.Instance.GetString(key);
            }

            try
            {
                lock (_lock)
                {
                    int len = NativeLocalization.GetString(key, _buffer, _buffer.Length);
                    if (len > 0)
                    {
                        return new string(_buffer, 0, Math.Min(len, _buffer.Length - 1));
                    }
                }
            }
            catch
            {
                // Fallback on error
            }

            return key;
        }

        /// <summary>
        /// Get a formatted localized string
        /// </summary>
        public static string GetString(string key, params object[] args)
        {
            var format = GetString(key);
            try
            {
                return string.Format(format, args);
            }
            catch
            {
                return format;
            }
        }

        /// <summary>
        /// Change the current language
        /// </summary>
        public static bool SetLanguage(string languageCode)
        {
            if (!_nativeAvailable || string.IsNullOrEmpty(_languagesFolder))
            {
                LocalizationService.Instance.SetLanguage(languageCode);
                return true;
            }

            try
            {
                int keyCount = NativeLocalization.SetLanguage(_languagesFolder, languageCode);
                return keyCount > 0;
            }
            catch
            {
                return false;
            }
        }

        /// <summary>
        /// Check if native localization is available
        /// </summary>
        public static bool IsNativeAvailable => _nativeAvailable;

        /// <summary>
        /// Get count of loaded translation keys
        /// </summary>
        public static int KeyCount
        {
            get
            {
                if (!_nativeAvailable) return 0;
                try
                {
                    return NativeLocalization.GetKeyCount();
                }
                catch
                {
                    return 0;
                }
            }
        }

        private static string FindLanguagesFolder()
        {
            // Try multiple locations
            var candidates = new[]
            {
                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "Languages"),
                Path.Combine(Path.GetDirectoryName(typeof(FastLocalization).Assembly.Location) ?? "", "Languages"),
                Path.Combine(Environment.CurrentDirectory, "Languages")
            };

            foreach (var path in candidates)
            {
                if (Directory.Exists(path) && File.Exists(Path.Combine(path, "en.json")))
                {
                    return path;
                }
            }

            return string.Empty;
        }
    }
}

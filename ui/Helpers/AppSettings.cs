// ============================================================================
// AppSettings.cs
// Application settings with JSON persistence using Source Generators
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
using System.Text.Json;
using System.Text.Json.Serialization;

namespace OpenWizz.UI.Helpers;

/// <summary>
/// Application settings with JSON persistence
/// </summary>
public class AppSettings
{
        /// <summary>
        /// Selected language code (auto, en, fr, es, de)
        /// </summary>
        public string Language { get; set; } = "auto";
        
        /// <summary>
        /// Selected theme (System, Light, Dark)
        /// </summary>
        public string Theme { get; set; } = "System";
        
        /// <summary>
        /// Whether to show system profiles in the profiles list
        /// </summary>
        public bool ShowSystemProfiles { get; set; } = false;
        
        /// <summary>
        /// Compression level for export archives (None, Fast, Normal, Maximum)
        /// </summary>
        public string CompressionLevel { get; set; } = "Normal";
        
        /// <summary>
        /// Whether to create an archive file (.wizz) during export
        /// </summary>
        public bool CreateArchive { get; set; } = true;

        /// <summary>
        /// Whether to enable UI animations (fade-in, transitions, etc.)
        /// </summary>
        public bool EnableAnimations { get; set; } = true;

        /// <summary>
        /// WiFi Export: Include WiFi profiles in export
        /// </summary>
        public bool IncludeWifiProfiles { get; set; } = true;

        /// <summary>
        /// WiFi Export: Include passwords in clear text
        /// </summary>
        public bool WifiIncludeClearPasswords { get; set; } = false;

        // =====================================================================
        // Advanced Export Options (maps to C++ ExportOptions)
        // =====================================================================

        /// <summary>
        /// Export: Include AppData\Local folder
        /// </summary>
        public bool IncludeAppDataLocal { get; set; } = true;

        /// <summary>
        /// Export: Include AppData\LocalLow folder
        /// </summary>
        public bool IncludeAppDataLocalLow { get; set; } = true;

        /// <summary>
        /// Export: Include OneDrive folder
        /// </summary>
        public bool IncludeOneDrive { get; set; } = true;

        /// <summary>
        /// Export: Include hidden folders
        /// </summary>
        public bool IncludeHiddenFolders { get; set; } = true;

        /// <summary>
        /// Export: Use smart filter to exclude temp/cache files
        /// </summary>
        public bool UseSmartFilter { get; set; } = false;

        /// <summary>
        /// Export: Include system essentials (drivers, product keys)
        /// </summary>
        public bool IncludeSystemEssentials { get; set; } = false;

        /// <summary>
        /// Export: Include Windows/Office product keys
        /// </summary>
        public bool IncludeProductKeys { get; set; } = true;

        /// <summary>
        /// Export: Include installed drivers
        /// </summary>
        public bool IncludeDrivers { get; set; } = false;

        /// <summary>
        /// Export: Include mapped network drives (drive letters and UNC paths)
        /// </summary>
        public bool IncludeNetworkDrives { get; set; } = true;

        /// <summary>
        /// Export: Full copy mode (no exclusions, 1:1 copy)
        /// </summary>
        public bool FullCopyMode { get; set; } = false;

        // =====================================================================
        // Advanced Import Options (maps to C++ ImportOptions)
        // =====================================================================

        /// <summary>
        /// Import: Auto-repair AppX/Store apps after restore
        /// </summary>
        public bool RepairAppX { get; set; } = true;

        // =====================================================================
        // VSS Configuration (maps to C++ OwVssConfig)
        // =====================================================================

        /// <summary>
        /// VSS: Require VSS for export (safe locked-file access)
        /// </summary>
        public bool VssEnabled { get; set; } = true;

        // =====================================================================
        // Copy Configuration (maps to C++ OwCopyConfig)
        // =====================================================================

        /// <summary>
        /// Copy: Preserve ACLs/permissions when copying files
        /// </summary>
        public bool PreserveAcl { get; set; } = true;

        // =====================================================================
        // Security Configuration
        // =====================================================================

        /// <summary>
        /// PBKDF2-SHA256 hash of the application password (base64).
        /// Never stores the plain-text password.
        /// </summary>
        public string? PasswordHash { get; set; }

        /// <summary>
        /// Whether the user has completed initial security setup.
        /// </summary>
        public bool SecurityInitialized { get; set; } = false;

        /// <summary>
        /// Whether Windows Hello biometric auth is enabled as an
        /// alternative to the password.
        /// </summary>
        public bool WindowsHelloEnabled { get; set; } = false;

        /// <summary>
        /// Last window width
        /// </summary>
        public double WindowWidth { get; set; } = 1200;
        
        /// <summary>
        /// Last window height
        /// </summary>
        public double WindowHeight { get; set; } = 800;
        
        /// <summary>
        /// Window maximized state
        /// </summary>
        public bool WindowMaximized { get; set; } = false;

        /// <summary>
        /// Whether the user has been notified about missing optional dependencies
        /// </summary>
        public bool DependencyNotificationShown { get; set; } = false;

        /// <summary>
        /// Path to settings file
        /// </summary>
        public static string SettingsPath => Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
            "OpenWizz", "settings.json");

        /// <summary>
        /// Cached instance to avoid reloading from disk constantly
        /// </summary>
        private static AppSettings? _cachedInstance;
        private static DateTime _lastLoadTime = DateTime.MinValue;
        private static readonly TimeSpan _cacheExpiry = TimeSpan.FromSeconds(5);

        /// <summary>
        /// JSON serializer options using source-generated context
        /// </summary>
        private static readonly JsonSerializerOptions _jsonOptions = new()
        {
            WriteIndented = true,
            TypeInfoResolver = AppSettingsJsonContext.Default
        };

        /// <summary>
        /// Load settings from JSON file (with caching)
        /// </summary>
        public static AppSettings Load()
        {
            // Return cached if still valid
            if (_cachedInstance != null && DateTime.Now - _lastLoadTime < _cacheExpiry)
            {
                return _cachedInstance;
            }

            try
            {
                System.Diagnostics.Debug.WriteLine($"[AppSettings] Loading from: {SettingsPath}");
                
                if (File.Exists(SettingsPath))
                {
                    var jsonBytes = File.ReadAllBytes(SettingsPath);
                    System.Diagnostics.Debug.WriteLine($"[AppSettings] Read {jsonBytes.Length} bytes");

                    var settings = JsonSerializer.Deserialize(jsonBytes, AppSettingsJsonContext.Default.AppSettings);
                    if (settings != null)
                    {
                        _cachedInstance = settings;
                        _lastLoadTime = DateTime.Now;
                        System.Diagnostics.Debug.WriteLine($"[AppSettings] Loaded - Language: {settings.Language}, Theme: {settings.Theme}");
                        return settings;
                    }
                }
                else
                {
                    System.Diagnostics.Debug.WriteLine($"[AppSettings] File does not exist, creating default");
                }
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[AppSettings] Failed to load: {ex.Message}");
            }
            
            // Create and save default settings
            var defaultSettings = new AppSettings();
            defaultSettings.Save();
            _cachedInstance = defaultSettings;
            _lastLoadTime = DateTime.Now;
            return defaultSettings;
        }

        /// <summary>
        /// Force reload from disk (bypasses cache)
        /// </summary>
        public static AppSettings ForceReload()
        {
            _cachedInstance = null;
            _lastLoadTime = DateTime.MinValue;
            return Load();
        }

        /// <summary>
        /// Save settings to JSON file
        /// </summary>
        public void Save()
        {
            try
            {
                var dir = Path.GetDirectoryName(SettingsPath);
                if (!string.IsNullOrEmpty(dir) && !Directory.Exists(dir))
                {
                    Directory.CreateDirectory(dir);
                    System.Diagnostics.Debug.WriteLine($"[AppSettings] Created directory: {dir}");
                }

                var json = JsonSerializer.Serialize(this, AppSettingsJsonContext.Default.AppSettings);
                File.WriteAllText(SettingsPath, json);
                
                // Update cache
                _cachedInstance = this;
                _lastLoadTime = DateTime.Now;
                
                System.Diagnostics.Debug.WriteLine($"[AppSettings] Saved successfully to {SettingsPath}");
                System.Diagnostics.Debug.WriteLine($"[AppSettings] Saved content: {json}");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[AppSettings] Failed to save: {ex.Message}");
                throw; // Re-throw so caller knows it failed
            }
        }

        /// <summary>
        /// Clear cache to force reload on next Load()
        /// </summary>
        public static void InvalidateCache()
        {
                    _cachedInstance = null;
                    _lastLoadTime = DateTime.MinValue;
                }
            }

            /// <summary>
            /// Source-generated JSON serialization context for AOT/trimming compatibility
            /// </summary>
            [JsonSourceGenerationOptions(
                WriteIndented = true,
                PropertyNamingPolicy = JsonKnownNamingPolicy.CamelCase)]
            [JsonSerializable(typeof(AppSettings))]
            internal partial class AppSettingsJsonContext : JsonSerializerContext
            {
            }

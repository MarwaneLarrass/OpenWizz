// ============================================================================
// AppSettings.cs
// Application settings with JSON persistence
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
using System.Diagnostics.CodeAnalysis;
using System.IO;
using System.Text.Json;

namespace OpenWizz.UI.Helpers
{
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
        /// Path to settings file
        /// </summary>
        private static string SettingsPath => Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
            "OpenWizz", "settings.json");

        /// <summary>
        /// Load settings from JSON file
        /// </summary>
        [UnconditionalSuppressMessage("Trimming", "IL2026:Members annotated with 'RequiresUnreferencedCodeAttribute' require dynamic access otherwise can break functionality when trimming application code", Justification = "AppSettings is a simple POCO with all properties preserved")]
        public static AppSettings Load()
        {
            try
            {
                if (File.Exists(SettingsPath))
                {
                    var json = File.ReadAllText(SettingsPath);
                    var settings = JsonSerializer.Deserialize<AppSettings>(json);
                    return settings ?? new AppSettings();
                }
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Failed to load settings: {ex.Message}");
            }
            return new AppSettings();
        }

        /// <summary>
        /// Save settings to JSON file
        /// </summary>
        [UnconditionalSuppressMessage("Trimming", "IL2026:Members annotated with 'RequiresUnreferencedCodeAttribute' require dynamic access otherwise can break functionality when trimming application code", Justification = "AppSettings is a simple POCO with all properties preserved")]
        public void Save()
        {
            try
            {
                var dir = Path.GetDirectoryName(SettingsPath);
                if (!string.IsNullOrEmpty(dir) && !Directory.Exists(dir))
                {
                    Directory.CreateDirectory(dir);
                }

                var options = new JsonSerializerOptions 
                { 
                    WriteIndented = true 
                };
                var json = JsonSerializer.Serialize(this, options);
                File.WriteAllText(SettingsPath, json);
                
                System.Diagnostics.Debug.WriteLine($"Settings saved successfully to {SettingsPath}");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Failed to save settings: {ex.Message}");
            }
        }
    }
}

// ============================================================================
// LocalizationService.cs
// Professional localization service with robust initialization and system language detection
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
using System.Collections.Frozen;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics.CodeAnalysis;
using System.Globalization;
using System.IO;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Threading;
using System.Windows;

namespace OpenWizz.UI.Services
{
    /// <summary>
    /// [OBSOLETE] Professional localization service for WPF applications.
    /// 
    /// ⚠️ This service is DEPRECATED and will be removed in a future version.
    /// Please migrate to the new .resx-based system:
    /// - Use OpenWizz.UI.Resources.LocalizationManager instead
    /// - Replace {loc:LocalizedString Key=X} with {res:Localized Module.Key}
    /// - See ui\Resources\README_RESX.md for migration guide
    /// 
    /// Old Features (kept for backward compatibility):
    /// - Synchronous initialization before any UI
    /// - System language detection via Windows APIs
    /// - JSON-based translation files
    /// - Dynamic language switching with INotifyPropertyChanged
    /// - Thread-safe singleton pattern
    /// - FrozenDictionary for optimized read performance
    /// </summary>
    [Obsolete("This JSON-based localization service is deprecated. Migrate to OpenWizz.UI.Resources.LocalizationManager and .resx files. See ui\\Resources\\README_RESX.md for migration guide.", false)]
    public sealed class LocalizationService : ILocalizationService, INotifyPropertyChanged
    {
        #region Singleton
        
        private static readonly Lazy<LocalizationService> _lazyInstance = new(
            () => new LocalizationService(), 
            LazyThreadSafetyMode.ExecutionAndPublication);

        /// <summary>
        /// Gets the singleton instance of the localization service.
        /// Thread-safe and guaranteed to be initialized before use.
        /// </summary>
        public static LocalizationService Instance => _lazyInstance.Value;
        
        #endregion

        #region Fields
        
        private readonly Dictionary<string, FrozenDictionary<string, string>> _allTranslations = [];
        private FrozenDictionary<string, string> _currentTranslations = FrozenDictionary<string, string>.Empty;
        private FrozenDictionary<string, string> _fallbackTranslations = FrozenDictionary<string, string>.Empty;
        private string _currentLanguage = "en";
        private readonly string _languagesFolder;
        private readonly bool _isInitialized;
        
        #endregion

        #region Properties
        
        /// <summary>
        /// Gets whether the service has been successfully initialized with translations.
        /// </summary>
        public bool IsInitialized => _isInitialized;

        /// <summary>
        /// Gets the current language code (e.g., "en", "fr", "de", "es").
        /// </summary>
        public string CurrentLanguage => _currentLanguage;

        /// <summary>
        /// Gets the list of available languages.
        /// </summary>
        public IReadOnlyList<LanguageInfo> AvailableLanguages { get; } = new List<LanguageInfo>
        {
            new("en", "English", "English"),
            new("fr", "Français", "French"),
            new("es", "Español", "Spanish"),
            new("de", "Deutsch", "German")
        }.AsReadOnly();

        #endregion

        #region Events
        
        /// <summary>
        /// Raised when the language changes. Subscribe to update UI elements.
        /// </summary>
        public event EventHandler<string>? LanguageChanged;

        /// <summary>
        /// Raised when any property changes. Used for data binding.
        /// </summary>
        public event PropertyChangedEventHandler? PropertyChanged;
        
        #endregion

        #region Constructor
        
        private LocalizationService()
        {
            // Determine the languages folder path - try multiple locations
            var candidates = new[]
            {
                // Primary: Executable directory
                Path.Combine(AppContext.BaseDirectory, "Languages"),
                // Fallback 1: AppDomain base
                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "Languages"),
                // Fallback 2: Assembly location
                Path.Combine(Path.GetDirectoryName(System.Reflection.Assembly.GetExecutingAssembly().Location) ?? "", "Languages"),
                // Fallback 3: Entry assembly location
                Path.Combine(Path.GetDirectoryName(System.Reflection.Assembly.GetEntryAssembly()?.Location ?? "") ?? "", "Languages")
            };

            _languagesFolder = string.Empty;
            foreach (var candidate in candidates)
            {
                Debug($"Checking languages folder: {candidate}");
                if (Directory.Exists(candidate))
                {
                    _languagesFolder = candidate;
                    Debug($"Found languages folder: {candidate}");
                    break;
                }
            }

            if (string.IsNullOrEmpty(_languagesFolder))
            {
                Debug("No Languages folder found in any location");
                _languagesFolder = candidates[0]; // Use primary as default
            }
            
            Debug($"Using languages folder: {_languagesFolder}");
            
            // Load all translation files synchronously
            LoadAllTranslations();
            
            // Initialize with fallback (English) translations
            if (_allTranslations.TryGetValue("en", out var english))
            {
                _currentTranslations = english;
                _fallbackTranslations = english;
                _isInitialized = true;
                Debug($"Initialized with English ({english.Count} keys)");
            }
            else
            {
                // Use built-in defaults if no files found
                LoadBuiltInDefaults();
                _currentTranslations = _fallbackTranslations = _allTranslations["en"];
                _isInitialized = true;
                Debug("WARNING: Using built-in default translations - JSON files not loaded!");
            }
        }
        
        #endregion

        #region Public Methods
        
        /// <summary>
        /// Detects the system's preferred language and sets it as current.
        /// Uses Windows UI culture settings.
        /// </summary>
        /// <returns>The detected language code.</returns>
        public string DetectSystemLanguage()
        {
            try
            {
                // Get the Windows display language (most accurate for UI)
                var cultures = new[]
                {
                    CultureInfo.CurrentUICulture,      // Current thread UI culture (best for apps)
                    CultureInfo.CurrentCulture,        // Current thread culture
                    CultureInfo.InstalledUICulture,    // Windows installation language
                };

                Debug($"=== Detecting System Language ===");
                Debug($"CurrentUICulture: {CultureInfo.CurrentUICulture.Name} ({CultureInfo.CurrentUICulture.TwoLetterISOLanguageName})");
                Debug($"CurrentCulture: {CultureInfo.CurrentCulture.Name} ({CultureInfo.CurrentCulture.TwoLetterISOLanguageName})");
                Debug($"InstalledUICulture: {CultureInfo.InstalledUICulture.Name} ({CultureInfo.InstalledUICulture.TwoLetterISOLanguageName})");
                Debug($"Available translations: {string.Join(", ", _allTranslations.Keys)}");

                foreach (var culture in cultures)
                {
                    if (culture == null) continue;

                    // Get two-letter code (e.g., "fr" from "fr-FR")
                    var langCode = culture.TwoLetterISOLanguageName.ToLowerInvariant();
                    Debug($"Checking: {culture.Name} -> '{langCode}'");
                    
                    if (_allTranslations.ContainsKey(langCode))
                    {
                        Debug($"? System language detected: {langCode}");
                        return langCode;
                    }
                    
                    // Also try parent culture for variants like "en-US" -> "en"
                    if (!culture.IsNeutralCulture && culture.Parent != null && !culture.Parent.Equals(CultureInfo.InvariantCulture))
                    {
                        var parentCode = culture.Parent.TwoLetterISOLanguageName.ToLowerInvariant();
                        Debug($"Checking parent: {culture.Parent.Name} -> '{parentCode}'");
                        
                        if (_allTranslations.ContainsKey(parentCode))
                        {
                            Debug($"? System language (from parent): {parentCode}");
                            return parentCode;
                        }
                    }
                }
            }
            catch (Exception ex)
            {
                Debug($"Error detecting system language: {ex.Message}");
            }

            Debug("? Defaulting to English (no matching translation found)");
            return "en";
        }

        /// <summary>
        /// Detects system language and applies it.
        /// </summary>
        public void DetectAndSetSystemLanguage()
        {
            var systemLang = DetectSystemLanguage();
            SetLanguage(systemLang);
        }

        /// <summary>
        /// Sets the current application language.
        /// </summary>
        /// <param name="languageCode">Two-letter language code (e.g., "en", "fr").</param>
        public void SetLanguage(string languageCode)
        {
            if (string.IsNullOrWhiteSpace(languageCode))
            {
                Debug("SetLanguage called with empty code, ignoring");
                return;
            }

            languageCode = languageCode.ToLowerInvariant().Trim();
            Debug($"SetLanguage: {languageCode}");

            // Get translations for requested language
            if (!_allTranslations.TryGetValue(languageCode, out var translations))
            {
                Debug($"Language '{languageCode}' not found, falling back to English");
                languageCode = "en";
                _allTranslations.TryGetValue(languageCode, out translations);
            }

            if (translations == null)
            {
                Debug("ERROR: No translations available!");
                return;
            }
            
            _currentLanguage = languageCode;
            _currentTranslations = translations;
            
            // Set fallback to English if current isn't English
            _fallbackTranslations = languageCode != "en" && _allTranslations.TryGetValue("en", out var fallback)
                ? fallback
                : translations;

            Debug($"Language set to: {languageCode} ({translations.Count} keys)");

            // Update thread culture for proper date/number formatting
            try
            {
                var culture = new CultureInfo(languageCode);
                Thread.CurrentThread.CurrentUICulture = culture;
                Thread.CurrentThread.CurrentCulture = culture;
            }
            catch (Exception ex)
            {
                Debug($"Could not set thread culture: {ex.Message}");
            }

            // Always notify - this ensures bindings refresh even on initial load
            NotifyLanguageChanged(languageCode);
        }

        /// <summary>
        /// Gets a localized string by key.
        /// </summary>
        /// <param name="key">The translation key (e.g., "Menu.Profiles").</param>
        /// <returns>The translated string, or the key itself if not found.</returns>
        public string GetString(string key)
        {
            if (string.IsNullOrWhiteSpace(key))
                return string.Empty;

            // Try current language
            if (_currentTranslations != null && _currentTranslations.TryGetValue(key, out var translation))
                return translation;

            // Try fallback (English)
            if (_fallbackTranslations != null && _fallbackTranslations.TryGetValue(key, out var fallback))
                return fallback;

            // Return key as fallback - helps identify missing translations
            Debug($"Missing translation: {key}");
            return key;
        }

        /// <summary>
        /// Gets a localized string with format parameters.
        /// </summary>
        public string GetString(string key, params object[] args)
        {
            var format = GetString(key);
            try
            {
                return string.Format(CultureInfo.CurrentCulture, format, args);
            }
            catch
            {
                return format;
            }
        }

        /// <summary>
        /// Indexer for getting localized strings. Enables binding syntax.
        /// </summary>
        public string this[string key] => GetString(key);

        /// <summary>
        /// Forces a refresh of all localized bindings.
        /// Call this if translations have been updated externally.
        /// </summary>
        public void RefreshAllBindings()
        {
            NotifyLanguageChanged(_currentLanguage);
        }

        /// <summary>
        /// Reloads all translation files from disk.
        /// Useful for debugging or hot-reload scenarios.
        /// </summary>
        public void ReloadTranslations()
        {
            Debug("ReloadTranslations called");
            _allTranslations.Clear();
            LoadAllTranslations();
            
            // Re-apply current language
            SetLanguage(_currentLanguage);
        }

        /// <summary>
        /// Gets diagnostic information about the localization service.
        /// </summary>
        public string GetDiagnostics()
        {
            var sb = new System.Text.StringBuilder();
            sb.AppendLine($"IsInitialized: {_isInitialized}");
            sb.AppendLine($"CurrentLanguage: {_currentLanguage}");
            sb.AppendLine($"LanguagesFolder: {_languagesFolder}");
            sb.AppendLine($"FolderExists: {Directory.Exists(_languagesFolder)}");
            sb.AppendLine($"LoadedLanguages: {string.Join(", ", _allTranslations.Keys)}");
            sb.AppendLine($"CurrentTranslationCount: {_currentTranslations?.Count ?? 0}");
            sb.AppendLine($"FallbackTranslationCount: {_fallbackTranslations?.Count ?? 0}");
            
            // Test a few critical keys
            var testKeys = new[] { "App.Name", "Import.Header", "ProfileStatus.Open", "Time.Today" };
            sb.AppendLine("Key Tests:");
            foreach (var key in testKeys)
            {
                var value = GetString(key);
                var status = value == key ? "MISSING" : "OK";
                sb.AppendLine($"  [{status}] {key} = '{value}'");
            }
            
            return sb.ToString();
        }
        
        #endregion

        #region Private Methods
        
        private void LoadAllTranslations()
        {
            if (!Directory.Exists(_languagesFolder))
            {
                Debug($"Languages folder not found: {_languagesFolder}");
                
                // Try alternate location (for development scenarios)
                var altFolder = Path.Combine(
                    Path.GetDirectoryName(System.Reflection.Assembly.GetExecutingAssembly().Location) ?? "",
                    "Languages");
                
                if (Directory.Exists(altFolder))
                {
                    Debug($"Using alternate folder: {altFolder}");
                    LoadFromFolder(altFolder);
                }
                else
                {
                    Debug("No Languages folder found, using built-in defaults");
                    LoadBuiltInDefaults();
                }
                return;
            }

            LoadFromFolder(_languagesFolder);
        }

        [UnconditionalSuppressMessage("Trimming", "IL2026", Justification = "Dictionary<string, string> is preserved")]
        private void LoadFromFolder(string folder)
        {
            Debug($"LoadFromFolder: {folder}");
            
            if (!Directory.Exists(folder))
            {
                Debug($"Folder does not exist: {folder}");
                return;
            }
            
            var languageCodes = new[] { "en", "fr", "es", "de" };

            foreach (var langCode in languageCodes)
            {
                var filePath = Path.Combine(folder, $"{langCode}.json");
                
                if (!File.Exists(filePath))
                {
                    Debug($"Language file not found: {filePath}");
                    continue;
                }

                try
                {
                    Debug($"Loading language file: {filePath}");
                    var json = File.ReadAllText(filePath, System.Text.Encoding.UTF8);
                    
                    if (string.IsNullOrWhiteSpace(json))
                    {
                        Debug($"Empty JSON file: {filePath}");
                        continue;
                    }
                    
                    // Use source-generated serializer for AOT compatibility
                    var dict = JsonSerializer.Deserialize(json, LocalizationJsonContext.Default.DictionaryStringString);
                    
                    if (dict != null && dict.Count > 0)
                    {
                        _allTranslations[langCode] = dict.ToFrozenDictionary();
                        Debug($"Successfully loaded {langCode}: {dict.Count} keys");
                        
                        // Verify a few key translations loaded correctly
                        if (dict.TryGetValue("App.Title", out var title))
                        {
                            Debug($"  - App.Title = '{title}'");
                        }
                        if (dict.TryGetValue("Import.Header", out var importHeader))
                        {
                            Debug($"  - Import.Header = '{importHeader}'");
                        }
                    }
                    else
                    {
                        Debug($"Failed to deserialize or empty dictionary: {filePath}");
                    }
                }
                catch (Exception ex)
                {
                    Debug($"Error loading {langCode}.json: {ex.Message}");
                    Debug($"  Stack: {ex.StackTrace}");
                }
            }

            Debug($"Total languages loaded: {_allTranslations.Count}");
            
            if (_allTranslations.Count == 0)
            {
                Debug("No translation files loaded, using defaults");
                LoadBuiltInDefaults();
            }
        }

        private void LoadBuiltInDefaults()
        {
            Debug("Loading built-in default translations...");
            
            var defaults = new Dictionary<string, string>
            {
                // App
                ["App.Title"] = "OpenWizz",
                ["App.TitleFull"] = "OpenWizz - Profile Migration Tool",
                ["App.Name"] = "OpenWizz",
                ["App.Subtitle"] = "Profile Migration Tool - Alpha 0.3",
                
                // Common
                ["Common.Loading"] = "Loading...",
                ["Common.Ready"] = "Ready",
                ["Common.Error"] = "Error",
                ["Common.Success"] = "Success",
                ["Common.Warning"] = "Warning",
                ["Common.OK"] = "OK",
                ["Common.Cancel"] = "Cancel",
                ["Common.Yes"] = "Yes",
                ["Common.No"] = "No",
                ["Common.Stop"] = "Stop",
                
                // Menu
                ["Menu.Profiles"] = "Profiles",
                ["Menu.Export"] = "Export",
                ["Menu.Import"] = "Import",
                ["Menu.Queue"] = "Queue",
                ["Menu.Advanced"] = "Advanced",
                ["Menu.Settings"] = "Settings",
                
                // Header
                ["Header.Refresh"] = "Refresh",
                ["Header.Settings"] = "Settings",
                ["Header.RefreshTooltip"] = "Refresh profile list (F5)",
                ["Header.SettingsTooltip"] = "Open settings (Ctrl+S)",
                
                // Profiles
                ["Profiles.Title"] = "User Profiles",
                ["Profiles.TotalProfiles"] = "Total Profiles",
                ["Profiles.Active"] = "Active",
                ["Profiles.Domain"] = "Domain",
                ["Profiles.TotalSize"] = "Total Size",
                ["Profiles.Search"] = "Search profiles...",
                ["Profiles.Filter.All"] = "All Profiles",
                ["Profiles.Filter.Active"] = "Active Only",
                ["Profiles.Filter.Inactive"] = "Inactive Only",
                ["Profiles.Filter.Domain"] = "Domain Only",
                ["Profiles.Filter.Local"] = "Local Only",
                ["Profiles.Filter.Disabled"] = "Disabled Only",
                ["Profiles.Column.Username"] = "Username",
                ["Profiles.Column.Status"] = "Status",
                ["Profiles.Column.Type"] = "Type",
                ["Profiles.Column.Size"] = "Size",
                ["Profiles.Column.Path"] = "Path",
                ["Profiles.Column.LastLogin"] = "Last Login",
                ["Profiles.NoSelection"] = "Select a profile for quick actions",
                ["Profiles.AddToExportQueue"] = "Add to Export Queue",
                ["Profiles.AddToExportQueueTooltip"] = "Add selected profile to the export queue",
                ["Profiles.ConfigureImport"] = "Configure Import",
                ["Profiles.ConfigureImportTooltip"] = "Open import configuration",
                ["Profiles.DeleteProfile"] = "Delete Profile",
                ["Profiles.DeleteProfileTooltip"] = "Permanently delete the selected user profile (requires 2 confirmations)",
                ["Profiles.DeleteProfileFinal"] = "Final Confirmation",
                ["Profiles.DeleteConfirm1"] = "Are you sure you want to delete the profile for '{0}'?\n\nThis will permanently remove:\n- All user data ({1})\n- User registry settings\n- Application data\n\nThis action CANNOT be undone!",
                ["Profiles.DeleteConfirm2"] = "FINAL WARNING: You are about to permanently delete '{0}'.\n\nAll data will be lost forever.\n\nAre you absolutely certain you want to proceed?",
                ["Profiles.DeleteMultipleConfirm1"] = "Are you sure you want to delete {0} profiles?\n\nTotal size: {1}\nProfiles: {2}\n\nThis will permanently remove all user data, registry settings, and application data.\n\nThis action CANNOT be undone!",
                ["Profiles.DeleteMultipleConfirm2"] = "FINAL WARNING: You are about to permanently delete {0} profiles.\n\nAll data will be lost forever.\n\nAre you absolutely certain you want to proceed?",
                ["Profiles.Deleting"] = "Deleting profile '{0}'...",
                ["Profiles.DeleteSuccess"] = "Profile '{0}' deleted successfully.",
                ["Profiles.DeleteFailed"] = "Failed to delete profile '{0}': {1}",
                ["Profiles.DeleteMultipleSuccess"] = "{0} profile(s) deleted successfully.",
                ["Profiles.DeleteMultiplePartial"] = "{0} profile(s) deleted, {1} failed.",
                ["Profiles.DeleteMultipleFailed"] = "Failed to delete {0} profile(s).",
                ["Profiles.Selected"] = "Selected: {0} ({1})",
                ["Profiles.SelectedCount"] = "{0} profiles selected",
                
                // Profile Status - CRITICAL for data display
                ["ProfileStatus.Active"] = "Active",
                ["ProfileStatus.Inactive"] = "Inactive",
                ["ProfileStatus.Domain"] = "Domain",
                ["ProfileStatus.DomainCached"] = "Domain (Cached)",
                ["ProfileStatus.NeverOpened"] = "Not Built",
                ["ProfileStatus.NotBuilt"] = "Not Built",
                ["ProfileStatus.Open"] = "Open",
                ["ProfileStatus.Orphaned"] = "Orphaned",
                ["ProfileStatus.System"] = "System",
                ["ProfileStatus.Disabled"] = "Disabled",
                ["ProfileStatus.Unknown"] = "Unknown",
                
                // Profile Type
                ["ProfileType.Domain"] = "Domain",
                ["ProfileType.Local"] = "Local",
                
                // Time formatting
                ["Time.Never"] = "Never",
                ["Time.Unknown"] = "Unknown",
                ["Time.Today"] = "Today",
                ["Time.Yesterday"] = "Yesterday",
                ["Time.DaysAgo"] = "{0} days ago",
                ["Time.WeeksAgo"] = "{0} weeks ago",
                ["Time.MonthsAgo"] = "{0} months ago",
                
                // Status
                ["Status.Ready"] = "Ready",
                ["Status.Calculating"] = "Calculating...",
                ["Status.Unknown"] = "Unknown",
                
                // Import
                ["Import.Title"] = "Account Transfer / Import Profile",
                ["Import.Header"] = "Account Transfer / Import Profile",
                ["Import.Subtitle"] = "Import profiles from backup archives",
                ["Import.SelectArchive"] = "1. Select Archive",
                ["Import.SupportedFormats"] = "Supported formats: .wizz.zip, .wizz, .zip, .7z",
                ["Import.TargetAccount"] = "2. Target Account",
                ["Import.TargetAccountSubtitle"] = "Choose where to import the profile data",
                ["Import.CreateNewAccount"] = "Create New Account",
                ["Import.UseExistingAccount"] = "Use Existing Account",
                ["Import.NewAccountSettings"] = "Account will be created with these settings:",
                ["Import.MakeAdministrator"] = "Make this account an Administrator",
                ["Import.MergeProfile"] = "Merge with existing profile",
                ["Import.SelectTargetAccount"] = "Select Target Account",
                ["Import.OverwriteExistingFiles"] = "Overwrite Existing Files",
                ["Import.ImportOptions"] = "3. Import Options (Advanced)",
                ["Import.SelectArchiveAndAccount"] = "Select an archive and target account to begin import",
                ["Import.BatchMode"] = "Batch Mode",
                ["Import.BatchImportQueue"] = "Batch Import Queue",
                ["Import.ClearAll"] = "Clear All",
                
                // Export
                ["Export.Documents"] = "Documents",
                ["Export.Desktop"] = "Desktop",
                ["Export.Downloads"] = "Downloads",
                ["Export.Pictures"] = "Pictures",
                ["Export.Videos"] = "Videos",
                ["Export.Music"] = "Music",
                ["Export.AppDataRoaming"] = "AppData (Roaming)",
                
                // Queue
                ["Queue.Title"] = "Operation Queue",
                ["Queue.Empty"] = "No operations in queue",
                ["Queue.EmptyHint"] = "Add profiles from the Profiles tab to start exporting",
                ["Queue.Start"] = "Start Queue",
                ["Queue.ClearCompleted"] = "Clear Completed",
                ["Queue.ClearPending"] = "Clear Pending",
                
                // Advanced
                ["Advanced.Header"] = "Advanced Mode - Command Line Execution",
                ["Advanced.Subtitle"] = "Execute OpenWizz migration commands. Use with caution!",
                ["Advanced.Command"] = "Command",
                ["Advanced.QuickCommands"] = "Quick Commands",
                ["Advanced.Execute"] = "Execute",
                ["Advanced.Clear"] = "Clear",
                ["Advanced.Output"] = "Output",
                ["Advanced.ReadyMessage"] = "Ready. Enter a command above and click Execute.\n\nType 'help' to see available commands.",
                ["Advanced.Warning"] = "Warning:",
                ["Advanced.WarningDescription"] = "Advanced mode executes migration commands directly. Some operations cannot be undone.",
                ["Advanced.AvailableCommands"] = "Available commands:",
                ["Advanced.NoCommandEntered"] = "Please enter a command to execute.",
                ["Advanced.Executing"] = "Executing command...",
                ["Advanced.CommandCompleted"] = "Command completed.",
                

                // Settings
                ["Settings.Title"] = "Settings",
                ["Settings.Appearance"] = "Appearance",
                ["Settings.Theme"] = "Theme",
                ["Settings.Theme.System"] = "System Default",
                ["Settings.Theme.SystemDesc"] = "Follow Windows theme settings",
                ["Settings.Theme.Light"] = "Light",
                ["Settings.Theme.LightDesc"] = "Bright theme for daytime use",
                ["Settings.Theme.Dark"] = "Dark",
                ["Settings.Theme.DarkDesc"] = "Dark theme for low-light conditions",
                ["Settings.Language"] = "Language",
                ["Settings.Language.Auto"] = "Auto-detect",
                ["Settings.Language.AutoDesc"] = "Use system language settings",
                ["Settings.ExportSettings"] = "Export Settings",
                ["Settings.ImportSettings"] = "Import Settings",
                ["Settings.DefaultFolders"] = "Default Folders:",
                ["Settings.RestoreDocuments"] = "Restore Documents",
                ["Settings.RestoreDesktop"] = "Restore Desktop",
                ["Settings.RestoreDownloads"] = "Restore Downloads",
                ["Settings.RestoreAppData"] = "Restore AppData",
                ["Settings.RestoreRegistry"] = "Restore Registry",
                ["Settings.RegistryNtuser"] = "Registry (NTUSER.DAT)",
                ["Settings.RegistryWarning"] = "Warning: Importing registry settings can cause compatibility issues.",
                ["Settings.Compression"] = "Compression",
                ["Settings.CompressionLevel"] = "Compression Level:",
                ["Settings.Compression.None"] = "No Compression",
                ["Settings.Compression.NoneDesc"] = "Fastest - No compression applied",
                ["Settings.Compression.Fast"] = "Fast",
                ["Settings.Compression.FastDesc"] = "Quick compression - Larger files",
                ["Settings.Compression.Normal"] = "Normal",
                ["Settings.Compression.NormalDesc"] = "Balanced - Good compression/speed ratio",
                ["Settings.Compression.Maximum"] = "Maximum",
                ["Settings.Compression.MaximumDesc"] = "Best compression - Smaller files",
                ["Settings.CreateArchive"] = "Create archive file (.wizz)",
                ["Settings.PasswordProtect"] = "Password protect archive",
                ["Settings.Password"] = "Password:",
                ["Settings.ConfirmPassword"] = "Confirm Password:",
                ["Settings.PasswordsMatch"] = "Passwords match",
                ["Settings.PasswordsNoMatch"] = "Passwords do not match",
                ["Settings.ShowHidePassword"] = "Show/hide password",
                ["Settings.WiFiIncludedNote"] = "WiFi network profiles are automatically included when available.",
                ["Settings.AutoRefresh"] = "Auto-refresh profile list",
                ["Settings.AutoRefreshTooltip"] = "Automatically refresh the profile list periodically",
                ["Settings.ShowProgress"] = "Show detailed progress",
                ["Settings.ShowProgressTooltip"] = "Show detailed progress during operations",
                ["Settings.LogLocation"] = "Log Location:",
                ["Settings.Save"] = "Save Settings",
                ["Settings.Reset"] = "Reset to Defaults",
                
                // Splash
                ["Splash.ConfiguringServices"] = "Configuring services...",
                ["Splash.SettingUpDI"] = "Setting up dependency injection",
                ["Splash.LoadingTheme"] = "Loading theme...",
                ["Splash.DetectingTheme"] = "Detecting system theme preferences",
                ["Splash.LoadingLocalization"] = "Loading localization...",
                ["Splash.DetectingLanguage"] = "Detecting system language",
                ["Splash.InitializingCore"] = "Initializing core engine...",
                ["Splash.ConnectingLibrary"] = "Connecting to native migration library",
                ["Splash.LoadingInterface"] = "Loading interface...",
                ["Splash.PreparingWindow"] = "Preparing main window",
                ["Splash.Finalizing"] = "Finalizing...",
                ["Splash.AlmostReady"] = "Almost ready!",
                ["Splash.Ready"] = "Ready!",
                ["Splash.StartupFailed"] = "Startup failed",
                
                // Messages
                ["Message.Error"] = "Error",
                ["Message.LanguageChanged"] = "Language changed successfully!\n\nSome elements have updated automatically. For all changes to take effect, please restart the application.\n\nWould you like to restart now?",
                ["Message.RestartRequired"] = "Restart Required",
                ["Message.ThemeChangeFailed"] = "Failed to change theme: {0}",
                ["Message.LanguageChangeFailed"] = "Failed to change language: {0}",
            };

            _allTranslations["en"] = defaults.ToFrozenDictionary();
            Debug($"Loaded {defaults.Count} built-in default translations");
        }

        private void NotifyLanguageChanged(string languageCode)
        {
            // Raise events on UI thread if possible
            if (Application.Current?.Dispatcher != null && !Application.Current.Dispatcher.CheckAccess())
            {
                Application.Current.Dispatcher.BeginInvoke(() => RaiseEvents(languageCode));
            }
            else
            {
                RaiseEvents(languageCode);
            }
        }

        private void RaiseEvents(string languageCode)
        {
            try
            {
                // Notify language changed event subscribers
                LanguageChanged?.Invoke(this, languageCode);
                
                // Notify property changed for bindings
                PropertyChanged?.Invoke(this, new PropertyChangedEventArgs("Item[]"));
                PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(CurrentLanguage)));
                
                // Also trigger Translations singleton refresh
                try
                {
                    var translationsType = Type.GetType("OpenWizz.UI.Helpers.Translations, OpenWizz.UI");
                    if (translationsType != null)
                    {
                        var instanceProp = translationsType.GetProperty("Instance");
                        var instance = instanceProp?.GetValue(null);
                        var refreshMethod = translationsType.GetMethod("Refresh");
                        refreshMethod?.Invoke(instance, null);
                    }
                }
                catch
                {
                    // Ignore - Translations class might not be loaded yet
                }
            }
            catch (Exception ex)
            {
                Debug($"Error raising language changed events: {ex.Message}");
            }
        }

        [System.Diagnostics.Conditional("DEBUG")]
        private static void Debug(string message)
        {
            System.Diagnostics.Debug.WriteLine($"[LocalizationService] {message}");
        }
        
        #endregion
    }

    /// <summary>
    /// Interface for the localization service.
    /// </summary>
    public interface ILocalizationService
    {
        string CurrentLanguage { get; }
        bool IsInitialized { get; }
        IReadOnlyList<LanguageInfo> AvailableLanguages { get; }
        
        event EventHandler<string>? LanguageChanged;
        
        void SetLanguage(string languageCode);
        void DetectAndSetSystemLanguage();
        string DetectSystemLanguage();
        string GetString(string key);
        string GetString(string key, params object[] args);
        string this[string key] { get; }
    }

    /// <summary>
    /// Information about a supported language.
    /// </summary>
    public sealed record LanguageInfo(String Code, String NativeName, String EnglishName);

    /// <summary>
    /// Source-generated JSON serialization context for localization files (AOT/trimming compatible)
    /// </summary>
    [JsonSerializable(typeof(Dictionary<string, string>))]
    internal partial class LocalizationJsonContext : JsonSerializerContext
    {
    }
}

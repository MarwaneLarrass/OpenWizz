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
using System.Runtime.CompilerServices;
using System.Text.Json;
using System.Threading;
using System.Windows;

namespace OpenWizz.UI.Services
{
    /// <summary>
    /// Professional localization service for WPF applications.
    /// Features:
    /// - Synchronous initialization before any UI
    /// - System language detection via Windows APIs
    /// - JSON-based translation files
    /// - Dynamic language switching with INotifyPropertyChanged
    /// - Thread-safe singleton pattern
    /// - FrozenDictionary for optimized read performance
    /// </summary>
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
        
        private readonly Dictionary<string, FrozenDictionary<string, string>> _allTranslations = new();
        private FrozenDictionary<string, string> _currentTranslations;
        private FrozenDictionary<string, string> _fallbackTranslations;
        private string _currentLanguage = "en";
        private readonly string _languagesFolder;
        private bool _isInitialized;
        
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
            // Determine the languages folder path
            var appDir = AppDomain.CurrentDomain.BaseDirectory;
            _languagesFolder = Path.Combine(appDir, "Languages");
            
            Debug($"Languages folder: {_languagesFolder}");
            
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
                Debug("Using built-in default translations");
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
                // Try multiple methods to detect system language
                var candidates = new[]
                {
                    CultureInfo.CurrentUICulture,
                    CultureInfo.CurrentCulture,
                    CultureInfo.InstalledUICulture
                };

                foreach (var culture in candidates)
                {
                    var langCode = culture.TwoLetterISOLanguageName.ToLowerInvariant();
                    Debug($"Checking culture: {culture.Name} -> {langCode}");
                    
                    if (_allTranslations.ContainsKey(langCode))
                    {
                        Debug($"System language detected: {langCode}");
                        return langCode;
                    }
                    
                    // Also try parent culture for variants like "en-US" -> "en"
                    if (!culture.IsNeutralCulture && culture.Parent != null)
                    {
                        var parentCode = culture.Parent.TwoLetterISOLanguageName.ToLowerInvariant();
                        if (_allTranslations.ContainsKey(parentCode))
                        {
                            Debug($"System language (parent): {parentCode}");
                            return parentCode;
                        }
                    }
                }
            }
            catch (Exception ex)
            {
                Debug($"Error detecting system language: {ex.Message}");
            }

            Debug("Defaulting to English");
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

            var languageActuallyChanged = _currentLanguage != languageCode;
            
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
            if (_currentTranslations.TryGetValue(key, out var translation))
                return translation;

            // Try fallback (English)
            if (_fallbackTranslations.TryGetValue(key, out var fallback))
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
                    var json = File.ReadAllText(filePath, System.Text.Encoding.UTF8);
                    var dict = JsonSerializer.Deserialize<Dictionary<string, string>>(json);
                    
                    if (dict != null && dict.Count > 0)
                    {
                        _allTranslations[langCode] = dict.ToFrozenDictionary();
                        Debug($"Loaded {langCode}: {dict.Count} keys");
                    }
                }
                catch (Exception ex)
                {
                    Debug($"Error loading {langCode}.json: {ex.Message}");
                }
            }

            if (_allTranslations.Count == 0)
            {
                Debug("No translation files loaded, using defaults");
                LoadBuiltInDefaults();
            }
        }

        private void LoadBuiltInDefaults()
        {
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
                ["Profiles.ConfigureImport"] = "Configure Import",
                
                // Queue
                ["Queue.Title"] = "Operation Queue",
                ["Queue.Empty"] = "No operations in queue",
                ["Queue.EmptyHint"] = "Add profiles from the Profiles tab to start exporting",
                ["Queue.Start"] = "Start Queue",
                ["Queue.ClearCompleted"] = "Clear Completed",
                ["Queue.ClearPending"] = "Clear Pending",
                
                // Status
                ["Status.Ready"] = "Ready",
                ["Status.Calculating"] = "Calculating...",
                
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
            };

            _allTranslations["en"] = defaults.ToFrozenDictionary();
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
                LanguageChanged?.Invoke(this, languageCode);
                PropertyChanged?.Invoke(this, new PropertyChangedEventArgs("Item[]"));
                PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(CurrentLanguage)));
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
    public sealed record LanguageInfo(string Code, string NativeName, string EnglishName);
}

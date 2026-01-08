// ============================================================================
// LocalizationService.cs
// Provides localization services for the application with caching and async support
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
using System.Buffers;
using System.Collections.Frozen;
using System.Collections.Generic;
using System.Diagnostics.CodeAnalysis;
using System.Globalization;
using System.IO;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace OpenWizz.UI.Services
{
    /// <summary>
    /// Provides localization services for the application.
    /// Supports dynamic language switching and system language detection.
    /// Uses .NET 10 FrozenDictionary for optimized read performance.
    /// Language files are loaded from Languages/ folder (en.json, fr.json, es.json)
    /// </summary>
    public sealed class LocalizationService : ILocalizationService
    {
        private static LocalizationService? _instance;
        private static readonly object _lock = new();

        private readonly Dictionary<string, FrozenDictionary<string, string>> _translations = new();
        private string _currentLanguage = "en";
        private readonly string _localizationFolder;
        private FrozenDictionary<string, string>? _currentTranslations;
        private FrozenDictionary<string, string>? _fallbackTranslations;

        /// <summary>
        /// Gets the singleton instance of the localization service
        /// </summary>
        public static LocalizationService Instance
        {
            get
            {
                if (_instance == null)
                {
                    lock (_lock)
                    {
                        _instance ??= new LocalizationService();
                    }
                }
                return _instance;
            }
        }

        /// <summary>
        /// Event raised when language changes
        /// </summary>
        public event EventHandler<string>? LanguageChanged;

        /// <summary>
        /// Gets the current language code
        /// </summary>
        public string CurrentLanguage => _currentLanguage;

        /// <summary>
        /// Gets available languages (English, French, Spanish)
        /// </summary>
        public IReadOnlyList<LanguageInfo> AvailableLanguages { get; } = new List<LanguageInfo>
        {
            new("en", "English", "English"),
            new("fr", "Français", "French"),
            new("es", "Español", "Spanish")
        };

        private LocalizationService()
        {
            var appDir = AppDomain.CurrentDomain.BaseDirectory;
            _localizationFolder = Path.Combine(appDir, "Languages");
            
            // Load language files from Languages/ folder
            LoadLanguageFiles();
            
            // Set initial language based on system
            DetectAndSetSystemLanguage();
        }

        /// <summary>
        /// Detects system language and sets it as current
        /// </summary>
        public void DetectAndSetSystemLanguage()
        {
            var systemCulture = CultureInfo.CurrentUICulture;
            var languageCode = systemCulture.TwoLetterISOLanguageName.ToLowerInvariant();
            
            // Check if we support this language
            if (_translations.ContainsKey(languageCode))
            {
                SetLanguage(languageCode);
            }
            else
            {
                SetLanguage("en"); // Default to English
            }
        }

        /// <summary>
        /// Sets the current language
        /// </summary>
        /// <param name="languageCode">Two-letter language code (e.g., "en", "fr", "es")</param>
        public void SetLanguage(string languageCode)
        {
            if (string.IsNullOrWhiteSpace(languageCode))
                return;

            languageCode = languageCode.ToLowerInvariant();
            
            if (!_translations.TryGetValue(languageCode, out var translations))
            {
                languageCode = "en"; // Fallback to English
                _translations.TryGetValue(languageCode, out translations);
            }

            if (_currentLanguage != languageCode)
            {
                _currentLanguage = languageCode;
                _currentTranslations = translations;
                _fallbackTranslations = languageCode != "en" && _translations.TryGetValue("en", out var fallback) 
                    ? fallback 
                    : null;
                
                // Update thread culture for proper formatting
                try
                {
                    var culture = new CultureInfo(languageCode);
                    Thread.CurrentThread.CurrentUICulture = culture;
                }
                catch
                {
                    // Ignore culture errors for unsupported locales
                }
                
                LanguageChanged?.Invoke(this, languageCode);
            }
        }

        /// <summary>
        /// Gets a localized string by key (optimized with FrozenDictionary)
        /// </summary>
        /// <param name="key">The translation key</param>
        /// <returns>Localized string or the key if not found</returns>
        public string GetString(string key)
        {
            if (string.IsNullOrWhiteSpace(key))
                return string.Empty;

            // Try current language (optimized with FrozenDictionary)
            if (_currentTranslations?.TryGetValue(key, out var translation) == true)
            {
                return translation;
            }

            // Fallback to English
            if (_fallbackTranslations?.TryGetValue(key, out var englishTranslation) == true)
            {
                return englishTranslation;
            }

            // Return key as fallback
            return key;
        }

        /// <summary>
        /// Gets a localized string with format parameters
        /// </summary>
        public string GetString(string key, params object[] args)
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
        /// Shorthand indexer for getting strings
        /// </summary>
        public string this[string key] => GetString(key);

        [UnconditionalSuppressMessage("Trimming", "IL2026:Members annotated with 'RequiresUnreferencedCodeAttribute' require dynamic access otherwise can break functionality when trimming application code", Justification = "Dictionary<string, string> is a simple type with all properties preserved")]
        private void LoadLanguageFiles()
        {
            if (!Directory.Exists(_localizationFolder))
            {
                System.Diagnostics.Debug.WriteLine($"Languages folder not found at: {_localizationFolder}");
                return;
            }

            try
            {
                // Supported languages
                var supportedLanguages = new[] { "en", "fr", "es" };

                foreach (var langCode in supportedLanguages)
                {
                    var filePath = Path.Combine(_localizationFolder, $"{langCode}.json");
                    
                    if (!File.Exists(filePath))
                    {
                        System.Diagnostics.Debug.WriteLine($"Language file not found: {filePath}");
                        continue;
                    }
                    
                    try
                    {
                        var json = File.ReadAllText(filePath, System.Text.Encoding.UTF8);
                        var translations = JsonSerializer.Deserialize<Dictionary<string, string>>(json);
                        
                        if (translations != null)
                        {
                            _translations[langCode] = translations.ToFrozenDictionary();
                            System.Diagnostics.Debug.WriteLine($"Loaded language: {langCode} ({translations.Count} keys)");
                        }
                    }
                    catch (Exception ex)
                    {
                        System.Diagnostics.Debug.WriteLine($"Error loading language file {langCode}: {ex.Message}");
                    }
                }
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Error loading language files: {ex.Message}");
            }
        }
    }

    /// <summary>
    /// Interface for localization service
    /// </summary>
    public interface ILocalizationService
    {
        string CurrentLanguage { get; }
        IReadOnlyList<LanguageInfo> AvailableLanguages { get; }
        event EventHandler<string>? LanguageChanged;
        void SetLanguage(string languageCode);
        void DetectAndSetSystemLanguage();
        string GetString(string key);
        string GetString(string key, params object[] args);
        string this[string key] { get; }
    }

    /// <summary>
    /// Represents information about a supported language
    /// </summary>
    public record LanguageInfo(string Code, string NativeName, string EnglishName);
}

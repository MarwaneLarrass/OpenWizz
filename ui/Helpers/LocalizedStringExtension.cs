// ============================================================================
// LocalizedStringExtension.cs
// Professional XAML markup extension for localized strings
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
using System.ComponentModel;
using System.Globalization;
using System.Windows;
using System.Windows.Data;
using System.Windows.Markup;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.Helpers
{
    /// <summary>
    /// [OBSOLETE] XAML markup extension for localized strings with automatic UI updates on language change.
    /// 
    /// ⚠️ This extension is DEPRECATED and will be removed in a future version.
    /// Please migrate to the new .resx-based system:
    /// 
    /// OLD USAGE (deprecated):
    ///   Text="{loc:LocalizedString Key=Menu.Profiles}"
    ///   
    /// NEW USAGE (recommended):
    ///   Text="{res:Localized Shared.Menu_Profiles}"
    ///   
    /// OR for static binding (best performance):
    ///   xmlns:shared="clr-namespace:OpenWizz.UI.Resources.Shared"
    ///   Text="{x:Static shared:SharedStrings.Menu_Profiles}"
    ///   
    /// Migration Guide: See ui\Resources\README_RESX.md
    /// Examples: See ui\Resources\MIGRATION_EXAMPLE.md
    /// 
    /// Old implementation kept for backward compatibility during transition.
    /// </summary>
    [Obsolete("This JSON-based LocalizedString extension is deprecated. Use {res:Localized Module.Key} or {x:Static ModuleStrings.Key} instead. See ui\\Resources\\README_RESX.md for migration guide.", false)]
    [MarkupExtensionReturnType(typeof(object))]
    public class LocalizedStringExtension : MarkupExtension
    {
        /// <summary>
        /// The localization key (e.g., "Menu.Profiles", "Queue.Title").
        /// </summary>
        [ConstructorArgument("key")]
        public string Key { get; set; } = string.Empty;

        /// <summary>
        /// Creates a new LocalizedStringExtension.
        /// </summary>
        public LocalizedStringExtension()
        {
        }

        /// <summary>
        /// Creates a new LocalizedStringExtension with the specified key.
        /// </summary>
        /// <param name="key">The localization key.</param>
        public LocalizedStringExtension(string key)
        {
            Key = key;
        }

        /// <summary>
        /// Provides the localized value or a binding that updates when language changes.
        /// </summary>
        public override object ProvideValue(IServiceProvider serviceProvider)
        {
            try
            {
                if (string.IsNullOrWhiteSpace(Key))
                {
                    System.Diagnostics.Debug.WriteLine("[LocalizedStringExtension] Empty key provided");
                    return string.Empty;
                }

                // Get target information
                IProvideValueTarget? target = null;
                try
                {
                    target = serviceProvider?.GetService(typeof(IProvideValueTarget)) as IProvideValueTarget;
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"[LocalizedStringExtension] Failed to get IProvideValueTarget: {ex.Message}");
                }
                
                // Check if we're in a context where binding works
                if (target?.TargetObject is DependencyObject && target.TargetProperty is DependencyProperty)
                {
                    // Direct binding to DependencyProperty - this works best
                    try
                    {
                        var binding = CreateBinding();
                        return binding.ProvideValue(serviceProvider);
                    }
                    catch (Exception ex)
                    {
                        System.Diagnostics.Debug.WriteLine($"[LocalizedStringExtension] Binding creation failed for '{Key}': {ex.Message}");
                        return GetDirectTranslation();
                    }
                }
                
                // For Setters in styles/templates, return the binding object itself
                if (target?.TargetObject is Setter)
                {
                    try
                    {
                        return CreateBinding();
                    }
                    catch (Exception ex)
                    {
                        System.Diagnostics.Debug.WriteLine($"[LocalizedStringExtension] Setter binding failed for '{Key}': {ex.Message}");
                        return GetDirectTranslation();
                    }
                }

                // For templates being processed (SharedDp), return the binding
                if (target?.TargetObject?.GetType().Name.Contains("SharedDp") == true)
                {
                    try
                    {
                        return CreateBinding();
                    }
                    catch (Exception ex)
                    {
                        System.Diagnostics.Debug.WriteLine($"[LocalizedStringExtension] SharedDp binding failed for '{Key}': {ex.Message}");
                        return GetDirectTranslation();
                    }
                }

                // For DataTemplate contexts - just return the translated string directly
                return GetDirectTranslation();
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[LocalizedStringExtension] CRITICAL Error providing value for key '{Key}': {ex.Message}");
                System.Diagnostics.Debug.WriteLine($"[LocalizedStringExtension] Inner: {ex.InnerException?.Message}");
                // Return the key itself as fallback to prevent crash
                return Key ?? string.Empty;
            }
        }
        
        private string GetDirectTranslation()
        {
            try
            {
                return LocalizationService.Instance?.GetString(Key) ?? Key ?? string.Empty;
            }
            catch
            {
                return Key ?? string.Empty;
            }
        }

        private Binding CreateBinding()
        {
            System.Diagnostics.Debug.WriteLine($"[LocalizedStringExtension] CreateBinding called for key '{Key}'");
            
            // Get translations instance with protection
            var translationsInstance = Translations.Instance;
            if (translationsInstance == null)
            {
                System.Diagnostics.Debug.WriteLine($"[LocalizedStringExtension] Translations.Instance is null!");
                throw new InvalidOperationException("Translations.Instance is null");
            }
            
            return new Binding($"[{Key}]")
            {
                Source = translationsInstance,
                Mode = BindingMode.OneWay,
                FallbackValue = Key
            };
        }
    }

    /// <summary>
    /// Shorthand alias for LocalizedStringExtension.
    /// Usage: {loc:Loc Key=Menu.Profiles} or {loc:Loc Menu.Profiles}
    /// </summary>
    public class LocExtension : LocalizedStringExtension
    {
        public LocExtension() : base() { }
        public LocExtension(string key) : base(key) { }
    }

    /// <summary>
    /// Binding source that tracks language changes and triggers binding updates.
    /// This is a singleton that all localized bindings observe.
    /// </summary>
    public sealed class LocalizationBindingSource : INotifyPropertyChanged
    {
        private static LocalizationBindingSource? _instance;
        private static readonly Lock _lock = new();
        
        private int _version = 1;

        /// <summary>
        /// Gets the singleton instance.
        /// </summary>
        public static LocalizationBindingSource Instance
        {
            get
            {
                if (_instance == null)
                {
                    lock (_lock)
                    {
                        if (_instance == null)
                        {
                            try
                            {
                                _instance = new LocalizationBindingSource();
                            }
                            catch (Exception ex)
                            {
                                System.Diagnostics.Debug.WriteLine($"[LocalizationBindingSource] Failed to create instance: {ex.Message}");
                                // Create without subscription as fallback
                                _instance = new LocalizationBindingSource(fallback: true);
                            }
                        }
                    }
                }
                return _instance;
            }
        }

        private LocalizationBindingSource(bool fallback = false)
        {
            if (!fallback)
            {
                try
                {
                    // Subscribe to language changes from LocalizationService
                    LocalizationService.Instance.LanguageChanged += OnLanguageChanged;
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"[LocalizationBindingSource] Failed to subscribe: {ex.Message}");
                }
            }
        }

        private void OnLanguageChanged(object? sender, string newLanguage)
        {
            // Increment version to trigger all binding updates
            _version++;
            
            // Notify on UI thread
            if (Application.Current?.Dispatcher != null && !Application.Current.Dispatcher.CheckAccess())
            {
                Application.Current.Dispatcher.BeginInvoke(() => 
                    PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(Version))));
            }
            else
            {
                PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(Version)));
            }
        }

        /// <summary>
        /// Version number that changes when language changes.
        /// Bindings observe this to know when to refresh.
        /// </summary>
        public int Version => _version;

        /// <summary>
        /// Raised when version changes (language changed).
        /// </summary>
        public event PropertyChangedEventHandler? PropertyChanged;

        /// <summary>
        /// Forces all localized bindings to refresh.
        /// </summary>
        public void Refresh()
        {
            _version++;
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(Version)));
        }
    }

    /// <summary>
    /// Converter that returns the localized string for the given key.
    /// The value parameter is the version (ignored) - it just triggers the conversion.
    /// </summary>
    public sealed class TranslationConverter : IValueConverter
    {
        /// <summary>
        /// Singleton instance for performance.
        /// </summary>
        public static readonly TranslationConverter Instance = new();

        private TranslationConverter() { }

        public object Convert(object value, Type targetType, object parameter, CultureInfo culture)
        {
            try
            {
                if (parameter is string key && !string.IsNullOrEmpty(key))
                {
                    return LocalizationService.Instance?.GetString(key) ?? key;
                }
                return parameter?.ToString() ?? string.Empty;
            }
            catch
            {
                return parameter?.ToString() ?? string.Empty;
            }
        }

        public object ConvertBack(object value, Type targetType, object parameter, CultureInfo culture)
        {
            throw new NotSupportedException("TranslationConverter does not support ConvertBack");
        }
    }

    /// <summary>
    /// Binding proxy for localization with indexer support.
    /// Usage: Text="{Binding Source={x:Static loc:Translations.Instance}, Path=[Menu.Profiles]}"
    /// 
    /// This provides an indexer-based approach that works everywhere including DataTemplates.
    /// </summary>
    public sealed class Translations : INotifyPropertyChanged
    {
        private static Translations? _instance;
        private static readonly Lock _lock = new();
        private static bool _initializationFailed;
        
        /// <summary>
        /// Gets the singleton instance.
        /// </summary>
        public static Translations Instance
        {
            get
            {
                System.Diagnostics.Debug.WriteLine("[Translations] Instance property accessed");
                
                if (_instance == null && !_initializationFailed)
                {
                    lock (_lock)
                    {
                        if (_instance == null && !_initializationFailed)
                        {
                            try
                            {
                                System.Diagnostics.Debug.WriteLine("[Translations] Creating new instance...");
                                _instance = new Translations();
                                System.Diagnostics.Debug.WriteLine("[Translations] Instance created successfully");
                            }
                            catch (Exception ex)
                            {
                                System.Diagnostics.Debug.WriteLine($"[Translations] Failed to create instance: {ex.Message}");
                                System.Diagnostics.Debug.WriteLine($"[Translations] Inner: {ex.InnerException?.Message}");
                                _initializationFailed = true;
                                _instance = new Translations(fallbackMode: true);
                            }
                        }
                    }
                }
                return _instance!;
            }
        }

        private readonly bool _fallbackMode;

        private Translations(bool fallbackMode = false)
        {
            System.Diagnostics.Debug.WriteLine($"[Translations] Constructor called, fallbackMode={fallbackMode}");
            _fallbackMode = fallbackMode;
            
            if (!fallbackMode)
            {
                try
                {
                    System.Diagnostics.Debug.WriteLine("[Translations] Subscribing to LanguageChanged...");
                    LocalizationService.Instance.LanguageChanged += OnLanguageChanged;
                    System.Diagnostics.Debug.WriteLine("[Translations] Subscribed successfully");
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"[Translations] Failed to subscribe to language changes: {ex.Message}");
                }
            }
        }
        
        private void OnLanguageChanged(object? sender, string language)
        {
            // Notify that all indexed properties have changed
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs("Item[]"));
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(Binding.IndexerName));
        }

        /// <summary>
        /// Gets a translated string by key.
        /// </summary>
        public string this[string key]
        {
            get
            {
                try
                {
                    if (_fallbackMode || string.IsNullOrEmpty(key))
                        return key ?? string.Empty;
                    
                    return LocalizationService.Instance.GetString(key);
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"[Translations] Error getting key '{key}': {ex.Message}");
                    return key ?? string.Empty;
                }
            }
        }

        /// <summary>
        /// Raised when translations change.
        /// </summary>
        public event PropertyChangedEventHandler? PropertyChanged;
        
        /// <summary>
        /// Force refresh of all bindings
        /// </summary>
        public void Refresh()
        {
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs("Item[]"));
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(Binding.IndexerName));
        }
    }
}

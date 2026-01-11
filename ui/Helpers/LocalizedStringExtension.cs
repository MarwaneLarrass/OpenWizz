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
    /// XAML markup extension for localized strings with automatic UI updates on language change.
    /// 
    /// Usage:
    ///   Text="{loc:LocalizedString Key=Menu.Profiles}"
    ///   Content="{loc:LocalizedString Queue.Title}"
    ///   ToolTip="{loc:LocalizedString Header.RefreshTooltip}"
    /// 
    /// This extension creates a binding to a shared LocalizationBindingSource that
    /// notifies all bindings when the language changes.
    /// </summary>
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
            if (string.IsNullOrWhiteSpace(Key))
                return string.Empty;

            // Get target information
            var target = serviceProvider?.GetService(typeof(IProvideValueTarget)) as IProvideValueTarget;
            
            // Check if we're in a context where binding works
            if (target?.TargetObject is DependencyObject depObj && target.TargetProperty is DependencyProperty)
            {
                // Direct binding to DependencyProperty - this works best
                return CreateBinding().ProvideValue(serviceProvider);
            }
            
            // For Setters in styles/templates, return the binding object itself
            if (target?.TargetObject is Setter)
            {
                return CreateBinding();
            }

            // For templates being processed (SharedDp), return the binding
            if (target?.TargetObject?.GetType().Name.Contains("SharedDp") == true)
            {
                return CreateBinding();
            }

            // For DataTemplate contexts - just return the translated string directly
            // This won't auto-update but at least shows the correct text
            return LocalizationService.Instance.GetString(Key);
        }

        private Binding CreateBinding()
        {
            return new Binding($"[{Key}]")
            {
                Source = Translations.Instance,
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
        private static readonly object _lock = new();
        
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
                        _instance ??= new LocalizationBindingSource();
                    }
                }
                return _instance;
            }
        }

        private LocalizationBindingSource()
        {
            // Subscribe to language changes from LocalizationService
            LocalizationService.Instance.LanguageChanged += OnLanguageChanged;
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
            if (parameter is string key && !string.IsNullOrEmpty(key))
            {
                return LocalizationService.Instance.GetString(key);
            }
            return parameter?.ToString() ?? string.Empty;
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
        private static readonly object _lock = new();
        
        /// <summary>
        /// Gets the singleton instance.
        /// </summary>
        public static Translations Instance
        {
            get
            {
                if (_instance == null)
                {
                    lock (_lock)
                    {
                        _instance ??= new Translations();
                    }
                }
                return _instance;
            }
        }

        private Translations()
        {
            LocalizationService.Instance.LanguageChanged += (s, e) =>
            {
                // Notify that all indexed properties have changed
                PropertyChanged?.Invoke(this, new PropertyChangedEventArgs("Item[]"));
                PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(Binding.IndexerName));
            };
        }

        /// <summary>
        /// Gets a translated string by key.
        /// </summary>
        public string this[string key] => LocalizationService.Instance.GetString(key);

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

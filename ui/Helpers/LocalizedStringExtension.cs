// ============================================================================
// LocalizedStringExtension.cs
// XAML markup extension for localized strings with dynamic update support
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
using System.Windows;
using System.Windows.Data;
using System.Windows.Markup;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.Helpers
{
    /// <summary>
    /// Markup extension for localized strings with automatic update on language change
    /// Usage: Text="{loc:LocalizedString Key=Menu.Profiles}"
    /// </summary>
    [MarkupExtensionReturnType(typeof(string))]
    public class LocalizedStringExtension : MarkupExtension
    {
        /// <summary>
        /// The localization key
        /// </summary>
        public string Key { get; set; } = string.Empty;

        /// <summary>
        /// Optional format parameters
        /// </summary>
        public object[]? Parameters { get; set; }

        public LocalizedStringExtension()
        {
        }

        public LocalizedStringExtension(string key)
        {
            Key = key;
        }

        public override object ProvideValue(IServiceProvider serviceProvider)
        {
            if (string.IsNullOrWhiteSpace(Key))
                return string.Empty;

            // Get target object and property
            if (serviceProvider.GetService(typeof(IProvideValueTarget)) is IProvideValueTarget target)
            {
                // If we're not in design mode and can bind, create a binding
                if (target.TargetObject is DependencyObject && target.TargetProperty is DependencyProperty)
                {
                    var binding = new Binding
                    {
                        Source = LocalizationService.Instance,
                        Path = new PropertyPath($"[{Key}]"),
                        Mode = BindingMode.OneWay
                    };

                    return binding.ProvideValue(serviceProvider);
                }
            }

            // Fallback: return current value
            return LocalizationService.Instance.GetString(Key);
        }
    }

    /// <summary>
    /// Alternative: Binding-based localization (for more complex scenarios)
    /// Usage: Text="{Binding Source={x:Static loc:LocalizationProxy.Instance}, Path=[Menu.Profiles]}"
    /// </summary>
    public class LocalizationProxy : INotifyPropertyChanged
    {
        private static LocalizationProxy? _instance;
        public static LocalizationProxy Instance => _instance ??= new LocalizationProxy();

        private LocalizationProxy()
        {
            LocalizationService.Instance.LanguageChanged += (s, e) =>
            {
                PropertyChanged?.Invoke(this, new PropertyChangedEventArgs("Item[]"));
            };
        }

        public string this[string key] => LocalizationService.Instance.GetString(key);

        public event PropertyChangedEventHandler? PropertyChanged;
    }
}

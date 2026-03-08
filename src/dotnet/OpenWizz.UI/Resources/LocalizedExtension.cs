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
using System.ComponentModel;
using System.Diagnostics.CodeAnalysis;
using System.Windows;
using System.Windows.Data;
using System.Windows.Markup;

namespace OpenWizz.UI.Resources
{
    /// <summary>
    /// Markup extension pour binding dynamique des ressources localisées.
    /// Usage: {res:Localized Module=Shared, Key=App_Title}
    /// ou     {res:Localized Shared.App_Title}
    /// </summary>
    [MarkupExtensionReturnType(typeof(BindingExpression))]
    public class LocalizedExtension : MarkupExtension
    {
        // S2696/S3963: Thread-safe lazy initialization of design mode detection
        private static readonly Lazy<bool> LazyIsInDesignMode = new(() =>
            DesignerProperties.GetIsInDesignMode(new DependencyObject()));

        private static bool IsInDesignMode => LazyIsInDesignMode.Value;

        /// <summary>
        /// Module name for the resource (e.g., "Shared", "Profiles")
        /// </summary>
        public string? Module { get; set; }

        /// <summary>
        /// Resource key within the module (e.g., "App_Title")
        /// </summary>
        public string? Key { get; set; }

        /// <summary>
        /// Constructeur avec clé complète (Module.Key)
        /// Usage: {res:Localized Shared.App_Title}
        /// </summary>
        /// <param name="fullKey">Full resource key in format "Module.Key" (e.g., "Shared.App_Title")</param>
        public LocalizedExtension(string fullKey)
        {
            if (string.IsNullOrWhiteSpace(fullKey))
            {
                return;
            }

            // S3776: Use IndexOf for better performance instead of Split + Join
            var dotIndex = fullKey.IndexOf('.', StringComparison.Ordinal);
            if (dotIndex > 0 && dotIndex < fullKey.Length - 1)
            {
                Module = fullKey[..dotIndex];
                Key = fullKey[(dotIndex + 1)..];
            }
            else
            {
                // No module prefix, treat entire string as key
                Key = fullKey;
            }
        }

        /// <summary>
        /// Constructeur par défaut requis pour XAML
        /// </summary>
        public LocalizedExtension() { }

        /// <summary>
        /// Provides the localized value or binding for the XAML element
        /// </summary>
        /// <param name="serviceProvider">XAML service provider</param>
        /// <returns>Binding to localized resource or placeholder string</returns>
        [SuppressMessage("Microsoft.Design", "CA1303:Do not pass literals as localized parameters",
            Justification = "Placeholder strings for missing/invalid keys are intentionally not localized")]
        public override object ProvideValue(IServiceProvider serviceProvider)
        {
            // CA1062: Validate public method parameters
            ArgumentNullException.ThrowIfNull(serviceProvider);

            if (string.IsNullOrWhiteSpace(Key))
            {
                // Return placeholder for missing key
                return "[Missing Key]";
            }

            // Build full resource key
            var fullKey = string.IsNullOrWhiteSpace(Module)
                ? Key
                : $"{Module}.{Key}";

            // In design mode, return the key as placeholder
            if (IsInDesignMode)
            {
                return $"[{fullKey}]";
            }

            // Create binding to LocalizationManager indexer
            var binding = new Binding($"[{fullKey}]")
            {
                Source = LocalizationManager.Instance,
                Mode = BindingMode.OneWay,
                FallbackValue = $"[{fullKey}]" // Fallback if key not found
            };

            // Return the binding or its value depending on the context
            // XAML elements need the full binding, other contexts may need the resolved value
            if (serviceProvider.GetService(typeof(IProvideValueTarget)) is IProvideValueTarget target &&
                target.TargetObject is DependencyObject &&
                target.TargetProperty is DependencyProperty)
            {
                return binding.ProvideValue(serviceProvider);
            }

            return binding;
        }
    }

    /// <summary>
    /// Alias for LocalizedExtension to enable {res:Localized ...} syntax in XAML
    /// XAML markup extension convention removes "Extension" suffix from class name
    /// </summary>
    public sealed class Localized : LocalizedExtension
    {
        /// <inheritdoc/>
        public Localized()
        {
        }

        /// <inheritdoc/>
        public Localized(string fullKey) : base(fullKey)
        {
        }
    }
}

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
        public string? Module { get; set; }
        public string? Key { get; set; }

        /// <summary>
        /// Constructeur par défaut
        /// </summary>
        public LocalizedExtension()
        {
        }

        /// <summary>
        /// Constructeur avec clé complète (Module.Key)
        /// Usage: {res:Localized Shared.App_Title}
        /// </summary>
        public LocalizedExtension(string fullKey)
        {
            if (string.IsNullOrEmpty(fullKey)) return;

            var parts = fullKey.Split('.');
            if (parts.Length >= 2)
            {
                Module = parts[0];
                Key = string.Join(".", parts, 1, parts.Length - 1);
            }
            else
            {
                Key = fullKey;
            }
        }

        public override object ProvideValue(IServiceProvider serviceProvider)
        {
            if (string.IsNullOrEmpty(Key))
            {
                return "[Missing Key]";
            }

            // Construire la clé complète
            var fullKey = string.IsNullOrEmpty(Module) 
                ? Key 
                : $"{Module}.{Key}";

            // Créer un binding vers LocalizationManager
            var binding = new Binding($"[{fullKey}]")
            {
                Source = LocalizationManager.Instance,
                Mode = BindingMode.OneWay
            };

            // Si on est en mode design, retourner la clé directement
            if (DesignerProperties.GetIsInDesignMode(new DependencyObject()))
            {
                return $"[{fullKey}]";
            }

            // Retourner le binding
            var target = serviceProvider.GetService(typeof(IProvideValueTarget)) as IProvideValueTarget;
            if (target?.TargetObject is DependencyObject targetObject &&
                target.TargetProperty is DependencyProperty targetProperty)
            {
                return binding.ProvideValue(serviceProvider);
            }

            return binding;
        }
    }
}

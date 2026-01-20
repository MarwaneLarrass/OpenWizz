// ============================================================================
// LocalizedExtension.cs
// Markup extension XAML pour binding dynamique des ressources localisées
// Remplace {loc:LocalizedString Key=X} par un binding vers LocalizationManager
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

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

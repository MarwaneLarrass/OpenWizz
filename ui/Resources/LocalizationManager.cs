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
using System.Globalization;
using System.Threading;

namespace OpenWizz.UI.Resources
{
    /// <summary>
    /// Gestionnaire centralisé de localisation avec support du changement de culture dynamique.
    /// Utilise INotifyPropertyChanged pour notifier les bindings XAML lors du changement de langue.
    /// </summary>
    public sealed class LocalizationManager : INotifyPropertyChanged
    {
        private static readonly Lazy<LocalizationManager> _instance = 
            new Lazy<LocalizationManager>(() => new LocalizationManager());

        public static LocalizationManager Instance => _instance.Value;

        public event PropertyChangedEventHandler? PropertyChanged;

        private CultureInfo _currentCulture;

        private LocalizationManager()
        {
            _currentCulture = CultureInfo.CurrentUICulture;
        }

        /// <summary>
        /// Culture actuelle de l'application
        /// </summary>
        public CultureInfo CurrentCulture
        {
            get => _currentCulture;
            set
            {
                if (_currentCulture.Equals(value)) return;

                _currentCulture = value;
                
                // Changer la culture du thread
                Thread.CurrentThread.CurrentUICulture = value;
                Thread.CurrentThread.CurrentCulture = value;
                
                CultureInfo.DefaultThreadCurrentUICulture = value;
                CultureInfo.DefaultThreadCurrentCulture = value;

                // Notifier tous les bindings que toutes les propriétés ont changé
                OnPropertyChanged(string.Empty);
                
                System.Diagnostics.Debug.WriteLine($"[LocalizationManager] Culture changed to: {value.Name}");
            }
        }

        /// <summary>
        /// Change la langue de l'application
        /// </summary>
        /// <param name="cultureName">Code de culture (ex: "en", "fr", "de", "es")</param>
        public void SetCulture(string cultureName)
        {
            try
            {
                var culture = CultureInfo.GetCultureInfo(cultureName);
                CurrentCulture = culture;
            }
            catch (CultureNotFoundException ex)
            {
                System.Diagnostics.Debug.WriteLine($"[LocalizationManager] Culture '{cultureName}' not found: {ex.Message}");
            }
        }

        /// <summary>
        /// Accesseur indexé pour accéder aux ressources depuis XAML
        /// Usage: {Binding [Shared.App_Title], Source={x:Static res:LocalizationManager.Instance}}
        /// </summary>
        public string this[string key]
        {
            get
            {
                try
                {
                    // Décomposer la clé en module.propriété
                    var parts = key.Split('.');
                    if (parts.Length < 2) return key;

                    var moduleName = parts[0];
                    var propertyName = parts[1];

                    // Mapper le nom du module au type de ressource
                    var resourceType = GetResourceType(moduleName);
                    if (resourceType == null) return key;

                    // Obtenir le ResourceManager
                    var resourceManager = new System.Resources.ResourceManager(resourceType);
                    var value = resourceManager.GetString(propertyName, _currentCulture);

                    return value ?? key;
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"[LocalizationManager] Error getting resource '{key}': {ex.Message}");
                    return key;
                }
            }
        }

        [UnconditionalSuppressMessage("Trimming", "IL2057",
            Justification = "Resource types are well-known at compile time. Module names come from predefined set (Shared, Migration, Settings, etc.)")]
        private Type? GetResourceType(string moduleName)
        {
            var typeName = $"OpenWizz.UI.Resources.{moduleName}.{moduleName}Strings";
            var type = Type.GetType(typeName);
            
            if (type == null)
            {
                System.Diagnostics.Debug.WriteLine($"[LocalizationManager] Resource type not found: {typeName}");
            }
            
            return type;
        }

        private void OnPropertyChanged(string propertyName)
        {
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
        }
    }
}

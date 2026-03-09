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

using System.Collections.Frozen;
using System.Globalization;
using System.Resources;

namespace OpenWizz.UI.Resources;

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
            if (_currentCulture.Equals(value))
                return;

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

    // Cached set of known culture names. Built once — the OS culture list never
    // changes at runtime. Used in SetCulture to reject unknown/custom cultures.
    private static readonly Lazy<FrozenSet<string>> _knownCultureNames = new(static () =>
        CultureInfo.GetCultures(CultureTypes.AllCultures)
                   .Select(c => c.Name)
                   .ToFrozenSet(StringComparer.OrdinalIgnoreCase));

    /// <summary>
    /// Change la langue de l'application
    /// </summary>
    /// <param name="cultureName">Code de culture (ex: "en", "fr", "de", "es")</param>
    public void SetCulture(string cultureName)
    {
        ArgumentNullException.ThrowIfNull(cultureName);

        if (string.IsNullOrWhiteSpace(cultureName))
        {
            System.Diagnostics.Debug.WriteLine($"[LocalizationManager] Ignoring empty/whitespace culture name.");
            return;
        }

        try
        {
            var culture = CultureInfo.GetCultureInfo(cultureName);

            // .NET 10 no longer throws CultureNotFoundException for unknown names —
            // it creates a custom CultureInfo instead. Reject cultures whose
            // IETF tag doesn't round-trip through the known-culture table.
            if (culture.CultureTypes.HasFlag(CultureTypes.UserCustomCulture)
                && !_knownCultureNames.Value.Contains(cultureName))
            {
                System.Diagnostics.Debug.WriteLine($"[LocalizationManager] Culture '{cultureName}' is not a recognized culture. Ignoring.");
                return;
            }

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
                // Décomposer la clé en module.propriété (ex: "Profiles.Profiles_Column_Path")
                var dotIndex = key.IndexOf('.');
                if (dotIndex < 0)
                    return key;

                var moduleName = key[..dotIndex];
                var propertyName = key[(dotIndex + 1)..];

                // Mapper le nom du module au type de ressource
                var resourceManager = GetResourceManager(moduleName);
                if (resourceManager == null)
                    return key;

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

    private static readonly FrozenDictionary<string, ResourceManager> _resourceManagers = new Dictionary<string, ResourceManager>
    {
        ["Shared"] = Shared.SharedStrings.ResourceManager,
        ["Profiles"] = Profiles.ProfilesStrings.ResourceManager,
        ["Import"] = Import.ImportStrings.ResourceManager,
        ["Export"] = Export.ExportStrings.ResourceManager,
        ["Queue"] = Queue.QueueStrings.ResourceManager,
        ["Settings"] = Settings.SettingsStrings.ResourceManager,
        ["Advanced"] = Advanced.AdvancedStrings.ResourceManager
    }.ToFrozenDictionary();

    private static ResourceManager? GetResourceManager(string moduleName)
    {
        if (_resourceManagers.TryGetValue(moduleName, out var manager))
        {
            return manager;
        }

        System.Diagnostics.Debug.WriteLine($"[LocalizationManager] Unknown module: {moduleName}");
        return null;
    }

    private void OnPropertyChanged(string propertyName)
    {
        PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
    }
}

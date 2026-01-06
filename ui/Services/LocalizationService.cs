// ============================================================================
// LocalizationService.cs
// Provides localization services for the application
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
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text.Json;
using System.Threading;

namespace OpenWizz.UI.Services
{
    /// <summary>
    /// Provides localization services for the application.
    /// Supports dynamic language switching and system language detection.
    /// </summary>
    public class LocalizationService : ILocalizationService
    {
        private static LocalizationService? _instance;
        private static readonly object _lock = new();

        private Dictionary<string, Dictionary<string, string>> _translations = new();
        private string _currentLanguage = "en";
        private readonly string _localizationFolder;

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
        /// Gets available languages
        /// </summary>
        public IReadOnlyList<LanguageInfo> AvailableLanguages { get; } = new List<LanguageInfo>
        {
            new("en", "English", "English"),
            new("fr", "Français", "French"),
            new("de", "Deutsch", "German"),
            new("es", "Español", "Spanish"),
            new("it", "Italiano", "Italian"),
            new("pt", "Português", "Portuguese"),
            new("nl", "Nederlands", "Dutch"),
            new("ja", "???", "Japanese"),
            new("zh", "??", "Chinese"),
            new("ar", "???????", "Arabic")
        };

        private LocalizationService()
        {
            var appDir = AppDomain.CurrentDomain.BaseDirectory;
            _localizationFolder = Path.Combine(appDir, "Languages");
            
            // Initialize with embedded default strings
            InitializeDefaultStrings();
            
            // Load external language files if available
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
            var languageCode = systemCulture.TwoLetterISOLanguageName.ToLower();
            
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
        /// <param name="languageCode">Two-letter language code (e.g., "en", "fr")</param>
        public void SetLanguage(string languageCode)
        {
            if (string.IsNullOrWhiteSpace(languageCode))
                return;

            languageCode = languageCode.ToLower();
            
            if (!_translations.ContainsKey(languageCode))
            {
                languageCode = "en"; // Fallback to English
            }

            if (_currentLanguage != languageCode)
            {
                _currentLanguage = languageCode;
                
                // Update thread culture for proper formatting
                var culture = new CultureInfo(languageCode);
                Thread.CurrentThread.CurrentUICulture = culture;
                
                LanguageChanged?.Invoke(this, languageCode);
            }
        }

        /// <summary>
        /// Gets a localized string by key
        /// </summary>
        /// <param name="key">The translation key</param>
        /// <returns>Localized string or the key if not found</returns>
        public string GetString(string key)
        {
            if (string.IsNullOrWhiteSpace(key))
                return string.Empty;

            // Try current language
            if (_translations.TryGetValue(_currentLanguage, out var currentLang) &&
                currentLang.TryGetValue(key, out var translation))
            {
                return translation;
            }

            // Fallback to English
            if (_currentLanguage != "en" &&
                _translations.TryGetValue("en", out var englishLang) &&
                englishLang.TryGetValue(key, out var englishTranslation))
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

        private void InitializeDefaultStrings()
        {
            // English (default)
            _translations["en"] = new Dictionary<string, string>
            {
                // Main Window
                ["App.Title"] = "OpenWizz - Profile Migration Tool",
                ["App.Version"] = "Version {0}",
                
                // Menu
                ["Menu.Profiles"] = "Profiles",
                ["Menu.Operations"] = "Operations",
                ["Menu.Queue"] = "Queue",
                ["Menu.Advanced"] = "Advanced",
                ["Menu.Settings"] = "Settings",
                
                // Profiles Tab
                ["Profiles.Title"] = "User Profiles",
                ["Profiles.Search"] = "Search profiles...",
                ["Profiles.Refresh"] = "Refresh",
                ["Profiles.Filter.All"] = "All Profiles",
                ["Profiles.Filter.Active"] = "Active Only",
                ["Profiles.Filter.Domain"] = "Domain Only",
                ["Profiles.Filter.Local"] = "Local Only",
                ["Profiles.Column.Username"] = "Username",
                ["Profiles.Column.Status"] = "Status",
                ["Profiles.Column.Type"] = "Type",
                ["Profiles.Column.Size"] = "Size",
                ["Profiles.Column.Path"] = "Path",
                
                // Operations
                ["Operations.Export"] = "Export",
                ["Operations.Import"] = "Import",
                ["Operations.Export.Title"] = "Export Profile",
                ["Operations.Export.Select"] = "Select profile to export",
                ["Operations.Export.Destination"] = "Destination folder",
                ["Operations.Export.Browse"] = "Browse...",
                ["Operations.Export.Start"] = "Start Export",
                ["Operations.Export.AddQueue"] = "Add to Queue",
                ["Operations.Import.Title"] = "Import Profile",
                ["Operations.Import.Archive"] = "Archive file",
                ["Operations.Import.Target"] = "Target user",
                ["Operations.Import.Start"] = "Start Import",
                
                // Status
                ["Status.Ready"] = "Ready",
                ["Status.Working"] = "Working...",
                ["Status.Scanning"] = "Scanning profiles...",
                ["Status.Exporting"] = "Exporting {0}...",
                ["Status.Importing"] = "Importing to {0}...",
                ["Status.Complete"] = "Operation complete",
                ["Status.Error"] = "Error occurred",
                
                // Messages
                ["Message.Success"] = "Success",
                ["Message.Error"] = "Error",
                ["Message.Warning"] = "Warning",
                ["Message.Confirm"] = "Confirm",
                ["Message.ExportSuccess"] = "Profile exported successfully to:\n{0}",
                ["Message.ImportSuccess"] = "Profile imported successfully to '{0}'",
                ["Message.ExportFailed"] = "Export failed: {0}",
                ["Message.ImportFailed"] = "Import failed: {0}",
                ["Message.NoProfiles"] = "No profiles found",
                ["Message.SelectProfile"] = "Please select a profile",
                ["Message.SelectDestination"] = "Please select a destination folder",
                ["Message.SelectArchive"] = "Please select an archive file",
                
                // Settings
                ["Settings.Title"] = "Settings",
                ["Settings.Language"] = "Language",
                ["Settings.Theme"] = "Theme",
                ["Settings.Theme.System"] = "System Default",
                ["Settings.Theme.Light"] = "Light",
                ["Settings.Theme.Dark"] = "Dark",
                ["Settings.Compression"] = "Compression Level",
                ["Settings.Compression.Fast"] = "Fast",
                ["Settings.Compression.Normal"] = "Normal",
                ["Settings.Compression.Maximum"] = "Maximum",
                ["Settings.Save"] = "Save Settings",
                
                // Advanced Features
                ["Advanced.SmartFilter"] = "Smart Filter Analyzer",
                ["Advanced.SystemEssentials"] = "System Essentials",
                ["Advanced.DeadDisk"] = "Dead Disk Recovery",
                ["Advanced.P2PTransfer"] = "P2P Transfer",
                
                // Dead Disk Recovery
                ["DeadDisk.Title"] = "Dead Disk Recovery",
                ["DeadDisk.Description"] = "Recover user profiles from non-bootable Windows disks",
                ["DeadDisk.SelectDisk"] = "Select a disk to scan for profiles",
                ["DeadDisk.ScanningDisks"] = "Scanning for available disks...",
                ["DeadDisk.FoundDisks"] = "Found {0} disk(s)",
                ["DeadDisk.ScanningProfiles"] = "Scanning {0} for Windows profiles...",
                ["DeadDisk.FoundProfiles"] = "Found {0} profile(s) on {1}",
                ["DeadDisk.Exporting"] = "Exporting {0}...",
                ["DeadDisk.ExportSuccess"] = "Successfully exported {0}!",
                ["DeadDisk.ExportFailed"] = "Export failed",
                ["DeadDisk.SelectDestination"] = "Select export destination folder",
                ["DeadDisk.IncludeRegistry"] = "Include Registry (NTUSER.DAT)",
                ["DeadDisk.IncludeWiFi"] = "Include WiFi Profiles",
                ["DeadDisk.NoWindowsDetected"] = "No Windows installation detected",
                ["DeadDisk.WindowsDetected"] = "Windows detected",
                
                // Smart Filter
                ["SmartFilter.Title"] = "Smart Filter Analyzer",
                ["SmartFilter.Minimal"] = "Minimal",
                ["SmartFilter.Standard"] = "Standard",
                ["SmartFilter.Complete"] = "Complete",
                ["SmartFilter.NoCache"] = "No Cache",
                ["SmartFilter.TotalSize"] = "Total Size",
                ["SmartFilter.SelectedSize"] = "Selected Size",
                ["SmartFilter.SpaceSaved"] = "Space Saved",
                
                // System Essentials
                ["SystemEssentials.Title"] = "System Essentials",
                ["SystemEssentials.ProductKeys"] = "Product Keys",
                ["SystemEssentials.Drivers"] = "Drivers",
                ["SystemEssentials.AppXRepair"] = "Repair Windows Apps",
                ["SystemEssentials.ExportAll"] = "Export All Essentials"
            };

            // French
            _translations["fr"] = new Dictionary<string, string>
            {
                ["App.Title"] = "OpenWizz - Outil de Migration de Profils",
                ["Menu.Profiles"] = "Profils",
                ["Menu.Operations"] = "Opérations",
                ["Menu.Queue"] = "File d'attente",
                ["Menu.Advanced"] = "Avancé",
                ["Menu.Settings"] = "Paramètres",
                ["Profiles.Title"] = "Profils Utilisateurs",
                ["Profiles.Search"] = "Rechercher des profils...",
                ["Profiles.Refresh"] = "Actualiser",
                ["Operations.Export"] = "Exporter",
                ["Operations.Import"] = "Importer",
                ["Status.Ready"] = "Prêt",
                ["Status.Working"] = "En cours...",
                ["Status.Error"] = "Erreur",
                ["Settings.Language"] = "Langue",
                ["Settings.Theme"] = "Thème",
                ["Settings.Theme.System"] = "Système par défaut",
                ["Settings.Theme.Light"] = "Clair",
                ["Settings.Theme.Dark"] = "Sombre",
                ["Advanced.DeadDisk"] = "Récupération de Disque Mort",
                ["DeadDisk.Title"] = "Récupération de Disque Mort",
                ["DeadDisk.Description"] = "Récupérer les profils utilisateur à partir de disques Windows non amortrables",
                ["DeadDisk.SelectDisk"] = "Sélectionnez un disque à analyser",
                ["DeadDisk.ScanningDisks"] = "Recherche des disques disponibles...",
                ["DeadDisk.FoundDisks"] = "{0} disque(s) trouvé(s)",
                ["DeadDisk.ScanningProfiles"] = "Analyse de {0} pour les profils Windows...",
                ["DeadDisk.FoundProfiles"] = "Trouvé {0} profil(s) sur {1}",
                ["DeadDisk.Exporting"] = "Exportation de {0}...",
                ["DeadDisk.ExportSuccess"] = "{0} exporté avec succès!",
                ["DeadDisk.ExportFailed"] = "Échec de l'exportation",
                ["DeadDisk.SelectDestination"] = "Sélectionnez le dossier de destination de l'exportation",
                ["DeadDisk.IncludeRegistry"] = "Inclure le registre (NTUSER.DAT)",
                ["DeadDisk.IncludeWiFi"] = "Inclure les profils WiFi",
                ["DeadDisk.NoWindowsDetected"] = "Aucune installation Windows détectée",
                ["DeadDisk.WindowsDetected"] = "Windows détecté",
                
                // Smart Filter
                ["SmartFilter.Title"] = "Analyseur de Filtre Intelligent",
                ["SmartFilter.Minimal"] = "Minime",
                ["SmartFilter.Standard"] = "Standard",
                ["SmartFilter.Complete"] = "Complet",
                ["SmartFilter.NoCache"] = "Pas de Cache",
                ["SmartFilter.TotalSize"] = "Taille Totale",
                ["SmartFilter.SelectedSize"] = "Taille Sélectionnée",
                ["SmartFilter.SpaceSaved"] = "Espace Économisé",
                
                // System Essentials
                ["SystemEssentials.Title"] = "Essentiels du Système",
                ["SystemEssentials.ProductKeys"] = "Clés de Produit",
                ["SystemEssentials.Drivers"] = "Pilotes",
                ["SystemEssentials.AppXRepair"] = "Réparer les Applications Windows",
                ["SystemEssentials.ExportAll"] = "Tout Exporter"
            };

            // German
            _translations["de"] = new Dictionary<string, string>
            {
                ["App.Title"] = "OpenWizz - Profil-Migrationswerkzeug",
                ["Menu.Profiles"] = "Profile",
                ["Menu.Operations"] = "Operationen",
                ["Menu.Queue"] = "Warteschlange",
                ["Menu.Advanced"] = "Erweitert",
                ["Menu.Settings"] = "Einstellungen",
                ["Profiles.Title"] = "Benutzerprofile",
                ["Profiles.Search"] = "Profile suchen...",
                ["Profiles.Refresh"] = "Aktualisieren",
                ["Operations.Export"] = "Exportieren",
                ["Operations.Import"] = "Importieren",
                ["Status.Ready"] = "Bereit",
                ["Status.Working"] = "Arbeitet...",
                ["Status.Error"] = "Fehler",
                ["Settings.Language"] = "Sprache",
                ["Settings.Theme"] = "Design",
                ["Settings.Theme.System"] = "Systemstandard",
                ["Settings.Theme.Light"] = "Hell",
                ["Settings.Theme.Dark"] = "Dunkel",
                ["Advanced.DeadDisk"] = "Tote-Festplatte-Wiederherstellung",
                ["DeadDisk.Title"] = "Tote-Festplatte-Wiederherstellung",
                ["DeadDisk.Description"] = "Wiederherstellen von Benutzerprofilen von nicht startbaren Windows-Disketten",
                ["DeadDisk.SelectDisk"] = "Wählen Sie einen Datenträger zum Scannen",
                ["DeadDisk.ScanningDisks"] = "Scannen nach verfügbaren Datenträgern...",
                ["DeadDisk.FoundDisks"] = "Gefunden {0} Datenträger",
                ["DeadDisk.ScanningProfiles"] = "Scannen von {0} nach Windows-Profilen...",
                ["DeadDisk.FoundProfiles"] = "Gefunden {0} Profil(e) auf {1}",
                ["DeadDisk.Exporting"] = "Exportieren von {0}...",
                ["DeadDisk.ExportSuccess"] = "Erfolgreich exportiert {0}!",
                ["DeadDisk.ExportFailed"] = "Export fehlgeschlagen",
                ["DeadDisk.SelectDestination"] = "Zielordner für den Export auswählen",
                ["DeadDisk.IncludeRegistry"] = "Registrierung einbeziehen (NTUSER.DAT)",
                ["DeadDisk.IncludeWiFi"] = "WiFi-Profile einbeziehen",
                ["DeadDisk.NoWindowsDetected"] = "Keine Windows-Installation erkannt",
                ["DeadDisk.WindowsDetected"] = "Windows erkannt",
                
                // Smart Filter
                ["SmartFilter.Title"] = "Smart Filter Analyzer",
                ["SmartFilter.Minimal"] = "Minimal",
                ["SmartFilter.Standard"] = "Standard",
                ["SmartFilter.Complete"] = "Komplett",
                ["SmartFilter.NoCache"] = "Kein Cache",
                ["SmartFilter.TotalSize"] = "Gesamtgröße",
                ["SmartFilter.SelectedSize"] = "Ausgewählte Größe",
                ["SmartFilter.SpaceSaved"] = "Platz gespart",
                
                // System Essentials
                ["SystemEssentials.Title"] = "System Essentials",
                ["SystemEssentials.ProductKeys"] = "Produkt-Schlüssel",
                ["SystemEssentials.Drivers"] = "Treiber",
                ["SystemEssentials.AppXRepair"] = "Windows-Apps reparieren",
                ["SystemEssentials.ExportAll"] = "Alle Essenziellen exportieren"
            };

            // Spanish
            _translations["es"] = new Dictionary<string, string>
            {
                ["App.Title"] = "OpenWizz - Herramienta de Migración de Perfiles",
                ["Menu.Profiles"] = "Perfiles",
                ["Menu.Operations"] = "Operaciones",
                ["Menu.Queue"] = "Cola",
                ["Menu.Advanced"] = "Avanzado",
                ["Menu.Settings"] = "Configuración",
                ["Profiles.Title"] = "Perfiles de Usuario",
                ["Profiles.Search"] = "Buscar perfiles...",
                ["Profiles.Refresh"] = "Actualizar",
                ["Operations.Export"] = "Exportar",
                ["Operations.Import"] = "Importar",
                ["Status.Ready"] = "Listo",
                ["Status.Working"] = "En progreso...",
                ["Status.Error"] = "Error",
                ["Settings.Language"] = "Idioma",
                ["Settings.Theme"] = "Tema",
                ["Advanced.DeadDisk"] = "Recuperación de Disco Muerto",
                ["DeadDisk.Title"] = "Recuperación de Disco Muerto",
                ["DeadDisk.Description"] = "Recuperar perfiles de usuario de discos de Windows no iniciables",
                ["DeadDisk.SelectDisk"] = "Seleccione un disco para escanear",
                ["DeadDisk.ScanningDisks"] = "Escaneando discos disponibles...",
                ["DeadDisk.FoundDisks"] = "Encontrados {0} disco(s)",
                ["DeadDisk.ScanningProfiles"] = "Escaneando {0} en busca de perfiles de Windows...",
                ["DeadDisk.FoundProfiles"] = "Encontrado {0} perfil(es) en {1}",
                ["DeadDisk.Exporting"] = "Exportando {0}...",
                ["DeadDisk.ExportSuccess"] = "¡Exportación exitosa de {0}!",
                ["DeadDisk.ExportFailed"] = "Error en la exportación",
                ["DeadDisk.SelectDestination"] = "Seleccione la carpeta de destino para la exportación",
                ["DeadDisk.IncludeRegistry"] = "Incluir registro (NTUSER.DAT)",
                ["DeadDisk.IncludeWiFi"] = "Incluir perfiles de WiFi",
                ["DeadDisk.NoWindowsDetected"] = "No se detectó ninguna instalación de Windows",
                ["DeadDisk.WindowsDetected"] = "Windows detectado",
                
                // Smart Filter
                ["SmartFilter.Title"] = "Analizador de Filtro Inteligente",
                ["SmartFilter.Minimal"] = "Mínimo",
                ["SmartFilter.Standard"] = "Estándar",
                ["SmartFilter.Complete"] = "Completo",
                ["SmartFilter.NoCache"] = "Sin Caché",
                ["SmartFilter.TotalSize"] = "Tamaño Total",
                ["SmartFilter.SelectedSize"] = "Tamaño Seleccionado",
                ["SmartFilter.SpaceSaved"] = "Espacio Ahorrado",
                
                // System Essentials
                ["SystemEssentials.Title"] = "Esenciales del Sistema",
                ["SystemEssentials.ProductKeys"] = "Claves de Producto",
                ["SystemEssentials.Drivers"] = "Controladores",
                ["SystemEssentials.AppXRepair"] = "Reparar Apps de Windows",
                ["SystemEssentials.ExportAll"] = "Exportar Todos los Esenciales"
            };
        }

        private void LoadLanguageFiles()
        {
            if (!Directory.Exists(_localizationFolder))
                return;

            try
            {
                foreach (var file in Directory.GetFiles(_localizationFolder, "*.json"))
                {
                    var langCode = Path.GetFileNameWithoutExtension(file).ToLower();
                    var json = File.ReadAllText(file);
                    var translations = JsonSerializer.Deserialize<Dictionary<string, string>>(json);
                    
                    if (translations != null)
                    {
                        if (_translations.ContainsKey(langCode))
                        {
                            // Merge with existing
                            foreach (var kvp in translations)
                            {
                                _translations[langCode][kvp.Key] = kvp.Value;
                            }
                        }
                        else
                        {
                            _translations[langCode] = translations;
                        }
                    }
                }
            }
            catch
            {
                // Ignore errors loading external language files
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

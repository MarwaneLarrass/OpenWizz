using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using System;
using System.Diagnostics;
using System.Diagnostics.CodeAnalysis;
using System.IO;
using System.Text.Json;
using System.Windows;

namespace OpenWizz.UI.ViewModels
{
    public partial class SettingsViewModel : ObservableObject
    {
        private static readonly string SettingsPath = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
            "OpenWizz", "settings.json");

        // Export Settings
        [ObservableProperty]
        private bool _includeDocuments = true;

        [ObservableProperty]
        private bool _includeDesktop = true;

        [ObservableProperty]
        private bool _includeDownloads = true;

        [ObservableProperty]
        private bool _includePictures = true;

        [ObservableProperty]
        private bool _includeVideos = true;

        [ObservableProperty]
        private bool _includeMusic = true;

        [ObservableProperty]
        private bool _includeAppData = true;

        [ObservableProperty]
        private bool _includeRegistry = true;

        [ObservableProperty]
        private bool _compressOutput = true;

        // Import Settings
        [ObservableProperty]
        private bool _restoreDocuments = true;

        [ObservableProperty]
        private bool _restoreDesktop = true;

        [ObservableProperty]
        private bool _restoreDownloads = true;

        [ObservableProperty]
        private bool _restoreAppData = true;

        [ObservableProperty]
        private bool _restoreRegistry = false;

        [ObservableProperty]
        private bool _overwriteExisting = false;

        // UI Settings
        [ObservableProperty]
        private bool _showAdvancedOptions = false;

        [ObservableProperty]
        private bool _enableLogging = true;

        [ObservableProperty]
        private bool _autoRefreshProfiles = true;

        [ObservableProperty]
        private bool _showProgressDetails = true;

        [ObservableProperty]
        private string _logFilePath = string.Empty;

        public event Action? SettingsSaved;
        public event Action? SettingsCancelled;

        public SettingsViewModel()
        {
            LogFilePath = Path.Combine(
                Path.GetDirectoryName(System.Reflection.Assembly.GetExecutingAssembly().Location) ?? "",
                "openwizz.log");
            
            LoadSettings();
        }

        [RelayCommand]
        [UnconditionalSuppressMessage("Trimming", "IL2026:Members annotated with 'RequiresUnreferencedCodeAttribute' require dynamic access otherwise can break functionality when trimming application code", Justification = "SettingsData is a simple POCO with all properties preserved")]
        private void Save()
        {
            try
            {
                var dir = Path.GetDirectoryName(SettingsPath);
                if (!string.IsNullOrEmpty(dir) && !Directory.Exists(dir))
                {
                    Directory.CreateDirectory(dir);
                }

                var settings = new SettingsData
                {
                    IncludeDocuments = IncludeDocuments,
                    IncludeDesktop = IncludeDesktop,
                    IncludeDownloads = IncludeDownloads,
                    IncludePictures = IncludePictures,
                    IncludeVideos = IncludeVideos,
                    IncludeMusic = IncludeMusic,
                    IncludeAppData = IncludeAppData,
                    IncludeRegistry = IncludeRegistry,
                    CompressOutput = CompressOutput,
                    RestoreDocuments = RestoreDocuments,
                    RestoreDesktop = RestoreDesktop,
                    RestoreDownloads = RestoreDownloads,
                    RestoreAppData = RestoreAppData,
                    RestoreRegistry = RestoreRegistry,
                    OverwriteExisting = OverwriteExisting,
                    ShowAdvancedOptions = ShowAdvancedOptions,
                    EnableLogging = EnableLogging,
                    AutoRefreshProfiles = AutoRefreshProfiles,
                    ShowProgressDetails = ShowProgressDetails
                };

                var json = JsonSerializer.Serialize(settings, new JsonSerializerOptions { WriteIndented = true });
                File.WriteAllText(SettingsPath, json);

                SettingsSaved?.Invoke();
                MessageBox.Show("Settings saved successfully!", "Settings", MessageBoxButton.OK, MessageBoxImage.Information);
            }
            catch (Exception ex)
            {
                MessageBox.Show($"Failed to save settings: {ex.Message}", "Error", MessageBoxButton.OK, MessageBoxImage.Error);
            }
        }

        [RelayCommand]
        private void Reset()
        {
            IncludeDocuments = true;
            IncludeDesktop = true;
            IncludeDownloads = true;
            IncludePictures = true;
            IncludeVideos = true;
            IncludeMusic = true;
            IncludeAppData = true;
            IncludeRegistry = true;
            CompressOutput = true;

            RestoreDocuments = true;
            RestoreDesktop = true;
            RestoreDownloads = true;
            RestoreAppData = true;
            RestoreRegistry = false;
            OverwriteExisting = false;

            ShowAdvancedOptions = false;
            EnableLogging = true;
            AutoRefreshProfiles = true;
            ShowProgressDetails = true;
        }

        [RelayCommand]
        private void Cancel()
        {
            LoadSettings();
            SettingsCancelled?.Invoke();
        }

        [RelayCommand]
        private void OpenLogFolder()
        {
            try
            {
                var logDir = Path.GetDirectoryName(LogFilePath);
                if (!string.IsNullOrEmpty(logDir))
                {
                    if (!Directory.Exists(logDir))
                    {
                        Directory.CreateDirectory(logDir);
                    }
                    Process.Start("explorer.exe", logDir);
                }
            }
            catch (Exception ex)
            {
                MessageBox.Show($"Could not open log folder: {ex.Message}", "Error", MessageBoxButton.OK, MessageBoxImage.Error);
            }
        }

        [UnconditionalSuppressMessage("Trimming", "IL2026:Members annotated with 'RequiresUnreferencedCodeAttribute' require dynamic access otherwise can break functionality when trimming application code", Justification = "SettingsData is a simple POCO with all properties preserved")]
        private void LoadSettings()
        {
            try
            {
                if (File.Exists(SettingsPath))
                {
                    var json = File.ReadAllText(SettingsPath);
                    var settings = JsonSerializer.Deserialize<SettingsData>(json);
                    
                    if (settings != null)
                    {
                        IncludeDocuments = settings.IncludeDocuments;
                        IncludeDesktop = settings.IncludeDesktop;
                        IncludeDownloads = settings.IncludeDownloads;
                        IncludePictures = settings.IncludePictures;
                        IncludeVideos = settings.IncludeVideos;
                        IncludeMusic = settings.IncludeMusic;
                        IncludeAppData = settings.IncludeAppData;
                        IncludeRegistry = settings.IncludeRegistry;
                        CompressOutput = settings.CompressOutput;
                        RestoreDocuments = settings.RestoreDocuments;
                        RestoreDesktop = settings.RestoreDesktop;
                        RestoreDownloads = settings.RestoreDownloads;
                        RestoreAppData = settings.RestoreAppData;
                        RestoreRegistry = settings.RestoreRegistry;
                        OverwriteExisting = settings.OverwriteExisting;
                        ShowAdvancedOptions = settings.ShowAdvancedOptions;
                        EnableLogging = settings.EnableLogging;
                        AutoRefreshProfiles = settings.AutoRefreshProfiles;
                        ShowProgressDetails = settings.ShowProgressDetails;
                    }
                }
            }
            catch
            {
                // Use defaults if loading fails
            }
        }

        private class SettingsData
        {
            public bool IncludeDocuments { get; set; } = true;
            public bool IncludeDesktop { get; set; } = true;
            public bool IncludeDownloads { get; set; } = true;
            public bool IncludePictures { get; set; } = true;
            public bool IncludeVideos { get; set; } = true;
            public bool IncludeMusic { get; set; } = true;
            public bool IncludeAppData { get; set; } = true;
            public bool IncludeRegistry { get; set; } = true;
            public bool CompressOutput { get; set; } = true;
            public bool RestoreDocuments { get; set; } = true;
            public bool RestoreDesktop { get; set; } = true;
            public bool RestoreDownloads { get; set; } = true;
            public bool RestoreAppData { get; set; } = true;
            public bool RestoreRegistry { get; set; }
            public bool OverwriteExisting { get; set; }
            public bool ShowAdvancedOptions { get; set; }
            public bool EnableLogging { get; set; } = true;
            public bool AutoRefreshProfiles { get; set; } = true;
            public bool ShowProgressDetails { get; set; } = true;
        }
    }
}

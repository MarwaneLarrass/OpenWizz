// ============================================================================
// SettingsViewModel.cs - ViewModel implementation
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
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using OpenWizz.UI.Resources;
using OpenWizz.UI.Services;
using System;
using System.Collections.ObjectModel;
using System.Diagnostics;
using System.Diagnostics.CodeAnalysis;
using System.IO;
using System.Text.Json;
using System.Windows;
using OpenWizz.UI.Views;

namespace OpenWizz.UI.ViewModels
{
    public partial class SettingsViewModel : ObservableObject
    {
        private static readonly string SettingsPath = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
            "OpenWizz", "settings.json");

        private readonly LocalizationManager _loc = LocalizationManager.Instance;
        private readonly IThemeService _theme = ThemeService.Instance;

        // Language & Theme Settings - manually implemented to avoid source generator conflicts
        private string _selectedLanguageValue = "en";
        private string _selectedThemeValue = "System";

        public string SelectedLanguage
        {
            get => _selectedLanguageValue;
            set
            {
                if (SetProperty(ref _selectedLanguageValue, value) && !string.IsNullOrEmpty(value))
                {
                    _loc.SetCulture(value);
                }
            }
        }

        public string SelectedTheme
        {
            get => _selectedThemeValue;
            set
            {
                if (SetProperty(ref _selectedThemeValue, value) && !string.IsNullOrEmpty(value))
                {
                    var theme = value switch
                    {
                        "Light" => AppTheme.Light,
                        "Dark" => AppTheme.Dark,
                        _ => AppTheme.System
                    };
                    _theme.SetTheme(theme);
                }
            }
        }

        public ObservableCollection<LanguageOption> AvailableLanguages { get; } = new();
        public ObservableCollection<string> AvailableThemes { get; } = new() { "System", "Light", "Dark" };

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

        [ObservableProperty]
        private int _compressionLevel = 5;

        [ObservableProperty]
        private string _defaultExportPath = string.Empty;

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

        // Queue Settings
        [ObservableProperty]
        private bool _autoStartQueue = false;

        [ObservableProperty]
        private int _parallelOperations = 1;

        [ObservableProperty]
        private bool _notifyOnComplete = true;

        // Advanced Settings
        [ObservableProperty]
        private bool _useVss = true;

        [ObservableProperty]
        private bool _verifyAfterExport = true;

        [ObservableProperty]
        private bool _keepLogs = true;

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
            
            // Initialize available languages manually (RESX supports: en, de, es, fr)
            AvailableLanguages.Add(new LanguageOption("en", "English", "English"));
            AvailableLanguages.Add(new LanguageOption("de", "Deutsch", "German"));
            AvailableLanguages.Add(new LanguageOption("es", "Español", "Spanish"));
            AvailableLanguages.Add(new LanguageOption("fr", "Français", "French"));
            
            _selectedLanguageValue = _loc.CurrentCulture.TwoLetterISOLanguageName;
            _selectedThemeValue = _theme.CurrentTheme.ToString();
            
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
                    Language = SelectedLanguage,
                    Theme = SelectedTheme,
                    IncludeDocuments = IncludeDocuments,
                    IncludeDesktop = IncludeDesktop,
                    IncludeDownloads = IncludeDownloads,
                    IncludePictures = IncludePictures,
                    IncludeVideos = IncludeVideos,
                    IncludeMusic = IncludeMusic,
                    IncludeAppData = IncludeAppData,
                    IncludeRegistry = IncludeRegistry,
                    CompressOutput = CompressOutput,
                    CompressionLevel = CompressionLevel,
                    DefaultExportPath = DefaultExportPath,
                    RestoreDocuments = RestoreDocuments,
                    RestoreDesktop = RestoreDesktop,
                    RestoreDownloads = RestoreDownloads,
                    RestoreAppData = RestoreAppData,
                    RestoreRegistry = RestoreRegistry,
                    OverwriteExisting = OverwriteExisting,
                    AutoStartQueue = AutoStartQueue,
                    ParallelOperations = ParallelOperations,
                    NotifyOnComplete = NotifyOnComplete,
                    UseVss = UseVss,
                    VerifyAfterExport = VerifyAfterExport,
                    KeepLogs = KeepLogs,
                    ShowAdvancedOptions = ShowAdvancedOptions,
                    EnableLogging = EnableLogging,
                    AutoRefreshProfiles = AutoRefreshProfiles,
                    ShowProgressDetails = ShowProgressDetails
                };

                var json = JsonSerializer.Serialize(settings, new JsonSerializerOptions { WriteIndented = true });
                File.WriteAllText(SettingsPath, json);

                SettingsSaved?.Invoke();
                ThemedMessageBoxWindow.Show(_loc["Shared.Message_Success"], _loc["Settings.Settings_Title"], MessageBoxButton.OK, MessageBoxImage.Information);
            }
            catch (Exception ex)
            {
                ThemedMessageBoxWindow.Show($"{_loc["Shared.Message_Error"]}: {ex.Message}", _loc["Shared.Message_Error"], MessageBoxButton.OK, MessageBoxImage.Error);
            }
        }

        [RelayCommand]
        private void Reset()
        {
            SelectedLanguage = "en";
            SelectedTheme = "System";
            IncludeDocuments = true;
            IncludeDesktop = true;
            IncludeDownloads = true;
            IncludePictures = true;
            IncludeVideos = true;
            IncludeMusic = true;
            IncludeAppData = true;
            IncludeRegistry = true;
            CompressOutput = true;
            CompressionLevel = 5;
            DefaultExportPath = string.Empty;
            RestoreDocuments = true;
            RestoreDesktop = true;
            RestoreDownloads = true;
            RestoreAppData = true;
            RestoreRegistry = false;
            OverwriteExisting = false;
            AutoStartQueue = false;
            ParallelOperations = 1;
            NotifyOnComplete = true;
            UseVss = true;
            VerifyAfterExport = true;
            KeepLogs = true;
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
                ThemedMessageBoxWindow.Show($"{_loc["Shared.Message_Error"]}: {ex.Message}", _loc["Shared.Message_Error"], MessageBoxButton.OK, MessageBoxImage.Error);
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
                        _selectedLanguageValue = settings.Language ?? "en";
                        _selectedThemeValue = settings.Theme ?? "System";
                        IncludeDocuments = settings.IncludeDocuments;
                        IncludeDesktop = settings.IncludeDesktop;
                        IncludeDownloads = settings.IncludeDownloads;
                        IncludePictures = settings.IncludePictures;
                        IncludeVideos = settings.IncludeVideos;
                        IncludeMusic = settings.IncludeMusic;
                        IncludeAppData = settings.IncludeAppData;
                        IncludeRegistry = settings.IncludeRegistry;
                        CompressOutput = settings.CompressOutput;
                        CompressionLevel = settings.CompressionLevel;
                        DefaultExportPath = settings.DefaultExportPath ?? string.Empty;
                        RestoreDocuments = settings.RestoreDocuments;
                        RestoreDesktop = settings.RestoreDesktop;
                        RestoreDownloads = settings.RestoreDownloads;
                        RestoreAppData = settings.RestoreAppData;
                        RestoreRegistry = settings.RestoreRegistry;
                        OverwriteExisting = settings.OverwriteExisting;
                        AutoStartQueue = settings.AutoStartQueue;
                        ParallelOperations = settings.ParallelOperations;
                        NotifyOnComplete = settings.NotifyOnComplete;
                        UseVss = settings.UseVss;
                        VerifyAfterExport = settings.VerifyAfterExport;
                        KeepLogs = settings.KeepLogs;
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
            public string? Language { get; set; } = "en";
            public string? Theme { get; set; } = "System";
            public bool IncludeDocuments { get; set; } = true;
            public bool IncludeDesktop { get; set; } = true;
            public bool IncludeDownloads { get; set; } = true;
            public bool IncludePictures { get; set; } = true;
            public bool IncludeVideos { get; set; } = true;
            public bool IncludeMusic { get; set; } = true;
            public bool IncludeAppData { get; set; } = true;
            public bool IncludeRegistry { get; set; } = true;
            public bool CompressOutput { get; set; } = true;
            public int CompressionLevel { get; set; } = 5;
            public string? DefaultExportPath { get; set; }
            public bool RestoreDocuments { get; set; } = true;
            public bool RestoreDesktop { get; set; } = true;
            public bool RestoreDownloads { get; set; } = true;
            public bool RestoreAppData { get; set; } = true;
            public bool RestoreRegistry { get; set; }
            public bool OverwriteExisting { get; set; }
            public bool AutoStartQueue { get; set; }
            public int ParallelOperations { get; set; } = 1;
            public bool NotifyOnComplete { get; set; } = true;
            public bool UseVss { get; set; } = true;
            public bool VerifyAfterExport { get; set; } = true;
            public bool KeepLogs { get; set; } = true;
            public bool ShowAdvancedOptions { get; set; }
            public bool EnableLogging { get; set; } = true;
            public bool AutoRefreshProfiles { get; set; } = true;
            public bool ShowProgressDetails { get; set; } = true;
        }
    }

    /// <summary>
    /// Represents a language option for the settings UI
    /// </summary>
    public record LanguageOption(string Code, string NativeName, string EnglishName)
    {
        public string DisplayName => $"{NativeName} ({EnglishName})";
    }
}

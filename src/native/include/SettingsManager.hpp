// ============================================================================
// SettingsManager.hpp - Application Settings Management
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY, without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

#pragma once

#include <string>
#include "ProfileManager.hpp"

namespace MigrationTool {

    /// <summary>
    /// Global application settings
    /// </summary>
    struct ApplicationSettings {
        // Export settings with descriptions
        struct ExportSettings {
            bool includeDocuments = true;
            bool includeDesktop = true;
            bool includeDownloads = true;
            bool includePictures = true;
            bool includeVideos = true;
            bool includeMusic = true;
            bool includeAppData = true;
            bool includeRegistry = true;
            bool compressOutput = true;

            // Convert to ExportOptions
            ExportOptions ToExportOptions() const {
                ExportOptions opts;
                opts.includeDocuments = includeDocuments;
                opts.includeDesktop = includeDesktop;
                opts.includeDownloads = includeDownloads;
                opts.includePictures = includePictures;
                opts.includeVideos = includeVideos;
                opts.includeMusic = includeMusic;
                opts.includeAppData = includeAppData;
                opts.includeRegistry = includeRegistry;
                opts.compressOutput = compressOutput;
                return opts;
            }
        };

        struct ImportSettings {
            bool restoreDocuments = true;
            bool restoreDesktop = true;
            bool restoreDownloads = true;
            bool restoreAppData = true;
            bool restoreRegistry = false;  // Dangerous, off by default
            bool overwriteExisting = false;

            // Convert to ImportOptions
            ImportOptions ToImportOptions() const {
                ImportOptions opts;
                opts.restoreDocuments = restoreDocuments;
                opts.restoreDesktop = restoreDesktop;
                opts.restoreDownloads = restoreDownloads;
                opts.restoreAppData = restoreAppData;
                opts.restoreRegistry = restoreRegistry;
                opts.overwriteExisting = overwriteExisting;
                return opts;
            }
        };

        ExportSettings exportSettings;
        ImportSettings importSettings;

        // UI settings
        bool showAdvancedOptions = false;
        bool enableLogging = true;
        bool autoRefreshProfiles = true;
        bool showProgressDetails = true;
    };

    /// <summary>
    /// Manages application settings with persistence
    /// </summary>
    class SettingsManager {
    public:
        SettingsManager();
        ~SettingsManager();

        /// <summary>
        /// Get current settings
        /// </summary>
        const ApplicationSettings& GetSettings() const { return m_settings; }

        /// <summary>
        /// Update settings
        /// </summary>
        void SetSettings(const ApplicationSettings& settings);

        /// <summary>
        /// Get export settings
        /// </summary>
        const ApplicationSettings::ExportSettings& GetExportSettings() const {
            return m_settings.exportSettings;
        }

        /// <summary>
        /// Set export settings
        /// </summary>
        void SetExportSettings(const ApplicationSettings::ExportSettings& settings);

        /// <summary>
        /// Get import settings
        /// </summary>
        const ApplicationSettings::ImportSettings& GetImportSettings() const {
            return m_settings.importSettings;
        }

        /// <summary>
        /// Set import settings
        /// </summary>
        void SetImportSettings(const ApplicationSettings::ImportSettings& settings);

        /// <summary>
        /// Reset to defaults
        /// </summary>
        void ResetToDefaults();

        /// <summary>
        /// Save settings to file
        /// </summary>
        bool SaveSettings();

        /// <summary>
        /// Load settings from file
        /// </summary>
        bool LoadSettings();

        /// <summary>
        /// Get setting description
        /// </summary>
        static std::wstring GetExportSettingDescription(const std::wstring& settingName);
        static std::wstring GetImportSettingDescription(const std::wstring& settingName);

    private:
        ApplicationSettings m_settings;
        std::wstring m_settingsFilePath;

        void InitializeDefaults();
    };

    /// <summary>
    /// Setting descriptions for UI display
    /// </summary>
    namespace SettingDescriptions {
        // Export descriptions
        constexpr const wchar_t* DOCUMENTS = L"Include user's Documents folder (Word docs, PDFs, etc.)";
        constexpr const wchar_t* DESKTOP = L"Include Desktop files and shortcuts";
        constexpr const wchar_t* DOWNLOADS = L"Include Downloads folder";
        constexpr const wchar_t* PICTURES = L"Include Pictures folder (photos, images)";
        constexpr const wchar_t* VIDEOS = L"Include Videos folder (movies, recordings)";
        constexpr const wchar_t* MUSIC = L"Include Music folder (audio files, playlists)";
        constexpr const wchar_t* APPDATA = L"Include application data and settings (may be large)";
        constexpr const wchar_t* REGISTRY = L"Include user registry settings (NTUSER.DAT)";
        constexpr const wchar_t* COMPRESS = L"Compress output to ZIP archive (recommended)";
        constexpr const wchar_t* WIFI = L"WiFi profiles are always included automatically";

        // Import descriptions
        constexpr const wchar_t* RESTORE_DOCUMENTS = L"Restore Documents folder contents";
        constexpr const wchar_t* RESTORE_DESKTOP = L"Restore Desktop files and shortcuts";
        constexpr const wchar_t* RESTORE_DOWNLOADS = L"Restore Downloads folder";
        constexpr const wchar_t* RESTORE_APPDATA = L"Restore application data and settings";
        constexpr const wchar_t* RESTORE_REGISTRY = L"Restore registry settings (? May cause issues)";
        constexpr const wchar_t* OVERWRITE = L"Overwrite existing files if they already exist";
    }

} // namespace MigrationTool

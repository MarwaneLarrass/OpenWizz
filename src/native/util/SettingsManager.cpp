// ============================================================================
// SettingsManager.cpp - Application Settings Management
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

#include "../include/SettingsManager.hpp"
#include "../include/Logging.hpp"
#include <fstream>
#include <filesystem>
#include <Windows.h>

namespace MigrationTool {

    SettingsManager::SettingsManager() {
        // Get settings file path (in same directory as executable)
        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        
        std::filesystem::path settingsPath = std::filesystem::path(exePath).parent_path();
        settingsPath /= L"openwizz_settings.ini";
        m_settingsFilePath = settingsPath.wstring();

        InitializeDefaults();
        LoadSettings();
    }

    SettingsManager::~SettingsManager() {
        // Auto-save on exit
        SaveSettings();
    }

    void SettingsManager::InitializeDefaults() {
        m_settings = ApplicationSettings();
    }

    void SettingsManager::SetSettings(const ApplicationSettings& settings) {
        m_settings = settings;
    }

    void SettingsManager::SetExportSettings(const ApplicationSettings::ExportSettings& settings) {
        m_settings.exportSettings = settings;
    }

    void SettingsManager::SetImportSettings(const ApplicationSettings::ImportSettings& settings) {
        m_settings.importSettings = settings;
    }

    void SettingsManager::ResetToDefaults() {
        OwLog::Info(L"Resetting settings to defaults", L"Settings");
        InitializeDefaults();
    }

    bool SettingsManager::SaveSettings() {
        try {
            std::wofstream file(m_settingsFilePath);
            if (!file.is_open()) {
                OwLog::Warn(L"Could not save settings file", L"Settings");
                return false;
            }

            file << L"[Export]\n";
            file << L"IncludeDocuments=" << m_settings.exportSettings.includeDocuments << L"\n";
            file << L"IncludeDesktop=" << m_settings.exportSettings.includeDesktop << L"\n";
            file << L"IncludeDownloads=" << m_settings.exportSettings.includeDownloads << L"\n";
            file << L"IncludePictures=" << m_settings.exportSettings.includePictures << L"\n";
            file << L"IncludeVideos=" << m_settings.exportSettings.includeVideos << L"\n";
            file << L"IncludeMusic=" << m_settings.exportSettings.includeMusic << L"\n";
            file << L"IncludeAppData=" << m_settings.exportSettings.includeAppData << L"\n";
            file << L"IncludeRegistry=" << m_settings.exportSettings.includeRegistry << L"\n";
            file << L"CompressOutput=" << m_settings.exportSettings.compressOutput << L"\n";

            file << L"\n[Import]\n";
            file << L"RestoreDocuments=" << m_settings.importSettings.restoreDocuments << L"\n";
            file << L"RestoreDesktop=" << m_settings.importSettings.restoreDesktop << L"\n";
            file << L"RestoreDownloads=" << m_settings.importSettings.restoreDownloads << L"\n";
            file << L"RestoreAppData=" << m_settings.importSettings.restoreAppData << L"\n";
            file << L"RestoreRegistry=" << m_settings.importSettings.restoreRegistry << L"\n";
            file << L"OverwriteExisting=" << m_settings.importSettings.overwriteExisting << L"\n";

            file << L"\n[UI]\n";
            file << L"ShowAdvancedOptions=" << m_settings.showAdvancedOptions << L"\n";
            file << L"EnableLogging=" << m_settings.enableLogging << L"\n";
            file << L"AutoRefreshProfiles=" << m_settings.autoRefreshProfiles << L"\n";
            file << L"ShowProgressDetails=" << m_settings.showProgressDetails << L"\n";

            file.close();
            OwLog::Debug(L"Settings saved successfully", L"Settings");
            return true;
        }
        catch (const std::exception&) {
            OwLog::Error(L"Failed to save settings", L"Settings");
            return false;
        }
    }

    bool SettingsManager::LoadSettings() {
        try {
            if (!std::filesystem::exists(m_settingsFilePath)) {
                OwLog::Debug(L"Settings file not found, using defaults", L"Settings");
                return false;
            }

            std::wifstream file(m_settingsFilePath);
            if (!file.is_open()) {
                return false;
            }

            std::wstring line;
            std::wstring currentSection;

            while (std::getline(file, line)) {
                // Trim whitespace
                line.erase(0, line.find_first_not_of(L" \t\r\n"));
                line.erase(line.find_last_not_of(L" \t\r\n") + 1);

                if (line.empty() || line[0] == L';' || line[0] == L'#') continue;

                // Section header
                if (line[0] == L'[' && line[line.length() - 1] == L']') {
                    currentSection = line.substr(1, line.length() - 2);
                    continue;
                }

                // Key=Value pair
                size_t pos = line.find(L'=');
                if (pos == std::wstring::npos) continue;

                std::wstring key = line.substr(0, pos);
                std::wstring value = line.substr(pos + 1);

                bool boolValue = (value == L"1" || value == L"true" || value == L"True");

                if (currentSection == L"Export") {
                    if (key == L"IncludeDocuments") m_settings.exportSettings.includeDocuments = boolValue;
                    else if (key == L"IncludeDesktop") m_settings.exportSettings.includeDesktop = boolValue;
                    else if (key == L"IncludeDownloads") m_settings.exportSettings.includeDownloads = boolValue;
                    else if (key == L"IncludePictures") m_settings.exportSettings.includePictures = boolValue;
                    else if (key == L"IncludeVideos") m_settings.exportSettings.includeVideos = boolValue;
                    else if (key == L"IncludeMusic") m_settings.exportSettings.includeMusic = boolValue;
                    else if (key == L"IncludeAppData") m_settings.exportSettings.includeAppData = boolValue;
                    else if (key == L"IncludeRegistry") m_settings.exportSettings.includeRegistry = boolValue;
                    else if (key == L"CompressOutput") m_settings.exportSettings.compressOutput = boolValue;
                }
                else if (currentSection == L"Import") {
                    if (key == L"RestoreDocuments") m_settings.importSettings.restoreDocuments = boolValue;
                    else if (key == L"RestoreDesktop") m_settings.importSettings.restoreDesktop = boolValue;
                    else if (key == L"RestoreDownloads") m_settings.importSettings.restoreDownloads = boolValue;
                    else if (key == L"RestoreAppData") m_settings.importSettings.restoreAppData = boolValue;
                    else if (key == L"RestoreRegistry") m_settings.importSettings.restoreRegistry = boolValue;
                    else if (key == L"OverwriteExisting") m_settings.importSettings.overwriteExisting = boolValue;
                }
                else if (currentSection == L"UI") {
                    if (key == L"ShowAdvancedOptions") m_settings.showAdvancedOptions = boolValue;
                    else if (key == L"EnableLogging") m_settings.enableLogging = boolValue;
                    else if (key == L"AutoRefreshProfiles") m_settings.autoRefreshProfiles = boolValue;
                    else if (key == L"ShowProgressDetails") m_settings.showProgressDetails = boolValue;
                }
            }

            file.close();
            OwLog::Success(L"Settings loaded successfully", L"Settings");
            return true;
        }
        catch (const std::exception&) {
            OwLog::Warn(L"Failed to load settings, using defaults", L"Settings");
            return false;
        }
    }

    std::wstring SettingsManager::GetExportSettingDescription(const std::wstring& settingName) {
        if (settingName == L"Documents") return SettingDescriptions::DOCUMENTS;
        if (settingName == L"Desktop") return SettingDescriptions::DESKTOP;
        if (settingName == L"Downloads") return SettingDescriptions::DOWNLOADS;
        if (settingName == L"Pictures") return SettingDescriptions::PICTURES;
        if (settingName == L"Videos") return SettingDescriptions::VIDEOS;
        if (settingName == L"Music") return SettingDescriptions::MUSIC;
        if (settingName == L"AppData") return SettingDescriptions::APPDATA;
        if (settingName == L"Registry") return SettingDescriptions::REGISTRY;
        if (settingName == L"Compress") return SettingDescriptions::COMPRESS;
        if (settingName == L"WiFi") return SettingDescriptions::WIFI;
        return L"";
    }

    std::wstring SettingsManager::GetImportSettingDescription(const std::wstring& settingName) {
        if (settingName == L"Documents") return SettingDescriptions::RESTORE_DOCUMENTS;
        if (settingName == L"Desktop") return SettingDescriptions::RESTORE_DESKTOP;
        if (settingName == L"Downloads") return SettingDescriptions::RESTORE_DOWNLOADS;
        if (settingName == L"AppData") return SettingDescriptions::RESTORE_APPDATA;
        if (settingName == L"Registry") return SettingDescriptions::RESTORE_REGISTRY;
        if (settingName == L"Overwrite") return SettingDescriptions::OVERWRITE;
        return L"";
    }

} // namespace MigrationTool

// ============================================================================
// ImportPresets.cpp
// Implementation of import preset configurations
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

#include "../include/ImportPresets.hpp"

namespace OpenWizz {
namespace UI {

// ============================================================================
// Essential Preset
// Purpose: Minimal backup for quick user data migration
// Includes: Documents, Desktop, Favorites, AppData (Roaming/Local), WiFi
// Excludes: Downloads, Media files, LocalLow, Registry
// ============================================================================
ImportPresetConfig ImportPresetManager::GetEssentialConfig() noexcept {
    ImportPresetConfig config;
    config.documents = true;
    config.desktop = true;
    config.downloads = false;
    config.pictures = false;
    config.videos = false;
    config.music = false;
    config.favorites = true;
    config.appdata_roaming = true;
    config.appdata_local = true;
    config.appdata_localow = false;
    config.registry = false;
    config.wifi = true;
    return config;
}

ImportPresetConfig ImportPresetManager::GetQuickConfig() noexcept {
    ImportPresetConfig config;
    config.documents = true;
    config.desktop = true;
    config.downloads = true;
    config.pictures = false;
    config.videos = false;
    config.music = false;
    config.favorites = true;
    config.appdata_roaming = true;
    config.appdata_local = true;
    config.appdata_localow = true;
    config.registry = false;
    config.wifi = true;
    return config;
}

ImportPresetConfig ImportPresetManager::GetCompleteConfig() noexcept {
    ImportPresetConfig config;
    config.documents = true;
    config.desktop = true;
    config.downloads = true;
    config.pictures = true;
    config.videos = true;
    config.music = true;
    config.favorites = true;
    config.appdata_roaming = true;
    config.appdata_local = true;
    config.appdata_localow = true;
    config.registry = true;
    config.wifi = true;
    return config;
}

void ImportPresetManager::ApplyConfig(const ImportPresetConfig& config, const std::string& preset_name) {
    config.ApplyToUI([this](const std::string& name, bool checked) {
        ui_bridge_->SetCheckBox(name, checked);
    });
    const auto preset_localized = ui_bridge_->Localize("Import.Presets." + preset_name);
    const auto status_message = ui_bridge_->Localize("Status.PresetApplied", preset_localized);
    ui_bridge_->SetStatus(status_message, false);
}

void ImportPresetManager::ApplyEssentialPreset() {
    ApplyConfig(GetEssentialConfig(), "Essential");
}

void ImportPresetManager::ApplyQuickPreset() {
    ApplyConfig(GetQuickConfig(), "Quick");
}

void ImportPresetManager::ApplyCompletePreset() {
    ApplyConfig(GetCompleteConfig(), "Complete");
}

} // namespace UI
} // namespace OpenWizz

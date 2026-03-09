// ============================================================================
// ImportPresets.hpp - Import Preset Definitions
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
#include <functional>
#include <memory>

namespace OpenWizz {
namespace UI {

struct ImportPresetConfig {
// User Folders
bool documents{false};        // Documents folder
bool desktop{false};          // Desktop folder
bool downloads{false};        // Downloads folder
bool pictures{false};         // Pictures/Photos
bool videos{false};           // Videos
bool music{false};            // Music
bool favorites{false};        // Browser favorites/bookmarks
    
// AppData Folders
bool appdata_roaming{false};  // %AppData%\Roaming
bool appdata_local{false};    // %AppData%\Local
bool appdata_localow{false};  // %AppData%\LocalLow
    
// System Settings
bool registry{false};         // Windows Registry hives
bool wifi{false};             // WiFi profiles and passwords
    
/// <summary>
/// Applies all configuration settings to the UI via a callback function.
/// Uses template metaprogramming for zero-cost abstraction (inlined at compile-time).
/// </summary>
/// <param name="set_checkbox_func">Callback function to set checkbox state</param>
template<typename Func>
void ApplyToUI(Func&& set_checkbox_func) const {
        set_checkbox_func("ImportDocumentsCheck", documents);
        set_checkbox_func("ImportDesktopCheck", desktop);
        set_checkbox_func("ImportDownloadsCheck", downloads);
        set_checkbox_func("ImportPicturesCheck", pictures);
        set_checkbox_func("ImportVideosCheck", videos);
        set_checkbox_func("ImportMusicCheck", music);
        set_checkbox_func("ImportFavoritesCheck", favorites);
        set_checkbox_func("ImportAppDataRoamingCheck", appdata_roaming);
        set_checkbox_func("ImportAppDataLocalCheck", appdata_local);
        set_checkbox_func("ImportAppDataLocalLowCheck", appdata_localow);
        set_checkbox_func("ImportRegistryCheck", registry);
        set_checkbox_func("ImportWiFiCheck", wifi);
    }
};

class IUIBridge {
public:
    virtual ~IUIBridge() = default;
    virtual void SetCheckBox(const std::string& name, bool checked) = 0;
    virtual void SetStatus(const std::string& message, bool is_error) = 0;
    virtual std::string Localize(const std::string& key) const = 0;
    virtual std::string Localize(const std::string& key, const std::string& arg) const = 0;
};

class ImportPresetManager {
public:
    explicit ImportPresetManager(std::shared_ptr<IUIBridge> ui_bridge)
        : ui_bridge_(std::move(ui_bridge)) {}
    
    ImportPresetManager(const ImportPresetManager&) = delete;
    ImportPresetManager& operator=(const ImportPresetManager&) = delete;
    ImportPresetManager(ImportPresetManager&&) noexcept = default;
    ImportPresetManager& operator=(ImportPresetManager&&) noexcept = default;
    ~ImportPresetManager() = default;
    
    void ApplyEssentialPreset();
    void ApplyQuickPreset();
    void ApplyCompletePreset();
    
    [[nodiscard]] static ImportPresetConfig GetEssentialConfig() noexcept;
    [[nodiscard]] static ImportPresetConfig GetQuickConfig() noexcept;
    [[nodiscard]] static ImportPresetConfig GetCompleteConfig() noexcept;
    
private:
    void ApplyConfig(const ImportPresetConfig& config, const std::string& preset_name);
    std::shared_ptr<IUIBridge> ui_bridge_;
};

} // namespace UI
} // namespace OpenWizz

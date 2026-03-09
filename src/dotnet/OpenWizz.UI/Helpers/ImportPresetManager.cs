// ============================================================================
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
namespace OpenWizz.UI;

public sealed class ImportPresetConfig
{
    public bool Documents { get; set; }
    public bool Desktop { get; set; }
    public bool Downloads { get; set; }
    public bool Pictures { get; set; }
    public bool Videos { get; set; }
    public bool Music { get; set; }
    public bool Favorites { get; set; }
    public bool AppDataRoaming { get; set; }
    public bool AppDataLocal { get; set; }
    public bool AppDataLocalLow { get; set; }
    public bool Registry { get; set; }
    public bool WiFi { get; set; }
}

public interface IUIBridge
{
    void SetCheckBox(string name, bool checked_);
    void SetStatus(string message, bool isError);
    string Localize(string key);
    string Localize(string key, string arg);
}

public sealed class ImportPresetManager
{
    private readonly IUIBridge _bridge;

    public ImportPresetManager(IUIBridge bridge)
    {
        _bridge = bridge ?? throw new ArgumentNullException(nameof(bridge));
    }

    public void ApplyEssentialPreset() => ApplyConfig(GetEssentialConfig(), "Essential");
    public void ApplyQuickPreset() => ApplyConfig(GetQuickConfig(), "Quick");
    public void ApplyCompletePreset() => ApplyConfig(GetCompleteConfig(), "Complete");

    public static ImportPresetConfig GetEssentialConfig() => new()
    {
        Documents = true,
        Desktop = true,
        Downloads = false,
        Pictures = false,
        Videos = false,
        Music = false,
        Favorites = true,
        AppDataRoaming = true,
        AppDataLocal = true,
        AppDataLocalLow = false,
        Registry = false,
        WiFi = true
    };

    public static ImportPresetConfig GetQuickConfig() => new()
    {
        Documents = true,
        Desktop = true,
        Downloads = true,
        Pictures = false,
        Videos = false,
        Music = false,
        Favorites = true,
        AppDataRoaming = true,
        AppDataLocal = true,
        AppDataLocalLow = true,
        Registry = false,
        WiFi = true
    };

    public static ImportPresetConfig GetCompleteConfig() => new()
    {
        Documents = true,
        Desktop = true,
        Downloads = true,
        Pictures = true,
        Videos = true,
        Music = true,
        Favorites = true,
        AppDataRoaming = true,
        AppDataLocal = true,
        AppDataLocalLow = true,
        Registry = true,
        WiFi = true
    };

    /// <summary>
    /// Applies configuration to UI and updates status message.
    /// </summary>
    private void ApplyConfig(ImportPresetConfig config, string presetName)
    {
        // Apply all checkbox states
        _bridge.SetCheckBox("ImportDocumentsCheck", config.Documents);
        _bridge.SetCheckBox("ImportDesktopCheck", config.Desktop);
        _bridge.SetCheckBox("ImportDownloadsCheck", config.Downloads);
        _bridge.SetCheckBox("ImportPicturesCheck", config.Pictures);
        _bridge.SetCheckBox("ImportVideosCheck", config.Videos);
        _bridge.SetCheckBox("ImportMusicCheck", config.Music);
        _bridge.SetCheckBox("ImportFavoritesCheck", config.Favorites);
        _bridge.SetCheckBox("ImportAppDataRoamingCheck", config.AppDataRoaming);
        _bridge.SetCheckBox("ImportAppDataLocalCheck", config.AppDataLocal);
        _bridge.SetCheckBox("ImportAppDataLocalLowCheck", config.AppDataLocalLow);
        _bridge.SetCheckBox("ImportRegistryCheck", config.Registry);
        _bridge.SetCheckBox("ImportWiFiCheck", config.WiFi);

        var presetLocalized = _bridge.Localize($"Import.Presets.{presetName}");
        var statusMessage = _bridge.Localize("Status.PresetApplied", presetLocalized);
        _bridge.SetStatus(statusMessage, false);
    }
}

// ============================================================================
// MainWindow.Import.Presets.cs
// Import presets functionality for MainWindow (partial class)
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

using System.Windows;

namespace OpenWizz.UI;

public partial class MainWindow
{
    #region Import Presets

    private void ApplyEssentialPreset_Click(object sender, RoutedEventArgs e)
    {
        // Essential preset: Documents, Desktop, AppData only
        SetCheckBox("ImportDocumentsCheck", true);
        SetCheckBox("ImportDesktopCheck", true);
        SetCheckBox("ImportDownloadsCheck", false);
        SetCheckBox("ImportPicturesCheck", false);
        SetCheckBox("ImportVideosCheck", false);
        SetCheckBox("ImportMusicCheck", false);
        SetCheckBox("ImportFavoritesCheck", true);
        
        SetCheckBox("ImportAppDataRoamingCheck", true);
        SetCheckBox("ImportAppDataLocalCheck", true);
        SetCheckBox("ImportAppDataLocalLowCheck", false);
        
        SetCheckBox("ImportRegistryCheck", false);
        SetCheckBox("ImportWiFiCheck", true);
        
        SetStatus(L("Status.PresetApplied", L("Import.Presets.Essential")), false);
    }

    private void ApplyQuickPreset_Click(object sender, RoutedEventArgs e)
    {
        // Quick preset: Essential folders without media
        SetCheckBox("ImportDocumentsCheck", true);
        SetCheckBox("ImportDesktopCheck", true);
        SetCheckBox("ImportDownloadsCheck", true);
        SetCheckBox("ImportPicturesCheck", false);
        SetCheckBox("ImportVideosCheck", false);
        SetCheckBox("ImportMusicCheck", false);
        SetCheckBox("ImportFavoritesCheck", true);
        
        SetCheckBox("ImportAppDataRoamingCheck", true);
        SetCheckBox("ImportAppDataLocalCheck", true);
        SetCheckBox("ImportAppDataLocalLowCheck", true);
        
        SetCheckBox("ImportRegistryCheck", false);
        SetCheckBox("ImportWiFiCheck", true);
        
        SetStatus(L("Status.PresetApplied", L("Import.Presets.Quick")), false);
    }

    private void ApplyCompletePreset_Click(object sender, RoutedEventArgs e)
    {
        // Complete preset: Everything including registry
        SetCheckBox("ImportDocumentsCheck", true);
        SetCheckBox("ImportDesktopCheck", true);
        SetCheckBox("ImportDownloadsCheck", true);
        SetCheckBox("ImportPicturesCheck", true);
        SetCheckBox("ImportVideosCheck", true);
        SetCheckBox("ImportMusicCheck", true);
        SetCheckBox("ImportFavoritesCheck", true);
        
        SetCheckBox("ImportAppDataRoamingCheck", true);
        SetCheckBox("ImportAppDataLocalCheck", true);
        SetCheckBox("ImportAppDataLocalLowCheck", true);
        
        SetCheckBox("ImportRegistryCheck", true);
        SetCheckBox("ImportWiFiCheck", true);
        
        SetStatus(L("Status.PresetApplied", L("Import.Presets.Complete")), false);
    }

    #endregion
}

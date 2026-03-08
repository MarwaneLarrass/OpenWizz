// ============================================================================
// MainWindow.Import.Presets.cs
// Import presets functionality for MainWindow (partial class)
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

using System.Windows;

namespace OpenWizz.UI;

/// <summary>
/// Partial class implementing IUIBridge interface for preset management.
/// Connects the ImportPresetManager to the MainWindow UI.
/// </summary>
public partial class MainWindow : IUIBridge
{
    private ImportPresetManager? _presetManager;

    /// <summary>
    /// Initializes the preset manager with this window as the UI bridge.
    /// Called during window initialization.
    /// </summary>
    private void InitializePresetManager()
    {
        _presetManager = new ImportPresetManager(this);
    }

    #region IUIBridge Implementation

    /// <summary>Sets checkbox state via SetCheckBox helper method.</summary>
    void IUIBridge.SetCheckBox(string name, bool checked_)
    {
        SetCheckBox(name, checked_);
    }

    /// <summary>Updates status message via SetStatus helper method.</summary>
    void IUIBridge.SetStatus(string message, bool isError)
    {
        SetStatus(message, isError);
    }

    /// <summary>Localizes resource string via L helper method.</summary>
    string IUIBridge.Localize(string key)
    {
        return L(key);
    }

    /// <summary>Localizes resource string with argument via L helper method.</summary>
    string IUIBridge.Localize(string key, string arg)
    {
        return L(key, arg);
    }

    #endregion

    #region Preset Button Event Handlers

    /// <summary>
    /// Handles Essential Preset button click.
    /// Applies minimal backup configuration (Documents, Desktop, AppData only).
    /// </summary>
    private void ApplyEssentialPreset_Click(object sender, RoutedEventArgs e)
    {
        _presetManager?.ApplyEssentialPreset();
    }

    /// <summary>
    /// Handles Quick Preset button click.
    /// Applies balanced configuration (Essential + Downloads, no media).
    /// </summary>
    private void ApplyQuickPreset_Click(object sender, RoutedEventArgs e)
    {
        _presetManager?.ApplyQuickPreset();
    }

    /// <summary>
    /// Handles Complete Preset button click.
    /// Applies full backup configuration (everything including media and registry).
    /// </summary>
    private void ApplyCompletePreset_Click(object sender, RoutedEventArgs e)
    {
        _presetManager?.ApplyCompletePreset();
    }

    #endregion
}


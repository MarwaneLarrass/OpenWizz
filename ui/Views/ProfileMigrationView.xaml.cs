/*
    Copyright (C) 2026 Sartome

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

using System.Windows.Controls;
using OpenWizz.UI.ViewModels;
using WinForms = System.Windows.Forms;

namespace OpenWizz.UI.Views;

/// <summary>
/// Code-behind for <see cref="ProfileMigrationView"/>.
/// All business logic lives in <see cref="ProfileMigrationViewModel"/>.
/// This file only handles non-bindable interactions (folder picker).
/// </summary>
public partial class ProfileMigrationView : UserControl
{
    public ProfileMigrationView()
    {
        InitializeComponent();
    }

    /// <summary>
    /// Opens a folder-browser dialog and sets the SourceProfilePath on the ViewModel.
    /// </summary>
    private void BrowseProfilePath_Click(object sender, System.Windows.RoutedEventArgs e)
    {
        using var dlg = new WinForms.FolderBrowserDialog
        {
            Description = "Select the existing user profile folder",
            UseDescriptionForTitle = true,
            ShowNewFolderButton = false
        };

        if (dlg.ShowDialog() == WinForms.DialogResult.OK &&
            DataContext is ProfileMigrationViewModel vm)
        {
            vm.SourceProfilePath = dlg.SelectedPath;
        }
    }
}

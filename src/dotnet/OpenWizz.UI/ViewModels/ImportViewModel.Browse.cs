// ============================================================================
// ImportViewModel.Browse.cs - File and folder browsing operations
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

using System;
using System.IO;
using CommunityToolkit.Mvvm.Input;
using OpenWizz.UI.Helpers;

namespace OpenWizz.UI.ViewModels;

public partial class ImportViewModel
{
    [RelayCommand]
    private void BrowseArchive()
    {
        // Smart detection: if current path is a folder, assume user wants folders
        bool currentPathIsFolder = !string.IsNullOrEmpty(ArchivePath) &&
                                   Directory.Exists(ArchivePath);

        // If Shift key is held, force showing the choice dialog
        bool forceChoice = System.Windows.Input.Keyboard.IsKeyDown(System.Windows.Input.Key.LeftShift) ||
                           System.Windows.Input.Keyboard.IsKeyDown(System.Windows.Input.Key.RightShift);

        if (forceChoice)
        {
            ShowBrowseChoice();
            return;
        }

        if (currentPathIsFolder)
        {
            BrowseForFolder();
        }
        else
        {
            ShowBrowseChoice();
        }
    }

    /// <summary>
    /// Shows dialog to choose between folder and file selection.
    /// </summary>
    private void ShowBrowseChoice()
    {
        var choice = _dialogService.ShowConfirmation(
            "What would you like to select?\n\n" +
            "YES = Folder (.wizz profile folder)\n" +
            "NO = File (.zip or .7z archive)\n\n" +
            "Tip: Hold Shift while clicking Browse to always see this dialog.",
            "Select Archive Type");

        if (choice)
        {
            BrowseForFolder();
        }
        else
        {
            BrowseForFile();
        }
    }

    /// <summary>
    /// Opens folder browser for .wizz folders.
    /// </summary>
    private void BrowseForFolder()
    {
        var folderDialog = new System.Windows.Forms.FolderBrowserDialog
        {
            Description = "Select a profile folder (.wizz folder or any directory containing profile data)",
            ShowNewFolderButton = false,
            SelectedPath = GetInitialFolderPath()
        };

        if (folderDialog.ShowDialog() != System.Windows.Forms.DialogResult.OK)
        {
            return;
        }

        string selectedPath = folderDialog.SelectedPath;

        if (!Directory.Exists(selectedPath))
        {
            return;
        }

        if (!ArchiveValidationHelper.IsValidProfileFolder(selectedPath))
        {
            var confirm = _dialogService.ShowConfirmation(
                $"The selected folder does not appear to contain profile data.\n\n" +
                $"Selected: {selectedPath}\n\n" +
                $"Expected:\n" +
                $"  - Folder ending with .wizz, OR\n" +
                $"  - Contains profile.json/manifest.json, OR\n" +
                $"  - Contains NTUSER.DAT\n\n" +
                $"Use this folder anyway?",
                "Profile Validation Warning");

            if (!confirm)
            {
                StatusText = "Folder selection cancelled - not a valid profile folder";
                return;
            }
        }

        ArchivePath = selectedPath;
        StatusText = $"Selected folder: {Path.GetFileName(selectedPath)}";
    }

    /// <summary>
    /// Opens file browser for compressed archives.
    /// </summary>
    private void BrowseForFile()
    {
        var fileDialog = new Microsoft.Win32.OpenFileDialog
        {
            Title = "Select compressed profile archive",
            Filter = "Compressed Archives (*.zip;*.7z)|*.zip;*.7z;*.wizz.zip;*.wizz.7z|All Files (*.*)|*.*",
            CheckFileExists = true,
            CheckPathExists = true,
            InitialDirectory = GetInitialFilePath()
        };

        if (fileDialog.ShowDialog() == true)
        {
            ArchivePath = fileDialog.FileName;
            StatusText = $"Selected file: {Path.GetFileName(fileDialog.FileName)}";
        }
    }

    /// <summary>
    /// Gets the initial folder path for the folder browser.
    /// </summary>
    private string GetInitialFolderPath()
    {
        if (!string.IsNullOrEmpty(ArchivePath) && Directory.Exists(ArchivePath))
        {
            return ArchivePath;
        }

        return Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
    }

    /// <summary>
    /// Gets the initial directory for the file browser.
    /// </summary>
    private string GetInitialFilePath()
    {
        if (!string.IsNullOrEmpty(ArchivePath) && File.Exists(ArchivePath))
        {
            return Path.GetDirectoryName(ArchivePath) ?? 
                   Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
        }

        return Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
    }

    [RelayCommand]
    private void RefreshDomains()
    {
        LoadAvailableDomains();
        StatusText = "Available domains refreshed.";
    }

    [RelayCommand]
    private void RefreshUsers()
    {
        LoadAvailableUsers();
        StatusText = "User list refreshed.";
    }
}

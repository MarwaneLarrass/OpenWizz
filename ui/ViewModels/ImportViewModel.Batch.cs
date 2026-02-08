// ============================================================================
// ImportViewModel.Batch.cs - Batch import operations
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
using System.Linq;
using System.Threading.Tasks;
using CommunityToolkit.Mvvm.Input;
using OpenWizz.UI.Helpers;

namespace OpenWizz.UI.ViewModels;

public partial class ImportViewModel
{
    [RelayCommand]
    private void AddBatchFile()
    {
        var choice = _dialogService.ShowConfirmation(
            "What would you like to add?\n\n" +
            "YES = Folders (add one .wizz folder at a time)\n" +
            "NO = Files (select multiple .zip/.7z files)\n\n" +
            "For multiple folders, add them one by one.",
            "Batch Import Type");

        if (choice)
        {
            AddBatchFolder();
        }
        else
        {
            AddBatchFiles();
        }
    }

    /// <summary>
    /// Adds a single folder to the batch queue.
    /// </summary>
    private void AddBatchFolder()
    {
        var folderDialog = new System.Windows.Forms.FolderBrowserDialog
        {
            Description = "Select a profile folder to add to batch queue",
            ShowNewFolderButton = false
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
            _dialogService.ShowWarning(
                $"The selected folder does not appear to contain profile data:\n{selectedPath}\n\n" +
                $"Batch import requires valid profile folders ending with .wizz or containing profile.json/NTUSER.DAT.");
            return;
        }

        if (BatchArchiveFiles.Contains(selectedPath))
        {
            StatusText = "Folder already in batch queue.";
            return;
        }

        BatchArchiveFiles.Add(selectedPath);
        StatusText = $"{BatchArchiveFiles.Count} items in batch queue.";
    }

    /// <summary>
    /// Adds multiple archive files to the batch queue.
    /// </summary>
    private void AddBatchFiles()
    {
        var fileDialog = new Microsoft.Win32.OpenFileDialog
        {
            Title = "Select compressed archive files for batch import",
            Filter = "Compressed Archives (*.zip;*.7z)|*.zip;*.7z;*.wizz.zip;*.wizz.7z|All Files (*.*)|*.*",
            Multiselect = true,
            CheckFileExists = true,
            CheckPathExists = true
        };

        if (fileDialog.ShowDialog() != true)
        {
            return;
        }

        int added = 0;
        foreach (var file in fileDialog.FileNames)
        {
            if (File.Exists(file) && !BatchArchiveFiles.Contains(file))
            {
                BatchArchiveFiles.Add(file);
                added++;
            }
        }

        StatusText = added > 0
            ? $"Added {added} files. Total: {BatchArchiveFiles.Count} items in batch queue."
            : $"{BatchArchiveFiles.Count} items in batch queue (no new files added).";
    }

    [RelayCommand]
    private void RemoveBatchFile(string filePath)
    {
        BatchArchiveFiles.Remove(filePath);
        StatusText = $"{BatchArchiveFiles.Count} files in batch queue.";
    }

    [RelayCommand]
    private void ClearBatchFiles()
    {
        if (BatchArchiveFiles.Count > 0 && 
            _dialogService.ShowConfirmation($"Clear all {BatchArchiveFiles.Count} files from batch queue?"))
        {
            BatchArchiveFiles.Clear();
            StatusText = "Batch queue cleared.";
        }
    }

    /// <summary>
    /// Processes all items in the batch import queue.
    /// </summary>
    private async Task ProcessBatchImportNow()
    {
        int totalFiles = BatchArchiveFiles.Count;
        int completed = 0;
        int failed = 0;

        StatusText = $"Batch import: Processing {totalFiles} archives...";

        foreach (var archiveFile in BatchArchiveFiles.ToList())
        {
            try
            {
                // Check if archive exists (file or folder)
                if (!ArchiveValidationHelper.ArchiveExists(archiveFile))
                {
                    failed++;
                    continue;
                }

                // Prompt for password for each encrypted archive
                string? password = PromptForPassword(archiveFile);
                if (password == null)
                {
                    // User cancelled - skip this file
                    failed++;
                    continue;
                }

                StatusText = $"Processing {Path.GetFileName(archiveFile)} ({completed + 1}/{totalFiles})...";

                var progressReporter = new Progress<int>(value =>
                {
                    int overallProgress = ((completed * 100) + value) / totalFiles;
                    Progress = overallProgress;
                });

                var archiveSize = ArchiveValidationHelper.GetArchiveSize(archiveFile);
                var result = await _queueManager!.ImportNow(
                    archiveFile,
                    TargetUser,
                    archiveSize,
                    null,
                    progressReporter,
                    password);

                // Clear password after use
                AdvancedSecurityService.ClearFromMemory(ref password);

                if (result.Success)
                {
                    completed++;
                }
                else
                {
                    failed++;
                }
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Batch import error for {archiveFile}: {ex.Message}");
                failed++;
            }
        }

        Progress = 100;
        StatusText = $"Batch import completed: {completed} succeeded, {failed} failed.";
        _dialogService.ShowInfo($"Batch import finished.\n\nSuccessful: {completed}\nFailed: {failed}");
    }
}

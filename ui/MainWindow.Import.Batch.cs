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

using System.IO;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using Microsoft.Win32;
using OpenWizz.UI.Models;
using OpenWizz.UI.Views;

namespace OpenWizz.UI;

public partial class MainWindow
{
    #region Import Batch Files

    private void AddBatchFile_Click(object sender, RoutedEventArgs e)
    {
        var dialog = new OpenFileDialog
        {
            Title = L("Dialog.SelectArchive"),
            Filter = Helpers.ArchiveSettings.FileFilter,
            Multiselect = true,
            CheckFileExists = true
        };

        if (dialog.ShowDialog() == true)
        {
            foreach (var file in dialog.FileNames.Where(f => 
                _batchEntries.All(entry => entry.FilePath != f)))
            {
                _batchEntries.Add(new BatchImportEntry
                {
                    FilePath = file,
                    TargetUsername = BatchImportEntry.DeriveUsername(file)
                });
            }

            UpdateBatchUI();
        }
    }

    private void RemoveBatchFile_Click(object sender, RoutedEventArgs e)
    {
        if (sender is Button button && button.Tag is string filePath)
        {
            var entry = _batchEntries.FirstOrDefault(e => e.FilePath == filePath);
            if (entry is not null)
            {
                _batchEntries.Remove(entry);
            }

            UpdateBatchUI();
        }
    }

    private void ClearBatchFiles_Click(object sender, RoutedEventArgs e)
    {
        if (_batchEntries.Count > 0)
        {
            var result = ThemedMessageBoxWindow.Show(
                L("Message.ClearPending", _batchEntries.Count),
                L("Message.Confirm"),
                MessageBoxButton.YesNo,
                MessageBoxImage.Question,
                this);

            if (result == MessageBoxResult.Yes)
            {
                _batchEntries.Clear();
                UpdateBatchUI();
                SetStatus(L("Queue.Cleared"), false);
            }
        }
    }

    private void BatchAddAllToQueue_Click(object sender, RoutedEventArgs e)
    {
        if (_queueManager is null)
        {
            ShowError(L("Import.Import_QueueNotAvailable"));
            return;
        }

        // Validate all entries have target usernames
        var invalidEntries = _batchEntries
            .Where(entry => string.IsNullOrWhiteSpace(entry.TargetUsername))
            .ToList();

        if (invalidEntries.Count > 0)
        {
            ShowError(L("Import.Import_BatchMissingUsernames", invalidEntries.Count));
            return;
        }

        int addedCount = 0;
        foreach (var entry in _batchEntries.ToList())
        {
            try
            {
                long archiveSize = new System.IO.FileInfo(entry.FilePath).Length;
                _queueManager.AddImportOperation(
                    entry.FilePath,
                    entry.TargetUsername,
                    archiveSize);
                addedCount++;
            }
            catch (System.Exception ex)
            {
                ShowError($"{entry.FileName}: {ex.Message}");
            }
        }

        if (addedCount > 0)
        {
            _batchEntries.Clear();
            UpdateBatchUI();
            ShowSuccess(L("Import.Import_BatchAddedToQueue", addedCount));
        }
    }

    private void UpdateBatchUI()
    {
        if (BatchFilesPanel is not null)
        {
            BatchFilesPanel.Visibility = _batchEntries.Count == 0 
                ? Visibility.Collapsed 
                : Visibility.Visible;
        }

        if (BatchFileCountText is not null)
        {
            BatchFileCountText.Text = $" ({_batchEntries.Count})";
        }

        if (_batchEntries.Count > 0)
        {
            SetStatus(L("Import.BatchFileCount", _batchEntries.Count), false);
        }
    }

    #endregion
}

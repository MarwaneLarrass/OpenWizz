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

using Microsoft.Win32;
using OpenWizz.UI.Views;

namespace OpenWizz.UI;

public partial class MainWindow
{
    #region Import Batch Files

    private void AddBatchFile_Click(object sender, RoutedEventArgs e)
    {
        var dialog = new OpenFileDialog
        {
            Title = L("Shared.Dialog_SelectArchive"),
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
                L("Shared.Message_ClearPending", _batchEntries.Count),
                L("Shared.Message_Confirm"),
                MessageBoxButton.YesNo,
                MessageBoxImage.Question,
                this);

            if (result == MessageBoxResult.Yes)
            {
                _batchEntries.Clear();
                UpdateBatchUI();
                SetStatus(L("Shared.Queue_Cleared"), false);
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

    /// <summary>
    /// Click handler for batch entry rows - populates main import form with selected entry
    /// </summary>
    private void BatchEntry_Click(object sender, System.Windows.Input.MouseButtonEventArgs e)
    {
        if (sender is not FrameworkElement element || element.DataContext is not Models.BatchImportEntry entry)
        {
            return;
        }

        SelectBatchEntry(entry);
    }

    /// <summary>
    /// Selects a batch entry and populates the main import form fields
    /// </summary>
    private void SelectBatchEntry(Models.BatchImportEntry entry)
    {
        _selectedBatchEntry = entry;

        // Populate main import form
        if (ImportArchiveBox is not null)
        {
            ImportArchiveBox.Text = entry.FilePath;
        }

        if (NewAccountNameBox is not null)
        {
            NewAccountNameBox.Text = entry.TargetUsername;
        }

        // Highlight selected entry in the list
        UpdateBatchEntryHighlights();
    }

    /// <summary>
    /// Updates visual highlights on batch entries to show which one is selected
    /// </summary>
    private void UpdateBatchEntryHighlights()
    {
        if (BatchFilesItemsControl is null)
        {
            return;
        }

        for (int i = 0; i < BatchFilesItemsControl.Items.Count; i++)
        {
            if (BatchFilesItemsControl.ItemContainerGenerator.ContainerFromIndex(i) is ContentPresenter cp)
            {
                var border = FindVisualChild<Border>(cp);
                if (border is not null)
                {
                    bool isSelected = BatchFilesItemsControl.Items[i] == _selectedBatchEntry;
                    border.BorderBrush = isSelected
                        ? (System.Windows.Media.Brush)FindResource("PrimaryBrush")
                        : (System.Windows.Media.Brush)FindResource("BorderBrush");
                    border.BorderThickness = isSelected
                        ? new Thickness(2)
                        : new Thickness(0);
                }
            }
        }
    }

    private static T? FindVisualChild<T>(System.Windows.DependencyObject parent) where T : System.Windows.DependencyObject
    {
        for (int i = 0; i < System.Windows.Media.VisualTreeHelper.GetChildrenCount(parent); i++)
        {
            var child = System.Windows.Media.VisualTreeHelper.GetChild(parent, i);
            if (child is T typedChild)
            {
                return typedChild;
            }
            var result = FindVisualChild<T>(child);
            if (result is not null)
            {
                return result;
            }
        }
        return null;
    }

    #endregion
}

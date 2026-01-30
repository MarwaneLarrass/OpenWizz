// ============================================================================
// MainWindow.Import.Batch.cs
// Batch import functionality for MainWindow (partial class)
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

using System.IO;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using Microsoft.Win32;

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
            foreach (var file in dialog.FileNames.Where(f => !_batchFiles.Contains(f)))
            {
                _batchFiles.Add(file);
            }

            if (_batchFiles.Count > 0 && BatchFilesPanel is not null)
            {
                BatchFilesPanel.Visibility = Visibility.Visible;
                SetStatus(L("Import.BatchFileCount", _batchFiles.Count), false);
            }
        }
    }

    private void RemoveBatchFile_Click(object sender, RoutedEventArgs e)
    {
        if (sender is Button button && button.Tag is string filePath)
        {
            _batchFiles.Remove(filePath);

            BatchFilesPanel?.SetValue(VisibilityProperty, 
                _batchFiles.Count == 0 ? Visibility.Collapsed : Visibility.Visible);
            
            if (_batchFiles.Count > 0)
            {
                SetStatus(L("Import.BatchFileCount", _batchFiles.Count), false);
            }
        }
    }

    private void ClearBatchFiles_Click(object sender, RoutedEventArgs e)
    {
        if (_batchFiles.Count > 0)
        {
            var result = MessageBox.Show(
                L("Message.ClearPending", _batchFiles.Count),
                L("Message.Confirm"),
                MessageBoxButton.YesNo,
                MessageBoxImage.Question);

            if (result == MessageBoxResult.Yes)
            {
                _batchFiles.Clear();
                BatchFilesPanel?.SetValue(VisibilityProperty, Visibility.Collapsed);
                SetStatus(L("Queue.Cleared"), false);
            }
        }
    }

    #endregion
}

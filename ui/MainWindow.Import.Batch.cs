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
            var result = ThemedMessageBoxWindow.Show(
                L("Message.ClearPending", _batchFiles.Count),
                L("Message.Confirm"),
                MessageBoxButton.YesNo,
                MessageBoxImage.Question,
                this);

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

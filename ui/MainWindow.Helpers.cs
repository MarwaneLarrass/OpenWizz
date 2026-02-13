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


using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using OpenWizz.UI.Views;

namespace OpenWizz.UI;

public partial class MainWindow
{
        #region Status and Messaging

        private void SetStatus(string text, bool working, bool error = false)
        {
            // Status bar removed from UI - log to debug instead
            System.Diagnostics.Debug.WriteLine($"Status: {text} (working={working}, error={error})");
        }

        private void ShowInfo(string message)
        {
            ThemedMessageBoxWindow.Show(message, L("Shared.Message_Information"), MessageBoxButton.OK, MessageBoxImage.Information, this);
        }

        private void ShowError(string message)
        {
            ThemedMessageBoxWindow.Show(message, L("Shared.Message_Error"), MessageBoxButton.OK, MessageBoxImage.Error, this);
        }

        private void ShowWarning(string message)
        {
            ThemedMessageBoxWindow.Show(message, L("Shared.Message_Warning"), MessageBoxButton.OK, MessageBoxImage.Warning, this);
        }

        private void ShowSuccess(string message)
        {
            ThemedMessageBoxWindow.Show(message, L("Shared.Message_Success"), MessageBoxButton.OK, MessageBoxImage.Information, this);
        }

        private bool ShowConfirmation(string message)
        {
            var result = ThemedMessageBoxWindow.Show(message, L("Shared.Message_Confirm"), MessageBoxButton.YesNo, MessageBoxImage.Question, this);
            return result == MessageBoxResult.Yes;
        }

        #endregion

        #region Formatting Helpers

        private string FormatSize(long bytes)
        {
            const long KB = 1024;
            const long MB = KB * 1024;
            const long GB = MB * 1024;
            const long TB = GB * 1024;

            if (bytes >= TB)
            {
                return $"{bytes / (double)TB:F1} TB";
            }
            if (bytes >= GB)
            {
                return $"{bytes / (double)GB:F1} GB";
            }
            if (bytes >= MB)
            {
                return $"{bytes / (double)MB:F0} MB";
            }
            if (bytes >= KB)
            {
                return $"{bytes / (double)KB:F0} KB";
            }
            return $"{bytes} B";
        }

        private string FormatFileSize(long bytes)
        {
            return FormatSize(bytes);
        }

        #endregion

        #region UI Helpers

        private void SetCheckBox(string name, bool isChecked)
        {
            var checkbox = this.FindName(name) as CheckBox;
            if (checkbox is not null)
            {
                checkbox.IsChecked = isChecked;
            }
        }

        private void UpdateValidationCheck(string iconName, string statusName, string icon, string status, bool success, string? brushName)
        {
            var iconElement = FindName(iconName) as TextBlock;
            var statusElement = FindName(statusName) as TextBlock;

            if (iconElement is not null)
            {
                iconElement.Text = icon;
                
                if (brushName is not null)
                {
                    iconElement.Foreground = FindResource(brushName) as Brush ?? Brushes.Gray;
                }
                else if (success)
                {
                    iconElement.Foreground = FindResource("SuccessBrush") as Brush ?? Brushes.Green;
                }
                else
                {
                    iconElement.Foreground = FindResource("TextSecondaryBrush") as Brush ?? Brushes.Gray;
                }
            }

            if (statusElement is not null)
            {
                statusElement.Text = status;
                
                if (brushName is not null)
                {
                    statusElement.Foreground = FindResource(brushName) as Brush ?? Brushes.Gray;
                }
                else if (success)
                {
                    statusElement.Foreground = FindResource("SuccessBrush") as Brush ?? Brushes.Green;
                }
                else
                {
                    statusElement.Foreground = FindResource("TextSecondaryBrush") as Brush ?? Brushes.Gray;
                }
            }
    }

    #endregion
}

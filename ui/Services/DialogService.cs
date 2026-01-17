// ============================================================================
// DialogService.cs - Service implementation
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
using OpenWizz.UI.Views;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.Services
{
    /// <summary>
    /// Merge options for profile import
    /// </summary>
    public enum ProfileMergeOption
    {
        /// <summary>Replace entire existing profile</summary>
        Overwrite,
        /// <summary>Merge files (keep newer)</summary>
        MergeKeepNewer,
        /// <summary>Skip files that exist</summary>
        SkipExisting,
        /// <summary>Cancel operation</summary>
        Cancel
    }

    /// <summary>
    /// Result from merge detection dialog
    /// </summary>
    public class MergeDetectionResult
    {
        public ProfileMergeOption SelectedOption { get; set; } = ProfileMergeOption.Cancel;
        public bool RememberChoice { get; set; }
        public bool Cancelled => SelectedOption == ProfileMergeOption.Cancel;
    }

    public interface IDialogService
    {
        void ShowInfo(string message, string title = "Information");
        void ShowWarning(string message, string title = "Warning");
        void ShowError(string message, string title = "Error");
        bool ShowConfirmation(string message, string title = "Confirm");
        
        /// <summary>
        /// Show merge detection dialog when importing to existing profile
        /// </summary>
        MergeDetectionResult ShowMergeDetectionDialog(ProfileConflictInfo conflictInfo, string archiveName);
    }

    public class DialogService : IDialogService
    {
        public void ShowInfo(string message, string title = "Information")
        {
            ThemedMessageBoxWindow.Show(message, title, MessageBoxButton.OK, MessageBoxImage.Information);
        }

        public void ShowWarning(string message, string title = "Warning")
        {
            ThemedMessageBoxWindow.Show(message, title, MessageBoxButton.OK, MessageBoxImage.Warning);
        }

        public void ShowError(string message, string title = "Error")
        {
            ThemedMessageBoxWindow.Show(message, title, MessageBoxButton.OK, MessageBoxImage.Error);
        }

        public bool ShowConfirmation(string message, string title = "Confirm")
        {
            var result = ThemedMessageBoxWindow.Show(message, title, MessageBoxButton.YesNo, MessageBoxImage.Question);
            return result == MessageBoxResult.Yes;
        }

        public MergeDetectionResult ShowMergeDetectionDialog(ProfileConflictInfo conflictInfo, string archiveName)
        {
            // Build the dialog message
            string message = $"A profile for user '{conflictInfo.Username}' already exists.\n\n" +
                            $"Existing Profile:\n" +
                            $"  � Path: {conflictInfo.ExistingProfilePath}\n" +
                            $"  � Size: {conflictInfo.FormattedSize}\n" +
                            $"  � Last Modified: {conflictInfo.LastModifiedText}\n" +
                            $"  � Currently Loaded: {(conflictInfo.IsProfileLoaded ? "Yes (logged in)" : "No")}\n\n" +
                            $"Import Source: {archiveName}\n\n" +
                            "How would you like to proceed?\n\n" +
                            "� Yes = Overwrite (replace existing files)\n" +
                            "� No = Skip (keep existing files)\n" +
                            "� Cancel = Abort import";

            // Show warning if profile is currently loaded
            if (conflictInfo.IsProfileLoaded)
            {
                ShowWarning(
                    $"Warning: The profile for '{conflictInfo.Username}' is currently in use.\n\n" +
                    "For best results, please log out the user before importing.",
                    "Profile In Use");
            }

            var result = ThemedMessageBoxWindow.Show(message, "Profile Already Exists", 
                MessageBoxButton.YesNoCancel, MessageBoxImage.Question);

            return new MergeDetectionResult
            {
                SelectedOption = result switch
                {
                    MessageBoxResult.Yes => ProfileMergeOption.Overwrite,
                    MessageBoxResult.No => ProfileMergeOption.SkipExisting,
                    _ => ProfileMergeOption.Cancel
                },
                RememberChoice = false
            };
        }
    }
}

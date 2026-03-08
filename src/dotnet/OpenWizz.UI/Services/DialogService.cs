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
using OpenWizz.UI.Resources;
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
        void ShowInfo(string message, string title = "");
        void ShowWarning(string message, string title = "");
        void ShowError(string message, string title = "");
        bool ShowConfirmation(string message, string title = "");
        
        /// <summary>
        /// Show merge detection dialog when importing to existing profile
        /// </summary>
        MergeDetectionResult ShowMergeDetectionDialog(ProfileConflictInfo conflictInfo, string archiveName);
    }

    public class DialogService : IDialogService
    {
        private readonly LocalizationManager _loc = LocalizationManager.Instance;

        public void ShowInfo(string message, string title = "")
        {
            var t = string.IsNullOrEmpty(title) ? _loc["Shared.Common_Information"] : title;
            ThemedMessageBoxWindow.Show(message, t, MessageBoxButton.OK, MessageBoxImage.Information);
        }

        public void ShowWarning(string message, string title = "")
        {
            var t = string.IsNullOrEmpty(title) ? _loc["Shared.Common_Warning"] : title;
            ThemedMessageBoxWindow.Show(message, t, MessageBoxButton.OK, MessageBoxImage.Warning);
        }

        public void ShowError(string message, string title = "")
        {
            var t = string.IsNullOrEmpty(title) ? _loc["Shared.Common_Error"] : title;
            ThemedMessageBoxWindow.Show(message, t, MessageBoxButton.OK, MessageBoxImage.Error);
        }

        public bool ShowConfirmation(string message, string title = "")
        {
            var t = string.IsNullOrEmpty(title) ? _loc["Shared.Common_Confirm"] : title;
            var result = ThemedMessageBoxWindow.Show(message, t, MessageBoxButton.YesNo, MessageBoxImage.Question);
            return result == MessageBoxResult.Yes;
        }

        public MergeDetectionResult ShowMergeDetectionDialog(ProfileConflictInfo conflictInfo, string archiveName)
        {
            string loadedText = conflictInfo.IsProfileLoaded 
                ? _loc["Shared.Dialog_ProfileExists_Loaded"] 
                : _loc["Shared.Dialog_ProfileExists_NotLoaded"];

            string message = string.Format(
                _loc["Shared.Dialog_ProfileExists_Message"],
                conflictInfo.Username,
                conflictInfo.ExistingProfilePath,
                conflictInfo.FormattedSize,
                conflictInfo.LastModifiedText,
                loadedText,
                archiveName);

            // Show warning if profile is currently loaded
            if (conflictInfo.IsProfileLoaded)
            {
                ShowWarning(
                    string.Format(_loc["Shared.Dialog_ProfileInUse_Message"], conflictInfo.Username),
                    _loc["Shared.Dialog_ProfileInUse_Title"]);
            }

            var result = ThemedMessageBoxWindow.Show(message, _loc["Shared.Dialog_ProfileExists_Title"], 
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

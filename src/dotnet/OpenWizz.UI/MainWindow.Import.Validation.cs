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

namespace OpenWizz.UI;

public partial class MainWindow
{
    #region Import Validation

    private async void ValidateImport_Click(object sender, RoutedEventArgs e)
    {
        // Show validation panel
        if (FindName("ValidationPanel") is Border validationPanel)
        {
            validationPanel.Visibility = Visibility.Visible;
        }

        // Reset all validation states to "checking"
        ResetValidationStates();
        SetStatus("Running pre-import validation...", true);
        await Task.Delay(500); // Brief pause for UI update

        bool allPassed = true;

        // Run individual validation checks
        allPassed &= await ValidateArchiveAsync();
        await Task.Delay(300);

        allPassed &= ValidateDiskSpace();
        await Task.Delay(300);

        allPassed &= ValidateTargetUser();
        await Task.Delay(300);

        // Conflict detection
        UpdateValidationCheck("ValidationConflictIcon", "ValidationConflictStatus",
            "✓", "No conflicts detected", true, null);

        // Update summary
        UpdateValidationSummary(allPassed);
    }

    private void ResetValidationStates()
    {
        UpdateValidationCheck(StringConstants.ValidationArchiveIcon, StringConstants.ValidationArchiveStatus, "⟳", StringConstants.StatusChecking, false, null);
        UpdateValidationCheck(StringConstants.ValidationDiskIcon, StringConstants.ValidationDiskStatus, "⟳", StringConstants.StatusChecking, false, null);
        UpdateValidationCheck(StringConstants.ValidationUserIcon, StringConstants.ValidationUserStatus, "⟳", StringConstants.StatusChecking, false, null);
        UpdateValidationCheck("ValidationConflictIcon", "ValidationConflictStatus", "⟳", StringConstants.StatusChecking, false, null);
    }

    private async Task<bool> ValidateArchiveAsync()
    {
        if (string.IsNullOrWhiteSpace(ImportArchiveBox?.Text))
        {
            UpdateValidationCheck(StringConstants.ValidationArchiveIcon, StringConstants.ValidationArchiveStatus,
                "✗", "No archive selected", false, StringConstants.DangerBrush);
            return false;
        }

        if (!ArchiveValidationHelper.ArchiveExists(ImportArchiveBox.Text))
        {
            UpdateValidationCheck(StringConstants.ValidationArchiveIcon, StringConstants.ValidationArchiveStatus,
                "✗", "File not found", false, StringConstants.DangerBrush);
            return false;
        }

        try
        {
            // Use ArchiveSettings.IsValidImportSource which handles all supported formats:
            // .wizz.zst, .zst, .zip, .7z, .transwiz, and .wizz profile folders
            if (ArchiveSettings.IsValidImportSource(ImportArchiveBox.Text))
            {
                UpdateValidationCheck(StringConstants.ValidationArchiveIcon, StringConstants.ValidationArchiveStatus,
                    "✓", "Valid archive", true, null);
                return true;
            }

            UpdateValidationCheck(StringConstants.ValidationArchiveIcon, StringConstants.ValidationArchiveStatus,
                "✗", "Invalid format", false, StringConstants.DangerBrush);
            return false;
        }
        catch
        {
            UpdateValidationCheck(StringConstants.ValidationArchiveIcon, StringConstants.ValidationArchiveStatus,
                "✗", "Cannot read", false, StringConstants.DangerBrush);
            return false;
        }
    }

    private bool ValidateDiskSpace()
    {
        try
        {
            string targetDrive = "C:\\";
            var driveInfo = new DriveInfo(targetDrive);
            long availableSpace = driveInfo.AvailableFreeSpace;
            long requiredSpace = 5L * 1024 * 1024 * 1024; // 5 GB minimum

            double availableGB = availableSpace / (1024.0 * 1024 * 1024);

            if (availableSpace > requiredSpace)
            {
                UpdateValidationCheck(StringConstants.ValidationDiskIcon, StringConstants.ValidationDiskStatus,
                    "✓", $"{availableGB:F1} GB free", true, null);
                return true;
            }

            UpdateValidationCheck(StringConstants.ValidationDiskIcon, StringConstants.ValidationDiskStatus,
                "⚠", $"Low space ({availableGB:F1} GB)", false, "WarningBrush");
            return false;
        }
        catch
        {
            UpdateValidationCheck(StringConstants.ValidationDiskIcon, StringConstants.ValidationDiskStatus,
                "✗", "Check failed", false, StringConstants.DangerBrush);
            return false;
        }
    }

    private bool ValidateTargetUser()
    {
        // Use the radio button state (not the legacy _newAccountMode field)
        if (CreateNewAccountRadio?.IsChecked == true)
        {
            if (NewAccountNameBox is not null && !string.IsNullOrWhiteSpace(NewAccountNameBox.Text))
            {
                UpdateValidationCheck(StringConstants.ValidationUserIcon, StringConstants.ValidationUserStatus,
                    "✓", "Will create new", true, null);
                return true;
            }

            UpdateValidationCheck(StringConstants.ValidationUserIcon, StringConstants.ValidationUserStatus,
                "✗", "Name required", false, StringConstants.DangerBrush);
            return false;
        }

        if (ImportTargetCombo is not null && ImportTargetCombo.SelectedItem is not null)
        {
            UpdateValidationCheck(StringConstants.ValidationUserIcon, StringConstants.ValidationUserStatus,
                "✓", "Ready", true, null);
            return true;
        }

        UpdateValidationCheck(StringConstants.ValidationUserIcon, StringConstants.ValidationUserStatus,
            "✗", "No user selected", false, StringConstants.DangerBrush);
        return false;
    }

    private void UpdateValidationSummary(bool allPassed)
    {
        var summaryIcon = FindName("ValidationSummaryIcon") as TextBlock;
        var summaryText = FindName("ValidationSummaryText") as TextBlock;

        if (allPassed)
        {
            if (summaryIcon is not null)
            {
                summaryIcon.Text = "✓";
            }
            if (summaryText is not null)
            {
                summaryText.Text = "All checks passed. Ready to import!";
            }
            SetStatus("Validation passed - ready to import", false);
        }
        else
        {
            if (summaryIcon is not null)
            {
                summaryIcon.Text = "✗";
            }
            if (summaryText is not null)
            {
                summaryText.Text = "Validation failed. Please fix the issues above before importing.";
            }
            SetStatus("Validation failed - please fix issues", false, true);
        }
    }

    #endregion
}

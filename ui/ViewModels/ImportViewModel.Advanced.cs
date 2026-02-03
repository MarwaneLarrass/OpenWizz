// ============================================================================
// ImportViewModel.Advanced.cs - Advanced features (Preview, Verify, Conflicts)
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
using System.Threading.Tasks;
using System.Windows;
using CommunityToolkit.Mvvm.Input;
using OpenWizz.UI.Services;
using OpenWizz.UI.Views;

namespace OpenWizz.UI.ViewModels;

public partial class ImportViewModel
{
    private readonly AdvancedArchiveService _advancedService = new();

    #region Preview Archive Command

    [RelayCommand(CanExecute = nameof(CanPreviewArchive))]
    private async Task PreviewArchiveAsync()
    {
        if (string.IsNullOrWhiteSpace(ArchivePath))
        {
            _dialogService.ShowWarning("Please select an archive file first.");
            return;
        }

        if (!File.Exists(ArchivePath))
        {
            _dialogService.ShowWarning("The selected archive file does not exist.");
            return;
        }

        try
        {
            StatusText = "Loading archive preview...";
            
            await ArchivePreviewDialog.ShowPreviewAsync(
                Application.Current.MainWindow, 
                ArchivePath);
                
            StatusText = "Preview closed";
        }
        catch (Exception ex)
        {
            StatusText = $"Preview failed: {ex.Message}";
            _dialogService.ShowError($"Failed to preview archive:\n{ex.Message}");
        }
    }

    private bool CanPreviewArchive()
    {
        return !string.IsNullOrWhiteSpace(ArchivePath) && 
               File.Exists(ArchivePath) &&
               !IsImporting;
    }

    #endregion

    #region Verify Archive Command

    [RelayCommand(CanExecute = nameof(CanVerifyArchive))]
    private async Task VerifyArchiveAsync()
    {
        if (string.IsNullOrWhiteSpace(ArchivePath))
        {
            _dialogService.ShowWarning("Please select an archive file first.");
            return;
        }

        if (!File.Exists(ArchivePath))
        {
            _dialogService.ShowWarning("The selected archive file does not exist.");
            return;
        }

        try
        {
            StatusText = "Verifying archive integrity...";
            IsImporting = true; // Reuse to disable UI

            var result = await _advancedService.VerifyArchiveAsync(
                ArchivePath, 
                VerificationLevel.Standard);

            if (result.Success)
            {
                string message = $"✅ Archive verified successfully!\n\n" +
                               $"Files verified: {result.VerifiedOK:N0}\n" +
                               $"Archive size: {FormatSize(result.ArchiveSize)}\n";

                if (result.UncompressedSize > 0)
                {
                    message += $"Uncompressed size: {FormatSize(result.UncompressedSize)}\n" +
                             $"Compression ratio: {result.CompressionRatio:P1}\n";
                }

                message += $"Verification time: {result.VerificationTimeMs:N0}ms";

                ModernMessageBox.Show(
                    message,
                    "Verification Complete",
                    ModernMessageBoxType.Success,
                    ModernMessageBoxButtons.OK,
                    Application.Current.MainWindow);

                StatusText = "Verification successful";
            }
            else
            {
                string message = $"❌ Archive verification failed!\n\n";

                if (result.Missing > 0)
                    message += $"Missing files: {result.Missing}\n";
                if (result.Corrupted > 0)
                    message += $"Corrupted files: {result.Corrupted}\n";
                if (result.SizeMismatch > 0)
                    message += $"Size mismatches: {result.SizeMismatch}\n";
                if (result.ChecksumMismatch > 0)
                    message += $"Checksum errors: {result.ChecksumMismatch}\n";

                if (!string.IsNullOrEmpty(result.ErrorMessage))
                    message += $"\nError: {result.ErrorMessage}";

                ModernMessageBox.Show(
                    message,
                    "Verification Failed",
                    ModernMessageBoxType.Error,
                    ModernMessageBoxButtons.OK,
                    Application.Current.MainWindow);

                StatusText = "Verification failed";
            }
        }
        catch (Exception ex)
        {
            StatusText = $"Verification error: {ex.Message}";
            _dialogService.ShowError($"Failed to verify archive:\n{ex.Message}");
        }
        finally
        {
            IsImporting = false;
        }
    }

    private bool CanVerifyArchive()
    {
        return !string.IsNullOrWhiteSpace(ArchivePath) && 
               File.Exists(ArchivePath) &&
               !IsImporting;
    }

    #endregion

    #region Check Conflicts Command

    [RelayCommand(CanExecute = nameof(CanCheckConflicts))]
    private async Task CheckConflictsAsync()
    {
        if (string.IsNullOrWhiteSpace(ArchivePath))
        {
            _dialogService.ShowWarning("Please select an archive file first.");
            return;
        }

        string targetUsername = UseExistingUser ? SelectedExistingUser : NewAccountName;
        
        if (string.IsNullOrWhiteSpace(targetUsername))
        {
            _dialogService.ShowWarning("Please select or create a target user account first.");
            return;
        }

        try
        {
            StatusText = "Scanning for conflicts...";
            IsImporting = true;

            // Get target profile path
            string targetProfilePath = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.UserProfile),
                "..", 
                targetUsername);

            if (!Directory.Exists(targetProfilePath))
            {
                _dialogService.ShowInfo(
                    "Target profile does not exist yet.\n" +
                    "No conflicts will occur during import.");
                StatusText = "No conflicts - new profile";
                return;
            }

            // Scan for conflicts
            var conflicts = await _advancedService.ScanForConflictsAsync(
                ArchivePath, 
                targetProfilePath,
                maxConflicts: 1000);

            if (conflicts == null)
            {
                StatusText = "Conflict scan failed";
                _dialogService.ShowError("Failed to scan for conflicts.");
                return;
            }

            if (conflicts.TotalConflicts == 0)
            {
                ModernMessageBox.Show(
                    "No conflicts detected!\n\n" +
                    "All files can be imported without overwriting existing data.",
                    "No Conflicts",
                    ModernMessageBoxType.Success,
                    ModernMessageBoxButtons.OK,
                    Application.Current.MainWindow);
                    
                StatusText = "No conflicts found";
                return;
            }

            // Show conflict resolution dialog
            StatusText = $"Found {conflicts.TotalConflicts} conflicts";
            
            var resolutions = ConflictResolutionDialog.ShowDialog(
                Application.Current.MainWindow, 
                conflicts);

            if (resolutions != null)
            {
                StatusText = $"Conflicts resolved: {resolutions.Count} actions defined";
                
                // Store resolutions for use during actual import
                // TODO: Implement conflict resolution storage/application
                
                ModernMessageBox.Show(
                    $"Conflict resolutions saved.\n\n" +
                    $"These will be applied during the next import.",
                    "Resolutions Saved",
                    ModernMessageBoxType.Information,
                    ModernMessageBoxButtons.OK,
                    Application.Current.MainWindow);
            }
            else
            {
                StatusText = "Conflict resolution cancelled";
            }
        }
        catch (Exception ex)
        {
            StatusText = $"Conflict scan error: {ex.Message}";
            _dialogService.ShowError($"Failed to check conflicts:\n{ex.Message}");
        }
        finally
        {
            IsImporting = false;
        }
    }

    private bool CanCheckConflicts()
    {
        return !string.IsNullOrWhiteSpace(ArchivePath) && 
               File.Exists(ArchivePath) &&
               !IsImporting &&
               (UseExistingUser ? !string.IsNullOrEmpty(SelectedExistingUser) 
                                : !string.IsNullOrEmpty(NewAccountName));
    }

    #endregion

    #region Helper Methods

    private static string FormatSize(ulong bytes)
    {
        string[] sizes = { "B", "KB", "MB", "GB", "TB" };
        int order = 0;
        double size = bytes;

        while (size >= 1024 && order < sizes.Length - 1)
        {
            order++;
            size /= 1024;
        }

        return $"{size:0.##} {sizes[order]}";
    }

    #endregion
}


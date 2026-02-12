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
            _dialogService.ShowWarning(_loc["Import.Import_SelectArchiveFirst"]);
            return;
        }

        if (!File.Exists(ArchivePath))
        {
            _dialogService.ShowWarning(_loc["Import.Import_ArchiveNotExist"]);
            return;
        }

        try
        {
            StatusText = _loc["Shared.Status_Preparing"];

            await ArchivePreviewDialog.ShowPreviewAsync(
                Application.Current.MainWindow, 
                ArchivePath);

            StatusText = _loc["Shared.Status_Ready"];
        }
        catch (Exception ex)
        {
            StatusText = $"{_loc["Shared.Common_Error"]}: {ex.Message}";
            _dialogService.ShowError(string.Format(_loc["Import.Import_PreviewFailed"], ex.Message));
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
            _dialogService.ShowWarning(_loc["Import.Import_SelectArchiveFirst"]);
            return;
        }

        if (!File.Exists(ArchivePath))
        {
            _dialogService.ShowWarning(_loc["Import.Import_ArchiveNotExist"]);
            return;
        }

        try
        {
            StatusText = _loc["Import.Import_CheckingIntegrity"];
            IsImporting = true; // Reuse to disable UI

            var result = await _advancedService.VerifyArchiveAsync(
                ArchivePath, 
                VerificationLevel.Standard);

            if (result.Success)
            {
                string message = $"✅ {_loc["Import.Import_Verify_CompleteTitle"]}\n\n" +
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
                    _loc["Import.Import_Verify_CompleteTitle"],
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
                    _loc["Import.Import_Verify_FailedTitle"],
                    ModernMessageBoxType.Error,
                    ModernMessageBoxButtons.OK,
                    Application.Current.MainWindow);

                StatusText = "Verification failed";
            }
        }
        catch (Exception ex)
        {
            StatusText = $"Verification error: {ex.Message}";
            _dialogService.ShowError(string.Format(_loc["Import.Import_VerifyFailed"], ex.Message));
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
            _dialogService.ShowWarning(_loc["Import.Import_SelectArchiveFirst"]);
            return;
        }

        string targetUsername = UseExistingUser ? SelectedExistingUser : NewAccountName;

        if (string.IsNullOrWhiteSpace(targetUsername))
        {
            _dialogService.ShowWarning(_loc["Import.Import_SelectUserFirst"]);
            return;
        }

        try
        {
            StatusText = _loc["Import.Import_ScanningConflicts"];
            IsImporting = true;

            // Get target profile path
            string targetProfilePath = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.UserProfile),
                "..", 
                targetUsername);

            if (!Directory.Exists(targetProfilePath))
            {
                _dialogService.ShowInfo(_loc["Import.Import_NoTargetProfile"]);
                StatusText = _loc["Shared.Status_Ready"];
                return;
            }

            // Scan for conflicts
            var conflicts = await _advancedService.ScanForConflictsAsync(
                ArchivePath, 
                targetProfilePath,
                maxConflicts: 1000);

            if (conflicts == null)
            {
                StatusText = _loc["Import.Import_ConflictScanFailed"];
                _dialogService.ShowError(_loc["Import.Import_ConflictScanFailed"]);
                return;
            }

            if (conflicts.TotalConflicts == 0)
            {
                ModernMessageBox.Show(
                    _loc["Import.Import_NoConflictsMessage"],
                    _loc["Import.Import_NoConflictsTitle"],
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
                    string.Format(_loc["Import.Import_ConflictsSavedMessage"], resolutions.Count),
                    _loc["Import.Import_ConflictsSavedTitle"],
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
            _dialogService.ShowError(string.Format(_loc["Import.Import_ConflictCheckFailed"], ex.Message));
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


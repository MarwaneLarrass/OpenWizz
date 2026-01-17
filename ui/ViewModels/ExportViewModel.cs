// ============================================================================
// ExportViewModel.cs - ViewModel implementation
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
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Services;
using OpenWizz.UI.Views;
using System;
using System.Collections.ObjectModel;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Windows;

namespace OpenWizz.UI.ViewModels
{
    public partial class ExportViewModel(ICoreApiService coreApi, QueueManager? queueManager = null) : ObservableObject
    {
        private readonly ICoreApiService _coreApi = coreApi;
        private readonly QueueManager? _queueManager = queueManager;

        [ObservableProperty]
        private ObservableCollection<string> _selectedProfiles = [];

        [ObservableProperty]
        private string _destinationPath = string.Empty;

        [ObservableProperty]
        private bool _includeDocuments = true;

        [ObservableProperty]
        private bool _includeDesktop = true;

        [ObservableProperty]
        private bool _includeDownloads = true;

        [ObservableProperty]
        private bool _includePictures = true;

        [ObservableProperty]
        private bool _includeVideos = true;

        [ObservableProperty]
        private bool _includeMusic = true;

        [ObservableProperty]
        private bool _includeAppData = true;

        [ObservableProperty]
        private bool _includeRegistry = true;

        [ObservableProperty]
        private bool _compressOutput = true;

        [ObservableProperty]
        private bool _fullCopy = false;  // Full copy mode - no exclusions for 1:1 backup

        // NOTE: Password is no longer stored as property - it's obtained per-operation via dialog
        // and cleared from memory immediately after use

        [ObservableProperty]
        private int _progress;

        [ObservableProperty]
        private string _statusText = string.Empty;

        [ObservableProperty]
        private bool _isExporting;

        [ObservableProperty]
        private bool _canExport = true;

        [ObservableProperty]
        private int _successCount;

        [ObservableProperty]
        private int _failCount;

        [RelayCommand(CanExecute = nameof(CanExport))]
        private async Task ExportAsync()
        {
            if (SelectedProfiles == null || SelectedProfiles.Count == 0)
            {
                StatusText = "Please select at least one profile to export";
                return;
            }

            if (string.IsNullOrWhiteSpace(DestinationPath))
            {
                StatusText = "Please select a destination folder";
                return;
            }

            // Show encryption dialog
            var encryptionResult = PasswordPromptDialog.ShowDialog(Application.Current.MainWindow);
            
            if (encryptionResult.Cancelled)
            {
                StatusText = "Export cancelled";
                return;
            }

            string? password = null;
            try
            {
                // Get password from secure result (if encryption enabled)
                password = encryptionResult.EnableEncryption 
                    ? encryptionResult.GetPasswordString() 
                    : null;

                IsExporting = true;
                CanExport = false;
                Progress = 0;
                SuccessCount = 0;
                FailCount = 0;

                if (!Directory.Exists(DestinationPath))
                {
                    Directory.CreateDirectory(DestinationPath);
                }

                var totalProfiles = SelectedProfiles.Count;
                var currentProfile = 0;

                foreach (var profile in SelectedProfiles)
                {
                    currentProfile++;
                    StatusText = $"Exporting {profile} ({currentProfile}/{totalProfiles})...";

                    var progressReporter = new Progress<int>(value =>
                    {
                        var overallProgress = ((currentProfile - 1) * 100 + value) / totalProfiles;
                        Progress = overallProgress;
                    });

                    // Pass password to export operation
                    var result = await Task.Run(() => 
                        _coreApi.ExportProfile(profile, DestinationPath, progressReporter, password));

                    if (result.Success)
                    {
                        SuccessCount++;
                    }
                    else
                    {
                        FailCount++;
                    }
                }

                Progress = 100;
                var archiveType = encryptionResult.EnableEncryption ? "7z (AES-256 encrypted)" : "ZIP";
                StatusText = $"Export completed! Success: {SuccessCount}, Failed: {FailCount} ({archiveType})";
            }
            catch (Exception ex)
            {
                StatusText = $"Error: {ex.Message}";
            }
            finally
            {
                IsExporting = false;
                CanExport = true;
                
                // SECURITY: Clear password from memory
                // Note: This is best-effort only. .NET strings are immutable and may have copies in memory.
                // The SecureString in EncryptionDialogResult provides the actual security.
                // The plain string exists only briefly for P/Invoke marshalling to native code,
                // where it's immediately used and the native code handles secure zeroing.
                password = null;
                
                // Dispose the SecureString which is the source of truth for the password
                encryptionResult.ClearPassword();
            }
        }

        /// <summary>
        /// Export profile immediately - adds to queue and starts processing
        /// </summary>
        [RelayCommand(CanExecute = nameof(CanExport))]
        private async Task ExportNowAsync()
        {
            if (SelectedProfiles == null || SelectedProfiles.Count == 0)
            {
                StatusText = "Please select at least one profile to export";
                return;
            }

            if (string.IsNullOrWhiteSpace(DestinationPath))
            {
                StatusText = "Please select a destination folder";
                return;
            }

            // Show encryption dialog
            var encryptionResult = PasswordPromptDialog.ShowDialog(Application.Current.MainWindow);
            
            if (encryptionResult.Cancelled)
            {
                StatusText = "Export cancelled";
                return;
            }

            if (_queueManager == null)
            {
                StatusText = "Queue manager not available - using direct export";
                await ExportAsync();
                return;
            }

            string? password = null;
            try
            {
                password = encryptionResult.EnableEncryption 
                    ? encryptionResult.GetPasswordString() 
                    : null;

                IsExporting = true;
                CanExport = false;
                Progress = 0;
                SuccessCount = 0;
                FailCount = 0;

                if (!Directory.Exists(DestinationPath))
                {
                    Directory.CreateDirectory(DestinationPath);
                }

                var totalProfiles = SelectedProfiles.Count;
                var currentProfile = 0;

                foreach (var profile in SelectedProfiles)
                {
                    currentProfile++;
                    StatusText = $"Exporting {profile} ({currentProfile}/{totalProfiles})...";

                    var progressReporter = new Progress<int>(value =>
                    {
                        var overallProgress = ((currentProfile - 1) * 100 + value) / totalProfiles;
                        Progress = overallProgress;
                    });

                    // Use ExportNow which adds to queue and processes immediately with password
                    var result = await _queueManager.ExportNow(
                        profile,
                        DestinationPath,
                        0, // Profile size will be calculated if needed
                        progressReporter,
                        password);

                    if (result.Success)
                    {
                        SuccessCount++;
                    }
                    else
                    {
                        FailCount++;
                        StatusText = $"Export failed for {profile}: {result.ErrorMessage}";
                    }
                }

                Progress = 100;
                var archiveType = encryptionResult.EnableEncryption ? "7z (AES-256 encrypted)" : "ZIP";
                StatusText = $"Export completed! Success: {SuccessCount}, Failed: {FailCount} ({archiveType})";
            }
            catch (Exception ex)
            {
                StatusText = $"Error: {ex.Message}";
            }
            finally
            {
                IsExporting = false;
                CanExport = true;
                
                // SECURITY: Clear password from memory
                ClearPasswordFromMemory(ref password);
                encryptionResult.ClearPassword();
            }
        }

        /// <summary>
        /// Add export operation to queue without starting
        /// </summary>
        [RelayCommand]
        private void AddToQueue()
        {
            if (SelectedProfiles == null || SelectedProfiles.Count == 0)
            {
                StatusText = "Please select at least one profile to export";
                return;
            }

            if (string.IsNullOrWhiteSpace(DestinationPath))
            {
                StatusText = "Please select a destination folder";
                return;
            }

            if (_queueManager == null)
            {
                StatusText = "Queue manager not available";
                return;
            }

            // Note: For queue operations, password will be prompted when the operation is executed
            try
            {
                var addedCount = 0;
                var skippedCount = 0;

                foreach (var profile in SelectedProfiles)
                {
                    try
                    {
                        _queueManager.AddExportOperation(profile, DestinationPath, 0);
                        addedCount++;
                    }
                    catch (InvalidOperationException ex)
                    {
                        // Profile already in queue
                        StatusText = ex.Message;
                        skippedCount++;
                    }
                }

                if (addedCount > 0)
                {
                    StatusText = $"Added {addedCount} profile(s) to export queue";
                    if (skippedCount > 0)
                    {
                        StatusText += $" ({skippedCount} skipped - already in queue)";
                    }
                    StatusText += "\n(Encryption will be prompted when processing queue)";
                }
            }
            catch (Exception ex)
            {
                StatusText = $"Error adding to queue: {ex.Message}";
            }
        }

        [RelayCommand]
        private void BrowseDestination()
        {
            // Generate proper default filename
            string defaultFileName = "export.wizz";
            if (SelectedProfiles != null && SelectedProfiles.Count == 1)
            {
                defaultFileName = ArchiveSettings.GetExportFileName(SelectedProfiles[0]);
            }
            else if (SelectedProfiles != null && SelectedProfiles.Count > 1)
            {
                defaultFileName = $"MultiProfile_backup_{DateTime.Now:yyyyMMdd}.wizz";
            }

            var dialog = new Microsoft.Win32.SaveFileDialog
            {
                Title = "Select export destination",
                FileName = defaultFileName,
                Filter = ArchiveSettings.FileFilter,
                AddExtension = true,
                OverwritePrompt = true
            };

            if (dialog.ShowDialog() == true)
            {
                // Get the directory from the full path
                var folder = System.IO.Path.GetDirectoryName(dialog.FileName);
                if (!string.IsNullOrEmpty(folder))
                {
                    DestinationPath = folder;
                }
            }
        }

        /// <summary>
        /// Securely clear password string from memory
        /// </summary>
        private static void ClearPasswordFromMemory(ref string? password)
        {
            if (password == null) return;
            
            try
            {
                // Overwrite string characters (best effort - strings are immutable in .NET)
                unsafe
                {
                    fixed (char* ptr = password)
                    {
                        for (int i = 0; i < password.Length; i++)
                            ptr[i] = '\0';
                    }
                }
            }
            catch
            {
                // Ignore if unable to clear
            }
            finally
            {
                password = null;
            }
        }
    }
}

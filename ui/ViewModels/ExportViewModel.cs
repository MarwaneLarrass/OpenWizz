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

using System;
using System.Collections.ObjectModel;
using System.IO;
using System.Threading.Tasks;
using System.Windows;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Resources;
using OpenWizz.UI.Views;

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

        [ObservableProperty]
        private bool _verifyAfterExport = false;  // Verify archive integrity after export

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
                StatusText = LocalizationManager.Instance["Export.Export_SelectProfile"];
                return;
            }

            if (string.IsNullOrWhiteSpace(DestinationPath))
            {
                StatusText = LocalizationManager.Instance["Export.Export_SelectDestination"];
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

                // Extract folder from destination path (may be full file path with custom filename)
                var destinationFolder = Path.GetDirectoryName(DestinationPath) ?? DestinationPath;
                var customFileName = Path.GetFileName(DestinationPath);
                bool isFullPath = !string.IsNullOrEmpty(customFileName) && customFileName.Contains(".");

                if (!Directory.Exists(destinationFolder))
                {
                    Directory.CreateDirectory(destinationFolder);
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

                    // Pass folder to C++ API (it generates the filename automatically)
                    var result = await Task.Run(() => 
                        _coreApi.ExportProfile(profile, destinationFolder, progressReporter, password));

                    string? finalArchivePath = null;
                    
                    // If user specified a custom filename, rename the generated file
                    if (result.Success && isFullPath && totalProfiles == 1)
                    {
                        var generatedFileName = ArchiveSettings.GetExportFileName(profile);
                        var generatedPath = Path.Combine(destinationFolder, generatedFileName);
                        var targetPath = DestinationPath;

                        if (File.Exists(generatedPath) && !generatedPath.Equals(targetPath, StringComparison.OrdinalIgnoreCase))
                        {
                            try
                            {
                                // Delete target if it exists (SaveFileDialog already prompted for overwrite)
                                if (File.Exists(targetPath))
                                {
                                    File.Delete(targetPath);
                                }
                                File.Move(generatedPath, targetPath);
                                finalArchivePath = targetPath;
                            }
                            catch (Exception ex)
                            {
                                StatusText = $"Export succeeded but failed to rename: {ex.Message}";
                                finalArchivePath = generatedPath;
                            }
                        }
                        else
                        {
                            finalArchivePath = generatedPath;
                        }
                    }
                    else if (result.Success)
                    {
                        var generatedFileName = ArchiveSettings.GetExportFileName(profile);
                        finalArchivePath = Path.Combine(destinationFolder, generatedFileName);
                    }

                    if (result.Success)
                    {
                        SuccessCount++;
                        
                        // Verify archive if option is enabled
                        if (VerifyAfterExport && finalArchivePath != null && File.Exists(finalArchivePath))
                        {
                            await VerifyExportedArchive(finalArchivePath);
                        }
                    }
                    else
                    {
                        FailCount++;
                    }
                }

                Progress = 100;
                StatusText = $"Export completed! Success: {SuccessCount}, Failed: {FailCount} (.wizz.zst)";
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
                StatusText = LocalizationManager.Instance["Export.Export_SelectProfile"];
                return;
            }

            if (string.IsNullOrWhiteSpace(DestinationPath))
            {
                StatusText = LocalizationManager.Instance["Export.Export_SelectDestination"];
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

                // Extract folder from destination path (may be full file path with custom filename)
                var destinationFolder = Path.GetDirectoryName(DestinationPath) ?? DestinationPath;
                var customFileName = Path.GetFileName(DestinationPath);
                bool isFullPath = !string.IsNullOrEmpty(customFileName) && customFileName.Contains(".");

                if (!Directory.Exists(destinationFolder))
                {
                    Directory.CreateDirectory(destinationFolder);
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
                        destinationFolder,
                        0, // Profile size will be calculated if needed
                        progressReporter,
                        password);

                    // If user specified a custom filename, rename the generated file
                    if (result.Success && isFullPath && totalProfiles == 1)
                    {
                        var generatedFileName = ArchiveSettings.GetExportFileName(profile);
                        var generatedPath = Path.Combine(destinationFolder, generatedFileName);
                        var targetPath = DestinationPath;

                        if (File.Exists(generatedPath) && !generatedPath.Equals(targetPath, StringComparison.OrdinalIgnoreCase))
                        {
                            try
                            {
                                // Delete target if it exists (SaveFileDialog already prompted for overwrite)
                                if (File.Exists(targetPath))
                                {
                                    File.Delete(targetPath);
                                }
                                File.Move(generatedPath, targetPath);
                            }
                            catch (Exception ex)
                            {
                                StatusText = $"Export succeeded but failed to rename: {ex.Message}";
                            }
                        }
                    }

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
                StatusText = $"Export completed! Success: {SuccessCount}, Failed: {FailCount} (.wizz.zst)";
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
                StatusText = LocalizationManager.Instance["Export.Export_SelectProfile"];
                return;
            }

            if (string.IsNullOrWhiteSpace(DestinationPath))
            {
                StatusText = LocalizationManager.Instance["Export.Export_SelectDestination"];
                return;
            }

            if (_queueManager == null)
            {
                StatusText = "Queue manager not available";
                return;
            }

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
            string defaultFileName = "export.wizz.zst";
            if (SelectedProfiles != null && SelectedProfiles.Count == 1)
            {
                defaultFileName = ArchiveSettings.GetExportFileName(SelectedProfiles[0]);
            }
            else if (SelectedProfiles != null && SelectedProfiles.Count > 1)
            {
                defaultFileName = $"MultiProfile_backup_{DateTime.Now:yyyyMMdd}.wizz.zst";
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
                // Store the complete file path (directory + filename) chosen by user
                // This allows user to customize the export filename
                DestinationPath = dialog.FileName;
            }
        }

        /// <summary>
        /// Securely clear password string from memory.
        /// Delegates to AdvancedSecurityService for native-backed implementation.
        /// </summary>
        private static void ClearPasswordFromMemory(ref string? password)
        {
            AdvancedSecurityService.ClearFromMemory(ref password);
        }

        /// <summary>
        /// Verify exported archive integrity.
        /// </summary>
        private async Task VerifyExportedArchive(string archivePath)
        {
            try
            {
                var originalStatus = StatusText;
                StatusText = $"Verifying {Path.GetFileName(archivePath)}...";

                var service = new Services.AdvancedArchiveService();
                var result = await service.VerifyArchiveAsync(archivePath, Services.VerificationLevel.Quick);

                if (result.Success)
                {
                    StatusText = $"{originalStatus} - Verified ✓";
                }
                else
                {
                    StatusText = $"{originalStatus} - Verification failed: {result.ErrorMessage}";
                    
                    var loc = LocalizationManager.Instance;
                    Application.Current.Dispatcher.Invoke(() =>
                    {
                        ModernMessageBox.Show(
                            string.Format(loc["Export.Export_VerificationFailed"],
                                Path.GetFileName(archivePath),
                                result.ErrorMessage),
                            loc["Export.Export_VerificationWarningTitle"],
                            ModernMessageBoxType.Warning,
                            ModernMessageBoxButtons.OK,
                            Application.Current.MainWindow);
                    });
                }
            }
            catch (Exception ex)
            {
                StatusText = $"{StatusText} - Verification error: {ex.Message}";
            }
        }
    }
}

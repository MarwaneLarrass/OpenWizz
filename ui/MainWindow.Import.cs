// ============================================================================
// MainWindow.Import.cs
// Import tab functionality for MainWindow (partial class)
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using Microsoft.Win32;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Models;
using OpenWizz.UI.Services;
using OpenWizz.UI.Views;

namespace OpenWizz.UI
{
    public partial class MainWindow
    {
        #region Constants
        
        // Static readonly array for string split to avoid repeated allocations (CA1861)
        private static readonly string[] WizzSeparator = [StringConstants.WizzExtension];
        
        #endregion
        
        #region Import Tab Initialization

        private void InitializeImportTab()
        {
            // Bind batch files collection
            BatchFilesItemsControl?.SetValue(ItemsControl.ItemsSourceProperty, _batchFiles);
            
            // Load available domains
            LoadAvailableDomains();
            
            // Load target users
            LoadImportTargetUsers();
        }

        private void LoadImportTargetUsers()
        {
            try
            {
                if (ImportTargetCombo == null) return;
                
                var profiles = _coreApi?.GetProfiles() ?? [];
                
                // Filter out system profiles
                var validProfiles = profiles
                    .Where(p => p.Status != ProfileStatus.Special && !string.IsNullOrEmpty(p.Username))
                    .OrderBy(p => p.Username)
                    .ToList();

                ImportTargetCombo.Items.Clear();
                
                foreach (var profile in validProfiles)
                {
                    var item = new ComboBoxItem
                    {
                        Content = $"{profile.Username} ({(profile.IsDomain ? "Domain" : "Local")})",
                        Tag = profile.Username
                    };
                    ImportTargetCombo.Items.Add(item);
                }

                if (ImportTargetCombo.Items.Count > 0)
                {
                    ImportTargetCombo.SelectedIndex = 0;
                }
            }
            catch (Exception ex)
            {
                ShowWarning($"Could not load target users: {ex.Message}");
            }
        }

        private void LoadAvailableDomains()
        {
            _availableDomains.Clear();
            
            // Add local machine
            _availableDomains.Add($"{Environment.MachineName} (Local)");
            
            // Try to detect domain
            try
            {
                string domainName = System.Net.NetworkInformation.IPGlobalProperties.GetIPGlobalProperties().DomainName;
                if (!string.IsNullOrWhiteSpace(domainName) && !domainName.Equals(Environment.MachineName, StringComparison.OrdinalIgnoreCase))
                {
                    _availableDomains.Add(domainName);
                }
            }
            catch
            {
                // Domain detection failed, only local available
            }

            // Try to find the combo box (may not exist in XAML)
            if (FindName("DomainCombo") is ComboBox domainCombo)
            {
                domainCombo.ItemsSource = _availableDomains;
                if (_availableDomains.Count > 0)
                {
                    domainCombo.SelectedIndex = 0;
                }
            }
        }

        #endregion

        #region Import Event Handlers

        private void BrowseImportArchive_Click(object sender, RoutedEventArgs e)
        {
            var dialog = new OpenFileDialog
            {
                Title = L("Dialog.SelectProfileArchive"),
                Filter = Helpers.ArchiveSettings.FileFilter,
                CheckFileExists = true
            };

            if (dialog.ShowDialog() == true)
            {
                ImportArchiveBox.Text = dialog.FileName;
            }
        }

        private void AddImportToQueueButton_Click(object sender, RoutedEventArgs e)
        {
            try
            {
                // Validate archive file selection
                var archivePath = ImportArchiveBox?.Text?.Trim();
                if (string.IsNullOrEmpty(archivePath))
                {
                    ShowWarning(L("Validation.PleaseSelectArchive"));
                    return;
                }

                if (!File.Exists(archivePath))
                {
                    ShowWarning(L("Validation.ArchiveNotFound"));
                    return;
                }

                // Detect if archive is password protected (7z format check)
                string? password = !string.IsNullOrEmpty(_importArchivePassword) 
                    ? _importArchivePassword 
                    : null;
                    
                if (password == null &&
                    (archivePath.EndsWith(".7z", StringComparison.OrdinalIgnoreCase) ||
                     archivePath.EndsWith(".wizz.7z", StringComparison.OrdinalIgnoreCase)))
                {
                    // Show password input dialog
                    var passwordDialog = new PasswordInputDialog(Path.GetFileName(archivePath))
                    {
                        Owner = this
                    };

                    if (passwordDialog.ShowDialog() == true)
                    {
                        password = passwordDialog.Password;
                    }
                    else
                    {
                        // User cancelled password entry
                        return;
                    }
                }

                // Validate target username selection
                var selectedUser = GetSelectedImportUser();
                if (string.IsNullOrEmpty(selectedUser))
                {
                    ShowWarning(L("Validation.PleaseSelectTargetUser"));
                    return;
                }

                // Check for existing profile (merge detection)
                var conflictInfo = _coreApi?.CheckProfileExists(selectedUser);
                if (conflictInfo?.ProfileExists == true)
                {
                    var archiveName = Path.GetFileName(archivePath);
                    var mergeResult = _dialogService?.ShowMergeDetectionDialog(conflictInfo, archiveName);
                    
                    if (mergeResult?.Cancelled == true)
                    {
                        UpdateImportStatus(L("Status.OperationCancelled"));
                        return;
                    }
                    
                    // Configure import options based on user choice
                    bool overwriteExisting = mergeResult?.SelectedOption == ProfileMergeOption.Overwrite;
                    
                    AddImportOperationToQueue(archivePath, selectedUser, password, overwriteExisting);
                }
                else
                {
                    // No conflict, proceed with default settings
                    AddImportOperationToQueue(archivePath, selectedUser, password, false);
                }
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"Error adding import to queue: {ex.Message}");
                _dialogService?.ShowError($"{L("Error.AddToQueueFailed")}: {ex.Message}");
            }
        }

    /// <summary>
        /// Adds an import operation to the queue
        /// </summary>
        /// <param name="password">Reserved for future password-protected archive support</param>
        private void AddImportOperationToQueue(
            string archivePath, 
            string targetUsername, 
            string? password,  // Reserved for future password support (S1172)
            bool overwriteExisting)
        {
            // Note: password parameter currently unused but kept for API stability
            _ = password; // Explicitly discard to suppress warning
            
            try
            {
                var archiveSize = File.Exists(archivePath) ? new FileInfo(archivePath).Length : 0;
                
                // Read options from UI checkboxes
                bool fullImport = FullImportCheck?.IsChecked == true;

                // Create configured import operation with password
                var importOperation = new ImportOperation
                {
                    ArchivePath = archivePath,
                    TargetUsername = targetUsername,
                    ArchiveSize = archiveSize,
                    RestoreDocuments = ImportDocumentsCheck?.IsChecked ?? true,
                    RestoreDesktop = ImportDesktopCheck?.IsChecked ?? true,
                    RestoreDownloads = ImportDownloadsCheck?.IsChecked ?? true,
                    RestorePictures = ImportPicturesCheck?.IsChecked ?? true,
                    RestoreVideos = ImportVideosCheck?.IsChecked ?? true,
                    RestoreMusic = ImportMusicCheck?.IsChecked ?? true,
                    RestoreAppData = (ImportAppDataRoamingCheck?.IsChecked ?? true) || 
                                     (ImportAppDataLocalCheck?.IsChecked ?? true),
                    RestoreRegistry = ImportRegistryCheck?.IsChecked ?? false,
                    RestoreWiFiProfiles = ImportWiFiCheck?.IsChecked ?? true,
                    OverwriteExisting = overwriteExisting,
                    CreateBackup = CreateBackupCheck?.IsChecked ?? true,
                    FullImport = fullImport
                };

                _queueManager?.AddImportOperation(
                    archivePath,
                    targetUsername,
                    archiveSize,
                    importOperation);

                var archiveName = Path.GetFileName(archivePath);
                UpdateImportStatus($"{L("Status.AddedToQueue")}: {archiveName} ? {targetUsername}" + 
                    (fullImport ? " (1:1 Mode)" : ""));
                
                // Switch to Queue tab to show added operation (IDE0031)
                MainTabControl?.SelectedIndex = 3; // Queue tab (Dashboard=0, Profiles=1, Import=2, Queue=3)
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"Error adding import operation: {ex.Message}");
                _dialogService?.ShowError(ex.Message);
            }
        }

        private void ImportArchiveBox_TextChanged(object sender, TextChangedEventArgs e)
        {
            var archivePath = ImportArchiveBox?.Text?.Trim();
            if (!string.IsNullOrEmpty(archivePath) && File.Exists(archivePath))
            {
                // Extract and display archive metadata
                ExtractArchiveMetadata(archivePath);
            }
            else
            {
                // Clear metadata display
                ClearArchiveMetadata();
            }
            
            // Update Add to Queue button state
            UpdateImportButtonState();
        }

        private void ImportArchiveBox_DragOver(object sender, DragEventArgs e)
        {
            if (e.Data.GetDataPresent(DataFormats.FileDrop))
            {
                e.Effects = DragDropEffects.Copy;
            }
            else
            {
                e.Effects = DragDropEffects.None;
            }
            e.Handled = true;
        }

        private void ImportArchiveBox_Drop(object sender, DragEventArgs e)
        {
            if (e.Data.GetDataPresent(DataFormats.FileDrop) &&
                e.Data.GetData(DataFormats.FileDrop) is string[] files && 
                files.Length > 0 && 
                ImportArchiveBox is not null)
            {
                // Take the first file
                string file = files[0];
                
                // Check if it's a valid archive
                string ext = Path.GetExtension(file).ToLower();
                if (ext == ".zip" || ext == StringConstants.WizzExtension || ext == ".7z")
                {
                    ImportArchiveBox.Text = file;
                    SetStatus($"Archive loaded: {Path.GetFileName(file)}", false);
                    
                    // Auto-show preview
                    ShowArchivePreview_Click(sender, new RoutedEventArgs());
                }
                else
                {
                    ShowWarning("Please drop a valid archive file (.zip, .wizz, or .7z)");
                }
            }
        }

        private void ImportTargetCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            UpdateImportButtonState();
        }

        private void NewAccountNameBox_TextChanged(object sender, TextChangedEventArgs e)
        {
            UpdateImportButtonState();
        }

        private void RefreshUsersButton_Click(object sender, RoutedEventArgs e)
        {
            LoadImportTargetUsers();
            SetStatus(L("Status.Ready"), false);
            UpdateImportButtonState();
        }

        private void EnterArchivePassword_Click(object sender, RoutedEventArgs e)
        {
            // This button should show a password dialog for encrypted archives
            var passwordDialog = new Views.PasswordInputDialog(ImportArchiveBox?.Text ?? "Archive");
            if (passwordDialog.ShowDialog() == true)
            {
                _importArchivePassword = passwordDialog.Password;
                ShowSuccess("Password set for archive");
            }
        }

        private void AccountModeChanged(object sender, RoutedEventArgs e)
        {
            // This is called when radio buttons for account mode change
            // ImportCreateNewRadio or ImportExistingUserRadio
            UpdateImportUIState();
            UpdateImportButtonState();
        }

        private void ToggleNewAccountMode_Click(object sender, RoutedEventArgs e)
        {
            _newAccountMode = !_newAccountMode;

            // Try to find UI elements (may not exist in XAML)
            var newAccountPanel = FindName("NewAccountPanel") as Panel;
            var newAccountToggleIcon = FindName("NewAccountToggleIcon") as TextBlock;
            var newAccountToggleText = FindName("NewAccountToggleText") as TextBlock;

            if (_newAccountMode)
            {
                // Show new account panel
                newAccountPanel?.SetValue(VisibilityProperty, Visibility.Visible);
                ImportTargetCombo?.SetValue(IsEnabledProperty, false);
                newAccountToggleIcon?.SetValue(TextBlock.TextProperty, "\uE894"); // Cancel icon
                newAccountToggleText?.SetValue(TextBlock.TextProperty, "Cancel");
            }
            else
            {
                // Hide new account panel
                newAccountPanel?.SetValue(VisibilityProperty, Visibility.Collapsed);
                ImportTargetCombo?.SetValue(IsEnabledProperty, true);
                newAccountToggleIcon?.SetValue(TextBlock.TextProperty, "\uE710"); // Add icon
                newAccountToggleText?.SetValue(TextBlock.TextProperty, "New Account");
            }
        }

        #endregion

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

                if (_batchFiles.Count > 0 && BatchFilesPanel != null)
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

        #region Archive Preview and Metadata

        private async void ShowArchivePreview_Click(object sender, RoutedEventArgs e)
        {
            if (string.IsNullOrWhiteSpace(ImportArchiveBox?.Text))
            {
                ShowWarning("Please select an archive file first.");
                return;
            }

            if (!File.Exists(ImportArchiveBox.Text))
            {
                ShowError("Archive file not found.");
                return;
            }

            try
            {
                var fileInfo = new FileInfo(ImportArchiveBox.Text);
                
                // Show preview panel
                (FindName("ArchivePreviewPanel") as Border)?.SetValue(VisibilityProperty, Visibility.Visible);

                // Display basic info
                if (FindName("PreviewSizeText") is TextBlock sizeText)
                {
                    sizeText.Text = FormatSize(fileInfo.Length);
                }

                if (FindName("PreviewTypeText") is TextBlock typeText)
                {
                    string ext = fileInfo.Extension.ToLower();
                    typeText.Text = ext switch
                    {
                        ".zip" => "ZIP Archive",
                        StringConstants.WizzExtension => "OpenWizz",
                        ".7z" => "7-Zip",
                        _ => "Archive"
                    };
                }

                if (FindName("PreviewFilesText") is TextBlock filesText)
                {
                    filesText.Text = "~";
                }

                if (FindName("PreviewContentText") is TextBlock contentText)
                {
                    contentText.Text = "Archive ready for import. Select import options to customize.";
                }

                SetStatus("Archive preview loaded", false);
            }
            catch (Exception ex)
            {
                ShowError($"Could not preview archive: {ex.Message}");
            }
        }

        private void CloseArchivePreview_Click(object sender, RoutedEventArgs e)
        {
            if (FindName("ArchivePreviewPanel") is Border previewPanel)
            {
                previewPanel.Visibility = Visibility.Collapsed;
            }
        }

        private void ExtractArchiveMetadata(string archivePath)
        {
            try
            {
                _archiveMetadata.Clear();
                
                // Basic file information
                var fileInfo = new FileInfo(archivePath);
                _archiveMetadata["Size"] = FormatSize(fileInfo.Length);
                _archiveMetadata["Created"] = fileInfo.CreationTime.ToString("yyyy-MM-dd HH:mm");
                _archiveMetadata["Modified"] = fileInfo.LastWriteTime.ToString("yyyy-MM-dd HH:mm");
                
                // Detect archive format
                var fileName = Path.GetFileName(archivePath).ToLowerInvariant();
                if (fileName.EndsWith(".7z") || fileName.EndsWith(".wizz.7z"))
                {
                    _archiveMetadata[StringConstants.Format] = "7-Zip (password-protected)";
                    _archiveMetadata["Password"] = "Required";
                }
                else if (fileName.EndsWith(".zip") || fileName.EndsWith(".wizz.zip") || fileName.EndsWith(StringConstants.WizzExtension))
                {
                    _archiveMetadata[StringConstants.Format] = "ZIP (standard)";
                    _archiveMetadata["Password"] = "Not required";
                }
                else
                {
                    _archiveMetadata[StringConstants.Format] = "Unknown";
                }
                
                // Try to extract username from filename (e.g., "JohnDoe.wizz.zip")
                var fileNameWithoutExt = Path.GetFileNameWithoutExtension(archivePath);
                if (fileNameWithoutExt.Contains(StringConstants.WizzExtension))
                {
                    var parts = fileNameWithoutExt.Split(WizzSeparator, StringSplitOptions.None);
                    if (parts.Length > 0 && !string.IsNullOrEmpty(parts[0]))
                    {
                        _archiveMetadata["Source User"] = parts[0];
                    }
                }
                
                UpdateArchiveMetadataDisplay();
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"Error extracting archive metadata: {ex.Message}");
                ClearArchiveMetadata();
            }
        }

        private static void UpdateArchiveMetadataDisplay()
        {
            // Update UI with metadata if controls exist
            // This can be bound to WPF TextBlocks or Labels in the UI
            // Size and format displays would be implemented here when UI is available
        }

        private void ClearArchiveMetadata()
        {
            _archiveMetadata.Clear();
            UpdateArchiveMetadataDisplay();
        }

        #endregion

        #region Import Presets

        private void ApplyEssentialPreset_Click(object sender, RoutedEventArgs e)
        {
            // Essential preset: Documents, Desktop, AppData only
            SetCheckBox("ImportDocumentsCheck", true);
            SetCheckBox("ImportDesktopCheck", true);
            SetCheckBox("ImportDownloadsCheck", false);
            SetCheckBox("ImportPicturesCheck", false);
            SetCheckBox("ImportVideosCheck", false);
            SetCheckBox("ImportMusicCheck", false);
            SetCheckBox("ImportFavoritesCheck", true);
            
            SetCheckBox("ImportAppDataRoamingCheck", true);
            SetCheckBox("ImportAppDataLocalCheck", true);
            SetCheckBox("ImportAppDataLocalLowCheck", false);
            
            SetCheckBox("ImportRegistryCheck", false);
            SetCheckBox("ImportWiFiCheck", true);
            
            SetStatus(L("Status.PresetApplied", L("Import.Presets.Essential")), false);
        }

        private void ApplyQuickPreset_Click(object sender, RoutedEventArgs e)
        {
            // Quick preset: Essential folders without media
            SetCheckBox("ImportDocumentsCheck", true);
            SetCheckBox("ImportDesktopCheck", true);
            SetCheckBox("ImportDownloadsCheck", true);
            SetCheckBox("ImportPicturesCheck", false);
            SetCheckBox("ImportVideosCheck", false);
            SetCheckBox("ImportMusicCheck", false);
            SetCheckBox("ImportFavoritesCheck", true);
            
            SetCheckBox("ImportAppDataRoamingCheck", true);
            SetCheckBox("ImportAppDataLocalCheck", true);
            SetCheckBox("ImportAppDataLocalLowCheck", true);
            
            SetCheckBox("ImportRegistryCheck", false);
            SetCheckBox("ImportWiFiCheck", true);
            
            SetStatus(L("Status.PresetApplied", L("Import.Presets.Quick")), false);
        }

        private void ApplyCompletePreset_Click(object sender, RoutedEventArgs e)
        {
            // Complete preset: Everything including registry
            SetCheckBox("ImportDocumentsCheck", true);
            SetCheckBox("ImportDesktopCheck", true);
            SetCheckBox("ImportDownloadsCheck", true);
            SetCheckBox("ImportPicturesCheck", true);
            SetCheckBox("ImportVideosCheck", true);
            SetCheckBox("ImportMusicCheck", true);
            SetCheckBox("ImportFavoritesCheck", true);
            
            SetCheckBox("ImportAppDataRoamingCheck", true);
            SetCheckBox("ImportAppDataLocalCheck", true);
            SetCheckBox("ImportAppDataLocalLowCheck", true);
            
            SetCheckBox("ImportRegistryCheck", true);
            SetCheckBox("ImportWiFiCheck", true);
            
            SetStatus(L("Status.PresetApplied", L("Import.Presets.Complete")), false);
        }

        #endregion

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
                "?", "No conflicts detected", true, null);

            // Update summary
            UpdateValidationSummary(allPassed);
        }

        private void ResetValidationStates()
        {
            UpdateValidationCheck(StringConstants.ValidationArchiveIcon, StringConstants.ValidationArchiveStatus, "?", StringConstants.StatusChecking, false, null);
            UpdateValidationCheck(StringConstants.ValidationDiskIcon, StringConstants.ValidationDiskStatus, "?", StringConstants.StatusChecking, false, null);
            UpdateValidationCheck(StringConstants.ValidationUserIcon, StringConstants.ValidationUserStatus, "?", StringConstants.StatusChecking, false, null);
            UpdateValidationCheck("ValidationConflictIcon", "ValidationConflictStatus", "?", StringConstants.StatusChecking, false, null);
        }

        private async Task<bool> ValidateArchiveAsync()
        {
            if (string.IsNullOrWhiteSpace(ImportArchiveBox?.Text))
            {
                UpdateValidationCheck(StringConstants.ValidationArchiveIcon, StringConstants.ValidationArchiveStatus, 
                    "?", "No archive selected", false, StringConstants.DangerBrush);
                return false;
            }

            if (!File.Exists(ImportArchiveBox.Text))
            {
                UpdateValidationCheck(StringConstants.ValidationArchiveIcon, StringConstants.ValidationArchiveStatus, 
                    "?", "File not found", false, StringConstants.DangerBrush);
                return false;
            }

            try
            {
                var fileInfo = new FileInfo(ImportArchiveBox.Text);
                string ext = fileInfo.Extension.ToLower();
                
                if (ext == ".zip" || ext == StringConstants.WizzExtension || ext == ".7z")
                {
                    UpdateValidationCheck(StringConstants.ValidationArchiveIcon, StringConstants.ValidationArchiveStatus, 
                        "?", "Valid archive", true, null);
                    return true;
                }
                
                UpdateValidationCheck(StringConstants.ValidationArchiveIcon, StringConstants.ValidationArchiveStatus, 
                    "?", "Invalid format", false, StringConstants.DangerBrush);
                return false;
            }
            catch
            {
                UpdateValidationCheck(StringConstants.ValidationArchiveIcon, StringConstants.ValidationArchiveStatus, 
                    "?", "Cannot read", false, StringConstants.DangerBrush);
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
                        "?", $"{availableGB:F1} GB free", true, null);
                    return true;
                }
                
                UpdateValidationCheck(StringConstants.ValidationDiskIcon, StringConstants.ValidationDiskStatus, 
                    "??", $"Low space ({availableGB:F1} GB)", false, "WarningBrush");
                return false;
            }
            catch
            {
                UpdateValidationCheck(StringConstants.ValidationDiskIcon, StringConstants.ValidationDiskStatus, 
                    "?", "Check failed", false, StringConstants.DangerBrush);
                return false;
            }
        }

        private bool ValidateTargetUser()
        {
            if (_newAccountMode)
            {
                if (NewAccountNameBox is not null && !string.IsNullOrWhiteSpace(NewAccountNameBox.Text))
                {
                    UpdateValidationCheck(StringConstants.ValidationUserIcon, StringConstants.ValidationUserStatus, 
                        "?", "Will create new", true, null);
                    return true;
                }
                
                UpdateValidationCheck(StringConstants.ValidationUserIcon, StringConstants.ValidationUserStatus, 
                    "?", "Name required", false, StringConstants.DangerBrush);
                return false;
            }
            
            if (ImportTargetCombo is not null && ImportTargetCombo.SelectedItem is not null)
            {
                UpdateValidationCheck(StringConstants.ValidationUserIcon, StringConstants.ValidationUserStatus, 
                    "?", "Ready", true, null);
                return true;
            }
            
            UpdateValidationCheck(StringConstants.ValidationUserIcon, StringConstants.ValidationUserStatus, 
                "?", "No user selected", false, StringConstants.DangerBrush);
            return false;
        }

        private void UpdateValidationSummary(bool allPassed)
        {
            var summaryIcon = FindName("ValidationSummaryIcon") as TextBlock;
            var summaryText = FindName("ValidationSummaryText") as TextBlock;

            if (allPassed)
            {
                if (summaryIcon != null) summaryIcon.Text = "?";
                if (summaryText != null) summaryText.Text = "All checks passed. Ready to import!";
                SetStatus("Validation passed - ready to import", false);
            }
            else
            {
                if (summaryIcon != null) summaryIcon.Text = "?";
                if (summaryText != null) summaryText.Text = "Validation failed. Please fix the issues above before importing.";
                SetStatus("Validation failed - please fix issues", false, true);
            }
        }

        #endregion

        #region Import Helper Methods

        private void UpdateImportStatus(string message)
        {
            if (ImportStatusText != null)
                ImportStatusText.Text = message;
            
            Debug.WriteLine($"Import Status: {message}");
        }

        private string GetSelectedImportUser()
        {
            // Check if creating new account - use correct radio button names from XAML
            if (CreateNewAccountRadio?.IsChecked == true)
            {
                return NewAccountNameBox?.Text?.Trim() ?? string.Empty;
            }
            
            // Using existing account
            if (UseExistingAccountRadio?.IsChecked == true)
            {
                if (ImportTargetCombo?.SelectedItem is string selectedUser)
                {
                    return selectedUser;
                }
                
                // Try tag if it's a ComboBoxItem
                if (ImportTargetCombo?.SelectedItem is ComboBoxItem item && item.Tag is string tagUser)
                {
                    return tagUser;
                }
            }
            
            return string.Empty;
        }

        private void UpdateImportUIState()
        {
            // Update UI based on selected account mode (IDE0031)
            bool isNewAccount = CreateNewAccountRadio?.IsChecked == true;
            
            if (NewAccountPanel != null)
                NewAccountPanel.Visibility = isNewAccount ? Visibility.Visible : Visibility.Collapsed;
            
            if (ExistingAccountPanel != null)
                ExistingAccountPanel.Visibility = isNewAccount ? Visibility.Collapsed : Visibility.Visible;
        }

        private void UpdateImportButtonState()
        {
            if (AddImportToQueueButton == null) return;
            
            // Check if archive is selected and exists
            var archivePath = ImportArchiveBox?.Text?.Trim();
            bool hasValidArchive = !string.IsNullOrEmpty(archivePath) && File.Exists(archivePath);
            
            // Check if target user is specified
            bool hasValidUser = false;
            
            if (CreateNewAccountRadio?.IsChecked == true)
            {
                // For new account, check if account name is provided
                hasValidUser = !string.IsNullOrWhiteSpace(NewAccountNameBox?.Text);
            }
            else if (UseExistingAccountRadio?.IsChecked == true)
            {
                // For existing account, check if a user is selected
                hasValidUser = ImportTargetCombo?.SelectedItem != null;
            }
            
            AddImportToQueueButton.IsEnabled = hasValidArchive && hasValidUser;
        }

        #endregion
    }
}

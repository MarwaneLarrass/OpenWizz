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

namespace OpenWizz.UI;

public partial class MainWindow
{
    #region Constants
    
    // Static readonly array for string split to avoid repeated allocations (CA1861)
    private static readonly string[] _wizzSeparator = [StringConstants.WizzExtension];
    
    #endregion
        
        #region Import Tab Initialization

        private void InitializeImportTab()
        {
            // Bind batch files collection
            if (BatchFilesItemsControl is not null)
            {
                BatchFilesItemsControl.ItemsSource = _batchEntries;
            }
            
            // Load available domains
            LoadAvailableDomains();
            
            // Load target users
            LoadImportTargetUsers();
        }

        private void LoadImportTargetUsers()
        {
            try
            {
                if (ImportTargetCombo is null)
                {
                    return;
                }
                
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
            var selectedPath = ProfileSelectionDialog.ShowDialog(L("Dialog.SelectProfileArchive"));
            
            if (!string.IsNullOrEmpty(selectedPath))
            {
                ImportArchiveBox.Text = selectedPath;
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

                // Validate using ArchiveSettings (supports both .wizz folders and .wizz.zst files)
                if (!ArchiveSettings.IsValidArchive(archivePath))
                {
                    ShowWarning(L("Validation.ArchiveNotFound"));
                    return;
                }

                // Detect if archive is password protected (7z format check)
                string? password = !string.IsNullOrEmpty(_importArchivePassword) 
                    ? _importArchivePassword 
                    : null;
                    
                if (password is null &&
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
        /// <param name="password">Archive decryption password (not the account password)</param>
        private void AddImportOperationToQueue(
            string archivePath, 
            string targetUsername, 
            string? password,  // Archive decryption password
            bool overwriteExisting)
        {
            try
            {
                var archiveSize = File.Exists(archivePath) ? new FileInfo(archivePath).Length : 0;
                
                // Read options from UI checkboxes
                bool fullImport = FullImportCheck?.IsChecked == true;
                
                // Get account password from PasswordBox (only if creating new account)
                string? accountPassword = null;
                if (CreateNewAccountRadio?.IsChecked == true && NewAccountPasswordBox is not null)
                {
                    accountPassword = NewAccountPasswordBox.Password;
                    // If empty, keep as null (will let C++ decide based on policy)
                    if (string.IsNullOrEmpty(accountPassword))
                    {
                        accountPassword = null;
                    }
                }

                // Create configured import operation
                var importOperation = new ImportOperation
                {
                    ArchivePath = archivePath,
                    TargetUsername = targetUsername,
                    ArchiveSize = archiveSize,
                    AccountPassword = accountPassword,  // Set the account password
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
                var statusMessage = $"{L("Shared.Status_AddedToQueue")}: {archiveName} → {targetUsername}" +
                    (fullImport ? " (1:1 Mode)" : "");
                
                UpdateImportStatus(statusMessage);
                
                // Show confirmation dialog with option to go to Queue (similar to export flow)
                var result = ThemedMessageBoxWindow.Show(
                    statusMessage + "\n\n" + L("Shared.Message_GoToQueueNow"),
                    L("Shared.Message_AddedToQueue"),
                    MessageBoxButton.YesNo,
                    MessageBoxImage.Information,
                    this);
                
                // Only redirect if user chooses Yes
                if (result == MessageBoxResult.Yes)
                {
                    MainTabControl.SelectedIndex = 2; // Queue tab (Profiles=0, Import=1, Queue=2, Settings=3)
                }
                else
                {
                    SetStatus(statusMessage, false);
                }
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"Error adding import operation: {ex.Message}");
                _dialogService?.ShowError(ex.Message);
            }
        }

        /// <summary>
        /// Handles ImportArchiveBox text changes and auto-fills domain/username from archive
        /// </summary>
        private async void ImportArchiveBox_TextChanged(object sender, TextChangedEventArgs e)
        {
            var archivePath = ImportArchiveBox?.Text?.Trim();
            
            // Update import button state
            UpdateImportButtonState();
            
            if (string.IsNullOrEmpty(archivePath) || !File.Exists(archivePath))
            {
                // Clear metadata and hide archive info panel
                ClearArchiveMetadata();
                ArchiveInfoPanel?.SetValue(VisibilityProperty, Visibility.Collapsed);
                return;
            }

            try
            {
                // Extract basic metadata
                ExtractArchiveMetadata(archivePath);
                
                // Show archive info panel
                ArchiveInfoPanel?.SetValue(VisibilityProperty, Visibility.Visible);
                
                // Try to auto-fill domain and username from filename
                await Task.Run(() =>
                {
                    Dispatcher.Invoke(() => ExtractUserInfoFromFilename(archivePath));
                });
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"Error loading archive metadata: {ex.Message}");
            }
        }
        
        /// <summary>
        /// Extracts domain and username from archive filename
        /// Supports formats: "DOMAIN\\username.wizz.zst" or "username.wizz.zst"
        /// Note: Usernames may contain dots (e.g., "first.last") - do not split on dots
        /// Only split on backslash for domain\\username format
        /// </summary>
        private void ExtractUserInfoFromFilename(string archivePath)
        {
            try
            {
                var fileName = Path.GetFileNameWithoutExtension(archivePath);
                if (!fileName.Contains(StringConstants.WizzExtension))
                {
                    ClearDomainField();
                    return;
                }
                    
                var parts = fileName.Split(_wizzSeparator, StringSplitOptions.RemoveEmptyEntries);
                if (parts.Length == 0)
                {
                    ClearDomainField();
                    return;
                }
                    
                var userPart = parts[0];
                var domainBox = FindName("DomainNameBox") as TextBox;
                var usernameBox = NewAccountNameBox;
                
                // Check if it contains domain (DOMAIN\\username format with backslash)
                // Note: Backslash in filename would be replaced with dash or underscore
                // So we look for domain-username or domain_username pattern only if:
                // 1. First segment is ALL CAPS (typical domain naming)
                // 2. Followed by exactly one more segment
                if (userPart.Contains('\\'))
                {
                    // Explicit domain\\username separator (rare in filenames but possible)
                    var domainUserParts = userPart.Split('\\');
                    if (domainUserParts.Length is 2)
                    {
                        // First part is domain, second is username
                        if (domainBox is not null)
                        {
                            domainBox.Text = domainUserParts[0];
                            domainBox.IsReadOnly = false;
                        }
                        if (usernameBox is not null && string.IsNullOrEmpty(usernameBox.Text))
                        {
                            usernameBox.Text = domainUserParts[1];
                        }
                        
                        // Update detected account display
                        if (FindName("DetectedAccountText") is TextBlock detectedText)
                        {
                            detectedText.Text = $"{domainUserParts[0]}\\{domainUserParts[1]}";
                        }
                        return;
                    }
                }
                
                // No domain detected - treat entire userPart as username (may contain dots)
                ClearDomainField();
                
                if (usernameBox is not null && string.IsNullOrEmpty(usernameBox.Text))
                {
                    usernameBox.Text = userPart;
                }
                
                // Update detected account display
                if (FindName("DetectedAccountText") is TextBlock detectedAccountText)
                {
                    detectedAccountText.Text = userPart;
                }
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"Error extracting user info from filename: {ex.Message}");
                ClearDomainField();
            }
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
                if (ext is ".zip" or StringConstants.WizzExtension or ".7z")
                {
                    ImportArchiveBox.Text = file;
                    SetStatus($"Archive loaded: {Path.GetFileName(file)}", false);
                    
                    // Auto-show preview
                    ShowArchivePreview_Click(sender, new RoutedEventArgs());
                }
                else
                {
                    ShowWarning(L("Import.Import_InvalidArchiveFormat"));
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

        private void DomainNameBox_TextChanged(object sender, TextChangedEventArgs e)
        {
            // When a domain is specified, disable password and admin options
            // Domain accounts are managed by the domain controller
            bool isDomainAccount = !string.IsNullOrWhiteSpace(DomainNameBox?.Text);

            if (NewAccountPasswordBox is not null)
            {
                NewAccountPasswordBox.IsEnabled = !isDomainAccount;
                if (isDomainAccount)
                {
                    NewAccountPasswordBox.Clear();
                }
            }

            if (MakeAdministratorCheck is not null)
            {
                MakeAdministratorCheck.IsEnabled = !isDomainAccount;
                if (isDomainAccount)
                {
                    MakeAdministratorCheck.IsChecked = false;
                }
            }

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
                ShowSuccess(L("Import.Import_PasswordSetForArchive"));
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
                newAccountToggleText?.SetValue(TextBlock.TextProperty, L("Shared.Common_Cancel"));
            }
            else
            {
                // Hide new account panel
                newAccountPanel?.SetValue(VisibilityProperty, Visibility.Collapsed);
                ImportTargetCombo?.SetValue(IsEnabledProperty, true);
                newAccountToggleIcon?.SetValue(TextBlock.TextProperty, "\uE710"); // Add icon
                newAccountToggleText?.SetValue(TextBlock.TextProperty, L("Import.Import_NewAccount"));
            }
        }

        #endregion

        // ============================================================================
        // The following functionality has been moved to separate partial class files:
        // - MainWindow.Import.Batch.cs      - Batch import file handling
        // - MainWindow.Import.Metadata.cs   - Archive preview and metadata
        // - MainWindow.Import.Presets.cs    - Import preset buttons
        // - MainWindow.Import.Validation.cs - Pre-import validation checks
        // ============================================================================

        #region Import Helper Methods

        private void UpdateImportStatus(string message)
        {
            if (ImportStatusText is not null)
            {
                ImportStatusText.Text = message;
            }
            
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
            
            if (NewAccountPanel is not null)
            {
                NewAccountPanel.Visibility = isNewAccount ? Visibility.Visible : Visibility.Collapsed;
            }
            
            if (ExistingAccountPanel is not null)
            {
                ExistingAccountPanel.Visibility = isNewAccount ? Visibility.Collapsed : Visibility.Visible;
            }
            
            // When switching to existing account mode, clear new account fields
            if (!isNewAccount)
            {
                ClearDomainField();
                if (NewAccountNameBox is not null)
                {
                    NewAccountNameBox.Text = string.Empty;
                }
            }
        }

        private void UpdateImportButtonState()
        {
            if (AddImportToQueueButton is null)
            {
                return;
            }
            
            
            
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
                hasValidUser = ImportTargetCombo?.SelectedItem is not null;
            }
            
            AddImportToQueueButton.IsEnabled = hasValidArchive && hasValidUser;
            
            // Update advanced feature button states (with null checks)
            if (PreviewArchiveButton != null)
                PreviewArchiveButton.IsEnabled = hasValidArchive;
            if (VerifyArchiveButton != null)
                VerifyArchiveButton.IsEnabled = hasValidArchive;
        }

        #endregion

        #region Advanced Features Event Handlers

        private async void PreviewArchive_Click(object sender, RoutedEventArgs e)
        {
            var archivePath = ImportArchiveBox?.Text?.Trim();
            if (string.IsNullOrWhiteSpace(archivePath) || !File.Exists(archivePath))
            {
                ShowWarning(L("Import.Import_SelectArchiveFirst"));
                return;
            }

            try
            {
                await ArchivePreviewDialog.ShowPreviewAsync(this, archivePath);
            }
            catch (Exception ex)
            {
                ShowError(string.Format(L("Import.Import_PreviewFailed"), ex.Message));
            }
        }

        private async void VerifyArchive_Click(object sender, RoutedEventArgs e)
        {
            var archivePath = ImportArchiveBox?.Text?.Trim();
            if (string.IsNullOrWhiteSpace(archivePath) || !File.Exists(archivePath))
            {
                ShowWarning(L("Import.Import_SelectArchiveFirst"));
                return;
            }

            try
            {
                var service = new AdvancedArchiveService();

                var progressDialog = new ProgressDialog
                {
                    Owner = this,
                    Title = L("Import.Import_VerifyingArchive"),
                    Subtitle = Path.GetFileName(archivePath),
                    Message = L("Import.Import_CheckingIntegrity"),
                    IsIndeterminate = true
                };

                progressDialog.Show();

                var result = await service.VerifyArchiveAsync(archivePath, VerificationLevel.Standard);

                // Also run conflict check if a target user is specified
                string targetUsername = "";
                if (CreateNewAccountRadio?.IsChecked == true)
                {
                    targetUsername = NewAccountNameBox?.Text?.Trim() ?? "";
                }
                else if (UseExistingAccountRadio?.IsChecked == true && ImportTargetCombo?.SelectedItem is ComboBoxItem item)
                {
                    targetUsername = item.Tag?.ToString() ?? "";
                }

                ConflictSummary? conflicts = null;
                if (!string.IsNullOrWhiteSpace(targetUsername))
                {
                    progressDialog.Message = L("Import.Import_CheckingConflicts");

                    string targetProfilePath = Path.Combine(
                        Environment.GetFolderPath(Environment.SpecialFolder.UserProfile),
                        "..", 
                        targetUsername);

                    if (Directory.Exists(targetProfilePath))
                    {
                        try
                        {
                            conflicts = await service.ScanForConflictsAsync(archivePath, targetProfilePath, 1000);
                        }
                        catch (Exception ex)
                        {
                            Debug.WriteLine($"Conflict scan failed (non-fatal): {ex.Message}");
                        }
                    }
                }

                progressDialog.SetComplete();
                progressDialog.Close();

                if (result.Success)
                {
                    string message = string.Format(L("Import.Import_Verify_SuccessMessage"),
                        result.VerifiedOK.ToString("N0"),
                        FormatFileSize((long)result.ArchiveSize),
                        result.VerificationTimeMs.ToString("N0"));

                    if (result.UncompressedSize > 0)
                    {
                        message += "\n" + string.Format(L("Import.Import_Verify_SuccessUncompressed"),
                            FormatFileSize((long)result.UncompressedSize),
                            result.CompressionRatio.ToString("P1"));
                    }

                    if (conflicts != null && conflicts.TotalConflicts > 0)
                    {
                        message += $"\n\n⚠️ " + string.Format(L("Import.Import_Verify_ConflictsDetected"),
                            conflicts.TotalConflicts, conflicts.FileConflicts, conflicts.DirectoryConflicts);
                    }
                    else if (conflicts != null)
                    {
                        message += "\n\n✅ " + L("Import.Import_Verify_NoConflicts");
                    }

                    ModernMessageBox.Show(
                        message,
                        L("Import.Import_Verify_CompleteTitle"),
                        ModernMessageBoxType.Success,
                        ModernMessageBoxButtons.OK,
                        this);
                }
                else
                {
                    string message = L("Import.Import_Verify_FailedMessage") + "\n\n";
                    if (result.Missing > 0) message += string.Format(L("Import.Import_Verify_Missing"), result.Missing) + "\n";
                    if (result.Corrupted > 0) message += string.Format(L("Import.Import_Verify_Corrupted"), result.Corrupted) + "\n";
                    if (result.SizeMismatch > 0) message += string.Format(L("Import.Import_Verify_SizeErrors"), result.SizeMismatch) + "\n";
                    if (!string.IsNullOrEmpty(result.ErrorMessage)) message += $"\n{result.ErrorMessage}";

                    ModernMessageBox.Show(message, L("Import.Import_Verify_FailedTitle"),
                        ModernMessageBoxType.Error, ModernMessageBoxButtons.OK, this);
                }
            }
            catch (Exception ex)
            {
                ShowError(string.Format(L("Import.Import_VerifyFailed"), ex.Message));
            }
        }

        private async void CheckConflicts_Click(object sender, RoutedEventArgs e)
        {
            var archivePath = ImportArchiveBox?.Text?.Trim();
            if (string.IsNullOrWhiteSpace(archivePath) || !File.Exists(archivePath))
            {
                ShowWarning(L("Import.Import_SelectArchiveFirst"));
                return;
            }

            string targetUsername = "";
            if (CreateNewAccountRadio?.IsChecked == true)
            {
                targetUsername = NewAccountNameBox?.Text?.Trim() ?? "";
            }
            else if (UseExistingAccountRadio?.IsChecked == true && ImportTargetCombo?.SelectedItem is ComboBoxItem item)
            {
                targetUsername = item.Tag?.ToString() ?? "";
            }

            if (string.IsNullOrWhiteSpace(targetUsername))
            {
                ShowWarning(L("Import.Import_SelectUserFirst"));
                return;
            }

            try
            {
                var progressDialog = new ProgressDialog
                {
                    Owner = this,
                    Title = L("Import.Import_ScanningConflicts"),
                    Subtitle = Path.GetFileName(archivePath),
                    Message = L("Import.Import_CheckingConflicts"),
                    IsIndeterminate = true
                };

                progressDialog.Show();

                var service = new AdvancedArchiveService();

                string targetProfilePath = Path.Combine(
                    Environment.GetFolderPath(Environment.SpecialFolder.UserProfile),
                    "..", 
                    targetUsername);

                if (!Directory.Exists(targetProfilePath))
                {
                    progressDialog.SetComplete();
                    progressDialog.Close();
                    ShowInfo(L("Import.Import_NoTargetProfile"));
                    return;
                }

                var conflicts = await service.ScanForConflictsAsync(archivePath, targetProfilePath, 1000);

                progressDialog.SetComplete();
                progressDialog.Close();

                if (conflicts == null)
                {
                    ShowError(L("Import.Import_ConflictScanFailed"));
                    return;
                }

                if (conflicts.TotalConflicts == 0)
                {
                    ModernMessageBox.Show(
                        L("Import.Import_NoConflictsMessage"),
                        L("Import.Import_NoConflictsTitle"),
                        ModernMessageBoxType.Success,
                        ModernMessageBoxButtons.OK,
                        this);
                    return;
                }

                // Show conflict resolution dialog
                var resolutions = ConflictResolutionDialog.ShowDialog(this, conflicts);

                if (resolutions != null)
                {
                    ModernMessageBox.Show(
                        string.Format(L("Import.Import_ConflictsSavedMessage"), resolutions.Count),
                        L("Import.Import_ConflictsSavedTitle"),
                        ModernMessageBoxType.Information,
                        ModernMessageBoxButtons.OK,
                        this);
                }
            }
            catch (Exception ex)
            {
                ShowError(string.Format(L("Import.Import_ConflictScanError"), ex.Message));
            }
        }

        #endregion
    }

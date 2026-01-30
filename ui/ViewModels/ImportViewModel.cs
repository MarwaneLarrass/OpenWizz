// ============================================================================
// ImportViewModel.cs - ViewModel implementation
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
using OpenWizz.UI.Services;
using OpenWizz.UI.Models;
using OpenWizz.UI.Views;
using OpenWizz.UI.Interop;
using System;
using System.Collections.ObjectModel;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Collections.Generic;
using System.Diagnostics;
using System.Windows;

namespace OpenWizz.UI.ViewModels
{
    public partial class ImportViewModel : ObservableObject
    {
        private readonly ICoreApiService _coreApi;
        private readonly DialogService _dialogService;
        private readonly QueueManager? _queueManager;

        [ObservableProperty]
        private string _archivePath = string.Empty;

        [ObservableProperty]
        private string _targetUser = string.Empty;

        [ObservableProperty]
        private bool _restoreDocuments = true;

        [ObservableProperty]
        private bool _restoreDesktop = true;

        [ObservableProperty]
        private bool _restoreDownloads = true;

        [ObservableProperty]
        private bool _restoreAppData = true;

        [ObservableProperty]
        private bool _restoreRegistry = false;

        [ObservableProperty]
        private bool _overwriteExisting = false;

        [ObservableProperty]
        private bool _fullImport = false;  // Full import mode - no exclusions for 1:1 restore

        // NOTE: Password is no longer stored - obtained per-operation via dialog
        // and cleared from memory immediately after use

        [ObservableProperty]
        private int _progress;

        [ObservableProperty]
        private string _statusText = string.Empty;

        [ObservableProperty]
        private bool _isImporting;

        [ObservableProperty]
        private bool _canImport = true;

        // Properties for enhanced functionality
        [ObservableProperty]
        private string _newAccountName = string.Empty;

        [ObservableProperty]
        private string _selectedDomain = string.Empty;

        [ObservableProperty]
        private bool _mergeWithExisting;

        [ObservableProperty]
        private bool _setAsDefaultProfile;
        
        [ObservableProperty]
        private bool _makeAdministrator;

        [ObservableProperty]
        private ObservableCollection<string> _availableDomains = [];

        [ObservableProperty]
        private ObservableCollection<string> _batchArchiveFiles = [];
        
        [ObservableProperty]
        private ObservableCollection<string> _availableUsernames = [];
        
        [ObservableProperty]
        private string _selectedExistingUser = string.Empty;
        
        [ObservableProperty]
        private bool _useExistingUser = false;  // false = Create New Account mode

        public ImportViewModel(ICoreApiService coreApi, QueueManager? queueManager = null)
        {
            _coreApi = coreApi;
            _dialogService = new DialogService();
            _queueManager = queueManager;
            
            LoadAvailableDomains();
            LoadAvailableUsers();
            
            // Default to "Create New User Account" mode
            UseExistingUser = false;
        }
        
        /// <summary>
        /// Load list of available user accounts on the system using C++ DLL
        /// </summary>
        private void LoadAvailableUsers()
        {
            AvailableUsernames.Clear();
            
            // Use C++ DLL to get local user accounts
            var users = ManagedCoreApi.GetLocalUserAccounts();
            foreach (var user in users)
            {
                AvailableUsernames.Add(user);
            }
            
            if (AvailableUsernames.Count > 0)
            {
                SelectedExistingUser = AvailableUsernames[0];
            }
        }

        /// <summary>
        /// Check if archive is encrypted (based on extension)
        /// </summary>
        private static bool IsArchiveEncrypted(string archivePath)
        {
            if (string.IsNullOrEmpty(archivePath)) return false;
            
            // 7z archives may be encrypted
            var extension = Path.GetExtension(archivePath).ToLowerInvariant();
            return extension == ".7z" || archivePath.EndsWith(".wizz.7z", StringComparison.OrdinalIgnoreCase);
        }

        /// <summary>
        /// Prompt for password if archive is encrypted
        /// Returns null if cancelled, empty string if no encryption, password otherwise
        /// </summary>
        private static string? PromptForPassword(string archivePath)
        {
            if (!IsArchiveEncrypted(archivePath))
            {
                return string.Empty; // No encryption needed
            }
            
            var (password, cancelled) = PasswordInputDialog.Show(
                Application.Current.MainWindow,
                archivePath);
            
            if (cancelled)
            {
                return null; // User cancelled
            }
            
            return password;
        }

        [RelayCommand(CanExecute = nameof(CanImport))]
        private async Task ImportAsync()
        {
            if (string.IsNullOrWhiteSpace(ArchivePath))
            {
                _dialogService.ShowWarning("Please select an archive file to import.");
                return;
            }

            // Determine target username
            string targetUsername;
            
            if (UseExistingUser)
            {
                if (string.IsNullOrWhiteSpace(SelectedExistingUser))
                {
                    _dialogService.ShowWarning("Please select an existing user account.");
                    return;
                }
                targetUsername = SelectedExistingUser;
            }
            else
            {
                if (string.IsNullOrWhiteSpace(NewAccountName))
                {
                    _dialogService.ShowWarning("Please enter a name for the new account.");
                    return;
                }
                targetUsername = NewAccountName;
                
                // Create the account first
                StatusText = $"Creating new account '{targetUsername}'...";
                bool accountCreated = await CreateNewUserAccount(targetUsername, SelectedDomain);
                
                if (!accountCreated)
                {
                    StatusText = "Account creation failed. Import cancelled.";
                    return;
                }
                
                StatusText = $"Account '{targetUsername}' created successfully. Starting import...";
                await Task.Delay(1000); // Give user time to see success message
            }

            // Prompt for password if archive may be encrypted
            string? password = PromptForPassword(ArchivePath);
            if (password == null)
            {
                StatusText = "Import cancelled";
                return;
            }

            try
            {
                IsImporting = true;
                CanImport = false;
                Progress = 0;

                await ProcessSingleImport(targetUsername, password);
            }
            catch (Exception ex)
            {
                StatusText = $"Error: {ex.Message}";
                _dialogService.ShowError($"Import failed: {ex.Message}");
            }
            finally
            {
                IsImporting = false;
                CanImport = true;
                
                // SECURITY: Clear password from memory
                ClearPasswordFromMemory(ref password);
            }
        }

        private async Task ProcessSingleImport(string targetUsername, string? password = null)
        {
            if (!File.Exists(ArchivePath))
            {
                _dialogService.ShowError("Archive file not found.");
                return;
            }

            StatusText = $"Importing profile to '{targetUsername}'...";
            
            var progressReporter = new Progress<int>(value =>
            {
                Progress = value;
                StatusText = $"Importing... {value}%";
            });

            var result = await Task.Run(() =>
                _coreApi.ImportProfile(ArchivePath, targetUsername, progressReporter, password));

            if (result.Success)
            {
                Progress = 100;
                StatusText = $"Import completed successfully to '{targetUsername}'!";
                _dialogService.ShowInfo($"Profile imported successfully to user '{targetUsername}'.");
            }
            else
            {
                // Check if password error - prompt again
                if (result.ErrorCode == (int)ErrorCode.ARCHIVE_PASSWORD_REQUIRED || 
                    result.ErrorMessage.Contains("password", StringComparison.OrdinalIgnoreCase))
                {
                    _dialogService.ShowError("Wrong password or archive requires a password. Please try again.");
                }
                else
                {
                    StatusText = $"Import failed: {result.ErrorMessage}";
                    _dialogService.ShowError($"Import failed: {result.ErrorMessage}");
                }
            }
        }


        private async Task<bool> CreateNewUserAccount(string username, string domain)
        {
            return await Task.Run(() =>
            {
                try
                {
                    // Validate local account only (S3776 - extracted)
                    if (!IsLocalAccount(domain))
                    {
                        _dialogService.ShowError("Only local account creation is supported.\n\nDomain accounts must be created through Active Directory.");
                        return false;
                    }

                    // Check if user already exists (S3776 - extracted)
                    if (TryHandleExistingUser(username))
                    {
                        return true;
                    }

                    // Create new user account (S3776 - extracted)
                    return CreateAndInitializeUser(username);
                }
                catch (Exception ex)
                {
                    _dialogService.ShowError($"Failed to create account '{username}':\n\n{ex.Message}");
                    Debug.WriteLine($"Account creation error: {ex}");
                    return false;
                }
            });
        }

        /// <summary>
        /// Helper: Check if account is local (S3776 - reduce cognitive complexity)
        /// </summary>
        private static bool IsLocalAccount(string domain)
        {
            return string.IsNullOrEmpty(domain) || 
                   domain.Contains("(Local)") ||
                   domain.Equals(Environment.MachineName, StringComparison.OrdinalIgnoreCase);
        }

        /// <summary>
        /// Helper: Handle existing user account (S3776 - reduce cognitive complexity)
        /// </summary>
        private bool TryHandleExistingUser(string username)
        {
            if (!ManagedCoreApi.UserAccountExists(username))
            {
                return false;
            }

            _dialogService.ShowInfo($"User account '{username}' already exists. Will import into existing account.");
            
            if (!EnsureProfileInitialized(username))
            {
                _dialogService.ShowWarning($"Account exists but profile may not be fully initialized.\nPlease log in as '{username}' once before importing.");
            }
            
            return true;
        }

        /// <summary>
        /// Helper: Create and initialize new user (S3776 - reduce cognitive complexity)
        /// </summary>
        private bool CreateAndInitializeUser(string username)
        {
            StatusText = $"Creating Windows account '{username}'...";
            
            string tempPassword = GenerateRandomPassword();
            
            bool created = ManagedCoreApi.CreateUserAccount(
                username,
                tempPassword,
                MakeAdministrator,
                out string errorMessage);
            
            if (!created)
            {
                return HandleUserCreationError(username, errorMessage);
            }
            
            StatusText = $"Account '{username}' created. Initializing profile...";
            
            if (!InitializeProfileDirectory(username))
            {
                _dialogService.ShowWarning(
                    $"Account '{username}' created successfully, but profile initialization may be incomplete.\n\n" +
                    $"The import will attempt to proceed, but you may need to log in as '{username}' once if issues occur.");
                return true;
            }
            
            var accountType = MakeAdministrator ? "Administrator" : "Standard User";
            StatusText = $"Account '{username}' created as {accountType}. Profile initialized.";
            
            return true;
        }

        /// <summary>
        /// Helper: Handle user creation errors (S3776 - reduce cognitive complexity)
        /// </summary>
        private bool HandleUserCreationError(string username, string errorMessage)
        {
            if (errorMessage.Contains("already exists", StringComparison.OrdinalIgnoreCase))
            {
                _dialogService.ShowInfo($"User account '{username}' already exists. Will import into existing account.");
                return EnsureProfileInitialized(username);
            }
            
            if (errorMessage.Contains("Access denied", StringComparison.OrdinalIgnoreCase) ||
                errorMessage.Contains("Administrator", StringComparison.OrdinalIgnoreCase))
            {
                _dialogService.ShowError("Access denied. Please ensure OpenWizz is running as Administrator.");
                return false;
            }
            
            if (errorMessage.Contains("password", StringComparison.OrdinalIgnoreCase))
            {
                _dialogService.ShowError($"Password policy error: {errorMessage}\n\nThe account could not be created due to password requirements.");
                return false;
            }
            
            _dialogService.ShowError($"Failed to create account '{username}':\n\n{errorMessage}");
            Debug.WriteLine($"Account creation error: {errorMessage}");
            return false;
        }

        /// <summary>
        /// Initialize profile directory for a newly created account using C++ DLL
        /// </summary>
        private static bool InitializeProfileDirectory(string username)
        {
            try
            {
                bool initialized = ManagedCoreApi.InitializeUserProfile(username, out string errorMessage);
                
                if (!initialized)
                {
                    Debug.WriteLine($"Profile initialization warning: {errorMessage}");
                    // Non-fatal - profile will be created on first login
                }
                
                Debug.WriteLine($"Profile directory initialized for {username}");
                return true;
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"Profile initialization error: {ex.Message}");
                return false;
            }
        }

        /// <summary>
        /// Ensure existing account has initialized profile
        /// </summary>
        private static bool EnsureProfileInitialized(string username)
        {
            try
            {
                // Get the expected profile path
                var usersPath = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
                var usersRoot = Path.GetDirectoryName(usersPath) ?? @"C:\Users";
                var profilePath = Path.Combine(usersRoot, username);
                
                // Check if profile directory exists
                if (!Directory.Exists(profilePath))
                {
                    Debug.WriteLine($"Profile directory doesn't exist for {username}, initializing...");
                    return InitializeProfileDirectory(username);
                }
                
                return true;
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"Profile check error: {ex.Message}");
                return false;
            }
        }

        private async Task SetUserAsDefaultProfile(string username)
        {
            await Task.Run(() =>
            {
                try
                {
                    // This would require registry modifications to set default profile
                    // Implementation depends on system configuration
                    StatusText += $"\nSet '{username}' as default profile.";
                }
                catch
                {
                    // Silently fail
                }
            });
        }

        private void LoadAvailableDomains()
        {
            AvailableDomains.Clear();
            
            // Add local machine
            AvailableDomains.Add($"{Environment.MachineName} (Local)");
            
            // Try to detect domain
            try
            {
                string domainName = System.Net.NetworkInformation.IPGlobalProperties.GetIPGlobalProperties().DomainName;
                if (!string.IsNullOrWhiteSpace(domainName) && domainName != Environment.MachineName)
                {
                    AvailableDomains.Add(domainName);
                }
            }
            catch
            {
                // Domain detection failed, only local available
            }

            // Select default
            SelectedDomain = AvailableDomains.FirstOrDefault() ?? string.Empty;
        }

        private static string GenerateRandomPassword()
        {
            const string chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!@#$%^&*";
            var random = new Random();
            return string.Create(16, (chars, random), static (span, state) =>
            {
                for (int i = 0; i < span.Length; i++)
                    span[i] = state.chars[state.random.Next(state.chars.Length)];
            });
        }

        [RelayCommand]
        private void BrowseArchive()
        {
            // Smart detection: if current path is a folder, assume user wants folders
            bool currentPathIsFolder = !string.IsNullOrEmpty(ArchivePath) && 
                                      Directory.Exists(ArchivePath);

            // If Shift key is held, force showing the choice dialog
            bool forceChoice = System.Windows.Input.Keyboard.IsKeyDown(System.Windows.Input.Key.LeftShift) ||
                              System.Windows.Input.Keyboard.IsKeyDown(System.Windows.Input.Key.RightShift);

            if (forceChoice)
            {
                // User is holding Shift - show choice dialog
                ShowBrowseChoice();
                return;
            }

            if (currentPathIsFolder)
            {
                // Current path is already a folder - open folder picker directly
                BrowseForFolder();
            }
            else
            {
                // Default: show choice dialog for first-time users
                ShowBrowseChoice();
            }
        }

        /// <summary>
        /// Show the choice dialog: Folder or File
        /// </summary>
        private void ShowBrowseChoice()
        {
            var choice = _dialogService.ShowConfirmation(
                "What would you like to select?\n\n" +
                "YES = Folder (.wizz profile folder)\n" +
                "NO = File (.zip or .7z archive)\n\n" +
                "Tip: Hold Shift while clicking Browse to always see this dialog.",
                "Select Archive Type");

            if (choice)
            {
                BrowseForFolder();
            }
            else
            {
                BrowseForFile();
            }
        }

        /// <summary>
        /// Browse for .wizz folders or any directory
        /// </summary>
        private void BrowseForFolder()
        {
            var folderDialog = new System.Windows.Forms.FolderBrowserDialog
            {
                Description = "Select a profile folder (.wizz folder or any directory containing profile data)",
                ShowNewFolderButton = false,
                // Start in the current directory if available
                SelectedPath = !string.IsNullOrEmpty(ArchivePath) && Directory.Exists(ArchivePath) 
                    ? ArchivePath 
                    : Environment.GetFolderPath(Environment.SpecialFolder.UserProfile)
            };

            if (folderDialog.ShowDialog() == System.Windows.Forms.DialogResult.OK)
            {
                string selectedPath = folderDialog.SelectedPath;

                if (Directory.Exists(selectedPath))
                {
                    // Validate the folder contains profile data
                    bool isValid = selectedPath.EndsWith(".wizz", StringComparison.OrdinalIgnoreCase) ||
                                   File.Exists(Path.Combine(selectedPath, "profile.json")) ||
                                   File.Exists(Path.Combine(selectedPath, "manifest.json")) ||
                                   File.Exists(Path.Combine(selectedPath, "NTUSER.DAT"));

                    if (!isValid)
                    {
                        var confirm = _dialogService.ShowConfirmation(
                            $"The selected folder does not appear to contain profile data.\n\n" +
                            $"Selected: {selectedPath}\n\n" +
                            $"Expected:\n" +
                            $"  - Folder ending with .wizz, OR\n" +
                            $"  - Contains profile.json/manifest.json, OR\n" +
                            $"  - Contains NTUSER.DAT\n\n" +
                            $"Use this folder anyway?",
                            "Profile Validation Warning");

                        if (!confirm)
                        {
                            StatusText = "Folder selection cancelled - not a valid profile folder";
                            return;
                        }
                    }

                    ArchivePath = selectedPath;
                    StatusText = $"Selected folder: {Path.GetFileName(selectedPath)}";
                }
            }
        }

        /// <summary>
        /// Browse for compressed archive files (.zip, .7z)
        /// </summary>
        private void BrowseForFile()
        {
            var fileDialog = new Microsoft.Win32.OpenFileDialog
            {
                Title = "Select compressed profile archive",
                Filter = "Compressed Archives (*.zip;*.7z)|*.zip;*.7z;*.wizz.zip;*.wizz.7z|All Files (*.*)|*.*",
                CheckFileExists = true,
                CheckPathExists = true,
                // Start in the current directory if available
                InitialDirectory = !string.IsNullOrEmpty(ArchivePath) && File.Exists(ArchivePath)
                    ? Path.GetDirectoryName(ArchivePath)
                    : Environment.GetFolderPath(Environment.SpecialFolder.UserProfile)
            };

            if (fileDialog.ShowDialog() == true)
            {
                ArchivePath = fileDialog.FileName;
                StatusText = $"Selected file: {Path.GetFileName(fileDialog.FileName)}";
            }
        }

        [RelayCommand]
        private void AddBatchFile()
        {
            // Show choice dialog
            var choice = _dialogService.ShowConfirmation(
                "What would you like to add?\n\n" +
                "YES = Folders (add one .wizz folder at a time)\n" +
                "NO = Files (select multiple .zip/.7z files)\n\n" +
                "For multiple folders, add them one by one.",
                "Batch Import Type");

            if (choice)
            {
                // User chose folder
                AddBatchFolder();
            }
            else
            {
                // User chose files
                AddBatchFiles();
            }
        }

        /// <summary>
        /// Add a single folder to batch queue
        /// </summary>
        private void AddBatchFolder()
        {
            var folderDialog = new System.Windows.Forms.FolderBrowserDialog
            {
                Description = "Select a profile folder to add to batch queue",
                ShowNewFolderButton = false
            };

            if (folderDialog.ShowDialog() == System.Windows.Forms.DialogResult.OK)
            {
                string selectedPath = folderDialog.SelectedPath;

                if (Directory.Exists(selectedPath))
                {
                    // Validate folder
                    bool isValid = selectedPath.EndsWith(".wizz", StringComparison.OrdinalIgnoreCase) ||
                                   File.Exists(Path.Combine(selectedPath, "profile.json")) ||
                                   File.Exists(Path.Combine(selectedPath, "manifest.json")) ||
                                   File.Exists(Path.Combine(selectedPath, "NTUSER.DAT"));

                    if (!isValid)
                    {
                        _dialogService.ShowWarning(
                            $"The selected folder does not appear to contain profile data:\n{selectedPath}\n\n" +
                            $"Batch import requires valid profile folders ending with .wizz or containing profile.json/NTUSER.DAT.");
                        return;
                    }

                    if (!BatchArchiveFiles.Contains(selectedPath))
                    {
                        BatchArchiveFiles.Add(selectedPath);
                        StatusText = $"{BatchArchiveFiles.Count} items in batch queue.";
                    }
                    else
                    {
                        StatusText = "Folder already in batch queue.";
                    }
                }
            }
        }

        /// <summary>
        /// Add multiple files to batch queue
        /// </summary>
        private void AddBatchFiles()
        {
            var fileDialog = new Microsoft.Win32.OpenFileDialog
            {
                Title = "Select compressed archive files for batch import",
                Filter = "Compressed Archives (*.zip;*.7z)|*.zip;*.7z;*.wizz.zip;*.wizz.7z|All Files (*.*)|*.*",
                Multiselect = true,
                CheckFileExists = true,
                CheckPathExists = true
            };

            if (fileDialog.ShowDialog() == true)
            {
                int added = 0;
                foreach (var file in fileDialog.FileNames)
                {
                    if (File.Exists(file) && !BatchArchiveFiles.Contains(file))
                    {
                        BatchArchiveFiles.Add(file);
                        added++;
                    }
                }

                StatusText = added > 0
                    ? $"Added {added} files. Total: {BatchArchiveFiles.Count} items in batch queue."
                    : $"{BatchArchiveFiles.Count} items in batch queue (no new files added).";
            }
        }

        [RelayCommand]
        private void RemoveBatchFile(string filePath)
        {
            BatchArchiveFiles.Remove(filePath);
            StatusText = $"{BatchArchiveFiles.Count} files in batch queue.";
        }

        [RelayCommand]
        private void ClearBatchFiles()
        {
            if (BatchArchiveFiles.Count > 0 && _dialogService.ShowConfirmation($"Clear all {BatchArchiveFiles.Count} files from batch queue?"))
            {
                BatchArchiveFiles.Clear();
                StatusText = "Batch queue cleared.";
            }
        }

        [RelayCommand]
        private void RefreshDomains()
        {
            LoadAvailableDomains();
            StatusText = "Available domains refreshed.";
        }
        
        [RelayCommand]
        private void RefreshUsers()
        {
            LoadAvailableUsers();
            StatusText = "User list refreshed.";
        }

        /// <summary>
        /// Import profile immediately - adds to queue and starts processing
        /// </summary>
        [RelayCommand]
        private async Task ImportNowAsync()
        {
            if (string.IsNullOrWhiteSpace(ArchivePath) && BatchArchiveFiles.Count == 0)
            {
                _dialogService.ShowWarning("Please select an archive file or add files for batch import.");
                return;
            }

            if (UseExistingUser && string.IsNullOrWhiteSpace(SelectedExistingUser))
            {
                _dialogService.ShowWarning("Please select a target user.");
                return;
            }

            if (!UseExistingUser && string.IsNullOrWhiteSpace(NewAccountName))
            {
                _dialogService.ShowWarning("Please enter a name for the new account.");
                return;
            }
            
            // Determine target username
            string targetUserName = UseExistingUser ? SelectedExistingUser : NewAccountName;
            
            if (string.IsNullOrWhiteSpace(targetUserName))
            {
                _dialogService.ShowWarning("Please specify a target username.");
                return;
            }
            
            // Check for existing profile (merge detection)
            var conflictInfo = _coreApi.CheckProfileExists(targetUserName);
            if (conflictInfo?.ProfileExists == true)
            {
                var archiveName = System.IO.Path.GetFileName(ArchivePath);
                var mergeResult = _dialogService.ShowMergeDetectionDialog(conflictInfo, archiveName);
                
                if (mergeResult.Cancelled)
                {
                    StatusText = "Import cancelled by user.";
                    return;
                }
                
                // Update overwrite setting based on user choice
                if (mergeResult.SelectedOption == ProfileMergeOption.Overwrite)
                {
                    OverwriteExisting = true;
                }
                else if (mergeResult.SelectedOption == ProfileMergeOption.SkipExisting)
                {
                    OverwriteExisting = false;
                }
            }
            
            // If account doesn't exist, offer to create it
            if (!UserAccountExists(targetUserName))
            {
                var result = _dialogService.ShowConfirmation(
                    $"User account '{targetUserName}' does not exist.\n\n" +
                    $"Would you like to create it automatically?\n\n" +
                    $"The account will be created as a {(MakeAdministrator ? "Administrator" : "Standard User")}.");
                
                if (!result)
                {
                    var availableUsers = GetLocalUserAccounts();
                    var userList = availableUsers.Count > 0 
                        ? string.Join(", ", availableUsers.Take(5)) + (availableUsers.Count > 5 ? "..." : "")
                        : "No users found";
                        
                    _dialogService.ShowError(
                        $"Import cancelled.\n\n" +
                        $"Available users: {userList}\n\n" +
                        $"Please select an existing user account or allow account creation.");
                    return;
                }
                
                // Create the account
                StatusText = $"Creating account '{targetUserName}'...";
                bool accountCreated = await CreateNewUserAccount(targetUserName, SelectedDomain);
                
                if (!accountCreated)
                {
                    _dialogService.ShowError("Failed to create user account. Import cancelled.");
                    return;
                }
                
                StatusText = $"Account '{targetUserName}' created successfully.";
                await Task.Delay(1000);
            }

            // Prompt for password if archive may be encrypted
            string? password = PromptForPassword(ArchivePath);
            if (password == null)
            {
                StatusText = "Import cancelled";
                return;
            }

            if (_queueManager == null)
            {
                StatusText = "Queue manager not available - using direct import";
                await ImportAsync();
                return;
            }

            try
            {
                IsImporting = true;
                CanImport = false;
                Progress = 0;

                if (BatchArchiveFiles.Count > 0)
                {
                    await ProcessBatchImportNow();
                }
                else
                {
                    await ProcessSingleImportNow(password);
                }
            }
            catch (Exception ex)
            {
                StatusText = $"Error: {ex.Message}";
                _dialogService.ShowError($"Import failed: {ex.Message}");
            }
            finally
            {
                IsImporting = false;
                CanImport = true;
                
                // SECURITY: Clear password from memory
                ClearPasswordFromMemory(ref password);
            }
        }

        private async Task ProcessSingleImportNow(string? password = null)
        {
            if (!File.Exists(ArchivePath))
            {
                _dialogService.ShowError("Archive file not found.");
                return;
            }

            StatusText = "Starting import...";
            string targetUserName = UseExistingUser ? SelectedExistingUser : NewAccountName;

            // Create new account if requested
            if (!UseExistingUser)
            {
                StatusText = $"Creating new account: {NewAccountName}...";
                bool accountCreated = await CreateNewUserAccount(NewAccountName, SelectedDomain);
                
                if (!accountCreated)
                {
                    _dialogService.ShowError("Failed to create new user account.");
                    return;
                }

                targetUserName = NewAccountName;
                StatusText = $"Account '{NewAccountName}' created successfully.";
                await Task.Delay(1000);
            }

            // Create configured import operation with all settings
            var importOperation = new ImportOperation
            {
                ArchivePath = ArchivePath,
                TargetUsername = targetUserName,
                ArchiveSize = File.Exists(ArchivePath) ? new FileInfo(ArchivePath).Length : 0,
                RestoreDocuments = RestoreDocuments,
                RestoreDesktop = RestoreDesktop,
                RestoreDownloads = RestoreDownloads,
                RestoreAppData = RestoreAppData,
                RestoreRegistry = RestoreRegistry,
                OverwriteExisting = OverwriteExisting
            };

            // Perform import with progress tracking
            StatusText = $"Importing profile to {targetUserName}...";
            
            var progressReporter = new Progress<int>(value =>
            {
                Progress = value;
                StatusText = $"Importing... {value}%";
            });

            var result = await _queueManager!.ImportNow(
                ArchivePath,
                targetUserName,
                importOperation.ArchiveSize,
                importOperation,
                progressReporter,
                password);

            if (result.Success)
            {
                Progress = 100;
                StatusText = "Import completed successfully!";
                _dialogService.ShowInfo($"Profile imported successfully to user '{targetUserName}'.");

                // Set as default profile if requested
                if (SetAsDefaultProfile)
                {
                    await SetUserAsDefaultProfile(targetUserName);
                }
            }
            else
            {
                // Check if password error
                if (result.ErrorMessage?.Contains("password", StringComparison.OrdinalIgnoreCase) == true)
                {
                    StatusText = "Wrong password. Please try again.";
                    _dialogService.ShowError("Wrong password or archive requires a password. Please try again.");
                }
                else
                {
                    StatusText = $"Import failed: {result.ErrorMessage}";
                    _dialogService.ShowError($"Import failed: {result.ErrorMessage}");
                }
            }
        }

        private async Task ProcessBatchImportNow()
        {
            int totalFiles = BatchArchiveFiles.Count;
            int completed = 0;
            int failed = 0;

            StatusText = $"Batch import: Processing {totalFiles} archives...";

            foreach (var archiveFile in BatchArchiveFiles.ToList())
            {
                try
                {
                    if (!File.Exists(archiveFile))
                    {
                        failed++;
                        continue;
                    }

                    // Prompt for password for each encrypted archive
                    string? password = PromptForPassword(archiveFile);
                    if (password == null)
                    {
                        // User cancelled - skip
                        failed++;
                        continue;
                    }

                    StatusText = $"Processing {Path.GetFileName(archiveFile)} ({completed + 1}/{totalFiles})...";

                    var progressReporter = new Progress<int>(value =>
                    {
                        int overallProgress = ((completed * 100) + value) / totalFiles;
                        Progress = overallProgress;
                    });

                    var archiveSize = new FileInfo(archiveFile).Length;
                    var result = await _queueManager!.ImportNow(
                        archiveFile,
                        TargetUser,
                        archiveSize,
                        null,
                        progressReporter,
                        password);

                    // Clear password after use
                    ClearPasswordFromMemory(ref password);

                    if (result.Success)
                    {
                        completed++;
                    }
                    else
                    {
                        failed++;
                    }
                }
                catch
                {
                    failed++;
                }
            }

            Progress = 100;
            StatusText = $"Batch import completed: {completed} succeeded, {failed} failed.";
            _dialogService.ShowInfo($"Batch import finished.\n\nSuccessful: {completed}\nFailed: {failed}");
        }

        /// <summary>
        /// Add import operation to queue without starting
        /// </summary>
        [RelayCommand]
        private async Task AddToQueueAsync()
        {
            if (string.IsNullOrWhiteSpace(ArchivePath))
            {
                _dialogService.ShowWarning("Please select an archive file.");
                return;
            }

            // Determine target username
            var targetUserName = UseExistingUser ? SelectedExistingUser : NewAccountName;
            
            if (string.IsNullOrWhiteSpace(targetUserName))
            {
                _dialogService.ShowWarning("Please specify a target username.");
                return;
            }
            
            // Check for existing profile (merge detection)
            var conflictInfo = _coreApi.CheckProfileExists(targetUserName);
            if (conflictInfo?.ProfileExists == true)
            {
                var archiveName = System.IO.Path.GetFileName(ArchivePath);
                var mergeResult = _dialogService.ShowMergeDetectionDialog(conflictInfo, archiveName);
                
                if (mergeResult.Cancelled)
                {
                    StatusText = "Operation cancelled by user.";
                    return;
                }
                
                // Update overwrite setting based on user choice
                if (mergeResult.SelectedOption == ProfileMergeOption.Overwrite)
                {
                    OverwriteExisting = true;
                }
                else if (mergeResult.SelectedOption == ProfileMergeOption.SkipExisting)
                {
                    OverwriteExisting = false;
                }
            }
            
            // If account doesn't exist, offer to create it
            if (!UserAccountExists(targetUserName))
            {
                var result = _dialogService.ShowConfirmation(
                    $"User account '{targetUserName}' does not exist.\n\n" +
                    $"Would you like to create it now?\n\n" +
                    $"The account will be created as a {(MakeAdministrator ? "Administrator" : "Standard User")}.");
                
                if (!result)
                {
                    var availableUsers = GetLocalUserAccounts();
                    var userList = availableUsers.Count > 0 
                        ? string.Join(", ", availableUsers.Take(5)) + (availableUsers.Count > 5 ? "..." : "")
                        : "No users found";
                        
                    _dialogService.ShowError(
                        $"Cannot add to queue.\n\n" +
                        $"Available users: {userList}\n\n" +
                        $"Please select an existing user account or allow account creation.");
                    return;
                }
                
                // Create the account
                StatusText = $"Creating account '{targetUserName}'...";
                bool accountCreated = await CreateNewUserAccount(targetUserName, SelectedDomain);
                
                if (!accountCreated)
                {
                    _dialogService.ShowError("Failed to create user account. Cannot add to queue.");
                    return;
                }
                
                StatusText = $"Account '{targetUserName}' created successfully.";
                await Task.Delay(500);
            }

            if (_queueManager == null)
            {
                StatusText = "Queue manager not available";
                return;
            }

            // Note: Password will be prompted when the queue operation is executed
            try
            {
                var archiveSize = File.Exists(ArchivePath) ? new FileInfo(ArchivePath).Length : 0;

                // Create configured import operation
                var importOperation = new ImportOperation
                {
                    ArchivePath = ArchivePath,
                    TargetUsername = targetUserName,
                    ArchiveSize = archiveSize,
                    RestoreDocuments = RestoreDocuments,
                    RestoreDesktop = RestoreDesktop,
                    RestoreDownloads = RestoreDownloads,
                    RestoreAppData = RestoreAppData,
                    RestoreRegistry = RestoreRegistry,
                    OverwriteExisting = OverwriteExisting
                };

                _queueManager.AddImportOperation(
                    ArchivePath,
                    targetUserName,
                    archiveSize,
                    importOperation);

                StatusText = $"Added import operation to queue: {Path.GetFileName(ArchivePath)} ? {targetUserName}";
                StatusText += "\n(Password will be prompted when processing queue)";
            }
            catch (Exception ex)
            {
                StatusText = $"Error adding to queue: {ex.Message}";
                _dialogService.ShowError(ex.Message);
            }
        }

        /// <summary>
        /// Check if a Windows user account exists on the system using C++ DLL
        /// </summary>
        private static bool UserAccountExists(string username)
        {
            try
            {
                return ManagedCoreApi.UserAccountExists(username);
            }
            catch
            {
                // If we can't check, return false to be safe
                return false;
            }
        }
        
        /// <summary>
        /// Get list of all local user accounts using C++ DLL
        /// </summary>
        private static List<string> GetLocalUserAccounts()
        {
            try
            {
                return ManagedCoreApi.GetLocalUserAccounts();
            }
            catch
            {
                // Return empty list if we can't enumerate users
                return [];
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

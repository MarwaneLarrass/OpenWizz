// ============================================================================
// ImportViewModel.cs - Core ViewModel implementation
//
// This is the main partial class file. Related functionality is split into:
// - ImportViewModel.Account.cs  - Account creation and management
// - ImportViewModel.Browse.cs   - File and folder browsing
// - ImportViewModel.Batch.cs    - Batch import operations
// - ImportViewModel.Cleanup.cs  - Post-import cleanup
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
using System.Linq;
using System.Threading.Tasks;
using System.Windows;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Interop;
using OpenWizz.UI.Models;
using OpenWizz.UI.Views;

namespace OpenWizz.UI.ViewModels;

/// <summary>
/// ViewModel for import operations. Handles profile import workflow,
/// account creation, and archive processing.
/// </summary>
public partial class ImportViewModel : ObservableObject
{
    private readonly ICoreApiService _coreApi;
    private readonly DialogService _dialogService;
    private readonly QueueManager? _queueManager;

    #region Observable Properties - Core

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
    private bool _restoreRegistry;

    [ObservableProperty]
    private bool _overwriteExisting;

    [ObservableProperty]
    private bool _fullImport;

    [ObservableProperty]
    private int _progress;

    [ObservableProperty]
    private string _statusText = string.Empty;

    [ObservableProperty]
    private bool _isImporting;

    [ObservableProperty]
    private bool _canImport = true;

    #endregion

    #region Observable Properties - Account Management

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
    private bool _useExistingUser;

    [ObservableProperty]
    private string _newAccountPassword = string.Empty;

    [ObservableProperty]
    private bool _setCustomPassword;

    [ObservableProperty]
    private bool _removePasswordAfterImport = true;

    #endregion

    #region Constructor

    public ImportViewModel(ICoreApiService coreApi, QueueManager? queueManager = null)
    {
        ArgumentNullException.ThrowIfNull(coreApi);

        _coreApi = coreApi;
        _dialogService = new DialogService();
        _queueManager = queueManager;

        LoadAvailableDomains();
        LoadAvailableUsers();

        UseExistingUser = false;
    }

    #endregion

    #region Import Commands

    [RelayCommand(CanExecute = nameof(CanImport))]
    private async Task ImportAsync()
    {
        if (string.IsNullOrWhiteSpace(ArchivePath))
        {
            _dialogService.ShowWarning("Please select an archive file to import.");
            return;
        }

        string targetUsername = await GetOrCreateTargetUsername();
        if (string.IsNullOrEmpty(targetUsername))
        {
            return;
        }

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
            AdvancedSecurityService.ClearFromMemory(ref password);
        }
    }

    [RelayCommand]
    private async Task ImportNowAsync()
    {
        if (string.IsNullOrWhiteSpace(ArchivePath) && BatchArchiveFiles.Count == 0)
        {
            _dialogService.ShowWarning("Please select an archive file or add files for batch import.");
            return;
        }

        string targetUserName = await GetOrCreateTargetUsername();
        if (string.IsNullOrEmpty(targetUserName))
        {
            return;
        }

        if (!await HandleProfileConflict(targetUserName))
        {
            return;
        }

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
            AdvancedSecurityService.ClearFromMemory(ref password);
        }
    }

    [RelayCommand]
    private async Task AddToQueueAsync()
    {
        if (string.IsNullOrWhiteSpace(ArchivePath))
        {
            _dialogService.ShowWarning("Please select an archive file.");
            return;
        }

        var targetUserName = UseExistingUser ? SelectedExistingUser : NewAccountName;

        if (string.IsNullOrWhiteSpace(targetUserName))
        {
            _dialogService.ShowWarning("Please specify a target username.");
            return;
        }

        if (!await HandleProfileConflict(targetUserName))
        {
            return;
        }

        if (!await EnsureUserAccountExists(targetUserName))
        {
            return;
        }

        if (_queueManager == null)
        {
            StatusText = "Queue manager not available";
            return;
        }

        try
        {
            var archiveSize = ArchiveValidationHelper.GetArchiveSize(ArchivePath);
            var importOperation = CreateImportOperation(targetUserName, archiveSize);

            _queueManager.AddImportOperation(
                ArchivePath,
                targetUserName,
                archiveSize,
                importOperation);

            StatusText = $"Added import operation to queue: {Path.GetFileName(ArchivePath)} → {targetUserName}";
            StatusText += "\n(Password will be prompted when processing queue)";
        }
        catch (Exception ex)
        {
            StatusText = $"Error adding to queue: {ex.Message}";
            _dialogService.ShowError(ex.Message);
        }
    }

    #endregion

    #region Import Processing

    private async Task ProcessSingleImport(string targetUsername, string? password = null)
    {
        if (!ArchiveValidationHelper.ArchiveExists(ArchivePath))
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
            ShowImportCompletionMessage(targetUsername);
            CleanupDesktopLogFiles(targetUsername);
        }
        else
        {
            HandleImportError(result);
        }
    }

    private async Task ProcessSingleImportNow(string? password = null)
    {
        if (!ArchiveValidationHelper.ArchiveExists(ArchivePath))
        {
            _dialogService.ShowError("Archive file not found.");
            return;
        }

        string targetUserName = UseExistingUser ? SelectedExistingUser : NewAccountName;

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

        var importOperation = CreateImportOperation(targetUserName, 
            ArchiveValidationHelper.GetArchiveSize(ArchivePath));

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

            if (SetAsDefaultProfile)
            {
                await SetUserAsDefaultProfile(targetUserName);
            }
        }
        else
        {
            HandleImportError(result);
        }
    }

    #endregion

    #region Helper Methods

    private async Task<string> GetOrCreateTargetUsername()
    {
        if (UseExistingUser)
        {
            if (string.IsNullOrWhiteSpace(SelectedExistingUser))
            {
                _dialogService.ShowWarning("Please select an existing user account.");
                return string.Empty;
            }
            return SelectedExistingUser;
        }

        if (string.IsNullOrWhiteSpace(NewAccountName))
        {
            _dialogService.ShowWarning("Please enter a name for the new account.");
            return string.Empty;
        }

        StatusText = $"Creating new account '{NewAccountName}'...";
        bool accountCreated = await CreateNewUserAccount(NewAccountName, SelectedDomain);

        if (!accountCreated)
        {
            StatusText = "Account creation failed. Import cancelled.";
            return string.Empty;
        }

        StatusText = $"Account '{NewAccountName}' created successfully. Starting import...";
        await Task.Delay(1000);
        return NewAccountName;
    }

    private async Task<bool> HandleProfileConflict(string targetUserName)
    {
        var conflictInfo = _coreApi.CheckProfileExists(targetUserName);
        if (conflictInfo?.ProfileExists != true)
        {
            return true;
        }

        var archiveName = Path.GetFileName(ArchivePath);
        var mergeResult = _dialogService.ShowMergeDetectionDialog(conflictInfo, archiveName);

        if (mergeResult.Cancelled)
        {
            StatusText = "Import cancelled by user.";
            return false;
        }

        OverwriteExisting = mergeResult.SelectedOption == ProfileMergeOption.Overwrite;
        return true;
    }

    private async Task<bool> EnsureUserAccountExists(string targetUserName)
    {
        if (UserAccountExists(targetUserName))
        {
            return true;
        }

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
            return false;
        }

        StatusText = $"Creating account '{targetUserName}'...";
        bool accountCreated = await CreateNewUserAccount(targetUserName, SelectedDomain);

        if (!accountCreated)
        {
            _dialogService.ShowError("Failed to create user account. Cannot add to queue.");
            return false;
        }

        StatusText = $"Account '{targetUserName}' created successfully.";
        await Task.Delay(500);
        return true;
    }

    private ImportOperation CreateImportOperation(string targetUserName, long archiveSize)
    {
        return new ImportOperation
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
    }

    private void HandleImportError(OperationResult result)
    {
        HandleImportError(result.ErrorCode, result.ErrorMessage);
    }

    private void HandleImportError(Services.QueueOperationResult result)
    {
        // QueueOperationResult doesn't have ErrorCode, check message only
        HandleImportError(-1, result.ErrorMessage);
    }

    private void HandleImportError(int errorCode, string? errorMessage)
    {
        if (errorCode == (int)ErrorCode.ARCHIVE_PASSWORD_REQUIRED ||
            (errorMessage?.Contains("password", StringComparison.OrdinalIgnoreCase) == true))
        {
            StatusText = "Wrong password. Please try again.";
            _dialogService.ShowError("Wrong password or archive requires a password. Please try again.");
        }
        else
        {
            StatusText = $"Import failed: {errorMessage}";
            _dialogService.ShowError($"Import failed: {errorMessage}");
        }
    }

    /// <summary>
    /// Prompts for password if archive is encrypted.
    /// </summary>
    /// <returns>Password string, empty if no encryption needed, or null if cancelled</returns>
    private static string? PromptForPassword(string archivePath)
    {
        if (!ArchiveValidationHelper.IsArchiveEncrypted(archivePath))
        {
            return string.Empty;
        }

        var (password, cancelled) = PasswordInputDialog.Show(
            Application.Current.MainWindow,
            archivePath);

        return cancelled ? null : password;
    }

    #endregion
}

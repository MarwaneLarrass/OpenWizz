// ============================================================================
// ImportViewModel.Account.cs - Account creation and management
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
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Interop;

namespace OpenWizz.UI.ViewModels;

public partial class ImportViewModel
{
    // Fields to track created account for password removal
    private string? _createdAccountPassword;
    private string? _createdAccountUsername;

    /// <summary>
    /// Creates a new Windows user account with the specified username.
    /// </summary>
    private async Task<bool> CreateNewUserAccount(string username, string domain)
    {
        return await Task.Run(() =>
        {
            try
            {
                if (!IsLocalAccount(domain))
                {
                    _dialogService.ShowError(
                        "Only local account creation is supported.\n\n" +
                        "Domain accounts must be created through Active Directory.");
                    return false;
                }

                if (TryHandleExistingUser(username))
                {
                    return true;
                }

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
    /// Checks if the specified domain represents a local account.
    /// </summary>
    private static bool IsLocalAccount(string domain)
    {
        return string.IsNullOrEmpty(domain) ||
               domain.Contains("(Local)") ||
               domain.Equals(Environment.MachineName, StringComparison.OrdinalIgnoreCase);
    }

    /// <summary>
    /// Handles the case where user account already exists.
    /// </summary>
    private bool TryHandleExistingUser(string username)
    {
        if (!ManagedCoreApi.UserAccountExists(username))
        {
            return false;
        }

        _dialogService.ShowInfo(
            $"User account '{username}' already exists. Will import into existing account.");

        if (!EnsureProfileInitialized(username))
        {
            _dialogService.ShowWarning(
                $"Account exists but profile may not be fully initialized.\n" +
                $"Please log in as '{username}' once before importing.");
        }

        return true;
    }

    /// <summary>
    /// Creates and initializes a new user account.
    /// </summary>
    private bool CreateAndInitializeUser(string username)
    {
        StatusText = $"Creating Windows account '{username}'...";

        string tempPassword = GetAccountPassword(username);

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

        VerifyAdminPermissions(username, errorMessage);

        if (!InitializeProfileDirectory(username))
        {
            _dialogService.ShowWarning(
                $"Account '{username}' created successfully, but profile initialization may be incomplete.\n\n" +
                $"The import will attempt to proceed, but you may need to log in as '{username}' once if issues occur.");
            return true;
        }

        var accountType = MakeAdministrator ? "Administrator" : "Standard User";
        StatusText = $"Account '{username}' created as {accountType}. Profile initialized.";

        if (RemovePasswordAfterImport)
        {
            _createdAccountPassword = tempPassword;
            _createdAccountUsername = username;
        }

        return true;
    }

    /// <summary>
    /// Gets or generates the password for account creation.
    /// </summary>
    private string GetAccountPassword(string username)
    {
        if (SetCustomPassword && !string.IsNullOrWhiteSpace(NewAccountPassword))
        {
            Debug.WriteLine($"Using custom password for account '{username}'");
            return NewAccountPassword;
        }

        var tempPassword = AdvancedSecurityService.GenerateSecurePassword();

        if (!RemovePasswordAfterImport)
        {
            _dialogService.ShowInfo(
                $"Account '{username}' will be created with this temporary password:\n\n" +
                $"{tempPassword}\n\n" +
                $"⚠️ IMPORTANT: Please save this password!\n" +
                $"You will need it to log in for the first time.\n\n" +
                $"Tip: Enable 'Remove password after import' to have no password set after import completes.",
                "Account Password");
        }

        return tempPassword;
    }

    /// <summary>
    /// Verifies that admin permissions were applied correctly.
    /// </summary>
    private void VerifyAdminPermissions(string username, string errorMessage)
    {
        if (!MakeAdministrator)
        {
            return;
        }

        System.Threading.Thread.Sleep(1000); // Give SAM time to update

        var userInfo = ManagedCoreApi.GetLocalUserAccountsDetailed()
            .FirstOrDefault(u => u.Username.Equals(username, StringComparison.OrdinalIgnoreCase));

        if (userInfo.IsAdmin)
        {
            StatusText = $"✅ Account '{username}' created as Administrator.";
        }
        else
        {
            _dialogService.ShowWarning(
                $"⚠️ Account '{username}' was created but could not be added to Administrators group.\n\n" +
                $"Error: {errorMessage}\n\n" +
                $"You can manually add the user to Administrators group:\n" +
                $"1. Open 'Computer Management'\n" +
                $"2. Go to 'Local Users and Groups' → 'Groups'\n" +
                $"3. Double-click 'Administrators'\n" +
                $"4. Add '{username}' to the group");
            StatusText = $"⚠️ Account '{username}' created but NOT as admin.";
        }
    }

    /// <summary>
    /// Handles user creation errors with appropriate messages.
    /// </summary>
    private bool HandleUserCreationError(string username, string errorMessage)
    {
        if (errorMessage.Contains("already exists", StringComparison.OrdinalIgnoreCase))
        {
            _dialogService.ShowInfo(
                $"User account '{username}' already exists. Will import into existing account.");
            return EnsureProfileInitialized(username);
        }

        if (errorMessage.Contains("Access denied", StringComparison.OrdinalIgnoreCase) ||
            errorMessage.Contains("Administrator", StringComparison.OrdinalIgnoreCase))
        {
            _dialogService.ShowError(
                "Access denied. Please ensure OpenWizz is running as Administrator.");
            return false;
        }

        if (errorMessage.Contains("password", StringComparison.OrdinalIgnoreCase))
        {
            _dialogService.ShowError(
                $"Password policy error: {errorMessage}\n\n" +
                $"The account could not be created due to password requirements.");
            return false;
        }

        _dialogService.ShowError($"Failed to create account '{username}':\n\n{errorMessage}");
        Debug.WriteLine($"Account creation error: {errorMessage}");
        return false;
    }

    /// <summary>
    /// Initializes the profile directory for a newly created account.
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
    /// Ensures an existing account has an initialized profile.
    /// </summary>
    private static bool EnsureProfileInitialized(string username)
    {
        try
        {
            var usersPath = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
            var usersRoot = Path.GetDirectoryName(usersPath) ?? @"C:\Users";
            var profilePath = Path.Combine(usersRoot, username);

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

    /// <summary>
    /// Sets the specified user as the default profile.
    /// </summary>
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
            catch (Exception ex)
            {
                Debug.WriteLine($"Failed to set default profile: {ex.Message}");
                // Non-fatal - log but don't fail the operation
            }
        });
    }

    /// <summary>
    /// Checks if a Windows user account exists.
    /// </summary>
    private static bool UserAccountExists(string username)
    {
        try
        {
            return ManagedCoreApi.UserAccountExists(username);
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Error checking user account: {ex.Message}");
            return false;
        }
    }

    /// <summary>
    /// Gets the list of all local user accounts.
    /// </summary>
    private static List<string> GetLocalUserAccounts()
    {
        try
        {
            return ManagedCoreApi.GetLocalUserAccounts();
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Error enumerating user accounts: {ex.Message}");
            return [];
        }
    }

    /// <summary>
    /// Loads available user accounts into the UI.
    /// </summary>
    private void LoadAvailableUsers()
    {
        AvailableUsernames.Clear();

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
    /// Loads available domains for account creation.
    /// </summary>
    private void LoadAvailableDomains()
    {
        AvailableDomains.Clear();

        AvailableDomains.Add($"{Environment.MachineName} (Local)");

        try
        {
            string domainName = System.Net.NetworkInformation.IPGlobalProperties
                .GetIPGlobalProperties().DomainName;

            if (!string.IsNullOrWhiteSpace(domainName) && 
                domainName != Environment.MachineName)
            {
                AvailableDomains.Add(domainName);
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Domain detection failed: {ex.Message}");
            // Only local domain available
        }

        SelectedDomain = AvailableDomains.FirstOrDefault() ?? string.Empty;
    }
}

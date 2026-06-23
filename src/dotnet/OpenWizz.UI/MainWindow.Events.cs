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


using OpenWizz.UI.Views;
using System.Runtime.InteropServices;

namespace OpenWizz.UI;

public partial class MainWindow
{
    private const uint ShErbNoconfirmation = 0x00000001;
    private const uint ShErbNoprogressui = 0x00000002;
    private const uint ShErbNosound = 0x00000004;

    [DllImport("shell32.dll", CharSet = CharSet.Unicode)]
    private static extern int SHEmptyRecycleBin(IntPtr hwnd, string? pszRootPath, uint dwFlags);

    #region Navigation Event Handlers

    private async void RefreshButton_Click(object sender, RoutedEventArgs e) => await RefreshProfilesAsync();
 
    private void ConfigureImportButton_Click(object sender, RoutedEventArgs e) =>
        MainTabControl.SelectedIndex = 1; // Import tab (Profiles=0, Import=1, Queue=2, Settings=3)

    private void MainTabControl_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (!ReferenceEquals(e.OriginalSource, MainTabControl))
        {
            return;
        }

        // When switching to Profiles tab (index 0), ensure profiles are displayed
        if (MainTabControl.SelectedIndex == 0 && _isInitialized)
        {
            System.Diagnostics.Debug.WriteLine("[MainWindow] Switched to Profiles tab, ensuring display is updated");

            // Ensure the display is updated when switching to this tab
            // This handles the case where the DataGrid wasn't ready during initial load
            UpdateProfileDisplay();
            UpdateStats();
        }
    }

    #endregion

    #region Profile Grid Event Handlers

    private void SearchBox_TextChanged(object sender, TextChangedEventArgs e)
    {
        if (!_isInitialized)
        {
            return;
        }

        UpdateProfileDisplay();
    }

    private void FilterCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (!_isInitialized)
        {
            return;
        }

        UpdateProfileDisplay();
    }

    private void ProfilesDataGrid_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (!_isInitialized || ProfilesDataGrid is null)
        {
            return;
        }

        // Support multi-selection
        _selectedProfiles = [.. ProfilesDataGrid.SelectedItems.Cast<UserProfile>()];
        _selectedProfile = _selectedProfiles.Count > 0 ? _selectedProfiles[0] : null;

        var hasSelection = _selectedProfiles.Count > 0;

        // For multi-selection: all selected profiles must be exportable
        var canExport = hasSelection && _selectedProfiles.All(p => p.CanExport);

        // Delete allowed for selected profiles that are:
        // - Not currently loaded (user logged in)
        // - Not the current user's profile
        // - Not system profiles
        var canDelete = hasSelection && _selectedProfiles.All(p =>
             !p.IsLoaded &&           // Not currently logged in
             !p.IsCurrentUser &&      // Not current user
             !p.IsSystemProfile);     // Not a system profile

        if (AddToExportQueueButton is not null)
        {
            AddToExportQueueButton.IsEnabled = canExport;
        }

        if (DeleteProfileButton is not null)
        {
            DeleteProfileButton.IsEnabled = canDelete;
        }

        if (CleanProfileButton is not null)
        {
            CleanProfileButton.IsEnabled = hasSelection;
        }

        // Update status text based on selection count
        if (SelectedProfileText is null)
        {
            return;
        }

        if (_selectedProfiles.Count > 1)
        {
            SelectedProfileText.Text = L("Profiles.Profiles_SelectedCount", _selectedProfiles.Count);
        }
        else if (_selectedProfile is not null)
        {
            SelectedProfileText.Text = L("Profiles.Profiles_Selected", _selectedProfile.Username, _selectedProfile.FormattedSize);
        }
        else
        {
            SelectedProfileText.Text = L("Profiles.Profiles_NoSelection");
        }
    }

    #endregion

    #region Queue Operation Event Handlers

    private void AddToExportQueueButton_Click(object sender, RoutedEventArgs e)
    {
        if (_selectedProfiles.Count == 0)
        {
            return;
        }

        try
        {
            // Prompt for archive encryption password before adding to queue
            var encryptionResult = Views.PasswordPromptDialog.ShowDialog(this);
            if (encryptionResult.Cancelled)
            {
                return;
            }

            string? archivePassword = encryptionResult.EnableEncryption
                ? encryptionResult.GetPasswordString()
                : null;

            var (addedCount, alreadyInQueueCount) = QueueSelectedProfiles(archivePassword);

            if (alreadyInQueueCount > 0 && addedCount == 0)
            {
                ShowWarning(L("Shared.Message_AlreadyInQueue", _selectedProfiles[0].Username));
            }
            else if (addedCount > 0)
            {
                var message = BuildQueueConfirmationMessage(addedCount);

                var result = ThemedMessageBoxWindow.Show(
                    message + "\n\n" + L("Shared.Message_GoToQueueNow"),
                    L("Shared.Message_AddedToQueue"),
                    MessageBoxButton.YesNo,
                    MessageBoxImage.Information,
                    this);

                if (result == MessageBoxResult.Yes)
                {
                    MainTabControl.SelectedIndex = 2; // Queue tab (Profiles=0, Import=1, Queue=2, Settings=3)
                }
                else
                {
                    SetStatus(L("Shared.Message_AddedToQueue", $"{addedCount} profile{(addedCount > 1 ? "s" : "")}"), false);
                }
            }
        }
        catch (Exception ex)
        {
            ShowError(L(StringConstants.MessageError) + ": " + ex.Message);
        }
    }

    private (int addedCount, int alreadyInQueueCount) QueueSelectedProfiles(string? archivePassword)
    {
        var addedCount = 0;
        var alreadyInQueueCount = 0;

        foreach (var profile in _selectedProfiles)
        {
            if (TryQueueSelectedProfile(profile, archivePassword))
            {
                addedCount++;
            }
            else
            {
                alreadyInQueueCount++;
            }
        }

        return (addedCount, alreadyInQueueCount);
    }

    private bool TryQueueSelectedProfile(UserProfile profile, string? archivePassword)
    {
        if (_queueManager?.IsProfileInQueue(profile.Username) == true)
        {
            return false;
        }

        _queueManager?.AddExportOperation(
            profile.Username,
            null,
            profile.ProfileSize,
            archivePassword);
        AppendLog($"Export queued: {profile.Username} ({profile.FormattedSize})");
        return true;
    }

    private string BuildQueueConfirmationMessage(int addedCount)
    {
        if (addedCount == 1)
        {
            return L("Shared.Message_ProfileAddedToQueue", _selectedProfiles[0].Username);
        }

        var addedProfiles = _selectedProfiles
            .Where(p => _queueManager?.IsProfileInQueue(p.Username) == true)
            .Select(p => $"  • {p.Username}")
            .Take(10);

        var profileList = string.Join("\n", addedProfiles);
        if (addedCount > 10)
        {
            profileList += $"\n  ... and {addedCount - 10} more";
        }

        return L("Shared.Message_ProfilesAddedToQueue", addedCount) + "\n\n" + profileList;
    }

    private async void CleanProfileButton_Click(object sender, RoutedEventArgs e)
    {
        if (_selectedProfiles.Count == 0)
        {
            return;
        }

        var confirmResult = ThemedMessageBoxWindow.Show(
            $"Are you sure you want to clean cache and temp files for {_selectedProfiles.Count} selected profile(s)?",
            "Clean Profiles",
            MessageBoxButton.YesNo,
            MessageBoxImage.Question,
            this);

        if (confirmResult != MessageBoxResult.Yes)
        {
            return;
        }

        SetStatus("Cleaning profiles...", true);

        var (successCount, failCount) = await CleanSelectedProfilesAsync();

        await RefreshProfilesAsync();
        SetStatus($"Cleaned {successCount} profile(s). {(failCount > 0 ? $"{failCount} failed." : "")}", false);
    }

    private Task<(int successCount, int failCount)> CleanSelectedProfilesAsync()
    {
        return Task.Run(() =>
        {
            var successCount = 0;
            var failCount = 0;

            foreach (var profile in _selectedProfiles)
            {
                if (TryCleanSelectedProfile(profile))
                {
                    successCount++;
                }
                else
                {
                    failCount++;
                }
            }

            return (successCount, failCount);
        });
    }

    private static bool TryCleanSelectedProfile(UserProfile profile)
    {
        try
        {
            if (string.IsNullOrWhiteSpace(profile.Path) || !Directory.Exists(profile.Path))
            {
                return false;
            }

            var localAppData = Path.Combine(profile.Path, "AppData", "Local");
            var roamingAppData = Path.Combine(profile.Path, "AppData", "Roaming");

            // User temp
            CleanIfExists(Path.Combine(localAppData, "Temp"));

            // Chromium browsers
            CleanChromiumCaches(Path.Combine(localAppData, "Google", "Chrome", "User Data"));
            CleanChromiumCaches(Path.Combine(localAppData, "Microsoft", "Edge", "User Data"));

            // Firefox
            CleanFirefoxCaches(Path.Combine(localAppData, "Mozilla", "Firefox", "Profiles"));

            // Windows shell and error reporting caches
            CleanPatternFiles(Path.Combine(localAppData, "Microsoft", "Windows", "Explorer"), "thumbcache_*.db");
            CleanIfExists(Path.Combine(localAppData, "Microsoft", "Windows", "WER", "ReportArchive"));
            CleanIfExists(Path.Combine(localAppData, "Microsoft", "Windows", "WER", "ReportQueue"));

            // Heavy app caches
            CleanCacheFolders(Path.Combine(roamingAppData, "Discord"));
            CleanCacheFolders(Path.Combine(roamingAppData, "Spotify"));
            CleanCacheFolders(Path.Combine(roamingAppData, "Microsoft", "Teams"));
            CleanCacheFolders(Path.Combine(localAppData, "Microsoft", "Teams"));

            if (profile.IsCurrentUser)
            {
                TryEmptyRecycleBinForCurrentUser();
            }

            return true;
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"Failed to clean profile {profile.Username}: {ex.Message}");
            return false;
        }
    }

    private static void CleanIfExists(string path)
    {
        if (Directory.Exists(path))
        {
            CleanDirectory(path);
        }
    }

    private static void CleanChromiumCaches(string userDataRoot)
    {
        if (!Directory.Exists(userDataRoot))
        {
            return;
        }

        foreach (var profileDirectory in Directory.EnumerateDirectories(userDataRoot))
        {
            CleanIfExists(Path.Combine(profileDirectory, "Cache"));
            CleanIfExists(Path.Combine(profileDirectory, "Code Cache"));
            CleanIfExists(Path.Combine(profileDirectory, "GPUCache"));
        }
    }

    private static void CleanFirefoxCaches(string profilesRoot)
    {
        if (!Directory.Exists(profilesRoot))
        {
            return;
        }

        foreach (var profileDirectory in Directory.EnumerateDirectories(profilesRoot))
        {
            CleanIfExists(Path.Combine(profileDirectory, "cache2"));
        }
    }

    private static void CleanCacheFolders(string appRoot)
    {
        if (!Directory.Exists(appRoot))
        {
            return;
        }

        CleanIfExists(Path.Combine(appRoot, "Cache"));
        CleanIfExists(Path.Combine(appRoot, "Code Cache"));
        CleanIfExists(Path.Combine(appRoot, "GPUCache"));
    }

    private static void CleanPatternFiles(string directoryPath, string pattern)
    {
        if (!Directory.Exists(directoryPath))
        {
            return;
        }

        try
        {
            foreach (var filePath in Directory.EnumerateFiles(directoryPath, pattern, SearchOption.TopDirectoryOnly))
            {
                try
                {
                    var attributes = File.GetAttributes(filePath);
                    if ((attributes & FileAttributes.ReadOnly) != 0)
                    {
                        File.SetAttributes(filePath, attributes & ~FileAttributes.ReadOnly);
                    }

                    File.Delete(filePath);
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"[CleanPatternFiles] Skipped file '{filePath}': {ex.Message}");
                }
            }
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"[CleanPatternFiles] Failed on '{directoryPath}' with pattern '{pattern}': {ex.Message}");
        }
    }

    private static void TryEmptyRecycleBinForCurrentUser()
    {
        try
        {
            _ = SHEmptyRecycleBin(IntPtr.Zero, null, ShErbNoconfirmation | ShErbNoprogressui | ShErbNosound);
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"[TryEmptyRecycleBinForCurrentUser] Failed: {ex.Message}");
        }
    }

    private static void CleanDirectory(string path)
    {
        try
        {
            var dir = new DirectoryInfo(path);

            foreach (var file in dir.EnumerateFiles("*", SearchOption.TopDirectoryOnly))
            {
                try
                {
                    if ((file.Attributes & FileAttributes.ReadOnly) != 0)
                    {
                        file.Attributes &= ~FileAttributes.ReadOnly;
                    }

                    file.Delete();
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"[CleanDirectory] Skipped file '{file.FullName}': {ex.Message}");
                }
            }

            foreach (var subDir in dir.EnumerateDirectories("*", SearchOption.TopDirectoryOnly))
            {
                try
                {
                    subDir.Delete(true);
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"[CleanDirectory] Skipped directory '{subDir.FullName}': {ex.Message}");
                }
            }
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"[CleanDirectory] Failed on '{path}': {ex.Message}");
        }
    }

    private async void DeleteProfileButton_Click(object sender, RoutedEventArgs e)
     {
         if (_selectedProfiles.Count == 0)
         {
             return;
         }

         // Handle multi-selection delete
         if (_selectedProfiles.Count > 1)
         {
             await DeleteMultipleProfilesAsync();
             return;
         }

         // Single profile delete
         if (_selectedProfile is null)
         {
             return;
         }

         var username = _selectedProfile.Username;

         // First confirmation - warning about what will be deleted
         var firstConfirmResult = ThemedMessageBoxWindow.Show(
             L("Profiles.Profiles_DeleteConfirm1", username, _selectedProfile.FormattedSize),
             L("Profiles.Profiles_DeleteProfile"),
             MessageBoxButton.YesNo,
             MessageBoxImage.Warning,
             this);

         if (firstConfirmResult != MessageBoxResult.Yes)
         {
             SetStatus(L("Shared.Operation_Cancelled"), false);
             return;
         }

         // Second confirmation
         var secondConfirmResult = ThemedMessageBoxWindow.Show(
             L("Profiles.Profiles_DeleteConfirm2", username),
             L("Profiles.Profiles_DeleteProfileFinal"),
             MessageBoxButton.YesNo,
             MessageBoxImage.Stop,
             this);

         if (secondConfirmResult != MessageBoxResult.Yes)
         {
             SetStatus(L("Shared.Operation_Cancelled"), false);
             return;
         }

         await DeleteSingleProfileAsync(username);
     }

    #endregion
}

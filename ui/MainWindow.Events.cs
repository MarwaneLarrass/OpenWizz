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
using System.Linq;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Models;
using OpenWizz.UI.Services;
using OpenWizz.UI.Views;

namespace OpenWizz.UI;

public partial class MainWindow
{
        #region Navigation Event Handlers

        private async void RefreshButton_Click(object sender, RoutedEventArgs e)
        {
            await RefreshProfilesAsync();
        }

        private void ConfigureImportButton_Click(object sender, RoutedEventArgs e)
        {
            MainTabControl.SelectedIndex = 1; // Import tab (Profiles=0, Import=1, Queue=2, Settings=3)
        }

        private void MainTabControl_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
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
            
            bool hasSelection = _selectedProfiles.Count > 0;
            
            // For multi-selection: all selected profiles must be exportable
            bool canExport = hasSelection && _selectedProfiles.All(p => p.CanExport);
            
            // Delete allowed for selected profiles that are:
            // - Not currently loaded (user logged in)
            // - Not the current user's profile
            // - Not system profiles
            bool canDelete = hasSelection && _selectedProfiles.All(p => 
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

                int addedCount = 0;
                int alreadyInQueueCount = 0;

                foreach (var profile in _selectedProfiles)
                {
                    // Check if already in queue
                    if (_queueManager?.IsProfileInQueue(profile.Username) == true)
                    {
                        alreadyInQueueCount++;
                        continue;
                    }

                    _queueManager?.AddExportOperation(
                        profile.Username, 
                        null,
                        profile.ProfileSize,
                        archivePassword);
                    AppendLog($"Export queued: {profile.Username} ({profile.FormattedSize})");
                    addedCount++;
                }
                
                // Show appropriate message
                if (alreadyInQueueCount > 0 && addedCount == 0)
                {
                    ShowWarning(L("Shared.Message_AlreadyInQueue", _selectedProfiles[0].Username));
                }
                else if (addedCount > 0)
                {
                    // Build confirmation message
                    string message;
                    string profileList;
                    
                    if (addedCount == 1)
                    {
                        profileList = _selectedProfiles[0].Username;
                        message = L("Shared.Message_ProfileAddedToQueue", profileList);
                    }
                    else
                    {
                        // List all added profiles
                        var addedProfiles = _selectedProfiles
                            .Where(p => _queueManager?.IsProfileInQueue(p.Username) == true)
                            .Select(p => $"  • {p.Username}")
                            .Take(10); // Limit to 10 for display
                        
                        profileList = string.Join("\n", addedProfiles);
                        if (addedCount > 10)
                        {
                            profileList += $"\n  ... and {addedCount - 10} more";
                        }
                        
                        message = L("Shared.Message_ProfilesAddedToQueue", addedCount) + "\n\n" + profileList;
                    }
                    
                    // Show confirmation dialog with option to go to Queue
                    var result = ThemedMessageBoxWindow.Show(
                        message + "\n\n" + L("Shared.Message_GoToQueueNow"),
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
                        SetStatus(L("Shared.Message_AddedToQueue", $"{addedCount} profile{(addedCount > 1 ? "s" : "")}"), false);
                    }
                }
            }
            catch (Exception ex)
            {
                ShowError(L(StringConstants.MessageError) + ": " + ex.Message);
            }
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

            int successCount = 0;
            int failCount = 0;

            await Task.Run(() =>
            {
                foreach (var profile in _selectedProfiles)
                {
                    try
                    {
                        if (string.IsNullOrEmpty(profile.Path) || !System.IO.Directory.Exists(profile.Path))
                            continue;

                        // Clean Temp
                        var tempPath = System.IO.Path.Combine(profile.Path, "AppData", "Local", "Temp");
                        if (System.IO.Directory.Exists(tempPath))
                        {
                            CleanDirectory(tempPath);
                        }

                        // Clean Chrome Cache
                        var chromeCache = System.IO.Path.Combine(profile.Path, "AppData", "Local", "Google", "Chrome", "User Data", "Default", "Cache");
                        if (System.IO.Directory.Exists(chromeCache))
                        {
                            CleanDirectory(chromeCache);
                        }

                        // Clean Edge Cache
                        var edgeCache = System.IO.Path.Combine(profile.Path, "AppData", "Local", "Microsoft", "Edge", "User Data", "Default", "Cache");
                        if (System.IO.Directory.Exists(edgeCache))
                        {
                            CleanDirectory(edgeCache);
                        }

                        successCount++;
                    }
                    catch (Exception ex)
                    {
                        System.Diagnostics.Debug.WriteLine($"Failed to clean profile {profile.Username}: {ex.Message}");
                        failCount++;
                    }
                }
            });

            await RefreshProfilesAsync();
            SetStatus($"Cleaned {successCount} profile(s). {(failCount > 0 ? $"{failCount} failed." : "")}", false);
        }

        private void CleanDirectory(string path)
        {
            try
            {
                var dir = new System.IO.DirectoryInfo(path);
                foreach (var file in dir.EnumerateFiles())
                {
                    try { file.Delete(); } catch { }
                }
                foreach (var subDir in dir.EnumerateDirectories())
                {
                    try { subDir.Delete(true); } catch { }
                }
            }
            catch { }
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

// ============================================================================
// MainWindow.Events.cs
// General UI event handlers for MainWindow (partial class)
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

using System;
using System.Linq;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Models;
using OpenWizz.UI.Services;
using OpenWizz.UI.Views;

namespace OpenWizz.UI
{
    public partial class MainWindow
    {
        #region Navigation Event Handlers

        private void RefreshButton_Click(object sender, RoutedEventArgs e)
        {
            _ = RefreshProfilesAsync();
        }

        private void SettingsButton_Click(object sender, RoutedEventArgs e)
        {
            MainTabControl.SelectedIndex = 5; // Settings tab (Dashboard=0, Profiles=1, Import=2, Queue=3, Advanced=4, Settings=5)
        }

        private void ConfigureImportButton_Click(object sender, RoutedEventArgs e)
        {
            MainTabControl.SelectedIndex = 2; // Import tab (Dashboard=0, Profiles=1, Import=2)
        }

        private void GoToQueue_Click(object sender, RoutedEventArgs e)
        {
            // Switch to queue tab (Dashboard=0, Profiles=1, Import=2, Queue=3)
            if (MainTabControl is not null)
                MainTabControl.SelectedIndex = 3;
        }

        #endregion

        #region Profile Grid Event Handlers

        private void SearchBox_TextChanged(object sender, TextChangedEventArgs e)
        {
            if (!_isInitialized) return;
            UpdateProfileDisplay();
        }

        private void FilterCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (!_isInitialized) return;
            UpdateProfileDisplay();
        }

        private void ProfilesDataGrid_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (!_isInitialized || ProfilesDataGrid == null) return;
            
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
            
            AddToExportQueueButton?.SetValue(IsEnabledProperty, canExport);
            DeleteProfileButton?.SetValue(IsEnabledProperty, canDelete);

            // Update status text based on selection count
            if (SelectedProfileText == null) return;
            
            if (_selectedProfiles.Count > 1)
            {
                SelectedProfileText.Text = L("Profiles.SelectedCount", _selectedProfiles.Count);
            }
            else if (_selectedProfile != null)
            {
                SelectedProfileText.Text = L("Profiles.Selected", _selectedProfile.Username, _selectedProfile.FormattedSize);
            }
            else
            {
                SelectedProfileText.Text = L("Profiles.NoSelection");
            }
        }

        #endregion

        #region Queue Operation Event Handlers

        private void AddToExportQueueButton_Click(object sender, RoutedEventArgs e)
        {
            if (_selectedProfiles.Count == 0) return;

            try
            {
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
                        profile.ProfileSize);
                    addedCount++;
                }
                
                // Show appropriate message
                if (alreadyInQueueCount > 0 && addedCount == 0)
                {
                    ShowWarning(L("Message.AlreadyInQueue", _selectedProfiles[0].Username));
                }
                else if (addedCount > 0)
                {
                    if (addedCount == 1)
                    {
                        SetStatus(L("Message.AddedToQueue", _selectedProfiles[0].Username), false);
                    }
                    else
                    {
                        SetStatus(L("Message.AddedToQueue", $"{addedCount} profiles"), false);
                    }
                }
                
                MainTabControl.SelectedIndex = 3; // Queue tab (Dashboard=0, Profiles=1, Import=2, Queue=3)
            }
            catch (Exception ex)
            {
                ShowError(L(StringConstants.MessageError) + ": " + ex.Message);
            }
        }

        private async void DeleteProfileButton_Click(object sender, RoutedEventArgs e)
        {
            if (_selectedProfiles.Count == 0) return;

            // Handle multi-selection delete
            if (_selectedProfiles.Count > 1)
            {
                await DeleteMultipleProfilesAsync();
                return;
            }

            // Single profile delete
            if (_selectedProfile == null) return;

            var username = _selectedProfile.Username;
            
            // First confirmation - warning about what will be deleted
            var firstConfirmResult = ThemedMessageBoxWindow.Show(
                L("Profiles.DeleteConfirm1", username, _selectedProfile.FormattedSize),
                L("Profiles.DeleteProfile"),
                MessageBoxButton.YesNo,
                MessageBoxImage.Warning,
                this);
            
            if (firstConfirmResult != MessageBoxResult.Yes)
            {
                SetStatus(L("Status.OperationCancelled"), false);
                return;
            }
            
            // Second confirmation - require typing username
            var secondConfirmResult = ThemedMessageBoxWindow.Show(
                L("Profiles.DeleteConfirm2", username),
                L("Profiles.DeleteProfileFinal"),
                MessageBoxButton.YesNo,
                MessageBoxImage.Stop,
                this);
            
            if (secondConfirmResult != MessageBoxResult.Yes)
            {
                SetStatus(L("Status.OperationCancelled"), false);
                return;
            }
            
            await DeleteSingleProfileAsync(username);
        }

        #endregion

        #region Advanced Command Event Handlers

        private void QuickCommand_Click(object sender, RoutedEventArgs e)
        {
            if (sender is Button button && button.Tag is string command)
            {
                if (AdvancedCommandBox is not null)
                    AdvancedCommandBox.Text = command;
                
                // Auto-execute the quick command
                ExecuteAdvancedCommand_Click(sender, e);
            }
        }

        private void AdvancedCommandBox_KeyDown(object sender, System.Windows.Input.KeyEventArgs e)
        {
            if (e.Key == System.Windows.Input.Key.Enter)
            {
                ExecuteAdvancedCommand_Click(sender, new RoutedEventArgs());
                e.Handled = true;
            }
        }

        private async void ExecuteAdvancedCommand_Click(object sender, RoutedEventArgs e)
        {
            var command = AdvancedCommandBox?.Text?.Trim();
            
            if (string.IsNullOrWhiteSpace(command))
            {
                AppendAdvancedOutput(L("Advanced.NoCommandEntered"));
                return;
            }
            
            try
            {
                // Show the command being executed
                AppendAdvancedOutput($"wizz> {command}");
                AppendAdvancedOutput("");
                
                if (_advancedCommandService == null)
                {
                    AppendAdvancedOutput("[ERROR] Command service not initialized");
                    return;
                }
                
                // Execute using the AdvancedCommandService
                var result = await _advancedCommandService.ExecuteCommandAsync(command);
                
                // Output result or error
                if (!string.IsNullOrEmpty(result.Output))
                {
                    AppendAdvancedOutput(result.Output);
                }
                
                if (!result.Success && !string.IsNullOrEmpty(result.Error))
                {
                    AppendAdvancedOutput($"[ERROR] {result.Error}");
                }
                
                AppendAdvancedOutput("");
            }
            catch (Exception ex)
            {
                AppendAdvancedOutput($"[ERROR] {ex.Message}");
            }
        }
        
        private void AppendAdvancedOutput(string text)
        {
            Dispatcher.Invoke(() =>
            {
                if (AdvancedOutputBox == null) return;
                // Clear ready message on first output
                if (AdvancedOutputBox.Text == L("Advanced.ReadyMessage"))
                {
                    AdvancedOutputBox.Text = "";
                }
                
                if (!string.IsNullOrEmpty(AdvancedOutputBox.Text))
                {
                    AdvancedOutputBox.Text += Environment.NewLine;
                }
                
                AdvancedOutputBox.Text += text;
                
                // Scroll to end
                AdvancedOutputBox.ScrollToEnd();
            });
        }

        private void ClearAdvancedOutput_Click(object sender, RoutedEventArgs e)
        {
            if (AdvancedOutputBox is not null)
                AdvancedOutputBox.Text = L("Advanced.ReadyMessage");
            
            AdvancedCommandBox?.SetValue(TextBox.TextProperty, "");
            AdvancedCommandBox?.Focus();
        }

        #endregion
    }
}

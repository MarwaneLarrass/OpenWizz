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
using System.Collections.ObjectModel;
using System.Linq;
using System.Threading.Tasks;
using System.Windows;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Interop;
using OpenWizz.UI.Models;
using OpenWizz.UI.Services;
using OpenWizz.UI.Views;

namespace OpenWizz.UI;

public partial class MainWindow
{
        #region Profile Management

        private async Task RefreshProfilesAsync()
        {
            try
            {
                SetStatus(L("Status.Scanning"), true);

                if (_coreApi is null)
                {
                    SetStatus(L(StringConstants.MessageError), false, true);
                    ShowError(L("Message.CoreApiNotInitialized"));
                    return;
                }

                List<UserProfile>? profiles = null;
                Exception? error = null;

                await Task.Run(() =>
                {
                    try
                    {
                        profiles = _coreApi.GetProfiles();
                    }
                    catch (Exception ex)
                    {
                        error = ex;
                    }
                });

                if (error is not null)
                {
                    SetStatus(L(StringConstants.MessageError) + ": " + error.Message, false, true);
                    ShowError(L("Message.ExportFailed", error.Message));
                    _allProfiles = [];
                    return;
                }

                _allProfiles = new ObservableCollection<UserProfile>(profiles ?? []);

                if (_allProfiles.Count == 0)
                {
                    SetStatus(L("Message.NoProfiles"), false, true);
                }
                else
                {
                    // Show profiles immediately (sizes will show "Calculating...")
                    UpdateProfileDisplay();
                    UpdateStats();
                    SetStatus(L("Status.Found", _allProfiles.Count) + " - " + L("Status.CalculatingSizes"), true);

                    // Start background size calculation
                    await CalculateSizesInBackgroundAsync();
                }
            }
            catch (Exception ex)
            {
                SetStatus(L(StringConstants.MessageError) + ": " + ex.Message, false, true);
                ShowError(L(StringConstants.MessageError) + ": " + ex.Message);
                _allProfiles = [];
            }
        }

        private async Task CalculateSizesInBackgroundAsync()
        {
            if (_coreApi is null)
            {
                return;
            }

            var profilesToCalculate = _allProfiles.Where(p => p.IsSizeCalculating).ToList();
            if (profilesToCalculate.Count == 0)
            {
                SetStatus($"Ready - {_allProfiles.Count} profile(s) found", false);
                return;
            }

            var progress = new Progress<UserProfile>(profile =>
            {
                // Update stats as each profile size is calculated
                UpdateStats();
                
                // Refresh the DataGrid to show updated sizes
                ProfilesDataGrid?.Items.Refresh();
            });

            await _coreApi.CalculateProfileSizesAsync(profilesToCalculate, progress);

            SetStatus($"Ready - {_allProfiles.Count} profile(s) found", false);
            UpdateStats();
        }

        private void UpdateProfileDisplay()
        {
            if (ProfilesDataGrid is null)
            {
                return;
            }
            ProfilesDataGrid.ItemsSource = FilterProfiles([.. _allProfiles]);
        }

        private List<UserProfile> FilterProfiles(List<UserProfile> profiles)
        {
            if (profiles is null) return [];
            
            var result = profiles.AsEnumerable();

            // Filter system profiles based on setting
            if (!_showSystemProfiles)
            {
                result = result.Where(p => !p.IsSystemProfile);
            }

            // Apply search filter
            var searchText = SearchBox?.Text ?? "";
            if (!string.IsNullOrWhiteSpace(searchText))
            {
                result = result.Where(p => 
                    (p.Username?.Contains(searchText, StringComparison.OrdinalIgnoreCase) ?? false) ||
                    (p.Path?.Contains(searchText, StringComparison.OrdinalIgnoreCase) ?? false) ||
                    (p.DomainName?.Contains(searchText, StringComparison.OrdinalIgnoreCase) ?? false));
            }

            // Apply type filter
            if (FilterCombo?.SelectedIndex > 0)
            {
                switch (FilterCombo.SelectedIndex)
                {
                    case 1: // Active Only
                        result = result.Where(p => p.IsActive);
                        break;
                    case 2: // Inactive Only
                        result = result.Where(p => !p.IsActive && !p.IsDisabled);
                        break;
                    case 3: // Domain Only
                        result = result.Where(p => p.IsDomain);
                        break;
                    case 4: // Local Only
                        result = result.Where(p => !p.IsDomain);
                        break;
                    case 5: // Disabled Only
                        result = result.Where(p => p.IsDisabled);
                        break;
                }
            }

            // Sort: Active first, then by username
            return [.. result
                .OrderByDescending(p => p.IsActive)
                .ThenByDescending(p => p.IsLoaded)
                .ThenBy(p => p.Username)];
        }

        private void UpdateStats()
        {
            if (TotalProfilesText is null || ActiveProfilesText is null || 
                DomainProfilesText is null || TotalSizeText is null)
                return;

            TotalProfilesText.Text = _allProfiles.Count.ToString();
            ActiveProfilesText.Text = _allProfiles.Count(p => p.IsActive).ToString();
            DomainProfilesText.Text = _allProfiles.Count(p => p.IsDomain).ToString();

            var totalBytes = _allProfiles.Where(p => !p.IsSizeCalculating).Sum(p => p.ProfileSize);
            var calculatingCount = _allProfiles.Count(p => p.IsSizeCalculating);
            
            if (calculatingCount > 0)
            {
                TotalSizeText.Text = $"{FormatSize(totalBytes)}+";
            }
            else
            {
                TotalSizeText.Text = FormatSize(totalBytes);
            }
        }

        private async Task DeleteMultipleProfilesAsync()
        {
            var count = _selectedProfiles.Count;
            var totalSize = FormatSize(_selectedProfiles.Sum(p => p.ProfileSize));
            var usernames = string.Join(", ", [.. _selectedProfiles.Select(p => p.Username)]);
            
            // First confirmation - warning about what will be deleted
            var firstConfirmResult = ThemedMessageBoxWindow.Show(
                L("Profiles.DeleteMultipleConfirm1", count, totalSize, usernames),
                L("Profiles.DeleteProfile"),
                MessageBoxButton.YesNo,
                MessageBoxImage.Warning,
                this);
            
            if (firstConfirmResult != MessageBoxResult.Yes)
            {
                SetStatus(L("Status.OperationCancelled"), false);
                return;
            }
            
            // Second confirmation - extra warning for multiple profiles
            var secondConfirmResult = ThemedMessageBoxWindow.Show(
                L("Profiles.DeleteMultipleConfirm2", count),
                L("Profiles.DeleteProfileFinal"),
                MessageBoxButton.YesNo,
                MessageBoxImage.Stop,
                this);
            
            if (secondConfirmResult != MessageBoxResult.Yes)
            {
                SetStatus(L("Status.OperationCancelled"), false);
                return;
            }
            
            // Delete all selected profiles
            int successCount = 0;
            int failCount = 0;
            var profilesToDelete = _selectedProfiles.ToList(); // Copy to avoid modification during iteration
            
            foreach (var profile in profilesToDelete)
            {
                try
                {
                    SetStatus(L("Profiles.Deleting", profile.Username), true);
                    
                    var result = await Task.Run(() => _coreApi?.DeleteProfile(profile.Username));
                    
                    if (result?.Success == true)
                    {
                        successCount++;
                    }
                    else
                    {
                        failCount++;
                        System.Diagnostics.Debug.WriteLine($"Failed to delete {profile.Username}: {result?.ErrorMessage}");
                    }
                }
                catch (Exception ex)
                {
                    failCount++;
                    System.Diagnostics.Debug.WriteLine($"Error deleting {profile.Username}: {ex.Message}");
                }
            }
            
            // Show result
            if (failCount == 0)
            {
                ShowSuccess(L("Profiles.DeleteMultipleSuccess", successCount));
                SetStatus(L("Profiles.DeleteMultipleSuccess", successCount), false);
            }
            else if (successCount > 0)
            {
                ShowWarning(L("Profiles.DeleteMultiplePartial", successCount, failCount));
                SetStatus(L("Profiles.DeleteMultiplePartial", successCount, failCount), false, true);
            }
            else
            {
                ShowError(L("Profiles.DeleteMultipleFailed", failCount));
                SetStatus(L("Profiles.DeleteMultipleFailed", failCount), false, true);
            }
            
            // Refresh the profile list
            await RefreshProfilesAsync();
        }

        private async Task DeleteSingleProfileAsync(string username)
        {
            try
            {
                SetStatus(L("Profiles.Deleting", username), true);
                
                // Delete the profile using CoreApi
                var result = await Task.Run(() => _coreApi?.DeleteProfile(username));
                
                if (result?.Success == true)
                {
                    ShowSuccess(L("Profiles.DeleteSuccess", username));
                    SetStatus(L("Profiles.DeleteSuccess", username), false);
                    
                    // Refresh the profile list
                    await RefreshProfilesAsync();
                }
                else
                {
                    var errorMsg = result?.ErrorMessage ?? L("Status.Unknown");
                    ShowError(L(StringConstants.ProfilesDeleteFailed, username, errorMsg));
                    SetStatus(L(StringConstants.ProfilesDeleteFailed, username, errorMsg), false, true);
                }
            }
            catch (Exception ex)
            {
                ShowError(L(StringConstants.ProfilesDeleteFailed, username, ex.Message));
                SetStatus(L(StringConstants.ProfilesDeleteFailed, username, ex.Message), false, true);
            }
    }

    #endregion
}

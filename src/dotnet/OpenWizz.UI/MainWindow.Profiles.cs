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

namespace OpenWizz.UI;

public partial class MainWindow
{
    #region Profile Management

    private async Task RefreshProfilesAsync()
    {
        try
        {
            System.Diagnostics.Debug.WriteLine("[MainWindow] RefreshProfilesAsync started");
            SetStatus(L("Shared.Status_Scanning"), true);

            if (_coreApi is null)
            {
                System.Diagnostics.Debug.WriteLine("[MainWindow] CoreApi is null");
                SetStatus(L(StringConstants.MessageError), false, true);
                ShowError(L("Shared.Message_CoreApiNotInitialized"));
                return;
            }

            List<UserProfile>? profiles = null;
            Exception? error = null;

            await Task.Run(() =>
            {
                try
                {
                    System.Diagnostics.Debug.WriteLine("[MainWindow] Calling RefreshProfiles...");
                    _coreApi.RefreshProfiles();
                    System.Diagnostics.Debug.WriteLine("[MainWindow] Calling GetProfiles...");
                    profiles = _coreApi.GetProfiles();
                    System.Diagnostics.Debug.WriteLine($"[MainWindow] Got {profiles?.Count ?? 0} profiles");
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"[MainWindow] GetProfiles error: {ex.Message}");
                    error = ex;
                }
            });

            if (error is not null)
            {
                SetStatus(L(StringConstants.MessageError) + ": " + error.Message, false, true);
                ShowError(L("Shared.Message_ExportFailed", error.Message));
                _allProfiles = [];
                return;
            }

            _allProfiles = new ObservableCollection<UserProfile>(profiles ?? []);
            System.Diagnostics.Debug.WriteLine($"[MainWindow] _allProfiles set with {_allProfiles.Count} profiles");

            if (_allProfiles.Count == 0)
            {
                SetStatus(L("Shared.Message_NoProfiles"), false, true);
            }
            else
            {
                // Show profiles immediately (sizes will show "Calculating...")
                // Ensure we're on UI thread for UI updates
                await Dispatcher.InvokeAsync(() =>
                {
                    System.Diagnostics.Debug.WriteLine("[MainWindow] Updating display on UI thread");
                    UpdateProfileDisplay();
                    UpdateStats();

                    // If DataGrid is still null, retry after a short delay
                    if (ProfilesDataGrid is null)
                    {
                        System.Diagnostics.Debug.WriteLine("[MainWindow] ProfilesDataGrid is null, scheduling retry");
                        _ = Dispatcher.InvokeAsync(async () =>
                        {
                            await Task.Delay(100);
                            System.Diagnostics.Debug.WriteLine("[MainWindow] Retrying UpdateProfileDisplay");
                            UpdateProfileDisplay();
                            UpdateStats();
                        }, System.Windows.Threading.DispatcherPriority.Loaded);
                    }
                });

                SetStatus(L("Shared.Status_Found", _allProfiles.Count) + " - " + L("Shared.Status_CalculatingSizes"), true);

                // Start background size calculation
                await CalculateSizesInBackgroundAsync();
            }

            System.Diagnostics.Debug.WriteLine("[MainWindow] RefreshProfilesAsync completed");
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"[MainWindow] RefreshProfilesAsync exception: {ex.Message}");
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
        System.Diagnostics.Debug.WriteLine($"[MainWindow] UpdateProfileDisplay called, ProfilesDataGrid is {(ProfilesDataGrid == null ? "null" : "available")}");

        if (ProfilesDataGrid is null)
        {
            System.Diagnostics.Debug.WriteLine("[MainWindow] ProfilesDataGrid is null, cannot update display");
            return;
        }

        var filtered = FilterProfiles([.. _allProfiles]);
        System.Diagnostics.Debug.WriteLine($"[MainWindow] Setting ItemsSource with {filtered.Count} filtered profiles");
        ProfilesDataGrid.ItemsSource = filtered;
    }

    private List<UserProfile> FilterProfiles(List<UserProfile> profiles)
    {
        if (profiles is null)
        {
            System.Diagnostics.Debug.WriteLine("[MainWindow] FilterProfiles: Input is null");
            return [];
        }

        System.Diagnostics.Debug.WriteLine($"[MainWindow] FilterProfiles: Starting with {profiles.Count} profiles");

        var result = profiles.AsEnumerable();

        // Filter system profiles based on setting
        if (!_showSystemProfiles)
        {
            var beforeCount = result.Count();
            result = result.Where(p => !p.IsSystemProfile);
            var afterCount = result.Count();
            System.Diagnostics.Debug.WriteLine($"[MainWindow] FilterProfiles: System profile filter removed {beforeCount - afterCount} profiles (ShowSystem={_showSystemProfiles})");
        }

        // Apply search filter
        var searchText = SearchBox?.Text ?? "";
        if (!string.IsNullOrWhiteSpace(searchText))
        {
            var beforeCount = result.Count();
            result = result.Where(p =>
                (p.Username?.Contains(searchText, StringComparison.OrdinalIgnoreCase) ?? false) ||
                (p.Path?.Contains(searchText, StringComparison.OrdinalIgnoreCase) ?? false) ||
                (p.DomainName?.Contains(searchText, StringComparison.OrdinalIgnoreCase) ?? false));
            var afterCount = result.Count();
            System.Diagnostics.Debug.WriteLine($"[MainWindow] FilterProfiles: Search filter '{searchText}' removed {beforeCount - afterCount} profiles");
        }

        // Apply type filter
        var filterIndex = FilterCombo?.SelectedIndex ?? 0;
        if (filterIndex > 0)
        {
            var beforeCount = result.Count();
            switch (filterIndex)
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
            var afterCount = result.Count();
            System.Diagnostics.Debug.WriteLine($"[MainWindow] FilterProfiles: Type filter (index {filterIndex}) removed {beforeCount - afterCount} profiles");
        }

        // Sort: Active first, then by username
        var finalList = result
            .OrderByDescending(p => p.IsActive)
            .ThenByDescending(p => p.IsLoaded)
            .ThenBy(p => p.Username)
            .ToList();

        System.Diagnostics.Debug.WriteLine($"[MainWindow] FilterProfiles: Returning {finalList.Count} filtered profiles");
        return finalList;
    }

    private void UpdateStats()
    {
        if (TotalProfilesText is null || ActiveProfilesText is null ||
            DomainProfilesText is null || TotalSizeText is null)
        {
            return;
        }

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
        if (!ConfirmDeleteMultipleProfiles(count))
        {
            return;
        }

        var profilesToDelete = _selectedProfiles.ToList();
        var (successCount, failCount) = await DeleteSelectedProfilesAsync(profilesToDelete);

        ShowBatchDeletionResult(successCount, failCount);
        await RefreshProfilesAsync();
    }

    private bool ConfirmDeleteMultipleProfiles(int count)
    {
        var firstConfirmResult = ThemedMessageBoxWindow.Show(
            L("Profiles.Profiles_DeleteConfirmMultiple", count),
            L("Profiles.Profiles_DeleteProfile"),
            MessageBoxButton.YesNo,
            MessageBoxImage.Warning,
            this);

        if (firstConfirmResult != MessageBoxResult.Yes)
        {
            SetStatus(L("Shared.Operation_Cancelled"), false);
            return false;
        }

        var secondConfirmResult = ThemedMessageBoxWindow.Show(
            L("Profiles.Profiles_DeleteMultipleConfirm2", count),
            L("Profiles.Profiles_DeleteProfileFinal"),
            MessageBoxButton.YesNo,
            MessageBoxImage.Stop,
            this);

        if (secondConfirmResult != MessageBoxResult.Yes)
        {
            SetStatus(L("Shared.Operation_Cancelled"), false);
            return false;
        }

        return true;
    }

    private async Task<(int successCount, int failCount)> DeleteSelectedProfilesAsync(List<UserProfile> profilesToDelete)
    {
        var successCount = 0;
        var failCount = 0;

        foreach (var profile in profilesToDelete)
        {
            if (await DeleteSingleProfileCoreAsync(profile))
            {
                successCount++;
            }
            else
            {
                failCount++;
            }
        }

        return (successCount, failCount);
    }

    private async Task<bool> DeleteSingleProfileCoreAsync(UserProfile profile)
    {
        try
        {
            SetStatus(L("Profiles.Profiles_DeletingProfile", profile.Username), true);
            LogInfo($"Deletion started: {profile.Username}");

            var result = await Task.Run(() => _coreApi?.DeleteProfile(profile.Username));

            if (result?.Success == true)
            {
                LogSuccess($"Deletion completed: {profile.Username}");
                return true;
            }

            var reason = result?.ErrorMessage ?? L("Shared.Status_Unknown");
            LogError($"Deletion failed: {profile.Username} — {reason}");
            System.Diagnostics.Debug.WriteLine($"Failed to delete {profile.Username}: {result?.ErrorMessage}");
            return false;
        }
        catch (Exception ex)
        {
            LogError($"Deletion exception: {profile.Username} — {ex.Message}");
            System.Diagnostics.Debug.WriteLine($"Error deleting {profile.Username}: {ex.Message}");
            return false;
        }
    }

    private void ShowBatchDeletionResult(int successCount, int failCount)
    {
        if (failCount == 0)
        {
            ShowSuccess(L("Profiles.Profiles_DeleteComplete", successCount));
            SetStatus(L("Profiles.Profiles_DeleteComplete", successCount), false);
            LogSuccess($"Batch deletion complete: {successCount} profile(s) deleted");
            return;
        }

        if (successCount > 0)
        {
            ShowWarning(L("Profiles.Profiles_DeletePartial", successCount, failCount));
            SetStatus(L("Profiles.Profiles_DeletePartial", successCount, failCount), false, true);
            LogWarning($"Batch deletion partial: {successCount} succeeded, {failCount} failed");
            return;
        }

        ShowError(L("Profiles.Profiles_DeleteFailed", failCount, ""));
        SetStatus(L("Profiles.Profiles_DeleteFailed", failCount, ""), false, true);
        LogError($"Batch deletion failed: {failCount} profile(s) failed");
    }

    private async Task DeleteSingleProfileAsync(string username)
    {
        try
        {
            SetStatus(L("Profiles.Profiles_DeletingProfile", username), true);
            LogInfo($"Deletion started: {username}");

            var result = await DeleteProfileAsync(username);
            HandleDeleteProfileResult(username, result);
        }
        catch (Exception ex)
        {
            HandleDeleteProfileException(username, ex);
        }
    }

    private Task<OperationResult?> DeleteProfileAsync(string username)
    {
        return Task.Run(() => _coreApi?.DeleteProfile(username));
    }

    private void HandleDeleteProfileResult(string username, OperationResult? result)
    {
        if (result?.Success == true)
        {
            ShowSuccess(L("Profiles.Profiles_DeleteSuccess", username));
            SetStatus(L("Profiles.Profiles_DeleteSuccess", username), false);
            LogSuccess($"Deletion completed: {username}");
            return;
        }

        var errorMsg = result?.ErrorMessage ?? L("Shared.Status_Unknown");
        ShowError(L(StringConstants.ProfilesDeleteFailed, username, errorMsg));
        SetStatus(L(StringConstants.ProfilesDeleteFailed, username, errorMsg), false, true);
        LogError($"Deletion failed: {username} — {errorMsg}");
    }

    private void HandleDeleteProfileException(string username, Exception ex)
    {
        ShowError(L(StringConstants.ProfilesDeleteFailed, username, ex.Message));
        SetStatus(L(StringConstants.ProfilesDeleteFailed, username, ex.Message), false, true);
        LogError($"Deletion exception: {username} — {ex.Message}");
    }

    #endregion
}

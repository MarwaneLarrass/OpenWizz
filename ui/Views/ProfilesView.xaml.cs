// ============================================================================
// ProfilesView.xaml.cs
// User Profiles List and Management View Code-Behind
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
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using OpenWizz.UI.Models;
using OpenWizz.UI.Resources;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.Views
{
    /// <summary>
    /// User Profiles List and Management View
    /// </summary>
    public partial class ProfilesView : UserControl
    {
        private readonly LocalizationManager _loc = LocalizationManager.Instance;
        private ICoreApiService? _coreApi;
        private QueueManager? _queueManager;
        
        private List<UserProfile> _allProfiles = [];
        private List<UserProfile> _filteredProfiles = [];
        private CancellationTokenSource? _sizeCts;
        private bool _isLoaded;

        /// <summary>
        /// Event raised when user requests to configure import
        /// </summary>
        public event EventHandler? ConfigureImportRequested;

        /// <summary>
        /// Event raised when profiles are added to export queue
        /// </summary>
        public event EventHandler<List<UserProfile>>? ProfilesAddedToQueue;

        private string L(string key) => _loc[key];
        private string L(string key, params object[] args)
        {
            var format = _loc[key];
            try { return string.Format(format, args); } catch { return format; }
        }

        public ProfilesView()
        {
            InitializeComponent();
            Loaded += ProfilesView_Loaded;
        }

        /// <summary>
        /// Initialize the view with services
        /// </summary>
        public void Initialize(ICoreApiService coreApi, QueueManager queueManager)
        {
            _coreApi = coreApi;
            _queueManager = queueManager;
            DataContext = new ProfilesViewModel(coreApi, queueManager);
        }

        private async void ProfilesView_Loaded(object sender, RoutedEventArgs e)
        {
            if (_isLoaded) return;
            _isLoaded = true;

            // If not initialized via Initialize() method, create services
            if (_coreApi == null)
            {
                try
                {
                    System.Diagnostics.Debug.WriteLine("[ProfilesView] Creating CoreApiService...");
                    _coreApi = new CoreApiService();
                    _queueManager = new QueueManager(_coreApi);
                    DataContext = new ProfilesViewModel(_coreApi, _queueManager);
                    
                    // Initialize CoreApi
                    await Task.Run(() => _coreApi.Initialize());
                    System.Diagnostics.Debug.WriteLine("[ProfilesView] CoreApiService initialized");
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"[ProfilesView] CoreAPI init failed: {ex.Message}");
                    return;
                }
            }

            // Load profiles on first view
            await RefreshProfilesAsync();
        }

        /// <summary>
        /// Refresh profiles list
        /// </summary>
        public async Task RefreshProfilesAsync()
        {
            try
            {
                System.Diagnostics.Debug.WriteLine("[ProfilesView] RefreshProfilesAsync started");
                
                _sizeCts?.Cancel();
                _sizeCts = new CancellationTokenSource();

                if (_coreApi == null)
                {
                    System.Diagnostics.Debug.WriteLine("[ProfilesView] CoreApi is null, cannot refresh");
                    return;
                }

                // Ensure CoreApi is initialized (idempotent operation)
                await Task.Run(() => _coreApi.Initialize());
                
                System.Diagnostics.Debug.WriteLine("[ProfilesView] Getting profiles...");
                _allProfiles = await Task.Run(() => _coreApi.GetProfiles());
                System.Diagnostics.Debug.WriteLine($"[ProfilesView] Got {_allProfiles.Count} profiles");

                // Apply filter and update UI on UI thread
                await Dispatcher.InvokeAsync(() =>
                {
                    ApplyFilter();
                    UpdateStats();
                });
                
                System.Diagnostics.Debug.WriteLine($"[ProfilesView] Profiles displayed: {_filteredProfiles.Count}");

                // Calculate sizes in background with throttled UI updates
                DateTime lastRefresh = DateTime.MinValue;
                var progress = new Progress<UserProfile>(p =>
                {
                    // Throttle refresh to every 250ms to avoid UI flooding
                    var now = DateTime.UtcNow;
                    if ((now - lastRefresh).TotalMilliseconds >= 250)
                    {
                        lastRefresh = now;
                        Dispatcher.BeginInvoke(() => ProfilesDataGrid?.Items.Refresh(), 
                            System.Windows.Threading.DispatcherPriority.DataBind);
                    }
                });

                await _coreApi.CalculateProfileSizesAsync(_allProfiles, progress, _sizeCts.Token);
                
                // Final refresh to ensure all data is displayed
                await Dispatcher.InvokeAsync(() =>
                {
                    ProfilesDataGrid?.Items.Refresh();
                    UpdateStats();
                });
                
                System.Diagnostics.Debug.WriteLine("[ProfilesView] RefreshProfilesAsync completed");
            }
            catch (OperationCanceledException)
            {
                System.Diagnostics.Debug.WriteLine("[ProfilesView] Profile refresh cancelled");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[ProfilesView] RefreshProfilesAsync error: {ex.Message}");
                System.Diagnostics.Debug.WriteLine($"[ProfilesView] Stack trace: {ex.StackTrace}");
            }
        }

        private void ApplyFilter()
        {
            var searchText = SearchBox?.Text?.Trim().ToLowerInvariant() ?? "";
            var filterIndex = FilterCombo?.SelectedIndex ?? 0;

            _filteredProfiles = _allProfiles.Where(p =>
            {
                // Search filter
                if (!string.IsNullOrEmpty(searchText))
                {
                    if (!p.Username.Contains(searchText, StringComparison.OrdinalIgnoreCase) &&
                        !p.Path.Contains(searchText, StringComparison.OrdinalIgnoreCase))
                        return false;
                }

                // Status filter
                return filterIndex switch
                {
                    1 => p.IsLoaded, // Active
                    2 => !p.IsLoaded, // Inactive
                    3 => p.IsDomain, // Domain
                    4 => !p.IsDomain, // Local
                    5 => !p.CanExport, // Disabled
                    _ => true // All
                };
            }).ToList();

            if (ProfilesDataGrid != null)
            {
                ProfilesDataGrid.ItemsSource = _filteredProfiles;
            }
        }

        private void UpdateStats()
        {
            if (DataContext is not ProfilesViewModel vm) return;

            vm.TotalProfiles = _allProfiles.Count;
            vm.ActiveProfiles = _allProfiles.Count(p => p.IsLoaded);
            vm.DomainProfiles = _allProfiles.Count(p => p.IsDomain);

            var totalSize = _allProfiles.Sum(p => p.ProfileSize);
            var sizeGb = totalSize / (1024.0 * 1024.0 * 1024.0);
            vm.TotalSize = sizeGb >= 1 ? $"{sizeGb:F1} GB" : $"{totalSize / (1024.0 * 1024.0):F0} MB";
        }

        private void SearchBox_TextChanged(object sender, TextChangedEventArgs e)
        {
            ApplyFilter();
        }

        private void FilterCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (_isLoaded) ApplyFilter();
        }

        private void ProfilesDataGrid_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (DataContext is ProfilesViewModel vm && ProfilesDataGrid is not null)
            {
                vm.UpdateSelection(ProfilesDataGrid.SelectedItems);
            }
        }

        private async void DeleteProfileButton_Click(object sender, RoutedEventArgs e)
        {
            var selected = ProfilesDataGrid?.SelectedItems.Cast<UserProfile>().ToList() ?? [];
            if (selected.Count == 0) return;

            var message = selected.Count == 1
                ? L("Profiles.Profiles_DeleteConfirmSingle", selected[0].Username)
                : L("Profiles.Profiles_DeleteConfirmMultiple", selected.Count);

            if (ThemedMessageBoxWindow.Show(message, L("Profiles.Profiles_DeleteTitle"), MessageBoxButton.YesNo, MessageBoxImage.Warning) != MessageBoxResult.Yes)
                return;

            var progressDialog = new ProgressDialog
            {
                Owner = Window.GetWindow(this),
                Title = L("Profiles.Profiles_Deleting"),
                Subtitle = selected.Count == 1 ? selected[0].Username : $"{selected.Count} profiles",
                Message = L("Shared.Common_PleaseWait"),
                IsIndeterminate = false
            };

            progressDialog.Show();

            int successCount = 0;
            int failCount = 0;
            var errors = new List<string>();

            await Task.Run(() =>
            {
                int current = 0;
                foreach (var profile in selected)
                {
                    if (_coreApi == null) continue;

                    Dispatcher.Invoke(() =>
                    {
                        progressDialog.Message = L("Profiles.Profiles_DeletingProfile", profile.Username);
                        progressDialog.UpdateProgress(current * 100 / selected.Count);
                    });

                    var result = _coreApi.DeleteProfile(profile.Username);
                    if (result.Success)
                    {
                        successCount++;
                    }
                    else
                    {
                        failCount++;
                        errors.Add(L("Profiles.Profiles_DeleteFailed", profile.Username, result.ErrorMessage));
                    }
                    current++;
                }
            });

            progressDialog.UpdateProgress(100);
            progressDialog.Close();

            if (failCount > 0)
            {
                ThemedMessageBoxWindow.Show(
                    string.Join("\n", errors),
                    L("Profiles.Profiles_Common_Error"),
                    MessageBoxButton.OK,
                    MessageBoxImage.Error);
            }
            else
            {
                ThemedMessageBoxWindow.Show(
                    L("Profiles.Profiles_DeleteComplete", successCount),
                    L("Profiles.Profiles_DeleteTitle"),
                    MessageBoxButton.OK,
                    MessageBoxImage.Information);
            }

            await RefreshProfilesAsync();
        }

        private void AddToExportQueueButton_Click(object sender, RoutedEventArgs e)
        {
            var selected = ProfilesDataGrid?.SelectedItems.Cast<UserProfile>().ToList() ?? [];
            if (selected.Count == 0) return;

            ProfilesAddedToQueue?.Invoke(this, selected);
        }

        private void ConfigureImportButton_Click(object sender, RoutedEventArgs e)
        {
            ConfigureImportRequested?.Invoke(this, EventArgs.Empty);
        }
    }
}

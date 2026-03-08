// ============================================================================
// MainViewModel.cs - ViewModel implementation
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
using OpenWizz.UI.Models;
using OpenWizz.UI.Services;
using System;
using System.Collections.ObjectModel;
using System.Linq;
using System.Threading.Tasks;

namespace OpenWizz.UI.ViewModels
{
    public partial class MainViewModel(ICoreApiService coreApi) : ObservableObject
    {
        private readonly ICoreApiService _coreApi = coreApi;

        [ObservableProperty]
        private string _title = "OpenWizz";

        [ObservableProperty]
        private string _statusText = "Ready";

        [ObservableProperty]
        private bool _isBusy;

        [ObservableProperty]
        private ObservableCollection<UserProfile> _profiles = [];

        [ObservableProperty]
        private UserProfile? _selectedProfile;

        [ObservableProperty]
        private string _searchText = string.Empty;

        [ObservableProperty]
        private int _totalProfiles;

        [ObservableProperty]
        private int _activeProfiles;

        [ObservableProperty]
        private int _domainProfiles;

        [ObservableProperty]
        private string _totalSize = "0 MB";

        [RelayCommand]
        private async Task RefreshAsync()
        {
            try
            {
                IsBusy = true;
                StatusText = "Scanning profiles...";

                var profiles = await Task.Run(() => _coreApi.GetProfiles());

                Profiles = new ObservableCollection<UserProfile>(profiles);

                UpdateStats();
                StatusText = "Ready";
            }
            catch (Exception ex)
            {
                StatusText = $"Error: {ex.Message}";
            }
            finally
            {
                IsBusy = false;
            }
        }

        private void UpdateStats()
        {
            TotalProfiles = Profiles.Count;
            int active = 0, domain = 0;
            long totalBytes = 0;
            foreach (var p in Profiles)
            {
                if (p.Status == ProfileStatus.Active || p.Status == ProfileStatus.DomainCached) active++;
                if (p.IsDomain) domain++;
                totalBytes += p.ProfileSize;
            }
            ActiveProfiles = active;
            DomainProfiles = domain;

            var totalGB = totalBytes / (1024.0 * 1024.0 * 1024.0);
            TotalSize = totalGB >= 1 ? $"{totalGB:F1} GB" : $"{totalBytes / (1024.0 * 1024.0):F0} MB";
        }

        partial void OnSearchTextChanged(string value)
        {
            // Trigger filtering logic
        }
    }
}

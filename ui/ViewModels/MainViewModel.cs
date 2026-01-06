using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using OpenWizz.UI.Services;
using System;
using System.Collections.ObjectModel;
using System.Linq;
using System.Threading.Tasks;

namespace OpenWizz.UI.ViewModels
{
    public partial class MainViewModel : ObservableObject
    {
        private readonly ICoreApiService _coreApi;

        [ObservableProperty]
        private string _title = "OpenWizz";

        [ObservableProperty]
        private string _statusText = "Ready";

        [ObservableProperty]
        private bool _isBusy;

        [ObservableProperty]
        private ObservableCollection<UserProfile> _profiles = new();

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

        public MainViewModel(ICoreApiService coreApi)
        {
            _coreApi = coreApi;
        }

        [RelayCommand]
        private async Task RefreshAsync()
        {
            try
            {
                IsBusy = true;
                StatusText = "Scanning profiles...";

                var profiles = await Task.Run(() => _coreApi.GetProfiles());

                Profiles.Clear();
                foreach (var profile in profiles)
                {
                    Profiles.Add(profile);
                }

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
            ActiveProfiles = Profiles.Count(p => 
                p.Status == ProfileStatus.Active || p.Status == ProfileStatus.DomainCached);
            DomainProfiles = Profiles.Count(p => p.IsDomain);

            var totalBytes = Profiles.Sum(p => p.ProfileSize);
            var totalGB = totalBytes / (1024.0 * 1024.0 * 1024.0);
            TotalSize = totalGB >= 1 ? $"{totalGB:F1} GB" : $"{totalBytes / (1024.0 * 1024.0):F0} MB";
        }

        partial void OnSearchTextChanged(string value)
        {
            // Trigger filtering logic
        }
    }
}

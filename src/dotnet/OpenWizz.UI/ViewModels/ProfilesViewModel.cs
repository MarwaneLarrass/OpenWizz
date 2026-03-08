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

using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using System.Collections.ObjectModel;
using System.Linq;
using System.Threading.Tasks;
using System.Windows;

namespace OpenWizz.UI.ViewModels;

public partial class ProfilesViewModel : ObservableObject
{
    private readonly ICoreApiService _coreApi;
    private readonly QueueManager _queueManager;

    // Liste complète (cache)
    private List<UserProfile> _allProfiles = [];

    public ProfilesViewModel(ICoreApiService coreApi, QueueManager queueManager)
    {
        _coreApi = coreApi;
        _queueManager = queueManager;
        SelectedProfiles = [];
    }

        // --- Propriétés Bindables ---

    [ObservableProperty]
    private ObservableCollection<UserProfile> _filteredProfiles = [];

    [ObservableProperty]
    private ObservableCollection<UserProfile> _selectedProfiles;

    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(SelectedProfileStatusText))]
    [NotifyCanExecuteChangedFor(nameof(DeleteProfileCommand))]
    [NotifyCanExecuteChangedFor(nameof(AddToExportQueueCommand))]
    private UserProfile? _selectedProfile; // Pour la sélection simple ou le dernier sélectionné

        // --- Propriétés de Stats ---
    [ObservableProperty] private int _totalProfiles;
    [ObservableProperty] private int _activeProfiles;
    [ObservableProperty] private int _domainProfiles;
    [ObservableProperty] private string _totalSize = "0 GB";

        // --- Filtres ---
    [ObservableProperty]
    private string _searchText = "";

    [ObservableProperty]
    private int _filterIndex = 0;

        // Trigger automatique quand SearchText ou FilterIndex changent
    partial void OnSearchTextChanged(string value) => ApplyFilter();
    partial void OnFilterIndexChanged(int value) => ApplyFilter();

        // UI Helpers
    public string SelectedProfileStatusText => SelectedProfiles?.Count > 0
        ? $"{SelectedProfiles.Count} profil(s) sélectionné(s)"
        : "Aucune sélection";

        // --- Commandes ---

    [RelayCommand]
    private async Task RefreshAsync()
    {
        try
        {
            var profiles = await Task.Run(_coreApi.GetProfiles);
            _allProfiles = profiles;

            ApplyFilter();
            UpdateStats();
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"[ProfilesVM] Refresh error: {ex.Message}");
        }
    }

    [RelayCommand(CanExecute = nameof(CanModifyProfiles))]
    private async Task DeleteProfileAsync()
    {
        if (SelectedProfiles == null || !SelectedProfiles.Any())
        {
            return;
        }

        // Logique de suppression ici via _coreApi
        // await _coreApi.DeleteProfilesAsync(SelectedProfiles);

        await RefreshAsync(); // Recharger après suppression
    }

    [RelayCommand(CanExecute = nameof(CanModifyProfiles))]
    private void AddToExportQueue()
    {
        if (SelectedProfiles == null)
        {
            return;
        }

        foreach (var profile in SelectedProfiles)
        {
            try
            {
                _queueManager.AddExportOperation(profile.Username, null, profile.ProfileSize);
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[ProfilesVM] Queue add failed: {ex.Message}");
            }
        }
    }

    [RelayCommand]
    private void ConfigureImport()
    {
        System.Diagnostics.Debug.WriteLine($"[ProfilesVM] Queue items: {_queueManager.Queue.Count}");
    }

    private bool CanModifyProfiles() => SelectedProfiles != null && SelectedProfiles.Count > 0;

        // --- Méthodes Métier ---

    /// <summary>
    /// Recompute dashboard statistics from the cached profile list in a single pass
    /// </summary>
    private void UpdateStats()
    {
        TotalProfiles = _allProfiles.Count;
        int active = 0, domain = 0;
        long totalBytes = 0;
        foreach (var p in _allProfiles)
        {
            if (p.IsActive) active++;
            if (p.IsDomain) domain++;
            totalBytes += p.ProfileSize;
        }
        ActiveProfiles = active;
        DomainProfiles = domain;

        var sizeGb = totalBytes / (1024.0 * 1024.0 * 1024.0);
        TotalSize = sizeGb >= 1
            ? $"{sizeGb:F1} GB"
            : $"{totalBytes / (1024.0 * 1024.0):F0} MB";
    }

    private void ApplyFilter()
    {
        IEnumerable<UserProfile> query = _allProfiles;

        // Filtre Texte
        if (!string.IsNullOrWhiteSpace(SearchText))
        {
            query = query.Where(p => p.Username.Contains(SearchText, StringComparison.OrdinalIgnoreCase));
        }

        // Filtre Combo (Index basé sur l'ordre dans le XAML)
        // 0: All, 1: Active, 2: Inactive, 3: Domain, 4: Local, 5: Disabled
        query = FilterIndex switch
        {
            1 => query.Where(p => p.IsActive), // Assumant une propriété IsActive
            2 => query.Where(p => !p.IsActive),
            3 => query.Where(p => p.IsDomain),
            _ => query
        };

        FilteredProfiles = new ObservableCollection<UserProfile>(query);
    }

    public void UpdateSelection(System.Collections.IList items)
    {
        if (SelectedProfiles == null)
        {
            return;
        }

        SelectedProfiles.Clear();
        if (items == null)
        {
            return;
        }

        foreach (var item in items)
        {
            if (item is UserProfile p)
            {
                SelectedProfiles.Add(p);
            }
        }

        // Forcer la mise à jour des boutons
        DeleteProfileCommand.NotifyCanExecuteChanged();
        AddToExportQueueCommand.NotifyCanExecuteChanged();
        OnPropertyChanged(nameof(SelectedProfileStatusText));
    }
}

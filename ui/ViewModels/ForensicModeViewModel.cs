// ============================================================================
// ForensicModeViewModel.cs
// ViewModel for Dead Disk Recovery feature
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
// but WITHOUT ANY WARRANTY, without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using OpenWizz.UI.Services;
using System;
using System.Collections.ObjectModel;
using System.Threading.Tasks;

namespace OpenWizz.UI.ViewModels
{
    /// <summary>
    /// ViewModel for Dead Disk Recovery feature.
    /// Allows recovery of user profiles from non-bootable Windows disks.
    /// </summary>
    public partial class DeadDiskRecoveryViewModel : ObservableObject
    {
        private readonly IAdvancedCoreApiService _coreApi;
        private readonly ILocalizationService _localization;

        [ObservableProperty]
        private ObservableCollection<DiskInfo> _availableDisks = new();

        [ObservableProperty]
        private DiskInfo? _selectedDisk;

        [ObservableProperty]
        private ObservableCollection<OfflineProfile> _offlineProfiles = new();

        [ObservableProperty]
        private OfflineProfile? _selectedProfile;

        [ObservableProperty]
        private string _destinationPath = string.Empty;

        [ObservableProperty]
        private bool _isScanning;

        [ObservableProperty]
        private bool _isExporting;

        [ObservableProperty]
        private string _statusText = string.Empty;

        [ObservableProperty]
        private int _progress;

        [ObservableProperty]
        private bool _includeRegistry = true;

        [ObservableProperty]
        private bool _includeWiFi = true;

        public bool CanScan => SelectedDisk != null && !IsScanning && !IsExporting;
        public bool CanExport => SelectedProfile != null && !string.IsNullOrEmpty(DestinationPath) && !IsScanning && !IsExporting;

        public DeadDiskRecoveryViewModel(IAdvancedCoreApiService coreApi)
        {
            _coreApi = coreApi;
            _localization = LocalizationService.Instance;
            StatusText = _localization["DeadDisk.SelectDisk"];
        }

        [RelayCommand]
        private async Task RefreshDisksAsync()
        {
            try
            {
                StatusText = _localization["DeadDisk.ScanningDisks"];
                
                var disks = await Task.Run(() => _coreApi.ListAvailableDisks());
                
                AvailableDisks.Clear();
                foreach (var disk in disks)
                {
                    AvailableDisks.Add(disk);
                }
                
                StatusText = _localization.GetString("DeadDisk.FoundDisks", AvailableDisks.Count);
            }
            catch (Exception ex)
            {
                StatusText = $"{_localization["Status.Error"]}: {ex.Message}";
            }
        }

        [RelayCommand(CanExecute = nameof(CanScan))]
        private async Task ScanDiskAsync()
        {
            if (SelectedDisk == null) return;

            try
            {
                IsScanning = true;
                StatusText = _localization.GetString("DeadDisk.ScanningProfiles", SelectedDisk.DriveLetter);
                Progress = 0;

                var profiles = await Task.Run(() => 
                    _coreApi.ScanOfflineProfiles(SelectedDisk.DriveLetter + "\\"));

                OfflineProfiles.Clear();
                foreach (var profile in profiles)
                {
                    OfflineProfiles.Add(profile);
                }

                StatusText = _localization.GetString("DeadDisk.FoundProfiles", OfflineProfiles.Count, SelectedDisk.DriveLetter);
                Progress = 100;
            }
            catch (Exception ex)
            {
                StatusText = $"{_localization["Status.Error"]}: {ex.Message}";
            }
            finally
            {
                IsScanning = false;
            }
        }

        [RelayCommand(CanExecute = nameof(CanExport))]
        private async Task ExportProfileAsync()
        {
            if (SelectedProfile == null || string.IsNullOrEmpty(DestinationPath)) return;

            try
            {
                IsExporting = true;
                StatusText = _localization.GetString("DeadDisk.Exporting", SelectedProfile.Username);
                Progress = 0;

                var result = await Task.Run(() => 
                    _coreApi.ExportOfflineProfile(SelectedProfile, DestinationPath));

                if (result.Success)
                {
                    StatusText = _localization.GetString("DeadDisk.ExportSuccess", SelectedProfile.Username);
                    Progress = 100;
                }
                else
                {
                    StatusText = $"{_localization["DeadDisk.ExportFailed"]}: {result.ErrorMessage}";
                }
            }
            catch (Exception ex)
            {
                StatusText = $"{_localization["Status.Error"]}: {ex.Message}";
            }
            finally
            {
                IsExporting = false;
            }
        }

        [RelayCommand]
        private void BrowseDestination()
        {
            // Generate proper default filename for dead disk recovery
            string defaultFileName = "recovery.wizz";
            if (SelectedProfile != null && !string.IsNullOrEmpty(SelectedProfile.Username))
            {
                defaultFileName = ArchiveSettings.GetExportFileName(SelectedProfile.Username);
            }

            var dialog = new Microsoft.Win32.SaveFileDialog
            {
                Title = _localization["DeadDisk.SelectDestination"],
                FileName = defaultFileName,
                Filter = ArchiveSettings.FileFilter,
                AddExtension = true,
                OverwritePrompt = true
            };

            if (dialog.ShowDialog() == true)
            {
                var folder = System.IO.Path.GetDirectoryName(dialog.FileName);
                if (!string.IsNullOrEmpty(folder))
                {
                    DestinationPath = folder;
                }
            }
        }

        partial void OnSelectedDiskChanged(DiskInfo? value)
        {
            OnPropertyChanged(nameof(CanScan));
            OfflineProfiles.Clear();
            SelectedProfile = null;
        }

        partial void OnSelectedProfileChanged(OfflineProfile? value)
        {
            OnPropertyChanged(nameof(CanExport));
        }

        partial void OnDestinationPathChanged(string value)
        {
            OnPropertyChanged(nameof(CanExport));
        }
    }

    // Backward compatibility alias
    public class ForensicModeViewModel : DeadDiskRecoveryViewModel
    {
        public ForensicModeViewModel(IAdvancedCoreApiService coreApi) : base(coreApi) { }
    }
}

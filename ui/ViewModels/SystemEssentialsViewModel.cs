// ============================================================================
// SystemEssentialsViewModel.cs - ViewModel implementation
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
using OpenWizz.UI.Services;
using System;
using System.Collections.ObjectModel;
using System.Threading.Tasks;

namespace OpenWizz.UI.ViewModels
{
    public partial class SystemEssentialsViewModel : ObservableObject
    {
        private readonly IAdvancedCoreApiService _coreApi;

        // Product Keys
        [ObservableProperty]
        private ObservableCollection<ProductKey> _productKeys = new();

        [ObservableProperty]
        private bool _isExtractingKeys;

        // Drivers
        [ObservableProperty]
        private ObservableCollection<DriverInfo> _installedDrivers = new();

        [ObservableProperty]
        private bool _isExportingDrivers;

        [ObservableProperty]
        private string _driverExportPath = string.Empty;

        // AppX Repair
        [ObservableProperty]
        private ObservableCollection<AppXInfo> _installedApps = new();

        [ObservableProperty]
        private bool _isRepairingApps;

        [ObservableProperty]
        private int _appsRepaired;

        [ObservableProperty]
        private int _appsFailed;

        // Status
        [ObservableProperty]
        private string _statusText = "Ready";

        [ObservableProperty]
        private int _progress;

        public SystemEssentialsViewModel(IAdvancedCoreApiService coreApi)
        {
            _coreApi = coreApi;
        }

        // =====================================================================
        // Product Keys
        // =====================================================================

        [RelayCommand]
        private async Task ExtractProductKeysAsync()
        {
            try
            {
                IsExtractingKeys = true;
                StatusText = "Extracting product keys...";
                Progress = 0;

                var keys = await Task.Run(() => _coreApi.ExtractProductKeys());

                ProductKeys.Clear();
                foreach (var key in keys)
                {
                    ProductKeys.Add(key);
                }

                StatusText = $"Found {ProductKeys.Count} product key(s)";
                Progress = 100;
            }
            catch (Exception ex)
            {
                StatusText = $"Error: {ex.Message}";
            }
            finally
            {
                IsExtractingKeys = false;
            }
        }

        [RelayCommand]
        private void CopyKeyToClipboard(ProductKey key)
        {
            if (key != null && !string.IsNullOrEmpty(key.Key))
            {
                System.Windows.Clipboard.SetText(key.Key);
                StatusText = $"Copied {key.Product} key to clipboard";
            }
        }

        // =====================================================================
        // Drivers
        // =====================================================================

        [RelayCommand]
        private async Task ListDriversAsync()
        {
            try
            {
                StatusText = "Listing installed drivers...";

                var drivers = await Task.Run(() => _coreApi.GetInstalledDrivers());

                InstalledDrivers.Clear();
                foreach (var driver in drivers)
                {
                    if (driver.IsThirdPartyDriver) // Only show 3rd-party drivers
                    {
                        InstalledDrivers.Add(driver);
                    }
                }

                StatusText = $"Found {InstalledDrivers.Count} third-party driver(s)";
            }
            catch (Exception ex)
            {
                StatusText = $"Error: {ex.Message}";
            }
        }

        [RelayCommand]
        private async Task ExportDriversAsync()
        {
            if (string.IsNullOrEmpty(DriverExportPath))
            {
                StatusText = "Please select an export folder first";
                return;
            }

            try
            {
                IsExportingDrivers = true;
                StatusText = "Exporting drivers (this may take a few minutes)...";
                Progress = 0;

                var success = await Task.Run(() => _coreApi.ExportDrivers(DriverExportPath));

                if (success)
                {
                    StatusText = $"Drivers exported to {DriverExportPath}";
                    Progress = 100;
                }
                else
                {
                    StatusText = "Driver export failed";
                }
            }
            catch (Exception ex)
            {
                StatusText = $"Error: {ex.Message}";
            }
            finally
            {
                IsExportingDrivers = false;
            }
        }

        [RelayCommand]
        private void BrowseDriverExportPath()
        {
            // For driver export, use folder selection (not a .wizz archive)
            var dialog = new Microsoft.Win32.SaveFileDialog
            {
                Title = "Select driver export folder",
                FileName = "Drivers",
                Filter = "Folder|*.none",
                CheckFileExists = false
            };

            if (dialog.ShowDialog() == true)
            {
                var folder = System.IO.Path.GetDirectoryName(dialog.FileName);
                if (!string.IsNullOrEmpty(folder))
                {
                    DriverExportPath = folder;
                }
            }
        }

        // =====================================================================
        // AppX Repair
        // =====================================================================

        [RelayCommand]
        private async Task ListAppsAsync()
        {
            try
            {
                StatusText = "Listing installed apps...";

                var apps = await Task.Run(() => _coreApi.GetInstalledApps());

                InstalledApps.Clear();
                foreach (var app in apps)
                {
                    if (!app.IsFramework) // Only show non-framework apps
                    {
                        InstalledApps.Add(app);
                    }
                }

                StatusText = $"Found {InstalledApps.Count} app(s)";
            }
            catch (Exception ex)
            {
                StatusText = $"Error: {ex.Message}";
            }
        }

        [RelayCommand]
        private async Task RepairAllAppsAsync()
        {
            try
            {
                IsRepairingApps = true;
                StatusText = "Repairing Windows Store apps...";
                Progress = 0;
                AppsRepaired = 0;
                AppsFailed = 0;

                var success = await Task.Run(() => _coreApi.RepairAppXApps());

                if (success)
                {
                    StatusText = "App repair complete! Please restart your computer.";
                    Progress = 100;
                }
                else
                {
                    StatusText = "Some apps could not be repaired";
                }
            }
            catch (Exception ex)
            {
                StatusText = $"Error: {ex.Message}";
            }
            finally
            {
                IsRepairingApps = false;
            }
        }
    }
}

// ============================================================================
// SmartFilterViewModel.cs - ViewModel implementation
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
using System.Linq;
using System.Threading.Tasks;

namespace OpenWizz.UI.ViewModels
{
    public partial class SmartFilterViewModel : ObservableObject
    {
        private readonly IAdvancedCoreApiService _coreApi;

        [ObservableProperty]
        private ObservableCollection<FolderNodeViewModel> _rootFolders = new();

        [ObservableProperty]
        private string _selectedProfile = string.Empty;

        [ObservableProperty]
        private string _profilePath = string.Empty;

        [ObservableProperty]
        private bool _isScanning;

        [ObservableProperty]
        private string _statusText = "Select a profile to scan";

        [ObservableProperty]
        private long _totalSizeBytes;

        [ObservableProperty]
        private long _selectedSizeBytes;

        [ObservableProperty]
        private int _fileCount;

        [ObservableProperty]
        private int _selectedFileCount;

        [ObservableProperty]
        private string _selectedFilterProfile = "Standard";

        [ObservableProperty]
        private ObservableCollection<string> _filterProfiles = new()
        {
            "Minimal",
            "Standard", 
            "Complete",
            "No Cache"
        };

        [ObservableProperty]
        private bool _excludeDownloads = true;

        [ObservableProperty]
        private bool _excludeVideos = true;

        [ObservableProperty]
        private bool _excludeLargeFiles;

        [ObservableProperty]
        private int _maxFileSizeMB = 500;

        public string FormattedTotalSize => FormatSize(TotalSizeBytes);
        public string FormattedSelectedSize => FormatSize(SelectedSizeBytes);
        public string SavingsPercent => TotalSizeBytes > 0 
            ? $"{100 - (SelectedSizeBytes * 100 / TotalSizeBytes)}% reduction"
            : "0%";

        public SmartFilterViewModel(IAdvancedCoreApiService coreApi)
        {
            _coreApi = coreApi;
        }

        [RelayCommand]
        private async Task ScanProfileAsync()
        {
            if (string.IsNullOrEmpty(ProfilePath))
            {
                StatusText = "Please select a profile path";
                return;
            }

            try
            {
                IsScanning = true;
                StatusText = "Scanning profile...";

                var root = await Task.Run(() => _coreApi.ScanProfileForFilter(ProfilePath));

                RootFolders.Clear();
                RootFolders.Add(ConvertToViewModel(root));

                RecalculateSize();
                StatusText = "Scan complete";
            }
            catch (Exception ex)
            {
                StatusText = $"Error: {ex.Message}";
            }
            finally
            {
                IsScanning = false;
            }
        }

        [RelayCommand]
        private void ApplyFilter()
        {
            foreach (var root in RootFolders)
            {
                ApplyFilterRecursive(root);
            }
            RecalculateSize();
        }

        [RelayCommand]
        private void SelectAll()
        {
            foreach (var root in RootFolders)
            {
                SetSelectedRecursive(root, true);
            }
            RecalculateSize();
        }

        [RelayCommand]
        private void DeselectAll()
        {
            foreach (var root in RootFolders)
            {
                SetSelectedRecursive(root, false);
            }
            RecalculateSize();
        }

        [RelayCommand]
        private void ExcludeDownloadsFolder()
        {
            foreach (var root in RootFolders)
            {
                var downloads = FindByName(root, "Downloads");
                if (downloads != null)
                {
                    downloads.IsSelected = false;
                }
            }
            RecalculateSize();
        }

        [RelayCommand]
        private void ExcludeVideosFolder()
        {
            foreach (var root in RootFolders)
            {
                var videos = FindByName(root, "Videos");
                if (videos != null)
                {
                    videos.IsSelected = false;
                }
            }
            RecalculateSize();
        }

        private void ApplyFilterRecursive(FolderNodeViewModel folder)
        {
            // Apply based on selected filter profile
            var excludePatterns = GetExcludePatterns(SelectedFilterProfile);

            foreach (var pattern in excludePatterns)
            {
                if (folder.Name.Contains(pattern, StringComparison.OrdinalIgnoreCase) ||
                    folder.RelativePath.Contains(pattern, StringComparison.OrdinalIgnoreCase))
                {
                    folder.IsSelected = false;
                }
            }

            // Apply max file size
            if (ExcludeLargeFiles && MaxFileSizeMB > 0)
            {
                var maxBytes = (long)MaxFileSizeMB * 1024 * 1024;
                if (folder.SizeBytes > maxBytes && folder.FileCount < 10)
                {
                    folder.IsSelected = false;
                }
            }

            foreach (var child in folder.Children)
            {
                ApplyFilterRecursive(child);
            }
        }

        private string[] GetExcludePatterns(string profile)
        {
            return profile switch
            {
                "Minimal" => new[] { "Downloads", "Videos", "Music", "Pictures", "Cache", "Temp" },
                "Standard" => new[] { "Videos", "Cache", "Temp", "Steam", "Epic Games" },
                "Complete" => new[] { "Cache", "Temp", "Steam\\steamapps", "Epic Games" },
                "No Cache" => new[] { "Cache", "Temp", "INetCache", "WebCache" },
                _ => Array.Empty<string>()
            };
        }

        private void SetSelectedRecursive(FolderNodeViewModel folder, bool selected)
        {
            if (!folder.IsJunction)
            {
                folder.IsSelected = selected;
            }

            foreach (var child in folder.Children)
            {
                SetSelectedRecursive(child, selected);
            }
        }

        private FolderNodeViewModel? FindByName(FolderNodeViewModel root, string name)
        {
            if (root.Name.Equals(name, StringComparison.OrdinalIgnoreCase))
                return root;

            foreach (var child in root.Children)
            {
                var found = FindByName(child, name);
                if (found != null) return found;
            }

            return null;
        }

        private void RecalculateSize()
        {
            TotalSizeBytes = 0;
            SelectedSizeBytes = 0;
            FileCount = 0;
            SelectedFileCount = 0;

            foreach (var root in RootFolders)
            {
                CalculateSizeRecursive(root);
            }

            OnPropertyChanged(nameof(FormattedTotalSize));
            OnPropertyChanged(nameof(FormattedSelectedSize));
            OnPropertyChanged(nameof(SavingsPercent));
        }

        private void CalculateSizeRecursive(FolderNodeViewModel folder)
        {
            TotalSizeBytes += folder.SizeBytes;
            FileCount += folder.FileCount;

            if (folder.IsSelected && !folder.IsJunction)
            {
                SelectedSizeBytes += folder.SizeBytes;
                SelectedFileCount += folder.FileCount;
            }

            foreach (var child in folder.Children)
            {
                CalculateSizeRecursive(child);
            }
        }

        private FolderNodeViewModel ConvertToViewModel(FolderNode node)
        {
            var vm = new FolderNodeViewModel
            {
                Name = node.Name,
                FullPath = node.FullPath,
                RelativePath = node.RelativePath,
                SizeBytes = node.SizeBytes,
                FileCount = node.FileCount,
                IsSelected = node.IsSelected,
                IsExpanded = node.IsExpanded,
                IsAccessible = node.IsAccessible,
                IsJunction = node.IsJunction
            };

            vm.PropertyChanged += (s, e) =>
            {
                if (e.PropertyName == nameof(FolderNodeViewModel.IsSelected))
                {
                    RecalculateSize();
                }
            };

            foreach (var child in node.Children)
            {
                vm.Children.Add(ConvertToViewModel(child));
            }

            return vm;
        }

        private static string FormatSize(long bytes)
        {
            if (bytes < 1024) return $"{bytes} B";
            if (bytes < 1024 * 1024) return $"{bytes / 1024} KB";
            if (bytes < 1024 * 1024 * 1024) return $"{bytes / 1024 / 1024} MB";
            return $"{bytes / 1024.0 / 1024.0 / 1024.0:F1} GB";
        }
    }

    public partial class FolderNodeViewModel : ObservableObject
    {
        [ObservableProperty]
        private string _name = string.Empty;

        [ObservableProperty]
        private string _fullPath = string.Empty;

        [ObservableProperty]
        private string _relativePath = string.Empty;

        [ObservableProperty]
        private long _sizeBytes;

        [ObservableProperty]
        private int _fileCount;

        [ObservableProperty]
        private bool _isSelected = true;

        [ObservableProperty]
        private bool _isExpanded;

        [ObservableProperty]
        private bool _isAccessible = true;

        [ObservableProperty]
        private bool _isJunction;

        [ObservableProperty]
        private ObservableCollection<FolderNodeViewModel> _children = new();

        public string FormattedSize
        {
            get
            {
                if (SizeBytes < 1024) return $"{SizeBytes} B";
                if (SizeBytes < 1024 * 1024) return $"{SizeBytes / 1024} KB";
                if (SizeBytes < 1024 * 1024 * 1024) return $"{SizeBytes / 1024 / 1024} MB";
                return $"{SizeBytes / 1024.0 / 1024.0 / 1024.0:F1} GB";
            }
        }

        partial void OnIsSelectedChanged(bool value)
        {
            // Cascade to children
            foreach (var child in Children)
            {
                if (!child.IsJunction)
                {
                    child.IsSelected = value;
                }
            }
        }
    }
}

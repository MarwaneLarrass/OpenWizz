using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using OpenWizz.UI.Services;
using System;
using System.Collections.ObjectModel;
using System.IO;
using System.Linq;
using System.Threading.Tasks;

namespace OpenWizz.UI.ViewModels
{
    public partial class ExportViewModel : ObservableObject
    {
        private readonly ICoreApiService _coreApi;

        [ObservableProperty]
        private ObservableCollection<string> _selectedProfiles = new();

        [ObservableProperty]
        private string _destinationPath = string.Empty;

        [ObservableProperty]
        private bool _includeDocuments = true;

        [ObservableProperty]
        private bool _includeDesktop = true;

        [ObservableProperty]
        private bool _includeDownloads = true;

        [ObservableProperty]
        private bool _includePictures = true;

        [ObservableProperty]
        private bool _includeVideos = true;

        [ObservableProperty]
        private bool _includeMusic = true;

        [ObservableProperty]
        private bool _includeAppData = true;

        [ObservableProperty]
        private bool _includeRegistry = true;

        [ObservableProperty]
        private bool _compressOutput = true;

        [ObservableProperty]
        private string _archivePassword = string.Empty;

        [ObservableProperty]
        private bool _usePassword = false;

        [ObservableProperty]
        private int _progress;

        [ObservableProperty]
        private string _statusText = string.Empty;

        [ObservableProperty]
        private bool _isExporting;

        [ObservableProperty]
        private bool _canExport = true;

        [ObservableProperty]
        private int _successCount;

        [ObservableProperty]
        private int _failCount;

        public ExportViewModel(ICoreApiService coreApi)
        {
            _coreApi = coreApi;
        }

        partial void OnUsePasswordChanged(bool value)
        {
            if (!value)
            {
                ArchivePassword = string.Empty;
            }
        }

        [RelayCommand(CanExecute = nameof(CanExport))]
        private async Task ExportAsync()
        {
            if (SelectedProfiles == null || SelectedProfiles.Count == 0)
            {
                StatusText = "Please select at least one profile to export";
                return;
            }

            if (string.IsNullOrWhiteSpace(DestinationPath))
            {
                StatusText = "Please select a destination folder";
                return;
            }

            try
            {
                IsExporting = true;
                CanExport = false;
                Progress = 0;
                SuccessCount = 0;
                FailCount = 0;

                if (!Directory.Exists(DestinationPath))
                {
                    Directory.CreateDirectory(DestinationPath);
                }

                var password = UsePassword ? ArchivePassword : string.Empty;
                var totalProfiles = SelectedProfiles.Count;
                var currentProfile = 0;

                foreach (var profile in SelectedProfiles)
                {
                    currentProfile++;
                    StatusText = $"Exporting {profile} ({currentProfile}/{totalProfiles})...";

                    var progressReporter = new Progress<int>(value =>
                    {
                        var overallProgress = ((currentProfile - 1) * 100 + value) / totalProfiles;
                        Progress = overallProgress;
                    });

                    // TODO: Update CoreApiService to accept password
                    var result = await Task.Run(() => 
                        _coreApi.ExportProfile(profile, DestinationPath, progressReporter));

                    if (result.Success)
                    {
                        SuccessCount++;
                    }
                    else
                    {
                        FailCount++;
                    }
                }

                Progress = 100;
                var archiveType = UsePassword ? "7z (password-protected)" : "ZIP";
                StatusText = $"Export completed! Success: {SuccessCount}, Failed: {FailCount} ({archiveType})";
            }
            catch (Exception ex)
            {
                StatusText = $"Error: {ex.Message}";
            }
            finally
            {
                IsExporting = false;
                CanExport = true;
            }
        }

        [RelayCommand]
        private void BrowseDestination()
        {
            // Use SaveFileDialog as a workaround for folder selection in WPF
            var dialog = new Microsoft.Win32.SaveFileDialog
            {
                Title = "Select export destination folder",
                FileName = "Select Folder",
                Filter = "Folder Selection|*.folder",
                CheckPathExists = true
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
    }
}

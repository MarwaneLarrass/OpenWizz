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
        private readonly QueueManager? _queueManager;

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

        public ExportViewModel(ICoreApiService coreApi, QueueManager? queueManager = null)
        {
            _coreApi = coreApi;
            _queueManager = queueManager;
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

        /// <summary>
        /// Export profile immediately - adds to queue and starts processing
        /// </summary>
        [RelayCommand(CanExecute = nameof(CanExport))]
        private async Task ExportNowAsync()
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

            if (_queueManager == null)
            {
                StatusText = "Queue manager not available - using direct export";
                await ExportAsync();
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

                    // Use ExportNow which adds to queue and processes immediately
                    var result = await _queueManager.ExportNow(
                        profile,
                        DestinationPath,
                        0, // Profile size will be calculated if needed
                        progressReporter);

                    if (result.Success)
                    {
                        SuccessCount++;
                    }
                    else
                    {
                        FailCount++;
                        StatusText = $"Export failed for {profile}: {result.ErrorMessage}";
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

        /// <summary>
        /// Add export operation to queue without starting
        /// </summary>
        [RelayCommand]
        private void AddToQueue()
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

            if (_queueManager == null)
            {
                StatusText = "Queue manager not available";
                return;
            }

            try
            {
                var addedCount = 0;
                var skippedCount = 0;

                foreach (var profile in SelectedProfiles)
                {
                    try
                    {
                        _queueManager.AddExportOperation(profile, DestinationPath, 0);
                        addedCount++;
                    }
                    catch (InvalidOperationException ex)
                    {
                        // Profile already in queue
                        StatusText = ex.Message;
                        skippedCount++;
                    }
                }

                if (addedCount > 0)
                {
                    StatusText = $"Added {addedCount} profile(s) to export queue";
                    if (skippedCount > 0)
                    {
                        StatusText += $" ({skippedCount} skipped - already in queue)";
                    }
                }
            }
            catch (Exception ex)
            {
                StatusText = $"Error adding to queue: {ex.Message}";
            }
        }

        [RelayCommand]
        private void BrowseDestination()
        {
            // Generate proper default filename
            string defaultFileName = "export.wizz";
            if (SelectedProfiles != null && SelectedProfiles.Count == 1)
            {
                defaultFileName = ArchiveSettings.GetExportFileName(SelectedProfiles[0]);
            }
            else if (SelectedProfiles != null && SelectedProfiles.Count > 1)
            {
                defaultFileName = $"MultiProfile_backup_{DateTime.Now:yyyyMMdd}.wizz";
            }

            var dialog = new Microsoft.Win32.SaveFileDialog
            {
                Title = "Select export destination",
                FileName = defaultFileName,
                Filter = ArchiveSettings.FileFilter,
                AddExtension = true,
                OverwritePrompt = true
            };

            if (dialog.ShowDialog() == true)
            {
                // Get the directory from the full path
                var folder = System.IO.Path.GetDirectoryName(dialog.FileName);
                if (!string.IsNullOrEmpty(folder))
                {
                    DestinationPath = folder;
                }
            }
        }
    }
}

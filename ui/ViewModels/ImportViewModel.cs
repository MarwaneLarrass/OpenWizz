using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using OpenWizz.UI.Services;
using System;
using System.IO;
using System.Threading.Tasks;

namespace OpenWizz.UI.ViewModels
{
    public partial class ImportViewModel : ObservableObject
    {
        private readonly ICoreApiService _coreApi;

        [ObservableProperty]
        private string _archivePath = string.Empty;

        [ObservableProperty]
        private string _targetUser = string.Empty;

        [ObservableProperty]
        private bool _restoreDocuments = true;

        [ObservableProperty]
        private bool _restoreDesktop = true;

        [ObservableProperty]
        private bool _restoreDownloads = true;

        [ObservableProperty]
        private bool _restoreAppData = true;

        [ObservableProperty]
        private bool _restoreRegistry = false;

        [ObservableProperty]
        private bool _overwriteExisting = false;

        [ObservableProperty]
        private int _progress;

        [ObservableProperty]
        private string _statusText = string.Empty;

        [ObservableProperty]
        private bool _isImporting;

        [ObservableProperty]
        private bool _canImport = true;

        public ImportViewModel(ICoreApiService coreApi)
        {
            _coreApi = coreApi;
        }

        [RelayCommand(CanExecute = nameof(CanImport))]
        private async Task ImportAsync()
        {
            if (string.IsNullOrWhiteSpace(ArchivePath))
            {
                StatusText = "Please select an archive file";
                return;
            }

            if (!File.Exists(ArchivePath))
            {
                StatusText = "Archive file not found";
                return;
            }

            if (string.IsNullOrWhiteSpace(TargetUser))
            {
                StatusText = "Please select a target user";
                return;
            }

            try
            {
                IsImporting = true;
                CanImport = false;
                Progress = 0;
                StatusText = "Starting import...";

                var progressReporter = new Progress<int>(value =>
                {
                    Progress = value;
                    StatusText = $"Importing... {value}%";
                });

                var result = await Task.Run(() => 
                    _coreApi.ImportProfile(ArchivePath, TargetUser, progressReporter));

                if (result.Success)
                {
                    Progress = 100;
                    StatusText = "Import completed successfully!";
                }
                else
                {
                    StatusText = $"Import failed: {result.ErrorMessage}";
                }
            }
            catch (Exception ex)
            {
                StatusText = $"Error: {ex.Message}";
            }
            finally
            {
                IsImporting = false;
                CanImport = true;
            }
        }

        [RelayCommand]
        private void BrowseArchive()
        {
            var dialog = new Microsoft.Win32.OpenFileDialog
            {
                Title = "Select profile archive",
                Filter = "ZIP Archives (*.zip)|*.zip|All Files (*.*)|*.*",
                CheckFileExists = true
            };

            if (dialog.ShowDialog() == true)
            {
                ArchivePath = dialog.FileName;
            }
        }
    }
}

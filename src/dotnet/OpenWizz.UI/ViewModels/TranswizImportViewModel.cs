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

using System;
using System.Threading;
using System.Threading.Tasks;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using OpenWizz.Core;

namespace OpenWizz.UI.ViewModels;

/// <summary>
/// ViewModel for the Transwiz Compatibility tool panel.
/// </summary>
public sealed partial class TranswizImportViewModel : ObservableObject
{
    private readonly ITranswizImportService _service;
    private CancellationTokenSource? _cts;

    [ObservableProperty]
    private bool _isBusy;

    [ObservableProperty]
    private string _statusText = string.Empty;

    [ObservableProperty]
    private string _archivePath = string.Empty;

    [ObservableProperty]
    private string _archivePassword = string.Empty;

    [ObservableProperty]
    private string _targetUsername = string.Empty;

    [ObservableProperty]
    private bool _restoreRegistry = true;

    [ObservableProperty]
    private bool _translateSids = true;

    [ObservableProperty]
    private bool _mergeWithExisting;

    [ObservableProperty]
    private bool _restoreAcls = true;

    [ObservableProperty]
    private bool _registerProfile = true;

    [ObservableProperty]
    private bool _alignKnownFolders = true;

    [ObservableProperty]
    private bool _validateHive = true;

    [ObservableProperty]
    private TranswizArchiveInfo? _archiveInfo;

    [ObservableProperty]
    private int _progressPercent;

    [ObservableProperty]
    private string _progressText = string.Empty;

    public TranswizImportViewModel(ITranswizImportService service)
    {
        ArgumentNullException.ThrowIfNull(service);
        _service = service;
    }

    /// <summary>
    /// Validate the selected Transwiz archive and display metadata.
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanValidate))]
    private async Task ValidateAsync()
    {
        if (string.IsNullOrWhiteSpace(ArchivePath)) return;

        try
        {
            IsBusy = true;
            StatusText = "Validating archive...";
            _cts = new CancellationTokenSource();

            var info = await _service.ValidateArchiveAsync(
                ArchivePath,
                string.IsNullOrWhiteSpace(ArchivePassword) ? null : ArchivePassword,
                _cts.Token);

            ArchiveInfo = info;

            if (info.IsValid)
            {
                StatusText = $"Valid {info.Format} archive — User: {info.SourceUsername}, " +
                             $"Files: {info.FileCount}, Registry: {(info.HasRegistryHive ? "Yes" : "No")}";

                // Auto-fill target username from archive metadata
                if (string.IsNullOrWhiteSpace(TargetUsername) && !string.IsNullOrWhiteSpace(info.SourceUsername))
                {
                    TargetUsername = info.SourceUsername;
                }
            }
            else
            {
                StatusText = $"Invalid archive: {info.ValidationMessage}";
            }
        }
        catch (OperationCanceledException)
        {
            StatusText = "Validation cancelled.";
        }
        catch (Exception ex)
        {
            StatusText = $"Validation error: {ex.Message}";
        }
        finally
        {
            IsBusy = false;
            _cts?.Dispose();
            _cts = null;
        }
    }

    /// <summary>
    /// Import the Transwiz archive into the target profile.
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanImport))]
    private async Task ImportAsync()
    {
        if (string.IsNullOrWhiteSpace(ArchivePath) || string.IsNullOrWhiteSpace(TargetUsername)) return;

        try
        {
            IsBusy = true;
            StatusText = "Importing Transwiz archive...";
            ProgressPercent = 0;
            _cts = new CancellationTokenSource();

            var options = new TranswizImportOptions
            {
                ArchivePath = ArchivePath,
                TargetUsername = TargetUsername,
                ArchivePassword = string.IsNullOrWhiteSpace(ArchivePassword) ? null : ArchivePassword,
                RestoreRegistry = RestoreRegistry,
                TranslateSids = TranslateSids,
                MergeWithExisting = MergeWithExisting,
                RestoreAcls = RestoreAcls,
                RegisterProfile = RegisterProfile,
                AlignKnownFolders = AlignKnownFolders,
                ValidateHive = ValidateHive
            };

            var progress = new Progress<OperationProgress>(p =>
            {
                ProgressPercent = p.PercentComplete;
                ProgressText = $"{p.PercentComplete}% — {p.Phase} — {p.CurrentItem}";
            });

            var result = await _service.ImportAsync(options, progress, _cts.Token);

            if (result.Success)
            {
                StatusText = $"Import complete in {result.Duration.TotalSeconds:F1}s: " +
                             $"{result.FilesExtracted} files, " +
                             $"ACLs: {result.AclItemsProcessed} items, " +
                             $"Profile: {(result.ProfileRegistered ? "registered" : "skipped")}, " +
                             $"Hive: {(result.HiveValidationPassed ? "valid" : "not validated")}";
            }
            else
            {
                StatusText = $"Import failed: {result.Message}";
            }
            ProgressPercent = result.Success ? 100 : 0;
        }
        catch (OperationCanceledException)
        {
            StatusText = "Import cancelled.";
            ProgressPercent = 0;
        }
        catch (Exception ex)
        {
            StatusText = $"Import error: {ex.Message}";
            ProgressPercent = 0;
        }
        finally
        {
            IsBusy = false;
            _cts?.Dispose();
            _cts = null;
        }
    }

    /// <summary>
    /// Cancel the current operation.
    /// </summary>
    [RelayCommand]
    private void Cancel()
    {
        _cts?.Cancel();
    }

    private bool CanValidate() => !IsBusy;
    private bool CanImport() => !IsBusy && ArchiveInfo?.IsValid == true;
}

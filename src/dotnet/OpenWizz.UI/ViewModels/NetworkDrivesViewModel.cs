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
using System.Collections.ObjectModel;
using System.Threading;
using System.Threading.Tasks;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using OpenWizz.Core;

namespace OpenWizz.UI.ViewModels;

/// <summary>
/// ViewModel for the Network Drives tool panel.
/// </summary>
public sealed partial class NetworkDrivesViewModel : ObservableObject
{
    private readonly INetworkDriveService _service;
    private CancellationTokenSource? _cts;

    [ObservableProperty]
    private ObservableCollection<NetworkDriveEntry> _drives = [];

    [ObservableProperty]
    private bool _isBusy;

    [ObservableProperty]
    private string _statusText = string.Empty;

    [ObservableProperty]
    private bool _isDryRun;

    [ObservableProperty]
    private string _exportPath = string.Empty;

    [ObservableProperty]
    private string _importPath = string.Empty;

    public NetworkDrivesViewModel(INetworkDriveService service)
    {
        ArgumentNullException.ThrowIfNull(service);
        _service = service;
    }

    [RelayCommand(CanExecute = nameof(CanExecuteOperation))]
    private async Task RefreshAsync()
    {
        try
        {
            IsBusy = true;
            StatusText = "Enumerating network drives...";
            _cts = new CancellationTokenSource();

            var drives = await _service.EnumerateSessionDrivesAsync(_cts.Token);
            Drives = new ObservableCollection<NetworkDriveEntry>(drives);
            StatusText = $"{drives.Count} network drive(s) found.";
        }
        catch (OperationCanceledException)
        {
            StatusText = "Operation cancelled.";
        }
        catch (Exception ex)
        {
            StatusText = $"Error: {ex.Message}";
        }
        finally
        {
            IsBusy = false;
            _cts?.Dispose();
            _cts = null;
        }
    }

    [RelayCommand(CanExecute = nameof(CanExecuteOperation))]
    private async Task ExportAsync()
    {
        if (string.IsNullOrWhiteSpace(ExportPath)) return;

        try
        {
            IsBusy = true;
            StatusText = "Exporting network drives...";
            _cts = new CancellationTokenSource();

            var options = new NetworkDriveExportOptions { DryRun = IsDryRun };
            var result = await _service.ExportDrivesAsync(ExportPath, options, _cts.Token);

            StatusText = result.Success
                ? $"Exported {result.DriveCount} drive(s) to {result.ExportFilePath}"
                : $"Export failed: {result.Message}";
        }
        catch (OperationCanceledException)
        {
            StatusText = "Export cancelled.";
        }
        catch (Exception ex)
        {
            StatusText = $"Export error: {ex.Message}";
        }
        finally
        {
            IsBusy = false;
            _cts?.Dispose();
            _cts = null;
        }
    }

    [RelayCommand(CanExecute = nameof(CanExecuteOperation))]
    private async Task ImportAsync()
    {
        if (string.IsNullOrWhiteSpace(ImportPath)) return;

        try
        {
            IsBusy = true;
            StatusText = "Importing network drives...";
            _cts = new CancellationTokenSource();

            var options = new NetworkDriveImportOptions { DryRun = IsDryRun, SkipExisting = true };
            var result = await _service.ImportDrivesAsync(ImportPath, options, _cts.Token);

            StatusText = result.Success
                ? $"Import completed. Restored: {result.RestoredDrives.Count}, Failed: {result.FailedDrives.Count}"
                : $"Import failed: {result.Message}";
        }
        catch (OperationCanceledException)
        {
            StatusText = "Import cancelled.";
        }
        catch (Exception ex)
        {
            StatusText = $"Import error: {ex.Message}";
        }
        finally
        {
            IsBusy = false;
            _cts?.Dispose();
            _cts = null;
        }
    }

    private bool CanExecuteOperation() => !IsBusy;
}

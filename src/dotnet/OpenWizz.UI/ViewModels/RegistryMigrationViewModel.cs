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
/// ViewModel for the Registry Migration &amp; SID Translation tool panel.
/// </summary>
public sealed partial class RegistryMigrationViewModel : ObservableObject
{
    private readonly IRegistryMigrationService _service;
    private CancellationTokenSource? _cts;

    [ObservableProperty]
    private bool _isBusy;

    [ObservableProperty]
    private string _statusText = string.Empty;

    [ObservableProperty]
    private string _hivePath = string.Empty;

    [ObservableProperty]
    private string _sourceSid = string.Empty;

    [ObservableProperty]
    private string _targetSid = string.Empty;

    [ObservableProperty]
    private string _newProfilePath = string.Empty;

    [ObservableProperty]
    private bool _isDryRun;

    [ObservableProperty]
    private bool _includeAclUpdate = true;

    [ObservableProperty]
    private bool _includeProfileListRegistration = true;

    [ObservableProperty]
    private bool _alignKnownFolders = true;

    [ObservableProperty]
    private int _progressPercent;

    [ObservableProperty]
    private string _progressText = string.Empty;

    [ObservableProperty]
    private RegistryMigrationStats? _lastStats;

    [ObservableProperty]
    private ObservableCollection<KnownFolderCheckResult> _knownFolderResults = [];

    public RegistryMigrationViewModel(IRegistryMigrationService service)
    {
        ArgumentNullException.ThrowIfNull(service);
        _service = service;
    }

    /// <summary>
    /// Run the full SID migration on the specified NTUSER.DAT hive.
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanMigrate))]
    private async Task MigrateAsync()
    {
        if (string.IsNullOrWhiteSpace(HivePath) ||
            string.IsNullOrWhiteSpace(SourceSid) ||
            string.IsNullOrWhiteSpace(TargetSid))
        {
            return;
        }

        try
        {
            IsBusy = true;
            StatusText = IsDryRun ? "Running dry-run..." : "Migrating SIDs...";
            ProgressPercent = 0;
            _cts = new CancellationTokenSource();

            var options = new RegistryMigrationOptions
            {
                DryRun = IsDryRun,
                IncludeAclUpdate = IncludeAclUpdate,
                IncludeProfileListRegistration = IncludeProfileListRegistration,
                AlignKnownFolders = AlignKnownFolders,
                NewProfilePath = string.IsNullOrWhiteSpace(NewProfilePath) ? null : NewProfilePath
            };

            var progress = new Progress<RegistryMigrationProgress>(p =>
            {
                ProgressPercent = p.PercentComplete;
                ProgressText = $"{p.PercentComplete}% — {p.KeysProcessed} keys — {p.CurrentKey}";
            });

            var result = await _service.MigrateSidAsync(
                HivePath, SourceSid, TargetSid, options, progress, _cts.Token);

            LastStats = result.Stats;

            StatusText = result.Success
                ? $"Migration complete in {result.Duration.TotalSeconds:F1}s: " +
                  $"{result.Stats.ValuesReplaced} values replaced, {result.Stats.Errors} errors."
                : $"Migration failed: {result.Message}";
            ProgressPercent = result.Success ? 100 : 0;
        }
        catch (OperationCanceledException)
        {
            StatusText = "Migration cancelled.";
            ProgressPercent = 0;
        }
        catch (Exception ex)
        {
            StatusText = $"Migration error: {ex.Message}";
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
    /// Verify KnownFolder alignment for the specified hive.
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanVerify))]
    private async Task VerifyKnownFoldersAsync()
    {
        if (string.IsNullOrWhiteSpace(HivePath) || string.IsNullOrWhiteSpace(NewProfilePath)) return;

        try
        {
            IsBusy = true;
            StatusText = "Verifying KnownFolders...";
            _cts = new CancellationTokenSource();

            var results = await _service.VerifyKnownFoldersAsync(
                NewProfilePath, HivePath, _cts.Token);

            KnownFolderResults = new ObservableCollection<KnownFolderCheckResult>(results);

            int misaligned = 0;
            foreach (var r in results)
            {
                if (!r.IsAligned) misaligned++;
            }

            StatusText = misaligned == 0
                ? $"All {results.Count} KnownFolders are correctly aligned."
                : $"{misaligned} of {results.Count} KnownFolders are misaligned.";
        }
        catch (OperationCanceledException)
        {
            StatusText = "Verification cancelled.";
        }
        catch (Exception ex)
        {
            StatusText = $"Verification error: {ex.Message}";
        }
        finally
        {
            IsBusy = false;
            _cts?.Dispose();
            _cts = null;
        }
    }

    /// <summary>
    /// Cleanup orphaned hive mount from a previous failed operation.
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanCleanup))]
    private async Task CleanupAsync()
    {
        try
        {
            IsBusy = true;
            StatusText = "Cleaning up orphaned mount...";
            _cts = new CancellationTokenSource();

            bool cleaned = await _service.CleanupOrphanedMountAsync(_cts.Token);

            StatusText = cleaned
                ? "Orphaned mount cleaned successfully."
                : "No orphaned mount found.";
        }
        catch (Exception ex)
        {
            StatusText = $"Cleanup error: {ex.Message}";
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

    private bool CanMigrate() => !IsBusy;
    private bool CanVerify() => !IsBusy;
    private bool CanCleanup() => !IsBusy;
}

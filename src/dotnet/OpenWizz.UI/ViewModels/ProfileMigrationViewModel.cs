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
/// ViewModel for the full profile migration workflow:
/// maps an existing user folder to an AD account.
/// </summary>
public sealed partial class ProfileMigrationViewModel : ObservableObject
{
    private readonly IProfileMigrationService _service;
    private CancellationTokenSource? _cts;

    // --- Inputs ---

    [ObservableProperty]
    private string _targetAccountName = string.Empty;

    [ObservableProperty]
    private string _sourceProfilePath = string.Empty;

    [ObservableProperty]
    private string? _domainController;

    [ObservableProperty]
    private bool _isDryRun;

    [ObservableProperty]
    private bool _applyAclRecursively = true;

    [ObservableProperty]
    private bool _validateHive = true;

    // --- State ---

    [ObservableProperty]
    private bool _isBusy;

    [ObservableProperty]
    private string _statusText = string.Empty;

    [ObservableProperty]
    private int _progressPercent;

    [ObservableProperty]
    private ProfileMigrationPhase _currentPhase = ProfileMigrationPhase.NotStarted;

    [ObservableProperty]
    private string? _resolvedSid;

    [ObservableProperty]
    private ObservableCollection<string> _warnings = [];

    /// <summary>Formatted Win32/HRESULT error, e.g. "0x00000005 — Accès refusé (Access Denied)".</summary>
    [ObservableProperty]
    private string _errorMessage = string.Empty;

    /// <summary>Raw Win32 error code from the last native call (0 = no error).</summary>
    [ObservableProperty]
    private int _lastWin32Error;

    /// <summary>True when the last operation ended with a non-zero Win32 error.</summary>
    public bool HasError => LastWin32Error != 0;

    partial void OnLastWin32ErrorChanged(int value) => OnPropertyChanged(nameof(HasError));

    public ProfileMigrationViewModel(IProfileMigrationService service)
    {
        ArgumentNullException.ThrowIfNull(service);
        _service = service;
    }

    /// <summary>
    /// Execute the full migration pipeline.
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanMigrate))]
    private async Task MigrateAsync()
    {
        if (string.IsNullOrWhiteSpace(TargetAccountName) ||
            string.IsNullOrWhiteSpace(SourceProfilePath))
        {
            return;
        }

        try
        {
            IsBusy = true;
            Warnings.Clear();
            ErrorMessage = string.Empty;
            LastWin32Error = 0;
            StatusText = IsDryRun ? "Running dry-run validation..." : "Starting profile migration...";
            ProgressPercent = 0;
            _cts = new CancellationTokenSource();

            var options = new ProfileMigrationOptions
            {
                TargetAccountName = TargetAccountName,
                SourceProfilePath = SourceProfilePath,
                DomainController = string.IsNullOrWhiteSpace(DomainController) ? null : DomainController,
                DryRun = IsDryRun,
                ApplyAclRecursively = ApplyAclRecursively,
                ValidateHive = ValidateHive
            };

            var progress = new Progress<ProfileMigrationProgress>(p =>
            {
                CurrentPhase = p.Phase;
                ProgressPercent = p.PercentComplete;
                StatusText = p.StatusMessage;
            });

            var result = await _service.MigrateProfileAsync(options, progress, _cts.Token);

            ResolvedSid = result.ResolvedSid;

            foreach (string warning in result.Warnings)
            {
                Warnings.Add(warning);
            }

            if (!result.Success)
            {
                SetWin32Error(result);
            }
            else
            {
                LastWin32Error = 0;
                ErrorMessage = string.Empty;
            }

            StatusText = result.Success
                ? $"Migration completed in {result.Duration.TotalSeconds:F1}s — SID: {result.ResolvedSid}"
                : $"Migration failed at {result.FinalPhase}: {result.Message}";
            ProgressPercent = result.Success ? 100 : 0;
            CurrentPhase = result.FinalPhase;
        }
        catch (OperationCanceledException)
        {
            StatusText = "Migration cancelled.";
            ProgressPercent = 0;
            CurrentPhase = ProfileMigrationPhase.NotStarted;
        }
        catch (Exception ex)
        {
            StatusText = $"Migration error: {ex.Message}";
            ProgressPercent = 0;
            CurrentPhase = ProfileMigrationPhase.Failed;
        }
        finally
        {
            IsBusy = false;
            _cts?.Dispose();
            _cts = null;
        }
    }

    /// <summary>
    /// Resolve the AD SID without performing migration.
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanResolve))]
    private async Task ResolveIdentityAsync()
    {
        if (string.IsNullOrWhiteSpace(TargetAccountName))
        {
            return;
        }

        try
        {
            IsBusy = true;
            StatusText = $"Resolving SID for {TargetAccountName}...";
            _cts = new CancellationTokenSource();

            var result = await _service.ResolveIdentityAsync(
                TargetAccountName,
                string.IsNullOrWhiteSpace(DomainController) ? null : DomainController,
                _cts.Token);

            ResolvedSid = result.Success ? result.SidString : null;

            if (!result.Success)
            {
                ErrorMessage = FormatWin32Error(1332, result.ErrorMessage); // ERROR_NONE_MAPPED
            }
            else
            {
                ErrorMessage = string.Empty;
            }

            StatusText = result.Success
                ? $"Resolved: {result.ResolvedDomain}\\{result.ResolvedUsername} → {result.SidString}"
                : $"Resolution failed: {result.ErrorMessage}";
        }
        catch (OperationCanceledException)
        {
            StatusText = "Resolution cancelled.";
        }
        catch (Exception ex)
        {
            StatusText = $"Resolution error: {ex.Message}";
        }
        finally
        {
            IsBusy = false;
            _cts?.Dispose();
            _cts = null;
        }
    }

    /// <summary>
    /// Validate the NTUSER.DAT hive at the source path.
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanValidate))]
    private async Task ValidateHiveOnlyAsync()
    {
        if (string.IsNullOrWhiteSpace(SourceProfilePath))
        {
            return;
        }

        try
        {
            IsBusy = true;
            StatusText = "Validating NTUSER.DAT...";
            _cts = new CancellationTokenSource();

            bool valid = await _service.ValidateHiveAsync(SourceProfilePath, _cts.Token);

            StatusText = valid
                ? "NTUSER.DAT is valid and loadable."
                : "NTUSER.DAT validation failed — the hive may be corrupted or locked.";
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
    /// Cancel the running operation.
    /// </summary>
    [RelayCommand]
    private void Cancel() => _cts?.Cancel();

    private bool CanMigrate() =>
        !IsBusy &&
        !string.IsNullOrWhiteSpace(TargetAccountName) &&
        !string.IsNullOrWhiteSpace(SourceProfilePath);

    private bool CanResolve() =>
        !IsBusy &&
        !string.IsNullOrWhiteSpace(TargetAccountName);

    private bool CanValidate() =>
        !IsBusy &&
        !string.IsNullOrWhiteSpace(SourceProfilePath);

    // =========================================================================
    // Win32 Error Formatting
    // =========================================================================

    /// <summary>
    /// Formats a Win32 error code as "0x00000005 — Accès refusé (Access Denied)".
    /// </summary>
    public static string FormatWin32Error(int win32Error, string? nativeMessage = null)
    {
        if (win32Error == 0) return string.Empty;

        string systemMessage;
        try
        {
            systemMessage = new System.ComponentModel.Win32Exception(win32Error).Message;
        }
        catch
        {
            systemMessage = "Unknown error";
        }

        string suffix = string.IsNullOrWhiteSpace(nativeMessage) ? string.Empty
            : $" — {nativeMessage.TrimEnd('.')}";

        return $"0x{win32Error:X8} — {systemMessage}{suffix}";
    }

    private void SetWin32Error(ProfileMigrationResult result)
    {
        // Pull the Win32 code surfaced by the native layer through the warnings
        // (format "WIN32:NNNN" injected by C++ if present) or fall back to a
        // generic access-denied message for the Failed phase.
        int code = 0;
        foreach (string w in result.Warnings)
        {
            if (w.StartsWith("WIN32:", StringComparison.Ordinal) &&
                int.TryParse(w.AsSpan(6), out int parsed))
            {
                code = parsed;
                break;
            }
        }

        if (code == 0 && result.FinalPhase == ProfileMigrationPhase.FileSystemAcl)
        {
            code = 5; // ERROR_ACCESS_DENIED
        }

        LastWin32Error = code;
        ErrorMessage = code != 0
            ? FormatWin32Error(code, result.Message)
            : result.Message;
    }
}

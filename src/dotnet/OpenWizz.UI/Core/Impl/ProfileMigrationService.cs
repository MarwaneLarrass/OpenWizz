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
using System.Runtime.Versioning;
using System.Threading;
using System.Threading.Tasks;
using OpenWizz.UI.Interop;

namespace OpenWizz.Core.Impl;

/// <summary>
/// Thin managed wrapper over the native <c>ProfileMig_*</c> C++ exports in
/// <c>OpenWizz.dll</c>.  All four migration phases (SID resolution,
/// registry cleanup, ACL update, hive validation) execute entirely inside
/// the DLL — this class is a pure P/Invoke relay with no business logic.
/// </summary>
/// <remarks>
/// Required privileges (enabled by the C++ layer):
/// SeBackupPrivilege, SeRestorePrivilege, SeTakeOwnershipPrivilege.
/// </remarks>
[SupportedOSPlatform("windows")]
public sealed class ProfileMigrationService : IProfileMigrationService
{
    // Keep a hard reference to the native callback delegate so the GC
    // cannot collect it while native code holds a function pointer.
    private ProfileMigProgressCallback? _progressCallbackRef;

    /// <inheritdoc/>
    public Task<ProfileMigrationResult> MigrateProfileAsync(
        ProfileMigrationOptions options,
        IProgress<ProfileMigrationProgress>? progress = null,
        CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(options);
        if (string.IsNullOrWhiteSpace(options.TargetAccountName))
            throw new ArgumentException("TargetAccountName is required.", nameof(options));
        if (string.IsNullOrWhiteSpace(options.SourceProfilePath))
            throw new ArgumentException("SourceProfilePath is required.", nameof(options));

        return Task.Run(() => ExecutePipeline(options, progress, cancellationToken),
            cancellationToken);
    }

    /// <inheritdoc/>
    public Task<IdentityResolutionResult> ResolveIdentityAsync(
        string accountName,
        string? domainController = null,
        CancellationToken cancellationToken = default)
    {
        if (string.IsNullOrWhiteSpace(accountName))
            throw new ArgumentException("accountName is required.", nameof(accountName));

        return Task.Run(() =>
        {
            cancellationToken.ThrowIfCancellationRequested();
            int rc = ProfileMigrationNative.ProfileMig_ResolveSid(
                accountName, domainController, out var native);

            return new IdentityResolutionResult
            {
                Success         = rc != 0 && native.Success != 0,
                SidString       = native.SidString?.TrimEnd('\0') ?? string.Empty,
                ResolvedDomain  = native.ResolvedDomain?.TrimEnd('\0') ?? string.Empty,
                ResolvedUsername = native.ResolvedUsername?.TrimEnd('\0') ?? string.Empty,
                ErrorMessage    = native.ErrorMessage?.TrimEnd('\0')
            };
        }, cancellationToken);
    }

    /// <inheritdoc/>
    public Task<bool> ValidateHiveAsync(
        string profilePath,
        CancellationToken cancellationToken = default)
    {
        if (string.IsNullOrWhiteSpace(profilePath))
            throw new ArgumentException("profilePath is required.", nameof(profilePath));

        return Task.Run(() =>
        {
            cancellationToken.ThrowIfCancellationRequested();
            return ProfileMigrationNative.ProfileMig_ValidateHive(profilePath) != 0;
        }, cancellationToken);
    }

    // =========================================================================
    // Pipeline Relay
    // =========================================================================

    private ProfileMigrationResult ExecutePipeline(
        ProfileMigrationOptions options,
        IProgress<ProfileMigrationProgress>? progress,
        CancellationToken ct)
    {
        ct.ThrowIfCancellationRequested();

        // Wire up the native progress callback (kept alive in a field)
        _progressCallbackRef = progress is null ? null :
            (percent, phase, msg) =>
            {
                progress.Report(new ProfileMigrationProgress
                {
                    Phase           = (ProfileMigrationPhase)phase,
                    PercentComplete = percent,
                    StatusMessage   = msg ?? string.Empty
                });
            };

        var nativeOptions = new NativeProfileMigOptions
        {
            TargetAccountName  = options.TargetAccountName,
            SourceProfilePath  = options.SourceProfilePath,
            DomainController   = options.DomainController ?? string.Empty,
            DryRun             = options.DryRun ? 1 : 0,
            ApplyAclRecursively = options.ApplyAclRecursively ? 1 : 0,
            ValidateHive       = options.ValidateHive ? 1 : 0
        };

        int rc = ProfileMigrationNative.ProfileMig_Execute(
            ref nativeOptions,
            _progressCallbackRef,
            out var native);

        _progressCallbackRef = null; // allow GC after call

        ct.ThrowIfCancellationRequested();

        return MapResult(native, rc);
    }

    // =========================================================================
    // Mapping Helper
    // =========================================================================

    private static ProfileMigrationResult MapResult(
        NativeProfileMigResult native, int rc)
    {
        // Parse LF-separated warnings
        string rawWarnings = native.Warnings?.TrimEnd('\0') ?? string.Empty;
        var warnings = string.IsNullOrEmpty(rawWarnings)
            ? (System.Collections.Generic.IReadOnlyList<string>)Array.Empty<string>()
            : rawWarnings.Split('\n', StringSplitOptions.RemoveEmptyEntries);

        return new ProfileMigrationResult
        {
            Success              = rc != 0 && native.Success != 0,
            FinalPhase           = (ProfileMigrationPhase)native.FinalPhase,
            Message              = native.Message?.TrimEnd('\0') ?? string.Empty,
            ResolvedSid          = native.ResolvedSid?.TrimEnd('\0'),
            BakKeyRemoved        = native.BakKeyRemoved != 0,
            ProfileListUpdated   = native.ProfileListUpdated != 0,
            AclItemsProcessed    = native.AclItemsProcessed,
            HiveValidationPassed = native.HiveValidationPassed != 0,
            Warnings             = warnings
        };
    }
}

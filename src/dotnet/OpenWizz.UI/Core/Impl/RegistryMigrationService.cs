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
using System.Collections.Generic;
using System.Diagnostics;
using System.Threading;
using System.Threading.Tasks;
using OpenWizz.UI.Interop;

namespace OpenWizz.Core.Impl;

/// <summary>
/// Registry migration service that wraps the native TranswizEngine and ProfSvcManager.
/// </summary>
/// <remarks>
/// Requires SeBackupPrivilege and SeRestorePrivilege. Uses RAII-style cleanup:
/// the hive is always unmounted in a finally block, and orphaned mounts from
/// previous crashes are cleaned at startup.
/// </remarks>
public sealed class RegistryMigrationService : IRegistryMigrationService
{
    private const int MaxKnownFolders = 16;

    // prevent GC collection while native code holds the delegate pointer
    private TranswizProgressCallback? _progressCallbackRef;

    /// <inheritdoc/>
    public Task<RegistryMigrationResult> MigrateSidAsync(
        string hivePath,
        string oldSid,
        string newSid,
        RegistryMigrationOptions? options = null,
        IProgress<RegistryMigrationProgress>? progress = null,
        CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(hivePath);
        if (string.IsNullOrWhiteSpace(oldSid))
            throw new ArgumentException("Source SID is required.", nameof(oldSid));
        if (string.IsNullOrWhiteSpace(newSid))
            throw new ArgumentException("Target SID is required.", nameof(newSid));

        options ??= new RegistryMigrationOptions();

        return Task.Run(() =>
        {
            cancellationToken.ThrowIfCancellationRequested();

            var sw = Stopwatch.StartNew();
            IntPtr engine = RegistryMigrationNativeMethods.TranswizEngine_Create();

            if (engine == IntPtr.Zero)
            {
                return new RegistryMigrationResult
                {
                    Success = false,
                    Message = "Failed to create TranswizEngine.",
                    Duration = sw.Elapsed
                };
            }

            try
            {
                _progressCallbackRef = (percent, keys, key) =>
                {
                    progress?.Report(new RegistryMigrationProgress
                    {
                        PercentComplete = percent,
                        KeysProcessed = (long)keys,
                        CurrentKey = key ?? string.Empty
                    });
                };

                int rc = RegistryMigrationNativeMethods.TranswizEngine_MigrateHive(
                    engine, hivePath, oldSid, newSid,
                    _progressCallbackRef, out var nativeStats);

                sw.Stop();

                var stats = MapStats(nativeStats);

                if (rc == 0)
                {
                    return new RegistryMigrationResult
                    {
                        Success = false,
                        Message = "Registry hive migration failed.",
                        Stats = stats,
                        Duration = sw.Elapsed
                    };
                }

                // Post-migration steps
                if (options.IncludeProfileListRegistration && !string.IsNullOrEmpty(options.NewProfilePath))
                {
                    RegistryMigrationNativeMethods.ProfSvc_EnsureProfileListEntry(
                        newSid, options.NewProfilePath);
                    RegistryMigrationNativeMethods.ProfSvc_ResetSessionState(newSid);
                }

                if (options.AlignKnownFolders && !string.IsNullOrEmpty(options.NewProfilePath))
                {
                    // Derive old profile path from hive path (parent directory of NTUSER.DAT)
                    string oldProfilePath = System.IO.Path.GetDirectoryName(hivePath) ?? string.Empty;
                    if (!string.IsNullOrEmpty(oldProfilePath))
                    {
                        RegistryMigrationNativeMethods.ProfSvc_AlignKnownFolders(
                            oldProfilePath, options.NewProfilePath, hivePath);
                    }
                }

                return new RegistryMigrationResult
                {
                    Success = true,
                    Message = $"SID migration completed: {stats.ValuesReplaced} values replaced.",
                    Stats = stats,
                    Duration = sw.Elapsed
                };
            }
            finally
            {
                // RAII: always unmount and destroy
                if (RegistryMigrationNativeMethods.TranswizEngine_IsMounted(engine) != 0)
                {
                    RegistryMigrationNativeMethods.TranswizEngine_UnmountHive(engine);
                }
                RegistryMigrationNativeMethods.TranswizEngine_Destroy(engine);
                _progressCallbackRef = null;
            }
        }, cancellationToken);
    }

    /// <inheritdoc/>
    public Task<IReadOnlyList<KnownFolderCheckResult>> VerifyKnownFoldersAsync(
        string profilePath,
        string hivePath,
        CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(profilePath);
        ArgumentNullException.ThrowIfNull(hivePath);

        return Task.Run(() =>
        {
            cancellationToken.ThrowIfCancellationRequested();

            var buffer = new NativeKnownFolderCheck[MaxKnownFolders];
            int count = RegistryMigrationNativeMethods.ProfSvc_VerifyKnownFolders(
                profilePath, hivePath, buffer, MaxKnownFolders);

            if (count <= 0)
            {
                return (IReadOnlyList<KnownFolderCheckResult>)Array.Empty<KnownFolderCheckResult>();
            }

            var results = new List<KnownFolderCheckResult>(count);
            for (int i = 0; i < count; i++)
            {
                results.Add(new KnownFolderCheckResult
                {
                    FolderName = buffer[i].FolderName ?? string.Empty,
                    ExpectedPath = buffer[i].ExpectedPath ?? string.Empty,
                    ActualPath = buffer[i].ActualPath ?? string.Empty,
                    IsAligned = buffer[i].IsAligned != 0
                });
            }
            return (IReadOnlyList<KnownFolderCheckResult>)results;
        }, cancellationToken);
    }

    /// <inheritdoc/>
    public Task<bool> EnsureProfileListEntryAsync(
        string sid,
        string profileImagePath,
        CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(sid);
        ArgumentNullException.ThrowIfNull(profileImagePath);

        return Task.Run(() =>
        {
            cancellationToken.ThrowIfCancellationRequested();
            int rc = RegistryMigrationNativeMethods.ProfSvc_EnsureProfileListEntry(sid, profileImagePath);
            return rc != 0;
        }, cancellationToken);
    }

    /// <inheritdoc/>
    public Task<bool> CleanupOrphanedMountAsync(
        CancellationToken cancellationToken = default)
    {
        return Task.Run(() =>
        {
            cancellationToken.ThrowIfCancellationRequested();
            int rc = RegistryMigrationNativeMethods.TranswizEngine_CleanupOrphanedMount();
            return rc != 0;
        }, cancellationToken);
    }

    private static RegistryMigrationStats MapStats(NativeTranswizStats native)
    {
        return new RegistryMigrationStats
        {
            KeysProcessed = (long)native.KeysProcessed,
            ValuesScanned = (long)native.ValuesScanned,
            ValuesReplaced = (long)native.ValuesReplaced,
            BinaryValuesScanned = (long)native.BinaryValuesScanned,
            BinaryValuesReplaced = (long)native.BinaryValuesReplaced,
            AclsUpdated = (long)native.AclsUpdated,
            Errors = (long)native.Errors
        };
    }
}

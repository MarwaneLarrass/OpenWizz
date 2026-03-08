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

using OpenWizz.UI.Interop;

namespace OpenWizz.Core.Impl;

/// <summary>
/// Imports profiles from Transwiz (.transwiz) archives.
/// </summary>
/// <remarks>
/// <para>
/// Two-phase pipeline: native C++ extraction (SetupIterateCabinetW) into a
/// per-operation staging directory, then the standard <see cref="IMigrationEngine"/>
/// import. All decompression stays in the native boundary — zero managed heap
/// allocations for archive data.
/// </para>
/// <para><b>Thread Safety:</b> Only one import runs at a time (guarded by <c>_gate</c>).
/// The native progress callback is pinned for the duration of the call and
/// throttled to ≤20 updates/second to avoid flooding the UI thread.</para>
/// <para><b>Cleanup:</b> Staging directories are deleted in a finally block with
/// retry logic. Stale directories from previous crashes are purged via
/// <see cref="PurgeStaleStaging"/>.</para>
/// </remarks>
public sealed class TranswizImportService : ITranswizImportService, IDisposable
{
    private const int ProgressThrottleMs = 50;            // ≤20 Hz
    private const int StagingCleanupRetries = 3;
    private const int StagingCleanupDelayMs = 200;
    private static readonly TimeSpan _staleStagingThreshold = TimeSpan.FromHours(4);

    private static readonly string _stagingRootDir = Path.Combine(
        Path.GetTempPath(), "OpenWizz", "TranswizStaging");

    private readonly IMigrationEngine _migrationEngine;
    private readonly SemaphoreSlim _gate = new(1, 1);
    private long _lastProgressTicks;
    private bool _disposed;

    // Prevent GC collection while native code holds the delegate pointer.
    // Stored in a field for the lifetime of the native call, released in finally.
    private TranswizProgressCallback? _progressCallbackRef;

    public TranswizImportService(IMigrationEngine migrationEngine)
    {
        ArgumentNullException.ThrowIfNull(migrationEngine);
        _migrationEngine = migrationEngine;

        // Best-effort: purge stale staging dirs from previous crashes
        _ = Task.Run(PurgeStaleStaging);
    }

    /// <inheritdoc/>
    public Task<TranswizArchiveInfo> ValidateArchiveAsync(
        string archivePath,
        string? password = null,
        CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(archivePath);
        ThrowIfDisposed();

        return Task.Run(() =>
        {
            cancellationToken.ThrowIfCancellationRequested();

            int rc = RegistryMigrationNativeMethods.TranswizImport_Validate(
                archivePath, password, out var native);

            return new TranswizArchiveInfo
            {
                IsValid = rc != 0 && native.IsValid != 0,
                Format = (TranswizArchiveFormat)native.Format,
                SourceUsername = native.SourceUsername ?? string.Empty,
                SourceSid = native.SourceSid ?? string.Empty,
                SourceOsVersion = native.SourceOsVersion ?? string.Empty,
                SourceProfilePath = native.SourceProfilePath ?? string.Empty,
                CompressedSize = native.CompressedSize,
                UncompressedSize = native.UncompressedSize,
                FileCount = native.FileCount,
                IsEncrypted = native.IsEncrypted != 0,
                HasRegistryHive = native.HasRegistryHive != 0,
                ValidationMessage = native.ValidationMessage
            };
        }, cancellationToken);
    }

    /// <inheritdoc/>
    public async Task<TranswizImportResult> ImportAsync(
        TranswizImportOptions options,
        IProgress<OperationProgress>? progress = null,
        CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(options);
        ArgumentNullException.ThrowIfNull(options.ArchivePath);
        ThrowIfDisposed();

        if (!await _gate.WaitAsync(0, cancellationToken))
        {
            throw new InvalidOperationException("A Transwiz import is already in progress.");
        }

        var sw = Stopwatch.StartNew();
        string stagingDir = Path.Combine(
            _stagingRootDir, Guid.NewGuid().ToString("N"));

        try
        {
            // ── Step 1: Validate archive ──────────────────────────────
            var archiveInfo = await ValidateArchiveAsync(
                options.ArchivePath, options.ArchivePassword, cancellationToken)
                .ConfigureAwait(false);

            if (!archiveInfo.IsValid)
            {
                return Fail(archiveInfo.ValidationMessage ?? "Invalid Transwiz archive.", sw);
            }

            // ── Step 2: Extract to staging (native C++) ───────────────
            cancellationToken.ThrowIfCancellationRequested();
            Directory.CreateDirectory(stagingDir);

            ReportProgress(progress, MigrationPhase.Decompressing, 0,
                "Extracting Transwiz archive...");

            _lastProgressTicks = Stopwatch.GetTimestamp();
            _progressCallbackRef = CreateThrottledCallback(progress);

            int extractRc = await Task.Run(() =>
            {
                cancellationToken.ThrowIfCancellationRequested();
                return RegistryMigrationNativeMethods.TranswizImport_ExtractToStaging(
                    options.ArchivePath, options.ArchivePassword,
                    stagingDir, _progressCallbackRef);
            }, cancellationToken).ConfigureAwait(false);

            if (extractRc == 0)
            {
                return Fail("Failed to extract Transwiz archive.", sw);
            }

            // ── Step 3: Optional SID translation on the extracted hive ─
            RegistryMigrationStats? regStats = null;
            if (options.TranslateSids && archiveInfo.HasRegistryHive)
            {
                cancellationToken.ThrowIfCancellationRequested();

                ReportProgress(progress, MigrationPhase.CopyingRegistry, 55,
                    "Translating registry SIDs...");

                regStats = await TranslateRegistrySidsAsync(
                    stagingDir, archiveInfo, options, progress, cancellationToken)
                    .ConfigureAwait(false);
            }

            // ── Step 4: Feed into standard import pipeline ────────────
            cancellationToken.ThrowIfCancellationRequested();

            ReportProgress(progress, MigrationPhase.CopyingFiles, 60,
                "Importing extracted profile...");

            var importOptions = new ImportOptions
            {
                ArchivePath = stagingDir,
                TargetUsername = options.TargetUsername,
                MergeWithExisting = options.MergeWithExisting,
                RestoreRegistry = options.RestoreRegistry,
                ApplyPermissions = true,
                VerifyAfterImport = true
            };

            var migrationResult = await _migrationEngine.ImportProfileAsync(
                importOptions, cancellationToken).ConfigureAwait(false);

            if (!migrationResult.Success)
            {
                return Fail(migrationResult.ErrorMessage ?? "Import failed.", sw);
            }

            var warnings = new List<string>(migrationResult.Warnings ?? []);
            int aclItemsProcessed = 0;
            bool profileRegistered = false;
            bool knownFoldersAligned = false;
            bool hiveValidationPassed = false;

            // Resolve target SID once — needed by ACL repair & profile registration
            string? targetSid = ResolveUserSid(options.TargetUsername);
            string? targetProfilePath = ResolveProfilePath(options.TargetUsername);

            // ── Step 5: ACL repair (TransWiz post-migration model) ────
            if (options.RestoreAcls && targetProfilePath is not null)
            {
                cancellationToken.ThrowIfCancellationRequested();

                ReportProgress(progress, MigrationPhase.ApplyingPermissions, 75,
                    "Repairing NTFS permissions...");

                var aclResult = await Task.Run(() =>
                    ProfileSecurityManager.FullRepairSequence(
                        targetProfilePath,
                        options.TargetUsername,
                        targetSid),
                    cancellationToken).ConfigureAwait(false);

                aclItemsProcessed = aclResult.ItemsProcessed;

                if (!aclResult.Success)
                {
                    warnings.Add($"ACL repair completed with errors: {aclResult.ErrorMessage}");
                }
            }

            // ── Step 6: Profile registration ──────────────────────────
            if (options.RegisterProfile && targetSid is not null && targetProfilePath is not null)
            {
                cancellationToken.ThrowIfCancellationRequested();

                ReportProgress(progress, MigrationPhase.ApplyingPermissions, 82,
                    "Registering profile in ProfileList...");

                profileRegistered = await Task.Run(() =>
                {
                    int rc = RegistryMigrationNativeMethods.ProfSvc_EnsureProfileListEntry(
                        targetSid, targetProfilePath);
                    if (rc != 0)
                    {
                        _ = RegistryMigrationNativeMethods.ProfSvc_ResetSessionState(targetSid);
                        return true;
                    }
                    return false;
                }, cancellationToken).ConfigureAwait(false);

                if (!profileRegistered)
                {
                    warnings.Add("Failed to register ProfileList entry.");
                }
            }

            // ── Step 7: Known folder alignment ────────────────────────
            if (options.AlignKnownFolders && archiveInfo.HasRegistryHive && targetProfilePath is not null)
            {
                cancellationToken.ThrowIfCancellationRequested();

                ReportProgress(progress, MigrationPhase.ApplyingPermissions, 88,
                    "Aligning KnownFolder paths...");

                string? hivePath = FindNtuserDat(targetProfilePath);
                if (hivePath is not null && !string.IsNullOrWhiteSpace(archiveInfo.SourceProfilePath))
                {
                    knownFoldersAligned = await Task.Run(() =>
                        RegistryMigrationNativeMethods.ProfSvc_AlignKnownFolders(
                            archiveInfo.SourceProfilePath, targetProfilePath, hivePath) != 0,
                        cancellationToken).ConfigureAwait(false);

                    if (!knownFoldersAligned)
                    {
                        warnings.Add("KnownFolder alignment failed — manual check recommended.");
                    }
                }
            }

            // ── Step 8: Hive validation (test-load) ───────────────────
            if (options.ValidateHive && targetProfilePath is not null)
            {
                cancellationToken.ThrowIfCancellationRequested();

                ReportProgress(progress, MigrationPhase.Verifying, 93,
                    "Validating registry hive...");

                hiveValidationPassed = await Task.Run(() =>
                    ProfileMigrationNative.ProfileMig_ValidateHive(targetProfilePath) != 0,
                    cancellationToken).ConfigureAwait(false);

                if (!hiveValidationPassed)
                {
                    warnings.Add("Hive test-load failed — NTUSER.DAT may be corrupted.");
                }
            }

            sw.Stop();

            return new TranswizImportResult
            {
                Success = true,
                Message = $"Transwiz import completed: {migrationResult.FilesProcessed} files imported.",
                BytesExtracted = migrationResult.BytesProcessed,
                FilesExtracted = migrationResult.FilesProcessed,
                RegistryStats = regStats,
                Duration = sw.Elapsed,
                Warnings = warnings,
                AclItemsProcessed = aclItemsProcessed,
                ProfileRegistered = profileRegistered,
                KnownFoldersAligned = knownFoldersAligned,
                HiveValidationPassed = hiveValidationPassed
            };
        }
        catch (OperationCanceledException)
        {
            return new TranswizImportResult
            {
                Success = false,
                Message = "Import cancelled.",
                Duration = sw.Elapsed
            };
        }
        finally
        {
            _progressCallbackRef = null;
            _gate.Release();
            await CleanupStagingAsync(stagingDir).ConfigureAwait(false);
        }
    }

    public void Dispose()
    {
        if (_disposed)
        {
            return;
        }
        _disposed = true;
        _gate.Dispose();
    }

    // =====================================================================
    // Registry SID Translation (native C++)
    // =====================================================================

    /// <summary>
    /// Locate NTUSER.DAT in the staging directory and run SID translation
    /// through the native TranswizEngine.
    /// </summary>
    private async Task<RegistryMigrationStats?> TranslateRegistrySidsAsync(
        string stagingDir,
        TranswizArchiveInfo archiveInfo,
        TranswizImportOptions options,
        IProgress<OperationProgress>? progress,
        CancellationToken cancellationToken)
    {
        // Look for NTUSER.DAT in the staging root or common subdirectories
        string? hivePath = FindNtuserDat(stagingDir);
        if (hivePath is null)
        {
            Debug.WriteLine("[TranswizImport] NTUSER.DAT not found in staging — skipping SID translation");
            return null;
        }

        string sourceSid = archiveInfo.SourceSid;
        if (string.IsNullOrWhiteSpace(sourceSid))
        {
            Debug.WriteLine("[TranswizImport] Source SID unknown — skipping SID translation");
            return null;
        }

        // Resolve the target user's SID
        string? targetSid = ResolveUserSid(options.TargetUsername);
        if (targetSid is null)
        {
            Debug.WriteLine($"[TranswizImport] Cannot resolve SID for '{options.TargetUsername}' — skipping");
            return null;
        }

        return await Task.Run(() =>
        {
            cancellationToken.ThrowIfCancellationRequested();

            IntPtr engine = RegistryMigrationNativeMethods.TranswizEngine_Create();
            if (engine == IntPtr.Zero)
            {
                return null;
            }

            try
            {
                // IDE0039: local function instead of lambda to avoid delegate allocation
                void RegCallback(int pct, ulong keys, string key)
                {
                    if (!ShouldThrottleProgress())
                    {
                        ReportProgress(progress, MigrationPhase.CopyingRegistry,
                            55 + pct / 10, // 55 → 65% band
                            key ?? string.Empty);
                    }
                }
                TranswizProgressCallback regCallback = RegCallback;

                int rc = RegistryMigrationNativeMethods.TranswizEngine_MigrateHive(
                    engine, hivePath, sourceSid, targetSid,
                    regCallback, out var nativeStats);

                if (rc == 0)
                {
                    return null;
                }

                return new RegistryMigrationStats
                {
                    KeysProcessed = (long)nativeStats.KeysProcessed,
                    ValuesScanned = (long)nativeStats.ValuesScanned,
                    ValuesReplaced = (long)nativeStats.ValuesReplaced,
                    BinaryValuesScanned = (long)nativeStats.BinaryValuesScanned,
                    BinaryValuesReplaced = (long)nativeStats.BinaryValuesReplaced,
                    AclsUpdated = (long)nativeStats.AclsUpdated,
                    Errors = (long)nativeStats.Errors
                };
            }
            finally
            {
                if (RegistryMigrationNativeMethods.TranswizEngine_IsMounted(engine) != 0)
                {
                    _ = RegistryMigrationNativeMethods.TranswizEngine_UnmountHive(engine);
                }
                RegistryMigrationNativeMethods.TranswizEngine_Destroy(engine);
            }
        }, cancellationToken).ConfigureAwait(false);
    }

    // =====================================================================
    // Progress Helpers
    // =====================================================================

    /// <summary>
    /// Creates a native callback delegate that throttles UI updates to ≤20 Hz.
    /// </summary>
    private TranswizProgressCallback CreateThrottledCallback(
        IProgress<OperationProgress>? progress)
    {
        // Return a delegate that captures only the progress reporter.
        // The delegate instance is stored in _progressCallbackRef to prevent GC.
        return (percent, filesExtracted, currentFile) =>
        {
            if (ShouldThrottleProgress() && percent < 100)
            {
                return;
            }
            _lastProgressTicks = Stopwatch.GetTimestamp();

            progress?.Report(new OperationProgress
            {
                Phase = MigrationPhase.Decompressing,
                PercentComplete = percent,
                FilesProcessed = (int)Math.Min(filesExtracted, int.MaxValue),
                CurrentItem = currentFile ?? string.Empty
            });
        };
    }

    private bool ShouldThrottleProgress()
    {
        long currentTicks = Stopwatch.GetTimestamp();
        long elapsedMs = (currentTicks - _lastProgressTicks) * 1000 / Stopwatch.Frequency;
        return elapsedMs < ProgressThrottleMs;
    }

    private static void ReportProgress(
        IProgress<OperationProgress>? progress,
        MigrationPhase phase,
        int percent,
        string item)
    {
        progress?.Report(new OperationProgress
        {
            Phase = phase,
            PercentComplete = percent,
            CurrentItem = item
        });
    }

    // =====================================================================
    // File & SID Helpers
    // =====================================================================

    /// <summary>
    /// Search for NTUSER.DAT in known locations within the staging directory.
    /// </summary>
    private static string? FindNtuserDat(string stagingDir)
    {
        // Direct match (Transwiz places it at the root)
        string direct = Path.Combine(stagingDir, "NTUSER.DAT");
        if (File.Exists(direct))
        {
            return direct;
        }

        // Some exports nest inside a username subfolder
        try
        {
            foreach (string dir in Directory.EnumerateDirectories(stagingDir))
            {
                string nested = Path.Combine(dir, "NTUSER.DAT");
                if (File.Exists(nested))
                {
                    return nested;
                }
            }
        }
        catch (IOException) { }
        catch (UnauthorizedAccessException) { }

        return null;
    }

    /// <summary>
    /// Resolve a username to its SID using LookupAccountNameW via native interop.
    /// </summary>
    private static string? ResolveUserSid(string username)
    {
        try
        {
            var account = new System.Security.Principal.NTAccount(username);
            var sid = (System.Security.Principal.SecurityIdentifier)
                account.Translate(typeof(System.Security.Principal.SecurityIdentifier));
            return sid.Value;
        }
        catch (System.Security.Principal.IdentityNotMappedException)
        {
            return null;
        }
    }

    /// <summary>
    /// Resolve a username to its profile folder path (e.g. C:\Users\&lt;username&gt;).
    /// </summary>
    private static string? ResolveProfilePath(string username)
    {
        try
        {
            string usersRoot = Path.GetDirectoryName(
                Environment.GetFolderPath(Environment.SpecialFolder.UserProfile))!;
            string candidate = Path.Combine(usersRoot, username);
            return Directory.Exists(candidate) ? candidate : null;
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[TranswizImport] ResolveProfilePath failed for '{username}': {ex.Message}");
            return null;
        }
    }

    // =====================================================================
    // Staging Cleanup
    // =====================================================================

    /// <summary>
    /// Delete a staging directory with retry logic for locked files.
    /// </summary>
    private static async Task CleanupStagingAsync(string stagingDir)
    {
        for (int attempt = 0; attempt < StagingCleanupRetries; attempt++)
        {
            try
            {
                if (Directory.Exists(stagingDir))
                {
                    Directory.Delete(stagingDir, recursive: true);
                }
                return;
            }
            catch (IOException) when (attempt < StagingCleanupRetries - 1)
            {
                // Antivirus or indexer may hold a file briefly
                await Task.Delay(StagingCleanupDelayMs * (attempt + 1)).ConfigureAwait(false);
            }
            catch (UnauthorizedAccessException) when (attempt < StagingCleanupRetries - 1)
            {
                await Task.Delay(StagingCleanupDelayMs * (attempt + 1)).ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"[TranswizImport] Staging cleanup failed: {ex.Message}");
                return;
            }
        }
    }

    /// <summary>
    /// Purge staging directories from previous crashes that are older than 4 hours.
    /// Intended to be called via <c>Task.Run</c> from the constructor.
    /// </summary>
    private static void PurgeStaleStaging()
    {
        try
        {
            if (!Directory.Exists(_stagingRootDir))
            {
                return;
            }

            foreach (string dir in Directory.EnumerateDirectories(_stagingRootDir))
            {
                try
                {
                    var created = Directory.GetCreationTimeUtc(dir);
                    if (DateTime.UtcNow - created > _staleStagingThreshold)
                    {
                        Directory.Delete(dir, recursive: true);
                        Debug.WriteLine($"[TranswizImport] Purged stale staging: {dir}");
                    }
                }
                catch (Exception ex)
                {
                    Debug.WriteLine($"[TranswizImport] Purge failed for {dir}: {ex.Message}");
                }
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[TranswizImport] PurgeStaleStaging failed: {ex.Message}");
        }
    }

    // =====================================================================
    // Helpers
    // =====================================================================

    private static TranswizImportResult Fail(string message, Stopwatch sw)
    {
        return new TranswizImportResult
        {
            Success = false,
            Message = message,
            Duration = sw.Elapsed
        };
    }

    private void ThrowIfDisposed() => ObjectDisposedException.ThrowIf(_disposed, this);
}

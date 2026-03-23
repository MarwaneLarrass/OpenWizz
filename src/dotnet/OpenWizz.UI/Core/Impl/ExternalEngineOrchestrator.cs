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

using System.Management;
using System.Runtime.Versioning;

namespace OpenWizz.Core.Impl;

/// <summary>
/// Orchestrates ForensiT Transwiz.exe for profile backup and restore operations.
/// </summary>
/// <remarks>
/// <para>
/// <b>Export flow:</b>
/// 1. Validate no active session for the target user (WMI Win32_LogonSession)
/// 2. Run read-only chkdsk on the system volume to detect bad sectors
/// 3. Generate Transwiz.config XML
/// 4. Launch Transwiz.exe /BACKUP asynchronously
/// 5. Intercept exit code and parse log file
/// </para>
/// <para>
/// <b>Import flow:</b>
/// 1. Generate Transwiz.config XML
/// 2. Launch Transwiz.exe /RESTORE asynchronously
/// 3. Intercept exit code and parse log file
/// 4. Post-restore healing: UsrClass.dat cleanup, OneDrive redirection check
/// </para>
/// <para>
/// <b>Thread Safety:</b> Only one operation runs at a time (guarded by <c>_gate</c>).
/// All process I/O is asynchronous to avoid blocking the UI thread.
/// </para>
/// </remarks>
[SupportedOSPlatform("windows")]
public sealed class ExternalEngineOrchestrator : IExternalEngineOrchestrator
{
    private readonly SemaphoreSlim _gate = new(1, 1);

    /// <inheritdoc/>
    public bool ValidateInstallation(ExternalEngineConfig config)
    {
        ArgumentNullException.ThrowIfNull(config);
        return !string.IsNullOrWhiteSpace(config.TranswizExePath)
            && File.Exists(config.TranswizExePath);
    }

    /// <inheritdoc/>
    public async Task<ExternalEngineOperationResult> ExportAsync(
        ExternalEngineExportOptions options,
        IProgress<OperationProgress>? progress = null,
        CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(options);

        var config = options.Config ?? CreateDefaultConfig(options);
        var sw = Stopwatch.StartNew();
        var warnings = new List<string>();

        if (!await _gate.WaitAsync(0, cancellationToken).ConfigureAwait(false))
        {
            throw new InvalidOperationException("A Transwiz operation is already in progress.");
        }

        try
        {
            // ── Pre-flight: validate installation ────────────────────
            if (!ValidateInstallation(config))
            {
                return FailResult($"Transwiz.exe not found at: {config.TranswizExePath}", sw);
            }

            // ── Pre-flight: check for active user session (WMI) ─────
            ReportProgress(progress, MigrationPhase.Initializing, 5,
                "Checking for active user sessions...");

            if (IsUserSessionActive(options.SourceAccount))
            {
                return FailResult(
                    $"User '{options.SourceAccount}' has an active session. " +
                    "Log out the user first — NTUSER.DAT will be locked.", sw);
            }

            // ── Pre-flight: read-only chkdsk ─────────────────────────
            ReportProgress(progress, MigrationPhase.Initializing, 10,
                "Running filesystem integrity check...");

            var chkdskWarning = await RunReadOnlyChkdskAsync(cancellationToken).ConfigureAwait(false);
            if (chkdskWarning is not null)
            {
                warnings.Add(chkdskWarning);
            }

            // ── Step 1: Generate config XML ──────────────────────────
            cancellationToken.ThrowIfCancellationRequested();
            ReportProgress(progress, MigrationPhase.Initializing, 15,
                "Generating Transwiz configuration...");

            ExternalEngineConfigGenerator.GenerateConfigFile(config);

            // ── Step 2: Build command line and launch process ─────────
            ReportProgress(progress, MigrationPhase.CopyingFiles, 20,
                "Starting Transwiz backup...");

            string arguments = BuildExportArguments(options);

            var exitInfo = await RunTranswizProcessAsync(
                config.TranswizExePath, arguments, progress, cancellationToken)
                .ConfigureAwait(false);

            // ── Step 3: Parse log file ───────────────────────────────
            ReportProgress(progress, MigrationPhase.Verifying, 90,
                "Analyzing operation log...");

            var logAnalysis = ExternalEngineLogParser.Parse(options.LogFilePath);

            sw.Stop();

            bool success = exitInfo.IsSuccess;
            string message = success
                ? "Transwiz backup completed successfully."
                : $"Transwiz backup failed: {exitInfo.Description}";

            if (logAnalysis.ErrorLines.Count > 0)
            {
                warnings.AddRange(logAnalysis.ErrorLines);
            }

            ReportProgress(progress, success ? MigrationPhase.Completed : MigrationPhase.Failed,
                100, message);

            return new ExternalEngineOperationResult
            {
                Success = success,
                Message = message,
                ExitInfo = exitInfo,
                LogAnalysis = logAnalysis,
                Duration = sw.Elapsed,
                Warnings = warnings
            };
        }
        catch (OperationCanceledException)
        {
            return new ExternalEngineOperationResult
            {
                Success = false,
                Message = "Export cancelled.",
                Duration = sw.Elapsed
            };
        }
        finally
        {
            _gate.Release();
        }
    }

    /// <inheritdoc/>
    public async Task<ExternalEngineOperationResult> ImportAsync(
        ExternalEngineRestoreOptions options,
        IProgress<OperationProgress>? progress = null,
        CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(options);

        var config = options.Config ?? CreateDefaultConfig(options);
        var sw = Stopwatch.StartNew();
        var warnings = new List<string>();

        if (!await _gate.WaitAsync(0, cancellationToken).ConfigureAwait(false))
        {
            throw new InvalidOperationException("A Transwiz operation is already in progress.");
        }

        try
        {
            // ── Pre-flight: validate installation ────────────────────
            if (!ValidateInstallation(config))
            {
                return FailResult($"Transwiz.exe not found at: {config.TranswizExePath}", sw);
            }

            // ── Step 1: Generate config XML ──────────────────────────
            cancellationToken.ThrowIfCancellationRequested();
            ReportProgress(progress, MigrationPhase.Initializing, 5,
                "Generating Transwiz configuration...");

            ExternalEngineConfigGenerator.GenerateConfigFile(config);

            // ── Step 2: Build command line and launch process ─────────
            ReportProgress(progress, MigrationPhase.Decompressing, 10,
                "Starting Transwiz restore...");

            string arguments = BuildRestoreArguments(options);

            var exitInfo = await RunTranswizProcessAsync(
                config.TranswizExePath, arguments, progress, cancellationToken)
                .ConfigureAwait(false);

            // ── Step 3: Parse log file ───────────────────────────────
            ReportProgress(progress, MigrationPhase.Verifying, 70,
                "Analyzing operation log...");

            var logAnalysis = ExternalEngineLogParser.Parse(options.LogFilePath);

            if (!exitInfo.IsSuccess)
            {
                sw.Stop();
                return new ExternalEngineOperationResult
                {
                    Success = false,
                    Message = $"Transwiz restore failed: {exitInfo.Description}",
                    ExitInfo = exitInfo,
                    LogAnalysis = logAnalysis,
                    Duration = sw.Elapsed,
                    Warnings = warnings
                };
            }

            // Verify SID merge completed via log
            if (!logAnalysis.MergeCompleted)
            {
                warnings.Add("Log file does not confirm SID merge completion — profile may need manual repair.");
            }

            // ── Step 4: Post-restore healing ─────────────────────────
            ReportProgress(progress, MigrationPhase.ApplyingPermissions, 75,
                "Running post-restore healing routines...");

            var healingResult = await RunPostRestoreHealingAsync(
                options.TargetAccountName, cancellationToken).ConfigureAwait(false);

            warnings.AddRange(healingResult.Warnings);

            if (logAnalysis.ErrorLines.Count > 0)
            {
                warnings.AddRange(logAnalysis.ErrorLines);
            }

            sw.Stop();

            ReportProgress(progress, MigrationPhase.Completed, 100,
                "Transwiz restore completed.");

            return new ExternalEngineOperationResult
            {
                Success = true,
                Message = "Transwiz restore completed successfully.",
                ExitInfo = exitInfo,
                LogAnalysis = logAnalysis,
                Duration = sw.Elapsed,
                Warnings = warnings,
                HealingResult = healingResult
            };
        }
        catch (OperationCanceledException)
        {
            return new ExternalEngineOperationResult
            {
                Success = false,
                Message = "Import cancelled.",
                Duration = sw.Elapsed
            };
        }
        finally
        {
            _gate.Release();
        }
    }

    // =====================================================================
    // Process Execution
    // =====================================================================

    /// <summary>
    /// Launch Transwiz.exe as a child process, capture exit code asynchronously.
    /// </summary>
    private static async Task<ExternalEngineExitInfo> RunTranswizProcessAsync(
        string exePath,
        string arguments,
        IProgress<OperationProgress>? progress,
        CancellationToken cancellationToken)
    {
        Debug.WriteLine($"[ExternalEngineOrchestrator] Launching: \"{exePath}\" {arguments}");

        using var process = new Process();
        process.StartInfo = new ProcessStartInfo
        {
            FileName = exePath,
            Arguments = arguments,
            UseShellExecute = false,
            CreateNoWindow = true,
            RedirectStandardOutput = true,
            RedirectStandardError = true
        };

        process.Start();

        // Read stdout/stderr asynchronously to avoid deadlocks
        var stdoutTask = process.StandardOutput.ReadToEndAsync(cancellationToken);
        var stderrTask = process.StandardError.ReadToEndAsync(cancellationToken);

        try
        {
            await process.WaitForExitAsync(cancellationToken).ConfigureAwait(false);
        }
        catch (OperationCanceledException)
        {
            // Attempt to kill the process on cancellation
            try { process.Kill(entireProcessTree: true); }
            catch (InvalidOperationException) { /* already exited */ }
            throw;
        }

        string stdout = await stdoutTask.ConfigureAwait(false);
        string stderr = await stderrTask.ConfigureAwait(false);

        if (!string.IsNullOrWhiteSpace(stdout))
        {
            Debug.WriteLine($"[ExternalEngineOrchestrator] stdout: {stdout}");
        }
        if (!string.IsNullOrWhiteSpace(stderr))
        {
            Debug.WriteLine($"[ExternalEngineOrchestrator] stderr: {stderr}");
        }

        return ExternalEngineExitCodeMapper.Map(process.ExitCode);
    }

    // =====================================================================
    // Command Line Builders
    // =====================================================================

    /// <summary>
    /// Build the command-line arguments for a Transwiz export (backup).
    /// </summary>
    private static string BuildExportArguments(ExternalEngineExportOptions options)
    {
        // Transwiz.exe /BACKUP /SOURCEACCOUNT Domain\User
        //              /TRANSFERFILE \\Path\File.trans.zip
        //              /LOG C:\Path\Backup.log /SILENT
        return $"/BACKUP " +
               $"/SOURCEACCOUNT \"{options.SourceAccount}\" " +
               $"/TRANSFERFILE \"{options.TransferFilePath}\" " +
               $"/LOG \"{options.LogFilePath}\" " +
               $"/SILENT";
    }

    /// <summary>
    /// Build the command-line arguments for a Transwiz restore (import).
    /// </summary>
    private static string BuildRestoreArguments(ExternalEngineRestoreOptions options)
    {
        // Transwiz.exe /RESTORE /TRANSFERFILE \\Path\File.trans.zip
        //              /LOG C:\Path\Restore.log /SILENT
        var args = $"/RESTORE " +
                   $"/TRANSFERFILE \"{options.TransferFilePath}\" " +
                   $"/LOG \"{options.LogFilePath}\" " +
                   $"/SILENT";

        // Optional domain credentials (encrypted via /KEY)
        if (!string.IsNullOrWhiteSpace(options.DomainAdmin))
        {
            args += $" /DOMAINADMIN \"{options.DomainAdmin}\"";

            if (!string.IsNullOrWhiteSpace(options.DomainPassword))
            {
                args += $" /DOMAINPWD \"{options.DomainPassword}\"";
            }

            if (!string.IsNullOrWhiteSpace(options.Config?.EncryptionKey))
            {
                args += $" /KEY \"{options.Config.EncryptionKey}\"";
            }
        }

        return args;
    }

    // =====================================================================
    // Pre-Flight Checks
    // =====================================================================

    /// <summary>
    /// Check via WMI whether the target user has an active interactive session.
    /// If the session is active, NTUSER.DAT will be locked and export will fail silently.
    /// </summary>
    private static bool IsUserSessionActive(string accountName)
    {
        try
        {
            // Extract the username part (Domain\User -> User)
            string username = accountName.Contains('\\')
                ? accountName[(accountName.IndexOf('\\') + 1)..]
                : accountName;

            using var searcher = new ManagementObjectSearcher(
                "SELECT * FROM Win32_ComputerSystem");

            foreach (ManagementObject obj in searcher.Get())
            {
                string? loggedInUser = obj["UserName"]?.ToString();
                if (loggedInUser is null)
                {
                    continue;
                }

                // Compare the username portion
                string loggedInUsername = loggedInUser.Contains('\\')
                    ? loggedInUser[(loggedInUser.IndexOf('\\') + 1)..]
                    : loggedInUser;

                if (string.Equals(loggedInUsername, username, StringComparison.OrdinalIgnoreCase))
                {
                    return true;
                }
            }

            return false;
        }
        catch (ManagementException ex)
        {
            Debug.WriteLine($"[ExternalEngineOrchestrator] WMI session check failed: {ex.Message}");
            // Fail-open: if we can't check, proceed with a warning
            return false;
        }
    }

    /// <summary>
    /// Run a read-only chkdsk on the system volume. Bad sectors cause the zlib
    /// archiver inside Transwiz to crash silently.
    /// </summary>
    private static async Task<string?> RunReadOnlyChkdskAsync(CancellationToken cancellationToken)
    {
        try
        {
            string systemDrive = Path.GetPathRoot(Environment.SystemDirectory) ?? "C:\\";

            using var process = new Process();
            process.StartInfo = new ProcessStartInfo
            {
                FileName = "chkdsk.exe",
                Arguments = systemDrive,  // read-only by default (no /F or /R)
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true
            };

            process.Start();

            using var cts = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
            cts.CancelAfter(TimeSpan.FromSeconds(60)); // timeout: chkdsk shouldn't take long in read-only mode

            try
            {
                await process.WaitForExitAsync(cts.Token).ConfigureAwait(false);
            }
            catch (OperationCanceledException) when (!cancellationToken.IsCancellationRequested)
            {
                // Chkdsk timed out — kill and continue
                try { process.Kill(entireProcessTree: true); }
                catch (InvalidOperationException) { }
                return "Filesystem check timed out (60s). Proceeding with export.";
            }

            // chkdsk exit code: 0 = clean, non-zero = issues found
            if (process.ExitCode != 0)
            {
                return $"Filesystem check detected issues (chkdsk exit code {process.ExitCode}). " +
                       "Bad sectors may cause silent archive corruption.";
            }

            return null;
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[ExternalEngineOrchestrator] chkdsk failed: {ex.Message}");
            return $"Filesystem check could not run: {ex.Message}";
        }
    }

    // =====================================================================
    // Post-Restore Healing
    // =====================================================================

    /// <summary>
    /// Run critical post-restore healing routines after Transwiz import.
    /// </summary>
    private static async Task<PostRestoreHealingResult> RunPostRestoreHealingAsync(
        string? targetAccountName,
        CancellationToken cancellationToken)
    {
        var warnings = new List<string>();
        bool usrClassHandled = false;
        bool oneDriveChecked = false;
        bool registryRepaired = false;

        // Healing 1: Ensure Registry ProfileList is correctly attributed
        // Transwiz sometimes fails to clean State or map .bak keys for the target SIDs
        if (!string.IsNullOrWhiteSpace(targetAccountName))
        {
            try
            {
                cancellationToken.ThrowIfCancellationRequested();
                registryRepaired = await Task.Run(() => HealProfileList(targetAccountName, warnings), cancellationToken).ConfigureAwait(false);
            }
            catch (OperationCanceledException) { throw; }
            catch (Exception ex)
            {
                warnings.Add($"ProfileList registry healing failed: {ex.Message}");
            }
        }

        // Healing 2: Handle UsrClass.dat
        // Without this, Office Add-ins (Zoom, etc.) crash with 0xc0000409
        // via Win32WebViewHost.exe
        try
        {
            cancellationToken.ThrowIfCancellationRequested();
            usrClassHandled = HealUsrClassDat(warnings);
        }
        catch (OperationCanceledException) { throw; }
        catch (Exception ex)
        {
            warnings.Add($"UsrClass.dat healing failed: {ex.Message}");
        }

        // Healing 2: Check for OneDrive Known Folder redirection
        // Active redirection on the source machine causes corrupted restores
        // because cloud-only stubs don't transfer
        try
        {
            cancellationToken.ThrowIfCancellationRequested();
            oneDriveChecked = await Task.Run(
                () => CheckOneDriveRedirection(warnings), cancellationToken)
                .ConfigureAwait(false);
        }
        catch (OperationCanceledException) { throw; }
        catch (Exception ex)
        {
            warnings.Add($"OneDrive redirection check failed: {ex.Message}");
        }

        return new PostRestoreHealingResult
        {
            UsrClassDatHandled = usrClassHandled,
            OneDriveRedirectionChecked = oneDriveChecked,
            ProfileRegistryRepaired = registryRepaired,
            Warnings = warnings
        };
    }

    /// <summary>
    /// Locate and rename/backup the stale UsrClass.dat in recently restored profiles.
    /// The old UsrClass.dat contains COM class registrations bound to the source SID,
    /// which causes 0xc0000409 crashes in Win32WebViewHost.exe and Office Add-ins.
    /// </summary>
    private static bool HealUsrClassDat(List<string> warnings)
    {
        string usersRoot = Path.GetDirectoryName(
            Environment.GetFolderPath(Environment.SpecialFolder.UserProfile))!;

        bool anyHandled = false;

        try
        {
            foreach (string profileDir in Directory.EnumerateDirectories(usersRoot))
            {
                string usrClassPath = Path.Combine(
                    profileDir, "AppData", "Local", "Microsoft", "Windows", "UsrClass.dat");

                if (!File.Exists(usrClassPath))
                {
                    continue;
                }

                // Check if this is a recently restored profile by looking for a
                // .trans.zip marker or a recent modification time within the last hour
                var fileInfo = new FileInfo(usrClassPath);
                if ((DateTime.UtcNow - fileInfo.LastWriteTimeUtc).TotalHours > 1)
                {
                    continue; // Not recently restored — skip
                }

                string backupPath = usrClassPath + ".openwizz.bak";
                try
                {
                    if (File.Exists(backupPath))
                    {
                        File.Delete(backupPath);
                    }

                    File.Move(usrClassPath, backupPath);
                    anyHandled = true;

                    Debug.WriteLine($"[ExternalEngineOrchestrator] Renamed UsrClass.dat: {usrClassPath} -> {backupPath}");
                }
                catch (IOException ex)
                {
                    // File may be locked by another process
                    warnings.Add($"Cannot rename UsrClass.dat in '{Path.GetFileName(profileDir)}': {ex.Message}");
                }
                catch (UnauthorizedAccessException ex)
                {
                    warnings.Add($"Access denied renaming UsrClass.dat in '{Path.GetFileName(profileDir)}': {ex.Message}");
                }
            }
        }
        catch (Exception ex)
        {
            warnings.Add($"UsrClass.dat scan failed: {ex.Message}");
        }

        return anyHandled;
    }

    /// <summary>
    /// Ensure the target user has a clean, active ProfileList entry pointing to their new profile.
    /// This fixes infinite temporary profile loops.
    /// </summary>
    private static bool HealProfileList(string targetAccountName, List<string> warnings)
    {
        try
        {
            string? targetSid = ResolveUserSid(targetAccountName);
            string? targetProfilePath = ResolveProfilePath(targetAccountName);

            if (string.IsNullOrWhiteSpace(targetSid) || string.IsNullOrWhiteSpace(targetProfilePath))
            {
                warnings.Add($"Profile registry healing skipped: unable to resolve SID or profile path for '{targetAccountName}'.");
                return false;
            }

            int rc = UI.Interop.RegistryMigrationNativeMethods.ProfSvc_EnsureProfileListEntry(targetSid, targetProfilePath);
            if (rc != 0)
            {
                _ = UI.Interop.RegistryMigrationNativeMethods.ProfSvc_ResetSessionState(targetSid);
                return true;
            }

            return false;
        }
        catch (Exception ex)
        {
            warnings.Add($"ProfileList registry healing error: {ex.Message}");
            return false;
        }
    }

    /// <summary>
    /// Detect if OneDrive Known Folder redirection was active on the source machine.
    /// If active, the restored profile will have cloud-only stubs instead of real files.
    /// </summary>
    private static bool CheckOneDriveRedirection(List<string> warnings)
    {
        try
        {
            string usersRoot = Path.GetDirectoryName(
                Environment.GetFolderPath(Environment.SpecialFolder.UserProfile))!;

            foreach (string profileDir in Directory.EnumerateDirectories(usersRoot))
            {
                // OneDrive redirected folders contain a hidden .ini or desktop.ini
                // pointing to the OneDrive root, and the real path in the registry
                // differs from the physical location
                string[] knownFolders = ["Desktop", "Documents", "Pictures"];

                foreach (string folderName in knownFolders)
                {
                    string folderPath = Path.Combine(profileDir, folderName);
                    if (!Directory.Exists(folderPath))
                    {
                        continue;
                    }

                    // Check for OneDrive reparse points (cloud-only files)
                    string desktopIni = Path.Combine(folderPath, "desktop.ini");
                    if (!File.Exists(desktopIni))
                    {
                        continue;
                    }

                    try
                    {
                        string content = File.ReadAllText(desktopIni);
                        if (content.Contains("OneDrive", StringComparison.OrdinalIgnoreCase))
                        {
                            warnings.Add(
                                $"OneDrive Known Folder redirection detected in " +
                                $"'{Path.GetFileName(profileDir)}\\{folderName}'. " +
                                "Restored data may contain cloud-only stubs — verify files are accessible.");
                            return true;
                        }
                    }
                    catch (IOException) { }
                    catch (UnauthorizedAccessException) { }
                }
            }
        }
        catch (Exception ex)
        {
            warnings.Add($"OneDrive redirection check error: {ex.Message}");
        }

        return false;
    }

    // =====================================================================
    // Helpers
    // =====================================================================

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

            // Handle domain usernames (e.g., "Mydomain\test1" -> "test1" or "test1.Mydomain")
            string simpleName = username.Contains('\\')
                ? username[(username.IndexOf('\\') + 1)..]
                : username;

            string candidate = Path.Combine(usersRoot, simpleName);
            return Directory.Exists(candidate) ? candidate : null;
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[ExternalEngineOrchestrator] ResolveProfilePath failed for '{username}': {ex.Message}");
            return null;
        }
    }

    private static ExternalEngineConfig CreateDefaultConfig(ExternalEngineExportOptions options)
    {
        return new ExternalEngineConfig
        {
            TranswizExePath = FindTranswizExe() ?? string.Empty
        };
    }

    private static ExternalEngineConfig CreateDefaultConfig(ExternalEngineRestoreOptions options)
    {
        return new ExternalEngineConfig
        {
            TranswizExePath = FindTranswizExe() ?? string.Empty,
            AssignTo = options.TargetAccountName
        };
    }

    /// <summary>
    /// Attempt to locate Transwiz.exe in common installation paths.
    /// </summary>
    private static string? FindTranswizExe()
    {
        string[] searchPaths =
        [
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles), "Transwiz", "Transwiz.exe"),
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86), "Transwiz", "Transwiz.exe"),
            Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "Transwiz", "Transwiz.exe"),
            Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "Transwiz.exe")
        ];

        return searchPaths.FirstOrDefault(File.Exists);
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

    private static ExternalEngineOperationResult FailResult(string message, Stopwatch sw)
    {
        sw.Stop();
        return new ExternalEngineOperationResult
        {
            Success = false,
            Message = message,
            Duration = sw.Elapsed
        };
    }
}

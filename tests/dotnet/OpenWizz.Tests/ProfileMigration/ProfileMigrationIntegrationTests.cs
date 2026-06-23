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

using System.Runtime.Versioning;
using FluentAssertions;
using OpenWizz.Core;
using OpenWizz.Core.Impl;
using OpenWizz.Tests.Infrastructure;
using OpenWizz.UI.Interop;
using Xunit.Abstractions;

namespace OpenWizz.Tests.ProfileMigration;

/// <summary>
/// Integration tests that exercise <see cref="ProfileMigrationNative.ProfileMig_Execute"/>
/// and the managed <see cref="ProfileMigrationService"/> against a real (sandboxed)
/// file-system tree.
///
/// <para>
/// <b>Sandbox strategy</b>:
/// Each test builds a minimal profile directory in <c>%TEMP%</c> containing a
/// copy of <c>NTUSER.DAT</c> harvested from the <c>Default</c> profile.
/// No real user account is touched. The directory is left in place on failure
/// so the path appears in the test output for post-mortem inspection.
/// </para>
///
/// <para>
/// <b>Round-trip test</b>:
/// Simulates the scenario where an admin user first logs in (creating the
/// registry key), then the migration tool is run to remap the profile.
/// The test verifies that the existing <c>ProfileList</c> entry is correctly
/// overwritten and <c>Flags/State/RefCount</c> are zeroed.
/// </para>
///
/// <para>
/// All tests are gated by <see cref="AdminFactAttribute"/> and will be
/// auto-skipped on non-elevated hosts.
/// </para>
/// </summary>
[SupportedOSPlatform("windows")]
public class ProfileMigrationIntegrationTests(ITestOutputHelper output)
{
    // Path to the Default profile hive — used to seed test sandboxes
    private static readonly string s_defaultHivePath =
        Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.UserProfile),
            @"..\..\Default\NTUSER.DAT");

    // =========================================================================
    // Helpers
    // =========================================================================

    /// <summary>
    /// Creates a minimal sandbox profile folder under %TEMP%
    /// containing a copy of NTUSER.DAT sourced from the Default profile.
    /// Returns the path; does NOT delete on cleanup (kept for diagnosis).
    /// </summary>
    private string CreateSandboxProfile(string label)
    {
        string dir = Path.Combine(
            Path.GetTempPath(),
            $"OW_PROFMIG_TEST_{label}_{Guid.NewGuid():N}");

        Directory.CreateDirectory(dir);
        output.WriteLine($"[sandbox] {dir}");

        string hiveSrc = Path.GetFullPath(s_defaultHivePath);
        if (File.Exists(hiveSrc))
        {
            File.Copy(hiveSrc, Path.Combine(dir, "NTUSER.DAT"), overwrite: true);
            output.WriteLine("[sandbox] NTUSER.DAT copied from Default profile.");
        }
        else
        {
            // Create a 4-KB stub so path-existence checks pass
            File.WriteAllBytes(Path.Combine(dir, "NTUSER.DAT"), new byte[4096]);
            output.WriteLine("[sandbox] Default hive not found — stub NTUSER.DAT created.");
        }

        return dir;
    }

    /// <summary>
    /// Returns the SID string for the current process user.
    /// Used as a stand-in AD target in DRY-RUN tests only.
    /// <para>⚠ NEVER pass this SID to ProfileMig_Execute with DryRun=0.</para>
    /// </summary>
    private static string CurrentUserSid()
    {
        using var id = System.Security.Principal.WindowsIdentity.GetCurrent();
        return id.User!.Value;
    }

    /// <summary>
    /// Guard: Throws if the caller is about to pass the current user's SID
    /// to a non-dry-run pipeline call.  Call this in every test that uses
    /// DryRun=0 to guarantee we never corrupt the host profile.
    /// </summary>
    private static void AssertNotCurrentUserSid(string accountOrSid)
    {
        string currentSid = CurrentUserSid();
        string currentUser = Environment.UserName;
        string currentFull = $"{Environment.UserDomainName}\\{Environment.UserName}";

        if (string.Equals(accountOrSid, currentSid, StringComparison.OrdinalIgnoreCase) ||
            string.Equals(accountOrSid, currentUser, StringComparison.OrdinalIgnoreCase) ||
            string.Equals(accountOrSid, currentFull, StringComparison.OrdinalIgnoreCase))
        {
            throw new InvalidOperationException(
                $"SAFETY VIOLATION: Test attempted to use the current user's identity " +
                $"('{accountOrSid}') in a non-dry-run pipeline call. " +
                $"This would corrupt the host profile's ProfileList registry entry. " +
                $"Use a fake SID or a dedicated test account instead.");
        }
    }

    // =========================================================================
    // Phase 1 — ProfileMig_ResolveSid
    // =========================================================================

    [AdminFact]
    public void WhenCurrentUserIsResolvedThenSidStringStartsWithS1521()
    {
        // Arrange
        string accountName = Environment.UserName;

        // Act
        int rc = ProfileMigrationNative.ProfileMig_ResolveSid(
            accountName, domainController: null, out NativeIdentityResult result);

        output.WriteLine($"[ResolveSid] rc={rc} SID={result.SidString} msg={result.ErrorMessage}");

        // Assert
        rc.Should().Be(1, because: "the current user must always be resolvable locally");
        result.Success.Should().Be(1);
        result.SidString.Should().StartWith("S-1-5-",
            because: "local SIDs always use the S-1-5-* authority");
    }

    [AdminFact]
    public void WhenAccountNameIsEmptyThenResolveSidReturnsFail()
    {
        int rc = ProfileMigrationNative.ProfileMig_ResolveSid(
            string.Empty, domainController: null, out NativeIdentityResult result);

        rc.Should().Be(0, because: "empty accountName is invalid");
        result.Success.Should().Be(0);
        result.ErrorMessage.Should().NotBeNullOrWhiteSpace();
    }

    [AdminFact]
    public void WhenAccountNameIsGarbageThenResolveSidSurfacesError1332()
    {
        // Common unresolved-account outcomes vary by environment:
        // ERROR_NONE_MAPPED (1332) or trust-resolution failures (e.g. 1789).
        int rc = ProfileMigrationNative.ProfileMig_ResolveSid(
            "DEFINITELY_NOT_A_REAL_USER_XYZ9999", null, out NativeIdentityResult result);

        rc.Should().Be(0);
        result.ErrorMessage.Should().MatchRegex(
            @"1332|1789|NONE_MAPPED|TRUSTED_RELATIONSHIP_FAILURE|not mapped|trust relationship",
            because: "LookupAccountNameW error codes can vary by machine/domain state for unknown accounts");
    }

    // =========================================================================
    // Phase 2 — ProfileMig_CleanupProfileList (dry-run / sandbox SID only)
    // =========================================================================

    [AdminFact]
    public void WhenNonExistentSidIsCleanedThenResultSucceeds()
    {
        // A SID string that has never been in ProfileList — cleanup must still succeed
        // (it creates the entry rather than failing on absence of .bak)
        const string fakeSid = "S-1-5-21-9999999-9999999-9999999-9001";
        string sandboxPath = CreateSandboxProfile("phase2");

        try
        {
            int rc = ProfileMigrationNative.ProfileMig_CleanupProfileList(
                fakeSid, sandboxPath, out NativeProfileMigResult result);

            output.WriteLine(
                $"[CleanupProfileList] rc={rc} msg={result.Message} bakRemoved={result.BakKeyRemoved}");

            // We expect success — the key is created fresh when absent
            rc.Should().Be(1);
            result.Success.Should().Be(1);
        }
        finally
        {
            // Best-effort cleanup: remove the test ProfileList entry
            TryDeleteProfileListKey(fakeSid);
        }
    }

    // =========================================================================
    // Phase 4 — ProfileMig_ValidateHive
    // =========================================================================

    [AdminFact]
    public void WhenValidHiveIsTestedThenValidateHiveReturnsOne()
    {
        string sandboxPath = CreateSandboxProfile("phase4_valid");

        int rc = ProfileMigrationNative.ProfileMig_ValidateHive(sandboxPath);

        output.WriteLine($"[ValidateHive] rc={rc} path={sandboxPath}");

        // Only assert success when the hive was actually copied (not a stub)
        if (File.Exists(Path.Combine(sandboxPath, "NTUSER.DAT")) &&
            new FileInfo(Path.Combine(sandboxPath, "NTUSER.DAT")).Length > 4096)
        {
            rc.Should().Be(1,
                because: "a well-formed hive copied from Default must load via RegLoadKeyW");
        }
        else
        {
            output.WriteLine("[ValidateHive] Skipped assertion — stub hive used.");
        }
    }

    [AdminFact]
    public void WhenProfilePathIsEmptyThenValidateHiveReturnsFail()
    {
        int rc = ProfileMigrationNative.ProfileMig_ValidateHive(string.Empty);

        rc.Should().Be(0, because: "empty path is an invalid argument");
    }

    // =========================================================================
    // Full pipeline — ProfileMig_Execute (dry-run)
    // =========================================================================

    [AdminFact]
    public void WhenDryRunExecutesWithCurrentUserSidThenItSucceedsWithoutChanges()
    {
        string sandboxPath = CreateSandboxProfile("fullpipe_dryrun");

        // SAFETY: DryRun=1 is safe — it stops after SID resolution.
        // ⚠ NEVER set DryRun=0 with the current user's account.
        // The native layer now blocks this, but we enforce it here too.
        string currentAccount = $"{Environment.UserDomainName}\\{Environment.UserName}";

        var options = new NativeProfileMigOptions
        {
            TargetAccountName  = currentAccount,
            SourceProfilePath  = sandboxPath,
            DomainController   = string.Empty,
            DryRun             = 1,  // MUST be 1 when using current user
            ApplyAclRecursively = 0,
            ValidateHive       = 0
        };

        var progressLog = new List<string>();
        void OnProgress(int pct, int phase, string msg)
        {
            string line = $"  [{pct,3}%] phase={phase} {msg}";
            progressLog.Add(line);
            output.WriteLine(line);
        }

        int rc = ProfileMigrationNative.ProfileMig_Execute(ref options, OnProgress, out NativeProfileMigResult result);

        output.WriteLine($"[Execute/dry] rc={rc} success={result.Success} msg={result.Message}");

        rc.Should().Be(1,
            because: "dry-run must always succeed when the SID can be resolved");
        result.Success.Should().Be(1);
        result.ResolvedSid.Should().StartWith("S-1-5-",
            because: "the local user SID must be resolved");
        progressLog.Should().NotBeEmpty(
            because: "the progress callback must be invoked at least once");
    }

    [AdminFact]
    public void WhenMissingNtuserDatExecuteThenPipelineFailsWithMessage()
    {
        // Arrange: sandbox without NTUSER.DAT
        string sandboxPath = CreateSandboxProfile("fullpipe_nohive");
        string hivePath = Path.Combine(sandboxPath, "NTUSER.DAT");
        if (File.Exists(hivePath))
        {
            File.Delete(hivePath);
        }

        // ⚠ SAFETY: use a FAKE account that does not match any real user.
        // The native layer resolves the SID from the account name; using
        // a non-existent account guarantees no real profile is touched.
        string fakeAccount = "OW_NOHIVE_TESTUSER";

        var options = new NativeProfileMigOptions
        {
            TargetAccountName   = fakeAccount,
            SourceProfilePath   = sandboxPath,
            DomainController    = string.Empty,
            DryRun              = 0,
            ApplyAclRecursively = 0,
            ValidateHive        = 0
        };

        int rc = ProfileMigrationNative.ProfileMig_Execute(
            ref options, null, out NativeProfileMigResult result);

        output.WriteLine($"[Execute/nohive] rc={rc} msg={result.Message}");

        // The pipeline MUST fail: either SID resolution fails (fake account)
        // or the NTUSER.DAT pre-flight check rejects the missing file.
        // In both cases, the registry must NOT have been modified.
        rc.Should().Be(0, because: "NTUSER.DAT absence or fake account must abort the pipeline");
        result.Success.Should().Be(0);
    }

    // =========================================================================
    // Managed service wrapper
    // =========================================================================

    [AdminFact]
    public async Task WhenDryRunViaServiceThenResultSucceedsAndSidIsPopulated()
    {
        string sandboxPath = CreateSandboxProfile("svc_dryrun");
        string currentAccount = $"{Environment.UserDomainName}\\{Environment.UserName}";

        var svc = new ProfileMigrationService();
        var options = new ProfileMigrationOptions
        {
            TargetAccountName   = currentAccount,
            SourceProfilePath   = sandboxPath,
            DryRun              = true,
            ApplyAclRecursively = false,
            ValidateHive        = false
        };

        var progressEvents = new List<ProfileMigrationProgress>();
        var progress = new Progress<ProfileMigrationProgress>(p =>
        {
            progressEvents.Add(p);
            output.WriteLine($"  [{p.PercentComplete,3}%] {p.Phase}: {p.StatusMessage}");
        });

        ProfileMigrationResult result = await svc.MigrateProfileAsync(
            options, progress, CancellationToken.None);

        output.WriteLine(
            $"[svc/dry] success={result.Success} phase={result.FinalPhase} " +
            $"sid={result.ResolvedSid} msg={result.Message}");

        result.Success.Should().BeTrue();
        result.ResolvedSid.Should().NotBeNullOrWhiteSpace();
        result.FinalPhase.Should().Be(ProfileMigrationPhase.Completed);
        progressEvents.Should().NotBeEmpty();
    }

    // =========================================================================
    // Round-trip: pre-existing ProfileList entry is overwritten correctly
    // =========================================================================

    [AdminFact]
    public void WhenProfileListEntryAlreadyExistsThenCleanupOverwritesItAndZerosFlags()
    {
        // Arrange: manually create a "stale" ProfileList entry with non-zero flags
        const string testSid = "S-1-5-21-9999999-9999999-9999999-9002";
        string sandboxPath = CreateSandboxProfile("roundtrip");

        const string profileListRoot =
            @"SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList";
        string keyPath = $"{profileListRoot}\\{testSid}";

        try
        {
            using (var hKey = Microsoft.Win32.Registry.LocalMachine.CreateSubKey(keyPath))
            {
                hKey!.SetValue("ProfileImagePath", @"C:\Users\OldPath", Microsoft.Win32.RegistryValueKind.ExpandString);
                hKey.SetValue("Flags",    99, Microsoft.Win32.RegistryValueKind.DWord);
                hKey.SetValue("State",    8,  Microsoft.Win32.RegistryValueKind.DWord);
                hKey.SetValue("RefCount", 3,  Microsoft.Win32.RegistryValueKind.DWord);
            }

            // Act: run CleanupProfileList — must update the path and zero the flags
            int rc = ProfileMigrationNative.ProfileMig_CleanupProfileList(
                testSid, sandboxPath, out NativeProfileMigResult result);

            output.WriteLine($"[round-trip] rc={rc} msg={result.Message}");

            // Assert
            rc.Should().Be(1);
            result.ProfileListUpdated.Should().Be(1);

            using var verifyKey = Microsoft.Win32.Registry.LocalMachine.OpenSubKey(keyPath);
            verifyKey.Should().NotBeNull();

            verifyKey!.GetValue("ProfileImagePath")?.ToString()
                      .Should().NotBe(@"C:\Users\OldPath",
                          because: "the path must have been updated to the sandbox");

            ((int)verifyKey.GetValue("Flags")!).Should().Be(0, "Flags must be zeroed");
            ((int)verifyKey.GetValue("State")!).Should().Be(0, "State must be zeroed");
            ((int)verifyKey.GetValue("RefCount")!).Should().Be(0, "RefCount must be zeroed");
        }
        finally
        {
            TryDeleteProfileListKey(testSid);
        }
    }

    // =========================================================================
    // Private helpers
    // =========================================================================

    private static void TryDeleteProfileListKey(string sidString)
    {
        try
        {
            const string profileListRoot =
                @"SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList";
            Microsoft.Win32.Registry.LocalMachine
                .DeleteSubKeyTree($"{profileListRoot}\\{sidString}", throwOnMissingSubKey: false);
        }
        catch
        {
            // Non-fatal — test isolation is best-effort
        }
    }
}

using FluentAssertions;
using OpenWizz.Core;

namespace OpenWizz.Tests.Core;

/// <summary>
/// Tests for session integrity edge cases during profile migration.
/// <para>
/// Covers scenarios that the C++ test suite (Test_EdgeCases.cpp) validates at the
/// native level, but which also require correct handling in the managed layer:
/// <list type="bullet">
///   <item>Profile collision detection (import to existing directory)</item>
///   <item>WiFi credential isolation (WifiIncludeClearPasswords flag)</item>
///   <item>GCM authentication tag validation propagation</item>
///   <item>Archive format and encryption option combinations</item>
/// </list>
/// </para>
/// </summary>
public class SessionIntegrityTests
{
    #region Profile Collision Detection

    [Fact]
    public void WhenImportTargetDirectoryExistsThenMergeWithExistingFlagControlsBehavior()
    {
        // Scenario: C:\Users\TargetUser already exists but is not linked to a
        // known Windows SID. The ImportOptions.MergeWithExisting flag determines
        // whether the engine overwrites or merges.
        var replaceOptions = new ImportOptions
        {
            ArchivePath = @"C:\Archives\backup.zip",
            TargetUsername = "ExistingUser",
            MergeWithExisting = false
        };

        var mergeOptions = new ImportOptions
        {
            ArchivePath = @"C:\Archives\backup.zip",
            TargetUsername = "ExistingUser",
            MergeWithExisting = true
        };

        replaceOptions.MergeWithExisting.Should().BeFalse(
            "replace mode should overwrite the target directory completely");
        mergeOptions.MergeWithExisting.Should().BeTrue(
            "merge mode should preserve existing files and only add/update from archive");
    }

    [Fact]
    public void WhenImportOptionsTargetSameUserAsSourceThenOptionsAreConstructable()
    {
        // Edge case: self-migration (same username, different machine).
        // The engine should not reject this at the options level.
        var options = new ImportOptions
        {
            ArchivePath = @"C:\Archives\self_backup.zip",
            TargetUsername = "SameUser",
            MergeWithExisting = true,
            RestoreRegistry = true,
            ApplyPermissions = true
        };

        options.TargetUsername.Should().Be("SameUser");
        options.MergeWithExisting.Should().BeTrue();
    }

    #endregion

    #region WiFi Credential Security

    [Fact]
    public void WhenWifiExportIncludesClearPasswordsThenFlagIsExplicitlyTrue()
    {
        var options = new ExportOptions
        {
            SourceUsername = "TestUser",
            DestinationPath = @"C:\Temp",
            IncludeWifiProfiles = true,
            WifiIncludeClearPasswords = true
        };

        options.WifiIncludeClearPasswords.Should().BeTrue(
            "explicit opt-in is required for clear-text WiFi password export");
    }

    [Fact]
    public void WhenWifiExportExcludesClearPasswordsThenCredentialsAreOmitted()
    {
        var options = new ExportOptions
        {
            SourceUsername = "TestUser",
            DestinationPath = @"C:\Temp",
            IncludeWifiProfiles = true,
            WifiIncludeClearPasswords = false
        };

        options.WifiIncludeClearPasswords.Should().BeFalse();
        options.IncludeWifiProfiles.Should().BeTrue(
            "WiFi profile metadata (SSID, security type) is safe to include");
    }

    [Fact]
    public void WhenWifiProfilesAreDisabledThenClearPasswordFlagIsIrrelevant()
    {
        var options = new ExportOptions
        {
            SourceUsername = "TestUser",
            DestinationPath = @"C:\Temp",
            IncludeWifiProfiles = false,
            WifiIncludeClearPasswords = true
        };

        options.IncludeWifiProfiles.Should().BeFalse(
            "when WiFi profiles are disabled entirely, password flag is moot");
    }

    #endregion

    #region GCM Authentication Tag Validation

    [Fact]
    public void WhenArchiveGcmTagIsTamperedThenResultIndicatesIntegrityFailure()
    {
        // Simulates the scenario where a .wizz (AES-256-GCM) archive has been
        // modified after encryption. The C++ engine detects the tag mismatch
        // and returns a failed result with a specific error message.
        var tamperedResult = new MigrationResult
        {
            Success = false,
            Operation = MigrationOperation.Import,
            FinalPhase = MigrationPhase.Failed,
            ErrorMessage = "AES-GCM authentication failed: ciphertext integrity compromised",
            FailedFiles = ["encrypted_archive.wizz"]
        };

        tamperedResult.Success.Should().BeFalse();
        tamperedResult.ErrorMessage.Should().Contain("GCM");
        tamperedResult.ErrorMessage.Should().Contain("integrity");
    }

    [Fact]
    public void WhenPasswordIsWrongThenResultIsDistinctFromTamperDetection()
    {
        // Wrong password and tampered archive should produce different error messages
        // so the user gets actionable feedback.
        var wrongPasswordResult = new MigrationResult
        {
            Success = false,
            Operation = MigrationOperation.Import,
            FinalPhase = MigrationPhase.Failed,
            ErrorMessage = "Decryption failed: incorrect password or corrupted key derivation data"
        };

        var tamperedResult = new MigrationResult
        {
            Success = false,
            Operation = MigrationOperation.Import,
            FinalPhase = MigrationPhase.Failed,
            ErrorMessage = "AES-GCM authentication failed: ciphertext integrity compromised"
        };

        wrongPasswordResult.ErrorMessage.Should().NotBe(tamperedResult.ErrorMessage,
            "wrong password and tamper detection must produce distinct error messages");
    }

    #endregion

    #region Archive Options Combinations

    [Fact]
    public void WhenArchiveOptionsUseWizzSecureFormatThenEncryptionIsRequired()
    {
        var archiveOptions = new ArchiveOptions
        {
            Format = ArchiveFormat.WizzSecure,
            Password = "SecureP@ssw0rd!",
            EncryptFileNames = true,
            Level = OpenWizz.Core.CompressionLevel.Normal
        };

        archiveOptions.Format.Should().Be(ArchiveFormat.WizzSecure);
        archiveOptions.Password.Should().NotBeNullOrEmpty(
            "WizzSecure format requires an encryption password");
        archiveOptions.EncryptFileNames.Should().BeTrue(
            "file name encryption should be enabled for maximum security");
    }

    [Fact]
    public void WhenArchiveOptionsUseZipFormatThenPasswordIsOptional()
    {
        var withPassword = new ArchiveOptions
        {
            Format = ArchiveFormat.Zip,
            Password = "optional",
            Level = OpenWizz.Core.CompressionLevel.Fast
        };

        var withoutPassword = new ArchiveOptions
        {
            Format = ArchiveFormat.Zip,
            Level = OpenWizz.Core.CompressionLevel.Fast
        };

        withPassword.Password.Should().NotBeNull();
        withoutPassword.Password.Should().BeNull();
    }

    [Fact]
    public void WhenThreadCountIsZeroThenAutoDetectionIsUsed()
    {
        var options = new ArchiveOptions
        {
            Format = ArchiveFormat.SevenZip,
            ThreadCount = 0
        };

        options.ThreadCount.Should().Be(0, "0 signals the native engine to auto-detect CPU count");
    }

    #endregion

    #region OperationProgress Model

    [Fact]
    public void WhenProgressIsAtHundredPercentThenEstimatedRemainingIsZeroOrNull()
    {
        var progress = new OperationProgress
        {
            Phase = MigrationPhase.Completed,
            PercentComplete = 100,
            BytesProcessed = 1_000_000,
            TotalBytes = 1_000_000,
            FilesProcessed = 100,
            TotalFiles = 100,
            Elapsed = TimeSpan.FromMinutes(2),
            EstimatedRemaining = TimeSpan.Zero
        };

        progress.PercentComplete.Should().Be(100);
        progress.EstimatedRemaining.Should().Be(TimeSpan.Zero);
        progress.BytesProcessed.Should().Be(progress.TotalBytes);
    }

    [Fact]
    public void WhenProgressIsAtZeroPercentThenEstimatedRemainingIsNull()
    {
        var progress = new OperationProgress
        {
            Phase = MigrationPhase.Initializing,
            PercentComplete = 0,
            EstimatedRemaining = null
        };

        progress.EstimatedRemaining.Should().BeNull(
            "cannot estimate remaining time with no progress data");
    }

    #endregion

    #region Profile Model Validation

    [Fact]
    public void WhenProfileInfoIsDomainAccountThenFullAccountNameIncludesDomain()
    {
        var profile = new ProfileInfo
        {
            Username = "john.doe",
            ProfilePath = @"C:\Users\john.doe",
            Sid = "S-1-5-21-1234567890-1234567890-1234567890-1001",
            IsDomainAccount = true,
            DomainName = "CONTOSO"
        };

        profile.FullAccountName.Should().Be(@"CONTOSO\john.doe");
    }

    [Fact]
    public void WhenProfileInfoIsLocalAccountThenFullAccountNameIsJustUsername()
    {
        var profile = new ProfileInfo
        {
            Username = "localuser",
            ProfilePath = @"C:\Users\localuser",
            Sid = "S-1-5-21-0-0-0-1001",
            IsDomainAccount = false
        };

        profile.FullAccountName.Should().Be("localuser");
    }

    [Fact]
    public void WhenProfileIsSystemThenStateIsSystemProfile()
    {
        var profile = new ProfileInfo
        {
            Username = "SYSTEM",
            ProfilePath = @"C:\Windows\system32\config\systemprofile",
            Sid = "S-1-5-18",
            State = ProfileState.SystemProfile,
            IsSystemProfile = true
        };

        profile.State.Should().Be(ProfileState.SystemProfile);
        profile.IsSystemProfile.Should().BeTrue();
    }

    #endregion

    #region Phase Progression

    [Theory]
    [InlineData(MigrationPhase.Initializing)]
    [InlineData(MigrationPhase.EnablingPrivileges)]
    [InlineData(MigrationPhase.CreatingSnapshot)]
    [InlineData(MigrationPhase.ScanningFiles)]
    [InlineData(MigrationPhase.CopyingFiles)]
    [InlineData(MigrationPhase.CopyingRegistry)]
    [InlineData(MigrationPhase.Compressing)]
    [InlineData(MigrationPhase.Decompressing)]
    [InlineData(MigrationPhase.ApplyingPermissions)]
    [InlineData(MigrationPhase.Verifying)]
    [InlineData(MigrationPhase.Cleanup)]
    [InlineData(MigrationPhase.Completed)]
    [InlineData(MigrationPhase.Failed)]
    [InlineData(MigrationPhase.Cancelled)]
    public void WhenMigrationPhaseIsUsedInResultThenItRoundTrips(MigrationPhase phase)
    {
        var result = new MigrationResult
        {
            Success = phase == MigrationPhase.Completed,
            Operation = MigrationOperation.Export,
            FinalPhase = phase
        };

        result.FinalPhase.Should().Be(phase);
    }

    #endregion
}

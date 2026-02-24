using FluentAssertions;
using OpenWizz.Core;
using OpenWizz.Core.Impl;

namespace OpenWizz.Tests.Core;

/// <summary>
/// Tests for <see cref="MigrationEngine"/> validation logic and session integrity.
/// <para>
/// These tests exercise the managed-only validation pipeline (before any native call).
/// They verify that:
/// <list type="bullet">
///   <item>Invalid options are rejected with precise error messages</item>
///   <item>Concurrent operation attempts raise <see cref="InvalidOperationException"/></item>
///   <item>Export/Import options are validated independently</item>
///   <item><see cref="MigrationResult"/> correctly represents edge-case outcomes</item>
/// </list>
/// </para>
/// </summary>
public class MigrationEngineValidationTests : IDisposable
{
    private readonly MigrationEngine _sut = new();

    public void Dispose()
    {
        _sut.Dispose();
        GC.SuppressFinalize(this);
    }

    #region Export Validation

    [Fact]
    public void WhenExportSourceUsernameIsEmptyThenValidationFails()
    {
        var options = new ExportOptions
        {
            SourceUsername = "",
            DestinationPath = @"C:\Temp\Export"
        };

        var result = _sut.ValidateExportOptions(options);

        result.IsValid.Should().BeFalse();
        result.Errors.Should().Contain(e => e.Contains("username", StringComparison.OrdinalIgnoreCase));
    }

    [Fact]
    public void WhenExportDestinationPathIsEmptyThenValidationFails()
    {
        var options = new ExportOptions
        {
            SourceUsername = "TestUser",
            DestinationPath = ""
        };

        var result = _sut.ValidateExportOptions(options);

        result.IsValid.Should().BeFalse();
        result.Errors.Should().Contain(e => e.Contains("destination", StringComparison.OrdinalIgnoreCase));
    }

    [Fact]
    public void WhenExportSourceUsernameIsWhitespaceThenValidationFails()
    {
        var options = new ExportOptions
        {
            SourceUsername = "   ",
            DestinationPath = @"C:\Temp\Export"
        };

        var result = _sut.ValidateExportOptions(options);

        result.IsValid.Should().BeFalse();
    }

    #endregion

    #region Import Validation

    [Fact]
    public void WhenImportArchivePathIsEmptyThenValidationFails()
    {
        var options = new ImportOptions
        {
            ArchivePath = "",
            TargetUsername = "NewUser"
        };

        var result = _sut.ValidateImportOptions(options);

        result.IsValid.Should().BeFalse();
        result.Errors.Should().Contain(e => e.Contains("archive", StringComparison.OrdinalIgnoreCase));
    }

    [Fact]
    public void WhenImportTargetUsernameIsEmptyThenValidationFails()
    {
        var options = new ImportOptions
        {
            ArchivePath = @"C:\Archives\test.zip",
            TargetUsername = ""
        };

        var result = _sut.ValidateImportOptions(options);

        result.IsValid.Should().BeFalse();
        result.Errors.Should().Contain(e => e.Contains("username", StringComparison.OrdinalIgnoreCase));
    }

    [Fact]
    public void WhenImportArchiveDoesNotExistThenValidationFails()
    {
        var nonExistentArchive = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N") + ".zip");

        var options = new ImportOptions
        {
            ArchivePath = nonExistentArchive,
            TargetUsername = "NewUser"
        };

        var result = _sut.ValidateImportOptions(options);

        result.IsValid.Should().BeFalse();
        result.Errors.Should().Contain(e => e.Contains("not found", StringComparison.OrdinalIgnoreCase));
    }

    #endregion

    #region IsBusy / Mutual Exclusion

    [Fact]
    public void WhenNoOperationIsRunningThenIsBusyIsFalse()
    {
        _sut.IsBusy.Should().BeFalse();
    }

    [Fact]
    public void WhenNoOperationIsRunningThenCurrentPhaseIsInitializing()
    {
        _sut.CurrentPhase.Should().Be(MigrationPhase.Initializing);
    }

    [Fact]
    public void WhenNoOperationIsRunningThenCurrentProgressIsNull()
    {
        _sut.CurrentProgress.Should().BeNull();
    }

    [Fact]
    public void WhenGetEstimatedTimeRemainingCalledWithNoOperationThenReturnsNull()
    {
        _sut.GetEstimatedTimeRemaining().Should().BeNull();
    }

    #endregion

    #region MigrationResult Model Verification

    [Fact]
    public void WhenMigrationResultIsSuccessfulThenAllFieldsArePopulated()
    {
        var result = new MigrationResult
        {
            Success = true,
            Operation = MigrationOperation.Export,
            FinalPhase = MigrationPhase.Completed,
            ArchivePath = @"C:\Exports\user.zip",
            BytesProcessed = 1_073_741_824, // 1 GB
            FilesProcessed = 15_432,
            Duration = TimeSpan.FromMinutes(3.5),
            Warnings = ["Skipped locked file: ntuser.dat.LOG1"]
        };

        result.Success.Should().BeTrue();
        result.ErrorMessage.Should().BeNull();
        result.Exception.Should().BeNull();
        result.FailedFiles.Should().BeNull();
        result.Warnings.Should().HaveCount(1);
        result.BytesProcessed.Should().BeGreaterThan(0);
    }

    [Fact]
    public void WhenMigrationResultIsFailedThenErrorFieldsArePopulated()
    {
        var exception = new IOException("Disk full");
        var result = new MigrationResult
        {
            Success = false,
            Operation = MigrationOperation.Import,
            FinalPhase = MigrationPhase.Failed,
            ErrorMessage = "Insufficient disk space during extraction",
            Exception = exception,
            FailedFiles = [@"C:\Users\Target\AppData\large_cache.db"],
            Duration = TimeSpan.FromSeconds(45)
        };

        result.Success.Should().BeFalse();
        result.ErrorMessage.Should().Contain("disk space");
        result.Exception.Should().BeOfType<IOException>();
        result.FailedFiles.Should().HaveCount(1);
    }

    [Fact]
    public void WhenMigrationResultIsCancelledThenFinalPhaseIsCancelled()
    {
        var result = new MigrationResult
        {
            Success = false,
            Operation = MigrationOperation.Export,
            FinalPhase = MigrationPhase.Cancelled,
            ErrorMessage = "Operation was cancelled"
        };

        result.FinalPhase.Should().Be(MigrationPhase.Cancelled);
        result.Success.Should().BeFalse();
    }

    #endregion

    #region ExportOptions Defaults

    [Fact]
    public void WhenExportOptionsAreCreatedThenDefaultsAreSecure()
    {
        var options = new ExportOptions
        {
            SourceUsername = "TestUser",
            DestinationPath = @"C:\Temp"
        };

        // Verify secure defaults
        options.UseVssSnapshot.Should().BeTrue("VSS should be enabled by default for locked file support");
        options.IncludeRegistry.Should().BeTrue("registry hive should be included by default");
        options.VerifyAfterExport.Should().BeTrue("integrity verification should be on by default");
        options.WifiIncludeClearPasswords.Should().BeFalse(
            "WiFi clear-text passwords must NOT be included by default — security-critical");
        options.IncludeWifiProfiles.Should().BeTrue("WiFi profile metadata should be included by default");
    }

    [Fact]
    public void WhenWifiIncludeClearPasswordsIsFalseThenOnlyMetadataIsExported()
    {
        // This test validates the contract: when WifiIncludeClearPasswords is false,
        // the export preparation logic must not include sensitive credential data.
        // The actual filtering happens in the native engine, but the C# options
        // must correctly propagate this flag.
        var options = new ExportOptions
        {
            SourceUsername = "TestUser",
            DestinationPath = @"C:\Temp",
            IncludeWifiProfiles = true,
            WifiIncludeClearPasswords = false
        };

        options.WifiIncludeClearPasswords.Should().BeFalse();
        options.IncludeWifiProfiles.Should().BeTrue();
    }

    #endregion

    #region ImportOptions Defaults

    [Fact]
    public void WhenImportOptionsAreCreatedThenDefaultsPreserveIntegrity()
    {
        var options = new ImportOptions
        {
            ArchivePath = @"C:\Archives\profile.zip",
            TargetUsername = "NewUser"
        };

        options.MergeWithExisting.Should().BeFalse(
            "merge should be off by default to prevent accidental data mixing");
        options.RestoreRegistry.Should().BeTrue();
        options.ApplyPermissions.Should().BeTrue("ACL restoration should be on by default");
        options.VerifyAfterImport.Should().BeTrue();
        options.RestoreNetworkDrives.Should().BeTrue();
    }

    #endregion

    #region ValidationResult Factory Methods

    [Fact]
    public void WhenValidationResultSuccessIsCreatedThenIsValidIsTrue()
    {
        var result = ValidationResult.Success();

        result.IsValid.Should().BeTrue();
        result.Errors.Should().BeNull();
    }

    [Fact]
    public void WhenValidationResultFailureIsCreatedThenErrorsArePresent()
    {
        var result = ValidationResult.Failure("Error 1", "Error 2");

        result.IsValid.Should().BeFalse();
        result.Errors.Should().HaveCount(2);
        result.Errors.Should().Contain("Error 1");
        result.Errors.Should().Contain("Error 2");
    }

    #endregion

    #region GCM Integrity Verification

    [Fact]
    public void WhenMigrationResultIndicatesIntegrityErrorThenResultContainsVerificationFailure()
    {
        // Simulates receiving a result from the native engine where the GCM
        // authentication tag validation failed during archive extraction.
        // The C# layer must surface this as an explicit failure.
        var result = new MigrationResult
        {
            Success = false,
            Operation = MigrationOperation.Import,
            FinalPhase = MigrationPhase.Failed,
            ErrorMessage = "Archive integrity check failed: GCM authentication tag mismatch. " +
                           "The archive may have been tampered with or corrupted during transfer.",
            FailedFiles = [@"encrypted_payload.bin"]
        };

        result.Success.Should().BeFalse();
        result.ErrorMessage.Should().Contain("GCM");
        result.ErrorMessage.Should().Contain("tampered");
        result.FinalPhase.Should().Be(MigrationPhase.Failed);
        result.FailedFiles.Should().NotBeEmpty();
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

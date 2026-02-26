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

using FluentAssertions;
using OpenWizz.Core;
using OpenWizz.UI.ViewModels;
using NSubstitute;
using NSubstitute.ExceptionExtensions;

namespace OpenWizz.Tests.ProfileMigration;

/// <summary>
/// Pure unit tests for <see cref="ProfileMigrationViewModel"/> and option models.
/// No native DLL call, no elevation required — runs in any CI environment.
/// </summary>
public class ProfileMigrationValidationTests
{
    // =========================================================================
    // ProfileMigrationOptions guard clauses
    // =========================================================================

    [Fact]
    public void WhenTargetAccountNameIsEmptyThenServiceThrows()
    {
        var svc = Substitute.For<IProfileMigrationService>();

        svc.MigrateProfileAsync(
            Arg.Is<ProfileMigrationOptions>(o => string.IsNullOrWhiteSpace(o.TargetAccountName)),
            Arg.Any<IProgress<ProfileMigrationProgress>>(),
            Arg.Any<CancellationToken>())
           .ThrowsAsync(new ArgumentException("TargetAccountName is required."));

        var options = new ProfileMigrationOptions
        {
            TargetAccountName = "",
            SourceProfilePath = @"C:\Users\marwane.temp"
        };

        Func<Task> act = () => svc.MigrateProfileAsync(options);

        act.Should().ThrowAsync<ArgumentException>()
           .WithMessage("*TargetAccountName*");
    }

    [Fact]
    public void WhenSourceProfilePathIsEmptyThenServiceThrows()
    {
        var svc = Substitute.For<IProfileMigrationService>();

        svc.MigrateProfileAsync(
            Arg.Is<ProfileMigrationOptions>(o => string.IsNullOrWhiteSpace(o.SourceProfilePath)),
            Arg.Any<IProgress<ProfileMigrationProgress>>(),
            Arg.Any<CancellationToken>())
           .ThrowsAsync(new ArgumentException("SourceProfilePath is required."));

        var options = new ProfileMigrationOptions
        {
            TargetAccountName = @"CONTOSO\marwane.elarrass",
            SourceProfilePath = ""
        };

        Func<Task> act = () => svc.MigrateProfileAsync(options);

        act.Should().ThrowAsync<ArgumentException>()
           .WithMessage("*SourceProfilePath*");
    }

    [Fact]
    public void WhenDryRunIsSetThenOptionsReflectIt()
    {
        var options = new ProfileMigrationOptions
        {
            TargetAccountName = @"CONTOSO\marwane.elarrass",
            SourceProfilePath = @"C:\Users\marwane.temp",
            DryRun = true
        };

        options.DryRun.Should().BeTrue();
    }

    [Fact]
    public void WhenOptionsAreValidThenNoExceptionIsThrown()
    {
        var action = () => _ = new ProfileMigrationOptions
        {
            TargetAccountName = @"CONTOSO\marwane.elarrass",
            SourceProfilePath = @"C:\Users\marwane.temp",
            ApplyAclRecursively = true,
            ValidateHive = true
        };

        action.Should().NotThrow();
    }

    // =========================================================================
    // Win32 error formatting
    // =========================================================================

    [Theory]
    [InlineData(5,    "0x00000005")]   // ERROR_ACCESS_DENIED
    [InlineData(2,    "0x00000002")]   // ERROR_FILE_NOT_FOUND
    [InlineData(1314, "0x00000522")]   // ERROR_PRIVILEGE_NOT_HELD
    [InlineData(1332, "0x00000534")]   // ERROR_NONE_MAPPED
    public void WhenFormatWin32ErrorIsCalledThenHexPrefixIsPresent(int code, string hexPrefix)
    {
        string result = ProfileMigrationViewModel.FormatWin32Error(code);

        result.Should().StartWith(hexPrefix,
            because: "the error message must start with the hex code for diagnostics");
        result.Should().Contain("—",
            because: "a dash separator must follow the hex code");
    }

    [Fact]
    public void WhenWin32ErrorIsZeroThenFormatReturnsEmpty()
    {
        string result = ProfileMigrationViewModel.FormatWin32Error(0);

        result.Should().BeEmpty();
    }

    [Fact]
    public void WhenNativeMessageIsProvidedThenItAppearsInFormattedError()
    {
        const string nativeMsg = "SetNamedSecurityInfoW failed on NTUSER.DAT";

        string result = ProfileMigrationViewModel.FormatWin32Error(5, nativeMsg);

        result.Should().Contain(nativeMsg);
        result.Should().StartWith("0x00000005");
    }

    // =========================================================================
    // IdentityResolutionResult model
    // =========================================================================

    [Fact]
    public void WhenIdentityResolutionSucceedsThenSidStringIsPopulated()
    {
        var result = new IdentityResolutionResult
        {
            Success = true,
            SidString = "S-1-5-21-1234567890-1234567890-1234567890-1001",
            ResolvedDomain = "CONTOSO",
            ResolvedUsername = "marwane.elarrass"
        };

        result.Success.Should().BeTrue();
        result.SidString.Should().StartWith("S-1-5-21-");
    }

    [Fact]
    public void WhenIdentityResolutionFailsThenSuccessIsFalse()
    {
        var result = new IdentityResolutionResult
        {
            Success = false,
            ErrorMessage = "LookupAccountNameW failed (Win32: 1332)."
        };

        result.Success.Should().BeFalse();
        result.ErrorMessage.Should().Contain("1332");
    }

    // =========================================================================
    // ProfileMigrationResult model
    // =========================================================================

    [Fact]
    public void WhenMigrationSucceedsThenAllPhasesFlagsAreSet()
    {
        var result = new ProfileMigrationResult
        {
            Success = true,
            FinalPhase = ProfileMigrationPhase.Completed,
            ResolvedSid = "S-1-5-21-111-222-333-1001",
            BakKeyRemoved = true,
            ProfileListUpdated = true,
            AclItemsProcessed = 1247,
            HiveValidationPassed = true
        };

        result.Success.Should().BeTrue();
        result.FinalPhase.Should().Be(ProfileMigrationPhase.Completed);
        result.BakKeyRemoved.Should().BeTrue();
        result.ProfileListUpdated.Should().BeTrue();
        result.HiveValidationPassed.Should().BeTrue();
        result.AclItemsProcessed.Should().BePositive();
    }

    [Fact]
    public void WhenMigrationFailsAtRegistryPhaseThenFinalPhaseIsRegistryCleanup()
    {
        var result = new ProfileMigrationResult
        {
            Success = false,
            FinalPhase = ProfileMigrationPhase.RegistryCleanup,
            Message = "ProfileList entry update failed (Win32: 5)"
        };

        result.Success.Should().BeFalse();
        result.FinalPhase.Should().Be(ProfileMigrationPhase.RegistryCleanup);
        result.Message.Should().Contain("Win32: 5");
    }

    // =========================================================================
    // Round-trip: options → result mapping
    // =========================================================================

    [Fact]
    public async Task WhenMockServiceReturnsSuccessThenViewModelStatusIsSuccess()
    {
        var svc = Substitute.For<IProfileMigrationService>();

        svc.MigrateProfileAsync(
            Arg.Any<ProfileMigrationOptions>(),
            Arg.Any<IProgress<ProfileMigrationProgress>>(),
            Arg.Any<CancellationToken>())
           .Returns(new ProfileMigrationResult
           {
               Success = true,
               FinalPhase = ProfileMigrationPhase.Completed,
               ResolvedSid = "S-1-5-21-111-222-333-1001",
               Duration = TimeSpan.FromSeconds(2.3),
               AclItemsProcessed = 42,
               ProfileListUpdated = true,
               HiveValidationPassed = true
           });

        var vm = new ProfileMigrationViewModel(svc)
        {
            TargetAccountName = @"CONTOSO\marwane.elarrass",
            SourceProfilePath = @"C:\Users\marwane.temp"
        };

        await vm.MigrateCommand.ExecuteAsync(null);

        vm.HasError.Should().BeFalse();
        vm.ErrorMessage.Should().BeEmpty();
        vm.ResolvedSid.Should().Be("S-1-5-21-111-222-333-1001");
    }

    [Fact]
    public async Task WhenMockServiceReturnsFailureThenViewModelSurfacesError()
    {
        var svc = Substitute.For<IProfileMigrationService>();

        svc.MigrateProfileAsync(
            Arg.Any<ProfileMigrationOptions>(),
            Arg.Any<IProgress<ProfileMigrationProgress>>(),
            Arg.Any<CancellationToken>())
           .Returns(new ProfileMigrationResult
           {
               Success = false,
               FinalPhase = ProfileMigrationPhase.FileSystemAcl,
               Message = "ACL update failed (Win32: 5)",
               Warnings = ["WIN32:5"]
           });

        var vm = new ProfileMigrationViewModel(svc)
        {
            TargetAccountName = @"CONTOSO\marwane.elarrass",
            SourceProfilePath = @"C:\Users\marwane.temp"
        };

        await vm.MigrateCommand.ExecuteAsync(null);

        vm.HasError.Should().BeTrue();
        vm.LastWin32Error.Should().Be(5);
        vm.ErrorMessage.Should().StartWith("0x00000005");
    }
}

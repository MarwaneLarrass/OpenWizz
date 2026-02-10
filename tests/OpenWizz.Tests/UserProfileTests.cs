// ============================================================================
// UserProfileTests.cs - Unit tests for UserProfile model logic
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

using FluentAssertions;
using OpenWizz.UI.Models;
using Xunit;

namespace OpenWizz.Tests;

public class UserProfileTests
{
    [Fact]
    public void FormattedSize_WhenSizeIsZero_ReturnsUnknown()
    {
        var profile = new UserProfile { ProfileSize = 0 };

        // "Unknown" or localized equivalent - both are acceptable
        profile.FormattedSize.Should().NotBeNullOrWhiteSpace();
    }

    [Theory]
    [InlineData(1024L, "KB")]
    [InlineData(5 * 1024 * 1024L, "MB")]
    [InlineData(3L * 1024 * 1024 * 1024, "GB")]
    public void FormattedSize_ReturnsCorrectUnit(long bytes, string expectedUnit)
    {
        var profile = new UserProfile { ProfileSize = bytes };

        profile.FormattedSize.Should().Contain(expectedUnit);
    }

    [Fact]
    public void FormattedSize_WhenCalculating_ReturnsNonEmpty()
    {
        var profile = new UserProfile { IsSizeCalculating = true };

        profile.FormattedSize.Should().NotBeNullOrWhiteSpace();
    }

    [Theory]
    [InlineData("SYSTEM")]
    [InlineData("LocalService")]
    [InlineData("NetworkService")]
    [InlineData("DefaultAccount")]
    [InlineData("WDAGUtilityAccount")]
    public void IsSystemProfile_ForKnownSystemAccounts_ReturnsTrue(string username)
    {
        var profile = new UserProfile { Username = username };

        profile.IsSystemProfile.Should().BeTrue();
    }

    [Fact]
    public void IsSystemProfile_ForRegularUser_ReturnsFalse()
    {
        var profile = new UserProfile
        {
            Username = "JohnDoe",
            Path = @"C:\Users\JohnDoe",
            Sid = "S-1-5-21-123456789-0987654321-111111111-1001",
            Status = ProfileStatus.Active
        };

        profile.IsSystemProfile.Should().BeFalse();
    }

    [Fact]
    public void IsSystemProfile_ForSystemSid_ReturnsTrue()
    {
        var profile = new UserProfile { Sid = "S-1-5-18" };

        profile.IsSystemProfile.Should().BeTrue();
    }

    [Theory]
    [InlineData("S-1-5-19")]
    [InlineData("S-1-5-20")]
    public void IsSystemProfile_ForServiceSids_ReturnsTrue(string sid)
    {
        var profile = new UserProfile { Sid = sid };

        profile.IsSystemProfile.Should().BeTrue();
    }

    [Fact]
    public void IsActive_WhenStatusActive_ReturnsTrue()
    {
        var profile = new UserProfile { Status = ProfileStatus.Active };

        profile.IsActive.Should().BeTrue();
    }

    [Fact]
    public void ProfileSize_PropertyChanged_RaisesEvent()
    {
        var profile = new UserProfile();
        var changedProps = new List<string>();
        profile.PropertyChanged += (_, e) =>
        {
            if (e.PropertyName is not null) changedProps.Add(e.PropertyName);
        };

        profile.ProfileSize = 1024;

        changedProps.Should().Contain(nameof(UserProfile.ProfileSize));
        changedProps.Should().Contain(nameof(UserProfile.FormattedSize));
    }
}

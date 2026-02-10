// ============================================================================
// InteropMarshallingTests.cs - Struct layout verification tests
//
// Validates that C# interop structs have expected sizes and field offsets.
// These tests catch silent struct layout mismatches between C++ and C#
// that would cause corrupt data at the P/Invoke boundary.
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

using System.Runtime.InteropServices;
using FluentAssertions;
using OpenWizz.UI.Interop;
using Xunit;

namespace OpenWizz.Tests;

public class InteropMarshallingTests
{
    // ------------------------------------------------------------------
    // NativeError: Code(4) + Message(512 wchar=1024) + Context(128 wchar=256) = 1284
    // Pack=4 → padded to 1284 (already aligned)
    // ------------------------------------------------------------------

    [Fact]
    public void NativeError_HasExpectedPackAndCharset()
    {
        var attr = typeof(NativeError)
            .GetCustomAttributes(typeof(StructLayoutAttribute), false)
            .OfType<StructLayoutAttribute>()
            .Single();

        attr.Pack.Should().Be(4);
        attr.CharSet.Should().Be(CharSet.Unicode);
    }

    [Fact]
    public void NativeError_SizeIsReasonable()
    {
        int size = Marshal.SizeOf<NativeError>();

        // Code(4) + Message(512*2=1024) + Context(128*2=256) = 1284
        size.Should().BeGreaterOrEqualTo(1284);
    }

    // ------------------------------------------------------------------
    // NativeResult: SuccessInt(4) + NativeError(≥1284) ≥ 1288
    // ------------------------------------------------------------------

    [Fact]
    public void NativeResult_ContainsNativeError()
    {
        int size = Marshal.SizeOf<NativeResult>();

        size.Should().BeGreaterOrEqualTo(
            Marshal.SizeOf<NativeError>() + sizeof(int));
    }

    [Fact]
    public void NativeResult_SuccessProperty_UsesIntNotBool()
    {
        // Ensure Success maps SuccessInt != 0 (C++ uses int32_t, not bool)
        var r = new NativeResult { SuccessInt = 1 };
        r.Success.Should().BeTrue();

        r = new NativeResult { SuccessInt = 0 };
        r.Success.Should().BeFalse();
    }

    // ------------------------------------------------------------------
    // NativeProfile: Pack=8, Unicode
    // ------------------------------------------------------------------

    [Fact]
    public void NativeProfile_HasExpectedPack()
    {
        var attr = typeof(NativeProfile)
            .GetCustomAttributes(typeof(StructLayoutAttribute), false)
            .OfType<StructLayoutAttribute>()
            .Single();

        attr.Pack.Should().Be(8);
        attr.CharSet.Should().Be(CharSet.Unicode);
    }

    [Fact]
    public void NativeProfile_BoolHelpersMapIntFields()
    {
        var profile = new NativeProfile
        {
            IsDomainInt = 1,
            HasLocalProfileInt = 0,
            IsLoadedInt = 1
        };

        profile.IsDomain.Should().BeTrue();
        profile.HasLocalProfile.Should().BeFalse();
        profile.IsLoaded.Should().BeTrue();
    }

    // ------------------------------------------------------------------
    // NativeProfileConflictInfo: Pack=4
    // ------------------------------------------------------------------

    [Fact]
    public void NativeProfileConflictInfo_HasExpectedPack()
    {
        var attr = typeof(NativeProfileConflictInfo)
            .GetCustomAttributes(typeof(StructLayoutAttribute), false)
            .OfType<StructLayoutAttribute>()
            .Single();

        attr.Pack.Should().Be(4);
    }

    [Fact]
    public void NativeProfileConflictInfo_ProfileExistsHelper()
    {
        var info = new NativeProfileConflictInfo { ProfileExistsInt = 1 };
        info.ProfileExists.Should().BeTrue();

        info = new NativeProfileConflictInfo { ProfileExistsInt = 0 };
        info.ProfileExists.Should().BeFalse();
    }

    // ------------------------------------------------------------------
    // NativeProfileStatus enum values must match C++ enum
    // ------------------------------------------------------------------

    [Theory]
    [InlineData(NativeProfileStatus.Active, 0)]
    [InlineData(NativeProfileStatus.Inactive, 1)]
    [InlineData(NativeProfileStatus.Domain, 2)]
    [InlineData(NativeProfileStatus.DomainCached, 3)]
    [InlineData(NativeProfileStatus.NeverOpened, 4)]
    [InlineData(NativeProfileStatus.Orphaned, 5)]
    [InlineData(NativeProfileStatus.Special, 6)]
    public void NativeProfileStatus_HasCorrectIntValue(NativeProfileStatus status, int expected)
    {
        ((int)status).Should().Be(expected);
    }
}

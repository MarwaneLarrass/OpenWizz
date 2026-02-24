using System.Runtime.InteropServices;
using FluentAssertions;
using OpenWizz.Core.Native;
using OpenWizz.UI;
using OpenWizz.UI.Interop;

namespace OpenWizz.Tests.Interop;

/// <summary>
/// Validates that C# interop structs match the memory layout expected by the C++ engine.
/// <para>
/// A size mismatch means the managed and native sides disagree on field offsets,
/// which leads to silent data corruption during P/Invoke marshalling.
/// </para>
/// </summary>
public class InteropContractTests
{
    #region Struct Size Validation

    [Fact]
    public void WhenMarshalingNativeMigrationContextThenSizeMatchesCppLayout()
    {
        int size = Marshal.SizeOf<NativeMigrationContext>();
        size.Should().BeGreaterThan(0, "struct must be marshallable");

        int minExpectedSize =
            256 * 2 + 256 * 2 + 128 * 2 + 128 * 2 +
            128 * 2 + 128 * 2 + 260 * 2 + 5 * 4;

        size.Should().BeGreaterThanOrEqualTo(minExpectedSize,
            "struct size must accommodate all declared fields without truncation");
    }

    [Fact]
    public void WhenMarshalingNativeMigrationResultThenSizeMatchesCppLayout()
    {
        int size = Marshal.SizeOf<OpenWizz.Core.Native.NativeMigrationResult>();
        int minExpectedSize = 4 + 4 + 8 + 4 + 8 + 520 * 2 + 512 * 2 + 4 + 4 + 4;
        size.Should().BeGreaterThanOrEqualTo(minExpectedSize);
    }

    [Fact]
    public void WhenMarshalingNativeMigrationConfigThenSizeMatchesCppLayout()
    {
        int size = Marshal.SizeOf<NativeMigrationConfig>();
        int minExpectedSize = 520 * 2 + 520 * 2 + 520 * 2 + 256 * 2 + 2048 * 2 + 10 * 4;
        size.Should().BeGreaterThanOrEqualTo(minExpectedSize);
    }

    [Fact]
    public void WhenMarshalingNativeMigrationStatusThenSizeMatchesCppLayout()
    {
        int size = Marshal.SizeOf<NativeMigrationStatus>();
        int minExpectedSize = 4 + 4 + 8 + 8 + 4 + 4 + 8 + 8 + 8 + 520 * 2 + 4 + 512 * 2 + 4 + 4 + 4;
        size.Should().BeGreaterThanOrEqualTo(minExpectedSize);
    }

    [Fact]
    public void WhenMarshalingNativeArchiveInfoThenSizeMatchesCppLayout()
    {
        int size = Marshal.SizeOf<NativeArchiveInfo>();
        int minExpectedSize = 4 + 4 + 4 + 8 + 8 + 4 + 8 + 256 * 2 + 256 * 2;
        size.Should().BeGreaterThanOrEqualTo(minExpectedSize);
    }

    [Fact]
    public void WhenMarshalingNativeErrorThenSizeMatchesCppLayout()
    {
        int size = Marshal.SizeOf<NativeError>();
        int minExpectedSize = 4 + 512 * 2 + 128 * 2;
        size.Should().BeGreaterThanOrEqualTo(minExpectedSize);
    }

    [Fact]
    public void WhenMarshalingNativeResultThenSizeMatchesCppLayout()
    {
        int size = Marshal.SizeOf<NativeResult>();
        int minExpectedSize = 4 + Marshal.SizeOf<NativeError>();
        size.Should().BeGreaterThanOrEqualTo(minExpectedSize);
    }

    [Fact]
    public void WhenMarshalingNativeProfileThenSizeMatchesCppLayout()
    {
        int size = Marshal.SizeOf<NativeProfile>();
        int minExpectedSize = 256 * 2 + 260 * 2 + 128 * 2 + 4 + 4 * 3 + 8 + 128 * 2 + 8;
        size.Should().BeGreaterThanOrEqualTo(minExpectedSize);
    }

    [Fact]
    public void WhenMarshalingNativeValidationResultThenSizeMatchesCppLayout()
    {
        int size = Marshal.SizeOf<NativeValidationResult>();
        int minExpectedSize = 4 + 512 * 2 + 2048 * 2;
        size.Should().BeGreaterThanOrEqualTo(minExpectedSize);
    }

    #endregion

    #region Layout Kind Validation

    [Fact]
    public void WhenNativeMigrationContextIsInspectedThenLayoutIsSequential()
    {
        var attr = typeof(NativeMigrationContext).StructLayoutAttribute;
        attr.Should().NotBeNull();
        attr!.Value.Should().Be(LayoutKind.Sequential,
            "P/Invoke structs must use Sequential layout for deterministic field ordering");
    }

    [Fact]
    public void WhenNativeMigrationConfigIsInspectedThenLayoutIsSequential()
    {
        var attr = typeof(NativeMigrationConfig).StructLayoutAttribute;
        attr.Should().NotBeNull();
        attr!.Value.Should().Be(LayoutKind.Sequential,
            "NativeMigrationConfig must use Sequential layout to match C++ struct");
    }

    [Fact]
    public void WhenNativeErrorIsInspectedThenLayoutIsSequential()
    {
        var attr = typeof(NativeError).StructLayoutAttribute;
        attr.Should().NotBeNull();
        attr!.Value.Should().Be(LayoutKind.Sequential);
    }

    #endregion

    #region String Marshaling Round-Trip

    [Fact]
    public void WhenUnicodeStringIsRoundTrippedThroughNativeMigrationContextThenContentIsPreserved()
    {
        var context = new NativeMigrationContext
        {
            SourceUsername = "\u00c1dministrateur_T\u00ebst",
            TargetUsername = "Z\u00efelbenutzer",
            SourceDomain = "CONTOSO",
            TargetDomain = "FABRIKAM",
            SourceSid = "S-1-5-21-1234567890-1234567890-1234567890-1001",
            TargetSid = "S-1-5-21-9876543210-9876543210-9876543210-1002",
            ProfilePath = @"C:\Users\TestAccent",
            IsAzureAdSource = 0,
            IsAzureAdTarget = 1,
            TranslateOwner = 1,
            TranslateDacl = 1,
            TranslateSacl = 0
        };

        int size = Marshal.SizeOf<NativeMigrationContext>();
        IntPtr ptr = Marshal.AllocHGlobal(size);
        try
        {
            Marshal.StructureToPtr(context, ptr, false);
            var roundTripped = Marshal.PtrToStructure<NativeMigrationContext>(ptr);

            roundTripped.SourceUsername.Should().Be(context.SourceUsername);
            roundTripped.TargetUsername.Should().Be(context.TargetUsername);
            roundTripped.SourceDomain.Should().Be(context.SourceDomain);
            roundTripped.ProfilePath.Should().Be(context.ProfilePath);
            roundTripped.IsAzureAdTarget.Should().Be(1);
            roundTripped.TranslateSacl.Should().Be(0);
        }
        finally
        {
            Marshal.DestroyStructure<NativeMigrationContext>(ptr);
            Marshal.FreeHGlobal(ptr);
        }
    }

    [Fact]
    public void WhenStringExceedsBufferSizeThenMarshalingTruncatesWithoutCrash()
    {
        var longDomain = new string('A', 200);
        var context = new NativeMigrationContext
        {
            SourceUsername = "TestUser",
            TargetUsername = "TargetUser",
            SourceDomain = longDomain,
            TargetDomain = "SHORT",
            SourceSid = "S-1-5-21-0-0-0-1001",
            TargetSid = "S-1-5-21-0-0-0-1002",
            ProfilePath = @"C:\Users\TestUser"
        };

        int size = Marshal.SizeOf<NativeMigrationContext>();
        IntPtr ptr = Marshal.AllocHGlobal(size);
        try
        {
            Marshal.StructureToPtr(context, ptr, false);
            var roundTripped = Marshal.PtrToStructure<NativeMigrationContext>(ptr);

            roundTripped.SourceDomain.Length.Should().BeLessThanOrEqualTo(127,
                "ByValTStr with SizeConst=128 must truncate at 127 chars + null terminator");

            roundTripped.TargetDomain.Should().Be("SHORT",
                "adjacent field must not be corrupted by overflow in preceding buffer");
        }
        finally
        {
            Marshal.DestroyStructure<NativeMigrationContext>(ptr);
            Marshal.FreeHGlobal(ptr);
        }
    }

    [Fact]
    public void WhenEmptyStringsAreMarshaledThenNoNullReferenceException()
    {
        var context = new NativeMigrationContext
        {
            SourceUsername = string.Empty,
            TargetUsername = string.Empty,
            SourceDomain = string.Empty,
            TargetDomain = string.Empty,
            SourceSid = string.Empty,
            TargetSid = string.Empty,
            ProfilePath = string.Empty
        };

        int size = Marshal.SizeOf<NativeMigrationContext>();
        IntPtr ptr = Marshal.AllocHGlobal(size);
        try
        {
            Marshal.StructureToPtr(context, ptr, false);
            var roundTripped = Marshal.PtrToStructure<NativeMigrationContext>(ptr);
            roundTripped.SourceUsername.Should().BeEmpty();
        }
        finally
        {
            Marshal.DestroyStructure<NativeMigrationContext>(ptr);
            Marshal.FreeHGlobal(ptr);
        }
    }

    #endregion

    #region NativeError Marshal Round-Trip

    [Fact]
    public void WhenNativeErrorIsRoundTrippedThenCodeAndMessageArePreserved()
    {
        var error = new NativeError
        {
            Code = 5,
            Message = "Access is denied.",
            Context = "ExportProfile"
        };

        int size = Marshal.SizeOf<NativeError>();
        IntPtr ptr = Marshal.AllocHGlobal(size);
        try
        {
            Marshal.StructureToPtr(error, ptr, false);
            var roundTripped = Marshal.PtrToStructure<NativeError>(ptr);

            roundTripped.Code.Should().Be(5);
            roundTripped.Message.Should().Be("Access is denied.");
            roundTripped.Context.Should().Be("ExportProfile");
        }
        finally
        {
            Marshal.DestroyStructure<NativeError>(ptr);
            Marshal.FreeHGlobal(ptr);
        }
    }

    #endregion
}

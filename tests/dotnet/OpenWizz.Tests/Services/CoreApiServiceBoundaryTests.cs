using FluentAssertions;
using OpenWizz.UI.Services;

namespace OpenWizz.Tests.Services;

/// <summary>
/// Boundary / guard-clause tests for <see cref="CoreApiService"/> operations.
/// These test the managed-side validation (argument checks, fallback-mode
/// paths) without requiring the native DLL.
/// </summary>
public class CoreApiServiceBoundaryTests : IDisposable
{
    private readonly CoreApiService _sut = new();

    public void Dispose()
    {
        _sut.Dispose();
        GC.SuppressFinalize(this);
    }

    #region ExportProfile guards

    [Fact]
    public void WhenExportUsernameIsNullThenArgumentNullExceptionIsThrown()
    {
        var act = () => _sut.ExportProfile(null!, @"C:\Temp");

        act.Should().Throw<ArgumentNullException>();
    }

    [Fact]
    public void WhenExportUsernameIsWhitespaceThenArgumentExceptionIsThrown()
    {
        var act = () => _sut.ExportProfile("   ", @"C:\Temp");

        act.Should().Throw<ArgumentException>();
    }

    [Fact]
    public void WhenExportDestinationIsNullThenArgumentNullExceptionIsThrown()
    {
        var act = () => _sut.ExportProfile("User", null!);

        act.Should().Throw<ArgumentNullException>();
    }

    #endregion

    #region ImportProfile guards

    [Fact]
    public void WhenImportArchivePathIsNullThenArgumentNullExceptionIsThrown()
    {
        var act = () => _sut.ImportProfile(null!, "TargetUser");

        act.Should().Throw<ArgumentNullException>();
    }

    [Fact]
    public void WhenImportDestinationUserIsEmptyThenArgumentExceptionIsThrown()
    {
        var act = () => _sut.ImportProfile(@"C:\archive.wizz.zst", "");

        act.Should().Throw<ArgumentException>();
    }

    [Fact]
    public void WhenImportArchiveDoesNotExistThenResultIndicatesFailure()
    {
        var result = _sut.ImportProfile(@"C:\Nonexistent\missing.wizz.zst", "User");

        result.Success.Should().BeFalse();
        result.ErrorMessage.Should().Contain("not found");
    }

    #endregion

    #region DeleteProfile guards

    [Fact]
    public void WhenDeleteUsernameIsNullThenArgumentNullExceptionIsThrown()
    {
        var act = () => _sut.DeleteProfile(null!);

        act.Should().Throw<ArgumentNullException>();
    }

    [Fact]
    public void WhenDeleteCurrentUserThenResultFailsWithProfileInUse()
    {
        var currentUser = Environment.UserName;

        var result = _sut.DeleteProfile(currentUser);

        result.Success.Should().BeFalse();
        result.ErrorMessage.Should().Contain("currently logged-in");
    }

    #endregion

    #region GetVersion

    [Fact]
    public void WhenGetVersionIsCalledThenNonEmptyStringIsReturned()
    {
        // GetVersion returns either a real version (if DLL is loaded)
        // or "N/A (DLL not loaded)" — both are valid non-empty strings.
        _sut.GetVersion().Should().NotBeNullOrWhiteSpace();
    }

    #endregion
}

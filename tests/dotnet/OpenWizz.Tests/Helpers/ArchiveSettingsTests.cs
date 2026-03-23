using FluentAssertions;
using OpenWizz.UI.Helpers;

namespace OpenWizz.Tests.Helpers;

/// <summary>
/// Tests for <see cref="ArchiveSettings"/> filename generation,
/// archive validation constants and import-source recognition.
/// </summary>
public class ArchiveSettingsTests
{
    #region Extension constant

    [Fact]
    public void WhenExtensionIsReadThenItReturnsWizzZst()
    {
        ArchiveSettings.Extension.Should().Be(".wizz.zst");
    }

    #endregion

    #region GetExportFileName

    [Fact]
    public void WhenUsernameIsNullThenGetExportFileNameReturnsFallback()
    {
        ArchiveSettings.GetExportFileName(null!).Should().Be("export.wizz.zst");
    }

    [Fact]
    public void WhenUsernameIsEmptyThenGetExportFileNameReturnsFallback()
    {
        ArchiveSettings.GetExportFileName("").Should().Be("export.wizz.zst");
    }

    [Fact]
    public void WhenUsernameIsWhitespaceThenGetExportFileNameReturnsFallback()
    {
        ArchiveSettings.GetExportFileName("   ").Should().Be("export.wizz.zst");
    }

    [Fact]
    public void WhenUsernameIsValidThenGetExportFileNameContainsUsername()
    {
        ArchiveSettings.GetExportFileName("JohnDoe")
            .Should().Be("JohnDoe.wizz.zst");
    }

    [Fact]
    public void WhenUsernameContainsInvalidCharsThenTheyAreStripped()
    {
        // '<' and '>' are invalid filename characters
        ArchiveSettings.GetExportFileName("User<Name>")
            .Should().Be("UserName.wizz.zst");
    }

    [Fact]
    public void WhenUsernameIsAllInvalidCharsThenFallbackIsReturned()
    {
        // NUL char is always invalid
        ArchiveSettings.GetExportFileName("\0\0\0")
            .Should().Be("export.wizz.zst");
    }

    #endregion

    #region IsValidArchive

    [Fact]
    public void WhenPathIsNullThenIsValidArchiveReturnsFalse()
    {
        ArchiveSettings.IsValidArchive(null!).Should().BeFalse();
    }

    [Fact]
    public void WhenPathIsEmptyThenIsValidArchiveReturnsFalse()
    {
        ArchiveSettings.IsValidArchive("").Should().BeFalse();
    }

    [Fact]
    public void WhenFileDoesNotExistThenIsValidArchiveReturnsFalse()
    {
        ArchiveSettings.IsValidArchive(@"C:\Nonexistent\file.wizz.zst")
            .Should().BeFalse();
    }

    #endregion

    #region IsValidImportSource

    [Fact]
    public void WhenImportPathIsNullThenIsValidImportSourceReturnsFalse()
    {
        ArchiveSettings.IsValidImportSource(null!).Should().BeFalse();
    }

    [Fact]
    public void WhenImportPathIsWhitespaceThenIsValidImportSourceReturnsFalse()
    {
        ArchiveSettings.IsValidImportSource("   ").Should().BeFalse();
    }

    [Fact]
    public void WhenImportPathDoesNotExistThenIsValidImportSourceReturnsFalse()
    {
        ArchiveSettings.IsValidImportSource(@"C:\Nonexistent\file.zip")
            .Should().BeFalse();
    }

    #endregion

    #region FileFilter

    [Fact]
    public void WhenFileFilterIsReadThenItContainsWizzZstExtension()
    {
        ArchiveSettings.FileFilter.Should().Contain("*.wizz.zst");
    }

    #endregion
}

using FluentAssertions;
using OpenWizz.UI.Models;

namespace OpenWizz.Tests.Models;

/// <summary>
/// Tests for <see cref="BatchImportEntry.DeriveUsername"/> — pure static filename parsing logic.
/// </summary>
public class BatchImportEntryTests
{
    #region DeriveUsername — native format (.wizz.zst)

    [Fact]
    public void WhenPathEndsWithWizzZstThenUsernameIsStrippedCorrectly()
    {
        BatchImportEntry.DeriveUsername(@"C:\exports\JohnDoe.wizz.zst")
            .Should().Be("JohnDoe");
    }

    [Fact]
    public void WhenPathEndsWithWizzZstCaseInsensitiveThenUsernameIsStripped()
    {
        BatchImportEntry.DeriveUsername(@"C:\exports\JohnDoe.WIZZ.ZST")
            .Should().Be("JohnDoe");
    }

    [Fact]
    public void WhenUsernameContainsDotsThenDotsArePreserved()
    {
        BatchImportEntry.DeriveUsername(@"C:\exports\first.last.wizz.zst")
            .Should().Be("first.last");
    }

    #endregion

    #region DeriveUsername — 7-zip format (.wizz.7z)

    [Fact]
    public void WhenPathEndsWithWizzSevenZipThenUsernameIsStripped()
    {
        BatchImportEntry.DeriveUsername(@"C:\exports\Alice.wizz.7z")
            .Should().Be("Alice");
    }

    #endregion

    #region DeriveUsername — legacy formats

    [Fact]
    public void WhenPathEndsWithWizzThenUsernameIsStripped()
    {
        BatchImportEntry.DeriveUsername(@"C:\exports\Bob.wizz")
            .Should().Be("Bob");
    }

    [Fact]
    public void WhenPathEndsWithZipThenUsernameIsStripped()
    {
        BatchImportEntry.DeriveUsername(@"C:\exports\Carol.zip")
            .Should().Be("Carol");
    }

    [Fact]
    public void WhenPathEndsWithSevenZipThenUsernameIsStripped()
    {
        BatchImportEntry.DeriveUsername(@"C:\exports\Dave.7z")
            .Should().Be("Dave");
    }

    [Fact]
    public void WhenPathEndsWithZstThenUsernameIsStripped()
    {
        BatchImportEntry.DeriveUsername(@"C:\exports\Eve.zst")
            .Should().Be("Eve");
    }

    #endregion

    #region DeriveUsername — edge cases

    [Fact]
    public void WhenPathHasNoRecognizedExtensionThenFullFileNameIsReturned()
    {
        BatchImportEntry.DeriveUsername(@"C:\exports\unknownfile.bak")
            .Should().Be("unknownfile.bak");
    }

    [Fact]
    public void WhenPathIsJustFileNameWithNoDirectoryThenUsernameIsStillDerived()
    {
        BatchImportEntry.DeriveUsername("user.wizz.zst")
            .Should().Be("user");
    }

    [Fact]
    public void WhenPathHasDeepDirectoryThenOnlyFileNameIsUsed()
    {
        BatchImportEntry.DeriveUsername(@"D:\Backup\2026\Q1\march\admin.wizz.zst")
            .Should().Be("admin");
    }

    [Fact]
    public void WhenPathIsEmptyStringThenEmptyStringIsReturned()
    {
        BatchImportEntry.DeriveUsername(string.Empty)
            .Should().Be(string.Empty);
    }

    #endregion

    #region FileName computed property

    [Fact]
    public void WhenFilePathIsSetThenFileNameReturnsJustTheFileName()
    {
        var entry = new BatchImportEntry { FilePath = @"C:\exports\JohnDoe.wizz.zst" };

        entry.FileName.Should().Be("JohnDoe.wizz.zst");
    }

    [Fact]
    public void WhenFilePathIsEmptyThenFileNameIsEmpty()
    {
        var entry = new BatchImportEntry { FilePath = string.Empty };

        entry.FileName.Should().Be(string.Empty);
    }

    #endregion
}

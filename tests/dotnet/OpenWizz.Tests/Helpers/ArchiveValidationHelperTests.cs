using FluentAssertions;
using OpenWizz.UI.Helpers;

namespace OpenWizz.Tests.Helpers;

/// <summary>
/// Tests for <see cref="ArchiveValidationHelper"/> — path existence, encryption detection,
/// profile folder validation, and archive size queries.
/// Tests that touch the filesystem create temporary files and never clean up, relying on
/// OS temp-file lifecycle.
/// </summary>
public class ArchiveValidationHelperTests
{
    #region ArchiveExists — null / whitespace

    [Fact]
    public void WhenPathIsNullThenArchiveExistsReturnsFalse()
    {
        ArchiveValidationHelper.ArchiveExists(null).Should().BeFalse();
    }

    [Fact]
    public void WhenPathIsEmptyThenArchiveExistsReturnsFalse()
    {
        ArchiveValidationHelper.ArchiveExists(string.Empty).Should().BeFalse();
    }

    [Fact]
    public void WhenPathIsWhitespaceThenArchiveExistsReturnsFalse()
    {
        ArchiveValidationHelper.ArchiveExists("   ").Should().BeFalse();
    }

    #endregion

    #region ArchiveExists — missing path

    [Fact]
    public void WhenFileDoesNotExistThenArchiveExistsReturnsFalse()
    {
        ArchiveValidationHelper.ArchiveExists(@"C:\NoSuchFile_" + Guid.NewGuid() + ".wizz.zst")
            .Should().BeFalse();
    }

    [Fact]
    public void WhenDirectoryDoesNotExistThenArchiveExistsReturnsFalse()
    {
        ArchiveValidationHelper.ArchiveExists(Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString()))
            .Should().BeFalse();
    }

    #endregion

    #region ArchiveExists — real file/directory

    [Fact]
    public void WhenFileExistsThenArchiveExistsReturnsTrue()
    {
        var path = Path.Combine(Path.GetTempPath(), $"ow_test_{Guid.NewGuid()}.wizz.zst");
        File.WriteAllText(path, "placeholder");

        ArchiveValidationHelper.ArchiveExists(path).Should().BeTrue();
    }

    [Fact]
    public void WhenDirectoryExistsThenArchiveExistsReturnsTrue()
    {
        var dir = Path.Combine(Path.GetTempPath(), $"ow_test_{Guid.NewGuid()}");
        Directory.CreateDirectory(dir);

        ArchiveValidationHelper.ArchiveExists(dir).Should().BeTrue();
    }

    #endregion

    #region IsArchiveEncrypted — null / whitespace

    [Fact]
    public void WhenPathIsNullThenIsArchiveEncryptedReturnsFalse()
    {
        ArchiveValidationHelper.IsArchiveEncrypted(null).Should().BeFalse();
    }

    [Fact]
    public void WhenPathIsEmptyThenIsArchiveEncryptedReturnsFalse()
    {
        ArchiveValidationHelper.IsArchiveEncrypted(string.Empty).Should().BeFalse();
    }

    #endregion

    #region IsArchiveEncrypted — extension-based rules

    [Fact]
    public void WhenPathEndsWithSevenZipThenIsArchiveEncryptedIsTrue()
    {
        ArchiveValidationHelper.IsArchiveEncrypted(@"C:\backup\profile.7z").Should().BeTrue();
    }

    [Fact]
    public void WhenPathEndsWithWizzSevenZipThenIsArchiveEncryptedIsTrue()
    {
        ArchiveValidationHelper.IsArchiveEncrypted(@"C:\backup\profile.wizz.7z").Should().BeTrue();
    }

    [Fact]
    public void WhenPathEndsWithWizzZstThenIsArchiveEncryptedIsFalse()
    {
        // .wizz.zst without a .wzcr sidecar is NOT encrypted
        ArchiveValidationHelper.IsArchiveEncrypted(@"C:\backup\profile.wizz.zst").Should().BeFalse();
    }

    [Fact]
    public void WhenPathEndsWithZipThenIsArchiveEncryptedIsFalse()
    {
        ArchiveValidationHelper.IsArchiveEncrypted(@"C:\backup\profile.zip").Should().BeFalse();
    }

    #endregion

    #region IsArchiveEncrypted — .wzcr sidecar

    [Fact]
    public void WhenWzcrSidecarExistsThenIsArchiveEncryptedIsTrue()
    {
        var archivePath = Path.Combine(Path.GetTempPath(), $"ow_test_{Guid.NewGuid()}.wizz.zst");
        var sidecarPath = archivePath + ".wzcr";
        File.WriteAllText(archivePath, "data");
        File.WriteAllText(sidecarPath, "key");

        ArchiveValidationHelper.IsArchiveEncrypted(archivePath).Should().BeTrue();
    }

    [Fact]
    public void WhenWzcrSidecarIsOlderThanArchiveThenIsArchiveEncryptedReturnsFalse()
    {
        var archivePath = Path.Combine(Path.GetTempPath(), $"ow_test_{Guid.NewGuid()}.wizz.zst");
        var sidecarPath = archivePath + ".wzcr";

        File.WriteAllText(sidecarPath, "key");
        File.WriteAllText(archivePath, "new archive");

        DateTime now = DateTime.UtcNow;
        File.SetLastWriteTimeUtc(sidecarPath, now.AddMinutes(-5));
        File.SetLastWriteTimeUtc(archivePath, now);

        ArchiveValidationHelper.IsArchiveEncrypted(archivePath).Should().BeFalse();
    }

    #endregion

    #region IsValidProfileFolder — null / missing

    [Fact]
    public void WhenFolderPathIsNullThenIsValidProfileFolderReturnsFalse()
    {
        ArchiveValidationHelper.IsValidProfileFolder(null).Should().BeFalse();
    }

    [Fact]
    public void WhenFolderDoesNotExistThenIsValidProfileFolderReturnsFalse()
    {
        ArchiveValidationHelper.IsValidProfileFolder(Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString()))
            .Should().BeFalse();
    }

    #endregion

    #region IsValidProfileFolder — .wizz suffix

    [Fact]
    public void WhenFolderEndsWithWizzThenIsValidProfileFolderReturnsTrue()
    {
        var dir = Path.Combine(Path.GetTempPath(), $"profile_{Guid.NewGuid()}.wizz");
        Directory.CreateDirectory(dir);

        ArchiveValidationHelper.IsValidProfileFolder(dir).Should().BeTrue();
    }

    #endregion

    #region IsValidProfileFolder — manifest files

    [Theory]
    [InlineData("user_manifest.ini")]
    [InlineData("user_manifest.xml")]
    [InlineData("profile.json")]
    [InlineData("manifest.json")]
    [InlineData("metadata.xml")]
    [InlineData("NTUSER.DAT")]
    public void WhenFolderContainsKnownManifestFileThenIsValidProfileFolderReturnsTrue(string markerFile)
    {
        var dir = Path.Combine(Path.GetTempPath(), $"ow_prof_{Guid.NewGuid()}");
        Directory.CreateDirectory(dir);
        File.WriteAllText(Path.Combine(dir, markerFile), "data");

        ArchiveValidationHelper.IsValidProfileFolder(dir).Should().BeTrue($"folder with {markerFile} is a valid profile");
    }

    [Fact]
    public void WhenFolderExistsButHasNoMarkersThenIsValidProfileFolderReturnsFalse()
    {
        var dir = Path.Combine(Path.GetTempPath(), $"ow_empty_{Guid.NewGuid()}");
        Directory.CreateDirectory(dir);

        ArchiveValidationHelper.IsValidProfileFolder(dir).Should().BeFalse();
    }

    #endregion

    #region GetArchiveSize

    [Fact]
    public void WhenPathIsNullThenGetArchiveSizeReturnsZero()
    {
        ArchiveValidationHelper.GetArchiveSize(null).Should().Be(0);
    }

    [Fact]
    public void WhenPathIsEmptyThenGetArchiveSizeReturnsZero()
    {
        ArchiveValidationHelper.GetArchiveSize(string.Empty).Should().Be(0);
    }

    [Fact]
    public void WhenFileDoesNotExistThenGetArchiveSizeReturnsZero()
    {
        ArchiveValidationHelper.GetArchiveSize(@"C:\NoSuchFile.wizz.zst").Should().Be(0);
    }

    [Fact]
    public void WhenFileExistsThenGetArchiveSizeReturnsItsLength()
    {
        var path = Path.Combine(Path.GetTempPath(), $"ow_size_{Guid.NewGuid()}.zst");
        byte[] data = [1, 2, 3, 4, 5];
        File.WriteAllBytes(path, data);

        ArchiveValidationHelper.GetArchiveSize(path).Should().Be(5);
    }

    [Fact]
    public void WhenPathIsDirectoryThenGetArchiveSizeReturnsZero()
    {
        var dir = Path.Combine(Path.GetTempPath(), $"ow_dir_{Guid.NewGuid()}");
        Directory.CreateDirectory(dir);

        ArchiveValidationHelper.GetArchiveSize(dir).Should().Be(0);
    }

    #endregion

    #region HasRecoveryKey

    [Fact]
    public void WhenPathIsNullThenHasRecoveryKeyReturnsFalse()
    {
        ArchiveValidationHelper.HasRecoveryKey(null).Should().BeFalse();
    }

    [Fact]
    public void WhenNoSidecarExistsThenHasRecoveryKeyReturnsFalse()
    {
        var path = Path.Combine(Path.GetTempPath(), $"ow_rk_{Guid.NewGuid()}.wizz.zst");

        ArchiveValidationHelper.HasRecoveryKey(path).Should().BeFalse();
    }

    [Fact]
    public void WhenWzcrSidecarExistsThenHasRecoveryKeyReturnsTrue()
    {
        var path = Path.Combine(Path.GetTempPath(), $"ow_rk_{Guid.NewGuid()}.wizz.zst");
        File.WriteAllText(path + ".wzcr", "key");

        ArchiveValidationHelper.HasRecoveryKey(path).Should().BeTrue();
    }

    #endregion
}

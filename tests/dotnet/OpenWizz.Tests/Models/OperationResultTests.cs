using FluentAssertions;
using OpenWizz.UI.Models;

namespace OpenWizz.Tests.Models;

/// <summary>
/// Tests for <see cref="OperationResult"/> — factory methods, temporary-password
/// extraction, error category helpers, and user-friendly message generation.
/// </summary>
public class OperationResultTests
{
    #region Factory methods

    [Fact]
    public void WhenSucceededIsCalledThenSuccessIsTrue()
    {
        var result = OperationResult.Succeeded();

        result.Success.Should().BeTrue();
        result.ErrorMessage.Should().BeEmpty();
    }

    [Fact]
    public void WhenFailedIsCalledWithMessageThenSuccessIsFalse()
    {
        var result = OperationResult.Failed("something went wrong");

        result.Success.Should().BeFalse();
        result.ErrorMessage.Should().Be("something went wrong");
    }

    [Fact]
    public void WhenFailedIsCalledWithCodeThenCodeIsStored()
    {
        var result = OperationResult.Failed("bad archive", 21);

        result.ErrorCode.Should().Be(21);
    }

    [Fact]
    public void WhenFailedIsCalledWithoutCodeThenCodeIsMinusOne()
    {
        var result = OperationResult.Failed("msg");

        result.ErrorCode.Should().Be(-1);
    }

    #endregion

    #region TemporaryPassword extraction

    [Fact]
    public void WhenErrorMessageHasTempPasswordPrefixThenTemporaryPasswordIsExtracted()
    {
        var result = new OperationResult
        {
            Success = true,
            ErrorMessage = "TEMP_PASSWORD_SET:P@ssw0rd!"
        };

        result.TemporaryPassword.Should().Be("P@ssw0rd!");
        result.TemporaryPasswordSet.Should().BeTrue();
    }

    [Fact]
    public void WhenErrorMessageHasNoTempPasswordPrefixThenTemporaryPasswordIsNull()
    {
        var result = OperationResult.Failed("Access denied");

        result.TemporaryPassword.Should().BeNull();
        result.TemporaryPasswordSet.Should().BeFalse();
    }

    [Fact]
    public void WhenSucceededWithNoMessageThenTemporaryPasswordIsNull()
    {
        var result = OperationResult.Succeeded();

        result.TemporaryPassword.Should().BeNull();
        result.TemporaryPasswordSet.Should().BeFalse();
    }

    [Fact]
    public void WhenPasswordInPrefixIsEmptyStringThenTemporaryPasswordIsEmptyAndSetIsFalse()
    {
        // "TEMP_PASSWORD_SET:" with nothing after → empty string → TemporaryPasswordSet is false
        var result = new OperationResult
        {
            Success = true,
            ErrorMessage = "TEMP_PASSWORD_SET:"
        };

        result.TemporaryPassword.Should().Be(string.Empty);
        result.TemporaryPasswordSet.Should().BeFalse();
    }

    #endregion

    #region Error category helpers

    [Theory]
    [InlineData(11)]
    [InlineData(15)]
    [InlineData(20)]
    public void WhenErrorCodeIsInFileSystemRangeThenIsFileSystemErrorIsTrue(int code)
    {
        var result = OperationResult.Failed("fs error", code);

        result.IsFileSystemError.Should().BeTrue();
    }

    [Theory]
    [InlineData(10)]
    [InlineData(21)]
    [InlineData(0)]
    public void WhenErrorCodeIsOutsideFileSystemRangeThenIsFileSystemErrorIsFalse(int code)
    {
        var result = OperationResult.Failed("other", code);

        result.IsFileSystemError.Should().BeFalse();
    }

    [Theory]
    [InlineData(21)]
    [InlineData(25)]
    [InlineData(30)]
    public void WhenErrorCodeIsInArchiveRangeThenIsArchiveErrorIsTrue(int code)
    {
        var result = OperationResult.Failed("archive error", code);

        result.IsArchiveError.Should().BeTrue();
    }

    [Theory]
    [InlineData(31)]
    [InlineData(35)]
    [InlineData(40)]
    public void WhenErrorCodeIsInRegistryRangeThenIsRegistryErrorIsTrue(int code)
    {
        var result = OperationResult.Failed("registry error", code);

        result.IsRegistryError.Should().BeTrue();
    }

    [Theory]
    [InlineData(4)]
    [InlineData(12)]
    [InlineData(31)]
    [InlineData(41)]
    [InlineData(50)]
    public void WhenErrorCodeIsPermissionCodeThenIsPermissionErrorIsTrue(int code)
    {
        var result = OperationResult.Failed("perm error", code);

        result.IsPermissionError.Should().BeTrue();
    }

    #endregion

    #region GetUserFriendlyMessage

    [Fact]
    public void WhenSuccessThenGetUserFriendlyMessageReturnsSuccessText()
    {
        OperationResult.Succeeded()
            .GetUserFriendlyMessage()
            .Should().Be("Operation completed successfully");
    }

    [Fact]
    public void WhenErrorCodeIsUnknownThenGetUserFriendlyMessageFallsBackToErrorMessage()
    {
        var result = OperationResult.Failed("some raw error", -1);

        result.GetUserFriendlyMessage().Should().Be("some raw error");
    }

    [Fact]
    public void WhenErrorCodeIsProfileNotFoundThenGetUserFriendlyMessageMentionsProfile()
    {
        var result = OperationResult.Failed("msg", (int)ErrorCode.PROFILE_NOT_FOUND);

        result.GetUserFriendlyMessage().Should().Contain("Profile not found");
    }

    [Fact]
    public void WhenErrorCodeIsInsufficientPrivilegesThenGetUserFriendlyMessageMentionsAdministrator()
    {
        var result = OperationResult.Failed("msg", (int)ErrorCode.INSUFFICIENT_PRIVILEGES);

        result.GetUserFriendlyMessage().Should().Contain("Administrator");
    }

    #endregion

    #region ErrorCodeTyped

    [Fact]
    public void WhenErrorCodeMatchesEnumThenErrorCodeTypedReturnsCorrectValue()
    {
        var result = OperationResult.Failed("msg", (int)ErrorCode.ARCHIVE_CORRUPTED);

        result.ErrorCodeTyped.Should().Be(ErrorCode.ARCHIVE_CORRUPTED);
    }

    #endregion
}

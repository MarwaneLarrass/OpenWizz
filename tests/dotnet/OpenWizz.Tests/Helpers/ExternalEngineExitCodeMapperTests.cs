using FluentAssertions;
using OpenWizz.UI.Helpers;

namespace OpenWizz.Tests.Helpers;

/// <summary>
/// Tests for <see cref="ExternalEngineExitCodeMapper"/> — maps Win32 exit codes
/// from Transwiz.exe to structured results.
/// </summary>
public class ExternalEngineExitCodeMapperTests
{
    [Fact]
    public void WhenExitCodeZeroThenIsSuccessTrue()
    {
        var result = ExternalEngineExitCodeMapper.Map(0);

        result.IsSuccess.Should().BeTrue();
        result.CategoryName.Should().Be("ERROR_SUCCESS");
    }

    [Theory]
    [InlineData(2, "ERROR_FILE_NOT_FOUND")]
    [InlineData(3, "ERROR_PATH_NOT_FOUND")]
    [InlineData(5, "ERROR_ACCESS_DENIED")]
    [InlineData(87, "ERROR_INVALID_PARAMETER")]
    public void WhenKnownErrorCodeThenCategoryNameMatches(int exitCode, string expectedCategory)
    {
        var result = ExternalEngineExitCodeMapper.Map(exitCode);

        result.IsSuccess.Should().BeFalse();
        result.CategoryName.Should().Be(expectedCategory);
    }

    [Theory]
    [InlineData(2)]
    [InlineData(3)]
    [InlineData(5)]
    [InlineData(87)]
    public void WhenKnownErrorCodeThenDescriptionIsNotEmpty(int exitCode)
    {
        var result = ExternalEngineExitCodeMapper.Map(exitCode);

        result.Description.Should().NotBeNullOrWhiteSpace();
    }

    [Fact]
    public void WhenUnknownExitCodeThenIsSuccessFalse()
    {
        var result = ExternalEngineExitCodeMapper.Map(9999);

        result.IsSuccess.Should().BeFalse();
        result.CategoryName.Should().Contain("9999");
    }

    [Fact]
    public void WhenExitCodeFiveThenDescriptionMentionsAdministrator()
    {
        var result = ExternalEngineExitCodeMapper.Map(5);

        result.Description.Should().Contain("administrator", Exactly.Once());
    }

    [Fact]
    public void WhenExitCodeEightySevenThenDescriptionMentionsXml()
    {
        var result = ExternalEngineExitCodeMapper.Map(87);

        result.Description.Should().ContainAny("XML", "syntax");
    }

    [Fact]
    public void WhenAllResultsThenExitCodeIsPreserved()
    {
        int[] codes = [0, 2, 3, 5, 87, 42];

        foreach (int code in codes)
        {
            ExternalEngineExitCodeMapper.Map(code).ExitCode.Should().Be(code);
        }
    }
}

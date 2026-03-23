using FluentAssertions;
using OpenWizz.Core;
using OpenWizz.Core.Impl;

namespace OpenWizz.Tests.Core;

/// <summary>
/// Tests for <see cref="ExternalEngineConfigGenerator"/> — XML generation, encoding,
/// and conditional overwrite logic.
/// </summary>
public class ExternalEngineConfigGeneratorTests
{
    private static ExternalEngineConfig CreateDefaultConfig() => new()
    {
        TranswizExePath = @"C:\Program Files\Transwiz\Transwiz.exe"
    };

    #region XML Structure

    [Fact]
    public void WhenDefaultConfigThenXmlContainsSilentTrue()
    {
        var config = CreateDefaultConfig();

        string xml = ExternalEngineConfigGenerator.BuildXml(config);

        xml.Should().Contain("<Silent>True</Silent>");
    }

    [Fact]
    public void WhenDefaultConfigThenXmlContainsNoRebootTrue()
    {
        var config = CreateDefaultConfig();

        string xml = ExternalEngineConfigGenerator.BuildXml(config);

        xml.Should().Contain("<NoReboot>True</NoReboot>");
    }

    [Fact]
    public void WhenDefaultConfigThenXmlContainsOstExclusion()
    {
        var config = CreateDefaultConfig();

        string xml = ExternalEngineConfigGenerator.BuildXml(config);

        xml.Should().Contain("<Exclude>*.ost</Exclude>");
    }

    [Fact]
    public void WhenSpanDisabledThenXmlContainsSpanFalse()
    {
        var config = CreateDefaultConfig() with { SpanDisabled = true };

        string xml = ExternalEngineConfigGenerator.BuildXml(config);

        xml.Should().Contain("<Span>False</Span>");
    }

    [Fact]
    public void WhenSpanEnabledThenXmlContainsSpanTrue()
    {
        var config = CreateDefaultConfig() with { SpanDisabled = false };

        string xml = ExternalEngineConfigGenerator.BuildXml(config);

        xml.Should().Contain("<Span>True</Span>");
    }

    #endregion

    #region Overwrite Mode

    [Fact]
    public void WhenOverwriteModeThenXmlContainsOverWriteTrue()
    {
        var config = CreateDefaultConfig() with
        {
            OverwriteMode = ExternalEngineOverwriteMode.Overwrite
        };

        string xml = ExternalEngineConfigGenerator.BuildXml(config);

        xml.Should().Contain("<OverWrite>True</OverWrite>");
        xml.Should().NotContain("<NoRestore>");
    }

    [Fact]
    public void WhenNonDestructiveModeThenXmlContainsOverWriteFalseAndNoRestoreTrue()
    {
        var config = CreateDefaultConfig() with
        {
            OverwriteMode = ExternalEngineOverwriteMode.NonDestructive
        };

        string xml = ExternalEngineConfigGenerator.BuildXml(config);

        xml.Should().Contain("<OverWrite>False</OverWrite>");
        xml.Should().Contain("<NoRestore>True</NoRestore>");
    }

    #endregion

    #region Target Mapping

    [Fact]
    public void WhenAssignToSpecifiedThenXmlContainsAssignTo()
    {
        var config = CreateDefaultConfig() with
        {
            AssignTo = "test1"
        };

        string xml = ExternalEngineConfigGenerator.BuildXml(config);

        xml.Should().Contain("<AssignTo>test1</AssignTo>");
    }

    [Fact]
    public void WhenAssignToNotSpecifiedThenXmlDoesNotContainAssignTo()
    {
        var config = CreateDefaultConfig(); // default has AssignTo = null

        string xml = ExternalEngineConfigGenerator.BuildXml(config);

        xml.Should().NotContain("AssignTo");
    }

    #endregion

    #region Encoding

    [Fact]
    public void WhenBuildXmlThenDeclarationSpecifiesUtf8()
    {
        var config = CreateDefaultConfig();

        string xml = ExternalEngineConfigGenerator.BuildXml(config);

        xml.Should().Contain("encoding=\"utf-8\"");
    }

    #endregion

    #region Exclusion Patterns

    [Fact]
    public void WhenMultipleExcludePatternsThenAllAreEmitted()
    {
        var config = CreateDefaultConfig() with
        {
            ExcludePatterns = ["*.ost", "*.tmp", "thumbs.db"]
        };

        string xml = ExternalEngineConfigGenerator.BuildXml(config);

        xml.Should().Contain("<Exclude>*.ost</Exclude>");
        xml.Should().Contain("<Exclude>*.tmp</Exclude>");
        xml.Should().Contain("<Exclude>thumbs.db</Exclude>");
    }

    [Fact]
    public void WhenEmptyExcludePatternThenItIsSkipped()
    {
        var config = CreateDefaultConfig() with
        {
            ExcludePatterns = ["*.ost", "", "  "]
        };

        string xml = ExternalEngineConfigGenerator.BuildXml(config);

        // Only the non-empty pattern should appear
        int excludeCount = xml.Split("<Exclude>").Length - 1;
        excludeCount.Should().Be(1);
    }

    #endregion

    #region Null Guard

    [Fact]
    public void WhenNullConfigThenThrowsArgumentNullException()
    {
        var act = () => ExternalEngineConfigGenerator.GenerateConfigFile(null!);

        act.Should().Throw<ArgumentNullException>()
            .WithParameterName("config");
    }

    #endregion
}

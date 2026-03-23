using FluentAssertions;
using OpenWizz.UI.Helpers;

namespace OpenWizz.Tests.Helpers;

/// <summary>
/// Tests for <see cref="ExternalEngineLogParser"/> — detects "Merge complete!",
/// error lines, and warning lines from Transwiz log output.
/// </summary>
public class ExternalEngineLogParserTests
{
    #region Merge Detection

    [Fact]
    public void WhenLogContainsMergeCompleteThenMergeCompletedIsTrue()
    {
        string[] lines =
        [
            "Starting restore...",
            "Extracting files...",
            "Translating SIDs...",
            "Merge complete!",
            "Done."
        ];

        var result = ExternalEngineLogParser.ParseLines(lines);

        result.MergeCompleted.Should().BeTrue();
    }

    [Fact]
    public void WhenLogDoesNotContainMergeCompleteThenMergeCompletedIsFalse()
    {
        string[] lines =
        [
            "Starting restore...",
            "Extracting files...",
            "Done."
        ];

        var result = ExternalEngineLogParser.ParseLines(lines);

        result.MergeCompleted.Should().BeFalse();
    }

    [Fact]
    public void WhenMergeCompleteIsCaseInsensitiveThenDetected()
    {
        string[] lines = ["MERGE COMPLETE!"];

        var result = ExternalEngineLogParser.ParseLines(lines);

        result.MergeCompleted.Should().BeTrue();
    }

    #endregion

    #region Error Detection

    [Fact]
    public void WhenLineContainsErrorKeywordThenAddedToErrorLines()
    {
        string[] lines =
        [
            "Copying files...",
            "Error: Cannot access file C:\\Users\\test\\locked.dat",
            "Done."
        ];

        var result = ExternalEngineLogParser.ParseLines(lines);

        result.ErrorLines.Should().ContainSingle()
            .Which.Should().Contain("Cannot access file");
    }

    [Fact]
    public void WhenLineContainsFailedKeywordThenAddedToErrorLines()
    {
        string[] lines = ["Operation failed for registry key HKLM\\SOFTWARE"];

        var result = ExternalEngineLogParser.ParseLines(lines);

        result.ErrorLines.Should().HaveCount(1);
    }

    #endregion

    #region Warning Detection

    [Fact]
    public void WhenLineContainsWarningKeywordThenAddedToWarningLines()
    {
        string[] lines = ["Warning: Skipping reparse point at Documents"];

        var result = ExternalEngineLogParser.ParseLines(lines);

        result.WarningLines.Should().ContainSingle();
    }

    [Fact]
    public void WhenLineContainsSkippedKeywordThenAddedToWarningLines()
    {
        string[] lines = ["Skipped file: C:\\Users\\test\\outlook.ost"];

        var result = ExternalEngineLogParser.ParseLines(lines);

        result.WarningLines.Should().ContainSingle();
    }

    #endregion

    #region Line Count

    [Fact]
    public void WhenParsedThenTotalLinesParsedEqualsInputLength()
    {
        string[] lines = ["Line 1", "Line 2", "Line 3"];

        var result = ExternalEngineLogParser.ParseLines(lines);

        result.TotalLinesParsed.Should().Be(3);
    }

    #endregion

    #region Empty / Blank Lines

    [Fact]
    public void WhenEmptyArrayThenReturnsDefaultAnalysis()
    {
        var result = ExternalEngineLogParser.ParseLines([]);

        result.MergeCompleted.Should().BeFalse();
        result.ErrorLines.Should().BeEmpty();
        result.WarningLines.Should().BeEmpty();
        result.TotalLinesParsed.Should().Be(0);
    }

    [Fact]
    public void WhenOnlyBlankLinesThenNoErrorsOrWarnings()
    {
        string[] lines = ["", "   ", "\t"];

        var result = ExternalEngineLogParser.ParseLines(lines);

        result.ErrorLines.Should().BeEmpty();
        result.WarningLines.Should().BeEmpty();
    }

    #endregion

    #region Null Guard

    [Fact]
    public void WhenNullLinesThenThrowsArgumentNullException()
    {
        var act = () => ExternalEngineLogParser.ParseLines(null!);

        act.Should().Throw<ArgumentNullException>();
    }

    #endregion
}

using FluentAssertions;
using NSubstitute;
using OpenWizz.UI;

namespace OpenWizz.Tests.Helpers;

/// <summary>
/// Tests for <see cref="ImportPresetManager"/> — preset configuration values and
/// bridge delegation when a preset is applied.
/// </summary>
public class ImportPresetManagerTests
{
    #region GetEssentialConfig

    [Fact]
    public void WhenEssentialConfigIsRetrievedThenDocumentsAndDesktopAreEnabled()
    {
        var config = ImportPresetManager.GetEssentialConfig();

        config.Documents.Should().BeTrue();
        config.Desktop.Should().BeTrue();
    }

    [Fact]
    public void WhenEssentialConfigIsRetrievedThenDownloadsAndMediaAreDisabled()
    {
        var config = ImportPresetManager.GetEssentialConfig();

        config.Downloads.Should().BeFalse();
        config.Pictures.Should().BeFalse();
        config.Videos.Should().BeFalse();
        config.Music.Should().BeFalse();
    }

    [Fact]
    public void WhenEssentialConfigIsRetrievedThenRegistryIsDisabled()
    {
        ImportPresetManager.GetEssentialConfig().Registry.Should().BeFalse();
    }

    [Fact]
    public void WhenEssentialConfigIsRetrievedThenWiFiIsEnabled()
    {
        ImportPresetManager.GetEssentialConfig().WiFi.Should().BeTrue();
    }

    [Fact]
    public void WhenEssentialConfigIsRetrievedThenAppDataLocalLowIsDisabled()
    {
        ImportPresetManager.GetEssentialConfig().AppDataLocalLow.Should().BeFalse();
    }

    #endregion

    #region GetQuickConfig

    [Fact]
    public void WhenQuickConfigIsRetrievedThenDownloadsIsEnabled()
    {
        ImportPresetManager.GetQuickConfig().Downloads.Should().BeTrue();
    }

    [Fact]
    public void WhenQuickConfigIsRetrievedThenAppDataLocalLowIsEnabled()
    {
        ImportPresetManager.GetQuickConfig().AppDataLocalLow.Should().BeTrue();
    }

    [Fact]
    public void WhenQuickConfigIsRetrievedThenRegistryIsDisabled()
    {
        ImportPresetManager.GetQuickConfig().Registry.Should().BeFalse();
    }

    [Fact]
    public void WhenQuickConfigIsRetrievedThenMediaFoldersAreDisabled()
    {
        var config = ImportPresetManager.GetQuickConfig();

        config.Pictures.Should().BeFalse();
        config.Videos.Should().BeFalse();
        config.Music.Should().BeFalse();
    }

    #endregion

    #region GetCompleteConfig

    [Fact]
    public void WhenCompleteConfigIsRetrievedThenAllFoldersAreEnabled()
    {
        var config = ImportPresetManager.GetCompleteConfig();

        config.Documents.Should().BeTrue();
        config.Desktop.Should().BeTrue();
        config.Downloads.Should().BeTrue();
        config.Pictures.Should().BeTrue();
        config.Videos.Should().BeTrue();
        config.Music.Should().BeTrue();
        config.Favorites.Should().BeTrue();
        config.AppDataRoaming.Should().BeTrue();
        config.AppDataLocal.Should().BeTrue();
        config.AppDataLocalLow.Should().BeTrue();
    }

    [Fact]
    public void WhenCompleteConfigIsRetrievedThenRegistryAndWiFiAreEnabled()
    {
        var config = ImportPresetManager.GetCompleteConfig();

        config.Registry.Should().BeTrue();
        config.WiFi.Should().BeTrue();
    }

    #endregion

    #region ApplyEssentialPreset — bridge delegation

    [Fact]
    public void WhenEssentialPresetIsAppliedThenBridgeReceivesDocumentsTrue()
    {
        var bridge = Substitute.For<IUIBridge>();
        bridge.Localize(Arg.Any<string>()).Returns("preset");
        bridge.Localize(Arg.Any<string>(), Arg.Any<string>()).Returns("status");
        var sut = new ImportPresetManager(bridge);

        sut.ApplyEssentialPreset();

        bridge.Received().SetCheckBox("ImportDocumentsCheck", true);
    }

    [Fact]
    public void WhenEssentialPresetIsAppliedThenBridgeReceivesDownloadsFalse()
    {
        var bridge = Substitute.For<IUIBridge>();
        bridge.Localize(Arg.Any<string>()).Returns("preset");
        bridge.Localize(Arg.Any<string>(), Arg.Any<string>()).Returns("status");
        var sut = new ImportPresetManager(bridge);

        sut.ApplyEssentialPreset();

        bridge.Received().SetCheckBox("ImportDownloadsCheck", false);
    }

    [Fact]
    public void WhenEssentialPresetIsAppliedThenBridgeSetStatusIsCalledOnce()
    {
        var bridge = Substitute.For<IUIBridge>();
        bridge.Localize(Arg.Any<string>()).Returns("Essential");
        bridge.Localize(Arg.Any<string>(), Arg.Any<string>()).Returns("Preset applied: Essential");
        var sut = new ImportPresetManager(bridge);

        sut.ApplyEssentialPreset();

        bridge.Received(1).SetStatus(Arg.Any<string>(), false);
    }

    #endregion

    #region ApplyCompletePreset — bridge delegation

    [Fact]
    public void WhenCompletePresetIsAppliedThenBridgeReceivesRegistryTrue()
    {
        var bridge = Substitute.For<IUIBridge>();
        bridge.Localize(Arg.Any<string>()).Returns("preset");
        bridge.Localize(Arg.Any<string>(), Arg.Any<string>()).Returns("status");
        var sut = new ImportPresetManager(bridge);

        sut.ApplyCompletePreset();

        bridge.Received().SetCheckBox("ImportRegistryCheck", true);
    }

    [Fact]
    public void WhenCompletePresetIsAppliedThenBridgeReceivesAllMediaTrue()
    {
        var bridge = Substitute.For<IUIBridge>();
        bridge.Localize(Arg.Any<string>()).Returns("preset");
        bridge.Localize(Arg.Any<string>(), Arg.Any<string>()).Returns("status");
        var sut = new ImportPresetManager(bridge);

        sut.ApplyCompletePreset();

        bridge.Received().SetCheckBox("ImportPicturesCheck", true);
        bridge.Received().SetCheckBox("ImportVideosCheck", true);
        bridge.Received().SetCheckBox("ImportMusicCheck", true);
    }

    #endregion

    #region Constructor guard

    [Fact]
    public void WhenBridgeIsNullThenConstructorThrowsArgumentNullException()
    {
        var act = () => new ImportPresetManager(null!);

        act.Should().Throw<ArgumentNullException>()
            .WithParameterName("bridge");
    }

    #endregion
}

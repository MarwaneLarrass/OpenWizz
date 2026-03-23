using FluentAssertions;
using OpenWizz.UI.Services;

namespace OpenWizz.Tests.Services;

/// <summary>
/// Tests for <see cref="DllDiagnostics"/> summary and suggestion logic.
/// </summary>
public class DllDiagnosticsTests
{
    [Fact]
    public void WhenDllIsLoadedThenSummaryContainsCheckmark()
    {
        var diag = new DllDiagnostics
        {
            IsLoaded = true,
            LoadedPath = @"C:\App\OpenWizz.dll",
            FallbackMode = FallbackMode.None
        };

        diag.GetSummary().Should().Contain("Native DLL loaded");
    }

    [Fact]
    public void WhenDllIsNotLoadedAndFallbackIsManagedBasicThenSummaryShowsWarning()
    {
        var diag = new DllDiagnostics
        {
            IsLoaded = false,
            FallbackMode = FallbackMode.ManagedBasic,
            ErrorMessage = "DLL not found"
        };

        diag.GetSummary().Should().Contain("fallback mode");
    }

    [Fact]
    public void WhenDllIsNotLoadedAndFallbackIsUnavailableThenSummaryShowsError()
    {
        var diag = new DllDiagnostics
        {
            IsLoaded = false,
            FallbackMode = FallbackMode.Unavailable,
            ErrorMessage = "Missing dependency"
        };

        diag.GetSummary().Should().Contain("not available");
    }

    [Fact]
    public void WhenDllIsLoadedThenResolutionSuggestionsAreEmpty()
    {
        var diag = new DllDiagnostics
        {
            IsLoaded = true,
            FallbackMode = FallbackMode.None
        };

        diag.GetResolutionSuggestions().Should().BeEmpty();
    }

    [Fact]
    public void WhenDllIsNotLoadedThenResolutionSuggestionsAreNotEmpty()
    {
        var diag = new DllDiagnostics
        {
            IsLoaded = false,
            FallbackMode = FallbackMode.Unavailable,
            ErrorMessage = "Not found"
        };

        diag.GetResolutionSuggestions().Should().NotBeEmpty();
    }

    [Fact]
    public void WhenDefaultConstructedThenSearchedPathsIsEmptyArray()
    {
        var diag = new DllDiagnostics();

        diag.SearchedPaths.Should().BeEmpty();
        diag.AvailableFeatures.Should().BeEmpty();
        diag.UnavailableFeatures.Should().BeEmpty();
    }
}

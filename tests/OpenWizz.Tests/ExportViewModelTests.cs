// ============================================================================
// ExportViewModelTests.cs - Unit tests for ExportViewModel logic
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

using System.Collections.ObjectModel;
using FluentAssertions;
using OpenWizz.UI.ViewModels;
using Xunit;

namespace OpenWizz.Tests;

/// <summary>
/// Tests for <see cref="ExportViewModel"/> property defaults and validation logic.
/// Native interop calls are not exercised here — only pure ViewModel state.
/// </summary>
public class ExportViewModelTests
{
    [Fact]
    public void DefaultState_AllIncludeFlagsAreTrue()
    {
        var vm = CreateViewModel();

        vm.IncludeDocuments.Should().BeTrue();
        vm.IncludeDesktop.Should().BeTrue();
        vm.IncludeDownloads.Should().BeTrue();
        vm.IncludePictures.Should().BeTrue();
        vm.IncludeVideos.Should().BeTrue();
        vm.IncludeMusic.Should().BeTrue();
        vm.IncludeAppData.Should().BeTrue();
        vm.IncludeRegistry.Should().BeTrue();
    }

    [Fact]
    public void DefaultState_CompressionIsEnabled()
    {
        var vm = CreateViewModel();

        vm.CompressOutput.Should().BeTrue();
    }

    [Fact]
    public void DefaultState_FullCopyIsDisabled()
    {
        var vm = CreateViewModel();

        vm.FullCopy.Should().BeFalse();
    }

    [Fact]
    public void DefaultState_IsNotExporting()
    {
        var vm = CreateViewModel();

        vm.IsExporting.Should().BeFalse();
        vm.CanExport.Should().BeTrue();
        vm.Progress.Should().Be(0);
    }

    [Fact]
    public void SelectedProfiles_StartsEmpty()
    {
        var vm = CreateViewModel();

        vm.SelectedProfiles.Should().NotBeNull();
        vm.SelectedProfiles.Should().BeEmpty();
    }

    // --------------------------------------------------
    // Helper: create an ExportViewModel without native DLL.
    // The ExportViewModel constructor requires ICoreApiService.
    // We use CoreApiService which falls back to managed mode.
    // --------------------------------------------------
    private static ExportViewModel CreateViewModel()
    {
        var coreApi = new OpenWizz.UI.Services.CoreApiService();
        return new ExportViewModel(coreApi);
    }
}

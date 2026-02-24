/*
    Copyright (C) 2026 Sartome

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

/*
    Copyright (C) 2026 Sartome

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

using System;

using CommunityToolkit.Mvvm.ComponentModel;
using FluentAssertions;
using NSubstitute;
using OpenWizz.UI.Services;
using OpenWizz.UI.ViewModels;
using Xunit;

namespace OpenWizz.UI.ViewModels.UnitTests;


/// <summary>
/// Unit tests for AdvancedViewModel class
/// </summary>
public sealed partial class AdvancedViewModelTests
{
    /// <summary>
    /// Tests that the constructor with null coreApi parameter creates a default CoreApiService instance
    /// and initializes the output text properly.
    /// </summary>
    [Fact]
    public void Constructor_WithNullCoreApi_InitializesSuccessfully()
    {
        // Arrange & Act
        var viewModel = new AdvancedViewModel(null);

        // Assert
        viewModel.Should().NotBeNull();
        viewModel.OutputText.Should().NotBeNullOrEmpty();
    }

    /// <summary>
    /// Tests that the constructor with a provided coreApi instance uses that instance
    /// and calls GetVersion on it during initialization.
    /// </summary>
    [Fact]
    public void Constructor_WithProvidedCoreApi_UsesProvidedInstanceAndCallsGetVersion()
    {
        // Arrange
        var coreApiMock = Substitute.For<ICoreApiService>();
        var testVersion = "1.2.3.4";
        coreApiMock.GetVersion().Returns(testVersion);

        // Act
        var viewModel = new AdvancedViewModel(coreApiMock);

        // Assert
        viewModel.Should().NotBeNull();
        coreApiMock.Received(1).GetVersion();
        viewModel.OutputText.Should().Contain(testVersion);
    }

    /// <summary>
    /// Tests that when the provided coreApi's GetVersion returns null,
    /// the output text displays "N/A" for the version.
    /// </summary>
    [Fact]
    public void Constructor_WhenCoreApiGetVersionReturnsNull_DisplaysNA()
    {
        // Arrange
        var coreApiMock = Substitute.For<ICoreApiService>();
        coreApiMock.GetVersion().Returns((string?)null);

        // Act
        var viewModel = new AdvancedViewModel(coreApiMock);

        // Assert
        viewModel.Should().NotBeNull();
        coreApiMock.Received(1).GetVersion();
        viewModel.OutputText.Should().Contain("N/A");
    }

    /// <summary>
    /// Tests that when the provided coreApi's GetVersion returns an empty string,
    /// the output text includes that empty version string.
    /// </summary>
    [Fact]
    public void Constructor_WhenCoreApiGetVersionReturnsEmptyString_DisplaysEmptyVersion()
    {
        // Arrange
        var coreApiMock = Substitute.For<ICoreApiService>();
        coreApiMock.GetVersion().Returns(string.Empty);

        // Act
        var viewModel = new AdvancedViewModel(coreApiMock);

        // Assert
        viewModel.Should().NotBeNull();
        coreApiMock.Received(1).GetVersion();
        viewModel.OutputText.Should().NotBeNullOrEmpty();
    }

    /// <summary>
    /// Tests that the constructor properly initializes the OutputText property with initialization messages.
    /// </summary>
    [Fact]
    public void Constructor_InitializesOutputTextWithWelcomeMessages()
    {
        // Arrange
        var coreApiMock = Substitute.For<ICoreApiService>();
        coreApiMock.GetVersion().Returns("1.0.0");

        // Act
        var viewModel = new AdvancedViewModel(coreApiMock);

        // Assert
        viewModel.OutputText.Should().NotBeNullOrEmpty();
        viewModel.OutputText.Should().Contain("OpenWizz Command Line Interface");
        viewModel.OutputText.Should().Contain("Version:");
        viewModel.OutputText.Should().Contain("help");
    }

    /// <summary>
    /// Tests that the constructor initializes the viewmodel as an ObservableObject
    /// and OutputText property is observable.
    /// </summary>
    [Fact]
    public void Constructor_InitializesAsObservableObject()
    {
        // Arrange
        var coreApiMock = Substitute.For<ICoreApiService>();
        coreApiMock.GetVersion().Returns("1.0.0");

        // Act
        var viewModel = new AdvancedViewModel(coreApiMock);

        // Assert
        viewModel.Should().BeAssignableTo<ObservableObject>();
    }

    /// <summary>
    /// Tests that the constructor with null coreApi does not throw any exception.
    /// </summary>
    [Fact]
    public void Constructor_WithNullCoreApi_DoesNotThrowException()
    {
        // Arrange & Act
        Action act = () => new AdvancedViewModel(null);

        // Assert
        act.Should().NotThrow();
    }

    /// <summary>
    /// Tests that the constructor with a valid coreApi does not throw any exception.
    /// </summary>
    [Fact]
    public void Constructor_WithValidCoreApi_DoesNotThrowException()
    {
        // Arrange
        var coreApiMock = Substitute.For<ICoreApiService>();
        coreApiMock.GetVersion().Returns("1.0.0");

        // Act
        Action act = () => new AdvancedViewModel(coreApiMock);

        // Assert
        act.Should().NotThrow();
    }

    /// <summary>
    /// Verifies that the parameterless constructor successfully creates an instance
    /// of AdvancedViewModel without throwing any exceptions.
    /// </summary>
    [Fact]
    public void Constructor_WithNoParameters_CreatesInstance()
    {
        // Act
        var sut = new AdvancedViewModel();

        // Assert
        sut.Should().NotBeNull();
        sut.Should().BeAssignableTo<ObservableObject>();
    }

    /// <summary>
    /// Verifies that the parameterless constructor initializes the OutputText property
    /// to a non-null and non-empty value by calling InitializeOutput during construction.
    /// </summary>
    [Fact]
    public void Constructor_WithNoParameters_InitializesOutputText()
    {
        // Act
        var sut = new AdvancedViewModel();

        // Assert
        sut.OutputText.Should().NotBeNullOrWhiteSpace();
    }

    /// <summary>
    /// Verifies that the parameterless constructor sets the CommandText property
    /// to null as its default value.
    /// </summary>
    [Fact]
    public void Constructor_WithNoParameters_SetsCommandTextToNull()
    {
        // Act
        var sut = new AdvancedViewModel();

        // Assert
        sut.CommandText.Should().BeNull();
    }

    /// <summary>
    /// Verifies that the parameterless constructor sets the IsExecuting property
    /// to false as its default value.
    /// </summary>
    [Fact]
    public void Constructor_WithNoParameters_SetsIsExecutingToFalse()
    {
        // Act
        var sut = new AdvancedViewModel();

        // Assert
        sut.IsExecuting.Should().BeFalse();
    }
}
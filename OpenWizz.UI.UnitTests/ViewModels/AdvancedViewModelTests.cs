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
using System.Text;
using System.Threading.Tasks;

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

using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using Microsoft.VisualStudio.TestTools.UnitTesting;
using Moq;
using OpenWizz.UI.Interop;
using OpenWizz.UI.Resources;
using OpenWizz.UI.Services;
using OpenWizz.UI.ViewModels;

namespace OpenWizz.UI.ViewModels.UnitTests;


/// <summary>
/// Unit tests for AdvancedViewModel class
/// </summary>
[TestClass]
public sealed partial class AdvancedViewModelTests
{
    /// <summary>
    /// Tests that the constructor successfully creates an instance when coreApi parameter is null.
    /// Verifies that a new CoreApiService is created internally and OutputText is initialized.
    /// </summary>
    [TestMethod]
    public void Constructor_WithNullCoreApi_CreatesInstanceSuccessfully()
    {
        // Arrange & Act
        var viewModel = new AdvancedViewModel(null);

        // Assert
        Assert.IsNotNull(viewModel);
        Assert.IsNotNull(viewModel.OutputText);
        Assert.IsFalse(string.IsNullOrWhiteSpace(viewModel.OutputText));
    }

    /// <summary>
    /// Tests that the constructor successfully creates an instance when a mocked ICoreApiService is provided.
    /// Verifies that the provided service is used and OutputText contains the version from the mocked service.
    /// </summary>
    [TestMethod]
    public void Constructor_WithMockedCoreApi_UsesProvidedServiceAndInitializesOutput()
    {
        // Arrange
        var mockCoreApi = new Mock<ICoreApiService>();
        mockCoreApi.Setup(x => x.GetVersion()).Returns("1.2.3");

        // Act
        var viewModel = new AdvancedViewModel(mockCoreApi.Object);

        // Assert
        Assert.IsNotNull(viewModel);
        Assert.IsNotNull(viewModel.OutputText);
        Assert.IsTrue(viewModel.OutputText.Contains("1.2.3"));
        mockCoreApi.Verify(x => x.GetVersion(), Times.Once);
    }

    /// <summary>
    /// Tests that the constructor handles the case when the provided ICoreApiService.GetVersion() returns null.
    /// Verifies that OutputText contains "N/A" as the fallback version string.
    /// </summary>
    [TestMethod]
    public void Constructor_WithMockedCoreApiReturningNullVersion_ShowsNA()
    {
        // Arrange
        var mockCoreApi = new Mock<ICoreApiService>();
        mockCoreApi.Setup(x => x.GetVersion()).Returns((string?)null);

        // Act
        var viewModel = new AdvancedViewModel(mockCoreApi.Object);

        // Assert
        Assert.IsNotNull(viewModel);
        Assert.IsNotNull(viewModel.OutputText);
        Assert.IsTrue(viewModel.OutputText.Contains("N/A"));
        mockCoreApi.Verify(x => x.GetVersion(), Times.Once);
    }

    /// <summary>
    /// Tests that the constructor handles the case when the provided ICoreApiService.GetVersion() returns an empty string.
    /// Verifies that OutputText is initialized and the GetVersion method was called.
    /// </summary>
    [TestMethod]
    public void Constructor_WithMockedCoreApiReturningEmptyVersion_InitializesOutput()
    {
        // Arrange
        var mockCoreApi = new Mock<ICoreApiService>();
        mockCoreApi.Setup(x => x.GetVersion()).Returns(string.Empty);

        // Act
        var viewModel = new AdvancedViewModel(mockCoreApi.Object);

        // Assert
        Assert.IsNotNull(viewModel);
        Assert.IsNotNull(viewModel.OutputText);
        Assert.IsFalse(string.IsNullOrWhiteSpace(viewModel.OutputText));
        mockCoreApi.Verify(x => x.GetVersion(), Times.Once);
    }

    /// <summary>
    /// Tests that the constructor handles the case when the provided ICoreApiService.GetVersion() returns whitespace.
    /// Verifies that OutputText is initialized properly.
    /// </summary>
    [TestMethod]
    public void Constructor_WithMockedCoreApiReturningWhitespaceVersion_InitializesOutput()
    {
        // Arrange
        var mockCoreApi = new Mock<ICoreApiService>();
        mockCoreApi.Setup(x => x.GetVersion()).Returns("   ");

        // Act
        var viewModel = new AdvancedViewModel(mockCoreApi.Object);

        // Assert
        Assert.IsNotNull(viewModel);
        Assert.IsNotNull(viewModel.OutputText);
        Assert.IsTrue(viewModel.OutputText.Contains("   "));
        mockCoreApi.Verify(x => x.GetVersion(), Times.Once);
    }

    /// <summary>
    /// Tests that the constructor initializes all expected properties when coreApi is null.
    /// Verifies that CommandText, OutputText, and IsExecuting properties have correct initial values.
    /// </summary>
    [TestMethod]
    public void Constructor_WithNullCoreApi_InitializesAllProperties()
    {
        // Arrange & Act
        var viewModel = new AdvancedViewModel(null);

        // Assert
        Assert.IsNotNull(viewModel);
        Assert.IsNull(viewModel.CommandText);
        Assert.IsNotNull(viewModel.OutputText);
        Assert.IsFalse(viewModel.IsExecuting);
    }

    /// <summary>
    /// Tests that the constructor initializes all expected properties when a mocked ICoreApiService is provided.
    /// Verifies that CommandText, OutputText, and IsExecuting properties have correct initial values.
    /// </summary>
    [TestMethod]
    public void Constructor_WithMockedCoreApi_InitializesAllProperties()
    {
        // Arrange
        var mockCoreApi = new Mock<ICoreApiService>();
        mockCoreApi.Setup(x => x.GetVersion()).Returns("2.0.0");

        // Act
        var viewModel = new AdvancedViewModel(mockCoreApi.Object);

        // Assert
        Assert.IsNotNull(viewModel);
        Assert.IsNull(viewModel.CommandText);
        Assert.IsNotNull(viewModel.OutputText);
        Assert.IsFalse(viewModel.IsExecuting);
    }

    /// <summary>
    /// Tests that the constructor properly handles a version string with special characters.
    /// Verifies that OutputText contains the special version string.
    /// </summary>
    [TestMethod]
    public void Constructor_WithMockedCoreApiReturningSpecialCharactersVersion_InitializesOutput()
    {
        // Arrange
        var mockCoreApi = new Mock<ICoreApiService>();
        string specialVersion = "1.0-beta+build.123!@#";
        mockCoreApi.Setup(x => x.GetVersion()).Returns(specialVersion);

        // Act
        var viewModel = new AdvancedViewModel(mockCoreApi.Object);

        // Assert
        Assert.IsNotNull(viewModel);
        Assert.IsNotNull(viewModel.OutputText);
        Assert.IsTrue(viewModel.OutputText.Contains(specialVersion));
        mockCoreApi.Verify(x => x.GetVersion(), Times.Once);
    }

    /// <summary>
    /// Tests that the constructor properly handles a very long version string.
    /// Verifies that OutputText contains the long version string without truncation.
    /// </summary>
    [TestMethod]
    public void Constructor_WithMockedCoreApiReturningLongVersion_InitializesOutput()
    {
        // Arrange
        var mockCoreApi = new Mock<ICoreApiService>();
        string longVersion = new string('A', 1000);
        mockCoreApi.Setup(x => x.GetVersion()).Returns(longVersion);

        // Act
        var viewModel = new AdvancedViewModel(mockCoreApi.Object);

        // Assert
        Assert.IsNotNull(viewModel);
        Assert.IsNotNull(viewModel.OutputText);
        Assert.IsTrue(viewModel.OutputText.Contains(longVersion));
        mockCoreApi.Verify(x => x.GetVersion(), Times.Once);
    }

    /// <summary>
    /// Tests that the parameterless constructor successfully initializes the AdvancedViewModel.
    /// Verifies that the constructor completes without throwing exceptions and that the object is in a valid state.
    /// Expected result: Constructor completes successfully.
    /// </summary>
    [TestMethod]
    public void AdvancedViewModel_ParameterlessConstructor_InitializesSuccessfully()
    {
        // Arrange & Act
        AdvancedViewModel? viewModel = null;

        // Act
        viewModel = new AdvancedViewModel();

        // Assert
        Assert.IsNotNull(viewModel);
    }

    /// <summary>
    /// Tests that the parameterless constructor initializes the OutputText property.
    /// Verifies that OutputText is not null after construction, indicating InitializeOutput was called.
    /// Expected result: OutputText property is initialized and not null.
    /// </summary>
    [TestMethod]
    public void AdvancedViewModel_ParameterlessConstructor_InitializesOutputText()
    {
        // Arrange & Act
        var viewModel = new AdvancedViewModel();

        // Assert
        Assert.IsNotNull(viewModel.OutputText);
    }

    /// <summary>
    /// Tests that the parameterless constructor initializes IsExecuting to false.
    /// Verifies the initial state of the IsExecuting property.
    /// Expected result: IsExecuting is false after construction.
    /// </summary>
    [TestMethod]
    public void AdvancedViewModel_ParameterlessConstructor_InitializesIsExecutingToFalse()
    {
        // Arrange & Act
        var viewModel = new AdvancedViewModel();

        // Assert
        Assert.IsFalse(viewModel.IsExecuting);
    }

    /// <summary>
    /// Tests that the parameterless constructor leaves CommandText as null.
    /// Verifies the initial state of the CommandText property.
    /// Expected result: CommandText is null after construction.
    /// </summary>
    [TestMethod]
    public void AdvancedViewModel_ParameterlessConstructor_CommandTextIsNull()
    {
        // Arrange & Act
        var viewModel = new AdvancedViewModel();

        // Assert
        Assert.IsNull(viewModel.CommandText);
    }

    /// <summary>
    /// Tests that the parameterless constructor produces non-empty OutputText.
    /// Verifies that initialization messages are present in OutputText.
    /// Expected result: OutputText contains initialization content.
    /// </summary>
    [TestMethod]
    public void AdvancedViewModel_ParameterlessConstructor_OutputTextIsNotEmpty()
    {
        // Arrange & Act
        var viewModel = new AdvancedViewModel();

        // Assert
        Assert.IsFalse(string.IsNullOrWhiteSpace(viewModel.OutputText));
    }
}
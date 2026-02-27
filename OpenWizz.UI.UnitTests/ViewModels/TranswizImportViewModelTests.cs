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
using Microsoft.VisualStudio.TestTools.UnitTesting;
using Moq;
using OpenWizz.Core;
using OpenWizz.UI.ViewModels;


namespace OpenWizz.UI.ViewModels.UnitTests;

/// <summary>
/// Unit tests for <see cref="TranswizImportViewModel"/>.
/// </summary>
[TestClass]
public sealed partial class TranswizImportViewModelTests
{
    /// <summary>
    /// Tests that the constructor successfully creates an instance when a valid service is provided.
    /// Input: Valid ITranswizImportService mock.
    /// Expected: Instance is created without throwing an exception.
    /// </summary>
    [TestMethod]
    public void Constructor_ValidService_CreatesInstanceSuccessfully()
    {
        // Arrange
        var mockService = new Mock<ITranswizImportService>();

        // Act
        var viewModel = new TranswizImportViewModel(mockService.Object);

        // Assert
        Assert.IsNotNull(viewModel);
    }

}
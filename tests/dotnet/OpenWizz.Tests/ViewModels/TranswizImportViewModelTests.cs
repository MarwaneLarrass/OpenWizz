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
using FluentAssertions;
using NSubstitute;
using OpenWizz.Core;
using OpenWizz.UI.ViewModels;
using Xunit;


namespace OpenWizz.UI.ViewModels.UnitTests;

/// <summary>
/// Unit tests for <see cref="TranswizImportViewModel"/>.
/// </summary>
public sealed class TranswizImportViewModelTests
{
    /// <summary>
    /// Tests that the constructor successfully creates an instance when a valid service is provided.
    /// </summary>
    [Fact]
    public void WhenServiceIsValidThenConstructorSucceeds()
    {
        // Arrange
        var service = Substitute.For<ITranswizImportService>();

        // Act
        var result = new TranswizImportViewModel(service);

        // Assert
        result.Should().NotBeNull();
        result.Should().BeOfType<TranswizImportViewModel>();
    }

    /// <summary>
    /// Tests that the constructor throws ArgumentNullException when the service parameter is null.
    /// </summary>
    [Fact]
    public void WhenServiceIsNullThenConstructorThrowsArgumentNullException()
    {
        // Arrange
        ITranswizImportService? service = null;

        // Act
        Action act = () => new TranswizImportViewModel(service!);

        // Assert
        act.Should().Throw<ArgumentNullException>()
            .WithParameterName("service");
    }

    [Fact]
    public void WhenCreatedThenRestoreAclsDefaultsToTrue()
    {
        var vm = new TranswizImportViewModel(Substitute.For<ITranswizImportService>());

        vm.RestoreAcls.Should().BeTrue();
    }

    [Fact]
    public void WhenCreatedThenRegisterProfileDefaultsToTrue()
    {
        var vm = new TranswizImportViewModel(Substitute.For<ITranswizImportService>());

        vm.RegisterProfile.Should().BeTrue();
    }

    [Fact]
    public void WhenCreatedThenAlignKnownFoldersDefaultsToTrue()
    {
        var vm = new TranswizImportViewModel(Substitute.For<ITranswizImportService>());

        vm.AlignKnownFolders.Should().BeTrue();
    }

    [Fact]
    public void WhenCreatedThenValidateHiveDefaultsToTrue()
    {
        var vm = new TranswizImportViewModel(Substitute.For<ITranswizImportService>());

        vm.ValidateHive.Should().BeTrue();
    }

    [Fact]
    public void WhenRestoreAclsSetToFalseThenPropertyChanges()
    {
        var vm = new TranswizImportViewModel(Substitute.For<ITranswizImportService>());

        vm.RestoreAcls = false;

        vm.RestoreAcls.Should().BeFalse();
    }
}

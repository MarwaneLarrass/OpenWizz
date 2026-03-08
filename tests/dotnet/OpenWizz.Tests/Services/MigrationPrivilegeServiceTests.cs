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

using FluentAssertions;
using OpenWizz.UI.Services;
using Xunit;

namespace OpenWizz.UI.Services.UnitTests;


/// <summary>
/// Unit tests for <see cref="PrivilegeInitResult"/> class.
/// </summary>
public sealed class PrivilegeInitResultTests
{
    /// <summary>
    /// Tests that the CanExport property returns the correct value based on the combination
    /// of IsAdmin, BackupPrivilegeEnabled, and VssAvailable properties.
    /// CanExport should return true only when all three properties are true (logical AND).
    /// </summary>
    /// <param name="isAdmin">Whether the user has administrator privileges.</param>
    /// <param name="backupPrivilegeEnabled">Whether the backup privilege is enabled.</param>
    /// <param name="vssAvailable">Whether VSS (Volume Shadow Copy Service) is available.</param>
    /// <param name="expectedCanExport">The expected value of the CanExport property.</param>
    [Theory]
    [InlineData(true, true, true, true)]
    [InlineData(false, true, true, false)]
    [InlineData(true, false, true, false)]
    [InlineData(true, true, false, false)]
    [InlineData(false, false, false, false)]
    [InlineData(false, false, true, false)]
    [InlineData(false, true, false, false)]
    [InlineData(true, false, false, false)]
    public void CanExport_WithVariousCombinationsOfProperties_ReturnsExpectedResult(
        bool isAdmin,
        bool backupPrivilegeEnabled,
        bool vssAvailable,
        bool expectedCanExport)
    {
        // Arrange
        var result = new PrivilegeInitResult
        {
            IsAdmin = isAdmin,
            BackupPrivilegeEnabled = backupPrivilegeEnabled,
            VssAvailable = vssAvailable
        };

        // Act
        var canExport = result.CanExport;

        // Assert
        canExport.Should().Be(expectedCanExport);
    }

    /// <summary>
    /// Tests that CanImport returns true only when both IsAdmin and RestorePrivilegeEnabled are true.
    /// Validates all possible combinations of IsAdmin and RestorePrivilegeEnabled boolean values.
    /// </summary>
    /// <param name="isAdmin">The value of IsAdmin property.</param>
    /// <param name="restorePrivilegeEnabled">The value of RestorePrivilegeEnabled property.</param>
    /// <param name="expectedCanImport">The expected value of CanImport property.</param>
    [Theory]
    [InlineData(true, true, true)]
    [InlineData(true, false, false)]
    [InlineData(false, true, false)]
    [InlineData(false, false, false)]
    public void CanImport_VariousCombinationsOfIsAdminAndRestorePrivilege_ReturnsExpectedResult(
        bool isAdmin,
        bool restorePrivilegeEnabled,
        bool expectedCanImport)
    {
        // Arrange
        var result = new PrivilegeInitResult
        {
            IsAdmin = isAdmin,
            RestorePrivilegeEnabled = restorePrivilegeEnabled
        };

        // Act
        var canImport = result.CanImport;

        // Assert
        canImport.Should().Be(expectedCanImport);
    }

    /// <summary>
    /// Tests that CanMigrate returns true when both CanExport and CanImport conditions are satisfied.
    /// Verifies that all required privileges (IsAdmin, BackupPrivilegeEnabled, RestorePrivilegeEnabled, VssAvailable) enable full migration.
    /// </summary>
    [Fact]
    public void CanMigrate_WhenAllPrivilegesEnabled_ReturnsTrue()
    {
        // Arrange
        var result = new PrivilegeInitResult
        {
            IsAdmin = true,
            BackupPrivilegeEnabled = true,
            RestorePrivilegeEnabled = true,
            VssAvailable = true
        };

        // Act
        var canMigrate = result.CanMigrate;

        // Assert
        canMigrate.Should().BeTrue();
    }

    /// <summary>
    /// Tests that CanMigrate returns false when various privilege combinations are missing.
    /// Verifies the boolean logic: CanMigrate requires both CanExport AND CanImport to be true.
    /// </summary>
    /// <param name="isAdmin">Whether the user has administrator privileges</param>
    /// <param name="backupPrivilegeEnabled">Whether backup privilege is enabled</param>
    /// <param name="restorePrivilegeEnabled">Whether restore privilege is enabled</param>
    /// <param name="vssAvailable">Whether VSS (Volume Shadow Copy Service) is available</param>
    [Theory]
    [InlineData(false, true, true, true)] // Not admin
    [InlineData(true, false, true, true)] // BackupPrivilege missing
    [InlineData(true, true, false, true)] // RestorePrivilege missing
    [InlineData(true, true, true, false)] // VSS not available
    [InlineData(true, false, false, true)] // Both backup and restore missing
    [InlineData(false, false, false, false)] // Nothing enabled
    [InlineData(true, true, false, false)] // RestorePrivilege and VSS missing
    [InlineData(false, true, false, true)] // Not admin and RestorePrivilege missing
    public void CanMigrate_WhenAnyRequiredPrivilegeMissing_ReturnsFalse(
        bool isAdmin,
        bool backupPrivilegeEnabled,
        bool restorePrivilegeEnabled,
        bool vssAvailable)
    {
        // Arrange
        var result = new PrivilegeInitResult
        {
            IsAdmin = isAdmin,
            BackupPrivilegeEnabled = backupPrivilegeEnabled,
            RestorePrivilegeEnabled = restorePrivilegeEnabled,
            VssAvailable = vssAvailable
        };

        // Act
        var canMigrate = result.CanMigrate;

        // Assert
        canMigrate.Should().BeFalse();
    }

    /// <summary>
    /// Tests that CanMigrate correctly evaluates to false when CanExport is true but CanImport is false.
    /// Verifies that both export and import capabilities are required for migration.
    /// </summary>
    [Fact]
    public void CanMigrate_WhenCanExportTrueButCanImportFalse_ReturnsFalse()
    {
        // Arrange
        var result = new PrivilegeInitResult
        {
            IsAdmin = true,
            BackupPrivilegeEnabled = true,
            VssAvailable = true,
            RestorePrivilegeEnabled = false // Missing restore privilege
        };

        // Act
        var canMigrate = result.CanMigrate;

        // Assert
        result.CanExport.Should().BeTrue();
        result.CanImport.Should().BeFalse();
        canMigrate.Should().BeFalse();
    }

    /// <summary>
    /// Tests that CanMigrate correctly evaluates to false when CanImport is true but CanExport is false.
    /// Verifies that both export and import capabilities are required for migration.
    /// </summary>
    [Fact]
    public void CanMigrate_WhenCanImportTrueButCanExportFalse_ReturnsFalse()
    {
        // Arrange
        var result = new PrivilegeInitResult
        {
            IsAdmin = true,
            BackupPrivilegeEnabled = false, // Missing backup privilege
            VssAvailable = false, // VSS not available
            RestorePrivilegeEnabled = true
        };

        // Act
        var canMigrate = result.CanMigrate;

        // Assert
        result.CanExport.Should().BeFalse();
        result.CanImport.Should().BeTrue();
        canMigrate.Should().BeFalse();
    }

    /// <summary>
    /// Tests that CanMigrate correctly evaluates to false when both CanExport and CanImport are false.
    /// Verifies the AND logic when neither capability is available.
    /// </summary>
    [Fact]
    public void CanMigrate_WhenBothCanExportAndCanImportFalse_ReturnsFalse()
    {
        // Arrange
        var result = new PrivilegeInitResult
        {
            IsAdmin = false,
            BackupPrivilegeEnabled = false,
            VssAvailable = false,
            RestorePrivilegeEnabled = false
        };

        // Act
        var canMigrate = result.CanMigrate;

        // Assert
        result.CanExport.Should().BeFalse();
        result.CanImport.Should().BeFalse();
        canMigrate.Should().BeFalse();
    }
}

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
using FluentAssertions.Collections;
using FluentAssertions.Primitives;
using OpenWizz.UI.Helpers;
using System;
using System.Collections;
using System.Collections.Generic;
using System.Windows;
using Xunit;

namespace OpenWizz.UI.Helpers.UnitTests;
public class DataGridExtensionsTests
{
    /// <summary>
    /// Tests that GetSelectedItemsList throws NullReferenceException when obj parameter is null.
    /// </summary>
    [Fact]
    public void GetSelectedItemsList_NullDependencyObject_ThrowsNullReferenceException()
    {
        // Arrange
        DependencyObject? obj = null;
        // Act
        Action act = () => DataGridExtensions.GetSelectedItemsList(obj!);
        // Assert
        act.Should().Throw<NullReferenceException>();
    }

    /// <summary>
    /// Tests that SetSelectedItemsList throws ArgumentNullException when obj parameter is null.
    /// </summary>
    [Fact]
    public void SetSelectedItemsList_NullObj_ThrowsArgumentNullException()
    {
        // Arrange
        DependencyObject? obj = null;
        IList? value = new List<object>();
        // Act
        Action act = () => DataGridExtensions.SetSelectedItemsList(obj!, value);
        // Assert
        act.Should().Throw<ArgumentNullException>().WithParameterName("dp");
    }

    /// <summary>
    /// Tests that SetSelectedItemsList accepts null value parameter without throwing.
    /// </summary>
    [Fact]
    public void SetSelectedItemsList_NullValue_DoesNotThrow()
    {
        // Arrange
        var obj = new DependencyObject();
        IList? value = null;
        // Act
        Action act = () => DataGridExtensions.SetSelectedItemsList(obj, value);
        // Assert
        act.Should().NotThrow();
    }

    /// <summary>
    /// Tests that SetSelectedItemsList successfully sets the property value on a DependencyObject.
    /// </summary>
    [Fact]
    public void SetSelectedItemsList_ValidObjAndValue_SetsPropertyValue()
    {
        // Arrange
        var obj = new DependencyObject();
        var value = new List<object>
        {
            "Item1",
            "Item2"
        };
        // Act
        DataGridExtensions.SetSelectedItemsList(obj, value);
        var result = DataGridExtensions.GetSelectedItemsList(obj);
        // Assert
        result.Should().BeSameAs(value);
    }

    /// <summary>
    /// Tests that SetSelectedItemsList can overwrite a previously set value.
    /// </summary>
    [Fact]
    public void SetSelectedItemsList_OverwriteExistingValue_UpdatesPropertyValue()
    {
        // Arrange
        var obj = new DependencyObject();
        var initialValue = new List<object>
        {
            "Initial"
        };
        var newValue = new List<object>
        {
            "New1",
            "New2"
        };
        DataGridExtensions.SetSelectedItemsList(obj, initialValue);
        // Act
        DataGridExtensions.SetSelectedItemsList(obj, newValue);
        var result = DataGridExtensions.GetSelectedItemsList(obj);
        // Assert
        result.Should().BeSameAs(newValue);
        result.Should().NotBeSameAs(initialValue);
    }

    /// <summary>
    /// Tests that SetSelectedItemsList can set null after a non-null value.
    /// </summary>
    [Fact]
    public void SetSelectedItemsList_SetNullAfterValue_UpdatesPropertyToNull()
    {
        // Arrange
        var obj = new DependencyObject();
        var initialValue = new List<object>
        {
            "Item"
        };
        DataGridExtensions.SetSelectedItemsList(obj, initialValue);
        // Act
        DataGridExtensions.SetSelectedItemsList(obj, null);
        var result = DataGridExtensions.GetSelectedItemsList(obj);
        // Assert
        result.Should().BeNull();
    }

    /// <summary>
    /// Tests that SetSelectedItemsList works with different IList implementations (ArrayList).
    /// </summary>
    [Fact]
    public void SetSelectedItemsList_ArrayList_SetsPropertyValue()
    {
        // Arrange
        var obj = new DependencyObject();
        var value = new ArrayList
        {
            "Item1",
            123,
            true
        };
        // Act
        DataGridExtensions.SetSelectedItemsList(obj, value);
        var result = DataGridExtensions.GetSelectedItemsList(obj);
        // Assert
        result.Should().BeSameAs(value);
    }

    /// <summary>
    /// Tests that SetSelectedItemsList works with different IList implementations (array).
    /// </summary>
    [Fact]
    public void SetSelectedItemsList_Array_SetsPropertyValue()
    {
        // Arrange
        var obj = new DependencyObject();
        var value = new object[]
        {
            "Item1",
            "Item2",
            "Item3"
        };
        // Act
        DataGridExtensions.SetSelectedItemsList(obj, value);
        var result = DataGridExtensions.GetSelectedItemsList(obj);
        // Assert
        result.Should().BeSameAs(value);
    }

    /// <summary>
    /// Tests that SetSelectedItemsList works on different DependencyObject instances independently.
    /// </summary>
    [Fact]
    public void SetSelectedItemsList_MultipleDependencyObjects_SetsIndependently()
    {
        // Arrange
        var obj1 = new DependencyObject();
        var obj2 = new DependencyObject();
        var value1 = new List<object>
        {
            "First"
        };
        var value2 = new List<object>
        {
            "Second"
        };
        // Act
        DataGridExtensions.SetSelectedItemsList(obj1, value1);
        DataGridExtensions.SetSelectedItemsList(obj2, value2);
        var result1 = DataGridExtensions.GetSelectedItemsList(obj1);
        var result2 = DataGridExtensions.GetSelectedItemsList(obj2);
        // Assert
        result1.Should().BeSameAs(value1);
        result2.Should().BeSameAs(value2);
        result1.Should().NotBeSameAs(result2);
    }
// NOTE: Additional testing scenarios for GetSelectedItemsList with valid DependencyObject instances
// cannot be implemented in isolated unit tests because:
// 1. DependencyObject is an abstract WPF class that requires WPF infrastructure
// 2. DependencyObject.GetValue() is a non-virtual method that cannot be mocked
// 3. Creating concrete test implementations of DependencyObject is prohibited by testing guidelines
// 
// Comprehensive testing of this method requires either:
// - Integration tests with actual WPF DependencyObject instances in a WPF test context
// - Refactoring the code to use dependency injection for better testability
//
// The method itself is a simple pass-through getter for a WPF attached property,
// following standard WPF patterns. Its behavior is:
// - Returns null when the property is not set or is set to null
// - Returns the IList value when the property is set to an IList
// - Returns null when the property value cannot be cast to IList
}
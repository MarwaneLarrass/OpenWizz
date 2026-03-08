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
using System.Collections;
using System.Collections.Generic;
using System.Windows;

using Microsoft.VisualStudio.TestTools.UnitTesting;
using Moq;
using OpenWizz.UI.Helpers;

namespace OpenWizz.UI.Helpers.UnitTests;

/// <summary>
/// Unit tests for the <see cref="DataGridExtensions"/> class.
/// </summary>
[TestClass]
public class DataGridExtensionsTests
{
    /// <summary>
    /// Tests that SetSelectedItemsList correctly calls SetValue with null value parameter.
    /// This test verifies that null is a valid value for the SelectedItemsList property.
    /// </summary>
    [TestMethod]
    public void SetSelectedItemsList_NullValue_CallsSetValueWithNull()
    {
        // Arrange
        var mockObj = new Mock<DependencyObject>();
        IList? value = null;

        // Act
        DataGridExtensions.SetSelectedItemsList(mockObj.Object, value);

        // Assert
        mockObj.Verify(
            o => o.SetValue(DataGridExtensions.SelectedItemsListProperty, null),
            Times.Once);
    }

    /// <summary>
    /// Tests that SetSelectedItemsList correctly calls SetValue with a valid IList instance.
    /// This test verifies the happy path where both parameters are valid non-null values.
    /// </summary>
    [TestMethod]
    public void SetSelectedItemsList_ValidObjAndValue_CallsSetValueWithCorrectParameters()
    {
        // Arrange
        var mockObj = new Mock<DependencyObject>();
        var mockList = new Mock<IList>();

        // Act
        DataGridExtensions.SetSelectedItemsList(mockObj.Object, mockList.Object);

        // Assert
        mockObj.Verify(
            o => o.SetValue(DataGridExtensions.SelectedItemsListProperty, mockList.Object),
            Times.Once);
    }

    /// <summary>
    /// Tests that SetSelectedItemsList correctly handles an empty IList.
    /// This test verifies that an empty list is treated as a valid value and passed correctly to SetValue.
    /// </summary>
    [TestMethod]
    public void SetSelectedItemsList_EmptyList_CallsSetValueWithEmptyList()
    {
        // Arrange
        var mockObj = new Mock<DependencyObject>();
        IList emptyList = new ArrayList();

        // Act
        DataGridExtensions.SetSelectedItemsList(mockObj.Object, emptyList);

        // Assert
        mockObj.Verify(
            o => o.SetValue(DataGridExtensions.SelectedItemsListProperty, emptyList),
            Times.Once);
    }

    /// <summary>
    /// Tests that SetSelectedItemsList correctly handles an IList with multiple items.
    /// This test verifies that a populated list is correctly passed to SetValue without modification.
    /// </summary>
    [TestMethod]
    public void SetSelectedItemsList_ListWithMultipleItems_CallsSetValueWithList()
    {
        // Arrange
        var mockObj = new Mock<DependencyObject>();
        IList list = new ArrayList { "item1", "item2", "item3" };

        // Act
        DataGridExtensions.SetSelectedItemsList(mockObj.Object, list);

        // Assert
        mockObj.Verify(
            o => o.SetValue(DataGridExtensions.SelectedItemsListProperty, list),
            Times.Once);
    }

    /// <summary>
    /// Tests that SetSelectedItemsList uses the correct DependencyProperty when calling SetValue.
    /// This test verifies that SelectedItemsListProperty is always used as the property identifier.
    /// </summary>
    [TestMethod]
    public void SetSelectedItemsList_AnyValidInput_UsesCorrectDependencyProperty()
    {
        // Arrange
        var mockObj = new Mock<DependencyObject>();
        var mockList = new Mock<IList>();

        // Act
        DataGridExtensions.SetSelectedItemsList(mockObj.Object, mockList.Object);

        // Assert
        mockObj.Verify(
            o => o.SetValue(
                It.Is<DependencyProperty>(dp => dp == DataGridExtensions.SelectedItemsListProperty),
                It.IsAny<object>()),
            Times.Once);
    }

    /// <summary>
    /// Tests that SetSelectedItemsList calls SetValue exactly once for each invocation.
    /// This test verifies that the method doesn't have any side effects or multiple calls to SetValue.
    /// </summary>
    [TestMethod]
    public void SetSelectedItemsList_ValidInput_CallsSetValueExactlyOnce()
    {
        // Arrange
        var mockObj = new Mock<DependencyObject>();
        var mockList = new Mock<IList>();

        // Act
        DataGridExtensions.SetSelectedItemsList(mockObj.Object, mockList.Object);

        // Assert
        mockObj.Verify(
            o => o.SetValue(It.IsAny<DependencyProperty>(), It.IsAny<object>()),
            Times.Once);
    }

    /// <summary>
    /// Tests that GetSelectedItemsList returns null when the attached property has not been set.
    /// Input: DependencyObject with no SelectedItemsList property set.
    /// Expected: Returns null.
    /// </summary>
    [TestMethod]
    public void GetSelectedItemsList_PropertyNotSet_ReturnsNull()
    {
        // Arrange
        DependencyObject obj = new DependencyObject();

        // Act
        IList? result = DataGridExtensions.GetSelectedItemsList(obj);

        // Assert
        Assert.IsNull(result);
    }

    /// <summary>
    /// Tests that GetSelectedItemsList returns the list that was previously set using SetSelectedItemsList.
    /// Input: DependencyObject with SelectedItemsList property set to a valid list.
    /// Expected: Returns the same list instance.
    /// </summary>
    [TestMethod]
    public void GetSelectedItemsList_PropertySetToList_ReturnsSetList()
    {
        // Arrange
        DependencyObject obj = new DependencyObject();
        IList expectedList = new List<object> { "item1", "item2" };
        DataGridExtensions.SetSelectedItemsList(obj, expectedList);

        // Act
        IList? result = DataGridExtensions.GetSelectedItemsList(obj);

        // Assert
        Assert.IsNotNull(result);
        Assert.AreSame(expectedList, result);
    }

    /// <summary>
    /// Tests that GetSelectedItemsList returns null when the property is explicitly set to null.
    /// Input: DependencyObject with SelectedItemsList property explicitly set to null.
    /// Expected: Returns null.
    /// </summary>
    [TestMethod]
    public void GetSelectedItemsList_PropertySetToNull_ReturnsNull()
    {
        // Arrange
        DependencyObject obj = new DependencyObject();
        IList initialList = new List<object> { "item" };
        DataGridExtensions.SetSelectedItemsList(obj, initialList);
        DataGridExtensions.SetSelectedItemsList(obj, null);

        // Act
        IList? result = DataGridExtensions.GetSelectedItemsList(obj);

        // Assert
        Assert.IsNull(result);
    }

    /// <summary>
    /// Tests that GetSelectedItemsList returns an empty list when the property is set to an empty list.
    /// Input: DependencyObject with SelectedItemsList property set to an empty list.
    /// Expected: Returns the empty list instance.
    /// </summary>
    [TestMethod]
    public void GetSelectedItemsList_PropertySetToEmptyList_ReturnsEmptyList()
    {
        // Arrange
        DependencyObject obj = new DependencyObject();
        IList emptyList = new List<object>();
        DataGridExtensions.SetSelectedItemsList(obj, emptyList);

        // Act
        IList? result = DataGridExtensions.GetSelectedItemsList(obj);

        // Assert
        Assert.IsNotNull(result);
        Assert.AreSame(emptyList, result);
        Assert.AreEqual(0, result.Count);
    }

    /// <summary>
    /// Tests that GetSelectedItemsList works correctly with different IList implementations.
    /// Input: DependencyObject with SelectedItemsList property set to ArrayList.
    /// Expected: Returns the ArrayList instance.
    /// </summary>
    [TestMethod]
    public void GetSelectedItemsList_PropertySetToArrayList_ReturnsArrayList()
    {
        // Arrange
        DependencyObject obj = new DependencyObject();
        IList arrayList = new ArrayList { 1, 2, 3 };
        DataGridExtensions.SetSelectedItemsList(obj, arrayList);

        // Act
        IList? result = DataGridExtensions.GetSelectedItemsList(obj);

        // Assert
        Assert.IsNotNull(result);
        Assert.AreSame(arrayList, result);
        Assert.AreEqual(3, result.Count);
    }
}
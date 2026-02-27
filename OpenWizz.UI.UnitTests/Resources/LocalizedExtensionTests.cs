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
using System.ComponentModel;
using System.Windows;
using System.Windows.Data;
using System.Windows.Markup;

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

using Microsoft.VisualStudio.TestTools.UnitTesting;
using Moq;
using OpenWizz.UI.Resources;

namespace OpenWizz.UI.Resources.UnitTests;


/// <summary>
/// Unit tests for <see cref="LocalizedExtension"/> class.
/// </summary>
[TestClass]
public class LocalizedExtensionTests
{
    /// <summary>
    /// Tests that the constructor with null fullKey leaves both Module and Key as null.
    /// </summary>
    [TestMethod]
    public void Constructor_NullFullKey_SetsModuleAndKeyToNull()
    {
        // Arrange
        string? fullKey = null;

        // Act
        var extension = new LocalizedExtension(fullKey!);

        // Assert
        Assert.IsNull(extension.Module);
        Assert.IsNull(extension.Key);
    }

    /// <summary>
    /// Tests that the constructor with empty or whitespace fullKey leaves both Module and Key as null.
    /// </summary>
    /// <param name="fullKey">The full key string to test (empty or whitespace).</param>
    [TestMethod]
    [DataRow("")]
    [DataRow(" ")]
    [DataRow("   ")]
    [DataRow("\t")]
    [DataRow("\n")]
    [DataRow("\r\n")]
    [DataRow(" \t \n ")]
    public void Constructor_EmptyOrWhitespaceFullKey_SetsModuleAndKeyToNull(string fullKey)
    {
        // Arrange & Act
        var extension = new LocalizedExtension(fullKey);

        // Assert
        Assert.IsNull(extension.Module);
        Assert.IsNull(extension.Key);
    }

    /// <summary>
    /// Tests that the constructor with fullKey containing no dot treats the entire string as Key.
    /// </summary>
    /// <param name="fullKey">The full key string without a dot separator.</param>
    /// <param name="expectedKey">The expected Key value.</param>
    [TestMethod]
    [DataRow("SimpleKey", "SimpleKey")]
    [DataRow("App_Title", "App_Title")]
    [DataRow("VeryLongKeyNameWithoutAnyDotSeparatorToTestBehavior", "VeryLongKeyNameWithoutAnyDotSeparatorToTestBehavior")]
    [DataRow("Key-With-Dashes", "Key-With-Dashes")]
    [DataRow("Key_With_Underscores", "Key_With_Underscores")]
    public void Constructor_NoDotInFullKey_SetsKeyToFullStringAndModuleToNull(string fullKey, string expectedKey)
    {
        // Arrange & Act
        var extension = new LocalizedExtension(fullKey);

        // Assert
        Assert.IsNull(extension.Module);
        Assert.AreEqual(expectedKey, extension.Key);
    }

    /// <summary>
    /// Tests that the constructor with fullKey having dot at invalid positions treats entire string as Key.
    /// </summary>
    /// <param name="fullKey">The full key string with dot at invalid position.</param>
    /// <param name="expectedKey">The expected Key value.</param>
    [TestMethod]
    [DataRow(".Key", ".Key")]
    [DataRow(".", ".")]
    [DataRow("Module.", "Module.")]
    [DataRow("..", "..")]
    [DataRow("...Module", "...Module")]
    public void Constructor_DotAtInvalidPosition_SetsKeyToFullStringAndModuleToNull(string fullKey, string expectedKey)
    {
        // Arrange & Act
        var extension = new LocalizedExtension(fullKey);

        // Assert
        Assert.IsNull(extension.Module);
        Assert.AreEqual(expectedKey, extension.Key);
    }

    /// <summary>
    /// Tests that the constructor with valid "Module.Key" format correctly splits into Module and Key.
    /// </summary>
    /// <param name="fullKey">The full key string in "Module.Key" format.</param>
    /// <param name="expectedModule">The expected Module value.</param>
    /// <param name="expectedKey">The expected Key value.</param>
    [TestMethod]
    [DataRow("Shared.App_Title", "Shared", "App_Title")]
    [DataRow("Profiles.User_Name", "Profiles", "User_Name")]
    [DataRow("A.B", "A", "B")]
    [DataRow("Module.Key", "Module", "Key")]
    [DataRow("LongModuleName.LongKeyName", "LongModuleName", "LongKeyName")]
    [DataRow("Module-Name.Key-Name", "Module-Name", "Key-Name")]
    [DataRow("Module_Name.Key_Name", "Module_Name", "Key_Name")]
    public void Constructor_ValidModuleDotKeyFormat_SplitsIntoModuleAndKey(string fullKey, string expectedModule, string expectedKey)
    {
        // Arrange & Act
        var extension = new LocalizedExtension(fullKey);

        // Assert
        Assert.AreEqual(expectedModule, extension.Module);
        Assert.AreEqual(expectedKey, extension.Key);
    }

    /// <summary>
    /// Tests that the constructor with multiple dots splits only on the first dot.
    /// </summary>
    /// <param name="fullKey">The full key string with multiple dots.</param>
    /// <param name="expectedModule">The expected Module value.</param>
    /// <param name="expectedKey">The expected Key value (may contain dots).</param>
    [TestMethod]
    [DataRow("Shared.App.Title", "Shared", "App.Title")]
    [DataRow("Module.Key.SubKey", "Module", "Key.SubKey")]
    [DataRow("A.B.C.D", "A", "B.C.D")]
    [DataRow("Namespace.Class.Property", "Namespace", "Class.Property")]
    public void Constructor_MultipleDotsInFullKey_SplitsOnFirstDotOnly(string fullKey, string expectedModule, string expectedKey)
    {
        // Arrange & Act
        var extension = new LocalizedExtension(fullKey);

        // Assert
        Assert.AreEqual(expectedModule, extension.Module);
        Assert.AreEqual(expectedKey, extension.Key);
    }

    /// <summary>
    /// Tests that the constructor handles special and Unicode characters correctly.
    /// </summary>
    /// <param name="fullKey">The full key string with special or Unicode characters.</param>
    /// <param name="expectedModule">The expected Module value.</param>
    /// <param name="expectedKey">The expected Key value.</param>
    [TestMethod]
    [DataRow("Modul@.Key#", "Modul@", "Key#")]
    [DataRow("Module$.Key%", "Module$", "Key%")]
    [DataRow("Módulo.Clave", "Módulo", "Clave")]
    [DataRow("模块.键", "模块", "键")]
    [DataRow("Модуль.Ключ", "Модуль", "Ключ")]
    public void Constructor_SpecialAndUnicodeCharacters_HandlesCorrectly(string fullKey, string expectedModule, string expectedKey)
    {
        // Arrange & Act
        var extension = new LocalizedExtension(fullKey);

        // Assert
        Assert.AreEqual(expectedModule, extension.Module);
        Assert.AreEqual(expectedKey, extension.Key);
    }

    /// <summary>
    /// Tests that the constructor handles very long strings efficiently.
    /// </summary>
    [TestMethod]
    public void Constructor_VeryLongStringWithDot_HandlesCorrectly()
    {
        // Arrange
        string longModule = new string('M', 1000);
        string longKey = new string('K', 1000);
        string fullKey = $"{longModule}.{longKey}";

        // Act
        var extension = new LocalizedExtension(fullKey);

        // Assert
        Assert.AreEqual(longModule, extension.Module);
        Assert.AreEqual(longKey, extension.Key);
    }

    /// <summary>
    /// Tests that the constructor handles very long strings without dots.
    /// </summary>
    [TestMethod]
    public void Constructor_VeryLongStringWithoutDot_SetsKeyToFullString()
    {
        // Arrange
        string longKey = new string('K', 10000);

        // Act
        var extension = new LocalizedExtension(longKey);

        // Assert
        Assert.IsNull(extension.Module);
        Assert.AreEqual(longKey, extension.Key);
    }

    /// <summary>
    /// Tests that the default constructor leaves both Module and Key as null.
    /// </summary>
    [TestMethod]
    public void DefaultConstructor_NoParameters_SetsModuleAndKeyToNull()
    {
        // Arrange & Act
        var extension = new LocalizedExtension();

        // Assert
        Assert.IsNull(extension.Module);
        Assert.IsNull(extension.Key);
    }

    /// <summary>
    /// Tests that the default constructor successfully creates a non-null instance.
    /// </summary>
    [TestMethod]
    public void Constructor_Default_CreatesNonNullInstance()
    {
        // Arrange & Act
        var extension = new LocalizedExtension();

        // Assert
        Assert.IsNotNull(extension);
    }

    /// <summary>
    /// Tests that the default constructor creates an instance of the correct type.
    /// </summary>
    [TestMethod]
    public void Constructor_Default_CreatesCorrectType()
    {
        // Arrange & Act
        var extension = new LocalizedExtension();

        // Assert
        Assert.IsInstanceOfType<LocalizedExtension>(extension);
    }

    /// <summary>
    /// Tests that the default constructor creates an instance that inherits from MarkupExtension.
    /// </summary>
    [TestMethod]
    public void Constructor_Default_InheritsFromMarkupExtension()
    {
        // Arrange & Act
        var extension = new LocalizedExtension();

        // Assert
        Assert.IsInstanceOfType<MarkupExtension>(extension);
    }

    /// <summary>
    /// Tests that the default constructor initializes the Module property to null.
    /// </summary>
    [TestMethod]
    public void Constructor_Default_InitializesModuleToNull()
    {
        // Arrange & Act
        var extension = new LocalizedExtension();

        // Assert
        Assert.IsNull(extension.Module);
    }

    /// <summary>
    /// Tests that the default constructor initializes the Key property to null.
    /// </summary>
    [TestMethod]
    public void Constructor_Default_InitializesKeyToNull()
    {
        // Arrange & Act
        var extension = new LocalizedExtension();

        // Assert
        Assert.IsNull(extension.Key);
    }

    /// <summary>
    /// Tests that the default constructor initializes both Module and Key properties to null.
    /// </summary>
    [TestMethod]
    public void Constructor_Default_InitializesBothPropertiesToNull()
    {
        // Arrange & Act
        var extension = new LocalizedExtension();

        // Assert
        Assert.IsNull(extension.Module);
        Assert.IsNull(extension.Key);
    }

    /// <summary>
    /// Tests that ProvideValue returns "[Missing Key]" when Key property is null.
    /// </summary>
    [TestMethod]
    public void ProvideValue_NullKey_ReturnsMissingKeyString()
    {
        // Arrange
        var extension = new LocalizedExtension { Key = null };
        var mockServiceProvider = new Mock<IServiceProvider>();

        // Act
        var result = extension.ProvideValue(mockServiceProvider.Object);

        // Assert
        Assert.AreEqual("[Missing Key]", result);
    }

    /// <summary>
    /// Tests that ProvideValue returns "[Missing Key]" when Key property is an empty string.
    /// </summary>
    [TestMethod]
    public void ProvideValue_EmptyKey_ReturnsMissingKeyString()
    {
        // Arrange
        var extension = new LocalizedExtension { Key = string.Empty };
        var mockServiceProvider = new Mock<IServiceProvider>();

        // Act
        var result = extension.ProvideValue(mockServiceProvider.Object);

        // Assert
        Assert.AreEqual("[Missing Key]", result);
    }

    /// <summary>
    /// Tests that ProvideValue returns "[Missing Key]" when Key property is whitespace only.
    /// </summary>
    [TestMethod]
    [DataRow("   ")]
    [DataRow("\t")]
    [DataRow("\n")]
    [DataRow("\r\n")]
    [DataRow(" \t\n ")]
    public void ProvideValue_WhitespaceKey_ReturnsMissingKeyString(string whitespaceKey)
    {
        // Arrange
        var extension = new LocalizedExtension { Key = whitespaceKey };
        var mockServiceProvider = new Mock<IServiceProvider>();

        // Act
        var result = extension.ProvideValue(mockServiceProvider.Object);

        // Assert
        Assert.AreEqual("[Missing Key]", result);
    }

    /// <summary>
    /// Tests that ProvideValue creates a Binding with only the Key when Module is null.
    /// </summary>
    [TestMethod]
    public void ProvideValue_ValidKeyWithNullModule_CreatesBindingWithKeyOnly()
    {
        // Arrange
        var extension = new LocalizedExtension { Key = "TestKey", Module = null };
        var mockServiceProvider = new Mock<IServiceProvider>();
        mockServiceProvider.Setup(sp => sp.GetService(typeof(IProvideValueTarget))).Returns(null);

        // Act
        var result = extension.ProvideValue(mockServiceProvider.Object);

        // Assert
        Assert.IsInstanceOfType<Binding>(result);
        var binding = (Binding)result;
        Assert.AreEqual(LocalizationManager.Instance, binding.Source);
        Assert.AreEqual(BindingMode.OneWay, binding.Mode);
        Assert.AreEqual("[TestKey]", binding.FallbackValue);
    }

    /// <summary>
    /// Tests that ProvideValue creates a Binding with only the Key when Module is empty.
    /// </summary>
    [TestMethod]
    public void ProvideValue_ValidKeyWithEmptyModule_CreatesBindingWithKeyOnly()
    {
        // Arrange
        var extension = new LocalizedExtension { Key = "TestKey", Module = string.Empty };
        var mockServiceProvider = new Mock<IServiceProvider>();
        mockServiceProvider.Setup(sp => sp.GetService(typeof(IProvideValueTarget))).Returns(null);

        // Act
        var result = extension.ProvideValue(mockServiceProvider.Object);

        // Assert
        Assert.IsInstanceOfType<Binding>(result);
        var binding = (Binding)result;
        Assert.AreEqual(LocalizationManager.Instance, binding.Source);
        Assert.AreEqual(BindingMode.OneWay, binding.Mode);
        Assert.AreEqual("[TestKey]", binding.FallbackValue);
    }

    /// <summary>
    /// Tests that ProvideValue creates a Binding with only the Key when Module is whitespace.
    /// </summary>
    [TestMethod]
    [DataRow("   ")]
    [DataRow("\t")]
    [DataRow(" \t\n ")]
    public void ProvideValue_ValidKeyWithWhitespaceModule_CreatesBindingWithKeyOnly(string whitespaceModule)
    {
        // Arrange
        var extension = new LocalizedExtension { Key = "TestKey", Module = whitespaceModule };
        var mockServiceProvider = new Mock<IServiceProvider>();
        mockServiceProvider.Setup(sp => sp.GetService(typeof(IProvideValueTarget))).Returns(null);

        // Act
        var result = extension.ProvideValue(mockServiceProvider.Object);

        // Assert
        Assert.IsInstanceOfType<Binding>(result);
        var binding = (Binding)result;
        Assert.AreEqual(LocalizationManager.Instance, binding.Source);
        Assert.AreEqual(BindingMode.OneWay, binding.Mode);
        Assert.AreEqual("[TestKey]", binding.FallbackValue);
    }

    /// <summary>
    /// Tests that ProvideValue creates a Binding with Module.Key format when both Module and Key are valid.
    /// </summary>
    [TestMethod]
    [DataRow("Shared", "App_Title")]
    [DataRow("Profiles", "Profiles_Column_Path")]
    [DataRow("Settings", "Settings_Label")]
    public void ProvideValue_ValidKeyWithModule_CreatesBindingWithModuleAndKey(string module, string key)
    {
        // Arrange
        var extension = new LocalizedExtension { Key = key, Module = module };
        var mockServiceProvider = new Mock<IServiceProvider>();
        mockServiceProvider.Setup(sp => sp.GetService(typeof(IProvideValueTarget))).Returns(null);

        // Act
        var result = extension.ProvideValue(mockServiceProvider.Object);

        // Assert
        Assert.IsInstanceOfType<Binding>(result);
        var binding = (Binding)result;
        Assert.AreEqual(LocalizationManager.Instance, binding.Source);
        Assert.AreEqual(BindingMode.OneWay, binding.Mode);
        Assert.AreEqual($"[{module}.{key}]", binding.FallbackValue);
    }

    /// <summary>
    /// Tests that ProvideValue returns the Binding object when IProvideValueTarget service is not available.
    /// </summary>
    [TestMethod]
    public void ProvideValue_NoProvideValueTargetService_ReturnsBinding()
    {
        // Arrange
        var extension = new LocalizedExtension { Key = "TestKey", Module = "TestModule" };
        var mockServiceProvider = new Mock<IServiceProvider>();
        mockServiceProvider.Setup(sp => sp.GetService(typeof(IProvideValueTarget))).Returns(null);

        // Act
        var result = extension.ProvideValue(mockServiceProvider.Object);

        // Assert
        Assert.IsInstanceOfType<Binding>(result);
        var binding = (Binding)result;
        Assert.AreEqual(LocalizationManager.Instance, binding.Source);
        Assert.AreEqual(BindingMode.OneWay, binding.Mode);
        Assert.AreEqual("[TestModule.TestKey]", binding.FallbackValue);
    }

    /// <summary>
    /// Tests that ProvideValue returns the Binding object when TargetObject is not a DependencyObject.
    /// </summary>
    [TestMethod]
    public void ProvideValue_TargetObjectNotDependencyObject_ReturnsBinding()
    {
        // Arrange
        var extension = new LocalizedExtension { Key = "TestKey", Module = "TestModule" };
        var mockServiceProvider = new Mock<IServiceProvider>();
        var mockProvideValueTarget = new Mock<IProvideValueTarget>();
        mockProvideValueTarget.Setup(pvt => pvt.TargetObject).Returns(new object());
        mockProvideValueTarget.Setup(pvt => pvt.TargetProperty).Returns(Mock.Of<DependencyProperty>());
        mockServiceProvider.Setup(sp => sp.GetService(typeof(IProvideValueTarget)))
            .Returns(mockProvideValueTarget.Object);

        // Act
        var result = extension.ProvideValue(mockServiceProvider.Object);

        // Assert
        Assert.IsInstanceOfType<Binding>(result);
        var binding = (Binding)result;
        Assert.AreEqual(LocalizationManager.Instance, binding.Source);
        Assert.AreEqual(BindingMode.OneWay, binding.Mode);
        Assert.AreEqual("[TestModule.TestKey]", binding.FallbackValue);
    }

    /// <summary>
    /// Tests that ProvideValue returns the Binding object when TargetProperty is not a DependencyProperty.
    /// </summary>
    [TestMethod]
    public void ProvideValue_TargetPropertyNotDependencyProperty_ReturnsBinding()
    {
        // Arrange
        var extension = new LocalizedExtension { Key = "TestKey", Module = "TestModule" };
        var mockServiceProvider = new Mock<IServiceProvider>();
        var mockProvideValueTarget = new Mock<IProvideValueTarget>();
        mockProvideValueTarget.Setup(pvt => pvt.TargetObject).Returns(new DependencyObject());
        mockProvideValueTarget.Setup(pvt => pvt.TargetProperty).Returns(new object());
        mockServiceProvider.Setup(sp => sp.GetService(typeof(IProvideValueTarget)))
            .Returns(mockProvideValueTarget.Object);

        // Act
        var result = extension.ProvideValue(mockServiceProvider.Object);

        // Assert
        Assert.IsInstanceOfType<Binding>(result);
        var binding = (Binding)result;
        Assert.AreEqual(LocalizationManager.Instance, binding.Source);
        Assert.AreEqual(BindingMode.OneWay, binding.Mode);
        Assert.AreEqual("[TestModule.TestKey]", binding.FallbackValue);
    }

    /// <summary>
    /// Tests that ProvideValue returns the result of Binding.ProvideValue when both TargetObject and TargetProperty are valid.
    /// </summary>
    [TestMethod]
    public void ProvideValue_ValidTargetObjectAndProperty_ReturnsBindingProvideValueResult()
    {
        // Arrange
        var extension = new LocalizedExtension { Key = "TestKey", Module = "TestModule" };
        var mockServiceProvider = new Mock<IServiceProvider>();
        var dependencyObject = new DependencyObject();
        var dependencyProperty = DependencyProperty.RegisterAttached(
            "TestProperty",
            typeof(string),
            typeof(LocalizedExtensionTests),
            new PropertyMetadata(null));

        var mockProvideValueTarget = new Mock<IProvideValueTarget>();
        mockProvideValueTarget.Setup(pvt => pvt.TargetObject).Returns(dependencyObject);
        mockProvideValueTarget.Setup(pvt => pvt.TargetProperty).Returns(dependencyProperty);
        mockServiceProvider.Setup(sp => sp.GetService(typeof(IProvideValueTarget)))
            .Returns(mockProvideValueTarget.Object);

        // Act
        var result = extension.ProvideValue(mockServiceProvider.Object);

        // Assert
        // The result should be from binding.ProvideValue(serviceProvider), which typically returns a BindingExpression or similar
        Assert.IsNotNull(result);
        // Note: The exact type depends on WPF infrastructure, so we verify it's not a Binding object itself
        Assert.IsNotInstanceOfType<Binding>(result);
    }

    /// <summary>
    /// Tests that ProvideValue handles special characters in Key properly.
    /// </summary>
    [TestMethod]
    [DataRow("Key_With_Underscores")]
    [DataRow("Key-With-Dashes")]
    [DataRow("Key.With.Dots")]
    [DataRow("Key With Spaces")]
    [DataRow("Key@Special#Chars$")]
    public void ProvideValue_KeyWithSpecialCharacters_CreatesBindingCorrectly(string key)
    {
        // Arrange
        var extension = new LocalizedExtension { Key = key, Module = "TestModule" };
        var mockServiceProvider = new Mock<IServiceProvider>();
        mockServiceProvider.Setup(sp => sp.GetService(typeof(IProvideValueTarget))).Returns(null);

        // Act
        var result = extension.ProvideValue(mockServiceProvider.Object);

        // Assert
        Assert.IsInstanceOfType<Binding>(result);
        var binding = (Binding)result;
        Assert.AreEqual(LocalizationManager.Instance, binding.Source);
        Assert.AreEqual(BindingMode.OneWay, binding.Mode);
        Assert.AreEqual($"[TestModule.{key}]", binding.FallbackValue);
    }

    /// <summary>
    /// Tests that ProvideValue handles very long keys correctly.
    /// </summary>
    [TestMethod]
    public void ProvideValue_VeryLongKey_CreatesBindingCorrectly()
    {
        // Arrange
        var longKey = new string('A', 1000);
        var extension = new LocalizedExtension { Key = longKey, Module = "Module" };
        var mockServiceProvider = new Mock<IServiceProvider>();
        mockServiceProvider.Setup(sp => sp.GetService(typeof(IProvideValueTarget))).Returns(null);

        // Act
        var result = extension.ProvideValue(mockServiceProvider.Object);

        // Assert
        Assert.IsInstanceOfType<Binding>(result);
        var binding = (Binding)result;
        Assert.AreEqual(LocalizationManager.Instance, binding.Source);
        Assert.AreEqual(BindingMode.OneWay, binding.Mode);
        Assert.AreEqual($"[Module.{longKey}]", binding.FallbackValue);
    }

    /// <summary>
    /// Tests that ProvideValue handles very long module names correctly.
    /// </summary>
    [TestMethod]
    public void ProvideValue_VeryLongModule_CreatesBindingCorrectly()
    {
        // Arrange
        var longModule = new string('B', 1000);
        var extension = new LocalizedExtension { Key = "Key", Module = longModule };
        var mockServiceProvider = new Mock<IServiceProvider>();
        mockServiceProvider.Setup(sp => sp.GetService(typeof(IProvideValueTarget))).Returns(null);

        // Act
        var result = extension.ProvideValue(mockServiceProvider.Object);

        // Assert
        Assert.IsInstanceOfType<Binding>(result);
        var binding = (Binding)result;
        Assert.AreEqual(LocalizationManager.Instance, binding.Source);
        Assert.AreEqual(BindingMode.OneWay, binding.Mode);
        Assert.AreEqual($"[{longModule}.Key]", binding.FallbackValue);
    }

    /// <summary>
    /// Tests that ProvideValue returns the Binding object when TargetObject is null.
    /// </summary>
    [TestMethod]
    public void ProvideValue_TargetObjectNull_ReturnsBinding()
    {
        // Arrange
        var extension = new LocalizedExtension { Key = "TestKey", Module = "TestModule" };
        var mockServiceProvider = new Mock<IServiceProvider>();
        var mockProvideValueTarget = new Mock<IProvideValueTarget>();
        mockProvideValueTarget.Setup(pvt => pvt.TargetObject).Returns((object?)null);
        mockProvideValueTarget.Setup(pvt => pvt.TargetProperty).Returns(Mock.Of<DependencyProperty>());
        mockServiceProvider.Setup(sp => sp.GetService(typeof(IProvideValueTarget)))
            .Returns(mockProvideValueTarget.Object);

        // Act
        var result = extension.ProvideValue(mockServiceProvider.Object);

        // Assert
        Assert.IsInstanceOfType<Binding>(result);
    }

    /// <summary>
    /// Tests that ProvideValue returns the Binding object when TargetProperty is null.
    /// </summary>
    [TestMethod]
    public void ProvideValue_TargetPropertyNull_ReturnsBinding()
    {
        // Arrange
        var extension = new LocalizedExtension { Key = "TestKey", Module = "TestModule" };
        var mockServiceProvider = new Mock<IServiceProvider>();
        var mockProvideValueTarget = new Mock<IProvideValueTarget>();
        mockProvideValueTarget.Setup(pvt => pvt.TargetObject).Returns(new DependencyObject());
        mockProvideValueTarget.Setup(pvt => pvt.TargetProperty).Returns((object?)null);
        mockServiceProvider.Setup(sp => sp.GetService(typeof(IProvideValueTarget)))
            .Returns(mockProvideValueTarget.Object);

        // Act
        var result = extension.ProvideValue(mockServiceProvider.Object);

        // Assert
        Assert.IsInstanceOfType<Binding>(result);
    }
}


/// <summary>
/// Unit tests for the <see cref="Localized"/> class.
/// </summary>
[TestClass]
public sealed class LocalizedTests
{
    /// <summary>
    /// Tests that the parameterless constructor successfully creates a valid instance
    /// with inherited properties initialized to null.
    /// </summary>
    [TestMethod]
    public void Constructor_ParameterlessConstructor_CreatesValidInstance()
    {
        // Arrange & Act
        var localized = new Localized();

        // Assert
        Assert.IsNotNull(localized, "Constructor should create a non-null instance.");
        Assert.IsInstanceOfType(localized, typeof(Localized), "Instance should be of type Localized.");
        Assert.IsNull(localized.Module, "Module property should be null after parameterless construction.");
        Assert.IsNull(localized.Key, "Key property should be null after parameterless construction.");
    }

    /// <summary>
    /// Tests that the constructor correctly parses a valid "Module.Key" format.
    /// Input: "Shared.App_Title"
    /// Expected: Module = "Shared", Key = "App_Title"
    /// </summary>
    [TestMethod]
    public void Localized_ValidModuleAndKey_SplitsCorrectly()
    {
        // Arrange
        string fullKey = "Shared.App_Title";

        // Act
        var localized = new Localized(fullKey);

        // Assert
        Assert.AreEqual("Shared", localized.Module);
        Assert.AreEqual("App_Title", localized.Key);
    }

    /// <summary>
    /// Tests that the constructor handles a key without a module prefix.
    /// Input: "SimpleKey"
    /// Expected: Module = null, Key = "SimpleKey"
    /// </summary>
    [TestMethod]
    public void Localized_KeyWithoutModule_SetsKeyOnly()
    {
        // Arrange
        string fullKey = "SimpleKey";

        // Act
        var localized = new Localized(fullKey);

        // Assert
        Assert.IsNull(localized.Module);
        Assert.AreEqual("SimpleKey", localized.Key);
    }

    /// <summary>
    /// Tests that the constructor handles null input gracefully.
    /// Input: null
    /// Expected: Module = null, Key = null
    /// </summary>
    [TestMethod]
    public void Localized_NullInput_SetsPropertiesNull()
    {
        // Arrange
        string? fullKey = null;

        // Act
        var localized = new Localized(fullKey!);

        // Assert
        Assert.IsNull(localized.Module);
        Assert.IsNull(localized.Key);
    }

    /// <summary>
    /// Tests that the constructor handles empty string input.
    /// Input: ""
    /// Expected: Module = null, Key = null
    /// </summary>
    [TestMethod]
    public void Localized_EmptyString_SetsPropertiesNull()
    {
        // Arrange
        string fullKey = "";

        // Act
        var localized = new Localized(fullKey);

        // Assert
        Assert.IsNull(localized.Module);
        Assert.IsNull(localized.Key);
    }

    /// <summary>
    /// Tests that the constructor handles whitespace-only string input.
    /// Input: "   "
    /// Expected: Module = null, Key = null
    /// </summary>
    [TestMethod]
    public void Localized_WhitespaceString_SetsPropertiesNull()
    {
        // Arrange
        string fullKey = "   ";

        // Act
        var localized = new Localized(fullKey);

        // Assert
        Assert.IsNull(localized.Module);
        Assert.IsNull(localized.Key);
    }

    /// <summary>
    /// Tests that the constructor handles a string starting with a dot.
    /// Input: ".KeyOnly"
    /// Expected: Module = null, Key = ".KeyOnly" (treated as invalid dot position)
    /// </summary>
    [TestMethod]
    public void Localized_DotAtStart_TreatsAsKeyOnly()
    {
        // Arrange
        string fullKey = ".KeyOnly";

        // Act
        var localized = new Localized(fullKey);

        // Assert
        Assert.IsNull(localized.Module);
        Assert.AreEqual(".KeyOnly", localized.Key);
    }

    /// <summary>
    /// Tests that the constructor handles a string ending with a dot.
    /// Input: "ModuleOnly."
    /// Expected: Module = null, Key = "ModuleOnly." (treated as invalid dot position)
    /// </summary>
    [TestMethod]
    public void Localized_DotAtEnd_TreatsAsKeyOnly()
    {
        // Arrange
        string fullKey = "ModuleOnly.";

        // Act
        var localized = new Localized(fullKey);

        // Assert
        Assert.IsNull(localized.Module);
        Assert.AreEqual("ModuleOnly.", localized.Key);
    }

    /// <summary>
    /// Tests that the constructor handles a string with multiple dots, splitting at the first dot.
    /// Input: "Module.Sub.Key"
    /// Expected: Module = "Module", Key = "Sub.Key"
    /// </summary>
    [TestMethod]
    public void Localized_MultipleDots_SplitsAtFirstDot()
    {
        // Arrange
        string fullKey = "Module.Sub.Key";

        // Act
        var localized = new Localized(fullKey);

        // Assert
        Assert.AreEqual("Module", localized.Module);
        Assert.AreEqual("Sub.Key", localized.Key);
    }

    /// <summary>
    /// Tests that the constructor handles a single character string without a dot.
    /// Input: "A"
    /// Expected: Module = null, Key = "A"
    /// </summary>
    [TestMethod]
    public void Localized_SingleCharacter_SetsKeyOnly()
    {
        // Arrange
        string fullKey = "A";

        // Act
        var localized = new Localized(fullKey);

        // Assert
        Assert.IsNull(localized.Module);
        Assert.AreEqual("A", localized.Key);
    }

    /// <summary>
    /// Tests that the constructor handles a minimal valid "Module.Key" format with single characters.
    /// Input: "M.K"
    /// Expected: Module = "M", Key = "K"
    /// </summary>
    [TestMethod]
    public void Localized_MinimalModuleAndKey_SplitsCorrectly()
    {
        // Arrange
        string fullKey = "M.K";

        // Act
        var localized = new Localized(fullKey);

        // Assert
        Assert.AreEqual("M", localized.Module);
        Assert.AreEqual("K", localized.Key);
    }

    /// <summary>
    /// Tests that the constructor handles strings with special characters in module and key.
    /// Input: "Module_123.Key-456"
    /// Expected: Module = "Module_123", Key = "Key-456"
    /// </summary>
    [TestMethod]
    public void Localized_SpecialCharacters_SplitsCorrectly()
    {
        // Arrange
        string fullKey = "Module_123.Key-456";

        // Act
        var localized = new Localized(fullKey);

        // Assert
        Assert.AreEqual("Module_123", localized.Module);
        Assert.AreEqual("Key-456", localized.Key);
    }

    /// <summary>
    /// Tests that the constructor handles very long strings correctly.
    /// Input: Long string with valid "Module.Key" format
    /// Expected: Module and Key are split correctly regardless of length
    /// </summary>
    [TestMethod]
    public void Localized_VeryLongString_SplitsCorrectly()
    {
        // Arrange
        string longModule = new string('A', 1000);
        string longKey = new string('B', 1000);
        string fullKey = $"{longModule}.{longKey}";

        // Act
        var localized = new Localized(fullKey);

        // Assert
        Assert.AreEqual(longModule, localized.Module);
        Assert.AreEqual(longKey, localized.Key);
    }

    /// <summary>
    /// Tests that the constructor handles strings with unicode characters.
    /// Input: "模块.键"
    /// Expected: Module = "模块", Key = "键"
    /// </summary>
    [TestMethod]
    public void Localized_UnicodeCharacters_SplitsCorrectly()
    {
        // Arrange
        string fullKey = "模块.键";

        // Act
        var localized = new Localized(fullKey);

        // Assert
        Assert.AreEqual("模块", localized.Module);
        Assert.AreEqual("键", localized.Key);
    }

    /// <summary>
    /// Tests that the constructor handles tab and newline characters (whitespace).
    /// Input: "\t\n"
    /// Expected: Module = null, Key = null (treated as whitespace)
    /// </summary>
    [TestMethod]
    public void Localized_TabAndNewline_SetsPropertiesNull()
    {
        // Arrange
        string fullKey = "\t\n";

        // Act
        var localized = new Localized(fullKey);

        // Assert
        Assert.IsNull(localized.Module);
        Assert.IsNull(localized.Key);
    }

    /// <summary>
    /// Tests that the constructor handles a string with only a dot.
    /// Input: "."
    /// Expected: Module = null, Key = "." (dot at invalid position)
    /// </summary>
    [TestMethod]
    public void Localized_OnlyDot_TreatsAsKeyOnly()
    {
        // Arrange
        string fullKey = ".";

        // Act
        var localized = new Localized(fullKey);

        // Assert
        Assert.IsNull(localized.Module);
        Assert.AreEqual(".", localized.Key);
    }
}
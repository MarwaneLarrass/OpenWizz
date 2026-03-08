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
using System.Diagnostics.CodeAnalysis;
using System.Windows;
using System.Windows.Data;
using System.Windows.Markup;

using FluentAssertions;
using NSubstitute;
using OpenWizz.UI.Resources;
using Xunit;

namespace OpenWizz.UI.Resources.UnitTests
{
    /// <summary>
    /// Unit tests for <see cref="LocalizedExtension"/> class.
    /// </summary>
    public class LocalizedExtensionTests
    {
        #region Constructor Tests

        /// <summary>
        /// Verifies that the constructor correctly parses a valid "Module.Key" format,
        /// splitting at the first dot to set Module and Key properties.
        /// </summary>
        [Fact]
        public void Constructor_ValidModuleAndKey_SplitsCorrectly()
        {
            // Arrange & Act
            var sut = new LocalizedExtension("Shared.App_Title");

            // Assert
            sut.Module.Should().Be("Shared");
            sut.Key.Should().Be("App_Title");
        }

        /// <summary>
        /// Verifies that the constructor handles null input gracefully
        /// by returning early without setting Module or Key properties.
        /// </summary>
        [Fact]
        public void Constructor_NullFullKey_LeavesPropertiesNull()
        {
            // Arrange & Act
            var sut = new LocalizedExtension(null!);

            // Assert
            sut.Module.Should().BeNull();
            sut.Key.Should().BeNull();
        }

        /// <summary>
        /// Verifies that the constructor handles empty string input
        /// by returning early without setting Module or Key properties.
        /// </summary>
        [Fact]
        public void Constructor_EmptyFullKey_LeavesPropertiesNull()
        {
            // Arrange & Act
            var sut = new LocalizedExtension(string.Empty);

            // Assert
            sut.Module.Should().BeNull();
            sut.Key.Should().BeNull();
        }

        /// <summary>
        /// Verifies that the constructor handles whitespace-only input
        /// by returning early without setting Module or Key properties.
        /// </summary>
        [Theory]
        [InlineData(" ")]
        [InlineData("   ")]
        [InlineData("\t")]
        [InlineData("\r\n")]
        [InlineData("  \t  \r\n  ")]
        public void Constructor_WhitespaceFullKey_LeavesPropertiesNull(string whitespace)
        {
            // Arrange & Act
            var sut = new LocalizedExtension(whitespace);

            // Assert
            sut.Module.Should().BeNull();
            sut.Key.Should().BeNull();
        }

        /// <summary>
        /// Verifies that when fullKey contains no dot, the entire string
        /// is assigned to Key property and Module remains null.
        /// </summary>
        [Fact]
        public void Constructor_NoDot_SetsKeyToFullString()
        {
            // Arrange & Act
            var sut = new LocalizedExtension("SimpleKey");

            // Assert
            sut.Module.Should().BeNull();
            sut.Key.Should().Be("SimpleKey");
        }

        /// <summary>
        /// Verifies that when dot is at the beginning (position 0),
        /// the entire string is treated as Key without module separation.
        /// </summary>
        [Fact]
        public void Constructor_DotAtStart_SetsKeyToFullString()
        {
            // Arrange & Act
            var sut = new LocalizedExtension(".KeyWithoutModule");

            // Assert
            sut.Module.Should().BeNull();
            sut.Key.Should().Be(".KeyWithoutModule");
        }

        /// <summary>
        /// Verifies that when dot is at the end (last position),
        /// the entire string is treated as Key without module separation.
        /// </summary>
        [Fact]
        public void Constructor_DotAtEnd_SetsKeyToFullString()
        {
            // Arrange & Act
            var sut = new LocalizedExtension("ModuleWithoutKey.");

            // Assert
            sut.Module.Should().BeNull();
            sut.Key.Should().Be("ModuleWithoutKey.");
        }

        /// <summary>
        /// Verifies that the constructor splits at the FIRST dot only,
        /// allowing subsequent dots to remain part of the Key.
        /// </summary>
        [Fact]
        public void Constructor_MultipleDots_SplitsAtFirstDotOnly()
        {
            // Arrange & Act
            var sut = new LocalizedExtension("Module.Sub.Key.Name");

            // Assert
            sut.Module.Should().Be("Module");
            sut.Key.Should().Be("Sub.Key.Name");
        }

        /// <summary>
        /// Verifies that the constructor correctly handles minimum valid format
        /// with single character module and key.
        /// </summary>
        [Fact]
        public void Constructor_MinimalValidFormat_SplitsCorrectly()
        {
            // Arrange & Act
            var sut = new LocalizedExtension("M.K");

            // Assert
            sut.Module.Should().Be("M");
            sut.Key.Should().Be("K");
        }

        /// <summary>
        /// Verifies that the constructor correctly handles long module and key names.
        /// </summary>
        [Fact]
        public void Constructor_LongModuleAndKeyNames_SplitsCorrectly()
        {
            // Arrange
            var longModule = new string('A', 100);
            var longKey = new string('B', 100);
            var fullKey = $"{longModule}.{longKey}";

            // Act
            var sut = new LocalizedExtension(fullKey);

            // Assert
            sut.Module.Should().Be(longModule);
            sut.Key.Should().Be(longKey);
        }

        /// <summary>
        /// Verifies that the constructor handles special characters in both
        /// module and key portions of the input string.
        /// </summary>
        [Theory]
        [InlineData("Module_With_Underscores.Key_With_Underscores")]
        [InlineData("Module-With-Dashes.Key-With-Dashes")]
        [InlineData("Module123.Key456")]
        [InlineData("Модуль.Ключ")] // Unicode characters
        public void Constructor_SpecialCharactersInModuleAndKey_SplitsCorrectly(string fullKey)
        {
            // Arrange
            var expectedModule = fullKey.Substring(0, fullKey.IndexOf('.'));
            var expectedKey = fullKey.Substring(fullKey.IndexOf('.') + 1);

            // Act
            var sut = new LocalizedExtension(fullKey);

            // Assert
            sut.Module.Should().Be(expectedModule);
            sut.Key.Should().Be(expectedKey);
        }

        /// <summary>
        /// Verifies that when fullKey has consecutive dots, only the first dot
        /// is used for splitting and empty parts are preserved in the Key.
        /// </summary>
        [Fact]
        public void Constructor_ConsecutiveDots_SplitsAtFirstDot()
        {
            // Arrange & Act
            var sut = new LocalizedExtension("Module..Key");

            // Assert
            sut.Module.Should().Be("Module");
            sut.Key.Should().Be(".Key");
        }

        /// <summary>
        /// Verifies that when fullKey is only a single dot,
        /// the entire string is treated as Key.
        /// </summary>
        [Fact]
        public void Constructor_SingleDot_SetsKeyToFullString()
        {
            // Arrange & Act
            var sut = new LocalizedExtension(".");

            // Assert
            sut.Module.Should().BeNull();
            sut.Key.Should().Be(".");
        }

        /// <summary>
        /// Verifies that the constructor handles very long strings correctly.
        /// </summary>
        [Fact]
        public void Constructor_VeryLongString_HandlesCorrectly()
        {
            // Arrange
            var veryLongString = new string('X', 10000);

            // Act
            var sut = new LocalizedExtension(veryLongString);

            // Assert
            sut.Module.Should().BeNull();
            sut.Key.Should().Be(veryLongString);
        }

        #endregion

        /// <summary>
        /// Tests that ProvideValue throws ArgumentNullException when serviceProvider is null
        /// </summary>
        [Fact]
        public void ProvideValue_ServiceProviderIsNull_ThrowsArgumentNullException()
        {
            // Arrange
            var sut = new LocalizedExtension { Key = "TestKey" };

            // Act
            Action act = () => sut.ProvideValue(null!);

            // Assert
            act.Should().Throw<ArgumentNullException>()
                .WithParameterName("serviceProvider");
        }

        /// <summary>
        /// Tests that ProvideValue returns placeholder when Key is null
        /// </summary>
        [Fact]
        public void ProvideValue_KeyIsNull_ReturnsMissingKeyPlaceholder()
        {
            // Arrange
            var sut = new LocalizedExtension { Key = null };
            var serviceProvider = Substitute.For<IServiceProvider>();

            // Act
            var result = sut.ProvideValue(serviceProvider);

            // Assert
            result.Should().Be("[Missing Key]");
        }

        /// <summary>
        /// Tests that ProvideValue returns placeholder when Key is empty string
        /// </summary>
        [Fact]
        public void ProvideValue_KeyIsEmpty_ReturnsMissingKeyPlaceholder()
        {
            // Arrange
            var sut = new LocalizedExtension { Key = string.Empty };
            var serviceProvider = Substitute.For<IServiceProvider>();

            // Act
            var result = sut.ProvideValue(serviceProvider);

            // Assert
            result.Should().Be("[Missing Key]");
        }

        /// <summary>
        /// Tests that ProvideValue returns placeholder when Key is whitespace
        /// </summary>
        [Theory]
        [InlineData(" ")]
        [InlineData("   ")]
        [InlineData("\t")]
        [InlineData("\n")]
        [InlineData("\r\n")]
        public void ProvideValue_KeyIsWhitespace_ReturnsMissingKeyPlaceholder(string whitespaceKey)
        {
            // Arrange
            var sut = new LocalizedExtension { Key = whitespaceKey };
            var serviceProvider = Substitute.For<IServiceProvider>();

            // Act
            var result = sut.ProvideValue(serviceProvider);

            // Assert
            result.Should().Be("[Missing Key]");
        }

        /// <summary>
        /// Tests that ProvideValue creates binding when service provider does not provide IProvideValueTarget
        /// </summary>
        [Fact]
        public void ProvideValue_ServiceProviderDoesNotProvideIProvideValueTarget_ReturnsBinding()
        {
            // Arrange
            var sut = new LocalizedExtension { Module = "TestModule", Key = "TestKey" };
            var serviceProvider = Substitute.For<IServiceProvider>();
            serviceProvider.GetService(typeof(IProvideValueTarget)).Returns((object?)null);

            // Act
            var result = sut.ProvideValue(serviceProvider);

            // Assert
            result.Should().BeOfType<Binding>();
            var binding = (Binding)result;
            binding.Path.Path.Should().Be("[TestModule.TestKey]");
            binding.Mode.Should().Be(BindingMode.OneWay);
            binding.Source.Should().Be(LocalizationManager.Instance);
            binding.FallbackValue.Should().Be("[TestModule.TestKey]");
        }

        /// <summary>
        /// Tests that ProvideValue creates binding with only key when Module is null
        /// </summary>
        [Fact]
        public void ProvideValue_ModuleIsNull_CreatesBindingWithKeyOnly()
        {
            // Arrange
            var sut = new LocalizedExtension { Module = null, Key = "TestKey" };
            var serviceProvider = Substitute.For<IServiceProvider>();
            serviceProvider.GetService(typeof(IProvideValueTarget)).Returns((object?)null);

            // Act
            var result = sut.ProvideValue(serviceProvider);

            // Assert
            result.Should().BeOfType<Binding>();
            var binding = (Binding)result;
            binding.Path.Path.Should().Be("[TestKey]");
        }

        /// <summary>
        /// Tests that ProvideValue creates binding with only key when Module is empty
        /// </summary>
        [Fact]
        public void ProvideValue_ModuleIsEmpty_CreatesBindingWithKeyOnly()
        {
            // Arrange
            var sut = new LocalizedExtension { Module = string.Empty, Key = "TestKey" };
            var serviceProvider = Substitute.For<IServiceProvider>();
            serviceProvider.GetService(typeof(IProvideValueTarget)).Returns((object?)null);

            // Act
            var result = sut.ProvideValue(serviceProvider);

            // Assert
            result.Should().BeOfType<Binding>();
            var binding = (Binding)result;
            binding.Path.Path.Should().Be("[TestKey]");
        }

        /// <summary>
        /// Tests that ProvideValue creates binding with only key when Module is whitespace
        /// </summary>
        [Theory]
        [InlineData(" ")]
        [InlineData("   ")]
        [InlineData("\t")]
        public void ProvideValue_ModuleIsWhitespace_CreatesBindingWithKeyOnly(string whitespaceModule)
        {
            // Arrange
            var sut = new LocalizedExtension { Module = whitespaceModule, Key = "TestKey" };
            var serviceProvider = Substitute.For<IServiceProvider>();
            serviceProvider.GetService(typeof(IProvideValueTarget)).Returns((object?)null);

            // Act
            var result = sut.ProvideValue(serviceProvider);

            // Assert
            result.Should().BeOfType<Binding>();
            var binding = (Binding)result;
            binding.Path.Path.Should().Be("[TestKey]");
        }

        /// <summary>
        /// Tests that ProvideValue creates binding with Module.Key format when both are provided
        /// </summary>
        [Theory]
        [InlineData("Shared", "App_Title", "[Shared.App_Title]")]
        [InlineData("Profiles", "Username", "[Profiles.Username]")]
        [InlineData("M", "K", "[M.K]")]
        public void ProvideValue_ModuleAndKeyProvided_CreatesBindingWithFullKey(string module, string key, string expectedPath)
        {
            // Arrange
            var sut = new LocalizedExtension { Module = module, Key = key };
            var serviceProvider = Substitute.For<IServiceProvider>();
            serviceProvider.GetService(typeof(IProvideValueTarget)).Returns((object?)null);

            // Act
            var result = sut.ProvideValue(serviceProvider);

            // Assert
            result.Should().BeOfType<Binding>();
            var binding = (Binding)result;
            binding.Path.Path.Should().Be(expectedPath);
            binding.FallbackValue.Should().Be(expectedPath);
        }

        /// <summary>
        /// Tests that ProvideValue returns binding when IProvideValueTarget has null TargetObject
        /// </summary>
        [Fact]
        public void ProvideValue_IProvideValueTargetHasNullTargetObject_ReturnsBinding()
        {
            // Arrange
            var sut = new LocalizedExtension { Key = "TestKey" };
            var serviceProvider = Substitute.For<IServiceProvider>();
            var provideValueTarget = Substitute.For<IProvideValueTarget>();
            provideValueTarget.TargetObject.Returns((object?)null);
            provideValueTarget.TargetProperty.Returns(Substitute.For<DependencyProperty>());
            serviceProvider.GetService(typeof(IProvideValueTarget)).Returns(provideValueTarget);

            // Act
            var result = sut.ProvideValue(serviceProvider);

            // Assert
            result.Should().BeOfType<Binding>();
        }

        /// <summary>
        /// Tests that ProvideValue returns binding when IProvideValueTarget has null TargetProperty
        /// </summary>
        [Fact]
        public void ProvideValue_IProvideValueTargetHasNullTargetProperty_ReturnsBinding()
        {
            // Arrange
            var sut = new LocalizedExtension { Key = "TestKey" };
            var serviceProvider = Substitute.For<IServiceProvider>();
            var provideValueTarget = Substitute.For<IProvideValueTarget>();
            provideValueTarget.TargetObject.Returns(new DependencyObject());
            provideValueTarget.TargetProperty.Returns((object?)null);
            serviceProvider.GetService(typeof(IProvideValueTarget)).Returns(provideValueTarget);

            // Act
            var result = sut.ProvideValue(serviceProvider);

            // Assert
            result.Should().BeOfType<Binding>();
        }

        /// <summary>
        /// Tests that ProvideValue returns binding when TargetObject is not a DependencyObject
        /// </summary>
        [Fact]
        public void ProvideValue_TargetObjectIsNotDependencyObject_ReturnsBinding()
        {
            // Arrange
            var sut = new LocalizedExtension { Key = "TestKey" };
            var serviceProvider = Substitute.For<IServiceProvider>();
            var provideValueTarget = Substitute.For<IProvideValueTarget>();
            provideValueTarget.TargetObject.Returns(new object());
            provideValueTarget.TargetProperty.Returns(Substitute.For<DependencyProperty>());
            serviceProvider.GetService(typeof(IProvideValueTarget)).Returns(provideValueTarget);

            // Act
            var result = sut.ProvideValue(serviceProvider);

            // Assert
            result.Should().BeOfType<Binding>();
        }

        /// <summary>
        /// Tests that ProvideValue returns binding when TargetProperty is not a DependencyProperty
        /// </summary>
        [Fact]
        public void ProvideValue_TargetPropertyIsNotDependencyProperty_ReturnsBinding()
        {
            // Arrange
            var sut = new LocalizedExtension { Key = "TestKey" };
            var serviceProvider = Substitute.For<IServiceProvider>();
            var provideValueTarget = Substitute.For<IProvideValueTarget>();
            provideValueTarget.TargetObject.Returns(new DependencyObject());
            provideValueTarget.TargetProperty.Returns(new object());
            serviceProvider.GetService(typeof(IProvideValueTarget)).Returns(provideValueTarget);

            // Act
            var result = sut.ProvideValue(serviceProvider);

            // Assert
            result.Should().BeOfType<Binding>();
        }

        /// <summary>
        /// Tests that ProvideValue handles special characters in key correctly
        /// </summary>
        [Theory]
        [InlineData("Key_With_Underscores")]
        [InlineData("Key-With-Dashes")]
        [InlineData("Key123")]
        [InlineData("Key.With.Dots")]
        public void ProvideValue_KeyWithSpecialCharacters_CreatesBindingCorrectly(string key)
        {
            // Arrange
            var sut = new LocalizedExtension { Module = "Module", Key = key };
            var serviceProvider = Substitute.For<IServiceProvider>();
            serviceProvider.GetService(typeof(IProvideValueTarget)).Returns((object?)null);

            // Act
            var result = sut.ProvideValue(serviceProvider);

            // Assert
            result.Should().BeOfType<Binding>();
            var binding = (Binding)result;
            binding.Path.Path.Should().Be($"[Module.{key}]");
        }

        /// <summary>
        /// Tests that ProvideValue handles very long keys correctly
        /// </summary>
        [Fact]
        public void ProvideValue_VeryLongKey_CreatesBindingCorrectly()
        {
            // Arrange
            var longKey = new string('A', 1000);
            var sut = new LocalizedExtension { Module = "Module", Key = longKey };
            var serviceProvider = Substitute.For<IServiceProvider>();
            serviceProvider.GetService(typeof(IProvideValueTarget)).Returns((object?)null);

            // Act
            var result = sut.ProvideValue(serviceProvider);

            // Assert
            result.Should().BeOfType<Binding>();
            var binding = (Binding)result;
            binding.Path.Path.Should().Be($"[Module.{longKey}]");
        }

        /// <summary>
        /// Tests that ProvideValue creates binding with correct source pointing to LocalizationManager instance
        /// </summary>
        [Fact]
        public void ProvideValue_ValidInput_BindingSourceIsLocalizationManager()
        {
            // Arrange
            var sut = new LocalizedExtension { Key = "TestKey" };
            var serviceProvider = Substitute.For<IServiceProvider>();
            serviceProvider.GetService(typeof(IProvideValueTarget)).Returns((object?)null);

            // Act
            var result = sut.ProvideValue(serviceProvider);

            // Assert
            result.Should().BeOfType<Binding>();
            var binding = (Binding)result;
            binding.Source.Should().BeSameAs(LocalizationManager.Instance);
        }

        /// <summary>
        /// Tests that the parameterless constructor creates a valid instance
        /// with Module and Key properties initialized to null.
        /// </summary>
        [Fact]
        public void LocalizedExtension_DefaultConstructor_CreatesInstanceWithNullProperties()
        {
            // Act
            var sut = new LocalizedExtension();

            // Assert
            sut.Should().NotBeNull();
            sut.Module.Should().BeNull();
            sut.Key.Should().BeNull();
        }

        /// <summary>
        /// Tests that the parameterless constructor creates an instance
        /// that is assignable to MarkupExtension base type.
        /// </summary>
        [Fact]
        public void LocalizedExtension_DefaultConstructor_CreatesInstanceAssignableToMarkupExtension()
        {
            // Act
            var sut = new LocalizedExtension();

            // Assert
            sut.Should().BeAssignableTo<MarkupExtension>();
        }

        /// <summary>
        /// Tests that the parameterless constructor allows subsequent property assignments.
        /// </summary>
        [Fact]
        public void LocalizedExtension_DefaultConstructor_AllowsPropertyAssignment()
        {
            // Arrange
            var sut = new LocalizedExtension();

            // Act
            sut.Module = "TestModule";
            sut.Key = "TestKey";

            // Assert
            sut.Module.Should().Be("TestModule");
            sut.Key.Should().Be("TestKey");
        }
    }
}

namespace OpenWizz.UI.Resources.UnitTests
{
    /// <summary>
    /// Unit tests for the <see cref="Localized"/> class.
    /// </summary>
    public class LocalizedTests
    {
        /// <summary>
        /// Tests that the parameterless constructor creates a valid instance
        /// with null Module and Key properties.
        /// </summary>
        [Fact]
        public void Localized_ParameterlessConstructor_CreatesInstanceWithNullProperties()
        {
            // Act
            var result = new Localized();

            // Assert
            result.Should().NotBeNull();
            result.Module.Should().BeNull();
            result.Key.Should().BeNull();
        }

        /// <summary>
        /// Tests that the parameterless constructor creates an instance
        /// that inherits from LocalizedExtension.
        /// </summary>
        [Fact]
        public void Localized_ParameterlessConstructor_CreatesInstanceOfCorrectType()
        {
            // Act
            var result = new Localized();

            // Assert
            result.Should().BeAssignableTo<LocalizedExtension>();
        }

        /// <summary>
        /// Tests that the parameterless constructor does not throw any exceptions.
        /// </summary>
        [Fact]
        public void Localized_ParameterlessConstructor_DoesNotThrowException()
        {
            // Act
            var act = () => new Localized();

            // Assert
            act.Should().NotThrow();
        }

        /// <summary>
        /// Tests that the Localized constructor correctly parses various fullKey formats
        /// including null, empty, whitespace, valid Module.Key format, and edge cases.
        /// </summary>
        /// <param name="fullKey">The full resource key to parse.</param>
        /// <param name="expectedModule">The expected module name after parsing.</param>
        /// <param name="expectedKey">The expected key name after parsing.</param>
        [Theory]
        [InlineData(null, null, null)]
        [InlineData("", null, null)]
        [InlineData("   ", null, null)]
        [InlineData("\t\n", null, null)]
        [InlineData("Shared.App_Title", "Shared", "App_Title")]
        [InlineData("Profiles.User_Name", "Profiles", "User_Name")]
        [InlineData("A.B", "A", "B")]
        [InlineData("SimpleKey", null, "SimpleKey")]
        [InlineData(".Key", null, ".Key")]
        [InlineData("Module.", null, "Module.")]
        [InlineData(".", null, ".")]
        [InlineData("Module.Sub.Key", "Module", "Sub.Key")]
        [InlineData("A.B.C.D", "A", "B.C.D")]
        [InlineData("VeryLongModuleName.VeryLongKeyName_With_Underscores_And_Numbers_12345", "VeryLongModuleName", "VeryLongKeyName_With_Underscores_And_Numbers_12345")]
        [InlineData("Special!@#.Key$%^", "Special!@#", "Key$%^")]
        [InlineData("Module.Key.With.Many.Dots", "Module", "Key.With.Many.Dots")]
        public void Localized_VariousFullKeyFormats_ParsesCorrectly(string? fullKey, string? expectedModule, string? expectedKey)
        {
            // Arrange & Act
            var sut = new Localized(fullKey!);

            // Assert
            sut.Module.Should().Be(expectedModule);
            sut.Key.Should().Be(expectedKey);
        }

        /// <summary>
        /// Tests that the Localized constructor handles extreme string lengths correctly
        /// without throwing exceptions.
        /// </summary>
        [Fact]
        public void Localized_VeryLongString_DoesNotThrow()
        {
            // Arrange
            var veryLongModule = new string('M', 10000);
            var veryLongKey = new string('K', 10000);
            var fullKey = $"{veryLongModule}.{veryLongKey}";

            // Act
            var act = () => new Localized(fullKey);

            // Assert
            act.Should().NotThrow();
            var result = act();
            result.Module.Should().Be(veryLongModule);
            result.Key.Should().Be(veryLongKey);
        }

        /// <summary>
        /// Tests that the Localized constructor handles strings with only a key (no module)
        /// and sets Module to null and Key to the entire input.
        /// </summary>
        [Theory]
        [InlineData("JustAKey")]
        [InlineData("AnotherKeyWithoutModule")]
        [InlineData("Key_With_Underscores")]
        public void Localized_KeyWithoutModule_SetsKeyAndModuleIsNull(string fullKey)
        {
            // Arrange & Act
            var sut = new Localized(fullKey);

            // Assert
            sut.Module.Should().BeNull();
            sut.Key.Should().Be(fullKey);
        }

        /// <summary>
        /// Tests that the Localized constructor handles edge case where dot is at invalid positions
        /// (start or end) and treats the entire string as the key.
        /// </summary>
        [Theory]
        [InlineData(".")]
        [InlineData(".StartWithDot")]
        [InlineData("EndWithDot.")]
        public void Localized_DotAtInvalidPosition_TreatsEntireStringAsKey(string fullKey)
        {
            // Arrange & Act
            var sut = new Localized(fullKey);

            // Assert
            sut.Module.Should().BeNull();
            sut.Key.Should().Be(fullKey);
        }

        /// <summary>
        /// Tests that the Localized constructor correctly splits at the first dot
        /// when multiple dots are present in the fullKey.
        /// </summary>
        [Fact]
        public void Localized_MultipleDotsInKey_SplitsAtFirstDot()
        {
            // Arrange
            var fullKey = "FirstPart.Second.Third.Fourth";

            // Act
            var sut = new Localized(fullKey);

            // Assert
            sut.Module.Should().Be("FirstPart");
            sut.Key.Should().Be("Second.Third.Fourth");
        }

        /// <summary>
        /// Tests that the Localized constructor does not throw any exceptions
        /// for valid Module.Key format input.
        /// </summary>
        [Fact]
        public void Localized_ValidModuleKeyFormat_DoesNotThrow()
        {
            // Arrange
            var fullKey = "ValidModule.ValidKey";

            // Act
            var act = () => new Localized(fullKey);

            // Assert
            act.Should().NotThrow();
        }

        /// <summary>
        /// Tests that the Localized constructor does not throw any exceptions
        /// for null input and properties remain null.
        /// </summary>
        [Fact]
        public void Localized_NullFullKey_DoesNotThrowAndPropertiesAreNull()
        {
            // Arrange
            string? fullKey = null;

            // Act
            var act = () => new Localized(fullKey!);

            // Assert
            act.Should().NotThrow();
            var result = act();
            result.Module.Should().BeNull();
            result.Key.Should().BeNull();
        }

        /// <summary>
        /// Tests that the Localized constructor handles strings with special and control characters
        /// correctly without throwing exceptions.
        /// </summary>
        [Theory]
        [InlineData("Module\nWith\nNewlines.Key")]
        [InlineData("Module\tWith\tTabs.Key")]
        [InlineData("Module With Spaces.Key With Spaces")]
        [InlineData("Module@#$.Key!@#")]
        public void Localized_SpecialCharactersInFullKey_HandlesCorrectly(string fullKey)
        {
            // Arrange & Act
            var act = () => new Localized(fullKey);

            // Assert
            act.Should().NotThrow();
        }
    }
}
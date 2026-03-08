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
using OpenWizz.UI;
using Xunit;

namespace OpenWizz.UI.UnitTests
{
    /// <summary>
    /// Unit tests for the NativeSecurityOptions struct.
    /// </summary>
    public class NativeSecurityOptionsTests
    {
        /// <summary>
        /// Tests that the EnableEncryption getter returns the correct boolean value
        /// based on the underlying EnableEncryptionInt field value.
        /// </summary>
        /// <param name="enableEncryptionInt">The integer value to set in EnableEncryptionInt field</param>
        /// <param name="expectedResult">The expected boolean result from EnableEncryption getter</param>
        [Theory]
        [InlineData(0, false)]
        [InlineData(1, true)]
        [InlineData(-1, true)]
        [InlineData(2, true)]
        [InlineData(100, true)]
        [InlineData(-100, true)]
        [InlineData(int.MaxValue, true)]
        [InlineData(int.MinValue, true)]
        public void EnableEncryption_Get_ReturnsExpectedBooleanValue(int enableEncryptionInt, bool expectedResult)
        {
            // Arrange
            var options = new NativeSecurityOptions
            {
                EnableEncryptionInt = enableEncryptionInt
            };

            // Act
            bool result = options.EnableEncryption;

            // Assert
            result.Should().Be(expectedResult);
        }

        /// <summary>
        /// Tests that the EnableEncryption setter correctly sets the underlying
        /// EnableEncryptionInt field to 1 for true and 0 for false.
        /// </summary>
        /// <param name="value">The boolean value to set</param>
        /// <param name="expectedInt">The expected integer value in EnableEncryptionInt field</param>
        [Theory]
        [InlineData(true, 1)]
        [InlineData(false, 0)]
        public void EnableEncryption_Set_SetsCorrectIntegerValue(bool value, int expectedInt)
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.EnableEncryption = value;

            // Assert
            options.EnableEncryptionInt.Should().Be(expectedInt);
        }

        /// <summary>
        /// Tests that setting EnableEncryption and then getting it returns the same boolean value,
        /// verifying the round-trip behavior of the property.
        /// </summary>
        /// <param name="value">The boolean value to test in round-trip</param>
        [Theory]
        [InlineData(true)]
        [InlineData(false)]
        public void EnableEncryption_RoundTrip_ReturnsSetValue(bool value)
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.EnableEncryption = value;
            bool result = options.EnableEncryption;

            // Assert
            result.Should().Be(value);
        }

        /// <summary>
        /// Tests that setting GenerateRecoveryKey property to true correctly sets the underlying integer field to 1.
        /// </summary>
        [Fact]
        public void GenerateRecoveryKey_SetToTrue_SetsIntegerFieldToOne()
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.GenerateRecoveryKey = true;

            // Assert
            options.GenerateRecoveryKeyInt.Should().Be(1);
        }

        /// <summary>
        /// Tests that setting GenerateRecoveryKey property to false correctly sets the underlying integer field to 0.
        /// </summary>
        [Fact]
        public void GenerateRecoveryKey_SetToFalse_SetsIntegerFieldToZero()
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.GenerateRecoveryKey = false;

            // Assert
            options.GenerateRecoveryKeyInt.Should().Be(0);
        }

        /// <summary>
        /// Tests that getting GenerateRecoveryKey property returns false when the underlying integer field is zero.
        /// </summary>
        [Fact]
        public void GenerateRecoveryKey_GetWhenIntegerFieldIsZero_ReturnsFalse()
        {
            // Arrange
            var options = new NativeSecurityOptions
            {
                GenerateRecoveryKeyInt = 0
            };

            // Act
            var result = options.GenerateRecoveryKey;

            // Assert
            result.Should().BeFalse();
        }

        /// <summary>
        /// Tests that getting GenerateRecoveryKey property returns true when the underlying integer field is one.
        /// </summary>
        [Fact]
        public void GenerateRecoveryKey_GetWhenIntegerFieldIsOne_ReturnsTrue()
        {
            // Arrange
            var options = new NativeSecurityOptions
            {
                GenerateRecoveryKeyInt = 1
            };

            // Act
            var result = options.GenerateRecoveryKey;

            // Assert
            result.Should().BeTrue();
        }

        /// <summary>
        /// Tests that getting GenerateRecoveryKey property returns true for various non-zero integer values.
        /// This validates that any non-zero value is treated as true, not just 1.
        /// </summary>
        /// <param name="intValue">The non-zero integer value to test</param>
        [Theory]
        [InlineData(2)]
        [InlineData(100)]
        [InlineData(-1)]
        [InlineData(-100)]
        [InlineData(int.MaxValue)]
        [InlineData(int.MinValue)]
        public void GenerateRecoveryKey_GetWhenIntegerFieldIsNonZero_ReturnsTrue(int intValue)
        {
            // Arrange
            var options = new NativeSecurityOptions
            {
                GenerateRecoveryKeyInt = intValue
            };

            // Act
            var result = options.GenerateRecoveryKey;

            // Assert
            result.Should().BeTrue();
        }

        /// <summary>
        /// Tests that setting GenerateRecoveryKey multiple times works correctly and maintains idempotency.
        /// </summary>
        [Fact]
        public void GenerateRecoveryKey_SetMultipleTimes_WorksCorrectly()
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act & Assert - Set to true
            options.GenerateRecoveryKey = true;
            options.GenerateRecoveryKeyInt.Should().Be(1);
            options.GenerateRecoveryKey.Should().BeTrue();

            // Act & Assert - Set to false
            options.GenerateRecoveryKey = false;
            options.GenerateRecoveryKeyInt.Should().Be(0);
            options.GenerateRecoveryKey.Should().BeFalse();

            // Act & Assert - Set to true again
            options.GenerateRecoveryKey = true;
            options.GenerateRecoveryKeyInt.Should().Be(1);
            options.GenerateRecoveryKey.Should().BeTrue();
        }

        /// <summary>
        /// Tests round-trip behavior: setting via property and reading back should preserve the boolean value.
        /// </summary>
        /// <param name="value">The boolean value to test</param>
        [Theory]
        [InlineData(true)]
        [InlineData(false)]
        public void GenerateRecoveryKey_RoundTrip_PreservesValue(bool value)
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.GenerateRecoveryKey = value;
            var result = options.GenerateRecoveryKey;

            // Assert
            result.Should().Be(value);
        }

        /// <summary>
        /// Tests that setting the EnableIntegrity property correctly sets the underlying EnableIntegrityInt field.
        /// </summary>
        /// <param name="value">The boolean value to set</param>
        /// <param name="expectedInt">The expected integer value in the backing field</param>
        [Theory]
        [InlineData(true, 1)]
        [InlineData(false, 0)]
        public void EnableIntegrity_SetValue_SetsBackingFieldCorrectly(bool value, int expectedInt)
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.EnableIntegrity = value;

            // Assert
            options.EnableIntegrityInt.Should().Be(expectedInt);
        }

        /// <summary>
        /// Tests that getting the EnableIntegrity property returns the correct boolean value based on the backing field.
        /// The property returns true for any non-zero value and false for zero.
        /// </summary>
        /// <param name="backingFieldValue">The integer value in the backing field</param>
        /// <param name="expectedResult">The expected boolean result</param>
        [Theory]
        [InlineData(0, false)]
        [InlineData(1, true)]
        [InlineData(-1, true)]
        [InlineData(2, true)]
        [InlineData(100, true)]
        [InlineData(-100, true)]
        [InlineData(int.MaxValue, true)]
        [InlineData(int.MinValue, true)]
        public void EnableIntegrity_GetValue_ReturnsCorrectBooleanBasedOnBackingField(int backingFieldValue, bool expectedResult)
        {
            // Arrange
            var options = new NativeSecurityOptions
            {
                EnableIntegrityInt = backingFieldValue
            };

            // Act
            var result = options.EnableIntegrity;

            // Assert
            result.Should().Be(expectedResult);
        }

        /// <summary>
        /// Tests round-trip behavior: setting a boolean value and reading it back returns the same value.
        /// </summary>
        /// <param name="value">The boolean value to set and verify</param>
        [Theory]
        [InlineData(true)]
        [InlineData(false)]
        public void EnableIntegrity_SetAndGet_ReturnsSetValue(bool value)
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.EnableIntegrity = value;
            var result = options.EnableIntegrity;

            // Assert
            result.Should().Be(value);
        }

        /// <summary>
        /// Tests that toggling the EnableIntegrity property multiple times correctly updates the state.
        /// </summary>
        [Fact]
        public void EnableIntegrity_ToggleMultipleTimes_CorrectlyUpdatesState()
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act & Assert - Set to true
            options.EnableIntegrity = true;
            options.EnableIntegrity.Should().BeTrue();
            options.EnableIntegrityInt.Should().Be(1);

            // Act & Assert - Set to false
            options.EnableIntegrity = false;
            options.EnableIntegrity.Should().BeFalse();
            options.EnableIntegrityInt.Should().Be(0);

            // Act & Assert - Set to true again
            options.EnableIntegrity = true;
            options.EnableIntegrity.Should().BeTrue();
            options.EnableIntegrityInt.Should().Be(1);
        }

        /// <summary>
        /// Tests that default initialization of the struct results in EnableIntegrity being false.
        /// </summary>
        [Fact]
        public void EnableIntegrity_DefaultInitialization_ReturnsFalse()
        {
            // Arrange & Act
            var options = new NativeSecurityOptions();

            // Assert
            options.EnableIntegrity.Should().BeFalse();
            options.EnableIntegrityInt.Should().Be(0);
        }

        /// <summary>
        /// Tests that VerifyAfterWrite getter returns false when VerifyAfterWriteInt is zero.
        /// </summary>
        [Fact]
        public void VerifyAfterWrite_WhenVerifyAfterWriteIntIsZero_ReturnsFalse()
        {
            // Arrange
            var options = new NativeSecurityOptions
            {
                VerifyAfterWriteInt = 0
            };

            // Act
            var result = options.VerifyAfterWrite;

            // Assert
            result.Should().BeFalse();
        }

        /// <summary>
        /// Tests that VerifyAfterWrite getter returns true when VerifyAfterWriteInt has various non-zero values.
        /// </summary>
        /// <param name="intValue">The integer value to test</param>
        [Theory]
        [InlineData(1)]
        [InlineData(-1)]
        [InlineData(2)]
        [InlineData(100)]
        [InlineData(int.MaxValue)]
        [InlineData(int.MinValue)]
        public void VerifyAfterWrite_WhenVerifyAfterWriteIntIsNonZero_ReturnsTrue(int intValue)
        {
            // Arrange
            var options = new NativeSecurityOptions
            {
                VerifyAfterWriteInt = intValue
            };

            // Act
            var result = options.VerifyAfterWrite;

            // Assert
            result.Should().BeTrue();
        }

        /// <summary>
        /// Tests that VerifyAfterWrite setter sets VerifyAfterWriteInt to 1 when value is true.
        /// </summary>
        [Fact]
        public void VerifyAfterWrite_WhenSetToTrue_SetsVerifyAfterWriteIntToOne()
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.VerifyAfterWrite = true;

            // Assert
            options.VerifyAfterWriteInt.Should().Be(1);
        }

        /// <summary>
        /// Tests that VerifyAfterWrite setter sets VerifyAfterWriteInt to 0 when value is false.
        /// </summary>
        [Fact]
        public void VerifyAfterWrite_WhenSetToFalse_SetsVerifyAfterWriteIntToZero()
        {
            // Arrange
            var options = new NativeSecurityOptions
            {
                VerifyAfterWriteInt = 999 // Start with non-zero value
            };

            // Act
            options.VerifyAfterWrite = false;

            // Assert
            options.VerifyAfterWriteInt.Should().Be(0);
        }

        /// <summary>
        /// Tests that VerifyAfterWrite round-trip (set true then get) returns true.
        /// </summary>
        [Fact]
        public void VerifyAfterWrite_WhenSetTrueAndGet_ReturnsTrue()
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.VerifyAfterWrite = true;
            var result = options.VerifyAfterWrite;

            // Assert
            result.Should().BeTrue();
        }

        /// <summary>
        /// Tests that VerifyAfterWrite round-trip (set false then get) returns false.
        /// </summary>
        [Fact]
        public void VerifyAfterWrite_WhenSetFalseAndGet_ReturnsFalse()
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.VerifyAfterWrite = false;
            var result = options.VerifyAfterWrite;

            // Assert
            result.Should().BeFalse();
        }

        /// <summary>
        /// Tests that VerifyAfterWrite can be toggled multiple times.
        /// </summary>
        [Fact]
        public void VerifyAfterWrite_WhenToggledMultipleTimes_BehavesCorrectly()
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act & Assert - Toggle true
            options.VerifyAfterWrite = true;
            options.VerifyAfterWrite.Should().BeTrue();
            options.VerifyAfterWriteInt.Should().Be(1);

            // Act & Assert - Toggle false
            options.VerifyAfterWrite = false;
            options.VerifyAfterWrite.Should().BeFalse();
            options.VerifyAfterWriteInt.Should().Be(0);

            // Act & Assert - Toggle true again
            options.VerifyAfterWrite = true;
            options.VerifyAfterWrite.Should().BeTrue();
            options.VerifyAfterWriteInt.Should().Be(1);
        }

        /// <summary>
        /// Tests that ExcludeTempFiles getter returns false when ExcludeTempFilesInt is zero.
        /// Input: ExcludeTempFilesInt = 0
        /// Expected: ExcludeTempFiles returns false
        /// </summary>
        [Fact]
        public void ExcludeTempFiles_GetWhenIntIsZero_ReturnsFalse()
        {
            // Arrange
            var options = new NativeSecurityOptions { ExcludeTempFilesInt = 0 };

            // Act
            var result = options.ExcludeTempFiles;

            // Assert
            result.Should().BeFalse();
        }

        /// <summary>
        /// Tests that ExcludeTempFiles getter returns true when ExcludeTempFilesInt is any non-zero value.
        /// Input: ExcludeTempFilesInt = various non-zero values (positive, negative, extremes)
        /// Expected: ExcludeTempFiles returns true for all non-zero values
        /// </summary>
        /// <param name="intValue">The non-zero integer value to test</param>
        [Theory]
        [InlineData(1)]
        [InlineData(-1)]
        [InlineData(2)]
        [InlineData(100)]
        [InlineData(-100)]
        [InlineData(int.MaxValue)]
        [InlineData(int.MinValue)]
        public void ExcludeTempFiles_GetWhenIntIsNonZero_ReturnsTrue(int intValue)
        {
            // Arrange
            var options = new NativeSecurityOptions { ExcludeTempFilesInt = intValue };

            // Act
            var result = options.ExcludeTempFiles;

            // Assert
            result.Should().BeTrue();
        }

        /// <summary>
        /// Tests that ExcludeTempFiles setter sets ExcludeTempFilesInt to 1 when assigned true.
        /// Input: ExcludeTempFiles = true
        /// Expected: ExcludeTempFilesInt = 1
        /// </summary>
        [Fact]
        public void ExcludeTempFiles_SetToTrue_SetsIntToOne()
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.ExcludeTempFiles = true;

            // Assert
            options.ExcludeTempFilesInt.Should().Be(1);
        }

        /// <summary>
        /// Tests that ExcludeTempFiles setter sets ExcludeTempFilesInt to 0 when assigned false.
        /// Input: ExcludeTempFiles = false (with ExcludeTempFilesInt initially non-zero)
        /// Expected: ExcludeTempFilesInt = 0
        /// </summary>
        [Fact]
        public void ExcludeTempFiles_SetToFalse_SetsIntToZero()
        {
            // Arrange
            var options = new NativeSecurityOptions { ExcludeTempFilesInt = 999 };

            // Act
            options.ExcludeTempFiles = false;

            // Assert
            options.ExcludeTempFilesInt.Should().Be(0);
        }

        /// <summary>
        /// Tests that ExcludeTempFiles property correctly round-trips boolean values.
        /// Input: Set ExcludeTempFiles to true or false
        /// Expected: Getting ExcludeTempFiles returns the same value, and ExcludeTempFilesInt has expected value
        /// </summary>
        /// <param name="boolValue">The boolean value to set</param>
        /// <param name="expectedIntValue">The expected integer value after setting</param>
        [Theory]
        [InlineData(true, 1)]
        [InlineData(false, 0)]
        public void ExcludeTempFiles_RoundTrip_MaintainsCorrectValues(bool boolValue, int expectedIntValue)
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.ExcludeTempFiles = boolValue;
            var retrievedValue = options.ExcludeTempFiles;

            // Assert
            retrievedValue.Should().Be(boolValue);
            options.ExcludeTempFilesInt.Should().Be(expectedIntValue);
        }

        /// <summary>
        /// Tests that setting ExcludeTempFiles to false always results in zero regardless of previous value.
        /// Input: ExcludeTempFilesInt with various non-zero values, then set ExcludeTempFiles to false
        /// Expected: ExcludeTempFilesInt = 0
        /// </summary>
        /// <param name="initialIntValue">The initial non-zero integer value</param>
        [Theory]
        [InlineData(1)]
        [InlineData(-1)]
        [InlineData(100)]
        [InlineData(int.MaxValue)]
        [InlineData(int.MinValue)]
        public void ExcludeTempFiles_SetToFalseFromVariousNonZeroValues_AlwaysSetsToZero(int initialIntValue)
        {
            // Arrange
            var options = new NativeSecurityOptions { ExcludeTempFilesInt = initialIntValue };

            // Act
            options.ExcludeTempFiles = false;

            // Assert
            options.ExcludeTempFilesInt.Should().Be(0);
            options.ExcludeTempFiles.Should().BeFalse();
        }

        /// <summary>
        /// Verifies that the ExcludeSensitiveData property correctly sets the underlying integer field
        /// when setting true or false values.
        /// </summary>
        /// <param name="propertyValue">The boolean value to set on the property</param>
        /// <param name="expectedIntValue">The expected underlying integer field value</param>
        [Theory]
        [InlineData(true, 1)]
        [InlineData(false, 0)]
        public void ExcludeSensitiveData_SetProperty_SetsUnderlyingIntField(bool propertyValue, int expectedIntValue)
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.ExcludeSensitiveData = propertyValue;

            // Assert
            options.ExcludeSensitiveDataInt.Should().Be(expectedIntValue);
        }

        /// <summary>
        /// Verifies that the ExcludeSensitiveData property getter returns the correct boolean value
        /// based on the underlying integer field value. Any non-zero integer should return true,
        /// and zero should return false.
        /// </summary>
        /// <param name="intFieldValue">The value to set on the underlying integer field</param>
        /// <param name="expectedPropertyValue">The expected boolean value from the property getter</param>
        [Theory]
        [InlineData(0, false)]
        [InlineData(1, true)]
        [InlineData(-1, true)]
        [InlineData(2, true)]
        [InlineData(100, true)]
        [InlineData(-100, true)]
        [InlineData(int.MaxValue, true)]
        [InlineData(int.MinValue, true)]
        public void ExcludeSensitiveData_GetProperty_ReturnsCorrectBooleanBasedOnIntField(int intFieldValue, bool expectedPropertyValue)
        {
            // Arrange
            var options = new NativeSecurityOptions
            {
                ExcludeSensitiveDataInt = intFieldValue
            };

            // Act
            var actualValue = options.ExcludeSensitiveData;

            // Assert
            actualValue.Should().Be(expectedPropertyValue);
        }

        /// <summary>
        /// Verifies that setting the ExcludeSensitiveData property and then reading it back
        /// returns the same value (round-trip test).
        /// </summary>
        /// <param name="value">The boolean value to set and verify</param>
        [Theory]
        [InlineData(true)]
        [InlineData(false)]
        public void ExcludeSensitiveData_RoundTrip_ReturnsSameValue(bool value)
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.ExcludeSensitiveData = value;
            var actualValue = options.ExcludeSensitiveData;

            // Assert
            actualValue.Should().Be(value);
        }

        /// <summary>
        /// Tests that setting ExcludeBrowserCache to true sets the backing integer field to 1.
        /// </summary>
        [Fact]
        public void ExcludeBrowserCache_SetTrue_SetsBackingFieldToOne()
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.ExcludeBrowserCache = true;

            // Assert
            options.ExcludeBrowserCacheInt.Should().Be(1);
        }

        /// <summary>
        /// Tests that setting ExcludeBrowserCache to false sets the backing integer field to 0.
        /// </summary>
        [Fact]
        public void ExcludeBrowserCache_SetFalse_SetsBackingFieldToZero()
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.ExcludeBrowserCache = false;

            // Assert
            options.ExcludeBrowserCacheInt.Should().Be(0);
        }

        /// <summary>
        /// Tests that getting ExcludeBrowserCache returns false when the backing field is 0.
        /// </summary>
        [Fact]
        public void ExcludeBrowserCache_GetWithBackingFieldZero_ReturnsFalse()
        {
            // Arrange
            var options = new NativeSecurityOptions
            {
                ExcludeBrowserCacheInt = 0
            };

            // Act
            var result = options.ExcludeBrowserCache;

            // Assert
            result.Should().BeFalse();
        }

        /// <summary>
        /// Tests that getting ExcludeBrowserCache returns true when the backing field is non-zero.
        /// Verifies the property correctly interprets various non-zero integer values.
        /// </summary>
        /// <param name="backingValue">The integer value to set in the backing field</param>
        [Theory]
        [InlineData(1)]
        [InlineData(-1)]
        [InlineData(2)]
        [InlineData(int.MaxValue)]
        [InlineData(int.MinValue)]
        [InlineData(100)]
        [InlineData(-100)]
        public void ExcludeBrowserCache_GetWithNonZeroBackingField_ReturnsTrue(int backingValue)
        {
            // Arrange
            var options = new NativeSecurityOptions
            {
                ExcludeBrowserCacheInt = backingValue
            };

            // Act
            var result = options.ExcludeBrowserCache;

            // Assert
            result.Should().BeTrue();
        }

        /// <summary>
        /// Tests that setting ExcludeBrowserCache to true and then getting it returns true.
        /// Validates the complete round-trip behavior of the property.
        /// </summary>
        [Fact]
        public void ExcludeBrowserCache_SetTrueAndGet_ReturnsTrue()
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.ExcludeBrowserCache = true;
            var result = options.ExcludeBrowserCache;

            // Assert
            result.Should().BeTrue();
        }

        /// <summary>
        /// Tests that setting ExcludeBrowserCache to false and then getting it returns false.
        /// Validates the complete round-trip behavior of the property.
        /// </summary>
        [Fact]
        public void ExcludeBrowserCache_SetFalseAndGet_ReturnsFalse()
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.ExcludeBrowserCache = false;
            var result = options.ExcludeBrowserCache;

            // Assert
            result.Should().BeFalse();
        }

        /// <summary>
        /// Tests that toggling ExcludeBrowserCache from true to false correctly updates the property.
        /// Ensures the property can be changed multiple times and maintains correct state.
        /// </summary>
        [Fact]
        public void ExcludeBrowserCache_ToggleFromTrueToFalse_ReturnsFalse()
        {
            // Arrange
            var options = new NativeSecurityOptions
            {
                ExcludeBrowserCache = true
            };

            // Act
            options.ExcludeBrowserCache = false;
            var result = options.ExcludeBrowserCache;

            // Assert
            result.Should().BeFalse();
            options.ExcludeBrowserCacheInt.Should().Be(0);
        }

        /// <summary>
        /// Tests that toggling ExcludeBrowserCache from false to true correctly updates the property.
        /// Ensures the property can be changed multiple times and maintains correct state.
        /// </summary>
        [Fact]
        public void ExcludeBrowserCache_ToggleFromFalseToTrue_ReturnsTrue()
        {
            // Arrange
            var options = new NativeSecurityOptions
            {
                ExcludeBrowserCache = false
            };

            // Act
            options.ExcludeBrowserCache = true;
            var result = options.ExcludeBrowserCache;

            // Assert
            result.Should().BeTrue();
            options.ExcludeBrowserCacheInt.Should().Be(1);
        }

        /// <summary>
        /// Tests that setting EnableSanitization to true sets the underlying EnableSanitizationInt field to 1
        /// and the getter returns true.
        /// </summary>
        [Fact]
        public void EnableSanitization_SetTrue_SetsUnderlyingIntToOneAndReturnsTrue()
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.EnableSanitization = true;

            // Assert
            options.EnableSanitization.Should().BeTrue();
            options.EnableSanitizationInt.Should().Be(1);
        }

        /// <summary>
        /// Tests that setting EnableSanitization to false sets the underlying EnableSanitizationInt field to 0
        /// and the getter returns false.
        /// </summary>
        [Fact]
        public void EnableSanitization_SetFalse_SetsUnderlyingIntToZeroAndReturnsFalse()
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act
            options.EnableSanitization = false;

            // Assert
            options.EnableSanitization.Should().BeFalse();
            options.EnableSanitizationInt.Should().Be(0);
        }

        /// <summary>
        /// Tests that when EnableSanitizationInt is 0, the EnableSanitization getter returns false.
        /// </summary>
        [Fact]
        public void EnableSanitization_GetWhenUnderlyingIntIsZero_ReturnsFalse()
        {
            // Arrange
            var options = new NativeSecurityOptions
            {
                EnableSanitizationInt = 0
            };

            // Act
            var result = options.EnableSanitization;

            // Assert
            result.Should().BeFalse();
        }

        /// <summary>
        /// Tests that when EnableSanitizationInt is set to various non-zero values (positive, negative, min, max),
        /// the EnableSanitization getter returns true.
        /// </summary>
        /// <param name="intValue">The non-zero integer value to test</param>
        [Theory]
        [InlineData(1)]
        [InlineData(2)]
        [InlineData(100)]
        [InlineData(-1)]
        [InlineData(-100)]
        [InlineData(int.MaxValue)]
        [InlineData(int.MinValue)]
        public void EnableSanitization_GetWhenUnderlyingIntIsNonZero_ReturnsTrue(int intValue)
        {
            // Arrange
            var options = new NativeSecurityOptions
            {
                EnableSanitizationInt = intValue
            };

            // Act
            var result = options.EnableSanitization;

            // Assert
            result.Should().BeTrue();
        }

        /// <summary>
        /// Tests that setting EnableSanitization to true then false correctly updates both the property
        /// and underlying field through multiple assignments.
        /// </summary>
        [Fact]
        public void EnableSanitization_SetMultipleTimes_CorrectlyUpdatesValue()
        {
            // Arrange
            var options = new NativeSecurityOptions();

            // Act & Assert - Set to true
            options.EnableSanitization = true;
            options.EnableSanitization.Should().BeTrue();
            options.EnableSanitizationInt.Should().Be(1);

            // Act & Assert - Set to false
            options.EnableSanitization = false;
            options.EnableSanitization.Should().BeFalse();
            options.EnableSanitizationInt.Should().Be(0);

            // Act & Assert - Set to true again
            options.EnableSanitization = true;
            options.EnableSanitization.Should().BeTrue();
            options.EnableSanitizationInt.Should().Be(1);
        }

        /// <summary>
        /// Tests that when EnableSanitizationInt is manually set to a non-standard value (not 0 or 1),
        /// setting EnableSanitization to true normalizes it to 1.
        /// </summary>
        [Fact]
        public void EnableSanitization_SetTrueAfterManualNonStandardValue_NormalizesToOne()
        {
            // Arrange
            var options = new NativeSecurityOptions
            {
                EnableSanitizationInt = 999
            };

            // Act
            options.EnableSanitization = true;

            // Assert
            options.EnableSanitization.Should().BeTrue();
            options.EnableSanitizationInt.Should().Be(1);
        }

        /// <summary>
        /// Tests that when EnableSanitizationInt is manually set to a negative value,
        /// setting EnableSanitization to false normalizes it to 0.
        /// </summary>
        [Fact]
        public void EnableSanitization_SetFalseAfterManualNegativeValue_NormalizesToZero()
        {
            // Arrange
            var options = new NativeSecurityOptions
            {
                EnableSanitizationInt = -42
            };

            // Act
            options.EnableSanitization = false;

            // Assert
            options.EnableSanitization.Should().BeFalse();
            options.EnableSanitizationInt.Should().Be(0);
        }
    }
}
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
using System.Collections.Frozen;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Globalization;
using System.Resources;
using System.Threading;
using System.Threading.Tasks;

using FluentAssertions;
using OpenWizz.UI;
using OpenWizz.UI.Resources;
using OpenWizz.UI.Resources.Advanced;
using OpenWizz.UI.Resources.Export;
using OpenWizz.UI.Resources.Import;
using OpenWizz.UI.Resources.Profiles;
using OpenWizz.UI.Resources.Queue;
using OpenWizz.UI.Resources.Settings;
using OpenWizz.UI.Resources.Shared;
using Xunit;

namespace OpenWizz.UI.Resources.UnitTests
{
    /// <summary>
    /// Unit tests for <see cref="LocalizationManager"/> class.
    /// </summary>
    public sealed class LocalizationManagerTests
    {
        /// <summary>
        /// Tests that getting CurrentCulture returns the current culture value.
        /// </summary>
        [Fact]
        public void CurrentCulture_Get_ReturnsCurrentCultureValue()
        {
            // Arrange
            var instance = LocalizationManager.Instance;
            var initialCulture = new CultureInfo("en-US");
            instance.CurrentCulture = initialCulture;

            // Act
            var result = instance.CurrentCulture;

            // Assert
            result.Should().BeSameAs(initialCulture);
        }

        /// <summary>
        /// Tests that setting CurrentCulture with a different culture updates the value and raises PropertyChanged event.
        /// </summary>
        [Fact]
        public void CurrentCulture_Set_WithDifferentCulture_UpdatesCultureAndRaisesPropertyChanged()
        {
            // Arrange
            var instance = LocalizationManager.Instance;
            instance.CurrentCulture = new CultureInfo("en-US");
            var newCulture = new CultureInfo("fr-FR");
            var propertyChangedRaised = false;
            string? propertyNameFromEvent = null;

            instance.PropertyChanged += (sender, args) =>
            {
                propertyChangedRaised = true;
                propertyNameFromEvent = args.PropertyName;
            };

            // Act
            instance.CurrentCulture = newCulture;

            // Assert
            instance.CurrentCulture.Should().BeSameAs(newCulture);
            propertyChangedRaised.Should().BeTrue();
            propertyNameFromEvent.Should().Be(string.Empty);
        }

        /// <summary>
        /// Tests that setting CurrentCulture with the same culture does not raise PropertyChanged event.
        /// </summary>
        [Fact]
        public void CurrentCulture_Set_WithSameCulture_DoesNotRaisePropertyChanged()
        {
            // Arrange
            var instance = LocalizationManager.Instance;
            var culture = new CultureInfo("de-DE");
            instance.CurrentCulture = culture;
            var propertyChangedRaised = false;

            instance.PropertyChanged += (sender, args) =>
            {
                propertyChangedRaised = true;
            };

            // Act
            instance.CurrentCulture = culture;

            // Assert
            propertyChangedRaised.Should().BeFalse();
        }

        /// <summary>
        /// Tests that setting CurrentCulture with an equivalent culture (different instance but same values) does not raise PropertyChanged event.
        /// </summary>
        [Fact]
        public void CurrentCulture_Set_WithEquivalentCulture_DoesNotRaisePropertyChanged()
        {
            // Arrange
            var instance = LocalizationManager.Instance;
            instance.CurrentCulture = new CultureInfo("es-ES");
            var equivalentCulture = new CultureInfo("es-ES");
            var propertyChangedRaised = false;

            instance.PropertyChanged += (sender, args) =>
            {
                propertyChangedRaised = true;
            };

            // Act
            instance.CurrentCulture = equivalentCulture;

            // Assert
            propertyChangedRaised.Should().BeFalse();
        }

        /// <summary>
        /// Tests that setting CurrentCulture updates the current thread's UI culture.
        /// </summary>
        [Fact]
        public void CurrentCulture_Set_WithDifferentCulture_UpdatesCurrentThreadUICulture()
        {
            // Arrange
            var instance = LocalizationManager.Instance;
            instance.CurrentCulture = new CultureInfo("en-US");
            var newCulture = new CultureInfo("ja-JP");

            // Act
            instance.CurrentCulture = newCulture;

            // Assert
            Thread.CurrentThread.CurrentUICulture.Should().Be(newCulture);
        }

        /// <summary>
        /// Tests that setting CurrentCulture updates the current thread's culture.
        /// </summary>
        [Fact]
        public void CurrentCulture_Set_WithDifferentCulture_UpdatesCurrentThreadCulture()
        {
            // Arrange
            var instance = LocalizationManager.Instance;
            instance.CurrentCulture = new CultureInfo("en-US");
            var newCulture = new CultureInfo("it-IT");

            // Act
            instance.CurrentCulture = newCulture;

            // Assert
            Thread.CurrentThread.CurrentCulture.Should().Be(newCulture);
        }

        /// <summary>
        /// Tests that setting CurrentCulture updates the default thread UI culture.
        /// </summary>
        [Fact]
        public void CurrentCulture_Set_WithDifferentCulture_UpdatesDefaultThreadCurrentUICulture()
        {
            // Arrange
            var instance = LocalizationManager.Instance;
            instance.CurrentCulture = new CultureInfo("en-US");
            var newCulture = new CultureInfo("zh-CN");

            // Act
            instance.CurrentCulture = newCulture;

            // Assert
            CultureInfo.DefaultThreadCurrentUICulture.Should().Be(newCulture);
        }

        /// <summary>
        /// Tests that setting CurrentCulture updates the default thread culture.
        /// </summary>
        [Fact]
        public void CurrentCulture_Set_WithDifferentCulture_UpdatesDefaultThreadCurrentCulture()
        {
            // Arrange
            var instance = LocalizationManager.Instance;
            instance.CurrentCulture = new CultureInfo("en-US");
            var newCulture = new CultureInfo("ko-KR");

            // Act
            instance.CurrentCulture = newCulture;

            // Assert
            CultureInfo.DefaultThreadCurrentCulture.Should().Be(newCulture);
        }

        /// <summary>
        /// Tests that setting CurrentCulture with InvariantCulture works correctly.
        /// </summary>
        [Fact]
        public void CurrentCulture_Set_WithInvariantCulture_UpdatesCultureAndRaisesPropertyChanged()
        {
            // Arrange
            var instance = LocalizationManager.Instance;
            instance.CurrentCulture = new CultureInfo("en-US");
            var invariantCulture = CultureInfo.InvariantCulture;
            var propertyChangedRaised = false;

            instance.PropertyChanged += (sender, args) =>
            {
                propertyChangedRaised = true;
            };

            // Act
            instance.CurrentCulture = invariantCulture;

            // Assert
            instance.CurrentCulture.Should().BeSameAs(invariantCulture);
            propertyChangedRaised.Should().BeTrue();
        }

        /// <summary>
        /// Tests that setting CurrentCulture with a neutral culture (e.g., "en") works correctly.
        /// </summary>
        [Fact]
        public void CurrentCulture_Set_WithNeutralCulture_UpdatesCultureAndRaisesPropertyChanged()
        {
            // Arrange
            var instance = LocalizationManager.Instance;
            instance.CurrentCulture = new CultureInfo("en-US");
            var neutralCulture = new CultureInfo("fr");
            var propertyChangedRaised = false;

            instance.PropertyChanged += (sender, args) =>
            {
                propertyChangedRaised = true;
            };

            // Act
            instance.CurrentCulture = neutralCulture;

            // Assert
            instance.CurrentCulture.Should().BeSameAs(neutralCulture);
            propertyChangedRaised.Should().BeTrue();
        }

        /// <summary>
        /// Tests that setting CurrentCulture multiple times with different cultures raises PropertyChanged each time.
        /// </summary>
        [Fact]
        public void CurrentCulture_Set_MultipleDifferentCultures_RaisesPropertyChangedEachTime()
        {
            // Arrange
            var instance = LocalizationManager.Instance;
            instance.CurrentCulture = new CultureInfo("en-US");
            var eventCount = 0;

            instance.PropertyChanged += (sender, args) =>
            {
                eventCount++;
            };

            // Act
            instance.CurrentCulture = new CultureInfo("fr-FR");
            instance.CurrentCulture = new CultureInfo("de-DE");
            instance.CurrentCulture = new CultureInfo("es-ES");

            // Assert
            eventCount.Should().Be(3);
        }

        /// <summary>
        /// Tests that SetCulture successfully sets the CurrentCulture property when provided with valid culture names.
        /// Input: Valid culture names (short and long forms).
        /// Expected: CurrentCulture is updated to the specified culture.
        /// </summary>
        [Theory]
        [InlineData("en")]
        [InlineData("fr")]
        [InlineData("de")]
        [InlineData("es")]
        [InlineData("en-US")]
        [InlineData("fr-FR")]
        [InlineData("de-DE")]
        [InlineData("es-ES")]
        public void SetCulture_ValidCultureName_SetsCurrentCulture(string cultureName)
        {
            // Arrange
            var sut = LocalizationManager.Instance;
            var expectedCulture = CultureInfo.GetCultureInfo(cultureName);

            // Act
            sut.SetCulture(cultureName);

            // Assert
            sut.CurrentCulture.Name.Should().Be(expectedCulture.Name);
        }

        /// <summary>
        /// Tests that SetCulture raises the PropertyChanged event when a valid culture is set.
        /// Input: Valid culture name.
        /// Expected: PropertyChanged event is raised with empty string as property name.
        /// </summary>
        [Fact]
        public void SetCulture_ValidCultureName_RaisesPropertyChangedEvent()
        {
            // Arrange
            var sut = LocalizationManager.Instance;
            var initialCulture = sut.CurrentCulture;
            var eventRaised = false;
            string? propertyName = null;

            PropertyChangedEventHandler handler = (sender, args) =>
            {
                eventRaised = true;
                propertyName = args.PropertyName;
            };

            sut.PropertyChanged += handler;

            try
            {
                // Act
                sut.SetCulture("fr");

                // Assert
                eventRaised.Should().BeTrue();
                propertyName.Should().Be(string.Empty);
            }
            finally
            {
                sut.PropertyChanged -= handler;
                sut.SetCulture(initialCulture.Name);
            }
        }

        /// <summary>
        /// Tests that SetCulture does not raise PropertyChanged event when the same culture is set again.
        /// Input: Setting the same culture twice.
        /// Expected: PropertyChanged event is not raised on the second call.
        /// </summary>
        [Fact]
        public void SetCulture_SameCultureTwice_DoesNotRaisePropertyChangedEventSecondTime()
        {
            // Arrange
            var sut = LocalizationManager.Instance;
            var initialCulture = sut.CurrentCulture;
            sut.SetCulture("en");

            var eventRaisedCount = 0;

            PropertyChangedEventHandler handler = (sender, args) =>
            {
                eventRaisedCount++;
            };

            sut.PropertyChanged += handler;

            try
            {
                // Act
                sut.SetCulture("en");

                // Assert
                eventRaisedCount.Should().Be(0);
            }
            finally
            {
                sut.PropertyChanged -= handler;
                sut.SetCulture(initialCulture.Name);
            }
        }

        /// <summary>
        /// Tests that SetCulture handles invalid culture names gracefully without throwing.
        /// Input: Invalid culture names.
        /// Expected: No exception is thrown, CurrentCulture remains unchanged.
        /// </summary>
        [Theory]
        [InlineData("invalid")]
        [InlineData("xyz")]
        [InlineData("123")]
        [InlineData("en-INVALID")]
        [InlineData("@#$%")]
        [InlineData("en-US!")]
        public void SetCulture_InvalidCultureName_DoesNotThrowAndCultureUnchanged(string invalidCultureName)
        {
            // Arrange
            var sut = LocalizationManager.Instance;
            var initialCulture = sut.CurrentCulture;

            // Act
            var act = () => sut.SetCulture(invalidCultureName);

            // Assert
            act.Should().NotThrow();
            sut.CurrentCulture.Name.Should().Be(initialCulture.Name);
        }

        /// <summary>
        /// Tests that SetCulture handles empty string gracefully without throwing.
        /// Input: Empty string.
        /// Expected: No exception is thrown, CurrentCulture remains unchanged.
        /// </summary>
        [Fact]
        public void SetCulture_EmptyString_DoesNotThrowAndCultureUnchanged()
        {
            // Arrange
            var sut = LocalizationManager.Instance;
            var initialCulture = sut.CurrentCulture;

            // Act
            var act = () => sut.SetCulture(string.Empty);

            // Assert
            act.Should().NotThrow();
            sut.CurrentCulture.Name.Should().Be(initialCulture.Name);
        }

        /// <summary>
        /// Tests that SetCulture handles whitespace string gracefully without throwing.
        /// Input: Whitespace-only string.
        /// Expected: No exception is thrown, CurrentCulture remains unchanged.
        /// </summary>
        [Theory]
        [InlineData(" ")]
        [InlineData("   ")]
        [InlineData("\t")]
        [InlineData("\n")]
        public void SetCulture_WhitespaceString_DoesNotThrowAndCultureUnchanged(string whitespace)
        {
            // Arrange
            var sut = LocalizationManager.Instance;
            var initialCulture = sut.CurrentCulture;

            // Act
            var act = () => sut.SetCulture(whitespace);

            // Assert
            act.Should().NotThrow();
            sut.CurrentCulture.Name.Should().Be(initialCulture.Name);
        }

        /// <summary>
        /// Tests that SetCulture throws ArgumentNullException when cultureName is null.
        /// Input: Null culture name.
        /// Expected: ArgumentNullException is thrown.
        /// </summary>
        [Fact]
        public void SetCulture_NullCultureName_ThrowsArgumentNullException()
        {
            // Arrange
            var sut = LocalizationManager.Instance;

            // Act
            var act = () => sut.SetCulture(null!);

            // Assert
            act.Should().Throw<ArgumentNullException>();
        }

        /// <summary>
        /// Tests that SetCulture handles very long invalid culture names gracefully without throwing.
        /// Input: Very long invalid culture name string.
        /// Expected: No exception is thrown, CurrentCulture remains unchanged.
        /// </summary>
        [Fact]
        public void SetCulture_VeryLongInvalidString_DoesNotThrowAndCultureUnchanged()
        {
            // Arrange
            var sut = LocalizationManager.Instance;
            var initialCulture = sut.CurrentCulture;
            var veryLongString = new string('a', 1000);

            // Act
            var act = () => sut.SetCulture(veryLongString);

            // Assert
            act.Should().NotThrow();
            sut.CurrentCulture.Name.Should().Be(initialCulture.Name);
        }

        /// <summary>
        /// Tests that SetCulture does not raise PropertyChanged event when an invalid culture name is provided.
        /// Input: Invalid culture name.
        /// Expected: PropertyChanged event is not raised.
        /// </summary>
        [Fact]
        public void SetCulture_InvalidCultureName_DoesNotRaisePropertyChangedEvent()
        {
            // Arrange
            var sut = LocalizationManager.Instance;
            var eventRaised = false;

            PropertyChangedEventHandler handler = (sender, args) =>
            {
                eventRaised = true;
            };

            sut.PropertyChanged += handler;

            try
            {
                // Act
                sut.SetCulture("invalid_culture_xyz");

                // Assert
                eventRaised.Should().BeFalse();
            }
            finally
            {
                sut.PropertyChanged -= handler;
            }
        }

        /// <summary>
        /// Tests that the Instance property returns a non-null value.
        /// </summary>
        [Fact]
        public void Instance_WhenAccessed_ReturnsNonNullValue()
        {
            // Act
            var instance = LocalizationManager.Instance;

            // Assert
            instance.Should().NotBeNull();
        }

        /// <summary>
        /// Tests that the Instance property returns the same instance on multiple calls,
        /// verifying the singleton pattern implementation.
        /// </summary>
        [Fact]
        public void Instance_WhenAccessedMultipleTimes_ReturnsSameInstance()
        {
            // Act
            var instance1 = LocalizationManager.Instance;
            var instance2 = LocalizationManager.Instance;
            var instance3 = LocalizationManager.Instance;

            // Assert
            instance1.Should().BeSameAs(instance2);
            instance2.Should().BeSameAs(instance3);
        }

        /// <summary>
        /// Tests that the Instance property returns an instance of the correct type.
        /// </summary>
        [Fact]
        public void Instance_WhenAccessed_ReturnsCorrectType()
        {
            // Act
            var instance = LocalizationManager.Instance;

            // Assert
            instance.Should().BeOfType<LocalizationManager>();
        }

        /// <summary>
        /// Tests that the Instance property returns a properly initialized instance
        /// with a valid CurrentCulture property.
        /// </summary>
        [Fact]
        public void Instance_WhenAccessed_HasValidCurrentCulture()
        {
            // Act
            var instance = LocalizationManager.Instance;

            // Assert
            instance.CurrentCulture.Should().NotBeNull();
        }

        /// <summary>
        /// Tests that the Instance property is thread-safe and returns the same instance
        /// when accessed concurrently from multiple threads.
        /// </summary>
        [Fact]
        public void Instance_WhenAccessedConcurrently_ReturnsSameInstanceAcrossThreads()
        {
            // Arrange
            const int threadCount = 10;
            var instances = new LocalizationManager[threadCount];
            var tasks = new Task[threadCount];

            // Act
            for (int i = 0; i < threadCount; i++)
            {
                int index = i;
                tasks[i] = Task.Run(() =>
                {
                    instances[index] = LocalizationManager.Instance;
                });
            }

            Task.WaitAll(tasks);

            // Assert
            var firstInstance = instances[0];
            firstInstance.Should().NotBeNull();

            for (int i = 1; i < threadCount; i++)
            {
                instances[i].Should().BeSameAs(firstInstance,
                    $"instance from thread {i} should be the same as the first instance");
            }
        }

        /// <summary>
        /// Tests that the Instance property returns an instance that implements INotifyPropertyChanged.
        /// </summary>
        [Fact]
        public void Instance_WhenAccessed_ImplementsINotifyPropertyChanged()
        {
            // Act
            var instance = LocalizationManager.Instance;

            // Assert
            instance.Should().BeAssignableTo<INotifyPropertyChanged>();
        }
    }
}
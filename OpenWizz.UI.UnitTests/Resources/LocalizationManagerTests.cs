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

using Microsoft.VisualStudio.TestTools.UnitTesting;
using OpenWizz.UI;
using OpenWizz.UI.Resources;
using OpenWizz.UI.Resources.Advanced;
using OpenWizz.UI.Resources.Export;
using OpenWizz.UI.Resources.Import;
using OpenWizz.UI.Resources.Profiles;
using OpenWizz.UI.Resources.Queue;
using OpenWizz.UI.Resources.Settings;
using OpenWizz.UI.Resources.Shared;

namespace OpenWizz.UI.Resources.UnitTests;


/// <summary>
/// Unit tests for the LocalizationManager class.
/// </summary>
[TestClass]
public sealed class LocalizationManagerTests
{
    /// <summary>
    /// Tests that the CurrentCulture getter returns the internally stored culture value.
    /// </summary>
    [TestMethod]
    public void CurrentCulture_Get_ReturnsStoredCultureValue()
    {
        // Arrange
        var manager = LocalizationManager.Instance;
        var expectedCulture = new CultureInfo("en-US");
        manager.CurrentCulture = expectedCulture;

        // Act
        var actualCulture = manager.CurrentCulture;

        // Assert
        Assert.AreEqual(expectedCulture, actualCulture);
    }

    /// <summary>
    /// Tests that setting CurrentCulture to the same value does not raise PropertyChanged event.
    /// Input: Same CultureInfo instance.
    /// Expected: PropertyChanged event is not raised.
    /// </summary>
    [TestMethod]
    public void CurrentCulture_SetSameCulture_DoesNotRaisePropertyChanged()
    {
        // Arrange
        var manager = LocalizationManager.Instance;
        var culture = new CultureInfo("fr-FR");
        manager.CurrentCulture = culture;
        bool eventRaised = false;
        manager.PropertyChanged += (sender, args) => eventRaised = true;

        // Act
        manager.CurrentCulture = culture;

        // Assert
        Assert.IsFalse(eventRaised);
    }

    /// <summary>
    /// Tests that setting CurrentCulture to an equivalent culture (same culture code) does not raise PropertyChanged event.
    /// Input: Different CultureInfo instance but with same culture code.
    /// Expected: PropertyChanged event is not raised because CultureInfo.Equals checks equivalence.
    /// </summary>
    [TestMethod]
    public void CurrentCulture_SetEquivalentCulture_DoesNotRaisePropertyChanged()
    {
        // Arrange
        var manager = LocalizationManager.Instance;
        manager.CurrentCulture = new CultureInfo("de-DE");
        bool eventRaised = false;
        manager.PropertyChanged += (sender, args) => eventRaised = true;

        // Act
        manager.CurrentCulture = new CultureInfo("de-DE");

        // Assert
        Assert.IsFalse(eventRaised);
    }

    /// <summary>
    /// Tests that setting CurrentCulture to a different culture raises PropertyChanged event with empty string.
    /// Input: Different CultureInfo.
    /// Expected: PropertyChanged event is raised with empty string as property name.
    /// </summary>
    [TestMethod]
    public void CurrentCulture_SetDifferentCulture_RaisesPropertyChangedWithEmptyString()
    {
        // Arrange
        var manager = LocalizationManager.Instance;
        manager.CurrentCulture = new CultureInfo("en-US");
        string? capturedPropertyName = null;
        manager.PropertyChanged += (sender, args) => capturedPropertyName = args.PropertyName;

        // Act
        manager.CurrentCulture = new CultureInfo("es-ES");

        // Assert
        Assert.IsNotNull(capturedPropertyName);
        Assert.AreEqual(string.Empty, capturedPropertyName);
    }

    /// <summary>
    /// Tests that setting CurrentCulture updates Thread.CurrentThread.CurrentUICulture.
    /// Input: New CultureInfo.
    /// Expected: Thread.CurrentThread.CurrentUICulture is updated to the new culture.
    /// </summary>
    [TestMethod]
    public void CurrentCulture_SetDifferentCulture_UpdatesThreadCurrentUICulture()
    {
        // Arrange
        var manager = LocalizationManager.Instance;
        var newCulture = new CultureInfo("it-IT");

        // Act
        manager.CurrentCulture = newCulture;

        // Assert
        Assert.AreEqual(newCulture, Thread.CurrentThread.CurrentUICulture);
    }

    /// <summary>
    /// Tests that setting CurrentCulture updates Thread.CurrentThread.CurrentCulture.
    /// Input: New CultureInfo.
    /// Expected: Thread.CurrentThread.CurrentCulture is updated to the new culture.
    /// </summary>
    [TestMethod]
    public void CurrentCulture_SetDifferentCulture_UpdatesThreadCurrentCulture()
    {
        // Arrange
        var manager = LocalizationManager.Instance;
        var newCulture = new CultureInfo("pt-BR");

        // Act
        manager.CurrentCulture = newCulture;

        // Assert
        Assert.AreEqual(newCulture, Thread.CurrentThread.CurrentCulture);
    }

    /// <summary>
    /// Tests that setting CurrentCulture updates CultureInfo.DefaultThreadCurrentUICulture.
    /// Input: New CultureInfo.
    /// Expected: CultureInfo.DefaultThreadCurrentUICulture is updated to the new culture.
    /// </summary>
    [TestMethod]
    public void CurrentCulture_SetDifferentCulture_UpdatesDefaultThreadCurrentUICulture()
    {
        // Arrange
        var manager = LocalizationManager.Instance;
        var newCulture = new CultureInfo("ja-JP");

        // Act
        manager.CurrentCulture = newCulture;

        // Assert
        Assert.AreEqual(newCulture, CultureInfo.DefaultThreadCurrentUICulture);
    }

    /// <summary>
    /// Tests that setting CurrentCulture updates CultureInfo.DefaultThreadCurrentCulture.
    /// Input: New CultureInfo.
    /// Expected: CultureInfo.DefaultThreadCurrentCulture is updated to the new culture.
    /// </summary>
    [TestMethod]
    public void CurrentCulture_SetDifferentCulture_UpdatesDefaultThreadCurrentCulture()
    {
        // Arrange
        var manager = LocalizationManager.Instance;
        var newCulture = new CultureInfo("zh-CN");

        // Act
        manager.CurrentCulture = newCulture;

        // Assert
        Assert.AreEqual(newCulture, CultureInfo.DefaultThreadCurrentCulture);
    }

    /// <summary>
    /// Tests that PropertyChanged event sender is the LocalizationManager instance.
    /// Input: Different CultureInfo.
    /// Expected: PropertyChanged event sender is the manager instance.
    /// </summary>
    [TestMethod]
    public void CurrentCulture_SetDifferentCulture_PropertyChangedSenderIsManagerInstance()
    {
        // Arrange
        var manager = LocalizationManager.Instance;
        manager.CurrentCulture = new CultureInfo("en-GB");
        object? capturedSender = null;
        manager.PropertyChanged += (sender, args) => capturedSender = sender;

        // Act
        manager.CurrentCulture = new CultureInfo("fr-CA");

        // Assert
        Assert.IsNotNull(capturedSender);
        Assert.AreSame(manager, capturedSender);
    }

    /// <summary>
    /// Tests that multiple consecutive culture changes each raise PropertyChanged event.
    /// Input: Multiple different CultureInfo instances in sequence.
    /// Expected: PropertyChanged event is raised for each change.
    /// </summary>
    [TestMethod]
    public void CurrentCulture_SetMultipleDifferentCultures_RaisesPropertyChangedForEachChange()
    {
        // Arrange
        var manager = LocalizationManager.Instance;
        manager.CurrentCulture = new CultureInfo("en-US");
        int eventCount = 0;
        manager.PropertyChanged += (sender, args) => eventCount++;

        // Act
        manager.CurrentCulture = new CultureInfo("fr-FR");
        manager.CurrentCulture = new CultureInfo("de-DE");
        manager.CurrentCulture = new CultureInfo("es-ES");

        // Assert
        Assert.AreEqual(3, eventCount);
    }

    /// <summary>
    /// Tests that setting CurrentCulture with invariant culture updates all thread cultures correctly.
    /// Input: CultureInfo.InvariantCulture.
    /// Expected: All thread cultures are updated to invariant culture.
    /// </summary>
    [TestMethod]
    public void CurrentCulture_SetInvariantCulture_UpdatesAllThreadCultures()
    {
        // Arrange
        var manager = LocalizationManager.Instance;
        manager.CurrentCulture = new CultureInfo("en-US");

        // Act
        manager.CurrentCulture = CultureInfo.InvariantCulture;

        // Assert
        Assert.AreEqual(CultureInfo.InvariantCulture, manager.CurrentCulture);
        Assert.AreEqual(CultureInfo.InvariantCulture, Thread.CurrentThread.CurrentUICulture);
        Assert.AreEqual(CultureInfo.InvariantCulture, Thread.CurrentThread.CurrentCulture);
        Assert.AreEqual(CultureInfo.InvariantCulture, CultureInfo.DefaultThreadCurrentUICulture);
        Assert.AreEqual(CultureInfo.InvariantCulture, CultureInfo.DefaultThreadCurrentCulture);
    }

    /// <summary>
    /// Tests CurrentCulture with various culture codes to ensure broad compatibility.
    /// Input: Various culture codes (parameterized).
    /// Expected: Culture is set correctly and PropertyChanged is raised.
    /// </summary>
    [TestMethod]
    [DataRow("en-US")]
    [DataRow("fr-FR")]
    [DataRow("de-DE")]
    [DataRow("es-ES")]
    [DataRow("it-IT")]
    [DataRow("ja-JP")]
    [DataRow("zh-CN")]
    [DataRow("ru-RU")]
    [DataRow("ar-SA")]
    [DataRow("ko-KR")]
    public void CurrentCulture_SetVariousCultures_UpdatesCorrectly(string cultureName)
    {
        // Arrange
        var manager = LocalizationManager.Instance;
        manager.CurrentCulture = CultureInfo.InvariantCulture;
        var expectedCulture = new CultureInfo(cultureName);
        bool eventRaised = false;
        manager.PropertyChanged += (sender, args) => eventRaised = true;

        // Act
        manager.CurrentCulture = expectedCulture;

        // Assert
        Assert.AreEqual(expectedCulture, manager.CurrentCulture);
        Assert.IsTrue(eventRaised);
    }

    /// <summary>
    /// Tests that setting CurrentCulture updates the stored value that is returned by the getter.
    /// Input: New CultureInfo.
    /// Expected: Subsequent get returns the newly set culture.
    /// </summary>
    [TestMethod]
    public void CurrentCulture_SetThenGet_ReturnsNewValue()
    {
        // Arrange
        var manager = LocalizationManager.Instance;
        var initialCulture = new CultureInfo("en-US");
        var newCulture = new CultureInfo("nl-NL");
        manager.CurrentCulture = initialCulture;

        // Act
        manager.CurrentCulture = newCulture;
        var result = manager.CurrentCulture;

        // Assert
        Assert.AreEqual(newCulture, result);
    }

    /// <summary>
    /// Tests that setting the same culture twice in a row only raises PropertyChanged once.
    /// Input: Same culture set twice after a different initial culture.
    /// Expected: PropertyChanged is raised only for the first change.
    /// </summary>
    [TestMethod]
    public void CurrentCulture_SetSameCultureTwice_RaisesPropertyChangedOnlyOnce()
    {
        // Arrange
        var manager = LocalizationManager.Instance;
        manager.CurrentCulture = new CultureInfo("en-US");
        var newCulture = new CultureInfo("sv-SE");
        int eventCount = 0;
        manager.PropertyChanged += (sender, args) => eventCount++;

        // Act
        manager.CurrentCulture = newCulture;
        manager.CurrentCulture = newCulture;

        // Assert
        Assert.AreEqual(1, eventCount);
    }

    /// <summary>
    /// Tests that SetCulture with a valid culture name successfully sets the culture and raises the PropertyChanged event.
    /// Input: Valid culture names ("en", "fr", "de", "es", "en-US", "fr-FR", "zh-CN").
    /// Expected: CurrentCulture is updated and PropertyChanged event is raised.
    /// </summary>
    [TestMethod]
    [DataRow("en")]
    [DataRow("fr")]
    [DataRow("de")]
    [DataRow("es")]
    [DataRow("en-US")]
    [DataRow("fr-FR")]
    [DataRow("zh-CN")]
    [DataRow("ja-JP")]
    public void SetCulture_ValidCultureName_SetsCultureAndRaisesPropertyChanged(string cultureName)
    {
        // Arrange
        LocalizationManager manager = LocalizationManager.Instance;
        CultureInfo originalCulture = manager.CurrentCulture;
        bool propertyChangedRaised = false;
        PropertyChangedEventHandler handler = (sender, args) => propertyChangedRaised = true;

        manager.PropertyChanged += handler;

        try
        {
            // Act
            manager.SetCulture(cultureName);

            // Assert
            Assert.AreEqual(cultureName, manager.CurrentCulture.Name);
            Assert.IsTrue(propertyChangedRaised, "PropertyChanged event should be raised");
        }
        finally
        {
            manager.PropertyChanged -= handler;
            manager.SetCulture(originalCulture.Name);
        }
    }

    /// <summary>
    /// Tests that SetCulture with the same culture name twice does not raise PropertyChanged event the second time.
    /// Input: Setting the same culture twice consecutively.
    /// Expected: PropertyChanged event is raised only for the first call, not the second.
    /// </summary>
    [TestMethod]
    public void SetCulture_SameCultureTwice_DoesNotRaisePropertyChangedSecondTime()
    {
        // Arrange
        LocalizationManager manager = LocalizationManager.Instance;
        CultureInfo originalCulture = manager.CurrentCulture;
        int propertyChangedCount = 0;
        PropertyChangedEventHandler handler = (sender, args) => propertyChangedCount++;

        manager.PropertyChanged += handler;

        try
        {
            // Act
            manager.SetCulture("en");
            int countAfterFirst = propertyChangedCount;
            manager.SetCulture("en");
            int countAfterSecond = propertyChangedCount;

            // Assert
            Assert.AreEqual(1, countAfterFirst, "PropertyChanged should be raised for the first call");
            Assert.AreEqual(1, countAfterSecond, "PropertyChanged should not be raised for the second call with same culture");
        }
        finally
        {
            manager.PropertyChanged -= handler;
            manager.SetCulture(originalCulture.Name);
        }
    }

    /// <summary>
    /// Tests that SetCulture with invalid culture names does not throw an exception and does not change the current culture.
    /// Input: Invalid culture names ("invalid", "xxx", "not-a-culture", "12345", "a".Repeat(1000)).
    /// Expected: No exception is thrown, and CurrentCulture remains unchanged.
    /// </summary>
    [TestMethod]
    [DataRow("invalid")]
    [DataRow("xxx")]
    [DataRow("not-a-culture")]
    [DataRow("12345")]
    [DataRow("abcdefghijklmnopqrstuvwxyz")]
    [DataRow("")]
    [DataRow("!@#$%")]
    public void SetCulture_InvalidCultureName_DoesNotThrowAndDoesNotChangeCulture(string invalidCultureName)
    {
        // Arrange
        LocalizationManager manager = LocalizationManager.Instance;
        CultureInfo originalCulture = manager.CurrentCulture;
        bool propertyChangedRaised = false;
        PropertyChangedEventHandler handler = (sender, args) => propertyChangedRaised = true;

        manager.PropertyChanged += handler;

        try
        {
            // Act
            manager.SetCulture(invalidCultureName);

            // Assert
            // For empty string, CultureInfo.GetCultureInfo returns InvariantCulture, so culture will change
            if (string.IsNullOrEmpty(invalidCultureName))
            {
                Assert.AreEqual(CultureInfo.InvariantCulture.Name, manager.CurrentCulture.Name, "Empty string should set InvariantCulture");
            }
            else
            {
                Assert.AreEqual(originalCulture.Name, manager.CurrentCulture.Name, "Culture should remain unchanged for invalid culture name");
                Assert.IsFalse(propertyChangedRaised, "PropertyChanged should not be raised for invalid culture name");
            }
        }
        finally
        {
            manager.PropertyChanged -= handler;
            manager.SetCulture(originalCulture.Name);
        }
    }

    /// <summary>
    /// Tests that SetCulture with an empty string sets the culture to InvariantCulture.
    /// Input: Empty string "".
    /// Expected: CurrentCulture is set to InvariantCulture and PropertyChanged event is raised.
    /// </summary>
    [TestMethod]
    public void SetCulture_EmptyString_SetsToInvariantCulture()
    {
        // Arrange
        LocalizationManager manager = LocalizationManager.Instance;
        CultureInfo originalCulture = manager.CurrentCulture;
        bool propertyChangedRaised = false;
        PropertyChangedEventHandler handler = (sender, args) => propertyChangedRaised = true;

        manager.PropertyChanged += handler;

        try
        {
            // Act
            manager.SetCulture(string.Empty);

            // Assert
            Assert.AreEqual(CultureInfo.InvariantCulture.Name, manager.CurrentCulture.Name);
            Assert.IsTrue(propertyChangedRaised, "PropertyChanged event should be raised");
        }
        finally
        {
            manager.PropertyChanged -= handler;
            manager.SetCulture(originalCulture.Name);
        }
    }

    /// <summary>
    /// Tests that SetCulture with whitespace-only strings does not throw and does not change the culture.
    /// Input: Whitespace strings (" ", "  ", "\t", "\n", "\r\n").
    /// Expected: No exception is thrown, and CurrentCulture remains unchanged.
    /// </summary>
    [TestMethod]
    [DataRow(" ")]
    [DataRow("  ")]
    [DataRow("\t")]
    [DataRow("\n")]
    [DataRow("\r\n")]
    public void SetCulture_WhitespaceString_DoesNotThrowAndDoesNotChangeCulture(string whitespaceCultureName)
    {
        // Arrange
        LocalizationManager manager = LocalizationManager.Instance;
        CultureInfo originalCulture = manager.CurrentCulture;
        bool propertyChangedRaised = false;
        PropertyChangedEventHandler handler = (sender, args) => propertyChangedRaised = true;

        manager.PropertyChanged += handler;

        try
        {
            // Act
            manager.SetCulture(whitespaceCultureName);

            // Assert
            Assert.AreEqual(originalCulture.Name, manager.CurrentCulture.Name, "Culture should remain unchanged for whitespace culture name");
            Assert.IsFalse(propertyChangedRaised, "PropertyChanged should not be raised for whitespace culture name");
        }
        finally
        {
            manager.PropertyChanged -= handler;
            manager.SetCulture(originalCulture.Name);
        }
    }

    /// <summary>
    /// Tests that SetCulture with a very long invalid string does not throw and does not change the culture.
    /// Input: A very long string of 1000 characters.
    /// Expected: No exception is thrown, and CurrentCulture remains unchanged.
    /// </summary>
    [TestMethod]
    public void SetCulture_VeryLongInvalidString_DoesNotThrowAndDoesNotChangeCulture()
    {
        // Arrange
        LocalizationManager manager = LocalizationManager.Instance;
        CultureInfo originalCulture = manager.CurrentCulture;
        string veryLongString = new string('a', 1000);
        bool propertyChangedRaised = false;
        PropertyChangedEventHandler handler = (sender, args) => propertyChangedRaised = true;

        manager.PropertyChanged += handler;

        try
        {
            // Act
            manager.SetCulture(veryLongString);

            // Assert
            Assert.AreEqual(originalCulture.Name, manager.CurrentCulture.Name, "Culture should remain unchanged for very long invalid string");
            Assert.IsFalse(propertyChangedRaised, "PropertyChanged should not be raised for very long invalid string");
        }
        finally
        {
            manager.PropertyChanged -= handler;
            manager.SetCulture(originalCulture.Name);
        }
    }

    /// <summary>
    /// Tests that SetCulture with special characters does not throw and does not change the culture.
    /// Input: Strings with special characters.
    /// Expected: No exception is thrown, and CurrentCulture remains unchanged.
    /// </summary>
    [TestMethod]
    [DataRow("en@US")]
    [DataRow("fr#FR")]
    [DataRow("de$DE")]
    [DataRow("es%ES")]
    [DataRow("..")]
    [DataRow("---")]
    public void SetCulture_SpecialCharacters_DoesNotThrowAndDoesNotChangeCulture(string specialCharCultureName)
    {
        // Arrange
        LocalizationManager manager = LocalizationManager.Instance;
        CultureInfo originalCulture = manager.CurrentCulture;
        bool propertyChangedRaised = false;
        PropertyChangedEventHandler handler = (sender, args) => propertyChangedRaised = true;

        manager.PropertyChanged += handler;

        try
        {
            // Act
            manager.SetCulture(specialCharCultureName);

            // Assert
            Assert.AreEqual(originalCulture.Name, manager.CurrentCulture.Name, "Culture should remain unchanged for culture name with special characters");
            Assert.IsFalse(propertyChangedRaised, "PropertyChanged should not be raised for culture name with special characters");
        }
        finally
        {
            manager.PropertyChanged -= handler;
            manager.SetCulture(originalCulture.Name);
        }
    }

    /// <summary>
    /// Tests that the Instance property returns a non-null instance of LocalizationManager on first access.
    /// Input: None (static property access).
    /// Expected: A non-null LocalizationManager instance is returned.
    /// </summary>
    [TestMethod]
    public void Instance_FirstAccess_ReturnsNonNullInstance()
    {
        // Act
        LocalizationManager instance = LocalizationManager.Instance;

        // Assert
        Assert.IsNotNull(instance);
    }

    /// <summary>
    /// Tests that multiple accesses to the Instance property return the same instance, validating singleton pattern.
    /// Input: Multiple calls to LocalizationManager.Instance.
    /// Expected: All calls return the exact same instance (reference equality).
    /// </summary>
    [TestMethod]
    public void Instance_MultipleAccesses_ReturnsSameInstance()
    {
        // Act
        LocalizationManager instance1 = LocalizationManager.Instance;
        LocalizationManager instance2 = LocalizationManager.Instance;
        LocalizationManager instance3 = LocalizationManager.Instance;

        // Assert
        Assert.AreSame(instance1, instance2);
        Assert.AreSame(instance1, instance3);
        Assert.AreSame(instance2, instance3);
    }

    /// <summary>
    /// Tests that the Instance property returns an instance of the correct type.
    /// Input: Access to LocalizationManager.Instance.
    /// Expected: The returned instance is of type LocalizationManager.
    /// </summary>
    [TestMethod]
    public void Instance_Access_ReturnsCorrectType()
    {
        // Act
        LocalizationManager instance = LocalizationManager.Instance;

        // Assert
        Assert.IsInstanceOfType(instance, typeof(LocalizationManager));
    }

    /// <summary>
    /// Tests that concurrent accesses to the Instance property from multiple threads return the same instance.
    /// Validates thread safety of the Lazy singleton pattern implementation.
    /// Input: Simultaneous access from 20 concurrent threads.
    /// Expected: All threads receive the exact same instance (reference equality).
    /// </summary>
    [TestMethod]
    public void Instance_ConcurrentAccesses_ReturnsSameInstance()
    {
        // Arrange
        const int threadCount = 20;
        LocalizationManager?[] instances = new LocalizationManager?[threadCount];
        Task[] tasks = new Task[threadCount];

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
        LocalizationManager? firstInstance = instances[0];
        Assert.IsNotNull(firstInstance);

        for (int i = 1; i < threadCount; i++)
        {
            Assert.IsNotNull(instances[i]);
            Assert.AreSame(firstInstance, instances[i], $"Instance at index {i} is not the same as the first instance");
        }
    }

    /// <summary>
    /// Tests that the Instance property consistently returns the same instance across sequential and concurrent access patterns.
    /// Input: Mixed pattern of sequential and concurrent accesses.
    /// Expected: All accesses return the same singleton instance.
    /// </summary>
    [TestMethod]
    public void Instance_MixedAccessPattern_ReturnsSameInstance()
    {
        // Arrange
        LocalizationManager sequentialInstance = LocalizationManager.Instance;
        const int concurrentAccessCount = 10;
        LocalizationManager?[] concurrentInstances = new LocalizationManager?[concurrentAccessCount];
        Task[] tasks = new Task[concurrentAccessCount];

        // Act
        for (int i = 0; i < concurrentAccessCount; i++)
        {
            int index = i;
            tasks[i] = Task.Run(() =>
            {
                concurrentInstances[index] = LocalizationManager.Instance;
            });
        }
        Task.WaitAll(tasks);
        LocalizationManager finalSequentialInstance = LocalizationManager.Instance;

        // Assert
        Assert.AreSame(sequentialInstance, finalSequentialInstance);
        for (int i = 0; i < concurrentAccessCount; i++)
        {
            Assert.IsNotNull(concurrentInstances[i]);
            Assert.AreSame(sequentialInstance, concurrentInstances[i]);
        }
    }
}
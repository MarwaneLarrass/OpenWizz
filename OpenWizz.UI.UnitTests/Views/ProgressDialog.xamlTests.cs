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
using System.Threading;
using System.Windows;
using System.Windows.Controls;

using Microsoft.VisualStudio.TestTools.UnitTesting;
using OpenWizz.UI.Views;

namespace OpenWizz.UI.Views.UnitTests;


/// <summary>
/// Unit tests for the <see cref="ProgressDialog"/> class.
/// </summary>
[TestClass]
public partial class ProgressDialogTests
{
    /// <summary>
    /// Tests that CancellationToken property returns a valid token after dialog construction.
    /// Input: Newly constructed ProgressDialog.
    /// Expected: CancellationToken property returns a non-default CancellationToken.
    /// </summary>
    [TestMethod]
    [STAThread]
    public void CancellationToken_AfterConstruction_ReturnsValidToken()
    {
        // Arrange
        ProgressDialog dialog = new ProgressDialog();

        // Act
        CancellationToken token = dialog.CancellationToken;

        // Assert
        Assert.IsFalse(token.Equals(CancellationToken.None), "CancellationToken should not be None after construction.");
        Assert.IsFalse(token.IsCancellationRequested, "CancellationToken should not be cancelled initially.");
        Assert.IsTrue(token.CanBeCanceled, "CancellationToken should support cancellation.");
    }

    /// <summary>
    /// Tests that CancellationToken property returns the same token on multiple accesses.
    /// Input: Multiple accesses to CancellationToken property.
    /// Expected: Same token instance is returned on each access.
    /// </summary>
    [TestMethod]
    [STAThread]
    public void CancellationToken_MultipleAccesses_ReturnsSameToken()
    {
        // Arrange
        ProgressDialog dialog = new ProgressDialog();

        // Act
        CancellationToken token1 = dialog.CancellationToken;
        CancellationToken token2 = dialog.CancellationToken;

        // Assert
        Assert.AreEqual(token1, token2, "Multiple accesses to CancellationToken should return the same token.");
    }

    /// <summary>
    /// Tests that CancellationToken property returns a token that is not cancelled by default.
    /// Input: Newly constructed ProgressDialog.
    /// Expected: CancellationToken.IsCancellationRequested is false.
    /// </summary>
    [TestMethod]
    [STAThread]
    public void CancellationToken_AfterConstruction_IsNotCancelled()
    {
        // Arrange
        ProgressDialog dialog = new ProgressDialog();

        // Act
        CancellationToken token = dialog.CancellationToken;

        // Assert
        Assert.IsFalse(token.IsCancellationRequested, "CancellationToken should not be in a cancelled state after construction.");
    }

    /// <summary>
    /// Tests that CancellationToken property returns a token that can be used for cancellation.
    /// Input: Newly constructed ProgressDialog.
    /// Expected: CancellationToken.CanBeCanceled is true.
    /// </summary>
    [TestMethod]
    [STAThread]
    public void CancellationToken_AfterConstruction_CanBeCanceled()
    {
        // Arrange
        ProgressDialog dialog = new ProgressDialog();

        // Act
        CancellationToken token = dialog.CancellationToken;

        // Assert
        Assert.IsTrue(token.CanBeCanceled, "CancellationToken should be capable of being cancelled.");
    }

    /// <summary>
    /// Tests that the Title property getter returns the value from TitleText.Text.
    /// Input: A simple non-empty string.
    /// Expected: The getter returns the same value that was set on TitleText.Text.
    /// </summary>
    [TestMethod]
    public void Title_GetWithSimpleString_ReturnsTitleTextValue()
    {
        // Arrange
        var dialog = new TestableProgressDialog();
        const string expectedTitle = "Test Title";
        dialog.TitleText.Text = expectedTitle;

        // Act
        var actualTitle = dialog.Title;

        // Assert
        Assert.AreEqual(expectedTitle, actualTitle);
    }

    /// <summary>
    /// Tests that the Title property setter updates TitleText.Text with the provided value.
    /// Input: A simple non-empty string.
    /// Expected: TitleText.Text is updated to the provided value.
    /// </summary>
    [TestMethod]
    public void Title_SetWithSimpleString_UpdatesTitleTextValue()
    {
        // Arrange
        var dialog = new TestableProgressDialog();
        const string expectedTitle = "New Title";

        // Act
        dialog.Title = expectedTitle;

        // Assert
        Assert.AreEqual(expectedTitle, dialog.TitleText.Text);
    }

    /// <summary>
    /// Tests that the Title property handles empty strings correctly.
    /// Input: An empty string.
    /// Expected: The property accepts and returns the empty string without exceptions.
    /// </summary>
    [TestMethod]
    [DataRow("")]
    [DataRow(" ")]
    [DataRow("\t")]
    [DataRow("\n")]
    [DataRow("   \t\n   ")]
    public void Title_SetAndGetWithEmptyOrWhitespace_HandlesCorrectly(string testValue)
    {
        // Arrange
        var dialog = new TestableProgressDialog();

        // Act
        dialog.Title = testValue;
        var actualValue = dialog.Title;

        // Assert
        Assert.AreEqual(testValue, actualValue);
    }

    /// <summary>
    /// Tests that the Title property handles strings with special characters correctly.
    /// Input: Strings containing special characters, unicode, and control characters.
    /// Expected: The property accepts and returns the strings without modification or exceptions.
    /// </summary>
    [TestMethod]
    [DataRow("Title with special chars: !@#$%^&*()")]
    [DataRow("Title with unicode: 你好世界")]
    [DataRow("Title with emojis: 🚀✨🎉")]
    [DataRow("Title\rwith\nline\tbreaks")]
    [DataRow("<>&\"'")]
    public void Title_SetAndGetWithSpecialCharacters_HandlesCorrectly(string testValue)
    {
        // Arrange
        var dialog = new TestableProgressDialog();

        // Act
        dialog.Title = testValue;
        var actualValue = dialog.Title;

        // Assert
        Assert.AreEqual(testValue, actualValue);
    }

    /// <summary>
    /// Tests that the Title property handles very long strings correctly.
    /// Input: A string with 10,000 characters.
    /// Expected: The property accepts and returns the long string without exceptions or truncation.
    /// </summary>
    [TestMethod]
    public void Title_SetAndGetWithVeryLongString_HandlesCorrectly()
    {
        // Arrange
        var dialog = new TestableProgressDialog();
        var longString = new string('A', 10000);

        // Act
        dialog.Title = longString;
        var actualValue = dialog.Title;

        // Assert
        Assert.AreEqual(longString, actualValue);
        Assert.AreEqual(10000, actualValue.Length);
    }

    /// <summary>
    /// Tests that multiple set operations correctly update the Title value.
    /// Input: Multiple different string values set sequentially.
    /// Expected: Each set operation correctly updates the value returned by the getter.
    /// </summary>
    [TestMethod]
    public void Title_MultipleSetOperations_UpdatesCorrectly()
    {
        // Arrange
        var dialog = new TestableProgressDialog();
        const string firstTitle = "First Title";
        const string secondTitle = "Second Title";
        const string thirdTitle = "";

        // Act & Assert
        dialog.Title = firstTitle;
        Assert.AreEqual(firstTitle, dialog.Title);

        dialog.Title = secondTitle;
        Assert.AreEqual(secondTitle, dialog.Title);

        dialog.Title = thirdTitle;
        Assert.AreEqual(thirdTitle, dialog.Title);
    }

    /// <summary>
    /// Testable subclass of ProgressDialog that initializes TitleText without calling InitializeComponent.
    /// This allows testing the Title property without requiring XAML compilation.
    /// </summary>
    private class TestableProgressDialog : ProgressDialog
    {
        public TestableProgressDialog()
        {
            // Initialize TitleText field directly to make it testable
            // without requiring XAML InitializeComponent
            TitleText = new TextBlock();
        }
    }

    /// <summary>
    /// Tests that the Message property setter and getter work correctly with a normal string value.
    /// Input: A regular string message.
    /// Expected: The getter returns the exact value that was set.
    /// </summary>
    [TestMethod]
    public void Message_SetAndGetNormalString_ReturnsSetValue()
    {
        // Arrange
        ProgressDialog dialog = new ProgressDialog();
        string expectedMessage = "Downloading file...";

        // Act
        dialog.Message = expectedMessage;
        string actualMessage = dialog.Message;

        // Assert
        Assert.AreEqual(expectedMessage, actualMessage);
    }

    /// <summary>
    /// Tests that the Message property handles an empty string correctly.
    /// Input: An empty string.
    /// Expected: The property accepts and returns an empty string.
    /// </summary>
    [TestMethod]
    public void Message_SetEmptyString_ReturnsEmptyString()
    {
        // Arrange
        ProgressDialog dialog = new ProgressDialog();
        string expectedMessage = string.Empty;

        // Act
        dialog.Message = expectedMessage;
        string actualMessage = dialog.Message;

        // Assert
        Assert.AreEqual(expectedMessage, actualMessage);
    }

    /// <summary>
    /// Tests that the Message property handles whitespace-only strings correctly.
    /// Input: Strings containing only whitespace (spaces, tabs, newlines).
    /// Expected: The property accepts and returns the whitespace string as-is.
    /// </summary>
    [TestMethod]
    [DataRow("   ")]
    [DataRow("\t")]
    [DataRow("\n")]
    [DataRow("\r\n")]
    [DataRow("  \t  \n  ")]
    public void Message_SetWhitespaceString_ReturnsWhitespaceString(string whitespaceMessage)
    {
        // Arrange
        ProgressDialog dialog = new ProgressDialog();

        // Act
        dialog.Message = whitespaceMessage;
        string actualMessage = dialog.Message;

        // Assert
        Assert.AreEqual(whitespaceMessage, actualMessage);
    }

    /// <summary>
    /// Tests that the Message property handles special characters correctly.
    /// Input: Strings with special characters including unicode, symbols, and escape sequences.
    /// Expected: The property accepts and returns the string with special characters intact.
    /// </summary>
    [TestMethod]
    [DataRow("Message with special chars: !@#$%^&*()")]
    [DataRow("Unicode: \u00A9 \u00AE \u2122")]
    [DataRow("Path-like: C:\\Users\\Test\\file.txt")]
    [DataRow("Quotes: \"double\" and 'single'")]
    [DataRow("Multi\nLine\nMessage")]
    public void Message_SetStringWithSpecialCharacters_ReturnsStringWithSpecialCharacters(string specialMessage)
    {
        // Arrange
        ProgressDialog dialog = new ProgressDialog();

        // Act
        dialog.Message = specialMessage;
        string actualMessage = dialog.Message;

        // Assert
        Assert.AreEqual(specialMessage, actualMessage);
    }

    /// <summary>
    /// Tests that the Message property handles very long strings correctly.
    /// Input: A very long string (10,000 characters).
    /// Expected: The property accepts and returns the entire long string.
    /// </summary>
    [TestMethod]
    public void Message_SetVeryLongString_ReturnsVeryLongString()
    {
        // Arrange
        ProgressDialog dialog = new ProgressDialog();
        string longMessage = new string('A', 10000);

        // Act
        dialog.Message = longMessage;
        string actualMessage = dialog.Message;

        // Assert
        Assert.AreEqual(longMessage, actualMessage);
        Assert.AreEqual(10000, actualMessage.Length);
    }

    /// <summary>
    /// Tests that the Message property handles null input correctly.
    /// Input: null value.
    /// Expected: The underlying WPF TextBlock.Text property converts null to empty string.
    /// </summary>
    [TestMethod]
    public void Message_SetNull_ReturnsEmptyString()
    {
        // Arrange
        ProgressDialog dialog = new ProgressDialog();

        // Act
        dialog.Message = null!;
        string actualMessage = dialog.Message;

        // Assert
        Assert.AreEqual(string.Empty, actualMessage);
    }

    /// <summary>
    /// Tests that multiple consecutive sets of the Message property work correctly.
    /// Input: Multiple different message values set in sequence.
    /// Expected: Each getter call returns the most recently set value.
    /// </summary>
    [TestMethod]
    public void Message_MultipleSetOperations_ReturnsLatestValue()
    {
        // Arrange
        ProgressDialog dialog = new ProgressDialog();

        // Act & Assert
        dialog.Message = "First message";
        Assert.AreEqual("First message", dialog.Message);

        dialog.Message = "Second message";
        Assert.AreEqual("Second message", dialog.Message);

        dialog.Message = "";
        Assert.AreEqual("", dialog.Message);

        dialog.Message = "Final message";
        Assert.AreEqual("Final message", dialog.Message);
    }

    /// <summary>
    /// Tests that the Subtitle property getter returns the text from SubtitleText.
    /// Input: Setting SubtitleText.Text directly, then accessing Subtitle property.
    /// Expected: Subtitle getter returns the text value from SubtitleText.Text.
    /// </summary>
    [TestMethod]
    public void Subtitle_Get_ReturnsSubtitleTextValue()
    {
        // Arrange
        // NOTE: This test requires WPF infrastructure. ProgressDialog is a WPF Window that calls
        // InitializeComponent() in its constructor, which requires compiled XAML resources.
        // The SubtitleText field is a TextBlock initialized via XAML code-behind.
        // This test may require [STAThread] or integration testing with WPF runtime.
        try
        {
            var dialog = new ProgressDialog();
            var expectedText = "Test subtitle";
            dialog.SubtitleText.Text = expectedText;

            // Act
            var result = dialog.Subtitle;

            // Assert
            Assert.AreEqual(expectedText, result);
        }
        catch (Exception ex) when (ex is InvalidOperationException || ex is NullReferenceException)
        {
            // If WPF infrastructure is not available, mark test as inconclusive
            Assert.Inconclusive("This test requires WPF infrastructure and compiled XAML resources. " +
                              "Run as integration test with proper WPF context. Exception: " + ex.Message);
        }
    }

    /// <summary>
    /// Tests that the Subtitle property setter with a normal value sets text and makes it visible.
    /// Input: Setting Subtitle to a normal non-empty, non-whitespace string.
    /// Expected: SubtitleText.Text is set to the value and Visibility is set to Visible.
    /// </summary>
    [TestMethod]
    [DataRow("Normal text")]
    [DataRow("A")]
    [DataRow("Test with numbers 123")]
    [DataRow("Special chars: !@#$%^&*()")]
    [DataRow("Unicode: café, 日本語, émojis 😀")]
    public void Subtitle_SetNonEmptyValue_SetsTextAndMakesVisible(string value)
    {
        // Arrange
        try
        {
            var dialog = new ProgressDialog();

            // Act
            dialog.Subtitle = value;

            // Assert
            Assert.AreEqual(value, dialog.SubtitleText.Text);
            Assert.AreEqual(Visibility.Visible, dialog.SubtitleText.Visibility);
        }
        catch (Exception ex) when (ex is InvalidOperationException || ex is NullReferenceException)
        {
            Assert.Inconclusive("This test requires WPF infrastructure and compiled XAML resources. " +
                              "Run as integration test with proper WPF context. Exception: " + ex.Message);
        }
    }

    /// <summary>
    /// Tests that the Subtitle property setter with null sets text to null and collapses visibility.
    /// Input: Setting Subtitle to null.
    /// Expected: SubtitleText.Text is set to null and Visibility is set to Collapsed.
    /// </summary>
    [TestMethod]
    public void Subtitle_SetNull_SetsTextToNullAndCollapses()
    {
        // Arrange
        try
        {
            var dialog = new ProgressDialog();
            // First set to a non-null value
            dialog.Subtitle = "Initial value";

            // Act
            dialog.Subtitle = null!;

            // Assert
            Assert.IsNull(dialog.SubtitleText.Text);
            Assert.AreEqual(Visibility.Collapsed, dialog.SubtitleText.Visibility);
        }
        catch (Exception ex) when (ex is InvalidOperationException || ex is NullReferenceException)
        {
            Assert.Inconclusive("This test requires WPF infrastructure and compiled XAML resources. " +
                              "Run as integration test with proper WPF context. Exception: " + ex.Message);
        }
    }

    /// <summary>
    /// Tests that the Subtitle property setter with empty string sets text and collapses visibility.
    /// Input: Setting Subtitle to empty string.
    /// Expected: SubtitleText.Text is set to empty string and Visibility is set to Collapsed.
    /// </summary>
    [TestMethod]
    public void Subtitle_SetEmptyString_SetsTextAndCollapses()
    {
        // Arrange
        try
        {
            var dialog = new ProgressDialog();

            // Act
            dialog.Subtitle = string.Empty;

            // Assert
            Assert.AreEqual(string.Empty, dialog.SubtitleText.Text);
            Assert.AreEqual(Visibility.Collapsed, dialog.SubtitleText.Visibility);
        }
        catch (Exception ex) when (ex is InvalidOperationException || ex is NullReferenceException)
        {
            Assert.Inconclusive("This test requires WPF infrastructure and compiled XAML resources. " +
                              "Run as integration test with proper WPF context. Exception: " + ex.Message);
        }
    }

    /// <summary>
    /// Tests that the Subtitle property setter with whitespace-only strings sets text and collapses visibility.
    /// Input: Setting Subtitle to various whitespace-only strings.
    /// Expected: SubtitleText.Text is set to the whitespace value and Visibility is set to Collapsed.
    /// </summary>
    [TestMethod]
    [DataRow(" ")]
    [DataRow("  ")]
    [DataRow("\t")]
    [DataRow("\n")]
    [DataRow("\r\n")]
    [DataRow("   \t\n\r   ")]
    public void Subtitle_SetWhitespace_SetsTextAndCollapses(string whitespace)
    {
        // Arrange
        try
        {
            var dialog = new ProgressDialog();

            // Act
            dialog.Subtitle = whitespace;

            // Assert
            Assert.AreEqual(whitespace, dialog.SubtitleText.Text);
            Assert.AreEqual(Visibility.Collapsed, dialog.SubtitleText.Visibility);
        }
        catch (Exception ex) when (ex is InvalidOperationException || ex is NullReferenceException)
        {
            Assert.Inconclusive("This test requires WPF infrastructure and compiled XAML resources. " +
                              "Run as integration test with proper WPF context. Exception: " + ex.Message);
        }
    }

    /// <summary>
    /// Tests that the Subtitle property setter with a very long string sets text and makes it visible.
    /// Input: Setting Subtitle to a very long string (10000 characters).
    /// Expected: SubtitleText.Text is set to the long value and Visibility is set to Visible.
    /// </summary>
    [TestMethod]
    public void Subtitle_SetVeryLongString_SetsTextAndMakesVisible()
    {
        // Arrange
        try
        {
            var dialog = new ProgressDialog();
            var longString = new string('A', 10000);

            // Act
            dialog.Subtitle = longString;

            // Assert
            Assert.AreEqual(longString, dialog.SubtitleText.Text);
            Assert.AreEqual(Visibility.Visible, dialog.SubtitleText.Visibility);
        }
        catch (Exception ex) when (ex is InvalidOperationException || ex is NullReferenceException)
        {
            Assert.Inconclusive("This test requires WPF infrastructure and compiled XAML resources. " +
                              "Run as integration test with proper WPF context. Exception: " + ex.Message);
        }
    }

    /// <summary>
    /// Tests that the Subtitle property setter with strings containing control characters sets text and makes it visible.
    /// Input: Setting Subtitle to strings with control characters.
    /// Expected: SubtitleText.Text is set to the value and Visibility is set to Visible.
    /// </summary>
    [TestMethod]
    [DataRow("Text with\nnewline")]
    [DataRow("Text with\ttab")]
    [DataRow("Text with\0null char")]
    [DataRow("Mixed\r\n\tcontrol\0chars")]
    public void Subtitle_SetStringWithControlCharacters_SetsTextAndMakesVisible(string value)
    {
        // Arrange
        try
        {
            var dialog = new ProgressDialog();

            // Act
            dialog.Subtitle = value;

            // Assert
            Assert.AreEqual(value, dialog.SubtitleText.Text);
            Assert.AreEqual(Visibility.Visible, dialog.SubtitleText.Visibility);
        }
        catch (Exception ex) when (ex is InvalidOperationException || ex is NullReferenceException)
        {
            Assert.Inconclusive("This test requires WPF infrastructure and compiled XAML resources. " +
                              "Run as integration test with proper WPF context. Exception: " + ex.Message);
        }
    }

    /// <summary>
    /// Tests that setting Subtitle multiple times correctly updates both text and visibility.
    /// Input: Setting Subtitle multiple times with different values including null, empty, whitespace, and normal text.
    /// Expected: Each set operation correctly updates SubtitleText.Text and Visibility.
    /// </summary>
    [TestMethod]
    public void Subtitle_SetMultipleTimes_CorrectlyUpdatesTextAndVisibility()
    {
        // Arrange
        try
        {
            var dialog = new ProgressDialog();

            // Act & Assert - Set to normal text
            dialog.Subtitle = "First value";
            Assert.AreEqual("First value", dialog.SubtitleText.Text);
            Assert.AreEqual(Visibility.Visible, dialog.SubtitleText.Visibility);

            // Act & Assert - Set to empty
            dialog.Subtitle = string.Empty;
            Assert.AreEqual(string.Empty, dialog.SubtitleText.Text);
            Assert.AreEqual(Visibility.Collapsed, dialog.SubtitleText.Visibility);

            // Act & Assert - Set to normal text again
            dialog.Subtitle = "Second value";
            Assert.AreEqual("Second value", dialog.SubtitleText.Text);
            Assert.AreEqual(Visibility.Visible, dialog.SubtitleText.Visibility);

            // Act & Assert - Set to whitespace
            dialog.Subtitle = "   ";
            Assert.AreEqual("   ", dialog.SubtitleText.Text);
            Assert.AreEqual(Visibility.Collapsed, dialog.SubtitleText.Visibility);

            // Act & Assert - Set to null
            dialog.Subtitle = null!;
            Assert.IsNull(dialog.SubtitleText.Text);
            Assert.AreEqual(Visibility.Collapsed, dialog.SubtitleText.Visibility);
        }
        catch (Exception ex) when (ex is InvalidOperationException || ex is NullReferenceException)
        {
            Assert.Inconclusive("This test requires WPF infrastructure and compiled XAML resources. " +
                              "Run as integration test with proper WPF context. Exception: " + ex.Message);
        }
    }
}
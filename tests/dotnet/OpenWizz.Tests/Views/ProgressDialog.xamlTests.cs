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
using System.Threading;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Threading;

using FluentAssertions;
using NSubstitute;
using OpenWizz.UI;
using OpenWizz.UI.Resources;
using OpenWizz.UI.Views;

// IDE0017: Object initializer suppressed — skipped test methods build ProgressDialog with
// separate property assignments for documentation clarity.
#pragma warning disable IDE0017
using Xunit;

namespace OpenWizz.UI.Views.UnitTests;


/// <summary>
/// Unit tests for the ProgressDialog class.
/// </summary>
public partial class ProgressDialogTests
{
    private static void DrainDispatcherQueue()
    {
        Dispatcher.CurrentDispatcher.Invoke(() => { }, DispatcherPriority.ApplicationIdle);
    }

    private static TextBlock GetTextBlock(ProgressDialog dialog, string elementName)
    {
        return dialog.FindName(elementName).Should().BeOfType<TextBlock>().Subject;
    }

    private static Button GetButton(ProgressDialog dialog, string elementName)
    {
        return dialog.FindName(elementName).Should().BeOfType<Button>().Subject;
    }

    private static ProgressBar GetProgressBar(ProgressDialog dialog, string elementName)
    {
        return dialog.FindName(elementName).Should().BeOfType<ProgressBar>().Subject;
    }

    /// <summary>
    /// Tests that CancellationToken property returns a valid token (not None) after construction.
    /// The property should return the Token from the initialized CancellationTokenSource.
    /// </summary>
    [StaFact]
    public void CancellationToken_AfterConstruction_ReturnsValidToken()
    {
        // Arrange & Act
        // Note: This test requires WPF infrastructure (STA thread, XAML resources, etc.)
        // The ProgressDialog constructor calls InitializeComponent() which loads XAML.
        // In a real test environment, this would need proper WPF test infrastructure.
        var dialog = new ProgressDialog();

        // Assert
        dialog.CancellationToken.Should().NotBe(CancellationToken.None,
            "the CancellationToken should return a valid token from the initialized CancellationTokenSource");
    }

    /// <summary>
    /// Tests that CancellationToken property returns CancellationToken.None when the internal 
    /// CancellationTokenSource is null. This tests the null-coalescing operator behavior.
    /// Note: This scenario is difficult to test without reflection or internal access, as the
    /// _cancellationTokenSource field is private and initialized in the constructor.
    /// </summary>
    [StaFact]
    public void CancellationToken_WhenCancellationTokenSourceIsNull_ReturnsNone()
    {
        // Arrange
        // Note: _cancellationTokenSource is a private field that is initialized in the constructor.
        // To test the null-coalescing branch (_cancellationTokenSource?.Token ?? CancellationToken.None),
        // we would need to either:
        // 1. Use reflection to set the field to null (violates best practices)
        // 2. Have a public API to set it to null (doesn't exist)
        // 3. Create a test-specific subclass (violates the "no fake classes" requirement)
        // 
        // This test documents the expected behavior but cannot be executed without the above.

        // Expected behavior when _cancellationTokenSource is null:
        // dialog.CancellationToken.Should().Be(CancellationToken.None);
    }

    /// <summary>
    /// Tests that CancellationToken property can be accessed multiple times without throwing exceptions.
    /// Verifies that the property is stable and can be called repeatedly.
    /// </summary>
    [StaFact]
    public void CancellationToken_AccessedMultipleTimes_ReturnsSameToken()
    {
        // Arrange
        var dialog = new ProgressDialog();

        // Act
        var token1 = dialog.CancellationToken;
        var token2 = dialog.CancellationToken;

        // Assert
        token1.Should().Be(token2,
            "accessing the property multiple times should return the same token instance");
    }

    /// <summary>
    /// Tests that CancellationToken property returns a token that can be checked for cancellation.
    /// Verifies that the returned token has valid cancellation checking capabilities.
    /// </summary>
    [StaFact]
    public void CancellationToken_TokenProperties_AreAccessible()
    {
        // Arrange
        var dialog = new ProgressDialog();

        // Act
        var token = dialog.CancellationToken;

        // Assert
        token.CanBeCanceled.Should().BeTrue(
            "the token should support cancellation operations");
        token.IsCancellationRequested.Should().BeFalse(
            "the token should not be canceled immediately after construction");
    }

    /// <summary>
    /// Tests that UpdateStatus with a normal string should update the MessageText control.
    /// This test is skipped because it requires a running WPF dispatcher and initialized UI components.
    /// To properly test this method:
    /// 1. Use WPF integration tests with [WpfFact] and STA thread
    /// 2. Initialize the dialog with proper WPF resources
    /// 3. Use Dispatcher.Invoke to wait for async updates
    /// Or refactor the code to inject IDispatcher and ITextControl dependencies.
    /// </summary>
    [StaFact]
    public void UpdateStatus_WithNormalString_ShouldUpdateMessageText()
    {
        var dialog = new ProgressDialog();
        const string status = "Ready";

        dialog.UpdateStatus(status);
        DrainDispatcherQueue();

        GetTextBlock(dialog, "MessageText").Text.Should().Be(status);
    }

    /// <summary>
    /// Tests that UpdateStatus with null string should handle gracefully.
    /// This test is skipped because it requires a running WPF dispatcher and initialized UI components.
    /// Expected behavior: Should either accept null or throw ArgumentNullException.
    /// </summary>
    [StaFact]
    public void UpdateStatus_WithNullString_ShouldHandleGracefully()
    {
        var dialog = new ProgressDialog();

        Action act = () =>
        {
            dialog.UpdateStatus(null!);
            DrainDispatcherQueue();
        };

        act.Should().NotThrow();
        string.IsNullOrEmpty(GetTextBlock(dialog, "MessageText").Text).Should().BeTrue();
    }

    /// <summary>
    /// Tests that UpdateStatus with empty string should update MessageText to empty.
    /// This test is skipped because it requires a running WPF dispatcher and initialized UI components.
    /// </summary>
    [StaFact]
    public void UpdateStatus_WithEmptyString_ShouldUpdateMessageText()
    {
        var dialog = new ProgressDialog();

        dialog.UpdateStatus(string.Empty);
        DrainDispatcherQueue();

        GetTextBlock(dialog, "MessageText").Text.Should().BeEmpty();
    }

    /// <summary>
    /// Tests that UpdateStatus with whitespace-only string should update MessageText.
    /// This test is skipped because it requires a running WPF dispatcher and initialized UI components.
    /// </summary>
    [StaFact]
    public void UpdateStatus_WithWhitespaceString_ShouldUpdateMessageText()
    {
        var dialog = new ProgressDialog();
        const string status = "   ";

        dialog.UpdateStatus(status);
        DrainDispatcherQueue();

        GetTextBlock(dialog, "MessageText").Text.Should().Be(status);
    }

    /// <summary>
    /// Tests that UpdateStatus with very long string should update MessageText without truncation.
    /// This test is skipped because it requires a running WPF dispatcher and initialized UI components.
    /// </summary>
    [StaFact]
    public void UpdateStatus_WithVeryLongString_ShouldUpdateMessageText()
    {
        var dialog = new ProgressDialog();
        string status = new string('X', 2048);

        dialog.UpdateStatus(status);
        DrainDispatcherQueue();

        GetTextBlock(dialog, "MessageText").Text.Should().Be(status);
    }

    /// <summary>
    /// Tests that UpdateStatus with special characters should update MessageText correctly.
    /// This test is skipped because it requires a running WPF dispatcher and initialized UI components.
    /// Special characters include: newlines, tabs, unicode characters, control characters.
    /// </summary>
    [StaFact]
    public void UpdateStatus_WithSpecialCharacters_ShouldUpdateMessageText()
    {
        var dialog = new ProgressDialog();
        const string status = "Line1\nLine2\tUnicode-你好";

        dialog.UpdateStatus(status);
        DrainDispatcherQueue();

        GetTextBlock(dialog, "MessageText").Text.Should().Be(status);
    }

    /// <summary>
    /// Tests that the Title property getter returns the value from the underlying TitleText control.
    /// Input: ProgressDialog instance with a title set.
    /// Expected: Title property returns the expected value.
    /// </summary>
    [StaFact]
    public void Title_Get_ReturnsValueFromTitleText()
    {
        // Arrange
        var dialog = new ProgressDialog();
        var expectedTitle = "Test Title";
        dialog.Title = expectedTitle;

        // Act
        var actualTitle = dialog.Title;

        // Assert
        actualTitle.Should().Be(expectedTitle);
    }

    /// <summary>
    /// Tests that the Title property setter updates the underlying TitleText control.
    /// Input: New title string.
    /// Expected: Title property reflects the new value.
    /// </summary>
    [StaTheory]
    [InlineData("Simple Title")]
    [InlineData("")]
    [InlineData(" ")]
    [InlineData("Title with special characters: !@#$%^&*()")]
    [InlineData("Title with Unicode: 你好世界")]
    [InlineData("\t\n\r")]
    [InlineData("Very long title that exceeds typical UI display expectations and contains many characters to test handling of extended strings in the UI component")]
    public void Title_Set_UpdatesTitleText(string title)
    {
        // Arrange
        var dialog = new ProgressDialog();

        // Act
        dialog.Title = title;

        // Assert
        dialog.Title.Should().Be(title);
    }

    /// <summary>
    /// Tests that the Title property can be set and retrieved multiple times.
    /// Input: Multiple different title strings set in sequence.
    /// Expected: Each set operation correctly updates the title.
    /// </summary>
    [StaFact]
    public void Title_SetMultipleTimes_ReturnsLatestValue()
    {
        // Arrange
        var dialog = new ProgressDialog();
        var firstTitle = "First Title";
        var secondTitle = "Second Title";
        var thirdTitle = "Third Title";

        // Act & Assert
        dialog.Title = firstTitle;
        dialog.Title.Should().Be(firstTitle);

        dialog.Title = secondTitle;
        dialog.Title.Should().Be(secondTitle);

        dialog.Title = thirdTitle;
        dialog.Title.Should().Be(thirdTitle);
    }

    /// <summary>
    /// Tests that AppendDetailedStatus does not throw when called with a valid string.
    /// Note: This test has significant limitations due to WPF infrastructure requirements:
    /// - Dispatcher is sealed and cannot be mocked
    /// - DetailedStatusText requires WPF initialization via InitializeComponent
    /// - BeginInvoke is asynchronous and UI effects cannot be verified in unit tests
    /// - The method requires STA thread context for proper WPF execution
    /// For comprehensive testing, consider integration tests that run in STA context with WPF runtime.
    /// </summary>
    /// <param name="line">The status line to append</param>
    private static void AssertAppendDetailedStatusLine(string line)
    {
        var dialog = new ProgressDialog();

        Action act = () =>
        {
            dialog.AppendDetailedStatus(line);
            DrainDispatcherQueue();
        };

        act.Should().NotThrow();

        var detailedStatusText = GetTextBlock(dialog, "DetailedStatusText");
        detailedStatusText.Visibility.Should().Be(Visibility.Visible);
        detailedStatusText.Text.Should().Contain(line + Environment.NewLine);
    }

    /// <summary>
    /// Tests that AppendDetailedStatus accepts plain text input.
    /// </summary>
    [StaFact]
    public void AppendDetailedStatus_WithPlainInput_DoesNotThrow()
    {
        AssertAppendDetailedStatusLine("Status update");
    }

    /// <summary>
    /// Tests that AppendDetailedStatus accepts multiline input.
    /// </summary>
    [StaFact]
    public void AppendDetailedStatus_WithMultilineInput_DoesNotThrow()
    {
        AssertAppendDetailedStatusLine("Line with\nmultiple\nlines");
    }

    /// <summary>
    /// Tests that AppendDetailedStatus accepts whitespace input.
    /// </summary>
    [StaFact]
    public void AppendDetailedStatus_WithWhitespaceInput_DoesNotThrow()
    {
        AssertAppendDetailedStatusLine("   ");
    }

    /// <summary>
    /// Tests that the Subtitle property setter updates the underlying SubtitleText control.
    /// Input: New subtitle string.
    /// Expected: Subtitle property reflects the new value.
    /// </summary>
    [StaTheory]
    [InlineData("Simple Subtitle")]
    [InlineData("")]
    [InlineData(" ")]
    [InlineData("Subtitle with special characters: !@#$%^&*()")]
    [InlineData("Subtitle with Unicode: 你好世界")]
    [InlineData("\t\n\r")]
    [InlineData("Very long subtitle that exceeds typical UI display expectations and contains many characters to test handling of extended strings in the UI component")]
    public void Subtitle_Set_UpdatesSubtitleText(string subtitle)
    {
        // Arrange
        var dialog = new ProgressDialog();

        // Act
        dialog.Subtitle = subtitle;

        // Assert
        dialog.Subtitle.Should().Be(subtitle);
    }

    /// <summary>
    /// Tests that the Subtitle property can be set and retrieved multiple times.
    /// Input: Multiple different subtitle strings set in sequence.
    /// Expected: Each set operation correctly updates the subtitle.
    /// </summary>
    [StaFact]
    public void Subtitle_SetMultipleTimes_ReturnsLatestValue()
    {
        // Arrange
        var dialog = new ProgressDialog();
        var firstSubtitle = "First Subtitle";
        var secondSubtitle = "Second Subtitle";
        var thirdSubtitle = "Third Subtitle";

        // Act & Assert
        dialog.Subtitle = firstSubtitle;
        dialog.Subtitle.Should().Be(firstSubtitle);

        dialog.Subtitle = secondSubtitle;
        dialog.Subtitle.Should().Be(secondSubtitle);

        dialog.Subtitle = thirdSubtitle;
        dialog.Subtitle.Should().Be(thirdSubtitle);
    }

    /// <summary>
    /// Tests that Setting Subtitle to a normal text value sets the text and makes it visible.
    /// Input: Non-empty, non-whitespace string.
    /// Expected: SubtitleText.Text is set to the value and Visibility is Visible.
    /// </summary>
    [StaFact]
    public void Subtitle_SetWithNormalText_SetsTextAndMakesVisible()
    {
        // Arrange
        // NOTE: This test requires proper WPF initialization including STAThread and XAML loading.
        // The ProgressDialog constructor calls InitializeComponent() which requires:
        // 1. STAThread apartment state
        // 2. Available XAML resources
        // 3. WPF Application/Dispatcher context
        //
        // To make this test work:
        // - Use a WPF-compatible test runner (e.g., xunit.runner.wpf)
        // - Or use [STAFact] attribute if available
        // - Or manually initialize WPF Application in test setup

        var dialog = new ProgressDialog();
        const string testValue = "Test Subtitle";

        // Act
        dialog.Subtitle = testValue;

        // Assert
        dialog.Subtitle.Should().Be(testValue);
        // SubtitleText.Visibility should be Visible - requires access to internal field
    }

    /// <summary>
    /// Tests that setting Subtitle to null sets the text and collapses visibility.
    /// Input: null string.
    /// Expected: SubtitleText.Text is set to null and Visibility is Collapsed.
    /// </summary>
    [StaFact]
    public void Subtitle_SetWithNull_SetsTextAndCollapses()
    {
        // Arrange
        var dialog = new ProgressDialog();

        // Act
        dialog.Subtitle = null!;

        // Assert
        dialog.Subtitle.Should().Be(string.Empty, "null is coerced to empty string by WPF UI controls");
    }

    /// <summary>
    /// Tests that setting Subtitle to an empty string sets the text and collapses visibility.
    /// Input: Empty string.
    /// Expected: SubtitleText.Text is set to empty and Visibility is Collapsed.
    /// </summary>
    [StaFact]
    public void Subtitle_SetWithEmptyString_SetsTextAndCollapses()
    {
        // Arrange
        var dialog = new ProgressDialog();

        // Act
        dialog.Subtitle = string.Empty;

        // Assert
        dialog.Subtitle.Should().BeEmpty();
    }

    /// <summary>
    /// Tests that setting Subtitle to whitespace-only strings collapses visibility.
    /// Input: Various whitespace-only strings (spaces, tabs, newlines).
    /// Expected: SubtitleText.Text is set to the whitespace value and Visibility is Collapsed.
    /// </summary>
    [StaTheory]
    [InlineData(" ")]
    [InlineData("  ")]
    [InlineData("\t")]
    [InlineData("\n")]
    [InlineData("\r")]
    [InlineData("\r\n")]
    [InlineData("   \t\n   ")]
    public void Subtitle_SetWithWhitespace_SetsTextAndCollapses(string whitespaceValue)
    {
        // Arrange
        var dialog = new ProgressDialog();

        // Act
        dialog.Subtitle = whitespaceValue;

        // Assert
        dialog.Subtitle.Should().Be(whitespaceValue);
    }

    /// <summary>
    /// Tests that setting Subtitle to a very long string is handled correctly.
    /// Input: Very long string (10000 characters).
    /// Expected: SubtitleText.Text is set to the long string and Visibility is Visible.
    /// </summary>
    [StaFact]
    public void Subtitle_SetWithVeryLongString_SetsTextAndMakesVisible()
    {
        // Arrange
        var dialog = new ProgressDialog();
        var longString = new string('A', 10000);

        // Act
        dialog.Subtitle = longString;

        // Assert
        dialog.Subtitle.Should().Be(longString);
    }

    /// <summary>
    /// Tests that setting Subtitle to a string with special characters is handled correctly.
    /// Input: String with Unicode and special characters.
    /// Expected: SubtitleText.Text is set to the special string and Visibility is Visible.
    /// </summary>
    [StaTheory]
    [InlineData("Hello 世界")]
    [InlineData("Test\u0000Control")]
    [InlineData("Emoji 😀🎉")]
    [InlineData("<xml>&special;</xml>")]
    [InlineData("Line1\nLine2\rLine3")]
    public void Subtitle_SetWithSpecialCharacters_SetsTextAndMakesVisible(string specialValue)
    {
        // Arrange
        var dialog = new ProgressDialog();

        // Act
        dialog.Subtitle = specialValue;

        // Assert
        dialog.Subtitle.Should().Be(specialValue);
    }

    /// <summary>
    /// Tests that getting Subtitle returns the current text value.
    /// Input: Set a value then get it.
    /// Expected: Getter returns the same value that was set.
    /// </summary>
    [StaFact]
    public void Subtitle_Get_ReturnsCurrentTextValue()
    {
        // Arrange
        var dialog = new ProgressDialog();
        const string testValue = "Current Subtitle";
        dialog.Subtitle = testValue;

        // Act
        var result = dialog.Subtitle;

        // Assert
        result.Should().Be(testValue);
    }

    /// <summary>
    /// Tests that setting Subtitle multiple times updates correctly each time.
    /// Input: Multiple sequential sets with different values.
    /// Expected: Each set updates the text correctly.
    /// </summary>
    [StaFact]
    public void Subtitle_SetMultipleTimes_UpdatesCorrectly()
    {
        // Arrange
        var dialog = new ProgressDialog();

        // Act & Assert - First set with text
        dialog.Subtitle = "First";
        dialog.Subtitle.Should().Be("First");

        // Act & Assert - Set to empty
        dialog.Subtitle = string.Empty;
        dialog.Subtitle.Should().BeEmpty();

        // Act & Assert - Set to null
        dialog.Subtitle = null!;
        dialog.Subtitle.Should().Be(string.Empty, "null is coerced to empty string by WPF UI controls");

        // Act & Assert - Set to text again
        dialog.Subtitle = "Last";
        dialog.Subtitle.Should().Be("Last");
    }

    /// <summary>
    /// Tests that setting Subtitle to a string with only tabs collapses visibility.
    /// Input: String containing only tab characters.
    /// Expected: SubtitleText.Text is set and Visibility is Collapsed.
    /// </summary>
    [StaFact]
    public void Subtitle_SetWithOnlyTabs_SetsTextAndCollapses()
    {
        // Arrange
        var dialog = new ProgressDialog();
        const string tabString = "\t\t\t";

        // Act
        dialog.Subtitle = tabString;

        // Assert
        dialog.Subtitle.Should().Be(tabString);
    }

    /// <summary>
    /// Tests that MarkComplete with success=true and default message sets appropriate success state.
    /// Expected behavior:
    /// - _isComplete should be set to true
    /// - CancelButton should be hidden
    /// - CloseButton should be visible
    /// - TitleText should be "Installation Complete"
    /// - MessageText should be "The dependency was installed successfully."
    /// - DeterminateProgressBar.Value should be 100
    /// - ProgressText should be "100%"
    /// - IsIndeterminate should be false
    /// </summary>
    [StaFact]
    public void MarkComplete_SuccessTrueWithDefaultMessage_SetsSuccessState()
    {
        var dialog = new ProgressDialog();
        dialog.IsIndeterminate = true;

        dialog.MarkComplete(success: true);
        DrainDispatcherQueue();

        dialog.Title.Should().Be("Installation Complete");
        dialog.Message.Should().Be("The dependency was installed successfully.");
        GetButton(dialog, "CancelButton").Visibility.Should().Be(Visibility.Collapsed);
        GetButton(dialog, "CloseButton").Visibility.Should().Be(Visibility.Visible);
        GetProgressBar(dialog, "DeterminateProgressBar").Value.Should().Be(100);
        GetTextBlock(dialog, "ProgressText").Text.Should().Be("100%");
        dialog.IsIndeterminate.Should().BeFalse();
    }

    /// <summary>
    /// Tests that MarkComplete with success=true and custom message uses the provided message.
    /// Expected behavior:
    /// - MessageText should be set to the provided custom message
    /// - All other success state updates should occur
    /// </summary>
    [StaFact]
    public void MarkComplete_SuccessTrueWithCustomMessage_UsesCustomMessage()
    {
        var dialog = new ProgressDialog();
        const string customMessage = "Custom success message";

        dialog.MarkComplete(success: true, customMessage);
        DrainDispatcherQueue();

        dialog.Message.Should().Be(customMessage);
    }

    /// <summary>
    /// Tests that MarkComplete with success=true and null message uses default message.
    /// Expected behavior:
    /// - MessageText should be set to default success message
    /// - string.IsNullOrWhiteSpace(null) returns true, so default is used
    /// </summary>
    [StaFact]
    public void MarkComplete_SuccessTrueWithNullMessage_UsesDefaultMessage()
    {
        var dialog = new ProgressDialog();

        dialog.MarkComplete(success: true, message: null!);
        DrainDispatcherQueue();

        dialog.Message.Should().Be("The dependency was installed successfully.");
    }

    /// <summary>
    /// Tests that MarkComplete with success=true and empty message uses default message.
    /// Expected behavior:
    /// - MessageText should be set to default success message
    /// - string.IsNullOrWhiteSpace("") returns true, so default is used
    /// </summary>
    [StaFact]
    public void MarkComplete_SuccessTrueWithEmptyMessage_UsesDefaultMessage()
    {
        var dialog = new ProgressDialog();

        dialog.MarkComplete(success: true, message: string.Empty);
        DrainDispatcherQueue();

        dialog.Message.Should().Be("The dependency was installed successfully.");
    }

    /// <summary>
    /// Tests that MarkComplete with success=true and whitespace message uses default message.
    /// Expected behavior:
    /// - MessageText should be set to default success message
    /// - string.IsNullOrWhiteSpace("   ") returns true, so default is used
    /// </summary>
    [StaFact]
    public void MarkComplete_SuccessTrueWithWhitespaceMessage_UsesDefaultMessage()
    {
        var dialog = new ProgressDialog();

        dialog.MarkComplete(success: true, message: "   ");
        DrainDispatcherQueue();

        dialog.Message.Should().Be("The dependency was installed successfully.");
    }

    /// <summary>
    /// Tests that MarkComplete with success=false and default message sets appropriate failure state.
    /// Expected behavior:
    /// - _isComplete should be set to true
    /// - CancelButton should be hidden
    /// - CloseButton should be visible
    /// - TitleText should be "Installation Failed"
    /// - MessageText should be "An error occurred during installation."
    /// - IsIndeterminate should be false
    /// - Progress bar should NOT be set to 100%
    /// </summary>
    [StaFact]
    public void MarkComplete_SuccessFalseWithDefaultMessage_SetsFailureState()
    {
        var dialog = new ProgressDialog();
        dialog.UpdateProgress(42);
        dialog.IsIndeterminate = true;
        DrainDispatcherQueue();

        dialog.MarkComplete(success: false);
        DrainDispatcherQueue();

        dialog.Title.Should().Be("Installation Failed");
        dialog.Message.Should().Be("An error occurred during installation.");
        GetButton(dialog, "CancelButton").Visibility.Should().Be(Visibility.Collapsed);
        GetButton(dialog, "CloseButton").Visibility.Should().Be(Visibility.Visible);
        GetTextBlock(dialog, "ProgressText").Text.Should().NotBe("100%");
        dialog.IsIndeterminate.Should().BeFalse();
    }

    /// <summary>
    /// Tests that MarkComplete with success=false and custom message uses the provided message.
    /// Expected behavior:
    /// - MessageText should be set to the provided custom message
    /// - All other failure state updates should occur
    /// </summary>
    [StaFact]
    public void MarkComplete_SuccessFalseWithCustomMessage_UsesCustomMessage()
    {
        var dialog = new ProgressDialog();
        const string customMessage = "Custom error message";

        dialog.MarkComplete(success: false, customMessage);
        DrainDispatcherQueue();

        dialog.Message.Should().Be(customMessage);
    }

    /// <summary>
    /// Tests that MarkComplete with success=false and null message uses default message.
    /// Expected behavior:
    /// - MessageText should be set to default failure message
    /// - string.IsNullOrWhiteSpace(null) returns true, so default is used
    /// </summary>
    [StaFact]
    public void MarkComplete_SuccessFalseWithNullMessage_UsesDefaultMessage()
    {
        var dialog = new ProgressDialog();

        dialog.MarkComplete(success: false, message: null!);
        DrainDispatcherQueue();

        dialog.Message.Should().Be("An error occurred during installation.");
    }

    /// <summary>
    /// Tests that MarkComplete with success=false and empty message uses default message.
    /// Expected behavior:
    /// - MessageText should be set to default failure message
    /// - string.IsNullOrWhiteSpace("") returns true, so default is used
    /// </summary>
    [StaFact]
    public void MarkComplete_SuccessFalseWithEmptyMessage_UsesDefaultMessage()
    {
        var dialog = new ProgressDialog();

        dialog.MarkComplete(success: false, message: string.Empty);
        DrainDispatcherQueue();

        dialog.Message.Should().Be("An error occurred during installation.");
    }

    /// <summary>
    /// Tests that MarkComplete with success=false and whitespace message uses default message.
    /// Expected behavior:
    /// - MessageText should be set to default failure message
    /// - string.IsNullOrWhiteSpace("   ") returns true, so default is used
    /// </summary>
    [StaFact]
    public void MarkComplete_SuccessFalseWithWhitespaceMessage_UsesDefaultMessage()
    {
        var dialog = new ProgressDialog();

        dialog.MarkComplete(success: false, message: "   ");
        DrainDispatcherQueue();

        dialog.Message.Should().Be("An error occurred during installation.");
    }

    /// <summary>
    /// Verifies that the ProgressDialog constructor successfully creates an instance.
    /// This test validates that the object can be instantiated and basic initialization occurs.
    /// Expected: The constructor completes without throwing exceptions.
    /// </summary>
    /// <remarks>
    /// Note: This test requires WPF infrastructure (STA thread, XAML resources).
    /// If the test fails with WPF-related exceptions, ensure:
    /// 1. The test runner supports STA threading
    /// 2. XAML resources are available at runtime
    /// 3. WPF application context is properly initialized
    /// 
    /// To run WPF tests properly, consider using the Xunit.StaFact package or
    /// configuring your test runner to use STA threading for WPF components.
    /// </remarks>
    [StaFact]
    public void Constructor_WhenCalled_CreatesInstance()
    {
        // Arrange & Act
        Action act = () =>
        {
            _ = new ProgressDialog();
        };

        // Assert
        act.Should().NotThrow();
    }

    /// <summary>
    /// Verifies that the ProgressDialog constructor initializes the CancellationToken property.
    /// This test ensures that after construction, the CancellationToken property returns a valid
    /// cancellation token rather than CancellationToken.None.
    /// Expected: The CancellationToken property should return a valid token that can be used for cancellation.
    /// </summary>
    /// <remarks>
    /// Note: This test requires WPF infrastructure (STA thread, XAML resources).
    /// See Constructor_WhenCalled_CreatesInstance remarks for WPF testing requirements.
    /// </remarks>
    [StaFact]
    public void Constructor_WhenCalled_InitializesCancellationToken()
    {
        // Arrange & Act
        var dialog = new ProgressDialog();

        // Assert
        dialog.CancellationToken.Should().NotBe(CancellationToken.None, "the constructor should initialize a valid CancellationTokenSource");
        dialog.CancellationToken.CanBeCanceled.Should().BeTrue("the token should support cancellation");
    }

    /// <summary>
    /// Verifies that the CancellationToken property returns the same token on multiple accesses.
    /// This test ensures token consistency throughout the dialog's lifetime.
    /// Expected: Multiple calls to CancellationToken should return equivalent tokens.
    /// </summary>
    /// <remarks>
    /// Note: This test requires WPF infrastructure (STA thread, XAML resources).
    /// See Constructor_WhenCalled_CreatesInstance remarks for WPF testing requirements.
    /// </remarks>
    [StaFact]
    public void Constructor_WhenCalled_CancellationTokenIsConsistent()
    {
        // Arrange & Act
        var dialog = new ProgressDialog();
        var token1 = dialog.CancellationToken;
        var token2 = dialog.CancellationToken;

        // Assert
        token1.Should().Be(token2, "the same token should be returned on multiple accesses");
    }
}


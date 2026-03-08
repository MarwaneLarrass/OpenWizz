// ============================================================================
// NotificationService.cs
// Service for showing Windows notifications and playing system sounds
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

using System.Media;
using OpenWizz.UI.Views;

namespace OpenWizz.UI.Services;

/// <summary>
/// Service for showing system notifications and playing system sounds
/// </summary>
public static class NotificationService
{
    /// <summary>
    /// Show a Windows toast notification
    /// </summary>
    /// <param name="title">Notification title</param>
    /// <param name="message">Notification message</param>
    /// <param name="playSound">Whether to play a system sound</param>
    public static void ShowNotification(string title, string message, bool playSound = true)
    {
        try
        {
            if (playSound)
            {
                PlayCompletionSound();
            }

            var dispatcher = Application.Current?.Dispatcher;
            if (dispatcher is null)
            {
                Trace.TraceWarning("[NotificationService] No dispatcher available for notification");
                return;
            }
            
            // Use BeginInvoke instead of Invoke to avoid blocking
            // Also ensure the message box is properly parented to the main window
            dispatcher.BeginInvoke(() =>
            {
                try
                {
                    var owner = Application.Current?.MainWindow;
                    if (owner != null && owner.IsVisible)
                    {
                        // Show non-modal notification using ModernMessageBox if available
                        // Fall back to standard MessageBox with proper owner
                        Views.ModernMessageBox.Show(
                            message,
                            title,
                            Views.ModernMessageBoxType.Information,
                            Views.ModernMessageBoxButtons.OK,
                            owner);
                    }
                    else
                    {
                        // Fallback if no main window
                        Views.ThemedMessageBoxWindow.Show(
                            message,
                            title,
                            MessageBoxButton.OK,
                            MessageBoxImage.Information);
                    }
                }
                catch (Exception ex)
                {
                    Trace.TraceWarning($"[NotificationService] Failed to show message box: {ex.Message}");
                }
            });
        }
        catch (System.Exception ex)
        {
            Trace.TraceError($"[NotificationService] Failed to show notification: {ex.Message}");
        }
    }

    /// <summary>
    /// Play a completion sound (success)
    /// </summary>
    public static void PlayCompletionSound() => PlaySound(SystemSounds.Asterisk);

    /// <summary>
    /// Play a warning sound
    /// </summary>
    public static void PlayWarningSound() => PlaySound(SystemSounds.Exclamation);

    /// <summary>
    /// Play an error sound
    /// </summary>
    public static void PlayErrorSound() => PlaySound(SystemSounds.Hand);
    
    private static void PlaySound(SystemSound sound)
    {
        try
        {
            sound.Play();
        }
        catch (System.Exception ex)
        {
            Trace.TraceWarning($"[NotificationService] Failed to play sound: {ex.Message}");
        }
    }
}


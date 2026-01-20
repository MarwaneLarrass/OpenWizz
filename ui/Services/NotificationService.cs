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

using System;
using System.Media;
using System.Runtime.InteropServices;

namespace OpenWizz.UI.Services;

/// <summary>
/// Service for showing system notifications and playing system sounds
/// </summary>
public static class NotificationService
{
    // Import MessageBeep from Win32
    [DllImport("user32.dll")]
    private static extern bool MessageBeep(uint uType);

    private const uint MB_ICONASTERISK = 0x00000040;    // Information sound
    private const uint MB_ICONEXCLAMATION = 0x00000030; // Warning sound
    private const uint MB_ICONHAND = 0x00000010;        // Error sound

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
            // Play system sound if requested
            if (playSound)
            {
                PlayCompletionSound();
            }

            // Log notification - in a production app, you could use Microsoft.Toolkit.Uwp.Notifications
            // or other notification library for proper toast notifications
            System.Diagnostics.Debug.WriteLine($"[Notification] {title}: {message}");
            
            // For now, we just play the sound and log
            // Future enhancement: Add proper Windows 10/11 toast notifications
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"[NotificationService] Failed to show notification: {ex.Message}");
        }
    }

    /// <summary>
    /// Play a completion sound (success)
    /// </summary>
    public static void PlayCompletionSound()
    {
        try
        {
            // Play Windows asterisk sound (success/information sound)
            _ = MessageBeep(MB_ICONASTERISK);
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"[NotificationService] Failed to play sound: {ex.Message}");
        }
    }

    /// <summary>
    /// Play a warning sound
    /// </summary>
    public static void PlayWarningSound()
    {
        try
        {
            _ = MessageBeep(MB_ICONEXCLAMATION);
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"[NotificationService] Failed to play sound: {ex.Message}");
        }
    }

    /// <summary>
    /// Play an error sound
    /// </summary>
    public static void PlayErrorSound()
    {
        try
        {
            _ = MessageBeep(MB_ICONHAND);
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"[NotificationService] Failed to play sound: {ex.Message}");
        }
    }
}


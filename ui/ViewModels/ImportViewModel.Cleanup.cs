// ============================================================================
// ImportViewModel.Cleanup.cs - Post-import cleanup operations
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
using System.Diagnostics;
using System.IO;

namespace OpenWizz.UI.ViewModels;

public partial class ImportViewModel
{
    /// <summary>
    /// Cleans up log files that may have been created on the Desktop during import.
    /// </summary>
    private void CleanupDesktopLogFiles(string targetUsername)
    {
        try
        {
            string userDesktop = GetUserDesktopPath(targetUsername);

            if (string.IsNullOrEmpty(userDesktop) || !Directory.Exists(userDesktop))
            {
                return;
            }

            string[] logPatterns =
            [
                "import*.log",
                "export*.log",
                "manifest*.txt",
                "manifest*.log",
                "OpenWizz*.log"
            ];

            int deletedCount = 0;

            foreach (var pattern in logPatterns)
            {
                deletedCount += DeleteRecentLogFiles(userDesktop, pattern);
            }

            if (deletedCount > 0)
            {
                Debug.WriteLine($"Cleaned up {deletedCount} log file(s) from Desktop");
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Error during desktop log cleanup: {ex.Message}");
            // Non-fatal - don't show error to user
        }
    }

    /// <summary>
    /// Gets the Desktop path for the specified user.
    /// </summary>
    private static string GetUserDesktopPath(string targetUsername)
    {
        try
        {
            string usersFolder = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), 
                "..");
            return Path.Combine(usersFolder, targetUsername, "Desktop");
        }
        catch
        {
            return string.Empty;
        }
    }

    /// <summary>
    /// Deletes log files matching the pattern that were created recently.
    /// </summary>
    private static int DeleteRecentLogFiles(string directory, string pattern)
    {
        int deletedCount = 0;
        var cutoffTime = DateTime.Now.AddHours(-1);

        try
        {
            var logFiles = Directory.GetFiles(directory, pattern, SearchOption.TopDirectoryOnly);

            foreach (var logFile in logFiles)
            {
                try
                {
                    var fileInfo = new FileInfo(logFile);
                    
                    // Only delete files created in the last hour
                    if (fileInfo.LastWriteTime > cutoffTime)
                    {
                        File.Delete(logFile);
                        deletedCount++;
                        Debug.WriteLine($"Cleaned up log file: {logFile}");
                    }
                }
                catch (Exception ex)
                {
                    Debug.WriteLine($"Failed to delete log file {logFile}: {ex.Message}");
                }
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Error enumerating log files: {ex.Message}");
        }

        return deletedCount;
    }

    /// <summary>
    /// Shows the appropriate completion message based on account creation status.
    /// </summary>
    private void ShowImportCompletionMessage(string targetUsername)
    {
        if (_createdAccountUsername == null ||
            !_createdAccountUsername.Equals(targetUsername, StringComparison.OrdinalIgnoreCase))
        {
            _dialogService.ShowInfo($"Profile imported successfully to user '{targetUsername}'.");
            return;
        }

        if (RemovePasswordAfterImport)
        {
            ShowPasswordRemovalInstructions(targetUsername);
        }
        else if (!SetCustomPassword)
        {
            ShowRandomPasswordWarning(targetUsername);
        }

        // Clear stored account info
        _createdAccountPassword = null;
        _createdAccountUsername = null;
    }

    /// <summary>
    /// Shows instructions for removing the temporary password.
    /// </summary>
    private void ShowPasswordRemovalInstructions(string targetUsername)
    {
        _dialogService.ShowInfo(
            $"Profile imported successfully to user '{targetUsername}'.\n\n" +
            $"⚠️ Account Password:\n" +
            $"A temporary password was set during account creation.\n\n" +
            $"To remove the password (allow login without password):\n" +
            $"1. Press Win+R and type: control userpasswords2\n" +
            $"2. Select '{targetUsername}'\n" +
            $"3. Click 'Reset Password'\n" +
            $"4. Leave both fields empty and click OK\n\n" +
            $"Or use Command Prompt (as Admin):\n" +
            $"net user {targetUsername} \"\"",
            "Import Complete - Password Info");
    }

    /// <summary>
    /// Shows warning about randomly generated password.
    /// </summary>
    private void ShowRandomPasswordWarning(string targetUsername)
    {
        _dialogService.ShowInfo(
            $"Profile imported successfully to user '{targetUsername}'.\n\n" +
            $"⚠️ IMPORTANT:\n" +
            $"A temporary password was set for security.\n" +
            $"Use 'Computer Management → Local Users and Groups → Users'\n" +
            $"to reset the password to your preference.",
            "Import Complete");
    }
}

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
using Microsoft.Win32;

namespace OpenWizz.UI.ViewModels;

public partial class ImportViewModel
{
    /// <summary>
    /// Cleans up log files that may have been created on the Desktop during import.
    /// Also removes migration report files and desktop.ini that should not appear.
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
                "OpenWizz*.log",
                "MigrationReport*.html",
                "MigrationReport*.txt",
                "MigrationReport*.log",
                "migration_report*.*"
            ];

            int deletedCount = 0;

            foreach (var pattern in logPatterns)
            {
                deletedCount += DeleteRecentLogFiles(userDesktop, pattern);
            }

            // Remove desktop.ini if it was created during import
            deletedCount += CleanupDesktopIni(userDesktop);

            if (deletedCount > 0)
            {
                Debug.WriteLine($"Cleaned up {deletedCount} file(s) from Desktop");
            }

            // Also clean up the user profile root
            CleanupProfileRoot(targetUsername);
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Error during desktop log cleanup: {ex.Message}");
            // Non-fatal - don't show error to user
        }
    }

    /// <summary>
    /// Cleans up migration report and desktop.ini files from the user profile root.
    /// </summary>
    private static void CleanupProfileRoot(string targetUsername)
    {
        try
        {
            string usersFolder = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.UserProfile),
                "..");
            string profileRoot = Path.Combine(usersFolder, targetUsername);

            if (!Directory.Exists(profileRoot))
            {
                return;
            }

            string[] unwantedPatterns =
            [
                "MigrationReport*.html",
                "MigrationReport*.txt",
                "MigrationReport*.log",
                "migration_report*.*",
                "desktop.ini"
            ];

            foreach (var pattern in unwantedPatterns)
            {
                try
                {
                    var files = Directory.GetFiles(profileRoot, pattern, SearchOption.TopDirectoryOnly);
                    foreach (var file in files)
                    {
                        try
                        {
                            // For desktop.ini, only delete if recently modified (within last hour)
                            if (Path.GetFileName(file).Equals("desktop.ini", StringComparison.OrdinalIgnoreCase))
                            {
                                var fi = new FileInfo(file);
                                if (fi.LastWriteTime <= DateTime.Now.AddHours(-1))
                                {
                                    continue;
                                }
                            }

                            File.SetAttributes(file, FileAttributes.Normal);
                            File.Delete(file);
                            Debug.WriteLine($"Cleaned up profile root file: {file}");
                        }
                        catch (Exception ex)
                        {
                            Debug.WriteLine($"Failed to delete {file}: {ex.Message}");
                        }
                    }
                }
                catch (Exception ex)
                {
                    Debug.WriteLine($"Error enumerating {pattern}: {ex.Message}");
                }
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Error cleaning profile root: {ex.Message}");
        }
    }

    /// <summary>
    /// Removes desktop.ini files created during import from the Desktop folder.
    /// </summary>
    private static int CleanupDesktopIni(string desktopPath)
    {
        int count = 0;
        try
        {
            var desktopIni = Path.Combine(desktopPath, "desktop.ini");
            if (File.Exists(desktopIni))
            {
                var fi = new FileInfo(desktopIni);
                // Only delete if recently modified (within last hour - likely created by import)
                if (fi.LastWriteTime > DateTime.Now.AddHours(-1))
                {
                    File.SetAttributes(desktopIni, FileAttributes.Normal);
                    File.Delete(desktopIni);
                    count++;
                    Debug.WriteLine($"Cleaned up desktop.ini from: {desktopPath}");
                }
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Failed to clean up desktop.ini: {ex.Message}");
        }
        return count;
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
            _dialogService.ShowInfo(string.Format(_loc["Import.Import_SuccessMessage"], targetUsername));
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

    /// <summary>
    /// Cleans up post-import artifacts that prevent the session from being ready.
    /// Removes stale customization registry keys and leftover files that cause
    /// "paramètres personnalisés" messages on the imported profile.
    /// </summary>
    private static void CleanupPostImportArtifacts(string targetUsername)
    {
        try
        {
            // Clean up the user profile root for migration reports and desktop.ini
            CleanupProfileRoot(targetUsername);

            // Clean up stale "Personalization" / custom settings registry entries
            // These cause the "definition des parametres personnalises pour: personalisations de web platform"
            // message to appear on first login after import
            CleanupCustomizationRegistryKeys(targetUsername);
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Error during post-import artifact cleanup: {ex.Message}");
        }
    }

    /// <summary>
    /// Removes stale RunOnce and Active Setup registry entries that trigger
    /// "Personalized Settings" configuration dialogs on the imported profile.
    /// </summary>
    private static void CleanupCustomizationRegistryKeys(string targetUsername)
    {
        try
        {
            // Find the SID for this user so we can modify their registry hive
            string? userSid = GetUserSidFromUsername(targetUsername);
            if (string.IsNullOrEmpty(userSid))
            {
                Debug.WriteLine($"Could not resolve SID for {targetUsername}, skipping registry cleanup");
                return;
            }

            // Clean up Active Setup entries that trigger "Personalized Settings" on login
            // These are under HKLM\SOFTWARE\Microsoft\Active Setup\Installed Components
            try
            {
                using var baseKey = RegistryKey.OpenBaseKey(RegistryHive.LocalMachine, RegistryView.Registry64);
                using var activeSetup = baseKey.OpenSubKey(
                    @"SOFTWARE\Microsoft\Active Setup\Installed Components", writable: false);

                if (activeSetup != null)
                {
                    // Check user-specific Active Setup completion under HKU\<SID>
                    using var hku = RegistryKey.OpenBaseKey(RegistryHive.Users, RegistryView.Registry64);
                    using var userActiveSetup = hku.OpenSubKey(
                        $@"{userSid}\Software\Microsoft\Active Setup\Installed Components", writable: true);

                    if (userActiveSetup != null)
                    {
                        // Sync version stamps so Active Setup doesn't re-run on login
                        foreach (var componentId in activeSetup.GetSubKeyNames())
                        {
                            try
                            {
                                using var machineComponent = activeSetup.OpenSubKey(componentId);
                                string? machineVersion = machineComponent?.GetValue("Version") as string;

                                if (!string.IsNullOrEmpty(machineVersion))
                                {
                                    using var userComponent = userActiveSetup.CreateSubKey(componentId);
                                    string? userVersion = userComponent?.GetValue("Version") as string;

                                    if (userVersion != machineVersion)
                                    {
                                        userComponent?.SetValue("Version", machineVersion);
                                        Debug.WriteLine($"Synced Active Setup version for {componentId}: {machineVersion}");
                                    }
                                }
                            }
                            catch (Exception ex)
                            {
                                Debug.WriteLine($"Error syncing Active Setup {componentId}: {ex.Message}");
                            }
                        }
                    }
                }
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"Error cleaning Active Setup entries: {ex.Message}");
            }

            // Clean up RunOnce entries that could trigger customization on first login
            try
            {
                using var hku = RegistryKey.OpenBaseKey(RegistryHive.Users, RegistryView.Registry64);
                using var runOnce = hku.OpenSubKey(
                    $@"{userSid}\Software\Microsoft\Windows\CurrentVersion\RunOnce", writable: true);

                if (runOnce != null)
                {
                    foreach (var valueName in runOnce.GetValueNames())
                    {
                        string? command = runOnce.GetValue(valueName) as string;
                        // Remove entries related to personalization/customization setup
                        if (command != null && (
                            command.Contains("mctadmin", StringComparison.OrdinalIgnoreCase) ||
                            command.Contains("personalization", StringComparison.OrdinalIgnoreCase) ||
                            command.Contains("ActiveSetup", StringComparison.OrdinalIgnoreCase)))
                        {
                            runOnce.DeleteValue(valueName, throwOnMissingValue: false);
                            Debug.WriteLine($"Removed RunOnce entry: {valueName}");
                        }
                    }
                }
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"Error cleaning RunOnce entries: {ex.Message}");
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Error cleaning customization registry keys: {ex.Message}");
        }
    }

    /// <summary>
    /// Resolves a username to its SID string via the Windows security subsystem.
    /// </summary>
    private static string? GetUserSidFromUsername(string username)
    {
        try
        {
            var account = new System.Security.Principal.NTAccount(username);
            var sid = (System.Security.Principal.SecurityIdentifier)account.Translate(
                typeof(System.Security.Principal.SecurityIdentifier));
            return sid.Value;
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"SID resolution failed for {username}: {ex.Message}");
            return null;
        }
    }
}

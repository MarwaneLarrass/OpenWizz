// ============================================================================
// Copyright (C) 2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY, without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

namespace OpenWizz.UI.Helpers;

/// <summary>
/// Provides validation utilities for archive files and profile folders.
/// </summary>
public static class ArchiveValidationHelper
{
    /// <summary>
    /// Checks if the archive path exists (supports both files and folders).
    /// </summary>
    /// <param name="archivePath">Path to validate</param>
    /// <returns>True if the path exists as either a file or directory</returns>
    public static bool ArchiveExists(string? archivePath)
    {
        if (string.IsNullOrWhiteSpace(archivePath))
        {
            return false;
        }

        return File.Exists(archivePath) || Directory.Exists(archivePath);
    }

    /// <summary>
    /// Determines if an archive requires a password based on its extension or recovery header.
    /// </summary>
    /// <param name="archivePath">Path to the archive</param>
    /// <returns>True if the archive format typically requires a password</returns>
    public static bool IsArchiveEncrypted(string? archivePath)
    {
        if (string.IsNullOrWhiteSpace(archivePath))
        {
            return false;
        }

        string sidecarPath = archivePath + ".wzcr";

        if (File.Exists(sidecarPath))
        {
            if (!File.Exists(archivePath))
            {
                return true;
            }

            DateTime archiveWriteTime = File.GetLastWriteTimeUtc(archivePath);
            DateTime sidecarWriteTime = File.GetLastWriteTimeUtc(sidecarPath);

            if (sidecarWriteTime >= archiveWriteTime)
            {
                return true;
            }
        }

        // Fallback: older 7-zip archives without a .wzcr sidecar are also encrypted
        return archivePath.EndsWith(".7z", StringComparison.OrdinalIgnoreCase) ||
               archivePath.EndsWith(".wizz.7z", StringComparison.OrdinalIgnoreCase);
    }

    /// <summary>
    /// Validates that a folder contains profile data.
    /// </summary>
    /// <param name="folderPath">Path to the folder</param>
    /// <returns>True if the folder appears to contain profile data</returns>
    public static bool IsValidProfileFolder(string? folderPath)
    {
        if (string.IsNullOrWhiteSpace(folderPath) || !Directory.Exists(folderPath))
        {
            return false;
        }

        // Check for valid profile markers (all known manifest formats)
        return folderPath.EndsWith(".wizz", StringComparison.OrdinalIgnoreCase) ||
               File.Exists(Path.Combine(folderPath, "user_manifest.ini")) ||
               File.Exists(Path.Combine(folderPath, "user_manifest.xml")) ||
               File.Exists(Path.Combine(folderPath, "profile.json")) ||
               File.Exists(Path.Combine(folderPath, "manifest.json")) ||
               File.Exists(Path.Combine(folderPath, "metadata.xml")) ||
               File.Exists(Path.Combine(folderPath, "NTUSER.DAT"));
    }

    /// <summary>
    /// Gets the archive size in bytes. Returns 0 for directories or missing files.
    /// </summary>
    /// <param name="archivePath">Path to the archive</param>
    /// <returns>File size in bytes, or 0 if not applicable</returns>
    public static long GetArchiveSize(string? archivePath)
    {
        if (string.IsNullOrWhiteSpace(archivePath))
        {
            return 0;
        }

        try
        {
            if (File.Exists(archivePath))
            {
                return new FileInfo(archivePath).Length;
            }

            // For directories, we could calculate total size but return 0 for now
            return 0;
        }
        catch
        {
            return 0;
        }
    }

    /// <summary>
    /// Checks if an archive has a recovery key header.
    /// </summary>
    /// <param name="archivePath">Path to the archive</param>
    /// <returns>True if a .wzcr recovery key header file exists for this archive</returns>
    public static bool HasRecoveryKey(string? archivePath)
    {
        if (string.IsNullOrWhiteSpace(archivePath))
        {
            return false;
        }

        return File.Exists(archivePath + ".wzcr");
    }

    /// <summary>
    /// Validates archive format by extension.
    /// </summary>
    /// <param name="archivePath">Path to the archive</param>
    /// <returns>True if the extension indicates a supported archive format</returns>
    public static bool HasValidArchiveExtension(string? archivePath)
    {
        if (string.IsNullOrWhiteSpace(archivePath))
        {
            return false;
        }

        var lowerPath = archivePath.ToLowerInvariant();
        return lowerPath.EndsWith(".zip") ||
               lowerPath.EndsWith(".7z") ||
               lowerPath.EndsWith(".zst") ||
               lowerPath.EndsWith(".wizz.zip") ||
               lowerPath.EndsWith(".wizz.7z") ||
               lowerPath.EndsWith(".wizz.zst") ||
               lowerPath.EndsWith(".wizz");
    }
}

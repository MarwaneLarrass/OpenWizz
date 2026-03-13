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
/// Archive file settings and constants
/// All exports use .wizz.zst format (Zstandard compression)
/// </summary>
public static class ArchiveSettings
{
    /// <summary>
    /// Archive extension - always .wizz.zst (Zstandard compressed)
    /// </summary>
    public const string Extension = ".wizz.zst";

    /// <summary>
    /// File filter for open/save dialogs
    /// </summary>
    public const string FileFilter =
        "OpenWizz Profiles (*.wizz.zst)|*.wizz.zst|" +
        "All Files (*.*)|*.*";

    // Valid extensions for archive validation (export format)
    private static readonly HashSet<string> _validExtensions = new(StringComparer.OrdinalIgnoreCase)
    {
        ".zst"  // Path.GetExtension returns .zst for .wizz.zst files
    };

    // All extensions accepted as import sources (superset of export format)
    private static readonly HashSet<string> _validImportExtensions = new(StringComparer.OrdinalIgnoreCase)
    {
        ".zst",       // .wizz.zst (native format)
        ".zip",       // ZIP archive
        ".7z",        // 7-Zip archive
        ".transwiz",  // ForensIT TransWiz compatibility
    };

    /// <summary>
    /// Generates a safe export filename for a given username
    /// </summary>
    /// <param name="username">The username to include in the filename</param>
    /// <returns>A sanitized filename ending with .wizz.zst</returns>
    public static string GetExportFileName(string username)
    {
        if (string.IsNullOrWhiteSpace(username))
            return $"export{Extension}";

        // Security: Remove invalid filename characters to prevent path injection
        var invalidChars = Path.GetInvalidFileNameChars();
        var safeUsername = new string(username.Where(c => !invalidChars.Contains(c)).ToArray());

        // Handle case where username consists entirely of invalid chars
        if (string.IsNullOrEmpty(safeUsername))
            return $"export{Extension}";

        return $"{safeUsername}{Extension}";
    }

    /// <summary>
    /// Validates whether the specified path is a recognized archive format
    /// </summary>
    /// <param name="filePath">Path to validate</param>
    /// <returns>True if valid archive path, false otherwise</returns>
    public static bool IsValidArchive(string filePath)
    {
        if (string.IsNullOrWhiteSpace(filePath))
            return false;

        // Must exist as a file
        if (!File.Exists(filePath))
            return false;

        var fileName = Path.GetFileName(filePath);

        // Primary check: Must end with .wizz.zst
        if (fileName.EndsWith(Extension, StringComparison.OrdinalIgnoreCase))
            return true;

        // Secondary check: Accept raw .zst files
        var ext = Path.GetExtension(filePath);
        return _validExtensions.Contains(ext);
    }

    /// <summary>
    /// Validates whether the specified path is a valid import source.
    /// Accepts all supported import formats: compressed archives (.wizz.zst, .zst, .zip, .7z,
    /// .transwiz) and uncompressed profile folders (.wizz directory or any directory containing
    /// a known profile manifest).
    /// </summary>
    /// <param name="path">File or folder path to validate</param>
    /// <returns>True if the path is a recognised import source</returns>
    public static bool IsValidImportSource(string path)
    {
        if (string.IsNullOrWhiteSpace(path))
            return false;

        // --- File-based archives ---
        if (File.Exists(path))
        {
            var fileName = Path.GetFileName(path);

            // .wizz.zst (native export format)
            if (fileName.EndsWith(Extension, StringComparison.OrdinalIgnoreCase))
                return true;

            var ext = Path.GetExtension(path);
            return _validImportExtensions.Contains(ext);
        }

        // --- Folder-based archives ---
        if (Directory.Exists(path))
            return ArchiveValidationHelper.IsValidProfileFolder(path);

        return false;
    }
}

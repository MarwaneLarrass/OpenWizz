// ============================================================================
// ArchiveSettings.cs
// Constants and settings for archive file handling
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

using System;
using System.Collections.Generic;
using System.IO;

namespace OpenWizz.UI.Helpers
{
    /// <summary>
    /// Archive file settings and constants
    /// </summary>
    public static class ArchiveSettings
    {
        public const string Extension = ".wizz.zst";  // Always compressed with zstd
        
        /// <summary>
        /// File filter for open/save dialogs
        /// </summary>
        public const string FileFilter = 
            "OpenWizz Profiles (*.wizz.zst)|*.wizz.zst|" +
            "All Files (*.*)|*.*";
        
        private static readonly HashSet<string> ValidExtensions = new(StringComparer.OrdinalIgnoreCase) 
        { 
            ".wizz.zst", ".zst"
        };

        public static string GetExportFileName(string username) => $"{username}.wizz.zst";
        
        public static bool IsValidArchive(string filePath)
        {
            if (string.IsNullOrEmpty(filePath))
                return false;
            
            // Check if it's a file
            if (!File.Exists(filePath))
                return false;
            
            var fileName = Path.GetFileName(filePath);
            
            return fileName.EndsWith(".wizz.zst", StringComparison.OrdinalIgnoreCase) ||
                   ValidExtensions.Contains(Path.GetExtension(filePath));
        }
    }
}


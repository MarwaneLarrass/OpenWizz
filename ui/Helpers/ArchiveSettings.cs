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
        public const string Extension = ".wizz.zip";
        
        /// <summary>
        /// File filter for open/save dialogs
        /// </summary>
        public const string FileFilter = 
            "OpenWizz Archives (*.wizz.zip;*.wizz.7z)|*.wizz.zip;*.wizz.7z|" +
            "All Archives (*.zip;*.7z;*.wizz)|*.zip;*.7z;*.wizz|" +
            "All Files (*.*)|*.*";
        
        private static readonly HashSet<string> ValidExtensions = new(StringComparer.OrdinalIgnoreCase) 
        { 
            ".wizz.zip", ".wizz", ".zip", ".7z", ".wizz.7z" 
        };

        public static string GetExportFileName(string username) => $"{username}.wizz.zip";
        
        public static bool IsValidArchive(string filePath)
        {
            if (string.IsNullOrEmpty(filePath) || !File.Exists(filePath))
                return false;
            
            var fileName = Path.GetFileName(filePath);
            
            return fileName.EndsWith(".wizz.zip", StringComparison.OrdinalIgnoreCase) ||
                   fileName.EndsWith(".wizz.7z", StringComparison.OrdinalIgnoreCase) ||
                   ValidExtensions.Contains(Path.GetExtension(filePath));
        }
    }
}

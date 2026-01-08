// ============================================================================
// ArchiveMetadataHelper.cs
// Helper class for extracting and displaying archive metadata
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
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace OpenWizz.UI.Helpers
{
    /// <summary>
    /// Archive format enumeration
    /// </summary>
    public enum ArchiveFormat
    {
        Unknown,
        Zip,
        SevenZip,
        WizzZip,
        Wizz7z
    }

    /// <summary>
    /// Archive metadata information
    /// </summary>
    public class ArchiveMetadata
    {
        public string FilePath { get; set; } = string.Empty;
        public string FileName { get; set; } = string.Empty;
        public long FileSizeBytes { get; set; }
        public string FormattedSize { get; set; } = string.Empty;
        public DateTime CreatedDate { get; set; }
        public DateTime ModifiedDate { get; set; }
        public ArchiveFormat Format { get; set; } = ArchiveFormat.Unknown;
        public bool RequiresPassword { get; set; }
        public string? SourceUsername { get; set; }
        public bool IsValid { get; set; }
        public string? ErrorMessage { get; set; }

        /// <summary>
        /// Get human-readable format description
        /// </summary>
        public string FormatDescription => Format switch
        {
            ArchiveFormat.Zip => "ZIP Archive (Standard)",
            ArchiveFormat.SevenZip => "7-Zip Archive",
            ArchiveFormat.WizzZip => "OpenWizz ZIP Archive",
            ArchiveFormat.Wizz7z => "OpenWizz 7-Zip Archive (Password-Protected)",
            _ => "Unknown Format"
        };

        /// <summary>
        /// Get password requirement text
        /// </summary>
        public string PasswordRequirement => RequiresPassword 
            ? "Password Required" 
            : "No Password";

        /// <summary>
        /// Get formatted creation date
        /// </summary>
        public string FormattedCreatedDate => CreatedDate.ToString("yyyy-MM-dd HH:mm");

        /// <summary>
        /// Get formatted modified date
        /// </summary>
        public string FormattedModifiedDate => ModifiedDate.ToString("yyyy-MM-dd HH:mm");
    }

    /// <summary>
    /// Helper class for extracting archive metadata
    /// </summary>
    public static class ArchiveMetadataHelper
    {
        /// <summary>
        /// Extract metadata from an archive file
        /// </summary>
        /// <param name="archivePath">Path to the archive file</param>
        /// <returns>Archive metadata information</returns>
        public static ArchiveMetadata ExtractMetadata(string archivePath)
        {
            var metadata = new ArchiveMetadata
            {
                FilePath = archivePath,
                FileName = Path.GetFileName(archivePath),
                IsValid = false
            };

            try
            {
                // Validate file exists
                if (!File.Exists(archivePath))
                {
                    metadata.ErrorMessage = "Archive file not found";
                    return metadata;
                }

                var fileInfo = new FileInfo(archivePath);
                
                // Extract basic file information
                metadata.FileSizeBytes = fileInfo.Length;
                metadata.FormattedSize = FormatFileSize(fileInfo.Length);
                metadata.CreatedDate = fileInfo.CreationTime;
                metadata.ModifiedDate = fileInfo.LastWriteTime;

                // Detect archive format
                metadata.Format = DetectArchiveFormat(archivePath);
                
                // Determine if password is required based on format
                metadata.RequiresPassword = metadata.Format == ArchiveFormat.SevenZip || 
                                           metadata.Format == ArchiveFormat.Wizz7z;

                // Try to extract source username from filename
                metadata.SourceUsername = ExtractSourceUsername(archivePath);

                metadata.IsValid = true;
            }
            catch (Exception ex)
            {
                metadata.ErrorMessage = $"Error reading archive: {ex.Message}";
                metadata.IsValid = false;
            }

            return metadata;
        }

        /// <summary>
        /// Detect the archive format from file extension
        /// </summary>
        private static ArchiveFormat DetectArchiveFormat(string filePath)
        {
            var fileName = Path.GetFileName(filePath).ToLowerInvariant();

            if (fileName.EndsWith(".wizz.7z"))
                return ArchiveFormat.Wizz7z;
            
            if (fileName.EndsWith(".wizz.zip") || fileName.EndsWith(".wizz"))
                return ArchiveFormat.WizzZip;
            
            if (fileName.EndsWith(".7z"))
                return ArchiveFormat.SevenZip;
            
            if (fileName.EndsWith(".zip"))
                return ArchiveFormat.Zip;

            return ArchiveFormat.Unknown;
        }

        /// <summary>
        /// Extract source username from archive filename
        /// Assumes format: "Username.wizz.zip" or "Username.wizz.7z"
        /// </summary>
        private static string? ExtractSourceUsername(string filePath)
        {
            try
            {
                var fileName = Path.GetFileNameWithoutExtension(filePath);
                
                // Handle .wizz.zip or .wizz.7z
                if (fileName.EndsWith(".wizz", StringComparison.OrdinalIgnoreCase))
                {
                    fileName = Path.GetFileNameWithoutExtension(fileName);
                }
                
                // If there's still an extension, remove it
                if (fileName.Contains('.'))
                {
                    var parts = fileName.Split('.');
                    fileName = parts[0];
                }

                // Validate username format (basic check)
                if (!string.IsNullOrWhiteSpace(fileName) && 
                    fileName.Length <= 20 && 
                    !fileName.Any(c => Path.GetInvalidFileNameChars().Contains(c)))
                {
                    return fileName;
                }
            }
            catch
            {
                // Ignore errors in username extraction
            }

            return null;
        }

        /// <summary>
        /// Format file size to human-readable string
        /// </summary>
        private static string FormatFileSize(long bytes)
        {
            const long KB = 1024;
            const long MB = KB * 1024;
            const long GB = MB * 1024;
            const long TB = GB * 1024;

            return bytes switch
            {
                >= TB => $"{bytes / (double)TB:F2} TB",
                >= GB => $"{bytes / (double)GB:F1} GB",
                >= MB => $"{bytes / (double)MB:F0} MB",
                >= KB => $"{bytes / (double)KB:F0} KB",
                _ => $"{bytes} bytes"
            };
        }

        /// <summary>
        /// Validate if a file is a supported archive format
        /// </summary>
        /// <param name="filePath">Path to validate</param>
        /// <returns>True if supported archive format</returns>
        public static bool IsValidArchive(string filePath)
        {
            if (string.IsNullOrWhiteSpace(filePath) || !File.Exists(filePath))
                return false;

            var format = DetectArchiveFormat(filePath);
            return format != ArchiveFormat.Unknown;
        }

        /// <summary>
        /// Get list of supported archive extensions
        /// </summary>
        public static string[] GetSupportedExtensions()
        {
            return new[]
            {
                ".wizz.zip",
                ".wizz.7z",
                ".wizz",
                ".zip",
                ".7z"
            };
        }

        /// <summary>
        /// Generate default archive filename for a username
        /// </summary>
        /// <param name="username">Username to create archive for</param>
        /// <param name="usePasswordProtection">Whether to use password protection (7z format)</param>
        /// <returns>Suggested filename</returns>
        public static string GenerateArchiveFilename(string username, bool usePasswordProtection = false)
        {
            var sanitizedUsername = SanitizeFilename(username);
            var extension = usePasswordProtection ? ".wizz.7z" : ".wizz.zip";
            return $"{sanitizedUsername}{extension}";
        }

        /// <summary>
        /// Sanitize a username for use in filename
        /// </summary>
        private static string SanitizeFilename(string filename)
        {
            var invalidChars = Path.GetInvalidFileNameChars();
            return new string(filename
                .Where(c => !invalidChars.Contains(c))
                .ToArray());
        }

        /// <summary>
        /// Estimate compression ratio based on archive type and size
        /// </summary>
        /// <param name="originalSize">Original uncompressed size</param>
        /// <param name="format">Archive format</param>
        /// <returns>Estimated compressed size</returns>
        public static long EstimateCompressedSize(long originalSize, ArchiveFormat format)
        {
            // Rough compression ratio estimates
            double compressionRatio = format switch
            {
                ArchiveFormat.SevenZip => 0.4,      // Better compression
                ArchiveFormat.Wizz7z => 0.4,
                ArchiveFormat.Zip => 0.6,           // Standard compression
                ArchiveFormat.WizzZip => 0.6,
                _ => 0.7                            // Conservative estimate
            };

            return (long)(originalSize * compressionRatio);
        }

        /// <summary>
        /// Check if archive appears to be password-protected (7z format check)
        /// </summary>
        /// <param name="archivePath">Path to archive</param>
        /// <returns>True if likely password-protected</returns>
        public static bool LikelyPasswordProtected(string archivePath)
        {
            var format = DetectArchiveFormat(archivePath);
            return format == ArchiveFormat.SevenZip || format == ArchiveFormat.Wizz7z;
        }
    }
}

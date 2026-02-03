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

namespace OpenWizz.UI.Helpers;

/// <summary>
/// Helper class for compression settings in UI
/// All exports produce .wizz.zst files using Facebook's Zstandard compression.
/// Compression level 0 means "store only" (no compression) but still uses zstd container.
/// </summary>
public static class CompressionSettingsHelper
{
    /// <summary>
    /// Check if compression settings should be shown in UI
    /// Always true - compression level selection is always available
    /// </summary>
    public static bool ShouldShowCompressionSettings()
    {
        return true;
    }
    
    /// <summary>
    /// Get recommended compression setting based on availability
    /// Default to enabled since zstd is required for all operations
    /// </summary>
    public static bool GetDefaultCompressionEnabled()
    {
        return true;
    }
    
    /// <summary>
    /// Check if zstd compression can be used.
    /// Always returns true since zstd is a required library installed by default.
    /// </summary>
    public static bool CanUseZstdCompression()
    {
        return true;
    }
    
    /// <summary>
    /// Get user-friendly message about compression status.
    /// </summary>
    public static string GetCompressionStatusMessage()
    {
        return "Zstd compression ready. Select compression level to balance speed vs file size.";
    }
    
    /// <summary>
    /// Get the appropriate file extension
    /// Always returns .wizz.zst since all exports use zstd format
    /// </summary>
    public static string GetFileExtension(bool compressionEnabled, bool useZstd)
    {
        // Always use .wizz.zst - zstd is the only supported format
        return ArchiveSettings.Extension;
    }
    
    /// <summary>
    /// Get display name for export format
    /// </summary>
    public static string GetFormatDisplayName(bool compressionEnabled, bool useZstd)
    {
        return compressionEnabled 
            ? "Compressed Profile (.wizz.zst)" 
            : "Profile Archive (.wizz.zst - store mode)";
    }
}

// ============================================================================
// CompressionSettingsHelper.cs
// Helper for managing compression UI settings
//
// Purpose:
// - Determine if compression UI should be visible
// - Provide default compression settings based on zstd availability
//
// Copyright (c) 2025 - OpenWizz
// ============================================================================

using System;

namespace OpenWizz.UI.Helpers;

/// <summary>
/// Helper class for compression settings in UI
/// </summary>
public static class CompressionSettingsHelper
{
    /// <summary>
    /// Check if compression settings should be shown in UI
    /// </summary>
    public static bool ShouldShowCompressionSettings()
    {
        return Services.ZstdLibraryManager.IsCompressionAvailable();
    }
    
    /// <summary>
    /// Get recommended compression setting based on availability
    /// </summary>
    public static bool GetDefaultCompressionEnabled()
    {
        // Default to no compression unless zstd is available
        return false;
    }
    
    /// <summary>
    /// Check if zstd compression can be used
    /// </summary>
    public static bool CanUseZstdCompression()
    {
        return Services.ZstdLibraryManager.IsZstdAvailable();
    }
    
    /// <summary>
    /// Get user-friendly message about compression status
    /// </summary>
    public static string GetCompressionStatusMessage()
    {
        if (CanUseZstdCompression())
        {
            return "Zstd compression is available. Enable compression to reduce profile size by up to 60%.";
        }
        return "Compression is disabled. Install zstd library to enable compression.";
    }
    
    /// <summary>
    /// Get the appropriate file extension based on compression settings
    /// </summary>
    public static string GetFileExtension(bool compressionEnabled, bool useZstd)
    {
        if (compressionEnabled && useZstd && CanUseZstdCompression())
        {
            return ArchiveSettings.ZstdExtension;  // .wizz.zst
        }
        return ArchiveSettings.Extension;  // .wizz (folder)
    }
    
    /// <summary>
    /// Get display name for export format
    /// </summary>
    public static string GetFormatDisplayName(bool compressionEnabled, bool useZstd)
    {
        if (compressionEnabled && useZstd && CanUseZstdCompression())
        {
            return "Compressed Profile (.wizz.zst)";
        }
        return "Profile Folder (.wizz)";
    }
}

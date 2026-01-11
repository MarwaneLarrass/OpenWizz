// ============================================================================
// Compression.hpp
// Compression/decompression module for MigrationTool
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <cstdint>

namespace MigrationTool {

    // =========================================================================
    // Enumerations
    // =========================================================================

    /// <summary>
    /// Supported archive format
    /// </summary>
    enum class OwCompressionFormat {
        Zip,        // ZIP format (via tar.exe)
        SevenZip,   // 7-Zip format (extensible)
        TarGz       // TAR.GZ format
    };

    // =========================================================================
    // Structures
    // =========================================================================

    /// <summary>
    /// Result of a compression/decompression operation
    /// </summary>
    struct CompressionResult {
        bool success;               // Operation success
        uint64_t inputBytes;        // Input bytes (before compression)
        uint64_t outputBytes;       // Output bytes (after compression)
        std::wstring message;       // Detailed message
    };

    /// <summary>
    /// Compression options
    /// </summary>
    struct CompressionOptions {
        OwCompressionFormat format;  // Archive format
        int level;                   // Compression level (0-9)
        bool solidArchive;           // Solid archive (7-Zip)
        bool verbose;                // Verbose mode
        bool dryRun;                 // Simulation mode
        std::wstring password;       // Password for archive encryption (empty = no password)

        // Default constructor
        CompressionOptions()
            : format(OwCompressionFormat::Zip),
              level(6),
              solidArchive(false),
              verbose(false),
              dryRun(false),
              password(L"") {
        }
    };

    // =========================================================================
    // Public Functions
    // =========================================================================

    /// <summary>
    /// Create an archive from a list of source paths
    /// </summary>
    /// <param name="sourcePaths">List of source paths (files/folders)</param>
    /// <param name="archivePath">Destination archive path</param>
    /// <param name="options">Compression options</param>
    /// <returns>Operation result</returns>
    CompressionResult CreateArchive(
        const std::vector<std::wstring>& sourcePaths,
        const std::wstring& archivePath,
        const CompressionOptions& options);

    /// <summary>
    /// Extract an archive to a destination folder
    /// </summary>
    /// <param name="archivePath">Archive path to extract</param>
    /// <param name="destinationFolder">Destination folder</param>
    /// <param name="options">Extraction options</param>
    /// <returns>Operation result</returns>
    CompressionResult ExtractArchive(
        const std::wstring& archivePath,
        const std::wstring& destinationFolder,
        const CompressionOptions& options);

} // namespace MigrationTool
// ============================================================================
// Compression.hpp
// Compression/decompression module for MigrationTool
// Enhanced with encryption and integrity verification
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
        TarGz,      // TAR.GZ format
        WizzSecure  // NEW: OpenWizz secure format (AES-256-GCM)
    };

    // =========================================================================
    // Structures
    // =========================================================================

    /// <summary>
    /// Result of a compression/decompression operation
    /// </summary>
    struct CompressionResult {
        bool success = false;           // Operation success
        uint64_t inputBytes = 0;        // Input bytes (before compression)
        uint64_t outputBytes = 0;       // Output bytes (after compression)
        std::wstring message;           // Detailed message
        
        // NEW: Security-related fields
        bool encrypted = false;         // Was encryption applied
        bool integrityVerified = false; // Was integrity verification done
        std::wstring recoveryKey;       // Recovery key if generated
        std::wstring manifestPath;      // Path to integrity manifest
    };

    /// <summary>
    /// Security options for compression
    /// </summary>
    struct SecurityOptions {
        // Encryption
        bool enableEncryption = false;      // Enable AES-256-GCM encryption
        std::wstring password;              // User password for encryption
        bool generateRecoveryKey = false;   // Generate recovery key
        
        // Integrity
        bool enableIntegrity = true;        // Generate integrity manifest
        bool verifyAfterWrite = true;       // Verify archive after creation
        bool useMerkleTree = true;          // Use Merkle tree for large files
        
        // Privacy/Sanitization
        bool enableSanitization = false;    // Apply sanitization filter
        bool excludeTempFiles = true;       // Exclude temp/cache
        bool excludeBrowserCache = true;    // Exclude browser cache
        bool excludeSensitiveData = false;  // Exclude cookies/passwords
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
        
        // NEW: Security options
        SecurityOptions security;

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

    // =========================================================================
    // NEW: Secure Archive Functions
    // =========================================================================

    /// <summary>
    /// Create a secure archive with encryption and integrity verification
    /// </summary>
    /// <param name="sourcePaths">Source paths to archive</param>
    /// <param name="archivePath">Output archive path (.wizz.7z)</param>
    /// <param name="options">Compression options with security settings</param>
    /// <returns>Result with recovery key if generated</returns>
    CompressionResult CreateSecureArchive(
        const std::vector<std::wstring>& sourcePaths,
        const std::wstring& archivePath,
        const CompressionOptions& options);

    /// <summary>
    /// Extract a secure archive with integrity verification
    /// </summary>
    /// <param name="archivePath">Encrypted archive path</param>
    /// <param name="destinationFolder">Destination folder</param>
    /// <param name="passwordOrRecoveryKey">Password or recovery key</param>
    /// <param name="isRecoveryKey">True if using recovery key</param>
    /// <returns>Result with verification status</returns>
    CompressionResult ExtractSecureArchive(
        const std::wstring& archivePath,
        const std::wstring& destinationFolder,
        const std::wstring& passwordOrRecoveryKey,
        bool isRecoveryKey = false);

    /// <summary>
    /// Verify archive integrity without extraction
    /// </summary>
    /// <param name="archivePath">Archive to verify</param>
    /// <returns>Result with verification details</returns>
    CompressionResult VerifyArchiveIntegrity(const std::wstring& archivePath);

    /// <summary>
    /// Check if archive requires password
    /// </summary>
    bool IsArchiveEncrypted(const std::wstring& archivePath);

    /// <summary>
    /// Check if archive has recovery key
    /// </summary>
    bool HasRecoveryKey(const std::wstring& archivePath);

} // namespace MigrationTool
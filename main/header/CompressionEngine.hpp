// ============================================================================
// CompressionEngine.hpp
// Native compression integration for maximum performance
//
// Purpose:
// - High-performance archive creation and extraction
// - Multi-threaded compression with 7-Zip or Zstd
// - AES-256 encryption support
// - Progress tracking for large archives
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include "Common.hpp"
#include "ZstdStream.hpp"
#include <string>
#include <vector>
#include <functional>
#include <atomic>
#include <optional>
#include <span>

namespace MigrationTool {

// ============================================================================
// Compression Levels
// ============================================================================

enum class CompressionLevel {
    None = 0,       // Store only (no compression)
    Fastest = 1,    // Fastest compression
    Fast = 3,       // Fast compression
    Normal = 5,     // Normal compression (default)
    Maximum = 7,    // Maximum compression
    Ultra = 9       // Ultra compression (slowest)
};

// ============================================================================
// Compression Methods
// ============================================================================

enum class CompressionMethod {
    LZMA2,          // Default, best compression ratio (7-Zip)
    LZMA,           // Legacy LZMA (7-Zip)
    Zstd,           // Zstandard - fast with good ratio (RECOMMENDED)
    ZstdMulti,      // Zstd with multi-threaded block compression
    PPMd,           // Good for text files
    BZip2,          // Good compatibility
    Deflate         // ZIP compatible
};

// ============================================================================
// Archive Format
// ============================================================================

enum class ArchiveFormat {
    SevenZip,       // .7z (recommended for 7-Zip)
    Zip,            // .zip (compatibility)
    Tar,            // .tar (Unix)
    Wim,            // .wim (Windows Imaging)
    ZstdStream      // .zst (Zstandard stream - single file compression)
};

// ============================================================================
// Compression Progress
// ============================================================================

struct CompressionProgress {
    uint64_t totalBytes = 0;
    uint64_t processedBytes = 0;
    uint64_t filesTotal = 0;
    uint64_t filesProcessed = 0;
    std::wstring currentFile;
    int percentComplete = 0;
    double compressionRatio = 0.0;
    double speedMBps = 0.0;
};

using CompressionProgressCallback = std::function<void(const CompressionProgress&)>;

// ============================================================================
// Compression Options
// ============================================================================

struct CompressionOptions {
    CompressionLevel level = CompressionLevel::Normal;
    CompressionMethod method = CompressionMethod::LZMA2;
    ArchiveFormat format = ArchiveFormat::SevenZip;
    
    // Encryption
    std::wstring password;
    bool useAES256 = true;
    bool encryptHeaders = true;
    
    // Performance
    int threadCount = 0;  // 0 = auto-detect
    bool solidArchive = true;
    uint64_t dictionarySize = 0;  // 0 = auto
    
    // Filters
    std::vector<std::wstring> includeFilter;
    std::vector<std::wstring> excludeFilter;
    
    // Callbacks
    CompressionProgressCallback progressCallback = nullptr;
    std::atomic<bool>* cancelFlag = nullptr;
    
    // Splitting
    uint64_t volumeSize = 0;  // 0 = no splitting
};

// ============================================================================
// Extraction Options
// ============================================================================

struct ExtractionOptions {
    std::wstring password;
    bool overwriteExisting = true;
    bool preservePaths = true;
    bool preserveTimestamps = true;
    
    // Filters
    std::vector<std::wstring> includeFilter;
    std::vector<std::wstring> excludeFilter;
    
    // Callbacks
    CompressionProgressCallback progressCallback = nullptr;
    std::atomic<bool>* cancelFlag = nullptr;
};

// ============================================================================
// Archive Entry Info
// ============================================================================

struct ArchiveEntry {
    std::wstring path;
    uint64_t compressedSize = 0;
    uint64_t uncompressedSize = 0;
    bool isDirectory = false;
    FILETIME lastWriteTime{};
    bool isEncrypted = false;
};

// ============================================================================
// Compression Result
// ============================================================================

struct CompressionResult {
    bool success = false;
    uint64_t originalSize = 0;
    uint64_t compressedSize = 0;
    uint64_t filesCount = 0;
    double compressionRatio = 0.0;
    std::wstring errorMessage;
    std::wstring archivePath;
    
    [[nodiscard]] static CompressionResult Success(
        uint64_t origSize,
        uint64_t compSize,
        uint64_t files,
        const std::wstring& path) noexcept {
        CompressionResult result;
        result.success = true;
        result.originalSize = origSize;
        result.compressedSize = compSize;
        result.filesCount = files;
        result.compressionRatio = origSize > 0 
            ? (double)compSize / origSize 
            : 0.0;
        result.archivePath = path;
        return result;
    }
    
    [[nodiscard]] static CompressionResult Failed(const std::wstring& error) noexcept {
        CompressionResult result;
        result.success = false;
        result.errorMessage = error;
        return result;
    }
};

// ============================================================================
// CompressionEngine Class
// Native 7-Zip wrapper for high-performance compression
// ============================================================================

class CompressionEngine {
public:
    // ========================================================================
    // Initialization
    // ========================================================================
    
    /// <summary>
    /// Initialize 7-Zip library
    /// Must be called before using any compression functions
    /// </summary>
    [[nodiscard]] static bool Initialize();
    
    /// <summary>
    /// Cleanup 7-Zip library
    /// </summary>
    static void Shutdown();
    
    /// <summary>
    /// Check if 7-Zip is available
    /// </summary>
    [[nodiscard]] static bool IsAvailable();
    
    // ========================================================================
    // Archive Creation
    // ========================================================================
    
    /// <summary>
    /// Create archive from directory
    /// </summary>
    [[nodiscard]] static CompressionResult CreateArchiveFromDirectory(
        const std::wstring& sourcePath,
        const std::wstring& archivePath,
        const CompressionOptions& options = CompressionOptions{});
    
    /// <summary>
    /// Create archive from multiple files
    /// </summary>
    [[nodiscard]] static CompressionResult CreateArchiveFromFiles(
        const std::vector<std::wstring>& filePaths,
        const std::wstring& archivePath,
        const CompressionOptions& options = CompressionOptions{});
    
    /// <summary>
    /// Add files to existing archive
    /// </summary>
    [[nodiscard]] static CompressionResult AddToArchive(
        const std::wstring& archivePath,
        const std::vector<std::wstring>& filePaths,
        const CompressionOptions& options = CompressionOptions{});
    
    // ========================================================================
    // Archive Extraction
    // ========================================================================
    
    /// <summary>
    /// Extract entire archive to directory
    /// </summary>
    [[nodiscard]] static CompressionResult ExtractArchive(
        const std::wstring& archivePath,
        const std::wstring& destPath,
        const ExtractionOptions& options = ExtractionOptions{});
    
    /// <summary>
    /// Extract specific files from archive
    /// </summary>
    [[nodiscard]] static CompressionResult ExtractFiles(
        const std::wstring& archivePath,
        const std::vector<std::wstring>& fileNames,
        const std::wstring& destPath,
        const ExtractionOptions& options = ExtractionOptions{});
    
    /// <summary>
    /// Extract single file from archive
    /// </summary>
    [[nodiscard]] static CompressionResult ExtractFile(
        const std::wstring& archivePath,
        const std::wstring& fileName,
        const std::wstring& destPath,
        const ExtractionOptions& options = ExtractionOptions{});
    
    // ========================================================================
    // Archive Information
    // ========================================================================
    
    /// <summary>
    /// Get list of files in archive
    /// </summary>
    [[nodiscard]] static std::vector<ArchiveEntry> ListArchiveContents(
        const std::wstring& archivePath,
        const std::wstring& password = L"");
    
    /// <summary>
    /// Test archive integrity
    /// </summary>
    [[nodiscard]] static bool TestArchive(
        const std::wstring& archivePath,
        const std::wstring& password = L"");
    
    /// <summary>
    /// Get archive format from file
    /// </summary>
    [[nodiscard]] static std::optional<ArchiveFormat> DetectArchiveFormat(
        const std::wstring& archivePath);
    
    /// <summary>
    /// Check if archive is encrypted
    /// </summary>
    [[nodiscard]] static bool IsArchiveEncrypted(
        const std::wstring& archivePath);
    
    // ========================================================================
    // Utility Functions
    // ========================================================================
    
    /// <summary>
    /// Get recommended compression level for file type
    /// </summary>
    [[nodiscard]] static CompressionLevel GetRecommendedLevel(
        const std::wstring& filePath);
    
    /// <summary>
    /// Calculate optimal dictionary size for data size
    /// </summary>
    [[nodiscard]] static uint64_t CalculateOptimalDictionarySize(
        uint64_t dataSize);
    
    /// <summary>
    /// Get file extension for archive format
    /// </summary>
    [[nodiscard]] static std::wstring GetFileExtension(
        ArchiveFormat format);
    
    /// <summary>
    /// Validate password for encrypted archive
    /// </summary>
    [[nodiscard]] static bool ValidatePassword(
        const std::wstring& archivePath,
        const std::wstring& password);

private:
    // Internal implementation
    static bool s_initialized;
    static std::wstring s_errorMessage;
    
    // 7-Zip library functions (loaded dynamically)
    static void* s_7zipHandle;
    
    // Helper methods
    static bool Load7ZipLibrary();
    static void Unload7ZipLibrary();
    static std::wstring GetCompressionMethodString(CompressionMethod method);
    static std::wstring GetArchiveFormatString(ArchiveFormat format);
    
    // Zstd internal helpers
    static ZstdCompressionLevel MapToZstdLevel(CompressionLevel level);
};

// ============================================================================
// ZstdCompressor - Simplified Zstd-only compression API
// ============================================================================

class ZstdCompressor {
public:
    /// <summary>
    /// Compress a file using Zstd
    /// </summary>
    [[nodiscard]] static CompressionResult CompressFile(
        const std::wstring& inputPath,
        const std::wstring& outputPath,
        ZstdCompressionLevel level = ZstdCompressionLevel::Default,
        CompressionProgressCallback progressCallback = nullptr,
        std::atomic<bool>* cancelFlag = nullptr);
    
    /// <summary>
    /// Decompress a Zstd file
    /// </summary>
    [[nodiscard]] static CompressionResult DecompressFile(
        const std::wstring& inputPath,
        const std::wstring& outputPath,
        CompressionProgressCallback progressCallback = nullptr,
        std::atomic<bool>* cancelFlag = nullptr);
    
    /// <summary>
    /// Compress directory to Zstd blocks (multi-threaded)
    /// </summary>
    [[nodiscard]] static CompressionResult CompressDirectory(
        const std::wstring& inputDir,
        const std::wstring& outputPath,
        ZstdCompressionLevel level = ZstdCompressionLevel::Fast,
        int threadCount = 0,  // 0 = auto
        CompressionProgressCallback progressCallback = nullptr,
        std::atomic<bool>* cancelFlag = nullptr);
    
    /// <summary>
    /// Compress in-memory buffer
    /// </summary>
    [[nodiscard]] static AlignedBuffer CompressBuffer(
        std::span<const std::byte> input,
        ZstdCompressionLevel level = ZstdCompressionLevel::Default);
    
    /// <summary>
    /// Decompress in-memory buffer
    /// </summary>
    [[nodiscard]] static AlignedBuffer DecompressBuffer(
        std::span<const std::byte> input);
    
    /// <summary>
    /// Get compression ratio estimate for level
    /// </summary>
    [[nodiscard]] static double GetEstimatedRatio(ZstdCompressionLevel level);
    
    /// <summary>
    /// Get compression speed estimate (MB/s) for level
    /// </summary>
    [[nodiscard]] static double GetEstimatedSpeed(ZstdCompressionLevel level);
};

} // namespace MigrationTool

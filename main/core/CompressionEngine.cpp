// ============================================================================
// CompressionEngine.cpp
// Optional compression engine for advanced formats
//
// NOTE: This is for zstd support only. 7-Zip support has been removed.
// 
// For zstd compression (WizzSecure format):
// 1. User must download zstd library via UI
// 2. libzstd.dll should be placed in application directory
// 3. ZstdStream.cpp provides the implementation
//
// Default compression uses ZIP format via Windows built-in tar.exe
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "../header/CompressionEngine.hpp"
#include "../header/ZstdStream.hpp"
#include "../header/FileOperations.hpp"
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace MigrationTool {

// ============================================================================
// Static Members
// ============================================================================

bool CompressionEngine::s_initialized = false;
std::wstring CompressionEngine::s_errorMessage;
void* CompressionEngine::s_7zipHandle = nullptr;

// ============================================================================
// Initialization
// ============================================================================

bool CompressionEngine::Initialize()
{
    if (s_initialized)
        return true;
    
    // Check if zstd library is available (optional)
    // For now, just mark as initialized
    // Actual zstd availability will be checked when WizzSecure format is requested
    
    s_initialized = true;
    return true;
}

void CompressionEngine::Shutdown()
{
    // Zstd library is statically linked or dynamically loaded
    // No cleanup needed here
    s_initialized = false;
}

bool CompressionEngine::IsAvailable()
{
    return s_initialized;
}

// ============================================================================
// Archive Creation (Stub - requires full 7-Zip SDK)
// ============================================================================

CompressionResult CompressionEngine::CreateArchiveFromDirectory(
const std::wstring& sourcePath,
[[maybe_unused]] const std::wstring& archivePath,
[[maybe_unused]] const CompressionOptions& options)
{
    if (!s_initialized)
    {
        return CompressionResult::Failed(L"Compression engine not initialized");
    }
    
    if (!FileOperations::PathExists(sourcePath))
    {
        return CompressionResult::Failed(L"Source path does not exist");
    }
    
    // TODO: Implement zstd-based compression via ZstdStream
    // This requires zstd library to be installed
    // Use CreateSecureArchive() in Compression.cpp for WizzSecure format
    
    s_errorMessage = L"WizzSecure format requires zstd library. Use ZIP format or install zstd library from settings.";
    return CompressionResult::Failed(s_errorMessage);
}

CompressionResult CompressionEngine::CreateArchiveFromFiles(
[[maybe_unused]] const std::vector<std::wstring>& filePaths,
[[maybe_unused]] const std::wstring& archivePath,
[[maybe_unused]] const CompressionOptions& options)
{
    // TODO: Implement with zstd library for WizzSecure format
    s_errorMessage = L"WizzSecure format requires zstd library installation.";
    return CompressionResult::Failed(s_errorMessage);
}

CompressionResult CompressionEngine::AddToArchive(
[[maybe_unused]] const std::wstring& archivePath,
[[maybe_unused]] const std::vector<std::wstring>& filePaths,
[[maybe_unused]] const CompressionOptions& options)
{
    // TODO: Implement with zstd library
    s_errorMessage = L"AddToArchive not yet implemented for WizzSecure format.";
    return CompressionResult::Failed(s_errorMessage);
}

// ============================================================================
// Archive Extraction (Stub)
// ============================================================================

CompressionResult CompressionEngine::ExtractArchive(
const std::wstring& archivePath,
[[maybe_unused]] const std::wstring& destPath,
[[maybe_unused]] const ExtractionOptions& options)
{
    if (!s_initialized)
    {
        return CompressionResult::Failed(L"Compression engine not initialized");
    }
    
    if (!FileOperations::PathExists(archivePath))
    {
        return CompressionResult::Failed(L"Archive does not exist");
    }
    
    // TODO: Implement zstd extraction for WizzSecure format
    // Use ExtractSecureArchive() in Compression.cpp instead
    
    s_errorMessage = L"WizzSecure extraction requires zstd library. Use Compression.cpp ExtractSecureArchive().";
    return CompressionResult::Failed(s_errorMessage);
}

CompressionResult CompressionEngine::ExtractFiles(
[[maybe_unused]] const std::wstring& archivePath,
[[maybe_unused]] const std::vector<std::wstring>& fileNames,
[[maybe_unused]] const std::wstring& destPath,
[[maybe_unused]] const ExtractionOptions& options)
{
    // TODO: Implement with zstd library
    s_errorMessage = L"Selective extraction not yet supported for WizzSecure format.";
    return CompressionResult::Failed(s_errorMessage);
}

CompressionResult CompressionEngine::ExtractFile(
[[maybe_unused]] const std::wstring& archivePath,
[[maybe_unused]] const std::wstring& fileName,
[[maybe_unused]] const std::wstring& destPath,
[[maybe_unused]] const ExtractionOptions& options)
{
    // TODO: Implement with zstd library
    s_errorMessage = L"Single file extraction not yet supported for WizzSecure format.";
    return CompressionResult::Failed(s_errorMessage);
}

// ============================================================================
// Archive Information
// ============================================================================

std::vector<ArchiveEntry> CompressionEngine::ListArchiveContents(
[[maybe_unused]] const std::wstring& archivePath,
[[maybe_unused]] const std::wstring& password)
{
    // TODO: Implement with zstd library for WizzSecure format
    return {};
}

bool CompressionEngine::TestArchive(
[[maybe_unused]] const std::wstring& archivePath,
[[maybe_unused]] const std::wstring& password)
{
    // TODO: Implement with zstd library for WizzSecure format
    return false;
}

std::optional<ArchiveFormat> CompressionEngine::DetectArchiveFormat(
    const std::wstring& archivePath)
{
    if (!FileOperations::PathExists(archivePath))
        return std::nullopt;
    
    // Simple detection based on file extension
    fs::path path(archivePath);
    auto ext = path.extension().wstring();
    
    if (ext == L".zip")
        return ArchiveFormat::Zip;
    else if (ext == L".tar")
        return ArchiveFormat::Tar;
    else if (ext == L".wim")
        return ArchiveFormat::Wim;
    // Note: 7z support removed, WizzSecure uses custom format
    
    return std::nullopt;
}

bool CompressionEngine::IsArchiveEncrypted([[maybe_unused]] const std::wstring& archivePath)
{
    // TODO: Implement with 7-Zip SDK
    return false;
}

// ============================================================================
// Utility Functions
// ============================================================================

CompressionLevel CompressionEngine::GetRecommendedLevel(
    const std::wstring& filePath)
{
    fs::path path(filePath);
    auto ext = path.extension().wstring();
    
    // Already compressed formats
    std::vector<std::wstring> compressedExts = {
        L".zip", L".rar", L".gz", L".bz2", L".zst",
        L".jpg", L".jpeg", L".png", L".mp3", L".mp4",
        L".avi", L".mkv", L".pdf"
    };
    
    for (const auto& compExt : compressedExts)
    {
        if (ext == compExt)
            return CompressionLevel::None;
    }
    
    // Text files compress well
    std::vector<std::wstring> textExts = {
        L".txt", L".log", L".xml", L".json", L".html", L".css"
    };
    
    for (const auto& txtExt : textExts)
    {
        if (ext == txtExt)
            return CompressionLevel::Ultra;
    }
    
    // Default: normal compression
    return CompressionLevel::Normal;
}

uint64_t CompressionEngine::CalculateOptimalDictionarySize(uint64_t dataSize)
{
    // Heuristic: dictionary size should be 1/4 to 1/8 of data size
    // But capped between 1MB and 128MB
    
    uint64_t dictSize = dataSize / 8;
    
    const uint64_t MIN_DICT = 1024 * 1024;      // 1 MB
    const uint64_t MAX_DICT = 128 * 1024 * 1024; // 128 MB
    
    if (dictSize < MIN_DICT)
        dictSize = MIN_DICT;
    else if (dictSize > MAX_DICT)
        dictSize = MAX_DICT;
    
    return dictSize;
}

std::wstring CompressionEngine::GetFileExtension(ArchiveFormat format)
{
    switch (format)
    {
    case ArchiveFormat::Zip:
        return L".zip";
    case ArchiveFormat::Tar:
        return L".tar";
    case ArchiveFormat::Wim:
        return L".wim";
    default:
        return L".zip";  // Default to ZIP (7z support removed)
    }
}

bool CompressionEngine::ValidatePassword(
    [[maybe_unused]] const std::wstring& archivePath,
    [[maybe_unused]] const std::wstring& password)
{
    // TODO: Implement for WizzSecure format with zstd
    return false;
}

// ============================================================================
// Internal Helpers
// ============================================================================

bool CompressionEngine::Load7ZipLibrary()
{
    // TODO: Implement dynamic loading of 7z.dll
    // Example:
    // s_7zipHandle = LoadLibraryW(L"7z.dll");
    // if (!s_7zipHandle) return false;
    // Load function pointers...
    
    return false;
}

void CompressionEngine::Unload7ZipLibrary()
{
    if (s_7zipHandle)
    {
        // FreeLibrary(s_7zipHandle);
        s_7zipHandle = nullptr;
    }
}

std::wstring CompressionEngine::GetArchiveFormatString(ArchiveFormat format)
{
    switch (format)
    {
    case ArchiveFormat::SevenZip:
        return L"7z";
    case ArchiveFormat::Zip:
        return L"zip";
    case ArchiveFormat::Tar:
        return L"tar";
    case ArchiveFormat::Wim:
        return L"wim";
    case ArchiveFormat::ZstdStream:
        return L"zst";
    default:
        return L"7z";
    }
}

std::wstring CompressionEngine::GetCompressionMethodString(CompressionMethod method)
{
    switch (method)
    {
    case CompressionMethod::LZMA2:
        return L"LZMA2";
    case CompressionMethod::LZMA:
        return L"LZMA";
    case CompressionMethod::Zstd:
        return L"Zstd";
    case CompressionMethod::ZstdMulti:
        return L"Zstd-MT";
    case CompressionMethod::PPMd:
        return L"PPMd";
    case CompressionMethod::BZip2:
        return L"BZip2";
    case CompressionMethod::Deflate:
        return L"Deflate";
    default:
        return L"LZMA2";
    }
}

ZstdCompressionLevel CompressionEngine::MapToZstdLevel(CompressionLevel level)
{
    switch (level)
    {
    case CompressionLevel::None:
        return ZstdCompressionLevel::Fastest;
    case CompressionLevel::Fastest:
        return ZstdCompressionLevel::Fastest;
    case CompressionLevel::Fast:
        return ZstdCompressionLevel::Fast;
    case CompressionLevel::Normal:
        return ZstdCompressionLevel::Default;
    case CompressionLevel::Maximum:
        return ZstdCompressionLevel::Best;
    case CompressionLevel::Ultra:
        return ZstdCompressionLevel::Maximum;
    default:
        return ZstdCompressionLevel::Default;
    }
}

// ============================================================================
// ZstdCompressor Implementation
// ============================================================================

CompressionResult ZstdCompressor::CompressFile(
    const std::wstring& inputPath,
    const std::wstring& outputPath,
    ZstdCompressionLevel level,
    CompressionProgressCallback progressCallback,
    std::atomic<bool>* cancelFlag)
{
    ZstdStream stream;
    
    ZstdStreamOptions options;
    options.level = level;
    options.threadCount = 0;  // Auto-detect
    options.cancelFlag = cancelFlag;
    
    if (progressCallback) {
        options.progressCallback = [&progressCallback](const ZstdStreamProgress& progress) {
            CompressionProgress cp;
            cp.totalBytes = progress.bytesTotal;
            cp.processedBytes = progress.bytesProcessed;
            cp.percentComplete = progress.bytesTotal > 0 
                ? static_cast<int>((progress.bytesProcessed * 100) / progress.bytesTotal) 
                : 0;
            cp.speedMBps = progress.speedMBps;
            cp.compressionRatio = progress.compressionRatio;
            progressCallback(cp);
        };
    }
    
    if (stream.CompressFile(inputPath, outputPath, options)) {
        return CompressionResult::Success(
            stream.GetBytesIn(),
            stream.GetBytesOut(),
            1,
            outputPath);
    }
    
    return CompressionResult::Failed(stream.GetLastError());
}

CompressionResult ZstdCompressor::DecompressFile(
    const std::wstring& inputPath,
    const std::wstring& outputPath,
    CompressionProgressCallback progressCallback,
    std::atomic<bool>* cancelFlag)
{
    ZstdStream stream;
    
    ZstdStreamOptions options;
    options.cancelFlag = cancelFlag;
    
    if (progressCallback) {
        options.progressCallback = [&progressCallback](const ZstdStreamProgress& progress) {
            CompressionProgress cp;
            cp.totalBytes = progress.bytesTotal;
            cp.processedBytes = progress.bytesProcessed;
            cp.percentComplete = progress.bytesTotal > 0 
                ? static_cast<int>((progress.bytesProcessed * 100) / progress.bytesTotal) 
                : 0;
            progressCallback(cp);
        };
    }
    
    if (stream.DecompressFile(inputPath, outputPath, options)) {
        return CompressionResult::Success(
            stream.GetBytesIn(),
            stream.GetBytesOut(),
            1,
            outputPath);
    }
    
    return CompressionResult::Failed(stream.GetLastError());
}

CompressionResult ZstdCompressor::CompressDirectory(
    const std::wstring& inputDir,
    const std::wstring& outputPath,
    ZstdCompressionLevel level,
    int threadCount,
    CompressionProgressCallback progressCallback,
    std::atomic<bool>* cancelFlag)
{
    // For directory compression, we need to create a tar-like structure first
    // For now, this returns an error - full implementation would require 
    // streaming tar creation followed by Zstd compression
    
    (void)inputDir;
    (void)outputPath;
    (void)level;
    (void)threadCount;
    (void)progressCallback;
    (void)cancelFlag;
    
    return CompressionResult::Failed(
        L"Directory compression requires tar creation. Use CreateArchive with format=ZstdStream.");
}

AlignedBuffer ZstdCompressor::CompressBuffer(
    std::span<const std::byte> input,
    ZstdCompressionLevel level)
{
    return ZstdStream::Compress(input, level);
}

AlignedBuffer ZstdCompressor::DecompressBuffer(std::span<const std::byte> input)
{
    return ZstdStream::Decompress(input);
}

double ZstdCompressor::GetEstimatedRatio(ZstdCompressionLevel level)
{
    // Estimated compression ratios for typical data
    switch (level)
    {
    case ZstdCompressionLevel::Fastest:
        return 0.55;  // ~1.8x compression
    case ZstdCompressionLevel::Fast:
        return 0.45;  // ~2.2x compression
    case ZstdCompressionLevel::Default:
        return 0.35;  // ~2.9x compression
    case ZstdCompressionLevel::Better:
        return 0.30;  // ~3.3x compression
    case ZstdCompressionLevel::Best:
        return 0.28;  // ~3.6x compression
    case ZstdCompressionLevel::Ultra:
        return 0.26;  // ~3.8x compression
    case ZstdCompressionLevel::Maximum:
        return 0.25;  // ~4x compression
    default:
        return 0.35;
    }
}

double ZstdCompressor::GetEstimatedSpeed(ZstdCompressionLevel level)
{
    // Estimated compression speed in MB/s on modern hardware
    switch (level)
    {
    case ZstdCompressionLevel::Fastest:
        return 500.0;   // ~500 MB/s
    case ZstdCompressionLevel::Fast:
        return 350.0;   // ~350 MB/s
    case ZstdCompressionLevel::Default:
        return 150.0;   // ~150 MB/s
    case ZstdCompressionLevel::Better:
        return 80.0;    // ~80 MB/s
    case ZstdCompressionLevel::Best:
        return 30.0;    // ~30 MB/s
    case ZstdCompressionLevel::Ultra:
        return 10.0;    // ~10 MB/s
    case ZstdCompressionLevel::Maximum:
        return 5.0;     // ~5 MB/s
    default:
        return 150.0;
    }
}

} // namespace MigrationTool

/*
 * IMPLEMENTATION NOTES FOR FULL 7-ZIP SDK INTEGRATION:
 * 
 * 1. Download 7-Zip SDK from https://www.7-zip.org/sdk.html
 * 
 * 2. Key interfaces to implement:
 *    - IArchiveUpdateCallback: For archive creation/updates
 *    - IArchiveExtractCallback: For archive extraction
 *    - ISequentialInStream: For reading files
 *    - ISequentialOutStream: For writing files
 * 
 * 3. Required files from SDK:
 *    - 7z.dll (or link statically with 7z.lib)
 *    - CPP/7zip/Archive/7z/7zHandler.cpp
 *    - CPP/7zip/Common/*.cpp
 * 
 * 4. Example initialization:
 *    
 *    HMODULE h7z = LoadLibraryW(L"7z.dll");
 *    CreateObjectFunc createObject = 
 *        (CreateObjectFunc)GetProcAddress(h7z, "CreateObject");
 *    
 *    IOutArchive* outArchive = nullptr;
 *    createObject(&CLSID_CFormat7z, &IID_IOutArchive, (void**)&outArchive);
 * 
 * 5. The current Compression.cpp in the project uses a different approach.
 *    This CompressionEngine provides a cleaner API for future migration.
 * 
 * ZSTD INTEGRATION NOTES:
 * 
 * 1. Zstd library must be linked (zstd.lib for static, zstd.dll for dynamic)
 * 2. Zstd provides significantly faster compression than LZMA with good ratio
 * 3. Zstd level 3-6 recommended for real-time backup scenarios
 * 4. For maximum compression, use level 15-19 (slower but better ratio)
 */

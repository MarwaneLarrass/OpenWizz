// ============================================================================
// ZstdStream.cpp
// High-Performance Zstandard Compression Implementation
// OpenWizz Profile Migration Tool
//
// Features:
// - Block-based multithreaded compression using thread pool
// - Streaming compression/decompression with context pooling
// - Sector-aligned buffers for Direct I/O compatibility
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "../include/ZstdStream.hpp"
#include "../include/Logging.hpp"
#include <windows.h>
#include <algorithm>
#include <numeric>
#include <chrono>

namespace {
    // Helper function to convert const char* to std::wstring (defined here to be used throughout the file)
    static std::wstring StringToWString(const char* str) {
        if (!str) return L"";
        int len = MultiByteToWideChar(CP_UTF8, 0, str, -1, nullptr, 0);
        if (len <= 0) return L"";
        std::wstring result(len - 1, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, str, -1, result.data(), len);
        return result;
    }
}
#include <format>

// Zstd headers - these will be available when Zstd is added as dependency
// For now, we define the minimal interface needed
#ifndef ZSTD_STATIC_LINKING_ONLY
#define ZSTD_STATIC_LINKING_ONLY
#endif

// Zstd library declarations (will link against zstd.lib)
extern "C" {
    // Version
    unsigned ZSTD_versionNumber(void);
    
    // Simple API
    size_t ZSTD_compress(void* dst, size_t dstCapacity, const void* src, size_t srcSize, int compressionLevel);
    size_t ZSTD_decompress(void* dst, size_t dstCapacity, const void* src, size_t compressedSize);
    size_t ZSTD_compressBound(size_t srcSize);
    unsigned long long ZSTD_getFrameContentSize(const void* src, size_t srcSize);
    size_t ZSTD_isError(size_t code);
    const char* ZSTD_getErrorName(size_t code);
    
    // Streaming compression
    typedef struct ZSTD_CCtx_s ZSTD_CCtx;
    typedef struct ZSTD_DCtx_s ZSTD_DCtx;
    
    ZSTD_CCtx* ZSTD_createCCtx(void);
    size_t ZSTD_freeCCtx(ZSTD_CCtx* cctx);
    
    ZSTD_DCtx* ZSTD_createDCtx(void);
    size_t ZSTD_freeDCtx(ZSTD_DCtx* dctx);
    
    size_t ZSTD_compressCCtx(ZSTD_CCtx* cctx, void* dst, size_t dstCapacity, 
                             const void* src, size_t srcSize, int compressionLevel);
    size_t ZSTD_decompressDCtx(ZSTD_DCtx* dctx, void* dst, size_t dstCapacity,
                               const void* src, size_t srcSize);
    
    // Streaming types
    typedef struct {
        void* dst;
        size_t size;
        size_t pos;
    } ZSTD_outBuffer;
    
    typedef struct {
        const void* src;
        size_t size;
        size_t pos;
    } ZSTD_inBuffer;
    
    size_t ZSTD_CCtx_reset(ZSTD_CCtx* cctx, int directive);
    size_t ZSTD_CCtx_setParameter(ZSTD_CCtx* cctx, int param, int value);
    size_t ZSTD_compressStream2(ZSTD_CCtx* cctx, ZSTD_outBuffer* output, ZSTD_inBuffer* input, int endOp);
    
    size_t ZSTD_DCtx_reset(ZSTD_DCtx* dctx, int directive);
    size_t ZSTD_decompressStream(ZSTD_DCtx* dctx, ZSTD_outBuffer* output, ZSTD_inBuffer* input);
    
    // Parameters
    #define ZSTD_c_compressionLevel 100
    #define ZSTD_c_checksumFlag 201
    #define ZSTD_c_nbWorkers 400
    
    #define ZSTD_reset_session_only 1
    #define ZSTD_reset_session_and_parameters 2
    
    #define ZSTD_e_continue 0
    #define ZSTD_e_flush 1
    #define ZSTD_e_end 2
    
    #define ZSTD_CONTENTSIZE_UNKNOWN (0ULL - 1)
    #define ZSTD_CONTENTSIZE_ERROR   (0ULL - 2)
}

namespace MigrationTool {

// ============================================================================
// AlignedBuffer Implementation
// ============================================================================

AlignedBuffer::AlignedBuffer(size_t size) : m_data(nullptr), m_size(0), m_capacity(0) {
    [[maybe_unused]] bool allocated = Allocate(size);
}

AlignedBuffer::~AlignedBuffer() {
    Free();
}

AlignedBuffer::AlignedBuffer(AlignedBuffer&& other) noexcept
    : m_data(other.m_data), m_size(other.m_size), m_capacity(other.m_capacity) {
    other.m_data = nullptr;
    other.m_size = 0;
    other.m_capacity = 0;
}

AlignedBuffer& AlignedBuffer::operator=(AlignedBuffer&& other) noexcept {
    if (this != &other) {
        Free();
        m_data = other.m_data;
        m_size = other.m_size;
        m_capacity = other.m_capacity;
        other.m_data = nullptr;
        other.m_size = 0;
        other.m_capacity = 0;
    }
    return *this;
}

bool AlignedBuffer::Allocate(size_t size) {
    Free();
    
    if (size == 0) return true;
    
    // Round up to sector alignment
    m_capacity = AlignUp(size);
    
    // Use VirtualAlloc for sector-aligned memory (required for FILE_FLAG_NO_BUFFERING)
    m_data = static_cast<std::byte*>(
        VirtualAlloc(nullptr, m_capacity, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    
    if (!m_data) {
        m_capacity = 0;
        return false;
    }
    
    m_size = size;
    return true;
}

void AlignedBuffer::Free() noexcept {
    if (m_data) {
        VirtualFree(m_data, 0, MEM_RELEASE);
        m_data = nullptr;
    }
    m_size = 0;
    m_capacity = 0;
}

bool AlignedBuffer::Resize(size_t newSize) {
    if (newSize <= m_capacity) {
        m_size = newSize;
        return true;
    }
    
    // Need to reallocate
    AlignedBuffer newBuffer(newSize);
    if (!newBuffer.IsValid()) return false;
    
    // Copy existing data
    if (m_data && m_size > 0) {
        std::memcpy(newBuffer.Data(), m_data, m_size);
    }
    
    *this = std::move(newBuffer);
    return true;
}

// ============================================================================
// ZstdContextPool Implementation
// ============================================================================

ZstdContextPool& ZstdContextPool::Instance() {
    static ZstdContextPool instance;
    return instance;
}

ZstdContextPool::~ZstdContextPool() {
    Clear();
}

ZSTD_CCtx* ZstdContextPool::AcquireCompressor() {
    {
        std::lock_guard<std::mutex> lock(m_compressorMutex);
        if (!m_compressors.empty()) [[likely]] {
            ZSTD_CCtx* ctx = m_compressors.back();
            m_compressors.pop_back();
            // Reset for reuse
            ZSTD_CCtx_reset(ctx, ZSTD_reset_session_and_parameters);
            return ctx;
        }
    }
    
    // Create new context (rare cold path)
    return ZSTD_createCCtx();
}

void ZstdContextPool::ReleaseCompressor(ZSTD_CCtx* ctx) {
    if (!ctx) [[unlikely]] return;
    
    std::lock_guard<std::mutex> lock(m_compressorMutex);
    if (m_compressors.size() < MAX_POOLED) [[likely]] {
        m_compressors.push_back(ctx);
    } else {
        ZSTD_freeCCtx(ctx);
    }
}

ZSTD_DCtx* ZstdContextPool::AcquireDecompressor() {
    {
        std::lock_guard<std::mutex> lock(m_decompressorMutex);
        if (!m_decompressors.empty()) [[likely]] {
            ZSTD_DCtx* ctx = m_decompressors.back();
            m_decompressors.pop_back();
            ZSTD_DCtx_reset(ctx, ZSTD_reset_session_and_parameters);
            return ctx;
        }
    }
    
    return ZSTD_createDCtx();
}

void ZstdContextPool::ReleaseDecompressor(ZSTD_DCtx* ctx) {
    if (!ctx) [[unlikely]] return;
    
    std::lock_guard<std::mutex> lock(m_decompressorMutex);
    if (m_decompressors.size() < MAX_POOLED) [[likely]] {
        m_decompressors.push_back(ctx);
    } else {
        ZSTD_freeDCtx(ctx);
    }
}

void ZstdContextPool::Clear() {
    {
        std::lock_guard<std::mutex> lock(m_compressorMutex);
        for (auto* ctx : m_compressors) {
            ZSTD_freeCCtx(ctx);
        }
        m_compressors.clear();
    }
    
    {
        std::lock_guard<std::mutex> lock(m_decompressorMutex);
        for (auto* ctx : m_decompressors) {
            ZSTD_freeDCtx(ctx);
        }
        m_decompressors.clear();
    }
}

// ============================================================================
// ZstdStream Implementation
// ============================================================================

ZstdStream::ZstdStream() = default;

ZstdStream::~ZstdStream() {
    // Shutdown worker threads
    m_shutdownWorkers = true;
    for (auto& worker : m_workers) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    
    // Free streaming contexts if still allocated
    if (m_streamCCtx) {
        ZSTD_freeCCtx(m_streamCCtx);
        m_streamCCtx = nullptr;
    }
    if (m_streamDCtx) {
        ZSTD_freeDCtx(m_streamDCtx);
        m_streamDCtx = nullptr;
    }
}

int ZstdStream::GetZstdLevel(ZstdCompressionLevel level) const noexcept {
    switch (level) {
        case ZstdCompressionLevel::Fastest: return 1;
        case ZstdCompressionLevel::Fast: return 3;
        case ZstdCompressionLevel::Default: return 6;
        case ZstdCompressionLevel::Better: return 9;
        case ZstdCompressionLevel::Best: return 15;
        case ZstdCompressionLevel::Ultra: return 19;
        case ZstdCompressionLevel::Maximum: return 22;
        default: return 6;
    }
}

// ============================================================================
// Block-Based Parallel Compression
// ============================================================================

void ZstdStream::CompressBlockWorker(
    size_t blockIndex,
    std::span<const std::byte> blockData,
    int compressionLevel,
    std::vector<CompressedBlock>& results,
    std::mutex& resultsMutex) {
    
    // Get context from pool
    ScopedCompressor compressor;
    if (!compressor.IsValid()) {
        OwLog::Error(L"Failed to acquire compression context", L"ZstdStream");
        return;
    }
    
    // Allocate output buffer
    size_t maxSize = ZSTD_compressBound(blockData.size());
    AlignedBuffer outputBuffer(maxSize);
    if (!outputBuffer.IsValid()) {
        OwLog::Error(L"Failed to allocate compression buffer", L"ZstdStream");
        return;
    }
    
    // Compress the block
    size_t compressedSize = ZSTD_compressCCtx(
        compressor.Get(),
        outputBuffer.RawPtr(), outputBuffer.Capacity(),
        blockData.data(), blockData.size(),
        compressionLevel);
    
    if (ZSTD_isError(compressedSize)) {
        OwLog::Error(std::format(L"Compression error: {}", 
            StringToWString(ZSTD_getErrorName(compressedSize))), L"ZstdStream");
        return;
    }
    
    // Create result block
    CompressedBlock block;
    block.blockIndex = blockIndex;
    block.originalSize = blockData.size();
    block.compressedSize = compressedSize;
    
    // Check if compression was worthwhile
    if (compressedSize >= blockData.size()) {
        // Store uncompressed
        block.isCompressed = false;
        [[maybe_unused]] bool allocated = block.data.Allocate(blockData.size());
        std::memcpy(block.data.RawPtr(), blockData.data(), blockData.size());
        block.compressedSize = blockData.size();
    } else {
        block.isCompressed = true;
        block.data = std::move(outputBuffer);
        block.data.SetSize(compressedSize);
    }
    
    // Add to results
    {
        std::lock_guard<std::mutex> lock(resultsMutex);
        results.push_back(std::move(block));
    }
}

std::vector<CompressedBlock> ZstdStream::CompressBlocks(
    std::span<const std::byte> input,
    const ZstdStreamOptions& options) {
    
    std::vector<CompressedBlock> results;
    
    if (input.empty()) return results;
    
    // Determine thread count
    int threadCount = options.threadCount;
    if (threadCount <= 0) {
        threadCount = static_cast<int>(std::thread::hardware_concurrency());
        if (threadCount <= 0) threadCount = 4;
    }
    
    // Calculate blocks
    size_t blockSize = options.blockSize;
    size_t numBlocks = (input.size() + blockSize - 1) / blockSize;
    int compressionLevel = GetZstdLevel(options.level);
    
    results.reserve(numBlocks);
    std::mutex resultsMutex;
    
    // Track progress
    std::atomic<size_t> blocksProcessed{0};
    auto startTime = std::chrono::high_resolution_clock::now();
    
    // Launch worker threads
    std::vector<std::future<void>> futures;
    std::atomic<size_t> nextBlock{0};
    
    auto workerFunc = [&]() {
        while (true) {
            size_t blockIdx = nextBlock.fetch_add(1);
            if (blockIdx >= numBlocks) break;
            
            // Check cancellation
            if (options.cancelFlag && options.cancelFlag->load()) break;
            
            // Calculate block bounds
            size_t offset = blockIdx * blockSize;
            size_t thisBlockSize = std::min(blockSize, input.size() - offset);
            auto blockData = input.subspan(offset, thisBlockSize);
            
            // Compress block
            CompressBlockWorker(blockIdx, blockData, compressionLevel, results, resultsMutex);
            
            // Update progress with relaxed memory ordering for performance
            size_t processed = blocksProcessed.fetch_add(1, std::memory_order_relaxed) + 1;
            if (options.progressCallback) [[unlikely]] {
                auto now = std::chrono::high_resolution_clock::now();
                double elapsed = std::chrono::duration<double>(now - startTime).count();
                
                ZstdStreamProgress progress;
                progress.blocksProcessed = processed;
                progress.blocksTotal = numBlocks;
                progress.bytesProcessed = std::min(processed * blockSize, input.size());
                progress.bytesTotal = input.size();
                progress.speedMBps = elapsed > 0 ? (progress.bytesProcessed / (1024.0 * 1024.0)) / elapsed : 0;
                
                options.progressCallback(progress);
            }
        }
    };
    
    // Start workers
    for (int i = 0; i < threadCount; ++i) {
        futures.push_back(std::async(std::launch::async, workerFunc));
    }
    
    // Wait for completion — use get() so any worker exception is rethrown here
    for (auto& f : futures) {
        f.get();
    }

    // Sort results by block index
    std::sort(results.begin(), results.end(), 
        [](const CompressedBlock& a, const CompressedBlock& b) {
            return a.blockIndex < b.blockIndex;
        });

    // Detect silently dropped blocks: if any worker returned early without adding
    // its block, the archive would be missing data and produce a corrupt output.
    if (results.size() != numBlocks) {
        m_lastError = std::format(L"Compression failed: {}/{} blocks succeeded",
            results.size(), numBlocks);
        OwLog::Error(m_lastError, L"ZstdStream");
        results.clear(); // empty = failure signal for CompressFile
        return results;
    }

    // Update statistics
    for (const auto& block : results) {
        m_bytesIn += block.originalSize;
        m_bytesOut += block.compressedSize;
    }

    return results;
}

// ============================================================================
// File-Based Compression
// ============================================================================

bool ZstdStream::CompressFile(
    const std::wstring& inputPath,
    const std::wstring& outputPath,
    const ZstdStreamOptions& options) {

    // RAII wrapper for Win32 HANDLE
    struct ScopedHandle {
        HANDLE h = INVALID_HANDLE_VALUE;
        explicit ScopedHandle(HANDLE handle) noexcept : h(handle) {}
        ~ScopedHandle() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
        ScopedHandle(const ScopedHandle&) = delete;
        ScopedHandle& operator=(const ScopedHandle&) = delete;
        [[nodiscard]] bool IsValid() const noexcept { return h != INVALID_HANDLE_VALUE; }
        [[nodiscard]] HANDLE Get() const noexcept { return h; }
    };

    // Open input file
    ScopedHandle hInput(CreateFileW(
        inputPath.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_SEQUENTIAL_SCAN,
        nullptr));

    if (!hInput.IsValid()) {
        m_lastError = std::format(L"Failed to open input file: {}", inputPath);
        return false;
    }

    // Get file size
    LARGE_INTEGER fileSize;
    if (!GetFileSizeEx(hInput.Get(), &fileSize)) {
        m_lastError = L"Failed to get file size";
        return false;
    }

    // Create output file
    ScopedHandle hOutput(CreateFileW(
        outputPath.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr));

    if (!hOutput.IsValid()) {
        m_lastError = std::format(L"Failed to create output file: {}", outputPath);
        return false;
    }

    // Memory-map input for large files
    bool success = true;

    if (fileSize.QuadPart > 0) {
        HANDLE hMapping = CreateFileMappingW(hInput.Get(), nullptr, PAGE_READONLY, 0, 0, nullptr);
        if (hMapping) {
            void* mappedView = MapViewOfFile(hMapping, FILE_MAP_READ, 0, 0, 0);
            if (mappedView) {
                auto inputSpan = std::span<const std::byte>(
                    static_cast<const std::byte*>(mappedView),
                    static_cast<size_t>(fileSize.QuadPart));

                // Compress blocks — empty result means one or more blocks failed
                auto blocks = CompressBlocks(inputSpan, options);

                if (blocks.empty()) {
                    success = false;
                    if (m_lastError.empty()) {
                        m_lastError = L"Compression produced no output";
                    }
                } else {
                    // Write header: block count, original size
                    uint64_t header[2] = { blocks.size(), static_cast<uint64_t>(fileSize.QuadPart) };
                    DWORD written = 0;
                    if (!WriteFile(hOutput.Get(), header, sizeof(header), &written, nullptr)
                        || written != sizeof(header)) {
                        success = false;
                        m_lastError = L"Failed to write archive header";
                    }

                    // Write each block: compressed size, original size, is_compressed flag, data
                    for (const auto& block : blocks) {
                        if (!success) break;

                        uint64_t blockHeader[3] = { 
                            block.compressedSize, 
                            block.originalSize, 
                            block.isCompressed ? 1ULL : 0ULL 
                        };
                        if (!WriteFile(hOutput.Get(), blockHeader, sizeof(blockHeader), &written, nullptr)
                            || written != sizeof(blockHeader)) {
                            success = false;
                            m_lastError = L"Failed to write block header";
                            break;
                        }

                        const DWORD dataSize = static_cast<DWORD>(block.data.Size());
                        if (!WriteFile(hOutput.Get(), block.data.RawPtr(), dataSize, &written, nullptr)
                            || written != dataSize) {
                            success = false;
                            m_lastError = L"Failed to write block data";
                            break;
                        }
                    }
                }

                UnmapViewOfFile(mappedView);
            } else {
                success = false;
                m_lastError = L"Failed to map view of file";
            }
            CloseHandle(hMapping);
        } else {
            success = false;
            m_lastError = L"Failed to create file mapping";
        }
    }

    // On failure, remove the (potentially partial) output file to avoid leaving
    // a corrupt archive that might be mistaken for a valid one.
    if (!success) {
        DeleteFileW(outputPath.c_str());
    }

    // Handles are auto-closed by ScopedHandle destructors
    return success;
}

bool ZstdStream::DecompressFile(
    const std::wstring& inputPath,
    const std::wstring& outputPath,
    const ZstdStreamOptions& options) {

    // RAII wrapper for Win32 HANDLE (same as CompressFile)
    struct ScopedHandle {
        HANDLE h = INVALID_HANDLE_VALUE;
        explicit ScopedHandle(HANDLE handle) noexcept : h(handle) {}
        ~ScopedHandle() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
        ScopedHandle(const ScopedHandle&) = delete;
        ScopedHandle& operator=(const ScopedHandle&) = delete;
        [[nodiscard]] bool IsValid() const noexcept { return h != INVALID_HANDLE_VALUE; }
        [[nodiscard]] HANDLE Get() const noexcept { return h; }
    };

    // Open input file
    ScopedHandle hInput(CreateFileW(
        inputPath.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_SEQUENTIAL_SCAN,
        nullptr));

    if (!hInput.IsValid()) {
        m_lastError = std::format(L"Failed to open compressed file: {}", inputPath);
        return false;
    }

    // Read header
    uint64_t header[2];
    DWORD bytesRead;
    if (!ReadFile(hInput.Get(), header, sizeof(header), &bytesRead, nullptr) || bytesRead != sizeof(header)) {
        m_lastError = L"Failed to read file header";
        return false;
    }

    size_t blockCount = static_cast<size_t>(header[0]);
    uint64_t originalSize = header[1];

    // Sanity check header values to prevent absurd allocations
    if (blockCount > 1000000 || originalSize > static_cast<uint64_t>(1) << 40) {
        m_lastError = L"Invalid archive header: values out of range";
        return false;
    }

    // Create output file
    ScopedHandle hOutput(CreateFileW(
        outputPath.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr));

    if (!hOutput.IsValid()) {
        m_lastError = std::format(L"Failed to create output file: {}", outputPath);
        return false;
    }

    // Pre-allocate output
    LARGE_INTEGER liSize;
    liSize.QuadPart = static_cast<LONGLONG>(originalSize);
    SetFilePointerEx(hOutput.Get(), liSize, nullptr, FILE_BEGIN);
    SetEndOfFile(hOutput.Get());
    SetFilePointerEx(hOutput.Get(), {}, nullptr, FILE_BEGIN);

    bool success = true;
    ScopedDecompressor decompressor;

    if (!decompressor.IsValid()) {
        m_lastError = L"Failed to acquire decompression context";
        success = false;
    }

    // Process each block
    for (size_t i = 0; i < blockCount && success; ++i) {
        // Check cancellation
        if (options.cancelFlag && options.cancelFlag->load()) {
            m_lastError = L"Operation cancelled";
            success = false;
            break;
        }

        // Read block header
        uint64_t blockHeader[3];
        if (!ReadFile(hInput.Get(), blockHeader, sizeof(blockHeader), &bytesRead, nullptr)
            || bytesRead != sizeof(blockHeader)) {
            m_lastError = L"Failed to read block header (truncated or I/O error)";
            success = false;
            break;
        }

        size_t compressedSize = static_cast<size_t>(blockHeader[0]);
        size_t blockOriginalSize = static_cast<size_t>(blockHeader[1]);
        bool isCompressed = blockHeader[2] != 0;

        // Validate block sizes to prevent OOM
        constexpr size_t MAX_BLOCK_SIZE = 256ULL * 1024 * 1024; // 256 MB sanity limit
        if (compressedSize > MAX_BLOCK_SIZE || blockOriginalSize > MAX_BLOCK_SIZE) {
            m_lastError = std::format(L"Block {} has invalid size (compressed={}, original={})",
                i, compressedSize, blockOriginalSize);
            success = false;
            break;
        }

        // Read compressed data
        AlignedBuffer compressedData(compressedSize);
        if (!compressedData.IsValid()) {
            m_lastError = L"Failed to allocate read buffer";
            success = false;
            break;
        }

        const DWORD expectedRead = static_cast<DWORD>(compressedSize);
        if (!ReadFile(hInput.Get(), compressedData.RawPtr(), expectedRead, &bytesRead, nullptr)
            || bytesRead != expectedRead) {
            m_lastError = std::format(L"Block {} data truncated: expected {} bytes, got {}",
                i, compressedSize, bytesRead);
            success = false;
            break;
        }

        if (isCompressed) {
            // Decompress
            AlignedBuffer decompressedData(blockOriginalSize);
            if (!decompressedData.IsValid()) {
                m_lastError = L"Failed to allocate decompression buffer";
                success = false;
                break;
            }

            size_t result = ZSTD_decompressDCtx(
                decompressor.Get(),
                decompressedData.RawPtr(), blockOriginalSize,
                compressedData.RawPtr(), compressedSize);

            if (ZSTD_isError(result)) {
                m_lastError = std::format(L"Decompression error: {}", 
                    StringToWString(ZSTD_getErrorName(result)));
                success = false;
                break;
            }

            // Write decompressed data
            DWORD written = 0;
            const DWORD writeSize = static_cast<DWORD>(result);
            if (!WriteFile(hOutput.Get(), decompressedData.RawPtr(), writeSize, &written, nullptr)
                || written != writeSize) {
                m_lastError = L"Failed to write decompressed block data";
                success = false;
                break;
            }
        } else {
            // Write uncompressed data
            DWORD written = 0;
            const DWORD writeSize = static_cast<DWORD>(compressedSize);
            if (!WriteFile(hOutput.Get(), compressedData.RawPtr(), writeSize, &written, nullptr)
                || written != writeSize) {
                m_lastError = L"Failed to write uncompressed block data";
                success = false;
                break;
            }
        }

        // Progress callback
        if (options.progressCallback) {
            ZstdStreamProgress progress;
            progress.blocksProcessed = i + 1;
            progress.blocksTotal = blockCount;
            options.progressCallback(progress);
        }
    }

    // Handles auto-closed by ScopedHandle destructors

    if (!success) {
        DeleteFileW(outputPath.c_str());
    }

    return success;
}

// ============================================================================
// Streaming Compression
// ============================================================================

bool ZstdStream::BeginCompress(ZstdCompressionLevel level) {
if (m_isCompressing) {
    (void)EndCompress(std::span<std::byte>());
}
    
    m_streamCCtx = ZSTD_createCCtx();
    if (!m_streamCCtx) {
        m_lastError = L"Failed to create compression context";
        return false;
    }
    
    ZSTD_CCtx_setParameter(m_streamCCtx, ZSTD_c_compressionLevel, GetZstdLevel(level));
    ZSTD_CCtx_setParameter(m_streamCCtx, ZSTD_c_checksumFlag, 1);
    
    m_isCompressing = true;
    m_bytesIn = 0;
    m_bytesOut = 0;
    
    return true;
}

size_t ZstdStream::CompressChunk(
    std::span<const std::byte> input,
    std::span<std::byte> output,
    bool isLastChunk) {
    
    if (!m_streamCCtx || !m_isCompressing) {
        m_lastError = L"Compression not started";
        return 0;
    }
    
    ZSTD_inBuffer inBuf = { input.data(), input.size(), 0 };
    ZSTD_outBuffer outBuf = { output.data(), output.size(), 0 };
    
    size_t result = ZSTD_compressStream2(
        m_streamCCtx, 
        &outBuf, 
        &inBuf, 
        isLastChunk ? ZSTD_e_end : ZSTD_e_continue);
    
    if (ZSTD_isError(result)) {
        m_lastError = std::format(L"Streaming compression error: {}", 
            StringToWString(ZSTD_getErrorName(result)));
        return 0;
    }
    
    m_bytesIn += inBuf.pos;
    m_bytesOut += outBuf.pos;
    
    return outBuf.pos;
}

size_t ZstdStream::EndCompress(std::span<std::byte> output) {
    if (!m_streamCCtx) return 0;
    
    size_t flushed = 0;
    if (m_isCompressing && !output.empty()) {
        ZSTD_inBuffer inBuf = { nullptr, 0, 0 };
        ZSTD_outBuffer outBuf = { output.data(), output.size(), 0 };
        
        ZSTD_compressStream2(m_streamCCtx, &outBuf, &inBuf, ZSTD_e_end);
        flushed = outBuf.pos;
        m_bytesOut += flushed;
    }
    
    ZSTD_freeCCtx(m_streamCCtx);
    m_streamCCtx = nullptr;
    m_isCompressing = false;
    
    return flushed;
}

// ============================================================================
// Streaming Decompression
// ============================================================================

bool ZstdStream::BeginDecompress() {
    if (m_isDecompressing) {
        EndDecompress();
    }
    
    m_streamDCtx = ZSTD_createDCtx();
    if (!m_streamDCtx) {
        m_lastError = L"Failed to create decompression context";
        return false;
    }
    
    m_isDecompressing = true;
    return true;
}

size_t ZstdStream::DecompressChunk(
    std::span<const std::byte> input,
    std::span<std::byte> output) {
    
    if (!m_streamDCtx || !m_isDecompressing) {
        m_lastError = L"Decompression not started";
        return 0;
    }
    
    ZSTD_inBuffer inBuf = { input.data(), input.size(), 0 };
    ZSTD_outBuffer outBuf = { output.data(), output.size(), 0 };
    
    size_t result = ZSTD_decompressStream(m_streamDCtx, &outBuf, &inBuf);
    
    if (ZSTD_isError(result)) {
        m_lastError = std::format(L"Streaming decompression error: {}", 
            StringToWString(ZSTD_getErrorName(result)));
        return 0;
    }
    
    return outBuf.pos;
}

void ZstdStream::EndDecompress() {
    if (m_streamDCtx) {
        ZSTD_freeDCtx(m_streamDCtx);
        m_streamDCtx = nullptr;
    }
    m_isDecompressing = false;
}

// ============================================================================
// Single-Shot Operations
// ============================================================================

AlignedBuffer ZstdStream::Compress(
    std::span<const std::byte> input,
    ZstdCompressionLevel level) {
    
    if (input.empty()) return AlignedBuffer();
    
    size_t maxSize = ZSTD_compressBound(input.size());
    AlignedBuffer output(maxSize);
    if (!output.IsValid()) return AlignedBuffer();
    
    // Map level
    int zstdLevel;
    switch (level) {
        case ZstdCompressionLevel::Fastest: zstdLevel = 1; break;
        case ZstdCompressionLevel::Fast: zstdLevel = 3; break;
        case ZstdCompressionLevel::Default: zstdLevel = 6; break;
        case ZstdCompressionLevel::Better: zstdLevel = 9; break;
        case ZstdCompressionLevel::Best: zstdLevel = 15; break;
        case ZstdCompressionLevel::Ultra: zstdLevel = 19; break;
        case ZstdCompressionLevel::Maximum: zstdLevel = 22; break;
        default: zstdLevel = 6; break;
    }
    
    size_t compressedSize = ZSTD_compress(
        output.RawPtr(), output.Capacity(),
        input.data(), input.size(),
        zstdLevel);
    
    if (ZSTD_isError(compressedSize)) {
        return AlignedBuffer();
    }
    
    output.SetSize(compressedSize);
    return output;
}

AlignedBuffer ZstdStream::Decompress(std::span<const std::byte> input) {
    if (input.empty()) return AlignedBuffer();
    
    // Get decompressed size
    unsigned long long decompSize = ZSTD_getFrameContentSize(input.data(), input.size());
    if (decompSize == ZSTD_CONTENTSIZE_UNKNOWN || decompSize == ZSTD_CONTENTSIZE_ERROR) {
        return AlignedBuffer();
    }
    
    AlignedBuffer output(static_cast<size_t>(decompSize));
    if (!output.IsValid()) return AlignedBuffer();
    
    size_t result = ZSTD_decompress(
        output.RawPtr(), output.Capacity(),
        input.data(), input.size());
    
    if (ZSTD_isError(result)) {
        return AlignedBuffer();
    }
    
    output.SetSize(result);
    return output;
}

size_t ZstdStream::GetMaxCompressedSize(size_t inputSize) {
    return ZSTD_compressBound(inputSize);
}

size_t ZstdStream::GetDecompressedSize(std::span<const std::byte> compressed) {
    if (compressed.empty()) return 0;
    
    unsigned long long size = ZSTD_getFrameContentSize(compressed.data(), compressed.size());
    if (size == ZSTD_CONTENTSIZE_UNKNOWN || size == ZSTD_CONTENTSIZE_ERROR) {
        return 0;
    }
    return static_cast<size_t>(size);
}

} // namespace MigrationTool

// ============================================================================
// ZstdStream.hpp
// High-Performance Zstandard Compression Engine
// OpenWizz Profile Migration Tool
//
// Features:
// - Block-based multithreaded compression
// - Streaming compression/decompression
// - Memory-efficient context pooling
// - std::span<std::byte> zero-copy interface
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include "Common.hpp"
#include <span>
#include <vector>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <atomic>
#include <functional>
#include <memory>
#include <future>
#include <cstddef>

// Forward declarations for Zstd (avoid header dependency)
struct ZSTD_CCtx_s;
struct ZSTD_DCtx_s;
struct ZSTD_CDict_s;
struct ZSTD_DDict_s;

namespace MigrationTool {

// ============================================================================
// Compression Level Mapping
// ============================================================================

enum class ZstdCompressionLevel {
    Fastest = 1,        // Speed priority (-1 in Zstd)
    Fast = 3,           // Fast (level 3)
    Default = 6,        // Balanced (level 6)
    Better = 9,         // Better compression (level 9)
    Best = 15,          // High compression (level 15)
    Ultra = 19,         // Ultra compression (level 19)
    Maximum = 22        // Maximum compression (level 22)
};

// ============================================================================
// Aligned Buffer - Sector-aligned memory for Direct I/O
// ============================================================================

class AlignedBuffer {
public:
    static constexpr size_t SECTOR_SIZE = 4096;  // 4KB alignment for NVMe
    static constexpr size_t DEFAULT_BLOCK_SIZE = 1024 * 1024;  // 1MB blocks

    AlignedBuffer() noexcept : m_data(nullptr), m_size(0), m_capacity(0) {}
    explicit AlignedBuffer(size_t size);
    ~AlignedBuffer();

    // Move-only semantics
    AlignedBuffer(const AlignedBuffer&) = delete;
    AlignedBuffer& operator=(const AlignedBuffer&) = delete;
    AlignedBuffer(AlignedBuffer&& other) noexcept;
    AlignedBuffer& operator=(AlignedBuffer&& other) noexcept;

    // Allocation
    [[nodiscard]] bool Allocate(size_t size);
    void Free() noexcept;
    [[nodiscard]] bool Resize(size_t newSize);

    // Access - zero-copy views
    [[nodiscard]] std::span<std::byte> Span() noexcept {
        return { m_data, m_size };
    }
    [[nodiscard]] std::span<const std::byte> Span() const noexcept {
        return { m_data, m_size };
    }
    [[nodiscard]] std::span<std::byte> Span(size_t offset, size_t count) noexcept {
        return { m_data + offset, count };
    }

    // Raw access (for Windows API)
    [[nodiscard]] std::byte* Data() noexcept { return m_data; }
    [[nodiscard]] const std::byte* Data() const noexcept { return m_data; }
    [[nodiscard]] void* RawPtr() noexcept { return m_data; }
    [[nodiscard]] const void* RawPtr() const noexcept { return m_data; }

    // Properties
    [[nodiscard]] size_t Size() const noexcept { return m_size; }
    [[nodiscard]] size_t Capacity() const noexcept { return m_capacity; }
    [[nodiscard]] bool IsValid() const noexcept { return m_data != nullptr; }

    // Set used size (must be <= capacity)
    void SetSize(size_t size) noexcept { m_size = std::min(size, m_capacity); }

    // Helper: Round up to sector alignment (optimized with constexpr)
    [[nodiscard]] static constexpr size_t AlignUp(size_t size) noexcept {
        return (size + SECTOR_SIZE - 1) & ~(SECTOR_SIZE - 1);
    }
    
    // Helper: Check if size is aligned
    [[nodiscard]] static constexpr bool IsAligned(size_t size) noexcept {
        return (size & (SECTOR_SIZE - 1)) == 0;
    }

private:
    std::byte* m_data;
    size_t m_size;
    size_t m_capacity;
};

// ============================================================================
// Compressed Block - Result of block compression
// ============================================================================

struct CompressedBlock {
    size_t blockIndex = 0;
    AlignedBuffer data;
    size_t originalSize = 0;
    size_t compressedSize = 0;
    bool isCompressed = true;  // false if stored uncompressed

    CompressedBlock() = default;
    CompressedBlock(CompressedBlock&&) = default;
    CompressedBlock& operator=(CompressedBlock&&) = default;
};

// ============================================================================
// Compression Context Pool - Reuse Zstd contexts for efficiency
// ============================================================================

class ZstdContextPool {
public:
    static ZstdContextPool& Instance();

    // Get/return compression contexts
    [[nodiscard]] ZSTD_CCtx_s* AcquireCompressor();
    void ReleaseCompressor(ZSTD_CCtx_s* ctx);

    // Get/return decompression contexts
    [[nodiscard]] ZSTD_DCtx_s* AcquireDecompressor();
    void ReleaseDecompressor(ZSTD_DCtx_s* ctx);

    // Cleanup all pooled contexts
    void Clear();

    ~ZstdContextPool();

private:
    ZstdContextPool() = default;
    ZstdContextPool(const ZstdContextPool&) = delete;
    ZstdContextPool& operator=(const ZstdContextPool&) = delete;

    std::mutex m_compressorMutex;
    std::mutex m_decompressorMutex;
    std::vector<ZSTD_CCtx_s*> m_compressors;
    std::vector<ZSTD_DCtx_s*> m_decompressors;
    static constexpr size_t MAX_POOLED = 16;
};

// ============================================================================
// RAII Context Wrappers
// ============================================================================

class ScopedCompressor {
public:
    ScopedCompressor() : m_ctx(ZstdContextPool::Instance().AcquireCompressor()) {}
    ~ScopedCompressor() { 
        if (m_ctx) ZstdContextPool::Instance().ReleaseCompressor(m_ctx); 
    }

    ScopedCompressor(const ScopedCompressor&) = delete;
    ScopedCompressor& operator=(const ScopedCompressor&) = delete;
    ScopedCompressor(ScopedCompressor&& other) noexcept : m_ctx(other.m_ctx) { other.m_ctx = nullptr; }

    [[nodiscard]] ZSTD_CCtx_s* Get() const noexcept { return m_ctx; }
    [[nodiscard]] bool IsValid() const noexcept { return m_ctx != nullptr; }

private:
    ZSTD_CCtx_s* m_ctx;
};

class ScopedDecompressor {
public:
    ScopedDecompressor() : m_ctx(ZstdContextPool::Instance().AcquireDecompressor()) {}
    ~ScopedDecompressor() { 
        if (m_ctx) ZstdContextPool::Instance().ReleaseDecompressor(m_ctx); 
    }

    ScopedDecompressor(const ScopedDecompressor&) = delete;
    ScopedDecompressor& operator=(const ScopedDecompressor&) = delete;
    ScopedDecompressor(ScopedDecompressor&& other) noexcept : m_ctx(other.m_ctx) { other.m_ctx = nullptr; }

    [[nodiscard]] ZSTD_DCtx_s* Get() const noexcept { return m_ctx; }
    [[nodiscard]] bool IsValid() const noexcept { return m_ctx != nullptr; }

private:
    ZSTD_DCtx_s* m_ctx;
};

// ============================================================================
// ZstdStream - Multithreaded Block Compression Engine
// ============================================================================

struct ZstdStreamProgress {
    uint64_t bytesProcessed = 0;
    uint64_t bytesTotal = 0;
    uint64_t blocksProcessed = 0;
    uint64_t blocksTotal = 0;
    double compressionRatio = 0.0;
    double speedMBps = 0.0;
};

using ZstdProgressCallback = std::function<void(const ZstdStreamProgress&)>;

struct ZstdStreamOptions {
    ZstdCompressionLevel level = ZstdCompressionLevel::Default;
    size_t blockSize = 4 * 1024 * 1024;  // 4MB blocks for optimal parallelism
    int threadCount = 0;  // 0 = auto-detect
    bool enableChecksum = true;
    ZstdProgressCallback progressCallback = nullptr;
    std::atomic<bool>* cancelFlag = nullptr;
};

class ZstdStream {
public:
    ZstdStream();
    ~ZstdStream();

    // Disable copy
    ZstdStream(const ZstdStream&) = delete;
    ZstdStream& operator=(const ZstdStream&) = delete;

    // ========================================================================
    // Block-Based Compression (Parallel)
    // ========================================================================

    /// <summary>
    /// Compress data in parallel blocks
    /// Returns compressed blocks that can be written sequentially
    /// </summary>
    [[nodiscard]] std::vector<CompressedBlock> CompressBlocks(
        std::span<const std::byte> input,
        const ZstdStreamOptions& options);

    /// <summary>
    /// Compress file to file using parallel blocks
    /// </summary>
    [[nodiscard]] bool CompressFile(
        const std::wstring& inputPath,
        const std::wstring& outputPath,
        const ZstdStreamOptions& options);

    /// <summary>
    /// Decompress file from parallel block format
    /// </summary>
    [[nodiscard]] bool DecompressFile(
        const std::wstring& inputPath,
        const std::wstring& outputPath,
        const ZstdStreamOptions& options);

    // ========================================================================
    // Streaming Compression (Single-threaded, memory-efficient)
    // ========================================================================

    /// <summary>
    /// Begin streaming compression session
    /// </summary>
    [[nodiscard]] bool BeginCompress(ZstdCompressionLevel level);

    /// <summary>
    /// Compress a chunk of data (streaming)
    /// </summary>
    [[nodiscard]] size_t CompressChunk(
        std::span<const std::byte> input,
        std::span<std::byte> output,
        bool isLastChunk);

    /// <summary>
    /// End streaming compression, flush remaining data
    /// </summary>
    [[nodiscard]] size_t EndCompress(std::span<std::byte> output);

    // ========================================================================
    // Streaming Decompression
    // ========================================================================

    /// <summary>
    /// Begin streaming decompression session
    /// </summary>
    [[nodiscard]] bool BeginDecompress();

    /// <summary>
    /// Decompress a chunk of data (streaming)
    /// </summary>
    [[nodiscard]] size_t DecompressChunk(
        std::span<const std::byte> input,
        std::span<std::byte> output);

    /// <summary>
    /// End streaming decompression
    /// </summary>
    void EndDecompress();

    // ========================================================================
    // Single-Shot Operations
    // ========================================================================

    /// <summary>
    /// Compress entire buffer in one call
    /// </summary>
    [[nodiscard]] static AlignedBuffer Compress(
        std::span<const std::byte> input,
        ZstdCompressionLevel level = ZstdCompressionLevel::Default);

    /// <summary>
    /// Decompress entire buffer in one call
    /// </summary>
    [[nodiscard]] static AlignedBuffer Decompress(
        std::span<const std::byte> input);

    /// <summary>
    /// Get maximum compressed size for given input size
    /// </summary>
    [[nodiscard]] static size_t GetMaxCompressedSize(size_t inputSize);

    /// <summary>
    /// Get decompressed size from compressed frame (if available)
    /// </summary>
    [[nodiscard]] static size_t GetDecompressedSize(std::span<const std::byte> compressed);

    // ========================================================================
    // Statistics
    // ========================================================================

    [[nodiscard]] uint64_t GetBytesIn() const noexcept { return m_bytesIn; }
    [[nodiscard]] uint64_t GetBytesOut() const noexcept { return m_bytesOut; }
    [[nodiscard]] double GetCompressionRatio() const noexcept {
        return m_bytesIn > 0 ? static_cast<double>(m_bytesOut) / m_bytesIn : 0.0;
    }

    /// <summary>
    /// Get last error message
    /// </summary>
    [[nodiscard]] const std::wstring& GetLastError() const noexcept { return m_lastError; }

private:
    // Internal helpers
    void CompressBlockWorker(
        size_t blockIndex,
        std::span<const std::byte> blockData,
        int compressionLevel,
        std::vector<CompressedBlock>& results,
        std::mutex& resultsMutex);

    int GetZstdLevel(ZstdCompressionLevel level) const noexcept;

    // Streaming state
    ZSTD_CCtx_s* m_streamCCtx = nullptr;
    ZSTD_DCtx_s* m_streamDCtx = nullptr;
    bool m_isCompressing = false;
    bool m_isDecompressing = false;

    // Statistics
    std::atomic<uint64_t> m_bytesIn{0};
    std::atomic<uint64_t> m_bytesOut{0};
    std::wstring m_lastError;

    // Thread pool for block compression
    std::vector<std::thread> m_workers;
    std::atomic<bool> m_shutdownWorkers{false};
};

// ============================================================================
// Helper: View conversion utilities
// ============================================================================

inline std::span<const std::byte> AsBytes(std::string_view sv) noexcept {
    return { reinterpret_cast<const std::byte*>(sv.data()), sv.size() };
}

inline std::span<std::byte> AsWritableBytes(std::span<char> chars) noexcept {
    return { reinterpret_cast<std::byte*>(chars.data()), chars.size() };
}

inline std::string_view AsStringView(std::span<const std::byte> bytes) noexcept {
    return { reinterpret_cast<const char*>(bytes.data()), bytes.size() };
}

} // namespace MigrationTool

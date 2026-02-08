// ============================================================================
// SimdOperations.hpp
// SIMD-Optimized Operations for OpenWizz
//
// Purpose:
// - Fast memory copy with automatic CPU dispatch
// - Optimized buffer fill and comparison
// - XOR operations for encryption/decryption
// - CRC32 hardware acceleration
//
// Performance Strategy:
// - Baseline: Standard memcpy (compiler optimized for SSE2)
// - AVX2: 256-bit vector operations (32 bytes/cycle)
// - AVX-512: 512-bit vector operations (64 bytes/cycle)
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include "Common.hpp"
#include "CpuFeatures.hpp"
#include <cstdint>
#include <cstddef>
#include <span>

namespace MigrationTool {
namespace Simd {

    // =========================================================================
    // Memory Copy Operations
    // =========================================================================

    /// <summary>
    /// Fast memory copy using best available SIMD instructions.
    /// Automatically dispatches to AVX-512/AVX2/SSE2 based on CPU.
    /// </summary>
    /// <param name="dst">Destination buffer (must not overlap with src)</param>
    /// <param name="src">Source buffer</param>
    /// <param name="size">Number of bytes to copy</param>
    void FastCopy(void* dst, const void* src, size_t size);

    /// <summary>
    /// Fast memory copy optimized for large aligned buffers.
    /// Uses non-temporal stores to avoid cache pollution.
    /// Best for buffers > L3 cache size.
    /// </summary>
    void FastCopyNonTemporal(void* dst, const void* src, size_t size);

    /// <summary>
    /// Fast memory copy with progress callback for very large copies.
    /// </summary>
    /// <param name="progressCallback">Called periodically with bytes copied</param>
    void FastCopyWithProgress(void* dst, const void* src, size_t size,
                              std::function<void(size_t bytesCopied)> progressCallback);

    // =========================================================================
    // Memory Fill Operations
    // =========================================================================

    /// <summary>
    /// Fast memory fill with a single byte value.
    /// </summary>
    void FastFill(void* dst, uint8_t value, size_t size);

    /// <summary>
    /// Fast memory fill with a 32-bit pattern.
    /// </summary>
    void FastFill32(void* dst, uint32_t pattern, size_t count);

    /// <summary>
    /// Fast memory zero using best available SIMD.
    /// Equivalent to FastFill(dst, 0, size) but may be faster.
    /// </summary>
    void FastZero(void* dst, size_t size);

    // =========================================================================
    // Memory Comparison
    // =========================================================================

    /// <summary>
    /// Fast memory comparison.
    /// </summary>
    /// <returns>0 if equal, non-zero if different</returns>
    int FastCompare(const void* buf1, const void* buf2, size_t size);

    /// <summary>
    /// Checks if all bytes in buffer are zero.
    /// Optimized for sparse file detection.
    /// </summary>
    bool IsAllZeros(const void* buf, size_t size);

    // =========================================================================
    // XOR Operations (for encryption)
    // =========================================================================

    /// <summary>
    /// XOR two buffers of equal size, storing result in dst.
    /// dst = dst XOR src (in-place)
    /// </summary>
    void XorBuffers(void* dst, const void* src, size_t size);

    /// <summary>
    /// XOR buffer with a repeating key.
    /// </summary>
    void XorWithKey(void* data, size_t dataSize, const void* key, size_t keySize);

    // =========================================================================
    // CRC32 (Hardware Accelerated)
    // =========================================================================

    /// <summary>
    /// Calculate CRC32-C (Castagnoli) using hardware acceleration if available.
    /// Falls back to software implementation on older CPUs.
    /// </summary>
    /// <param name="crc">Initial CRC value (typically 0)</param>
    /// <param name="data">Data to checksum</param>
    /// <param name="size">Size in bytes</param>
    /// <returns>Updated CRC32-C value</returns>
    uint32_t Crc32c(uint32_t crc, const void* data, size_t size);

    // =========================================================================
    // Population Count (for Bloom filters, bitmap operations)
    // =========================================================================

    /// <summary>
    /// Count number of set bits in a 64-bit integer.
    /// Uses POPCNT instruction if available.
    /// </summary>
    uint32_t PopCount64(uint64_t value);

    /// <summary>
    /// Count set bits in a buffer.
    /// </summary>
    uint64_t PopCountBuffer(const void* data, size_t size);

    // =========================================================================
    // Dispatch Information
    // =========================================================================

    /// <summary>
    /// Gets the name of the implementation being used (for diagnostics).
    /// </summary>
    const wchar_t* GetImplementationName();

    /// <summary>
    /// Initializes SIMD dispatch tables. Called automatically on first use.
    /// </summary>
    void Initialize();

} // namespace Simd
} // namespace MigrationTool

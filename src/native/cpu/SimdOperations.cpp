// ============================================================================
// SimdOperations.cpp
// SIMD-Optimized Operations Implementation for OpenWizz
//
// Implementation Details:
// - Runtime dispatch based on CPU feature detection
// - AVX2/AVX-512 implementations with proper alignment handling
// - Non-temporal stores for streaming large buffers
// - Hardware CRC32 using SSE4.2 intrinsics
//
// Compiler Requirements:
// - MSVC: /arch:AVX2 NOT required (uses intrinsics with runtime check)
// - The baseline code path uses standard memcpy (SSE2 optimized by compiler)
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "../include/SimdOperations.hpp"
#include "../include/CpuFeatures.hpp"

#include <Windows.h>
#include <intrin.h>
#include <cstring>
#include <algorithm>
#include <mutex>

// SIMD intrinsics headers
#include <emmintrin.h>   // SSE2
#include <tmmintrin.h>   // SSSE3
#include <smmintrin.h>   // SSE4.1
#include <nmmintrin.h>   // SSE4.2 (CRC32)
#include <immintrin.h>   // AVX/AVX2/AVX-512

namespace MigrationTool {
namespace Simd {

    // =========================================================================
    // Function Pointer Types
    // =========================================================================

    using CopyFunc = void(*)(void*, const void*, size_t);
    using FillFunc = void(*)(void*, uint8_t, size_t);
    using ZeroFunc = void(*)(void*, size_t);  // Separate type for zero operations
    using CompareFunc = int(*)(const void*, const void*, size_t);
    using XorFunc = void(*)(void*, const void*, size_t);
    using Crc32Func = uint32_t(*)(uint32_t, const void*, size_t);
    using IsZeroFunc = bool(*)(const void*, size_t);

    // =========================================================================
    // Dispatch Table
    // =========================================================================

    struct DispatchTable {
        CopyFunc copy = nullptr;
        CopyFunc copyNT = nullptr;
        FillFunc fill = nullptr;
        ZeroFunc zero = nullptr;  // Use ZeroFunc instead of FillFunc
        CompareFunc compare = nullptr;
        XorFunc xorBuf = nullptr;
        Crc32Func crc32 = nullptr;
        IsZeroFunc isZero = nullptr;
        const wchar_t* name = L"Uninitialized";
    };

    static DispatchTable s_dispatch;
    static std::once_flag s_initFlag;

    // =========================================================================
    // Baseline Implementations (SSE2 - works on all x64 CPUs)
    // =========================================================================

    namespace Baseline {

        void Copy(void* dst, const void* src, size_t size) {
            // Use standard memcpy - compiler will use SSE2 optimizations
            std::memcpy(dst, src, size);
        }

        void CopyNonTemporal(void* dst, const void* src, size_t size) {
            // SSE2 non-temporal stores
            auto* d = static_cast<__m128i*>(dst);
            auto* s = static_cast<const __m128i*>(src);
            
            // Aligned portion (16-byte aligned)
            size_t alignedSize = size & ~size_t(63);  // Round down to 64
            size_t vectors = alignedSize / 16;
            
            for (size_t i = 0; i < vectors; i += 4) {
                __m128i v0 = _mm_loadu_si128(s + i);
                __m128i v1 = _mm_loadu_si128(s + i + 1);
                __m128i v2 = _mm_loadu_si128(s + i + 2);
                __m128i v3 = _mm_loadu_si128(s + i + 3);
                
                _mm_stream_si128(d + i, v0);
                _mm_stream_si128(d + i + 1, v1);
                _mm_stream_si128(d + i + 2, v2);
                _mm_stream_si128(d + i + 3, v3);
            }
            
            _mm_sfence();
            
            // Handle remainder with regular memcpy
            if (size > alignedSize) {
                std::memcpy(static_cast<uint8_t*>(dst) + alignedSize,
                           static_cast<const uint8_t*>(src) + alignedSize,
                           size - alignedSize);
            }
        }

        void Fill(void* dst, uint8_t value, size_t size) {
            std::memset(dst, value, size);
        }

        void Zero(void* dst, size_t size) {
            std::memset(dst, 0, size);
        }

        int Compare(const void* buf1, const void* buf2, size_t size) {
            return std::memcmp(buf1, buf2, size);
        }

        void Xor(void* dst, const void* src, size_t size) {
            auto* d = static_cast<__m128i*>(dst);
            auto* s = static_cast<const __m128i*>(src);
            
            size_t vectors = size / 16;
            for (size_t i = 0; i < vectors; ++i) {
                __m128i vd = _mm_loadu_si128(d + i);
                __m128i vs = _mm_loadu_si128(s + i);
                _mm_storeu_si128(d + i, _mm_xor_si128(vd, vs));
            }
            
            // Handle remainder
            auto* db = reinterpret_cast<uint8_t*>(d + vectors);
            auto* sb = reinterpret_cast<const uint8_t*>(s + vectors);
            size_t rem = size & 15;
            for (size_t i = 0; i < rem; ++i) {
                db[i] ^= sb[i];
            }
        }

        // Software CRC32-C table
        static uint32_t s_crc32Table[256];
        static std::once_flag s_crcTableInit;

        static void InitCrcTable() {
            // CRC32-C polynomial (Castagnoli)
            constexpr uint32_t POLY = 0x82F63B78;
            
            for (uint32_t i = 0; i < 256; ++i) {
                uint32_t crc = i;
                for (int j = 0; j < 8; ++j) {
                    crc = (crc >> 1) ^ ((crc & 1) ? POLY : 0);
                }
                s_crc32Table[i] = crc;
            }
        }

        uint32_t Crc32(uint32_t crc, const void* data, size_t size) {
            std::call_once(s_crcTableInit, InitCrcTable);
            
            auto* bytes = static_cast<const uint8_t*>(data);
            crc = ~crc;
            for (size_t i = 0; i < size; ++i) {
                crc = s_crc32Table[(crc ^ bytes[i]) & 0xFF] ^ (crc >> 8);
            }
            return ~crc;
        }

        bool IsZero(const void* buf, size_t size) {
            auto* d = static_cast<const __m128i*>(buf);
            __m128i zero = _mm_setzero_si128();
            
            size_t vectors = size / 16;
            for (size_t i = 0; i < vectors; ++i) {
                __m128i v = _mm_loadu_si128(d + i);
                if (_mm_movemask_epi8(_mm_cmpeq_epi8(v, zero)) != 0xFFFF) {
                    return false;
                }
            }
            
            auto* rem = reinterpret_cast<const uint8_t*>(d + vectors);
            size_t remSize = size & 15;
            for (size_t i = 0; i < remSize; ++i) {
                if (rem[i] != 0) return false;
            }
            
            return true;
        }
    }

    // =========================================================================
    // SSE4.2 Implementations (Hardware CRC32)
    // =========================================================================

    namespace SSE42 {

        uint32_t Crc32(uint32_t crc, const void* data, size_t size) {
            auto* bytes = static_cast<const uint8_t*>(data);
            
            // Process 8 bytes at a time on x64
            #if defined(_M_X64)
            auto* qwords = reinterpret_cast<const uint64_t*>(bytes);
            size_t count64 = size / 8;
            uint64_t crc64 = crc;
            
            for (size_t i = 0; i < count64; ++i) {
                crc64 = _mm_crc32_u64(crc64, qwords[i]);
            }
            crc = static_cast<uint32_t>(crc64);
            bytes += count64 * 8;
            size -= count64 * 8;
            #endif
            
            // Process remaining bytes
            while (size >= 4) {
                crc = _mm_crc32_u32(crc, *reinterpret_cast<const uint32_t*>(bytes));
                bytes += 4;
                size -= 4;
            }
            while (size > 0) {
                crc = _mm_crc32_u8(crc, *bytes++);
                --size;
            }
            
            return crc;
        }
    }

    // =========================================================================
    // AVX2 Implementations (256-bit SIMD)
    // =========================================================================

    namespace AVX2 {

        void Copy(void* dst, const void* src, size_t size) {
            // For small copies, use standard memcpy
            if (size < 256) {
                std::memcpy(dst, src, size);
                return;
            }

            auto* d = static_cast<uint8_t*>(dst);
            auto* s = static_cast<const uint8_t*>(src);
            
            // Handle head alignment
            size_t misalign = reinterpret_cast<uintptr_t>(d) & 31;
            if (misalign != 0) {
                size_t headSize = 32 - misalign;
                std::memcpy(d, s, headSize);
                d += headSize;
                s += headSize;
                size -= headSize;
            }
            
            // Main AVX2 loop (256 bytes per iteration = 8 × 32-byte vectors)
            while (size >= 256) {
                __m256i v0 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(s));
                __m256i v1 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(s + 32));
                __m256i v2 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(s + 64));
                __m256i v3 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(s + 96));
                __m256i v4 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(s + 128));
                __m256i v5 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(s + 160));
                __m256i v6 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(s + 192));
                __m256i v7 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(s + 224));
                
                _mm256_store_si256(reinterpret_cast<__m256i*>(d), v0);
                _mm256_store_si256(reinterpret_cast<__m256i*>(d + 32), v1);
                _mm256_store_si256(reinterpret_cast<__m256i*>(d + 64), v2);
                _mm256_store_si256(reinterpret_cast<__m256i*>(d + 96), v3);
                _mm256_store_si256(reinterpret_cast<__m256i*>(d + 128), v4);
                _mm256_store_si256(reinterpret_cast<__m256i*>(d + 160), v5);
                _mm256_store_si256(reinterpret_cast<__m256i*>(d + 192), v6);
                _mm256_store_si256(reinterpret_cast<__m256i*>(d + 224), v7);
                
                d += 256;
                s += 256;
                size -= 256;
            }
            
            // Handle tail
            if (size > 0) {
                std::memcpy(d, s, size);
            }
            
            _mm256_zeroupper();  // Avoid AVX-SSE transition penalty
        }

        void CopyNonTemporal(void* dst, const void* src, size_t size) {
            auto* d = static_cast<uint8_t*>(dst);
            auto* s = static_cast<const uint8_t*>(src);
            
            // Handle head alignment to 32 bytes
            size_t misalign = reinterpret_cast<uintptr_t>(d) & 31;
            if (misalign != 0) {
                size_t headSize = 32 - misalign;
                std::memcpy(d, s, headSize);
                d += headSize;
                s += headSize;
                size -= headSize;
            }
            
            // Main loop with non-temporal stores
            while (size >= 128) {
                __m256i v0 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(s));
                __m256i v1 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(s + 32));
                __m256i v2 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(s + 64));
                __m256i v3 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(s + 96));
                
                _mm256_stream_si256(reinterpret_cast<__m256i*>(d), v0);
                _mm256_stream_si256(reinterpret_cast<__m256i*>(d + 32), v1);
                _mm256_stream_si256(reinterpret_cast<__m256i*>(d + 64), v2);
                _mm256_stream_si256(reinterpret_cast<__m256i*>(d + 96), v3);
                
                d += 128;
                s += 128;
                size -= 128;
            }
            
            _mm_sfence();
            
            // Handle tail
            if (size > 0) {
                std::memcpy(d, s, size);
            }
            
            _mm256_zeroupper();
        }

        void Fill(void* dst, uint8_t value, size_t size) {
            auto* d = static_cast<uint8_t*>(dst);
            __m256i v = _mm256_set1_epi8(static_cast<char>(value));
            
            // Handle head alignment
            size_t misalign = reinterpret_cast<uintptr_t>(d) & 31;
            if (misalign != 0 && size >= misalign) {
                size_t headSize = 32 - misalign;
                std::memset(d, value, headSize);
                d += headSize;
                size -= headSize;
            }
            
            // Main AVX2 loop
            while (size >= 128) {
                _mm256_store_si256(reinterpret_cast<__m256i*>(d), v);
                _mm256_store_si256(reinterpret_cast<__m256i*>(d + 32), v);
                _mm256_store_si256(reinterpret_cast<__m256i*>(d + 64), v);
                _mm256_store_si256(reinterpret_cast<__m256i*>(d + 96), v);
                d += 128;
                size -= 128;
            }
            
            // Handle tail
            if (size > 0) {
                std::memset(d, value, size);
            }
            
            _mm256_zeroupper();
        }

        void Zero(void* dst, size_t size) {
            auto* d = static_cast<uint8_t*>(dst);
            __m256i zero = _mm256_setzero_si256();
            
            // Handle head alignment
            size_t misalign = reinterpret_cast<uintptr_t>(d) & 31;
            if (misalign != 0 && size >= misalign) {
                size_t headSize = 32 - misalign;
                std::memset(d, 0, headSize);
                d += headSize;
                size -= headSize;
            }
            
            // Main AVX2 loop
            while (size >= 128) {
                _mm256_store_si256(reinterpret_cast<__m256i*>(d), zero);
                _mm256_store_si256(reinterpret_cast<__m256i*>(d + 32), zero);
                _mm256_store_si256(reinterpret_cast<__m256i*>(d + 64), zero);
                _mm256_store_si256(reinterpret_cast<__m256i*>(d + 96), zero);
                d += 128;
                size -= 128;
            }
            
            // Handle tail
            if (size > 0) {
                std::memset(d, 0, size);
            }
            
            _mm256_zeroupper();
        }

        int Compare(const void* buf1, const void* buf2, size_t size) {
            auto* a = static_cast<const uint8_t*>(buf1);
            auto* b = static_cast<const uint8_t*>(buf2);
            
            // AVX2 comparison
            while (size >= 32) {
                __m256i va = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(a));
                __m256i vb = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(b));
                __m256i cmp = _mm256_cmpeq_epi8(va, vb);
                int mask = _mm256_movemask_epi8(cmp);
                
                if (mask != -1) {  // -1 = 0xFFFFFFFF = all equal
                    _mm256_zeroupper();
                    // Find first difference
                    return std::memcmp(a, b, 32);
                }
                
                a += 32;
                b += 32;
                size -= 32;
            }
            
            _mm256_zeroupper();
            
            // Handle tail
            if (size > 0) {
                return std::memcmp(a, b, size);
            }
            
            return 0;
        }

        void Xor(void* dst, const void* src, size_t size) {
            auto* d = static_cast<uint8_t*>(dst);
            auto* s = static_cast<const uint8_t*>(src);
            
            while (size >= 128) {
                __m256i d0 = _mm256_loadu_si256(reinterpret_cast<__m256i*>(d));
                __m256i d1 = _mm256_loadu_si256(reinterpret_cast<__m256i*>(d + 32));
                __m256i d2 = _mm256_loadu_si256(reinterpret_cast<__m256i*>(d + 64));
                __m256i d3 = _mm256_loadu_si256(reinterpret_cast<__m256i*>(d + 96));
                
                __m256i s0 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(s));
                __m256i s1 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(s + 32));
                __m256i s2 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(s + 64));
                __m256i s3 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(s + 96));
                
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(d), _mm256_xor_si256(d0, s0));
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(d + 32), _mm256_xor_si256(d1, s1));
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(d + 64), _mm256_xor_si256(d2, s2));
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(d + 96), _mm256_xor_si256(d3, s3));
                
                d += 128;
                s += 128;
                size -= 128;
            }
            
            _mm256_zeroupper();
            
            // Handle tail using baseline
            if (size > 0) {
                Baseline::Xor(d, s, size);
            }
        }

        bool IsZero(const void* buf, size_t size) {
            auto* d = static_cast<const uint8_t*>(buf);
            __m256i zero = _mm256_setzero_si256();
            
            while (size >= 128) {
                __m256i v0 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(d));
                __m256i v1 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(d + 32));
                __m256i v2 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(d + 64));
                __m256i v3 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(d + 96));
                
                __m256i combined = _mm256_or_si256(_mm256_or_si256(v0, v1), 
                                                   _mm256_or_si256(v2, v3));
                
                if (!_mm256_testz_si256(combined, combined)) {
                    _mm256_zeroupper();
                    return false;
                }
                
                d += 128;
                size -= 128;
            }
            
            _mm256_zeroupper();
            
            // Handle tail
            return Baseline::IsZero(d, size);
        }
    }

    // =========================================================================
    // AVX-512 Implementations (512-bit SIMD)
    // =========================================================================

    #if defined(__AVX512F__)
    namespace AVX512 {

        void Copy(void* dst, const void* src, size_t size) {
            // For small copies, use AVX2
            if (size < 512) {
                AVX2::Copy(dst, src, size);
                return;
            }

            auto* d = static_cast<uint8_t*>(dst);
            auto* s = static_cast<const uint8_t*>(src);
            
            // Handle head alignment to 64 bytes
            size_t misalign = reinterpret_cast<uintptr_t>(d) & 63;
            if (misalign != 0) {
                size_t headSize = 64 - misalign;
                std::memcpy(d, s, headSize);
                d += headSize;
                s += headSize;
                size -= headSize;
            }
            
            // Main AVX-512 loop (512 bytes per iteration = 8 × 64-byte vectors)
            while (size >= 512) {
                __m512i v0 = _mm512_loadu_si512(s);
                __m512i v1 = _mm512_loadu_si512(s + 64);
                __m512i v2 = _mm512_loadu_si512(s + 128);
                __m512i v3 = _mm512_loadu_si512(s + 192);
                __m512i v4 = _mm512_loadu_si512(s + 256);
                __m512i v5 = _mm512_loadu_si512(s + 320);
                __m512i v6 = _mm512_loadu_si512(s + 384);
                __m512i v7 = _mm512_loadu_si512(s + 448);
                
                _mm512_store_si512(d, v0);
                _mm512_store_si512(d + 64, v1);
                _mm512_store_si512(d + 128, v2);
                _mm512_store_si512(d + 192, v3);
                _mm512_store_si512(d + 256, v4);
                _mm512_store_si512(d + 320, v5);
                _mm512_store_si512(d + 384, v6);
                _mm512_store_si512(d + 448, v7);
                
                d += 512;
                s += 512;
                size -= 512;
            }
            
            // Handle tail with AVX2
            if (size > 0) {
                AVX2::Copy(d, s, size);
            }
        }

        void CopyNonTemporal(void* dst, const void* src, size_t size) {
            auto* d = static_cast<uint8_t*>(dst);
            auto* s = static_cast<const uint8_t*>(src);
            
            // Handle head alignment to 64 bytes
            size_t misalign = reinterpret_cast<uintptr_t>(d) & 63;
            if (misalign != 0) {
                size_t headSize = 64 - misalign;
                std::memcpy(d, s, headSize);
                d += headSize;
                s += headSize;
                size -= headSize;
            }
            
            // Main loop with non-temporal stores
            while (size >= 256) {
                __m512i v0 = _mm512_loadu_si512(s);
                __m512i v1 = _mm512_loadu_si512(s + 64);
                __m512i v2 = _mm512_loadu_si512(s + 128);
                __m512i v3 = _mm512_loadu_si512(s + 192);
                
                _mm512_stream_si512(reinterpret_cast<__m512i*>(d), v0);
                _mm512_stream_si512(reinterpret_cast<__m512i*>(d + 64), v1);
                _mm512_stream_si512(reinterpret_cast<__m512i*>(d + 128), v2);
                _mm512_stream_si512(reinterpret_cast<__m512i*>(d + 192), v3);
                
                d += 256;
                s += 256;
                size -= 256;
            }
            
            _mm_sfence();
            
            // Handle tail
            if (size > 0) {
                AVX2::Copy(d, s, size);
            }
        }

        // Additional AVX-512 functions follow similar patterns...
    }
    #endif

    // =========================================================================
    // Initialization and Dispatch
    // =========================================================================

    static void InitializeDispatch() {
        using namespace Cpu;
        
        auto level = GetLevel();
        
        // Always start with baseline
        s_dispatch.copy = Baseline::Copy;
        s_dispatch.copyNT = Baseline::CopyNonTemporal;
        s_dispatch.fill = Baseline::Fill;
        s_dispatch.zero = Baseline::Zero;
        s_dispatch.compare = Baseline::Compare;
        s_dispatch.xorBuf = Baseline::Xor;
        s_dispatch.crc32 = Baseline::Crc32;
        s_dispatch.isZero = Baseline::IsZero;
        s_dispatch.name = L"Baseline (SSE2)";
        
        // SSE4.2 adds hardware CRC32
        if (HasFeature(Feature::SSE42)) {
            s_dispatch.crc32 = SSE42::Crc32;
            s_dispatch.name = L"SSE4.2";
        }
        
        // AVX2 adds 256-bit operations
        if (level >= CapabilityLevel::AVX2) {
            s_dispatch.copy = AVX2::Copy;
            s_dispatch.copyNT = AVX2::CopyNonTemporal;
            s_dispatch.fill = AVX2::Fill;
            s_dispatch.zero = AVX2::Zero;
            s_dispatch.compare = AVX2::Compare;
            s_dispatch.xorBuf = AVX2::Xor;
            s_dispatch.isZero = AVX2::IsZero;
            s_dispatch.name = L"AVX2";
        }
        
        // AVX-512 adds 512-bit operations (if compiled with support)
        #if defined(__AVX512F__)
        if (level >= CapabilityLevel::AVX512) {
            s_dispatch.copy = AVX512::Copy;
            s_dispatch.copyNT = AVX512::CopyNonTemporal;
            s_dispatch.name = L"AVX-512";
        }
        #endif
    }

    void Initialize() {
        std::call_once(s_initFlag, InitializeDispatch);
    }

    // =========================================================================
    // Public API
    // =========================================================================

    void FastCopy(void* dst, const void* src, size_t size) {
        Initialize();
        s_dispatch.copy(dst, src, size);
    }

    void FastCopyNonTemporal(void* dst, const void* src, size_t size) {
        Initialize();
        s_dispatch.copyNT(dst, src, size);
    }

    void FastCopyWithProgress(void* dst, const void* src, size_t size,
                              std::function<void(size_t)> progressCallback) {
        Initialize();
        
        // Use chunked copy with progress reporting
        constexpr size_t CHUNK_SIZE = 64 * 1024 * 1024;  // 64 MB chunks
        
        auto* d = static_cast<uint8_t*>(dst);
        auto* s = static_cast<const uint8_t*>(src);
        size_t copied = 0;
        
        while (copied < size) {
            size_t chunkSize = std::min(CHUNK_SIZE, size - copied);
            
            // Use non-temporal for large copies
            if (chunkSize >= 4 * 1024 * 1024) {
                s_dispatch.copyNT(d + copied, s + copied, chunkSize);
            } else {
                s_dispatch.copy(d + copied, s + copied, chunkSize);
            }
            
            copied += chunkSize;
            
            if (progressCallback) {
                progressCallback(copied);
            }
        }
    }

    void FastFill(void* dst, uint8_t value, size_t size) {
        Initialize();
        s_dispatch.fill(dst, value, size);
    }

    void FastFill32(void* dst, uint32_t pattern, size_t count) {
        Initialize();
        auto* d = static_cast<uint32_t*>(dst);
        for (size_t i = 0; i < count; ++i) {
            d[i] = pattern;
        }
    }

    void FastZero(void* dst, size_t size) {
        Initialize();
        s_dispatch.zero(dst, size);
    }

    int FastCompare(const void* buf1, const void* buf2, size_t size) {
        Initialize();
        return s_dispatch.compare(buf1, buf2, size);
    }

    bool IsAllZeros(const void* buf, size_t size) {
        Initialize();
        return s_dispatch.isZero(buf, size);
    }

    void XorBuffers(void* dst, const void* src, size_t size) {
        Initialize();
        s_dispatch.xorBuf(dst, src, size);
    }

    void XorWithKey(void* data, size_t dataSize, const void* key, size_t keySize) {
        if (keySize == 0) return;
        
        auto* d = static_cast<uint8_t*>(data);
        auto* k = static_cast<const uint8_t*>(key);
        
        // Simple key-repeating XOR (not cryptographically secure by itself)
        for (size_t i = 0; i < dataSize; ++i) {
            d[i] ^= k[i % keySize];
        }
    }

    uint32_t Crc32c(uint32_t crc, const void* data, size_t size) {
        Initialize();
        return s_dispatch.crc32(crc, data, size);
    }

    uint32_t PopCount64(uint64_t value) {
        if (Cpu::HasFeature(Cpu::Feature::POPCNT)) {
            return static_cast<uint32_t>(__popcnt64(value));
        }
        // Software fallback
        value = value - ((value >> 1) & 0x5555555555555555ULL);
        value = (value & 0x3333333333333333ULL) + ((value >> 2) & 0x3333333333333333ULL);
        value = (value + (value >> 4)) & 0x0F0F0F0F0F0F0F0FULL;
        return static_cast<uint32_t>((value * 0x0101010101010101ULL) >> 56);
    }

    uint64_t PopCountBuffer(const void* data, size_t size) {
        auto* p = static_cast<const uint64_t*>(data);
        size_t count64 = size / 8;
        uint64_t total = 0;
        
        for (size_t i = 0; i < count64; ++i) {
            total += PopCount64(p[i]);
        }
        
        // Handle remaining bytes
        auto* rem = reinterpret_cast<const uint8_t*>(p + count64);
        size_t remSize = size % 8;
        for (size_t i = 0; i < remSize; ++i) {
            total += PopCount64(rem[i]);
        }
        
        return total;
    }

    const wchar_t* GetImplementationName() {
        Initialize();
        return s_dispatch.name;
    }

} // namespace Simd
} // namespace MigrationTool

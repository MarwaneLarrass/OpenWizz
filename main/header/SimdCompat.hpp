// ============================================================================
// SimdCompat.hpp
// SIMD Compatibility Layer for OpenWizz
//
// This header provides cross-compiler macros for SIMD intrinsic compilation.
// It ensures the code compiles correctly without requiring /arch:AVX2 globally.
//
// Strategy:
// - All SIMD functions check CPU capabilities at runtime
// - Intrinsics are available through immintrin.h without /arch flags
// - Runtime dispatch selects the appropriate implementation
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

// =========================================================================
// Compiler Detection
// =========================================================================

#if defined(_MSC_VER)
    #define OW_COMPILER_MSVC 1
    #define OW_COMPILER_VERSION _MSC_VER
#elif defined(__clang__)
    #define OW_COMPILER_CLANG 1
    #define OW_COMPILER_VERSION (__clang_major__ * 10000 + __clang_minor__ * 100)
#elif defined(__GNUC__)
    #define OW_COMPILER_GCC 1
    #define OW_COMPILER_VERSION (__GNUC__ * 10000 + __GNUC_MINOR__ * 100)
#else
    #error "Unsupported compiler"
#endif

// =========================================================================
// SIMD Intrinsic Availability
// =========================================================================

// On MSVC, intrinsics are available without /arch flags
// The _may_i_use_cpu_feature() or __cpuid is used for runtime detection

#if OW_COMPILER_MSVC
    // MSVC makes all intrinsics available but will only use them if
    // the code path is reached after a CPU check
    #define OW_SIMD_SSE2_AVAILABLE 1
    #define OW_SIMD_SSE3_AVAILABLE 1
    #define OW_SIMD_SSSE3_AVAILABLE 1
    #define OW_SIMD_SSE41_AVAILABLE 1
    #define OW_SIMD_SSE42_AVAILABLE 1
    #define OW_SIMD_AVX_AVAILABLE 1
    #define OW_SIMD_AVX2_AVAILABLE 1
    #define OW_SIMD_AVX512_AVAILABLE 1
#endif

// =========================================================================
// Function Attributes for Target-Specific Code
// =========================================================================

#if OW_COMPILER_MSVC
    // MSVC doesn't have target attributes like GCC/Clang
    // We rely on runtime checks before calling SIMD functions
    #define OW_TARGET_SSE2
    #define OW_TARGET_SSE42
    #define OW_TARGET_AVX
    #define OW_TARGET_AVX2
    #define OW_TARGET_AVX512
#elif OW_COMPILER_GCC || OW_COMPILER_CLANG
    #define OW_TARGET_SSE2   __attribute__((target("sse2")))
    #define OW_TARGET_SSE42  __attribute__((target("sse4.2")))
    #define OW_TARGET_AVX    __attribute__((target("avx")))
    #define OW_TARGET_AVX2   __attribute__((target("avx2")))
    #define OW_TARGET_AVX512 __attribute__((target("avx512f,avx512bw,avx512vl")))
#endif

// =========================================================================
// Force Inline for Performance-Critical SIMD Code
// =========================================================================

#if OW_COMPILER_MSVC
    #define OW_FORCE_INLINE __forceinline
#else
    #define OW_FORCE_INLINE inline __attribute__((always_inline))
#endif

// =========================================================================
// Alignment Helpers
// =========================================================================

#if OW_COMPILER_MSVC
    #define OW_ALIGN(n) __declspec(align(n))
#else
    #define OW_ALIGN(n) __attribute__((aligned(n)))
#endif

// Alignment for different SIMD widths
#define OW_ALIGN_SSE  OW_ALIGN(16)   // 128-bit
#define OW_ALIGN_AVX  OW_ALIGN(32)   // 256-bit
#define OW_ALIGN_AVX512 OW_ALIGN(64) // 512-bit

// Cache line alignment (typically 64 bytes)
#define OW_ALIGN_CACHELINE OW_ALIGN(64)

// =========================================================================
// Prefetch Hints
// =========================================================================

#if OW_COMPILER_MSVC
    #include <intrin.h>
    #define OW_PREFETCH_READ(addr)  _mm_prefetch(reinterpret_cast<const char*>(addr), _MM_HINT_T0)
    #define OW_PREFETCH_WRITE(addr) _mm_prefetch(reinterpret_cast<const char*>(addr), _MM_HINT_ET0)
    #define OW_PREFETCH_NTA(addr)   _mm_prefetch(reinterpret_cast<const char*>(addr), _MM_HINT_NTA)
#else
    #define OW_PREFETCH_READ(addr)  __builtin_prefetch(addr, 0, 3)
    #define OW_PREFETCH_WRITE(addr) __builtin_prefetch(addr, 1, 3)
    #define OW_PREFETCH_NTA(addr)   __builtin_prefetch(addr, 0, 0)
#endif

// =========================================================================
// Memory Barriers
// =========================================================================

#if OW_COMPILER_MSVC
    #define OW_MEMORY_FENCE() _mm_mfence()
    #define OW_STORE_FENCE()  _mm_sfence()
    #define OW_LOAD_FENCE()   _mm_lfence()
#else
    #define OW_MEMORY_FENCE() __sync_synchronize()
    #define OW_STORE_FENCE()  __builtin_ia32_sfence()
    #define OW_LOAD_FENCE()   __builtin_ia32_lfence()
#endif

// =========================================================================
// Likely/Unlikely Branch Hints
// =========================================================================

#if OW_COMPILER_MSVC
    #define OW_LIKELY(x)   (x)
    #define OW_UNLIKELY(x) (x)
#else
    #define OW_LIKELY(x)   __builtin_expect(!!(x), 1)
    #define OW_UNLIKELY(x) __builtin_expect(!!(x), 0)
#endif

// C++20 likely/unlikely attributes
#if __cplusplus >= 202002L
    #undef OW_LIKELY
    #undef OW_UNLIKELY
    #define OW_LIKELY(x)   (x) [[likely]]
    #define OW_UNLIKELY(x) (x) [[unlikely]]
#endif

// =========================================================================
// Unreachable Code Hint (for default cases in switches)
// =========================================================================

#if OW_COMPILER_MSVC
    #define OW_UNREACHABLE() __assume(false)
#else
    #define OW_UNREACHABLE() __builtin_unreachable()
#endif

// =========================================================================
// No-Return Function Attribute
// =========================================================================

#if OW_COMPILER_MSVC
    #define OW_NORETURN __declspec(noreturn)
#else
    #define OW_NORETURN __attribute__((noreturn))
#endif

// =========================================================================
// Restrict Pointer (for alias analysis)
// =========================================================================

#if OW_COMPILER_MSVC
    #define OW_RESTRICT __restrict
#else
    #define OW_RESTRICT __restrict__
#endif

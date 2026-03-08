// ============================================================================
// CpuFeatures.hpp
// CPU Feature Detection and SIMD Dispatch for OpenWizz
//
// Purpose:
// - Runtime CPU feature detection (SSE2, SSE4.2, AVX, AVX2, AVX-512)
// - Dynamic dispatch to optimized implementations
// - Fallback support for older CPUs
// - Cross-platform compatible detection
//
// Performance Strategy:
// - Baseline: SSE2 (guaranteed on all x64 CPUs)
// - Enhanced: AVX/AVX2 for modern CPUs (2011+)
// - Maximum: AVX-512 for servers/workstations (optional)
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include "Common.hpp"
#include <cstdint>
#include <string>
#include <atomic>
#include <functional>

namespace MigrationTool {
namespace Cpu {

    // =========================================================================
    // CPU Feature Flags
    // =========================================================================

    enum class Feature : uint32_t {
        None        = 0,
        
        // x86/x64 SIMD Features
        SSE2        = 1 << 0,   // Baseline for x64 (always present)
        SSE3        = 1 << 1,   // Pentium 4 Prescott+
        SSSE3       = 1 << 2,   // Core 2+
        SSE41       = 1 << 3,   // Penryn/Nehalem+
        SSE42       = 1 << 4,   // Nehalem+ (includes POPCNT, CRC32)
        AVX         = 1 << 5,   // Sandy Bridge+ (2011)
        AVX2        = 1 << 6,   // Haswell+ (2013) - 256-bit integer SIMD
        FMA         = 1 << 7,   // Haswell+ fused multiply-add
        AVX512F     = 1 << 8,   // AVX-512 Foundation
        AVX512BW    = 1 << 9,   // AVX-512 Byte/Word
        AVX512VL    = 1 << 10,  // AVX-512 Vector Length
        
        // Crypto Acceleration
        AES         = 1 << 16,  // AES-NI hardware acceleration
        SHA         = 1 << 17,  // SHA-NI (Intel Goldmont/Ice Lake+)
        PCLMULQDQ   = 1 << 18,  // Carry-less multiplication (for CRC/GCM)
        
        // Other useful features
        POPCNT      = 1 << 20,  // Population count
        LZCNT       = 1 << 21,  // Leading zero count (BMI1)
        BMI1        = 1 << 22,  // Bit Manipulation Instructions 1
        BMI2        = 1 << 23,  // Bit Manipulation Instructions 2
        
        // OS Support Flags (required for AVX)
        OS_AVX      = 1 << 28,  // OS saves/restores AVX state
        OS_AVX512   = 1 << 29,  // OS saves/restores AVX-512 state
    };

    // Bitwise operators for Feature
    inline Feature operator|(Feature a, Feature b) {
        return static_cast<Feature>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
    }
    inline Feature operator&(Feature a, Feature b) {
        return static_cast<Feature>(static_cast<uint32_t>(a) & static_cast<uint32_t>(b));
    }
    inline Feature& operator|=(Feature& a, Feature b) { a = a | b; return a; }
    inline bool operator!(Feature f) { return static_cast<uint32_t>(f) == 0; }

    // =========================================================================
    // CPU Capability Levels (for easy dispatch)
    // =========================================================================

    enum class CapabilityLevel : uint8_t {
        Baseline = 0,   // SSE2 only (oldest x64 CPUs)
        SSE4     = 1,   // SSE4.2 + POPCNT (Core 2 era)
        AVX      = 2,   // AVX + AES-NI (Sandy Bridge 2011)
        AVX2     = 3,   // AVX2 + FMA + BMI (Haswell 2013)
        AVX512   = 4,   // AVX-512 (Skylake-X, Ice Lake)
    };

    // =========================================================================
    // CPU Information Structure
    // =========================================================================

    struct CpuInfo {
        // Vendor string (e.g., "GenuineIntel", "AuthenticAMD")
        char vendor[13] = {};
        
        // Brand string (e.g., "Intel(R) Core(TM) i7-10700K")
        char brand[49] = {};
        
        // Feature flags detected
        Feature features = Feature::None;
        
        // Computed capability level
        CapabilityLevel level = CapabilityLevel::Baseline;
        
        // Cache sizes (L1D, L2, L3 in KB)
        uint32_t cacheL1D = 0;
        uint32_t cacheL2 = 0;
        uint32_t cacheL3 = 0;
        
        // Core/thread counts
        uint32_t physicalCores = 0;
        uint32_t logicalCores = 0;
        
        // Check if a specific feature is available
        bool Has(Feature f) const {
            return (features & f) == f;
        }
        
        // Check if all specified features are available
        bool HasAll(Feature mask) const {
            return (features & mask) == mask;
        }
        
        // Check if any of the specified features are available
        bool HasAny(Feature mask) const {
            return !!(features & mask);
        }
    };

    // =========================================================================
    // Global CPU Detection API
    // =========================================================================

    /// <summary>
    /// Detects CPU features. Called automatically on first access.
    /// Thread-safe and idempotent.
    /// </summary>
    void DetectFeatures();

    /// <summary>
    /// Gets the detected CPU information.
    /// Automatically calls DetectFeatures() if not yet done.
    /// </summary>
    const CpuInfo& GetInfo();

    /// <summary>
    /// Gets the capability level for dispatch decisions.
    /// </summary>
    CapabilityLevel GetLevel();

    /// <summary>
    /// Checks if a specific feature is supported.
    /// </summary>
    bool HasFeature(Feature feature);

    /// <summary>
    /// Gets a human-readable string describing detected features.
    /// </summary>
    std::wstring GetFeatureString();

    /// <summary>
    /// Gets recommended thread count for parallel operations.
    /// Takes into account physical cores and SMT.
    /// </summary>
    uint32_t GetRecommendedThreadCount();

    // =========================================================================
    // SIMD Dispatch Helpers
    // =========================================================================

    /// <summary>
    /// Template for selecting optimized function based on capability level.
    /// Usage: auto func = SelectOptimized<ReturnType, Args...>(baseline, sse4, avx2, avx512);
    /// </summary>
    template<typename Fn>
    Fn SelectOptimized(Fn baseline, Fn sse4 = nullptr, Fn avx2 = nullptr, Fn avx512 = nullptr) {
        auto level = GetLevel();
        
        if (avx512 && level >= CapabilityLevel::AVX512) return avx512;
        if (avx2 && level >= CapabilityLevel::AVX2) return avx2;
        if (sse4 && level >= CapabilityLevel::SSE4) return sse4;
        return baseline;
    }

    // =========================================================================
    // Dispatch Macros for Optimized Functions
    // =========================================================================

    // Use these to define function variants and dispatch table
    #define OW_DECLARE_SIMD_VARIANTS(RetType, FuncName, ...) \
        RetType FuncName##_Baseline(__VA_ARGS__); \
        RetType FuncName##_SSE4(__VA_ARGS__); \
        RetType FuncName##_AVX2(__VA_ARGS__); \
        RetType FuncName##_AVX512(__VA_ARGS__);

    #define OW_DISPATCH_SIMD(FuncName) \
        MigrationTool::Cpu::SelectOptimized( \
            &FuncName##_Baseline, \
            &FuncName##_SSE4, \
            &FuncName##_AVX2, \
            &FuncName##_AVX512)

    // =========================================================================
    // Performance Monitoring
    // =========================================================================

    /// <summary>
    /// Logs CPU detection results for diagnostics.
    /// </summary>
    void LogCpuInfo();

} // namespace Cpu
} // namespace MigrationTool

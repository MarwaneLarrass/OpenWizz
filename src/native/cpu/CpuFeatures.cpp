// ============================================================================
// CpuFeatures.cpp
// CPU Feature Detection Implementation for OpenWizz
//
// Implementation Details:
// - Uses CPUID instruction for feature detection
// - Checks OS support for AVX via XGETBV
// - Thread-safe initialization with std::call_once
// - Full support for Intel and AMD CPUs
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "../include/CpuFeatures.hpp"
#include "../include/Logging.hpp"

#include <Windows.h>
#include <intrin.h>
#include <array>
#include <mutex>
#include <format>

namespace MigrationTool {
namespace Cpu {

    // =========================================================================
    // Static State
    // =========================================================================

    static CpuInfo s_cpuInfo;
    static std::once_flag s_initFlag;
    static bool s_initialized = false;

    // =========================================================================
    // CPUID Helper
    // =========================================================================

    struct CpuidResult {
        uint32_t eax, ebx, ecx, edx;
    };

    static CpuidResult Cpuid(uint32_t function, uint32_t subfunction = 0) {
        CpuidResult result{};
        int cpuInfo[4];
        __cpuidex(cpuInfo, static_cast<int>(function), static_cast<int>(subfunction));
        result.eax = static_cast<uint32_t>(cpuInfo[0]);
        result.ebx = static_cast<uint32_t>(cpuInfo[1]);
        result.ecx = static_cast<uint32_t>(cpuInfo[2]);
        result.edx = static_cast<uint32_t>(cpuInfo[3]);
        return result;
    }

    // Check XGETBV for OS AVX support
    static uint64_t Xgetbv(uint32_t xcr) {
        return _xgetbv(xcr);
    }

    // =========================================================================
    // Feature Detection Implementation
    // =========================================================================

    static void DetectFeaturesInternal() {
        CpuInfo& info = s_cpuInfo;

        // Get maximum CPUID function supported
        auto cpuid0 = Cpuid(0);
        uint32_t maxFunction = cpuid0.eax;

        // Get vendor string
        *reinterpret_cast<uint32_t*>(&info.vendor[0]) = cpuid0.ebx;
        *reinterpret_cast<uint32_t*>(&info.vendor[4]) = cpuid0.edx;
        *reinterpret_cast<uint32_t*>(&info.vendor[8]) = cpuid0.ecx;
        info.vendor[12] = '\0';

        // Get extended maximum function
        auto cpuid80 = Cpuid(0x80000000);
        uint32_t maxExtFunction = cpuid80.eax;

        // Get brand string (extended functions 0x80000002-0x80000004)
        if (maxExtFunction >= 0x80000004) {
            auto brand2 = Cpuid(0x80000002);
            auto brand3 = Cpuid(0x80000003);
            auto brand4 = Cpuid(0x80000004);
            
            *reinterpret_cast<uint32_t*>(&info.brand[0])  = brand2.eax;
            *reinterpret_cast<uint32_t*>(&info.brand[4])  = brand2.ebx;
            *reinterpret_cast<uint32_t*>(&info.brand[8])  = brand2.ecx;
            *reinterpret_cast<uint32_t*>(&info.brand[12]) = brand2.edx;
            *reinterpret_cast<uint32_t*>(&info.brand[16]) = brand3.eax;
            *reinterpret_cast<uint32_t*>(&info.brand[20]) = brand3.ebx;
            *reinterpret_cast<uint32_t*>(&info.brand[24]) = brand3.ecx;
            *reinterpret_cast<uint32_t*>(&info.brand[28]) = brand3.edx;
            *reinterpret_cast<uint32_t*>(&info.brand[32]) = brand4.eax;
            *reinterpret_cast<uint32_t*>(&info.brand[36]) = brand4.ebx;
            *reinterpret_cast<uint32_t*>(&info.brand[40]) = brand4.ecx;
            *reinterpret_cast<uint32_t*>(&info.brand[44]) = brand4.edx;
            info.brand[48] = '\0';
        }

        // Detect features from CPUID function 1
        if (maxFunction >= 1) {
            auto cpuid1 = Cpuid(1);
            
            // ECX features
            if (cpuid1.ecx & (1 << 0))  info.features |= Feature::SSE3;
            if (cpuid1.ecx & (1 << 1))  info.features |= Feature::PCLMULQDQ;
            if (cpuid1.ecx & (1 << 9))  info.features |= Feature::SSSE3;
            if (cpuid1.ecx & (1 << 12)) info.features |= Feature::FMA;
            if (cpuid1.ecx & (1 << 19)) info.features |= Feature::SSE41;
            if (cpuid1.ecx & (1 << 20)) info.features |= Feature::SSE42;
            if (cpuid1.ecx & (1 << 23)) info.features |= Feature::POPCNT;
            if (cpuid1.ecx & (1 << 25)) info.features |= Feature::AES;
            
            // EDX features
            if (cpuid1.edx & (1 << 26)) info.features |= Feature::SSE2;
            
            // AVX detection (requires OS support check)
            bool osXsave = (cpuid1.ecx & (1 << 27)) != 0;  // OSXSAVE
            bool cpuAvx = (cpuid1.ecx & (1 << 28)) != 0;   // AVX
            
            if (osXsave && cpuAvx) {
                // Check if OS has enabled AVX state saving
                uint64_t xcr0 = Xgetbv(0);
                bool osAvx = (xcr0 & 0x06) == 0x06;  // XMM and YMM state
                
                if (osAvx) {
                    info.features |= Feature::AVX;
                    info.features |= Feature::OS_AVX;
                    
                    // Check for AVX-512 OS support
                    bool osAvx512 = (xcr0 & 0xE6) == 0xE6;  // XMM, YMM, ZMM, and opmask
                    if (osAvx512) {
                        info.features |= Feature::OS_AVX512;
                    }
                }
            }
        }

        // Detect features from CPUID function 7
        if (maxFunction >= 7) {
            auto cpuid7 = Cpuid(7, 0);
            
            // EBX features
            if (cpuid7.ebx & (1 << 3))  info.features |= Feature::BMI1;
            if (cpuid7.ebx & (1 << 5))  {
                // AVX2 requires AVX OS support
                if (info.Has(Feature::OS_AVX)) {
                    info.features |= Feature::AVX2;
                }
            }
            if (cpuid7.ebx & (1 << 8))  info.features |= Feature::BMI2;
            
            // AVX-512 features (require AVX-512 OS support)
            if (info.Has(Feature::OS_AVX512)) {
                if (cpuid7.ebx & (1 << 16)) info.features |= Feature::AVX512F;
                if (cpuid7.ebx & (1 << 30)) info.features |= Feature::AVX512BW;
                if (cpuid7.ebx & (1 << 31)) info.features |= Feature::AVX512VL;
            }
            
            // SHA extension (ECX)
            if (cpuid7.ebx & (1 << 29)) info.features |= Feature::SHA;
        }

        // Detect extended features
        if (maxExtFunction >= 0x80000001) {
            auto cpuid81 = Cpuid(0x80000001);
            if (cpuid81.ecx & (1 << 5)) info.features |= Feature::LZCNT;
        }

        // Detect cache sizes (function 4 for Intel, function 0x80000005-6 for AMD)
        if (maxFunction >= 4) {
            // Intel-style cache enumeration
            for (uint32_t i = 0; ; ++i) {
                auto cacheInfo = Cpuid(4, i);
                uint32_t cacheType = cacheInfo.eax & 0x1F;
                if (cacheType == 0) break;  // No more caches
                
                uint32_t sets = (cacheInfo.ecx & 0xFFFFFFFF) + 1;
                uint32_t lineSize = (cacheInfo.ebx & 0xFFF) + 1;
                uint32_t partitions = ((cacheInfo.ebx >> 12) & 0x3FF) + 1;
                uint32_t ways = ((cacheInfo.ebx >> 22) & 0x3FF) + 1;
                uint32_t cacheSize = sets * lineSize * partitions * ways / 1024;  // KB
                
                uint32_t level = (cacheInfo.eax >> 5) & 0x7;
                if (cacheType == 1 || cacheType == 3) {  // Data or Unified
                    switch (level) {
                        case 1: info.cacheL1D = cacheSize; break;
                        case 2: info.cacheL2 = cacheSize; break;
                        case 3: info.cacheL3 = cacheSize; break;
                    }
                }
            }
        }

        // Get processor counts
        SYSTEM_INFO sysInfo;
        GetSystemInfo(&sysInfo);
        info.logicalCores = sysInfo.dwNumberOfProcessors;
        
        // Try to get physical core count (Windows 7+)
        DWORD length = 0;
        GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &length);
        if (GetLastError() == ERROR_INSUFFICIENT_BUFFER) {
            std::vector<uint8_t> buffer(length);
            if (GetLogicalProcessorInformationEx(RelationProcessorCore, 
                reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data()), &length)) {
                uint32_t cores = 0;
                auto* ptr = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data());
                auto* end = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data() + length);
                while (ptr < end) {
                    if (ptr->Relationship == RelationProcessorCore) {
                        ++cores;
                    }
                    ptr = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(
                        reinterpret_cast<uint8_t*>(ptr) + ptr->Size);
                }
                info.physicalCores = cores;
            }
        }
        if (info.physicalCores == 0) {
            info.physicalCores = info.logicalCores;  // Fallback
        }

        // Compute capability level
        if (info.HasAll(Feature::AVX512F | Feature::AVX512BW | Feature::AVX512VL)) {
            info.level = CapabilityLevel::AVX512;
        } else if (info.HasAll(Feature::AVX2 | Feature::FMA | Feature::BMI2)) {
            info.level = CapabilityLevel::AVX2;
        } else if (info.Has(Feature::AVX)) {
            info.level = CapabilityLevel::AVX;
        } else if (info.HasAll(Feature::SSE42 | Feature::POPCNT)) {
            info.level = CapabilityLevel::SSE4;
        } else {
            info.level = CapabilityLevel::Baseline;
        }

        s_initialized = true;
    }

    // =========================================================================
    // Public API
    // =========================================================================

    void DetectFeatures() {
        std::call_once(s_initFlag, DetectFeaturesInternal);
    }

    const CpuInfo& GetInfo() {
        DetectFeatures();
        return s_cpuInfo;
    }

    CapabilityLevel GetLevel() {
        return GetInfo().level;
    }

    bool HasFeature(Feature feature) {
        return GetInfo().Has(feature);
    }

    std::wstring GetFeatureString() {
        const auto& info = GetInfo();
        std::wstring result;
        
        auto append = [&](Feature f, const wchar_t* name) {
            if (info.Has(f)) {
                if (!result.empty()) result += L", ";
                result += name;
            }
        };
        
        append(Feature::SSE2, L"SSE2");
        append(Feature::SSE3, L"SSE3");
        append(Feature::SSSE3, L"SSSE3");
        append(Feature::SSE41, L"SSE4.1");
        append(Feature::SSE42, L"SSE4.2");
        append(Feature::AVX, L"AVX");
        append(Feature::AVX2, L"AVX2");
        append(Feature::FMA, L"FMA");
        append(Feature::AVX512F, L"AVX-512F");
        append(Feature::AVX512BW, L"AVX-512BW");
        append(Feature::AVX512VL, L"AVX-512VL");
        append(Feature::AES, L"AES-NI");
        append(Feature::SHA, L"SHA-NI");
        append(Feature::PCLMULQDQ, L"PCLMULQDQ");
        append(Feature::POPCNT, L"POPCNT");
        append(Feature::BMI1, L"BMI1");
        append(Feature::BMI2, L"BMI2");
        
        return result;
    }

    uint32_t GetRecommendedThreadCount() {
        const auto& info = GetInfo();
        // For I/O bound work, use logical cores
        // For CPU bound work, use physical cores
        // Default: physical cores (avoids SMT contention for compute)
        return info.physicalCores > 0 ? info.physicalCores : info.logicalCores;
    }

    void LogCpuInfo() {
        const auto& info = GetInfo();
        
        // Convert vendor and brand to wide strings
        std::wstring vendor(info.vendor, info.vendor + strlen(info.vendor));
        std::wstring brand(info.brand, info.brand + strlen(info.brand));
        
        OwLog::Info(L"====== CPU Detection Results ======", L"CpuFeatures");
        OwLog::Info(std::format(L"Vendor: {}", vendor), L"CpuFeatures");
        OwLog::Info(std::format(L"Brand: {}", brand), L"CpuFeatures");
        OwLog::Info(std::format(L"Physical Cores: {}", info.physicalCores), L"CpuFeatures");
        OwLog::Info(std::format(L"Logical Cores: {}", info.logicalCores), L"CpuFeatures");
        OwLog::Info(std::format(L"L1D Cache: {} KB", info.cacheL1D), L"CpuFeatures");
        OwLog::Info(std::format(L"L2 Cache: {} KB", info.cacheL2), L"CpuFeatures");
        OwLog::Info(std::format(L"L3 Cache: {} KB", info.cacheL3), L"CpuFeatures");
        
        const wchar_t* levelName = L"Unknown";
        switch (info.level) {
            case CapabilityLevel::Baseline: levelName = L"Baseline (SSE2)"; break;
            case CapabilityLevel::SSE4: levelName = L"SSE4.2"; break;
            case CapabilityLevel::AVX: levelName = L"AVX"; break;
            case CapabilityLevel::AVX2: levelName = L"AVX2"; break;
            case CapabilityLevel::AVX512: levelName = L"AVX-512"; break;
        }
        OwLog::Info(std::format(L"Capability Level: {}", levelName), L"CpuFeatures");
        OwLog::Info(std::format(L"Features: {}", GetFeatureString()), L"CpuFeatures");
        OwLog::Info(L"===================================", L"CpuFeatures");
    }

} // namespace Cpu
} // namespace MigrationTool

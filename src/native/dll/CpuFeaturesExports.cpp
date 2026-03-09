// ============================================================================
// Copyright (C) 2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY, without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

#include "pch.h"
#include "../include/CpuFeatures.hpp"
#include "../include/SimdOperations.hpp"
#include <string>

using namespace MigrationTool;

extern "C" {

    // =========================================================================
    // CPU Information Structure for P/Invoke
    // =========================================================================

    #pragma pack(push, 8)

    struct NativeCpuInfo {
        wchar_t vendor[16];
        wchar_t brand[64];
        uint32_t features;           // Feature flags as uint32
        uint8_t capabilityLevel;     // CapabilityLevel enum
        uint8_t reserved1[3];
        uint32_t cacheL1D;
        uint32_t cacheL2;
        uint32_t cacheL3;
        uint32_t physicalCores;
        uint32_t logicalCores;
        uint32_t recommendedThreads;
    };

    #pragma pack(pop)

    // =========================================================================
    // Exported Functions
    // =========================================================================

    /// <summary>
    /// Gets CPU information for managed code.
    /// </summary>
    __declspec(dllexport) int32_t __stdcall GetCpuInfo(NativeCpuInfo* outInfo) {
        if (!outInfo) return -1;

        try {
            const auto& info = Cpu::GetInfo();
            
            // Clear output
            std::memset(outInfo, 0, sizeof(NativeCpuInfo));
            
            // Convert vendor to wide string
            size_t vendorLen = std::strlen(info.vendor);
            for (size_t i = 0; i < vendorLen && i < 15; ++i) {
                outInfo->vendor[i] = static_cast<wchar_t>(info.vendor[i]);
            }
            
            // Convert brand to wide string
            size_t brandLen = std::strlen(info.brand);
            for (size_t i = 0; i < brandLen && i < 63; ++i) {
                outInfo->brand[i] = static_cast<wchar_t>(info.brand[i]);
            }
            
            outInfo->features = static_cast<uint32_t>(info.features);
            outInfo->capabilityLevel = static_cast<uint8_t>(info.level);
            outInfo->cacheL1D = info.cacheL1D;
            outInfo->cacheL2 = info.cacheL2;
            outInfo->cacheL3 = info.cacheL3;
            outInfo->physicalCores = info.physicalCores;
            outInfo->logicalCores = info.logicalCores;
            outInfo->recommendedThreads = Cpu::GetRecommendedThreadCount();
            
            return 0;  // Success
        }
        catch (...) {
            return -2;  // Error
        }
    }

    /// <summary>
    /// Gets the CPU capability level.
    /// </summary>
    __declspec(dllexport) int32_t __stdcall GetCpuCapabilityLevel() {
        return static_cast<int32_t>(Cpu::GetLevel());
    }

    /// <summary>
    /// Checks if a specific CPU feature is supported.
    /// </summary>
    __declspec(dllexport) int32_t __stdcall HasCpuFeature(uint32_t featureFlag) {
        return Cpu::HasFeature(static_cast<Cpu::Feature>(featureFlag)) ? 1 : 0;
    }

    /// <summary>
    /// Gets a description of detected features.
    /// </summary>
    __declspec(dllexport) int32_t __stdcall GetCpuFeatureString(wchar_t* buffer, int32_t bufferSize) {
        if (!buffer || bufferSize <= 0) return -1;

        try {
            std::wstring features = Cpu::GetFeatureString();
            size_t copyLen = std::min(static_cast<size_t>(bufferSize - 1), features.length());
            wcsncpy_s(buffer, bufferSize, features.c_str(), copyLen);
            return static_cast<int32_t>(copyLen);
        }
        catch (...) {
            return -2;
        }
    }

    /// <summary>
    /// Gets the recommended thread count for parallel operations.
    /// </summary>
    __declspec(dllexport) uint32_t __stdcall GetRecommendedThreadCount() {
        return Cpu::GetRecommendedThreadCount();
    }

    /// <summary>
    /// Gets the name of the SIMD implementation being used.
    /// </summary>
    __declspec(dllexport) int32_t __stdcall GetSimdImplementationName(wchar_t* buffer, int32_t bufferSize) {
        if (!buffer || bufferSize <= 0) return -1;

        try {
            const wchar_t* name = Simd::GetImplementationName();
            size_t len = std::wcslen(name);
            size_t copyLen = std::min(static_cast<size_t>(bufferSize - 1), len);
            wcsncpy_s(buffer, bufferSize, name, copyLen);
            return static_cast<int32_t>(copyLen);
        }
        catch (...) {
            return -2;
        }
    }

    /// <summary>
    /// Logs CPU information (for diagnostics).
    /// </summary>
    __declspec(dllexport) void __stdcall LogCpuDetectionResults() {
        Cpu::LogCpuInfo();
    }

    /// <summary>
    /// Hardware-accelerated CRC32-C calculation.
    /// Uses SSE4.2 hardware CRC if available, otherwise software fallback.
    /// </summary>
    __declspec(dllexport) uint32_t __stdcall CalculateCrc32c(
        uint32_t initialCrc, 
        const uint8_t* data, 
        size_t length) {
        if (!data) return 0;
        return Simd::Crc32c(initialCrc, data, length);
    }

    /// <summary>
    /// Fast buffer comparison using SIMD.
    /// </summary>
    __declspec(dllexport) int32_t __stdcall FastBufferCompare(
        const uint8_t* buffer1,
        const uint8_t* buffer2,
        size_t length) {
        if (!buffer1 || !buffer2) return -1;
        return Simd::FastCompare(buffer1, buffer2, length);
    }

    /// <summary>
    /// Check if buffer is all zeros (for sparse file detection).
    /// </summary>
    __declspec(dllexport) int32_t __stdcall IsBufferAllZeros(
        const uint8_t* buffer,
        size_t length) {
        if (!buffer) return 0;
        return Simd::IsAllZeros(buffer, length) ? 1 : 0;
    }

} // extern "C"

// ============================================================================
// Common.hpp - Common includes and definitions
// Cross-platform compatible (x86/x64)
// OpenWizz Profile Migration Tool
//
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

#pragma once

// =========================================================================
// Step 1: Define protection macros BEFORE anything else
// =========================================================================
#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN  
#endif

// Disable problematic Windows macros that conflict with STL
#define _ALLOW_COMPILER_AND_STL_VERSION_MISMATCH
#define _SILENCE_ALL_CXX17_DEPRECATION_WARNINGS
#ifndef _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING
#define _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING
#endif

// =========================================================================
// Step 2: Architecture detection macros
// =========================================================================
#if defined(_M_X64) || defined(__x86_64__) || defined(_WIN64)
    #define OW_ARCH_64 1
    #define OW_ARCH_32 0
    #define OW_POINTER_SIZE 8
#elif defined(_M_IX86) || defined(__i386__) || defined(_WIN32)
    #define OW_ARCH_64 0
    #define OW_ARCH_32 1
    #define OW_POINTER_SIZE 4
#else
    #error "Unsupported architecture"
#endif

// =========================================================================
// Step 3: Ensure C++17 mode is recognized
// Note: The project should be configured with /std:c++17 or /std:c++latest
// These macros help older STL headers recognize C++17 features
// =========================================================================

#ifndef _HAS_CXX17
#define _HAS_CXX17 1
#endif

#ifndef _HAS_CXX20
#define _HAS_CXX20 1
#endif

// =========================================================================
// Step 4: Include C++17/20 features and standard headers
// =========================================================================
#include <filesystem>
#include <optional>
#include <cstdint>
#include <cstddef>

// =========================================================================
// Step 5: Architecture-safe type definitions
// Use these instead of raw pointers/sizes for interop
// =========================================================================
namespace ow {

    // Integer types that match architecture
    using ptr_t = std::intptr_t;      // Signed pointer-sized integer
    using uptr_t = std::uintptr_t;    // Unsigned pointer-sized integer
    using size_type = std::size_t;    // Size type (native)
    
    // Fixed-size types for interop (use these in P/Invoke structs)
    using int32 = std::int32_t;
    using uint32 = std::uint32_t;
    using int64 = std::int64_t;
    using uint64 = std::uint64_t;
    
    // File sizes should always be 64-bit even on 32-bit systems
    using file_size_t = std::uint64_t;
    
    // Handle type that's compatible with Windows HANDLE
    using handle_t = void*;
    
    // Helper to safely cast pointer to integer and back
    template<typename T>
    inline uptr_t ptr_to_int(T* ptr) noexcept {
        return reinterpret_cast<uptr_t>(ptr);
    }
    
    template<typename T>
    inline T* int_to_ptr(uptr_t value) noexcept {
        return reinterpret_cast<T*>(value);
    }
    
    // Safe size cast with overflow check for 32-bit
    inline size_type safe_size_cast(uint64 value) noexcept {
        #if OW_ARCH_32
            // On 32-bit, clamp to max size_t
            if (value > static_cast<uint64>(SIZE_MAX)) {
                return SIZE_MAX;
            }
        #endif
        return static_cast<size_type>(value);
    }
    
    // Architecture check at compile time
    constexpr bool is_64bit() noexcept {
        return OW_ARCH_64 == 1;
    }
    
    constexpr bool is_32bit() noexcept {
        return OW_ARCH_32 == 1;
    }

} // namespace ow

// =========================================================================
// Step 5b: Common disk type enumeration for I/O operations
// =========================================================================
namespace MigrationTool {

    /// <summary>
    /// Disk type for adaptive I/O optimization
    /// </summary>
    enum class DiskType {
        Unknown = 0,
        HDD = 1,      // Rotational drive - avoid parallel I/O
        SSD = 2,      // Solid-state drive - parallel I/O is beneficial
        NVMe = 3,     // NVMe drive - maximum parallelism
        Network = 4,  // Network drive - limited parallelism
        Removable = 5 // USB/Removable - depends on media type
    };

} // namespace MigrationTool

// =========================================================================
// Step 6: Verify they actually work (this will fail compilation if not)
// =========================================================================
namespace _VerifyFilesystemWorks {
    using Path = std::filesystem::path;
    using Opt = std::optional<int>;
    static_assert(sizeof(Path) > 0, "std::filesystem::path must be available");
    static_assert(sizeof(Opt) > 0, "std::optional must be available");
    
    // Verify architecture detection
    static_assert(OW_POINTER_SIZE == sizeof(void*), "Pointer size mismatch");
    static_assert(sizeof(ow::ptr_t) == sizeof(void*), "ptr_t size mismatch");
}

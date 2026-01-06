// ============================================================================
// Common.hpp - Common includes and definitions  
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
#define _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING

// =========================================================================
// Step 2: Force C++17/20 mode (this MUST come before STL headers)
// =========================================================================
#if !defined(_MSVC_LANG)
    #define _MSVC_LANG 202002L
#elif _MSVC_LANG < 201703L
    #undef _MSVC_LANG
    #define _MSVC_LANG 202002L
#endif

// Note: __cplusplus is a predefined compiler macro and should not be modified.
// The compiler sets this based on /Zc:__cplusplus flag. Use _MSVC_LANG instead.

// Force STL to recognize C++17
#ifndef _HAS_CXX17
#define _HAS_CXX17 1
#endif

#ifndef _HAS_CXX20
#define _HAS_CXX20 1
#endif

// =========================================================================
// Step 3: NOW include C++17/20 features (these MUST work now)
// =========================================================================
#include <filesystem>
#include <optional>

// =========================================================================
// Step 4: Verify they actually work (this will fail compilation if not)
// =========================================================================
namespace _VerifyFilesystemWorks {
    using Path = std::filesystem::path;
    using Opt = std::optional<int>;
    static_assert(sizeof(Path) > 0, "std::filesystem::path must be available");
    static_assert(sizeof(Opt) > 0, "std::optional must be available");
}

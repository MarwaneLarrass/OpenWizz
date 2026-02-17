// ============================================================================
// pch.h - Precompiled Header for OpenWizz.Core static library
//
// Headers listed here are compiled once, dramatically improving build times.
// Do NOT add project-specific headers that change frequently.
// Only add stable system/STL/Windows headers used across many translation units.
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================
#pragma once

// =========================================================================
// Windows API (included by 63/67 cpp files)
// =========================================================================
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>

// =========================================================================
// C++ Standard Library (most frequently included across the project)
// =========================================================================
#include <filesystem>       // 45 files
#include <algorithm>        // 40 files
#include <fstream>          // 35 files
#include <sstream>          // 34 files
#include <format>           // 32 files
#include <string>           // via Logging.hpp in 60 files
#include <vector>           // 12+ files
#include <chrono>           // 18 files
#include <iomanip>          // 19 files
#include <array>            // 18 files
#include <memory>           // 11 files
#include <mutex>            // 12 files
#include <thread>           // 10 files
#include <atomic>           // 9 files
#include <functional>
#include <optional>
#include <cstdint>
#include <cstddef>
#include <cstring>

// =========================================================================
// Windows subsystem headers (frequently used)
// =========================================================================
#include <sddl.h>           // 16 files
#include <Lm.h>             // 17 files

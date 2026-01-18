// ============================================================================
// ProfileSizeCalculator.hpp
// High-performance profile size calculation with parallel scanning
//
// Purpose:
// - Multi-threaded directory size calculation
// - Smart caching and memoization
// - Junction point handling
// - Real-time progress updates
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include "Common.hpp"
#include <string>
#include <vector>
#include <map>
#include <mutex>
#include <atomic>
#include <functional>
#include <chrono>
#include <optional>

namespace MigrationTool {

// ============================================================================
// Profile Size Calculation Results
// ============================================================================

struct ProfileSizeResult {
    bool success = false;
    uint64_t totalSize = 0;
    uint64_t fileCount = 0;
    uint64_t directoryCount = 0;
    std::wstring errorMessage;
    std::chrono::milliseconds duration{0};
    
    [[nodiscard]] static ProfileSizeResult Success(
        uint64_t size, 
        uint64_t files, 
        uint64_t dirs,
        std::chrono::milliseconds dur) noexcept {
        ProfileSizeResult result;
        result.success = true;
        result.totalSize = size;
        result.fileCount = files;
        result.directoryCount = dirs;
        result.duration = dur;
        return result;
    }
    
    [[nodiscard]] static ProfileSizeResult Failed(const std::wstring& error) noexcept {
        ProfileSizeResult result;
        result.success = false;
        result.errorMessage = error;
        return result;
    }
};

// ============================================================================
// Progress Callback for Size Calculation
// ============================================================================

struct SizeCalculationProgress {
    uint64_t currentSize = 0;
    uint64_t filesProcessed = 0;
    std::wstring currentPath;
    int percentComplete = 0;
};

using SizeProgressCallback = std::function<void(const SizeCalculationProgress&)>;

// ============================================================================
// Calculation Options
// ============================================================================

struct SizeCalculationOptions {
    bool followJunctions = false;
    bool followSymlinks = false;
    bool countHardLinks = true;
    bool useParallelScanning = true;
    int maxThreads = 8;
    SizeProgressCallback progressCallback = nullptr;
    std::atomic<bool>* cancelFlag = nullptr;
};

// ============================================================================
// ProfileSizeCalculator Class
// High-performance directory size calculation
// ============================================================================

class ProfileSizeCalculator {
public:
    // ========================================================================
    // Single Directory Calculations
    // ========================================================================
    
    /// <summary>
    /// Calculate size of a single directory (fast, parallel)
    /// </summary>
    [[nodiscard]] static ProfileSizeResult CalculateDirectorySize(
        const std::wstring& path,
        const SizeCalculationOptions& options = SizeCalculationOptions{});
    
    /// <summary>
    /// Calculate size with detailed breakdown by folder
    /// </summary>
    [[nodiscard]] static std::map<std::wstring, uint64_t> CalculateDetailedSize(
        const std::wstring& path,
        const SizeCalculationOptions& options = SizeCalculationOptions{});
    
    // ========================================================================
    // Batch Calculations
    // ========================================================================
    
    /// <summary>
    /// Calculate sizes for multiple directories in parallel
    /// Returns map of path -> size
    /// </summary>
    [[nodiscard]] static std::map<std::wstring, uint64_t> CalculateMultipleSizes(
        const std::vector<std::wstring>& paths,
        const SizeCalculationOptions& options = SizeCalculationOptions{});
    
    /// <summary>
    /// Calculate all profile sizes on the system
    /// </summary>
    [[nodiscard]] static std::map<std::wstring, uint64_t> CalculateAllProfileSizes();
    
    // ========================================================================
    // Fast Estimates
    // ========================================================================
    
    /// <summary>
    /// Quick size estimate using sampling (faster but less accurate)
    /// </summary>
    [[nodiscard]] static uint64_t EstimateDirectorySize(
        const std::wstring& path,
        double sampleRate = 0.1);
    
    // ========================================================================
    // Caching
    // ========================================================================
    
    /// <summary>
    /// Clear internal size cache
    /// </summary>
    static void ClearCache();
    
    /// <summary>
    /// Get cached size if available
    /// </summary>
    [[nodiscard]] static std::optional<uint64_t> GetCachedSize(
        const std::wstring& path);
    
    /// <summary>
    /// Enable/disable size caching
    /// </summary>
    static void SetCachingEnabled(bool enabled);

private:
    // Internal implementation methods
    static uint64_t ScanDirectorySingleThread(
        const std::wstring& path,
        const SizeCalculationOptions& options,
        std::atomic<uint64_t>& fileCount,
        std::atomic<uint64_t>& dirCount);
    
    static uint64_t ScanDirectoryParallel(
        const std::wstring& path,
        const SizeCalculationOptions& options,
        std::atomic<uint64_t>& fileCount,
        std::atomic<uint64_t>& dirCount);
    
    static bool ShouldFollowReparsePoint(
        const std::wstring& path,
        const SizeCalculationOptions& options);
    
    // Cache management
    static std::map<std::wstring, std::pair<uint64_t, std::chrono::steady_clock::time_point>> s_sizeCache;
    static std::mutex s_cacheMutex;
    static bool s_cachingEnabled;
    static constexpr std::chrono::minutes CACHE_EXPIRATION{30};
};

} // namespace MigrationTool

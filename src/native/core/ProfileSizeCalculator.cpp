// ============================================================================
// ProfileSizeCalculator.cpp
// High-performance profile size calculation implementation
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "../include/ProfileSizeCalculator.hpp"
#include "../include/FileOperations.hpp"
#include <filesystem>
#include <thread>
#include <future>
#include <queue>
#include <mutex>
#include <algorithm>
#include <numeric>

namespace fs = std::filesystem;

namespace MigrationTool {

// ============================================================================
// Static Members
// ============================================================================

std::map<std::wstring, std::pair<uint64_t, std::chrono::steady_clock::time_point>> 
    ProfileSizeCalculator::s_sizeCache;
std::mutex ProfileSizeCalculator::s_cacheMutex;
bool ProfileSizeCalculator::s_cachingEnabled = true;

// ============================================================================
// Calculate Directory Size (Main Function)
// ============================================================================

ProfileSizeResult ProfileSizeCalculator::CalculateDirectorySize(
    const std::wstring& path,
    const SizeCalculationOptions& options)
{
    if (path.empty() || !FileOperations::PathExists(path))
    {
        return ProfileSizeResult::Failed(L"Invalid or non-existent path: " + path);
    }
    
    // Check cache first
    if (s_cachingEnabled)
    {
        auto cachedSize = GetCachedSize(path);
        if (cachedSize.has_value())
        {
            return ProfileSizeResult::Success(
                cachedSize.value(), 0, 0, std::chrono::milliseconds(0));
        }
    }
    
    auto startTime = std::chrono::steady_clock::now();
    
    std::atomic<uint64_t> fileCount{0};
    std::atomic<uint64_t> dirCount{0};
    uint64_t totalSize = 0;
    
    try
    {
        if (options.useParallelScanning && options.maxThreads > 1)
        {
            totalSize = ScanDirectoryParallel(path, options, fileCount, dirCount);
        }
        else
        {
            totalSize = ScanDirectorySingleThread(path, options, fileCount, dirCount);
        }
        
        auto endTime = std::chrono::steady_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            endTime - startTime);
        
        // Update cache
        if (s_cachingEnabled)
        {
            std::lock_guard<std::mutex> lock(s_cacheMutex);
            s_sizeCache[path] = {totalSize, std::chrono::steady_clock::now()};
        }
        
        return ProfileSizeResult::Success(
            totalSize, fileCount.load(), dirCount.load(), duration);
    }
    catch (const std::exception& ex)
    {
        return ProfileSizeResult::Failed(
            std::wstring(ex.what(), ex.what() + strlen(ex.what())));
    }
}

// ============================================================================
// Single-Threaded Directory Scan
// ============================================================================

uint64_t ProfileSizeCalculator::ScanDirectorySingleThread(
    const std::wstring& path,
    const SizeCalculationOptions& options,
    std::atomic<uint64_t>& fileCount,
    std::atomic<uint64_t>& dirCount)
{
    uint64_t totalSize = 0;
    
    try
    {
        for (const auto& entry : fs::recursive_directory_iterator(
            path,
            fs::directory_options::skip_permission_denied))
        {
            // Check for cancellation
            if (options.cancelFlag && options.cancelFlag->load())
                break;
            
            try
            {
                if (entry.is_directory())
                {
                    dirCount++;
                }
                else if (entry.is_regular_file())
                {
                    // Check if it's a junction or symlink
                    if (FileOperations::IsJunctionPoint(entry.path().wstring()) && 
                        !options.followJunctions)
                    {
                        continue;
                    }
                    
                    if (FileOperations::IsSymbolicLink(entry.path().wstring()) && 
                        !options.followSymlinks)
                    {
                        continue;
                    }
                    
                    auto size = entry.file_size();
                    totalSize += size;
                    fileCount++;
                    
                    // Report progress
                    if (options.progressCallback)
                    {
                        SizeCalculationProgress progress;
                        progress.currentSize = totalSize;
                        progress.filesProcessed = fileCount.load();
                        progress.currentPath = entry.path().wstring();
                        options.progressCallback(progress);
                    }
                }
            }
            catch (const fs::filesystem_error&)
            {
                // Skip files we can't access
                continue;
            }
        }
    }
    catch (...)
    {
        // Continue with what we have
    }
    
    return totalSize;
}

// ============================================================================
// Parallel Directory Scan
// ============================================================================

uint64_t ProfileSizeCalculator::ScanDirectoryParallel(
    const std::wstring& path,
    const SizeCalculationOptions& options,
    std::atomic<uint64_t>& fileCount,
    std::atomic<uint64_t>& dirCount)
{
    std::atomic<uint64_t> totalSize{0};
    
    // Get all subdirectories first
    std::vector<std::wstring> subdirs;
    try
    {
        for (const auto& entry : fs::directory_iterator(
            path,
            fs::directory_options::skip_permission_denied))
        {
            if (entry.is_directory())
            {
                subdirs.push_back(entry.path().wstring());
            }
            else if (entry.is_regular_file())
            {
                auto size = entry.file_size();
                totalSize += size;
                fileCount++;
            }
        }
    }
    catch (...)
    {
        // Fallback to single-threaded
        return ScanDirectorySingleThread(path, options, fileCount, dirCount);
    }
    
    // Process subdirectories in parallel
    const int threadCount = std::min(options.maxThreads, 
                                    static_cast<int>(subdirs.size()));
    
    if (threadCount <= 1 || subdirs.empty())
    {
        // Not worth parallelizing
        return ScanDirectorySingleThread(path, options, fileCount, dirCount);
    }
    
    std::vector<std::future<uint64_t>> futures;
    
    for (const auto& subdir : subdirs)
    {
        if (options.cancelFlag && options.cancelFlag->load())
            break;
        
        futures.push_back(std::async(std::launch::async, [&]() {
            std::atomic<uint64_t> localFileCount{0};
            std::atomic<uint64_t> localDirCount{0};
            uint64_t size = ScanDirectorySingleThread(
                subdir, options, localFileCount, localDirCount);
            fileCount += localFileCount.load();
            dirCount += localDirCount.load();
            return size;
        }));
    }
    
    // Collect results
    for (auto& future : futures)
    {
        try
        {
            totalSize += future.get();
        }
        catch (...)
        {
            // Continue with partial results
        }
    }
    
    return totalSize.load();
}

// ============================================================================
// Calculate Detailed Size (with breakdown)
// ============================================================================

std::map<std::wstring, uint64_t> ProfileSizeCalculator::CalculateDetailedSize(
    const std::wstring& path,
    const SizeCalculationOptions& options)
{
    std::map<std::wstring, uint64_t> sizeMap;
    
    try
    {
        for (const auto& entry : fs::directory_iterator(
            path,
            fs::directory_options::skip_permission_denied))
        {
            if (options.cancelFlag && options.cancelFlag->load())
                break;
            
            std::atomic<uint64_t> fileCount{0};
            std::atomic<uint64_t> dirCount{0};
            
            if (entry.is_directory())
            {
                uint64_t subdirSize = ScanDirectorySingleThread(
                    entry.path().wstring(), options, fileCount, dirCount);
                sizeMap[entry.path().filename().wstring()] = subdirSize;
            }
            else if (entry.is_regular_file())
            {
                sizeMap[entry.path().filename().wstring()] = entry.file_size();
            }
        }
    }
    catch (...)
    {
        // Return partial results
    }
    
    return sizeMap;
}

// ============================================================================
// Calculate Multiple Sizes
// ============================================================================

std::map<std::wstring, uint64_t> ProfileSizeCalculator::CalculateMultipleSizes(
    const std::vector<std::wstring>& paths,
    const SizeCalculationOptions& options)
{
    std::map<std::wstring, uint64_t> results;
    std::mutex resultsMutex;
    
    std::vector<std::future<std::pair<std::wstring, uint64_t>>> futures;
    
    for (const auto& path : paths)
    {
        if (options.cancelFlag && options.cancelFlag->load())
            break;
        
        futures.push_back(std::async(std::launch::async, [&, path]() {
            auto result = CalculateDirectorySize(path, options);
            return std::make_pair(path, result.totalSize);
        }));
    }
    
    // Collect results
    for (auto& future : futures)
    {
        try
        {
            auto [path, size] = future.get();
            std::lock_guard<std::mutex> lock(resultsMutex);
            results[path] = size;
        }
        catch (...)
        {
            // Skip failed calculations
        }
    }
    
    return results;
}

// ============================================================================
// Calculate All Profile Sizes
// ============================================================================

std::map<std::wstring, uint64_t> ProfileSizeCalculator::CalculateAllProfileSizes()
{
    std::map<std::wstring, uint64_t> results;
    
    // Get all profile directories from C:\Users
    std::wstring usersPath = L"C:\\Users";
    
    try
    {
        for (const auto& entry : fs::directory_iterator(usersPath))
        {
            if (entry.is_directory())
            {
                auto result = CalculateDirectorySize(entry.path().wstring());
                if (result.success)
                {
                    results[entry.path().wstring()] = result.totalSize;
                }
            }
        }
    }
    catch (...)
    {
        // Return partial results
    }
    
    return results;
}

// ============================================================================
// Estimate Directory Size (Quick)
// ============================================================================

uint64_t ProfileSizeCalculator::EstimateDirectorySize(
    const std::wstring& path,
    double sampleRate)
{
    if (sampleRate <= 0.0 || sampleRate > 1.0)
        sampleRate = 0.1;
    
    uint64_t sampledSize = 0;
    uint64_t sampledCount = 0;
    uint64_t totalCount = 0;
    
    try
    {
        for (const auto& entry : fs::recursive_directory_iterator(
            path,
            fs::directory_options::skip_permission_denied))
        {
            totalCount++;
            
            if (entry.is_regular_file())
            {
                // Sample based on rate
                if ((totalCount % static_cast<uint64_t>(1.0 / sampleRate)) == 0)
                {
                    sampledSize += entry.file_size();
                    sampledCount++;
                }
            }
        }
    }
    catch (...)
    {
        // Return estimate with what we have
    }
    
    // Extrapolate to full size
    if (sampledCount > 0)
    {
        return static_cast<uint64_t>(sampledSize / sampleRate);
    }
    
    return 0;
}

// ============================================================================
// Cache Management
// ============================================================================

void ProfileSizeCalculator::ClearCache()
{
    std::lock_guard<std::mutex> lock(s_cacheMutex);
    s_sizeCache.clear();
}

std::optional<uint64_t> ProfileSizeCalculator::GetCachedSize(
    const std::wstring& path)
{
    std::lock_guard<std::mutex> lock(s_cacheMutex);
    
    auto it = s_sizeCache.find(path);
    if (it == s_sizeCache.end())
        return std::nullopt;
    
    // Check if cache is expired
    auto now = std::chrono::steady_clock::now();
    auto age = std::chrono::duration_cast<std::chrono::minutes>(
        now - it->second.second);
    
    if (age > CACHE_EXPIRATION)
    {
        s_sizeCache.erase(it);
        return std::nullopt;
    }
    
    return it->second.first;
}

void ProfileSizeCalculator::SetCachingEnabled(bool enabled)
{
    s_cachingEnabled = enabled;
    if (!enabled)
    {
        ClearCache();
    }
}

// ============================================================================
// Helper: Should Follow Reparse Point
// ============================================================================

bool ProfileSizeCalculator::ShouldFollowReparsePoint(
    const std::wstring& path,
    const SizeCalculationOptions& options)
{
    if (FileOperations::IsJunctionPoint(path))
        return options.followJunctions;
    
    if (FileOperations::IsSymbolicLink(path))
        return options.followSymlinks;
    
    return true;
}

} // namespace MigrationTool

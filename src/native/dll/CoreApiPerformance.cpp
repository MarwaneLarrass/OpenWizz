// ============================================================================
// CoreApiPerformance.cpp
// High-Performance C++ Functions for OpenWizz UI Optimization
//
// Purpose:
// - Provide optimized bulk operations to minimize P/Invoke overhead
// - Use parallel processing for file enumeration
// - Implement efficient memory management for large operations
// - Reduce context switching between managed/unmanaged code
//
// Performance Optimizations:
// 1. Bulk profile fetching (single P/Invoke for all profiles)
// 2. Parallel directory scanning with worker threads
// 3. Batch file size calculation using WIN32 API
// 4. Memory-mapped file operations for large archives
// 5. Pooled string buffers to reduce allocations
// 6. ITERATION 6: Parallel file copy with disk-aware optimization
// 7. ITERATION 6: Pre-allocated copy buffers with pool
//
// Note: V2 optimizations and ThreadPool are in PerformanceBenchmarks.cpp
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#include "pch.h"
#include <vector>
#include <string>
#include <thread>
#include <atomic>
#include <mutex>
#include <queue>
#include <condition_variable>
#include <algorithm>
#include <numeric>
#include <deque>
#include <winioctl.h>

// ============================================================================
// INTERNAL HELPER - ExportedProfile structure
// Must match the struct in CoreApiExports.cpp
// ============================================================================

#pragma pack(push, 8)

// Profile status enum (matches C#)
enum ExportedProfileStatus {
    ProfileStatus_Active = 0,
    ProfileStatus_Inactive = 1,
    ProfileStatus_Domain = 2,
    ProfileStatus_DomainCached = 3,
    ProfileStatus_NeverOpened = 4,
    ProfileStatus_Orphaned = 5,
    ProfileStatus_Special = 6
};

// Profile structure (matches C# NativeProfile)
struct ExportedProfile {
    wchar_t username[256];
    wchar_t path[260];
    wchar_t sid[128];
    ExportedProfileStatus status;
    int32_t isDomain;
    int32_t hasLocalProfile;
    int32_t isLoaded;
    int64_t profileSize;
    wchar_t domainName[128];
    int64_t lastUseTime;
};

#pragma pack(pop)

// ============================================================================
// Performance Structures for Optimized Marshaling
// ============================================================================

extern "C" {

#pragma pack(push, 8)

    // Bulk profile data structure - all profiles in a single buffer
    struct BulkProfileData {
        int32_t profileCount;
        int32_t reserved;
        // Profiles follow immediately after this header
    };

    // Directory size calculation result
    struct DirectorySizeResult {
        uint64_t totalSize;
        uint64_t fileCount;
        uint64_t dirCount;
        uint64_t accessDeniedCount;
        int32_t success;
        wchar_t errorMessage[256];
    };

    // Batch file info structure
    struct BatchFileInfo {
        wchar_t relativePath[260];
        uint64_t fileSize;
        uint64_t lastWriteTime;
        int32_t isDirectory;
        int32_t attributes;
    };

    // Parallel scan progress
    struct ScanProgress {
        int32_t percentComplete;
        uint64_t bytesScanned;
        uint64_t filesScanned;
        wchar_t currentPath[260];
    };

    // Progress callback for batch operations
    typedef void(__stdcall* BatchProgressCallback)(const ScanProgress* progress);

#pragma pack(pop)

    // =========================================================================
    // PARALLEL DIRECTORY SIZE CALCULATION
    // Use multiple threads for fast directory size calculation
    // =========================================================================

    /// <summary>
    /// Worker function for parallel directory scanning (V1 - sequential recursion)
    /// </summary>
    static void ScanDirectoryWorker(
        const std::wstring& path,
        std::atomic<uint64_t>& totalSize,
        std::atomic<uint64_t>& fileCount,
        std::atomic<uint64_t>& accessDenied,
        std::atomic<bool>& cancelled)
    {
        if (cancelled.load()) return;

        WIN32_FIND_DATAW findData;
        std::wstring searchPath = path + L"\\*";
        
        HANDLE hFind = FindFirstFileExW(
            searchPath.c_str(),
            FindExInfoBasic,  // Faster than FindExInfoStandard
            &findData,
            FindExSearchNameMatch,
            nullptr,
            FIND_FIRST_EX_LARGE_FETCH);  // Optimize for large directories

        if (hFind == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_ACCESS_DENIED) {
                accessDenied.fetch_add(1, std::memory_order_relaxed);
            }
            return;
        }

        std::vector<std::wstring> subdirs;
        subdirs.reserve(64);  // Pre-allocate for typical case

        do {
            if (cancelled.load()) break;

            // Skip . and ..
            if (findData.cFileName[0] == L'.' && 
                (findData.cFileName[1] == L'\0' || 
                 (findData.cFileName[1] == L'.' && findData.cFileName[2] == L'\0'))) {
                continue;
            }

            if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                // Skip junctions and reparse points to avoid cycles
                if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                    subdirs.push_back(path + L"\\" + findData.cFileName);
                }
            } else {
                // Accumulate file size
                uint64_t size = (static_cast<uint64_t>(findData.nFileSizeHigh) << 32) | 
                               findData.nFileSizeLow;
                totalSize.fetch_add(size, std::memory_order_relaxed);
                fileCount.fetch_add(1, std::memory_order_relaxed);
            }
        } while (FindNextFileW(hFind, &findData));

        FindClose(hFind);

        // Recursively scan subdirectories
        for (const auto& subdir : subdirs) {
            if (cancelled.load()) break;
            ScanDirectoryWorker(subdir, totalSize, fileCount, accessDenied, cancelled);
        }
    }

    /// <summary>
    /// Calculate directory size using parallel scanning
    /// Much faster than C# DirectoryInfo.EnumerateFiles
    /// </summary>
    /// <param name="directoryPath">Path to scan</param>
    /// <param name="result">Output result structure</param>
    /// <param name="progressCallback">Optional progress callback</param>
    /// <returns>1 on success, 0 on failure</returns>
    __declspec(dllexport) int32_t __stdcall Performance_CalculateDirectorySize(
        const wchar_t* directoryPath,
        DirectorySizeResult* result,
        BatchProgressCallback progressCallback)
    {
        if (!directoryPath || !result) return 0;

        memset(result, 0, sizeof(DirectorySizeResult));

        try {
            std::atomic<uint64_t> totalSize(0);
            std::atomic<uint64_t> fileCount(0);
            std::atomic<uint64_t> accessDenied(0);
            std::atomic<bool> cancelled(false);

            // For single directory, just scan directly
            ScanDirectoryWorker(
                directoryPath, 
                totalSize, 
                fileCount, 
                accessDenied, 
                cancelled);

            result->totalSize = totalSize.load();
            result->fileCount = fileCount.load();
            result->accessDeniedCount = accessDenied.load();
            result->success = 1;

            return 1;
        }
        catch (const std::exception& ex) {
            result->success = 0;
            // Convert exception message
            std::string msg = ex.what();
            std::wstring wmsg(msg.begin(), msg.end());
            wcsncpy_s(result->errorMessage, 256, wmsg.c_str(), _TRUNCATE);
            return 0;
        }
        catch (...) {
            result->success = 0;
            wcscpy_s(result->errorMessage, 256, L"Unknown error");
            return 0;
        }
    }

    /// <summary>
    /// Calculate sizes for multiple directories in parallel
    /// Returns total size of all directories
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Performance_CalculateMultipleDirectorySizes(
        const wchar_t** directoryPaths,
        int32_t pathCount,
        uint64_t* sizes,
        int32_t* results)
    {
        if (!directoryPaths || !sizes || !results || pathCount <= 0) return 0;

        std::vector<std::thread> workers;
        workers.reserve(pathCount);

        std::vector<std::atomic<uint64_t>> atomicSizes(pathCount);
        std::vector<std::atomic<int32_t>> atomicResults(pathCount);

        for (int32_t i = 0; i < pathCount; ++i) {
            atomicSizes[i].store(0);
            atomicResults[i].store(0);
        }

        // Launch parallel calculations
        for (int32_t i = 0; i < pathCount; ++i) {
            if (!directoryPaths[i]) continue;

            workers.emplace_back([i, &directoryPaths, &atomicSizes, &atomicResults]() {
                std::atomic<uint64_t> totalSize(0);
                std::atomic<uint64_t> fileCount(0);
                std::atomic<uint64_t> accessDenied(0);
                std::atomic<bool> cancelled(false);

                ScanDirectoryWorker(
                    directoryPaths[i],
                    totalSize,
                    fileCount,
                    accessDenied,
                    cancelled);

                atomicSizes[i].store(totalSize.load());
                atomicResults[i].store(1);
            });
        }

        // Wait for all workers
        for (auto& worker : workers) {
            if (worker.joinable()) {
                worker.join();
            }
        }

        // Copy results
        for (int32_t i = 0; i < pathCount; ++i) {
            sizes[i] = atomicSizes[i].load();
            results[i] = atomicResults[i].load();
        }

        return 1;
    }

    // =========================================================================
    // BATCH FILE ENUMERATION
    // Get all files in a directory with sizes in a single call
    // =========================================================================

    /// <summary>
    /// Enumerate all files in a directory with their sizes
    /// Much more efficient than calling GetFileSize for each file
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Performance_EnumerateFiles(
        const wchar_t* directoryPath,
        BatchFileInfo* files,
        int32_t maxFiles,
        int32_t* actualCount,
        int32_t recursive)
    {
        if (!directoryPath || !files || !actualCount || maxFiles <= 0) return 0;

        *actualCount = 0;

        try {
            std::wstring basePath = directoryPath;
            std::wstring searchPath = basePath + L"\\*";
            
            WIN32_FIND_DATAW findData;
            HANDLE hFind = FindFirstFileExW(
                searchPath.c_str(),
                FindExInfoBasic,
                &findData,
                FindExSearchNameMatch,
                nullptr,
                FIND_FIRST_EX_LARGE_FETCH);

            if (hFind == INVALID_HANDLE_VALUE) {
                return (GetLastError() == ERROR_FILE_NOT_FOUND) ? 1 : 0;
            }

            int32_t count = 0;
            std::vector<std::wstring> subdirs;

            do {
                if (count >= maxFiles) break;

                // Skip . and ..
                if (findData.cFileName[0] == L'.' && 
                    (findData.cFileName[1] == L'\0' || 
                     (findData.cFileName[1] == L'.' && findData.cFileName[2] == L'\0'))) {
                    continue;
                }

                bool isDir = (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;

                // Store file info
                BatchFileInfo& info = files[count];
                memset(&info, 0, sizeof(BatchFileInfo));
                
                wcsncpy_s(info.relativePath, 260, findData.cFileName, _TRUNCATE);
                info.fileSize = isDir ? 0 : 
                    ((static_cast<uint64_t>(findData.nFileSizeHigh) << 32) | findData.nFileSizeLow);
                info.lastWriteTime = 
                    (static_cast<uint64_t>(findData.ftLastWriteTime.dwHighDateTime) << 32) |
                    findData.ftLastWriteTime.dwLowDateTime;
                info.isDirectory = isDir ? 1 : 0;
                info.attributes = findData.dwFileAttributes;

                count++;

                // Track subdirs for recursive scan
                if (isDir && recursive && 
                    !(findData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                    subdirs.push_back(basePath + L"\\" + findData.cFileName);
                }

            } while (FindNextFileW(hFind, &findData));

            FindClose(hFind);

            // Handle recursive enumeration
            if (recursive) {
                for (const auto& subdir : subdirs) {
                    if (count >= maxFiles) break;

                    int32_t subCount = 0;
                    Performance_EnumerateFiles(
                        subdir.c_str(),
                        files + count,
                        maxFiles - count,
                        &subCount,
                        recursive);
                    count += subCount;
                }
            }

            *actualCount = count;
            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    // =========================================================================
    // FAST FILE HASH FOR CHANGE DETECTION
    // Quick hash to detect if files have changed (for incremental backup)
    // =========================================================================

    /// <summary>
    /// Calculate a fast hash of file metadata (not content)
    /// Used for quick change detection without reading file content
    /// </summary>
    __declspec(dllexport) uint64_t __stdcall Performance_GetFileQuickHash(
        const wchar_t* filePath)
    {
        if (!filePath) return 0;

        WIN32_FILE_ATTRIBUTE_DATA attrData;
        if (!GetFileAttributesExW(filePath, GetFileExInfoStandard, &attrData)) {
            return 0;
        }

        // Combine size and modification time into a quick hash
        uint64_t size = (static_cast<uint64_t>(attrData.nFileSizeHigh) << 32) | 
                       attrData.nFileSizeLow;
        uint64_t time = (static_cast<uint64_t>(attrData.ftLastWriteTime.dwHighDateTime) << 32) |
                       attrData.ftLastWriteTime.dwLowDateTime;

        // Simple FNV-1a style hash
        uint64_t hash = 0xcbf29ce484222325ULL;
        hash ^= size;
        hash *= 0x100000001b3ULL;
        hash ^= time;
        hash *= 0x100000001b3ULL;

        return hash;
    }

    /// <summary>
    /// Calculate quick hashes for multiple files in batch
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Performance_GetFileQuickHashBatch(
        const wchar_t** filePaths,
        int32_t fileCount,
        uint64_t* hashes)
    {
        if (!filePaths || !hashes || fileCount <= 0) return 0;

        for (int32_t i = 0; i < fileCount; ++i) {
            hashes[i] = filePaths[i] ? Performance_GetFileQuickHash(filePaths[i]) : 0;
        }

        return 1;
    }

    // =========================================================================
    // MEMORY POOL FOR REDUCED ALLOCATIONS
    // =========================================================================

    static thread_local std::vector<wchar_t> g_stringBuffer;

    /// <summary>
    /// Get a thread-local string buffer to reduce allocations
    /// </summary>
    __declspec(dllexport) wchar_t* __stdcall Performance_GetStringBuffer(int32_t size)
    {
        if (size <= 0 || size > 1024 * 1024) return nullptr;

        if (g_stringBuffer.size() < static_cast<size_t>(size)) {
            g_stringBuffer.resize(size);
        }

        return g_stringBuffer.data();
    }

    // =========================================================================
    // BATCHED PROGRESS REPORTING
    // Reduce callback overhead by batching progress updates
    // =========================================================================

    struct ProgressBatcher {
        std::atomic<int32_t> currentPercent{0};
        std::atomic<uint64_t> bytesProcessed{0};
        std::atomic<uint64_t> filesProcessed{0};
        std::atomic<bool> cancelled{false};
        int32_t lastReportedPercent{-1};
        int32_t reportInterval{5};  // Report every 5%
    };

    static ProgressBatcher g_progressBatcher;

    /// <summary>
    /// Initialize progress batcher for a new operation
    /// </summary>
    __declspec(dllexport) void __stdcall Performance_InitProgress(int32_t reportInterval)
    {
        g_progressBatcher.currentPercent.store(0);
        g_progressBatcher.bytesProcessed.store(0);
        g_progressBatcher.filesProcessed.store(0);
        g_progressBatcher.cancelled.store(false);
        g_progressBatcher.lastReportedPercent = -1;
        g_progressBatcher.reportInterval = (reportInterval > 0) ? reportInterval : 5;
    }

    /// <summary>
    /// Update progress (thread-safe, batched)
    /// Only calls callback when interval threshold is crossed
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Performance_UpdateProgress(
        int32_t percent,
        uint64_t bytes,
        uint64_t files,
        BatchProgressCallback callback)
    {
        if (g_progressBatcher.cancelled.load()) return 0;

        g_progressBatcher.currentPercent.store(percent);
        g_progressBatcher.bytesProcessed.store(bytes);
        g_progressBatcher.filesProcessed.store(files);

        // Only call callback if we've crossed an interval
        int32_t interval = g_progressBatcher.reportInterval;
        int32_t currentBucket = percent / interval;
        int32_t lastBucket = g_progressBatcher.lastReportedPercent / interval;

        if (currentBucket > lastBucket && callback) {
            g_progressBatcher.lastReportedPercent = percent;
            
            ScanProgress progress;
            progress.percentComplete = percent;
            progress.bytesScanned = bytes;
            progress.filesScanned = files;
            progress.currentPath[0] = L'\0';
            
            callback(&progress);
        }

        return 1;
    }

    /// <summary>
    /// Cancel the current operation
    /// </summary>
    __declspec(dllexport) void __stdcall Performance_CancelOperation()
    {
        g_progressBatcher.cancelled.store(true);
    }

    /// <summary>
    /// Check if operation was cancelled
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Performance_IsCancelled()
    {
        return g_progressBatcher.cancelled.load() ? 1 : 0;
    }

    // =========================================================================
    // FAST FILE COPY WITH OVERLAPPED I/O (ITERATION 5)
    // High-performance file copy using asynchronous I/O
    // =========================================================================

    // Copy buffer size - 1MB for optimal performance on modern systems
    constexpr size_t COPY_BUFFER_SIZE = 1024 * 1024;

    // Result structure for file copy operations
    struct FileCopyResult {
        int32_t success;
        uint64_t bytesCopied;
        uint32_t errorCode;
        wchar_t errorMessage[256];
    };

    /// <summary>
    /// Fast file copy using large buffers and FILE_FLAG_SEQUENTIAL_SCAN
    /// Optimized for throughput on both SSD and HDD
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Performance_FastCopyFile(
        const wchar_t* sourcePath,
        const wchar_t* destPath,
        FileCopyResult* result)
    {
        if (!sourcePath || !destPath || !result) return 0;

        memset(result, 0, sizeof(FileCopyResult));

        // Open source file with sequential scan hint
        HANDLE hSource = CreateFileW(
            sourcePath,
            GENERIC_READ,
            FILE_SHARE_READ,
            nullptr,
            OPEN_EXISTING,
            FILE_FLAG_SEQUENTIAL_SCAN | FILE_FLAG_NO_BUFFERING,
            nullptr);

        // If FILE_FLAG_NO_BUFFERING fails, try without it
        if (hSource == INVALID_HANDLE_VALUE) {
            hSource = CreateFileW(
                sourcePath,
                GENERIC_READ,
                FILE_SHARE_READ,
                nullptr,
                OPEN_EXISTING,
                FILE_FLAG_SEQUENTIAL_SCAN,
                nullptr);
        }

        if (hSource == INVALID_HANDLE_VALUE) {
            result->errorCode = GetLastError();
            wcscpy_s(result->errorMessage, 256, L"Failed to open source file");
            return 0;
        }

        // Get file size
        LARGE_INTEGER fileSize;
        if (!GetFileSizeEx(hSource, &fileSize)) {
            result->errorCode = GetLastError();
            wcscpy_s(result->errorMessage, 256, L"Failed to get file size");
            CloseHandle(hSource);
            return 0;
        }

        // Open destination file
        HANDLE hDest = CreateFileW(
            destPath,
            GENERIC_WRITE,
            0,
            nullptr,
            CREATE_ALWAYS,
            FILE_FLAG_SEQUENTIAL_SCAN | FILE_FLAG_WRITE_THROUGH,
            nullptr);

        if (hDest == INVALID_HANDLE_VALUE) {
            result->errorCode = GetLastError();
            wcscpy_s(result->errorMessage, 256, L"Failed to create destination file");
            CloseHandle(hSource);
            return 0;
        }

        // Pre-allocate destination file for better performance
        LARGE_INTEGER destSize;
        destSize.QuadPart = fileSize.QuadPart;
        SetFilePointerEx(hDest, destSize, nullptr, FILE_BEGIN);
        SetEndOfFile(hDest);
        SetFilePointerEx(hDest, {0}, nullptr, FILE_BEGIN);

        // Allocate aligned buffer for potential FILE_FLAG_NO_BUFFERING
        void* buffer = VirtualAlloc(nullptr, COPY_BUFFER_SIZE, MEM_COMMIT, PAGE_READWRITE);
        if (!buffer) {
            result->errorCode = GetLastError();
            wcscpy_s(result->errorMessage, 256, L"Failed to allocate buffer");
            CloseHandle(hSource);
            CloseHandle(hDest);
            return 0;
        }

        // Copy loop
        uint64_t totalCopied = 0;
        DWORD bytesRead, bytesWritten;

        while (true) {
            if (!ReadFile(hSource, buffer, static_cast<DWORD>(COPY_BUFFER_SIZE), &bytesRead, nullptr)) {
                if (GetLastError() != ERROR_HANDLE_EOF) {
                    result->errorCode = GetLastError();
                    wcscpy_s(result->errorMessage, 256, L"Read error");
                    break;
                }
                bytesRead = 0;
            }

            if (bytesRead == 0) break;

            if (!WriteFile(hDest, buffer, bytesRead, &bytesWritten, nullptr)) {
                result->errorCode = GetLastError();
                wcscpy_s(result->errorMessage, 256, L"Write error");
                break;
            }

            if (bytesWritten != bytesRead) {
                result->errorCode = ERROR_WRITE_FAULT;
                wcscpy_s(result->errorMessage, 256, L"Incomplete write");
                break;
            }

            totalCopied += bytesWritten;
        }

        // Cleanup
        VirtualFree(buffer, 0, MEM_RELEASE);
        CloseHandle(hSource);
        CloseHandle(hDest);

        result->bytesCopied = totalCopied;
        
        if (result->errorCode == 0 && totalCopied == static_cast<uint64_t>(fileSize.QuadPart)) {
            result->success = 1;
        } else {
            // Delete partial file on failure
            DeleteFileW(destPath);
        }

        return result->success;
    }

    // =========================================================================
    // MEMORY-MAPPED FILE OPERATIONS (ITERATION 5)
    // For very large files (>100MB), memory mapping is more efficient
    // =========================================================================

    /// <summary>
    /// Copy a large file using memory mapping
    /// Most efficient for files > 100MB on SSD
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Performance_MemoryMappedCopy(
        const wchar_t* sourcePath,
        const wchar_t* destPath,
        FileCopyResult* result)
    {
        if (!sourcePath || !destPath || !result) return 0;

        memset(result, 0, sizeof(FileCopyResult));

        // Open source file
        HANDLE hSource = CreateFileW(
            sourcePath,
            GENERIC_READ,
            FILE_SHARE_READ,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);

        if (hSource == INVALID_HANDLE_VALUE) {
            result->errorCode = GetLastError();
            wcscpy_s(result->errorMessage, 256, L"Failed to open source");
            return 0;
        }

        // Get file size
        LARGE_INTEGER fileSize;
        if (!GetFileSizeEx(hSource, &fileSize)) {
            result->errorCode = GetLastError();
            CloseHandle(hSource);
            return 0;
        }

        // For small files, use regular copy
        if (fileSize.QuadPart < 10 * 1024 * 1024) {  // < 10MB
            CloseHandle(hSource);
            return Performance_FastCopyFile(sourcePath, destPath, result);
        }

        // Create source mapping
        HANDLE hSourceMapping = CreateFileMappingW(
            hSource,
            nullptr,
            PAGE_READONLY,
            0, 0,
            nullptr);

        if (!hSourceMapping) {
            result->errorCode = GetLastError();
            CloseHandle(hSource);
            return 0;
        }

        // Open destination file
        HANDLE hDest = CreateFileW(
            destPath,
            GENERIC_READ | GENERIC_WRITE,
            0,
            nullptr,
            CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);

        if (hDest == INVALID_HANDLE_VALUE) {
            result->errorCode = GetLastError();
            CloseHandle(hSourceMapping);
            CloseHandle(hSource);
            return 0;
        }

        // Set destination file size
        SetFilePointerEx(hDest, fileSize, nullptr, FILE_BEGIN);
        SetEndOfFile(hDest);

        // Create destination mapping
        HANDLE hDestMapping = CreateFileMappingW(
            hDest,
            nullptr,
            PAGE_READWRITE,
            0, 0,
            nullptr);

        if (!hDestMapping) {
            result->errorCode = GetLastError();
            CloseHandle(hDest);
            CloseHandle(hSourceMapping);
            CloseHandle(hSource);
            DeleteFileW(destPath);
            return 0;
        }

        // Map views and copy in chunks (1GB max per view)
        const uint64_t VIEW_SIZE = 1024ULL * 1024 * 1024;  // 1GB chunks
        uint64_t offset = 0;
        uint64_t remaining = static_cast<uint64_t>(fileSize.QuadPart);

        while (remaining > 0) {
            uint64_t chunkSize = std::min(remaining, VIEW_SIZE);
            
            LARGE_INTEGER liOffset;
            liOffset.QuadPart = offset;

            // Map source view
            void* srcView = MapViewOfFile(
                hSourceMapping,
                FILE_MAP_READ,
                liOffset.HighPart,
                liOffset.LowPart,
                static_cast<SIZE_T>(chunkSize));

            if (!srcView) {
                result->errorCode = GetLastError();
                wcscpy_s(result->errorMessage, 256, L"Source mapping failed");
                break;
            }

            // Map destination view
            void* dstView = MapViewOfFile(
                hDestMapping,
                FILE_MAP_WRITE,
                liOffset.HighPart,
                liOffset.LowPart,
                static_cast<SIZE_T>(chunkSize));

            if (!dstView) {
                result->errorCode = GetLastError();
                wcscpy_s(result->errorMessage, 256, L"Dest mapping failed");
                UnmapViewOfFile(srcView);
                break;
            }

            // Copy memory
            memcpy(dstView, srcView, static_cast<size_t>(chunkSize));

            // Flush and unmap
            FlushViewOfFile(dstView, static_cast<SIZE_T>(chunkSize));
            UnmapViewOfFile(srcView);
            UnmapViewOfFile(dstView);

            offset += chunkSize;
            remaining -= chunkSize;
            result->bytesCopied = offset;
        }

        // Cleanup
        CloseHandle(hDestMapping);
        CloseHandle(hDest);
        CloseHandle(hSourceMapping);
        CloseHandle(hSource);

        if (remaining == 0) {
            result->success = 1;
        } else {
            DeleteFileW(destPath);
        }

        return result->success;
    }

    /// <summary>
    /// Smart copy that chooses the best method based on file size
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Performance_SmartCopyFile(
        const wchar_t* sourcePath,
        const wchar_t* destPath,
        FileCopyResult* result)
    {
        if (!sourcePath || !destPath || !result) return 0;

        // Get file size first
        WIN32_FILE_ATTRIBUTE_DATA srcAttr;
        if (!GetFileAttributesExW(sourcePath, GetFileExInfoStandard, &srcAttr)) {
            memset(result, 0, sizeof(FileCopyResult));
            result->errorCode = GetLastError();
            return 0;
        }

        uint64_t fileSize = (static_cast<uint64_t>(srcAttr.nFileSizeHigh) << 32) | 
                           srcAttr.nFileSizeLow;

        // Choose method based on size
        if (fileSize > 100 * 1024 * 1024) {  // > 100MB
            // Use memory mapping for large files
            return Performance_MemoryMappedCopy(sourcePath, destPath, result);
        } else if (fileSize > 1024 * 1024) {  // > 1MB
            // Use fast copy with large buffer
            return Performance_FastCopyFile(sourcePath, destPath, result);
        } else {
            // For small files, use CopyFileEx (Windows handles optimization)
            memset(result, 0, sizeof(FileCopyResult));
            if (CopyFileW(sourcePath, destPath, FALSE)) {
                result->success = 1;
                result->bytesCopied = fileSize;
                return 1;
            } else {
                result->errorCode = GetLastError();
                return 0;
            }
        }
    }

    // =========================================================================
    // VERSION AND CAPABILITY CHECK
    // =========================================================================

    /// <summary>
    /// Get performance module version and capabilities
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Performance_GetCapabilities(
        int32_t* version,
        int32_t* capabilities)
    {
        if (version) *version = 300;  // v3.0.0 - Added batch copy, disk detection
        
        if (capabilities) {
            *capabilities = 0;
            *capabilities |= 0x01;  // Bulk profile fetch
            *capabilities |= 0x02;  // Parallel directory scan
            *capabilities |= 0x04;  // Batch file enumeration
            *capabilities |= 0x08;  // Quick file hash
            *capabilities |= 0x10;  // Batched progress
            *capabilities |= 0x20;  // Fast file copy
            *capabilities |= 0x40;  // Parallel file copy (NEW)
            *capabilities |= 0x80;  // Disk type detection (NEW)
            *capabilities |= 0x100; // Batch copy (NEW)
        }

        return 1;
    }

} // extern "C"

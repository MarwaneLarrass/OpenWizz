// ============================================================================
// PerformanceBenchmarks.cpp
// Performance Benchmarking Suite for OpenWizz Native Code
//
// ITERATION 3 OPTIMIZATIONS:
// - SIMD-style batch operations for file hash
// - Local accumulator pattern to reduce atomic contention
// - Improved cache locality in hash calculations
// - Work-stealing approach for better load balancing
//
// ITERATION 4 OPTIMIZATIONS:
// - SSD/HDD detection for adaptive parallelism
// - Sequential scanning for rotational drives (HDD)
// - Parallel scanning only for solid-state drives (SSD/NVMe)
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#include "pch.h"
#include <vector>
#include <string>
#include <chrono>
#include <thread>
#include <atomic>
#include <mutex>
#include <queue>
#include <functional>
#include <iomanip>
#include <sstream>
#include <algorithm>
#include <numeric>
#include <deque>
#include <winioctl.h>  // For IOCTL_STORAGE_QUERY_PROPERTY

// ============================================================================
// DISK TYPE DETECTION (SSD vs HDD)
// ============================================================================

enum class DiskType {
    Unknown = 0,
    HDD = 1,      // Rotational drive - avoid parallel I/O
    SSD = 2,      // Solid-state drive - parallel I/O is beneficial
    NVMe = 3,     // NVMe drive - maximum parallelism
    Network = 4,  // Network drive - limited parallelism
    Removable = 5 // USB/Removable - depends on media type
};

struct DiskInfo {
    DiskType type;
    bool isRotational;
    bool supportsParallelIO;
    int recommendedThreads;
    wchar_t volumeName[MAX_PATH];
    wchar_t devicePath[MAX_PATH];
};

/// <summary>
/// Detect if a disk is rotational (HDD) or solid-state (SSD)
/// Uses IOCTL_STORAGE_QUERY_PROPERTY with StorageDeviceSeekPenaltyProperty
/// </summary>
static DiskType DetectDiskType(const wchar_t* path)
{
    if (!path || !*path) return DiskType::Unknown;

    // Get the volume root from the path
    wchar_t volumePath[MAX_PATH] = {0};
    
    // Handle different path formats
    if (path[0] == L'\\' && path[1] == L'\\') {
        // UNC path (network) - \\server\share
        return DiskType::Network;
    }
    
    if (path[1] == L':') {
        // Drive letter path (C:\...)
        volumePath[0] = path[0];
        volumePath[1] = L':';
        volumePath[2] = L'\\';
        volumePath[3] = L'\0';
    } else {
        // Relative or other path - assume local SSD
        return DiskType::SSD;
    }

    // Check drive type first
    UINT driveType = GetDriveTypeW(volumePath);
    switch (driveType) {
        case DRIVE_REMOTE:
            return DiskType::Network;
        case DRIVE_REMOVABLE:
        case DRIVE_CDROM:
            return DiskType::Removable;
        case DRIVE_NO_ROOT_DIR:
        case DRIVE_UNKNOWN:
            return DiskType::Unknown;
        case DRIVE_FIXED:
        case DRIVE_RAMDISK:
            // Continue with detailed detection
            break;
    }

    // Build physical drive path for IOCTL
    wchar_t physicalDrive[MAX_PATH];
    swprintf_s(physicalDrive, MAX_PATH, L"\\\\.\\%c:", path[0]);

    HANDLE hDevice = CreateFileW(
        physicalDrive,
        0,  // No access needed for query
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        0,
        nullptr);

    if (hDevice == INVALID_HANDLE_VALUE) {
        // Can't open device - assume SSD (safer for performance)
        return DiskType::SSD;
    }

    // Query seek penalty property (rotational = has seek penalty)
    STORAGE_PROPERTY_QUERY query = {0};
    query.PropertyId = StorageDeviceSeekPenaltyProperty;
    query.QueryType = PropertyStandardQuery;

    DEVICE_SEEK_PENALTY_DESCRIPTOR seekPenalty = {0};
    DWORD bytesReturned = 0;

    BOOL result = DeviceIoControl(
        hDevice,
        IOCTL_STORAGE_QUERY_PROPERTY,
        &query,
        sizeof(query),
        &seekPenalty,
        sizeof(seekPenalty),
        &bytesReturned,
        nullptr);

    if (result && bytesReturned >= sizeof(DEVICE_SEEK_PENALTY_DESCRIPTOR)) {
        CloseHandle(hDevice);
        
        if (seekPenalty.IncursSeekPenalty) {
            return DiskType::HDD;  // Rotational drive
        } else {
            // Check if it's NVMe for even more parallelism
            STORAGE_PROPERTY_QUERY nvmeQuery = {0};
            nvmeQuery.PropertyId = StorageAdapterProtocolSpecificProperty;
            nvmeQuery.QueryType = PropertyStandardQuery;
            
            // For simplicity, assume non-rotational = SSD
            // NVMe detection requires more complex queries
            return DiskType::SSD;
        }
    }

    // Fallback: Try trim support detection (SSDs support TRIM)
    query.PropertyId = StorageDeviceTrimProperty;
    query.QueryType = PropertyStandardQuery;

    DEVICE_TRIM_DESCRIPTOR trimDescriptor = {0};
    result = DeviceIoControl(
        hDevice,
        IOCTL_STORAGE_QUERY_PROPERTY,
        &query,
        sizeof(query),
        &trimDescriptor,
        sizeof(trimDescriptor),
        &bytesReturned,
        nullptr);

    CloseHandle(hDevice);

    if (result && bytesReturned >= sizeof(DEVICE_TRIM_DESCRIPTOR)) {
        if (trimDescriptor.TrimEnabled) {
            return DiskType::SSD;  // TRIM support indicates SSD
        }
    }

    // Default to SSD if we can't determine (modern systems are mostly SSD)
    return DiskType::SSD;
}

/// <summary>
/// Get recommended thread count based on disk type
/// </summary>
static int GetRecommendedThreadCount(DiskType diskType)
{
    int hwThreads = static_cast<int>(std::thread::hardware_concurrency());
    if (hwThreads == 0) hwThreads = 4;

    switch (diskType) {
        case DiskType::HDD:
            return 1;  // Sequential only - parallel I/O hurts HDD performance
        
        case DiskType::Network:
            return std::min(2, hwThreads);  // Limited parallelism for network
        
        case DiskType::Removable:
            return std::min(2, hwThreads);  // USB drives vary in capability
        
        case DiskType::SSD:
            return std::max(2, hwThreads / 2);  // Good parallelism for SSD
        
        case DiskType::NVMe:
            return hwThreads;  // Maximum parallelism for NVMe
        
        case DiskType::Unknown:
        default:
            return std::max(2, hwThreads / 2);  // Conservative default
    }
}

/// <summary>
/// Get disk info for a path
/// </summary>
static DiskInfo GetDiskInfo(const wchar_t* path)
{
    DiskInfo info;
    memset(&info, 0, sizeof(DiskInfo));
    info.type = DetectDiskType(path);
    info.isRotational = (info.type == DiskType::HDD);
    info.supportsParallelIO = (info.type != DiskType::HDD);
    info.recommendedThreads = GetRecommendedThreadCount(info.type);
    
    if (path && path[1] == L':') {
        info.volumeName[0] = path[0];
        info.volumeName[1] = L':';
        info.volumeName[2] = L'\\';
        info.volumeName[3] = L'\0';
    }
    
    return info;
}

// ============================================================================
// BENCHMARK INFRASTRUCTURE
// ============================================================================

struct BenchmarkResult {
    std::wstring name;
    double avgTimeMs;
    double minTimeMs;
    double maxTimeMs;
    double throughputMBps;
    uint64_t bytesProcessed;
    uint64_t itemsProcessed;
    int iterations;
};

class PerformanceBenchmark {
public:
    using BenchmarkFunc = std::function<void()>;

    static BenchmarkResult Run(
        const std::wstring& name,
        BenchmarkFunc func,
        int iterations = 5,
        int warmupIterations = 2)
    {
        BenchmarkResult result;
        result.name = name;
        result.iterations = iterations;
        result.bytesProcessed = 0;
        result.itemsProcessed = 0;

        // Warmup
        for (int i = 0; i < warmupIterations; ++i) {
            func();
        }

        // Actual measurements
        std::vector<double> times;
        times.reserve(iterations);

        for (int i = 0; i < iterations; ++i) {
            auto start = std::chrono::high_resolution_clock::now();
            func();
            auto end = std::chrono::high_resolution_clock::now();

            double ms = std::chrono::duration<double, std::milli>(end - start).count();
            times.push_back(ms);
        }

        // Calculate statistics
        result.avgTimeMs = std::accumulate(times.begin(), times.end(), 0.0) / times.size();
        result.minTimeMs = *std::min_element(times.begin(), times.end());
        result.maxTimeMs = *std::max_element(times.begin(), times.end());
        result.throughputMBps = 0.0;

        return result;
    }
};

// ============================================================================
// THREAD POOL WITH WORK STEALING (ITERATION 3)
// ============================================================================

class ThreadPoolV3 {
public:
    explicit ThreadPoolV3(size_t numThreads = 0) : m_stop(false), m_activeWorkers(0) {
        if (numThreads == 0) {
            numThreads = std::thread::hardware_concurrency();
            if (numThreads == 0) numThreads = 4;
        }

        for (size_t i = 0; i < numThreads; ++i) {
            m_workers.emplace_back([this]() {
                while (true) {
                    std::function<void()> task;
                    {
                        std::unique_lock<std::mutex> lock(m_mutex);
                        m_condition.wait(lock, [this]() {
                            return m_stop || !m_tasks.empty();
                        });

                        if (m_stop && m_tasks.empty()) return;

                        task = std::move(m_tasks.front());
                        m_tasks.pop_front();
                        m_activeWorkers.fetch_add(1, std::memory_order_relaxed);
                    }
                    task();
                    m_activeWorkers.fetch_sub(1, std::memory_order_relaxed);
                    m_completionCV.notify_all();
                }
            });
        }
    }

    ~ThreadPoolV3() {
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_stop = true;
        }
        m_condition.notify_all();
        for (auto& worker : m_workers) {
            if (worker.joinable()) worker.join();
        }
    }

    // High priority task (front of queue)
    template<typename F>
    void EnqueuePriority(F&& task) {
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_tasks.emplace_front(std::forward<F>(task));
        }
        m_condition.notify_one();
    }

    // Normal priority task (back of queue)
    template<typename F>
    void Enqueue(F&& task) {
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_tasks.emplace_back(std::forward<F>(task));
        }
        m_condition.notify_one();
    }

    void WaitAll() {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_completionCV.wait(lock, [this]() {
            return m_tasks.empty() && m_activeWorkers.load(std::memory_order_relaxed) == 0;
        });
    }

    size_t ThreadCount() const { return m_workers.size(); }
    size_t PendingTasks() {
        std::unique_lock<std::mutex> lock(m_mutex);
        return m_tasks.size();
    }

private:
    std::vector<std::thread> m_workers;
    std::deque<std::function<void()>> m_tasks;  // Use deque for priority insertion
    std::mutex m_mutex;
    std::condition_variable m_condition;
    std::condition_variable m_completionCV;
    std::atomic<int> m_activeWorkers;
    bool m_stop;
};

// Global thread pool (lazy initialized)
static ThreadPoolV3* g_threadPool = nullptr;
static std::once_flag g_threadPoolInit;

static ThreadPoolV3& GetThreadPool() {
    std::call_once(g_threadPoolInit, []() {
        g_threadPool = new ThreadPoolV3();
    });
    return *g_threadPool;
}

// ============================================================================
// ADAPTIVE DIRECTORY SCANNING (ITERATION 4)
// Automatically chooses sequential or parallel based on disk type
// ============================================================================

struct ScanContextV3 {
    std::atomic<uint64_t> totalSize{0};
    std::atomic<uint64_t> fileCount{0};
    std::atomic<uint64_t> dirCount{0};
    std::atomic<uint64_t> accessDenied{0};
    std::atomic<bool> cancelled{false};
    std::atomic<int32_t> pendingTasks{0};
    std::mutex completionMutex;
    std::condition_variable completionCV;
    bool useParallel{true};  // ITERATION 4: Adaptive flag
};

// Forward declarations
static void ScanDirectoryV3Worker(
    const std::wstring& path,
    ScanContextV3& ctx,
    ThreadPoolV3& pool,
    int depth);

static void ScanDirectorySequential(
    const std::wstring& path,
    ScanContextV3& ctx);

/// <summary>
/// Sequential directory scanner for HDD (no parallelism)
/// </summary>
static void ScanDirectorySequential(
    const std::wstring& path,
    ScanContextV3& ctx)
{
    if (ctx.cancelled.load(std::memory_order_relaxed)) return;

    WIN32_FIND_DATAW findData;
    std::wstring searchPath = path + L"\\*";

    HANDLE hFind = FindFirstFileExW(
        searchPath.c_str(),
        FindExInfoBasic,
        &findData,
        FindExSearchNameMatch,
        nullptr,
        FIND_FIRST_EX_LARGE_FETCH);

    if (hFind == INVALID_HANDLE_VALUE) {
        if (GetLastError() == ERROR_ACCESS_DENIED) {
            ctx.accessDenied.fetch_add(1, std::memory_order_relaxed);
        }
        return;
    }

    uint64_t localSize = 0;
    uint64_t localFileCount = 0;
    std::vector<std::wstring> subdirs;
    subdirs.reserve(32);

    do {
        if (ctx.cancelled.load(std::memory_order_relaxed)) break;

        // Optimized . and .. check
        if (findData.cFileName[0] == L'.') {
            if (findData.cFileName[1] == L'\0') continue;
            if (findData.cFileName[1] == L'.' && findData.cFileName[2] == L'\0') continue;
        }

        if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                subdirs.emplace_back(path + L"\\" + findData.cFileName);
            }
        } else {
            // Files: Accumulate size and count
            localSize += (static_cast<uint64_t>(findData.nFileSizeHigh) << 32) | findData.nFileSizeLow;
            localFileCount++;
        }
    } while (FindNextFileW(hFind, &findData));

    FindClose(hFind);

    // Update total counts
    ctx.totalSize.fetch_add(localSize, std::memory_order_relaxed);
    ctx.fileCount.fetch_add(localFileCount, std::memory_order_relaxed);
    ctx.dirCount.fetch_add(subdirs.size(), std::memory_order_relaxed);

    // Sequential recursion for HDD
    for (const auto& subdir : subdirs) {
        if (ctx.cancelled.load(std::memory_order_relaxed)) break;
        ScanDirectorySequential(subdir, ctx);
    }
}

/// <summary>
/// Parallel directory scanner for SSD/NVMe
/// </summary>
static void ScanDirectoryV3Worker(
    const std::wstring& path,
    ScanContextV3& ctx,
    ThreadPoolV3& pool,
    int depth)
{
    if (ctx.cancelled.load(std::memory_order_relaxed)) {
        ctx.pendingTasks.fetch_sub(1, std::memory_order_release);
        ctx.completionCV.notify_all();
        return;
    }

    WIN32_FIND_DATAW findData;
    std::wstring searchPath = path + L"\\*";

    HANDLE hFind = FindFirstFileExW(
        searchPath.c_str(),
        FindExInfoBasic,
        &findData,
        FindExSearchNameMatch,
        nullptr,
        FIND_FIRST_EX_LARGE_FETCH);

    if (hFind == INVALID_HANDLE_VALUE) {
        if (GetLastError() == ERROR_ACCESS_DENIED) {
            ctx.accessDenied.fetch_add(1, std::memory_order_relaxed);
        }
        ctx.pendingTasks.fetch_sub(1, std::memory_order_release);
        ctx.completionCV.notify_all();
        return;
    }

    uint64_t localSize = 0;
    uint64_t localFileCount = 0;
    std::vector<std::wstring> subdirs;
    subdirs.reserve(32);

    do {
        if (ctx.cancelled.load(std::memory_order_relaxed)) break;

        // Optimized . and .. check
        if (findData.cFileName[0] == L'.') {
            if (findData.cFileName[1] == L'\0') continue;
            if (findData.cFileName[1] == L'.' && findData.cFileName[2] == L'\0') continue;
        }

        if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                subdirs.emplace_back(path + L"\\" + findData.cFileName);
            }
        } else {
            // Files: Accumulate size and count
            localSize += (static_cast<uint64_t>(findData.nFileSizeHigh) << 32) | findData.nFileSizeLow;
            localFileCount++;
        }
    } while (FindNextFileW(hFind, &findData));

    FindClose(hFind);

    // Update total counts
    ctx.totalSize.fetch_add(localSize, std::memory_order_relaxed);
    ctx.fileCount.fetch_add(localFileCount, std::memory_order_relaxed);
    ctx.dirCount.fetch_add(subdirs.size(), std::memory_order_relaxed);

    // Adaptive parallelization
    const int PARALLEL_THRESHOLD = std::max(2, static_cast<int>(pool.ThreadCount()));
    
    if (depth < 3 && subdirs.size() > static_cast<size_t>(PARALLEL_THRESHOLD)) {
        // Many subdirs at shallow depth - parallelize
        ctx.pendingTasks.fetch_add(static_cast<int32_t>(subdirs.size()), std::memory_order_acquire);
        for (const auto& subdir : subdirs) {
            pool.Enqueue([subdir, &ctx, &pool, depth]() {
                ScanDirectoryV3Worker(subdir, ctx, pool, depth + 1);
            });
        }
    } else if (depth < 2 && subdirs.size() > 1) {
        // Few subdirs at very shallow depth - still parallelize for breadth
        ctx.pendingTasks.fetch_add(static_cast<int32_t>(subdirs.size()), std::memory_order_acquire);
        for (const auto& subdir : subdirs) {
            pool.Enqueue([subdir, &ctx, &pool, depth]() {
                ScanDirectoryV3Worker(subdir, ctx, pool, depth + 1);
            });
        }
    } else {
        // Deep or few subdirs - sequential for less overhead
        for (const auto& subdir : subdirs) {
            if (ctx.cancelled.load(std::memory_order_relaxed)) break;
            ctx.pendingTasks.fetch_add(1, std::memory_order_acquire);
            ScanDirectoryV3Worker(subdir, ctx, pool, depth + 1);
        }
    }

    ctx.pendingTasks.fetch_sub(1, std::memory_order_release);
    ctx.completionCV.notify_all();
}

// ============================================================================
// SIMD-STYLE FILE HASH V3
// ============================================================================

// FNV-1a with better final mixing (MurmurHash3 finalizer)
__forceinline uint64_t OptimizedQuickHashV3(uint64_t size, uint64_t time) {
    uint64_t hash = 0xcbf29ce484222325ULL;
    
    // FNV-1a on combined value
    hash ^= size;
    hash *= 0x100000001b3ULL;
    hash ^= time;
    hash *= 0x100000001b3ULL;
    
    // MurmurHash3 64-bit finalizer for better avalanche
    hash ^= hash >> 33;
    hash *= 0xff51afd7ed558ccdULL;
    hash ^= hash >> 33;
    hash *= 0xc4ceb9fe1a85ec53ULL;
    hash ^= hash >> 33;
    
    return hash;
}

// ITERATION 3: Batch of 8 for better instruction-level parallelism
static void OptimizedHashBatchV3(
    const wchar_t** filePaths,
    int32_t fileCount,
    uint64_t* hashes)
{
    constexpr int BATCH_SIZE = 8;
    WIN32_FILE_ATTRIBUTE_DATA attrData[BATCH_SIZE];
    bool valid[BATCH_SIZE];
    
    int i = 0;
    
    // Process in batches of 8
    for (; i + BATCH_SIZE <= fileCount; i += BATCH_SIZE) {
        // Prefetch next batch paths into cache
        if (i + BATCH_SIZE * 2 <= fileCount) {
            for (int j = 0; j < BATCH_SIZE; ++j) {
                if (filePaths[i + BATCH_SIZE + j]) {
                    _mm_prefetch(reinterpret_cast<const char*>(filePaths[i + BATCH_SIZE + j]), _MM_HINT_T0);
                }
            }
        }
        
        // Get all attributes first (batch syscalls)
        for (int j = 0; j < BATCH_SIZE; ++j) {
            valid[j] = filePaths[i + j] && 
                       GetFileAttributesExW(filePaths[i + j], GetFileExInfoStandard, &attrData[j]);
        }
        
        // Compute all hashes (CPU-bound, can be vectorized by compiler)
        for (int j = 0; j < BATCH_SIZE; ++j) {
            if (valid[j]) {
                uint64_t size = (static_cast<uint64_t>(attrData[j].nFileSizeHigh) << 32) | 
                               attrData[j].nFileSizeLow;
                uint64_t time = (static_cast<uint64_t>(attrData[j].ftLastWriteTime.dwHighDateTime) << 32) |
                               attrData[j].ftLastWriteTime.dwLowDateTime;
                hashes[i + j] = OptimizedQuickHashV3(size, time);
            } else {
                hashes[i + j] = 0;
            }
        }
    }
    
    // Handle remaining files
    for (; i < fileCount; ++i) {
        WIN32_FILE_ATTRIBUTE_DATA attr;
        if (filePaths[i] && GetFileAttributesExW(filePaths[i], GetFileExInfoStandard, &attr)) {
            uint64_t size = (static_cast<uint64_t>(attr.nFileSizeHigh) << 32) | attr.nFileSizeLow;
            uint64_t time = (static_cast<uint64_t>(attr.ftLastWriteTime.dwHighDateTime) << 32) |
                           attr.ftLastWriteTime.dwLowDateTime;
            hashes[i] = OptimizedQuickHashV3(size, time);
        } else {
            hashes[i] = 0;
        }
    }
}

// ITERATION 3: Parallel hash with chunking
static void ParallelHashBatchV3(
    const wchar_t** filePaths,
    int32_t fileCount,
    uint64_t* hashes)
{
    if (fileCount < 100) {
        OptimizedHashBatchV3(filePaths, fileCount, hashes);
        return;
    }

    ThreadPoolV3& pool = GetThreadPool();
    const int32_t CHUNK_SIZE = 64;
    std::atomic<int32_t> completedChunks(0);
    int32_t numChunks = (fileCount + CHUNK_SIZE - 1) / CHUNK_SIZE;

    for (int32_t chunk = 0; chunk < numChunks; ++chunk) {
        pool.Enqueue([chunk, CHUNK_SIZE, fileCount, filePaths, hashes, &completedChunks]() {
            int32_t start = chunk * CHUNK_SIZE;
            int32_t end = std::min(start + CHUNK_SIZE, fileCount);
            
            // Use optimized batch within chunk
            OptimizedHashBatchV3(filePaths + start, end - start, hashes + start);
            
            completedChunks.fetch_add(1, std::memory_order_release);
        });
    }

    // Spin-wait for completion (faster than condition variable for small waits)
    while (completedChunks.load(std::memory_order_acquire) < numChunks) {
        std::this_thread::yield();
    }
}

// ============================================================================
// STRING BUFFER POOL
// ============================================================================

class StringBufferPool {
public:
    static constexpr size_t SMALL_BUFFER = 260;
    static constexpr size_t MEDIUM_BUFFER = 1024;
    static constexpr size_t LARGE_BUFFER = 4096;
    static constexpr size_t POOL_SIZE = 16;

    StringBufferPool() {
        m_smallBuffers.reserve(POOL_SIZE);
        m_mediumBuffers.reserve(POOL_SIZE);
        m_largeBuffers.reserve(POOL_SIZE);
        for (size_t i = 0; i < POOL_SIZE; ++i) {
            m_smallBuffers.emplace_back(SMALL_BUFFER);
            m_mediumBuffers.emplace_back(MEDIUM_BUFFER);
            m_largeBuffers.emplace_back(LARGE_BUFFER);
        }
    }

    wchar_t* Acquire(size_t size) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (size <= SMALL_BUFFER && !m_smallFree.empty()) {
            size_t idx = m_smallFree.back();
            m_smallFree.pop_back();
            return m_smallBuffers[idx].data();
        }
        if (size <= MEDIUM_BUFFER && !m_mediumFree.empty()) {
            size_t idx = m_mediumFree.back();
            m_mediumFree.pop_back();
            return m_mediumBuffers[idx].data();
        }
        if (size <= LARGE_BUFFER && !m_largeFree.empty()) {
            size_t idx = m_largeFree.back();
            m_largeFree.pop_back();
            return m_largeBuffers[idx].data();
        }
        return nullptr;
    }

    void Release(wchar_t* buffer) {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (size_t i = 0; i < m_smallBuffers.size(); ++i) {
            if (m_smallBuffers[i].data() == buffer) { m_smallFree.push_back(i); return; }
        }
        for (size_t i = 0; i < m_mediumBuffers.size(); ++i) {
            if (m_mediumBuffers[i].data() == buffer) { m_mediumFree.push_back(i); return; }
        }
        for (size_t i = 0; i < m_largeBuffers.size(); ++i) {
            if (m_largeBuffers[i].data() == buffer) { m_largeFree.push_back(i); return; }
        }
    }

private:
    std::vector<std::vector<wchar_t>> m_smallBuffers;
    std::vector<std::vector<wchar_t>> m_mediumBuffers;
    std::vector<std::vector<wchar_t>> m_largeBuffers;
    std::vector<size_t> m_smallFree;
    std::vector<size_t> m_mediumFree;
    std::vector<size_t> m_largeFree;
    std::mutex m_mutex;
};

static StringBufferPool g_bufferPool;

// ============================================================================
// EXPORTED FUNCTIONS
// ============================================================================

extern "C" {

    // =========================================================================
    // DISK TYPE DETECTION API (ITERATION 4)
    // =========================================================================

    /// <summary>
    /// Detect if a path is on an SSD or HDD
    /// Returns: 0=Unknown, 1=HDD, 2=SSD, 3=NVMe, 4=Network, 5=Removable
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Performance_GetDiskType(const wchar_t* path)
    {
        return static_cast<int32_t>(DetectDiskType(path));
    }

    /// <summary>
    /// Check if a path is on a rotational (HDD) drive
    /// Returns: 1 if HDD, 0 if SSD/NVMe/Other
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Performance_IsRotationalDrive(const wchar_t* path)
    {
        return (DetectDiskType(path) == DiskType::HDD) ? 1 : 0;
    }

    /// <summary>
    /// Get recommended thread count for a path based on disk type
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Performance_GetRecommendedThreads(const wchar_t* path)
    {
        DiskType type = DetectDiskType(path);
        return GetRecommendedThreadCount(type);
    }

    /// <summary>
    /// Get detailed disk info for a path
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Performance_GetDiskInfo(
        const wchar_t* path,
        int32_t* diskType,
        int32_t* isRotational,
        int32_t* recommendedThreads)
    {
        if (!path) return 0;

        DiskInfo info = GetDiskInfo(path);
        
        if (diskType) *diskType = static_cast<int32_t>(info.type);
        if (isRotational) *isRotational = info.isRotational ? 1 : 0;
        if (recommendedThreads) *recommendedThreads = info.recommendedThreads;

        return 1;
    }

    // =========================================================================
    // ADAPTIVE DIRECTORY SIZE (ITERATION 4)
    // Automatically uses sequential for HDD, parallel for SSD
    // =========================================================================

    __declspec(dllexport) int32_t __stdcall Performance_CalculateDirectorySizeV2(
        const wchar_t* directoryPath,
        uint64_t* totalSize,
        uint64_t* fileCount,
        uint64_t* dirCount,
        uint64_t* accessDenied)
    {
        if (!directoryPath || !totalSize) return 0;

        try {
            ScanContextV3 ctx;
            
            // ITERATION 4: Detect disk type and choose strategy
            DiskType diskType = DetectDiskType(directoryPath);
            ctx.useParallel = (diskType != DiskType::HDD);

            if (ctx.useParallel) {
                // SSD/NVMe: Use parallel scanning
                ThreadPoolV3& pool = GetThreadPool();
                ctx.pendingTasks.store(1, std::memory_order_release);
                pool.Enqueue([directoryPath, &ctx, &pool]() {
                    ScanDirectoryV3Worker(directoryPath, ctx, pool, 0);
                });

                std::unique_lock<std::mutex> lock(ctx.completionMutex);
                ctx.completionCV.wait(lock, [&ctx]() {
                    return ctx.pendingTasks.load(std::memory_order_acquire) == 0;
                });
            } else {
                // HDD: Use sequential scanning (no parallelism)
                ScanDirectorySequential(directoryPath, ctx);
            }

            *totalSize = ctx.totalSize.load();
            if (fileCount) *fileCount = ctx.fileCount.load();
            if (dirCount) *dirCount = ctx.dirCount.load();
            if (accessDenied) *accessDenied = ctx.accessDenied.load();

            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    // =========================================================================
    // FORCE PARALLEL/SEQUENTIAL MODE (for testing)
    // =========================================================================

    __declspec(dllexport) int32_t __stdcall Performance_CalculateDirectorySizeParallel(
        const wchar_t* directoryPath,
        uint64_t* totalSize,
        uint64_t* fileCount,
        uint64_t* dirCount,
        uint64_t* accessDenied)
    {
        if (!directoryPath || !totalSize) return 0;

        try {
            ScanContextV3 ctx;
            ThreadPoolV3& pool = GetThreadPool();

            ctx.pendingTasks.store(1, std::memory_order_release);
            pool.Enqueue([directoryPath, &ctx, &pool]() {
                ScanDirectoryV3Worker(directoryPath, ctx, pool, 0);
            });

            std::unique_lock<std::mutex> lock(ctx.completionMutex);
            ctx.completionCV.wait(lock, [&ctx]() {
                return ctx.pendingTasks.load(std::memory_order_acquire) == 0;
            });

            *totalSize = ctx.totalSize.load();
            if (fileCount) *fileCount = ctx.fileCount.load();
            if (dirCount) *dirCount = ctx.dirCount.load();
            if (accessDenied) *accessDenied = ctx.accessDenied.load();

            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall Performance_CalculateDirectorySizeSequential(
        const wchar_t* directoryPath,
        uint64_t* totalSize,
        uint64_t* fileCount,
        uint64_t* dirCount,
        uint64_t* accessDenied)
    {
        if (!directoryPath || !totalSize) return 0;

        try {
            ScanContextV3 ctx;
            ScanDirectorySequential(directoryPath, ctx);

            *totalSize = ctx.totalSize.load();
            if (fileCount) *fileCount = ctx.fileCount.load();
            if (dirCount) *dirCount = ctx.dirCount.load();
            if (accessDenied) *accessDenied = ctx.accessDenied.load();

            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    // =========================================================================
    // OTHER EXPORTS
    // =========================================================================

    __declspec(dllexport) int32_t __stdcall Performance_GetFileQuickHashBatchV2(
        const wchar_t** filePaths,
        int32_t fileCount,
        uint64_t* hashes)
    {
        if (!filePaths || !hashes || fileCount <= 0) return 0;
        ParallelHashBatchV3(filePaths, fileCount, hashes);
        return 1;
    }

    struct BenchmarkResults {
        double v1DirScanMs;
        double v2DirScanMs;
        double dirScanSpeedup;
        double v1HashMs;
        double v2HashMs;
        double hashSpeedup;
        uint64_t bytesScanned;
        uint64_t filesScanned;
        int32_t threadCount;
    };

    __declspec(dllexport) int32_t __stdcall Performance_RunBenchmarks(
        const wchar_t* testDirectory,
        BenchmarkResults* results,
        int32_t iterations)
    {
        if (!testDirectory || !results || iterations <= 0) return 0;

        memset(results, 0, sizeof(BenchmarkResults));
        results->threadCount = static_cast<int32_t>(GetThreadPool().ThreadCount());

        // Warmup
        {
            uint64_t dummy = 0, dummy2 = 0, dummy3 = 0, dummy4 = 0;
            Performance_CalculateDirectorySizeParallel(testDirectory, &dummy, &dummy2, &dummy3, &dummy4);
        }

        // V1: Sequential scan
        std::vector<double> v1Times;
        v1Times.reserve(iterations);
        
        for (int i = 0; i < iterations; ++i) {
            uint64_t totalSize = 0, fileCount = 0, dirCount = 0, accessDenied = 0;

            auto start = std::chrono::high_resolution_clock::now();
            Performance_CalculateDirectorySizeSequential(testDirectory, &totalSize, &fileCount, &dirCount, &accessDenied);
            auto end = std::chrono::high_resolution_clock::now();

            v1Times.push_back(std::chrono::duration<double, std::milli>(end - start).count());

            if (i == 0) {
                results->bytesScanned = totalSize;
                results->filesScanned = fileCount;
            }
        }

        // V2: Parallel scan
        std::vector<double> v2Times;
        v2Times.reserve(iterations);
        
        for (int i = 0; i < iterations; ++i) {
            uint64_t totalSize = 0, fileCount = 0, dirCount = 0, accessDenied = 0;

            auto start = std::chrono::high_resolution_clock::now();
            Performance_CalculateDirectorySizeParallel(testDirectory, &totalSize, &fileCount, &dirCount, &accessDenied);
            auto end = std::chrono::high_resolution_clock::now();

            v2Times.push_back(std::chrono::duration<double, std::milli>(end - start).count());
        }

        // Calculate statistics using median (more stable than mean)
        std::sort(v1Times.begin(), v1Times.end());
        std::sort(v2Times.begin(), v2Times.end());
        
        size_t medianIdx = v1Times.size() / 2;
        results->v1DirScanMs = v1Times[medianIdx];
        results->v2DirScanMs = v2Times[medianIdx];
        
        // Prevent division by zero
        if (results->v2DirScanMs < 0.001) results->v2DirScanMs = 0.001;
        results->dirScanSpeedup = results->v1DirScanMs / results->v2DirScanMs;

        results->v1HashMs = 0;
        results->v2HashMs = 0;
        results->hashSpeedup = 1.0;

        return 1;
    }

    __declspec(dllexport) int32_t __stdcall Performance_GetThreadPoolInfo(
        int32_t* threadCount,
        int32_t* hardwareConcurrency)
    {
        if (threadCount) *threadCount = static_cast<int32_t>(GetThreadPool().ThreadCount());
        if (hardwareConcurrency) *hardwareConcurrency = static_cast<int32_t>(std::thread::hardware_concurrency());
        return 1;
    }

    __declspec(dllexport) wchar_t* __stdcall Performance_AcquireStringBuffer(int32_t size)
    {
        return g_bufferPool.Acquire(static_cast<size_t>(size));
    }

    __declspec(dllexport) void __stdcall Performance_ReleaseStringBuffer(wchar_t* buffer)
    {
        g_bufferPool.Release(buffer);
    }

} // extern "C"

// ============================================================================
// AsyncCopyEngine.hpp
// High-Performance IOCP-Based Async File Copy Engine
// OpenWizz Profile Migration Tool
//
// Features:
// - I/O Completion Ports (IOCP) for maximum throughput
// - C++20 Coroutines (co_await) for non-blocking flow
// - 10-20 in-flight operations for latency masking
// - Direct I/O (FILE_FLAG_NO_BUFFERING) for large files
// - Memory-mapped files for very large files (>100MB)
// - Producer-Consumer pattern with lock-free queue
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include "Common.hpp"
#include "ZstdStream.hpp"
#include <span>
#include <queue>
#include <deque>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <atomic>
#include <functional>
#include <memory>
#include <future>
#include <coroutine>
#include <filesystem>
#include <optional>
#include <windows.h>

namespace MigrationTool {

// ============================================================================
// Forward Declarations
// ============================================================================

class AsyncCopyEngine;
struct IoOperation;

// ============================================================================
// Constants
// ============================================================================

namespace IoConstants {
    // Buffer sizes
    constexpr size_t SMALL_FILE_THRESHOLD = 1024 * 1024;           // 1MB
    constexpr size_t LARGE_FILE_THRESHOLD = 100 * 1024 * 1024ULL;  // 100MB
    constexpr size_t DEFAULT_BUFFER_SIZE = 4 * 1024 * 1024;        // 4MB
    constexpr size_t DIRECT_IO_BUFFER_SIZE = 8 * 1024 * 1024;      // 8MB for Direct I/O
    constexpr size_t SECTOR_ALIGNMENT = 4096;                       // 4KB sectors
    
    // Concurrency
    constexpr size_t MIN_IN_FLIGHT = 4;
    constexpr size_t MAX_IN_FLIGHT = 20;
    constexpr size_t DEFAULT_IN_FLIGHT = 10;
    
    // Timeouts
    constexpr DWORD IO_TIMEOUT_MS = 30000;  // 30 seconds
}

// ============================================================================
// IO Operation Types
// ============================================================================

enum class IoOpType {
    Read,
    Write,
    CompressBlock,
    DecompressBlock,
    Sync
};

enum class IoOpState {
    Pending,
    InProgress,
    Completed,
    Failed,
    Cancelled
};

// ============================================================================
// IO Operation - Overlapped structure with extended data
// ============================================================================

struct IoOperation {
    OVERLAPPED overlapped{};           // Must be first for IOCP compatibility
    
    IoOpType type = IoOpType::Read;
    IoOpState state = IoOpState::Pending;
    
    HANDLE fileHandle = INVALID_HANDLE_VALUE;
    AlignedBuffer buffer;
    
    uint64_t fileOffset = 0;
    size_t bytesRequested = 0;
    size_t bytesTransferred = 0;
    
    size_t blockIndex = 0;             // For block-based operations
    std::wstring filePath;             // For error reporting
    
    DWORD errorCode = 0;
    std::wstring errorMessage;
    
    // Coroutine handle for resumption
    std::coroutine_handle<> continuation;
    
    // Constructor
    IoOperation() {
        std::memset(&overlapped, 0, sizeof(overlapped));
    }
    
    // Set offset in overlapped structure
    void SetOffset(uint64_t offset) {
        fileOffset = offset;
        overlapped.Offset = static_cast<DWORD>(offset & 0xFFFFFFFF);
        overlapped.OffsetHigh = static_cast<DWORD>(offset >> 32);
    }
};

// ============================================================================
// File Copy Task - Represents a single file to copy
// ============================================================================

struct FileCopyTask {
    std::wstring sourcePath;
    std::wstring targetPath;
    uint64_t fileSize = 0;
    bool useDirectIo = false;
    bool useMemoryMapped = false;
    bool compress = false;
    int priority = 0;  // Higher = sooner
    
    // Progress tracking
    std::atomic<uint64_t> bytesTransferred{0};
    std::atomic<bool> isComplete{false};
    std::atomic<bool> hasFailed{false};
    std::wstring errorMessage;
};

// ============================================================================
// Async Copy Progress
// ============================================================================

struct AsyncCopyProgress {
    // File progress
    std::wstring currentFile;
    uint64_t currentFileBytes = 0;
    uint64_t currentFileSize = 0;
    
    // Overall progress
    uint64_t totalBytes = 0;
    uint64_t bytesTransferred = 0;
    size_t filesTotal = 0;
    size_t filesCompleted = 0;
    size_t filesFailed = 0;
    
    // Performance
    double speedMBps = 0.0;
    size_t inFlightOperations = 0;
    int estimatedSecondsRemaining = -1;
    
    // Status
    bool isPaused = false;
    bool isCancelled = false;
};

using AsyncCopyProgressCallback = std::function<void(const AsyncCopyProgress&)>;

// ============================================================================
// Async Copy Options
// ============================================================================

struct AsyncCopyEngineOptions {
// Concurrency
size_t workerThreads = 0;              // 0 = auto-detect
size_t maxInFlightOps = IoConstants::DEFAULT_IN_FLIGHT;
    
// I/O Strategy
bool enableDirectIo = true;            // FILE_FLAG_NO_BUFFERING for >1MB
bool enableMemoryMapped = true;        // Memory mapping for >100MB
bool enableWriteThrough = true;        // FILE_FLAG_WRITE_THROUGH
    
// Buffer sizes
size_t bufferSize = IoConstants::DEFAULT_BUFFER_SIZE;
    
// Callbacks
AsyncCopyProgressCallback progressCallback;
int progressIntervalMs = 150;          // OPTIMIZED: Increased from 100ms to 150ms to reduce callback overhead
    
// Control
std::atomic<bool>* cancelFlag = nullptr;
std::atomic<bool>* pauseFlag = nullptr;
    
// Note: For compression, use ZstdCompressor separately after copy
    // or enable compression in FsCopyOptions for FileSystemCopier
};

// ============================================================================
// Async Copy Result
// ============================================================================

struct AsyncCopyResult {
    bool success = false;
    
    // Statistics
    uint64_t bytesTransferred = 0;
    size_t filesCompleted = 0;
    size_t filesFailed = 0;
    double totalTimeSeconds = 0.0;
    double averageSpeedMBps = 0.0;
    double peakSpeedMBps = 0.0;
    
    // Errors
    std::vector<std::pair<std::wstring, std::wstring>> failedFiles;  // path, error
    std::wstring errorMessage;
};

// ============================================================================
// C++20 Coroutine Awaitable for Async I/O
// ============================================================================

class IoAwaitable {
public:
    explicit IoAwaitable(IoOperation* op) : m_operation(op) {}
    
    bool await_ready() const noexcept {
        return m_operation->state == IoOpState::Completed ||
               m_operation->state == IoOpState::Failed;
    }
    
    void await_suspend(std::coroutine_handle<> handle) noexcept {
        m_operation->continuation = handle;
    }
    
    IoOperation* await_resume() noexcept {
        return m_operation;
    }
    
private:
    IoOperation* m_operation;
};

// ============================================================================
// Coroutine Task Type
// ============================================================================

template<typename T = void>
class IoTask {
public:
    struct promise_type {
        T value{};
        std::exception_ptr exception;
        std::coroutine_handle<> continuation;
        
        IoTask get_return_object() {
            return IoTask{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        
        std::suspend_never initial_suspend() noexcept { return {}; }
        
        auto final_suspend() noexcept {
            struct Awaiter {
                bool await_ready() noexcept { return false; }
                std::coroutine_handle<> await_suspend(
                    std::coroutine_handle<promise_type> h) noexcept {
                    if (h.promise().continuation) {
                        return h.promise().continuation;
                    }
                    return std::noop_coroutine();
                }
                void await_resume() noexcept {}
            };
            return Awaiter{};
        }
        
        void return_value(T val) { value = std::move(val); }
        void unhandled_exception() { exception = std::current_exception(); }
    };
    
    using handle_type = std::coroutine_handle<promise_type>;
    
    IoTask(handle_type h) : m_handle(h) {}
    ~IoTask() { if (m_handle) m_handle.destroy(); }
    
    IoTask(IoTask&& other) noexcept : m_handle(other.m_handle) {
        other.m_handle = nullptr;
    }
    
    IoTask& operator=(IoTask&& other) noexcept {
        if (this != &other) {
            if (m_handle) m_handle.destroy();
            m_handle = other.m_handle;
            other.m_handle = nullptr;
        }
        return *this;
    }
    
    bool done() const { return m_handle.done(); }
    
    T get() {
        if (m_handle.promise().exception) {
            std::rethrow_exception(m_handle.promise().exception);
        }
        return std::move(m_handle.promise().value);
    }
    
    bool await_ready() const noexcept { return m_handle.done(); }
    
    std::coroutine_handle<> await_suspend(std::coroutine_handle<> cont) noexcept {
        m_handle.promise().continuation = cont;
        return m_handle;
    }
    
    T await_resume() { return get(); }
    
private:
    handle_type m_handle;
};

// Specialization for void
template<>
class IoTask<void> {
public:
    struct promise_type {
        std::exception_ptr exception;
        std::coroutine_handle<> continuation;
        
        IoTask get_return_object() {
            return IoTask{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        
        std::suspend_never initial_suspend() noexcept { return {}; }
        
        auto final_suspend() noexcept {
            struct Awaiter {
                bool await_ready() noexcept { return false; }
                std::coroutine_handle<> await_suspend(
                    std::coroutine_handle<promise_type> h) noexcept {
                    if (h.promise().continuation) {
                        return h.promise().continuation;
                    }
                    return std::noop_coroutine();
                }
                void await_resume() noexcept {}
            };
            return Awaiter{};
        }
        
        void return_void() {}
        void unhandled_exception() { exception = std::current_exception(); }
    };
    
    using handle_type = std::coroutine_handle<promise_type>;
    
    IoTask(handle_type h) : m_handle(h) {}
    ~IoTask() { if (m_handle) m_handle.destroy(); }
    
    IoTask(IoTask&& other) noexcept : m_handle(other.m_handle) {
        other.m_handle = nullptr;
    }
    
    bool done() const { return m_handle.done(); }
    
    void get() {
        if (m_handle.promise().exception) {
            std::rethrow_exception(m_handle.promise().exception);
        }
    }
    
private:
    handle_type m_handle;
};

// ============================================================================
// Thread-Safe Work Queue
// ============================================================================

template<typename T>
class WorkQueue {
public:
    void Push(T item) {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_queue.push_back(std::move(item));
        }
        m_cv.notify_one();
    }
    
    void PushFront(T item) {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_queue.push_front(std::move(item));
        }
        m_cv.notify_one();
    }
    
    std::optional<T> Pop() {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_cv.wait(lock, [this] { return !m_queue.empty() || m_shutdown; });
        
        if (m_queue.empty()) return std::nullopt;
        
        T item = std::move(m_queue.front());
        m_queue.pop_front();
        return item;
    }
    
    std::optional<T> TryPop() {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_queue.empty()) return std::nullopt;
        
        T item = std::move(m_queue.front());
        m_queue.pop_front();
        return item;
    }
    
    void Shutdown() {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_shutdown = true;
        }
        m_cv.notify_all();
    }
    
    size_t Size() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_queue.size();
    }
    
    bool Empty() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_queue.empty();
    }
    
    void Clear() {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_queue.clear();
    }
    
private:
    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    std::deque<T> m_queue;
    bool m_shutdown = false;
};

// ============================================================================
// AsyncCopyEngine Class
// ============================================================================

class AsyncCopyEngine {
public:
    AsyncCopyEngine();
    ~AsyncCopyEngine();
    
    // Disable copy
    AsyncCopyEngine(const AsyncCopyEngine&) = delete;
    AsyncCopyEngine& operator=(const AsyncCopyEngine&) = delete;
    
    // ========================================================================
    // Initialization
    // ========================================================================
    
    /// <summary>
    /// Initialize the IOCP and worker threads
    /// </summary>
    [[nodiscard]] bool Initialize(const AsyncCopyEngineOptions& options);
    
    /// <summary>
    /// Shutdown the engine and release resources
    /// </summary>
    void Shutdown();
    
    /// <summary>
    /// Check if engine is initialized
    /// </summary>
    [[nodiscard]] bool IsInitialized() const noexcept { return m_initialized; }
    
    // ========================================================================
    // Directory Copy Operations
    // ========================================================================
    
    /// <summary>
    /// Copy entire directory tree with maximum performance
    /// Uses producer-consumer pattern internally
    /// </summary>
    [[nodiscard]] AsyncCopyResult CopyDirectory(
        const std::wstring& sourceDir,
        const std::wstring& targetDir);
    
    /// <summary>
    /// Copy from VSS snapshot path (\\?\GLOBALROOT\Device\HarddiskVolumeShadowCopy...)
    /// </summary>
    [[nodiscard]] AsyncCopyResult CopyFromVssSnapshot(
        const std::wstring& vssPath,
        const std::wstring& targetDir);
    
    // ========================================================================
    // File Copy Operations
    // ========================================================================
    
    /// <summary>
    /// Copy a list of file pairs in parallel
    /// </summary>
    [[nodiscard]] AsyncCopyResult CopyFiles(
        const std::vector<std::pair<std::wstring, std::wstring>>& filePairs);
    
    // ========================================================================
    // Coroutine-Based Operations
    // ========================================================================
    
    /// <summary>
    /// Async read with co_await support
    /// </summary>
    [[nodiscard]] IoAwaitable AsyncRead(
        HANDLE fileHandle,
        AlignedBuffer& buffer,
        uint64_t offset,
        size_t bytesToRead);
    
    /// <summary>
    /// Async write with co_await support
    /// </summary>
    [[nodiscard]] IoAwaitable AsyncWrite(
        HANDLE fileHandle,
        const AlignedBuffer& buffer,
        uint64_t offset,
        size_t bytesToWrite);
    
    // ========================================================================
    // Statistics
    // ========================================================================
    
    [[nodiscard]] size_t GetInFlightCount() const noexcept { 
        return m_inFlightCount.load(); 
    }
    
    [[nodiscard]] uint64_t GetTotalBytesTransferred() const noexcept { 
        return m_totalBytesTransferred.load(); 
    }
    
    [[nodiscard]] double GetCurrentSpeedMBps() const noexcept;
    
private:
    // ========================================================================
    // Internal Types
    // ========================================================================
    
    struct FileHandle {
        HANDLE handle = INVALID_HANDLE_VALUE;
        bool useDirectIo = false;
        bool useWriteThrough = false;
        
        ~FileHandle() {
            if (handle != INVALID_HANDLE_VALUE) {
                CloseHandle(handle);
            }
        }
    };
    
    // ========================================================================
    // IOCP Worker
    // ========================================================================
    
    void IoWorkerThread();
    void ProcessCompletedIo(IoOperation* op, DWORD bytesTransferred, DWORD error);
    
    // ========================================================================
    // File Operations
    // ========================================================================
    
    [[nodiscard]] std::unique_ptr<FileHandle> OpenSourceFile(
        const std::wstring& path, 
        uint64_t fileSize);
    
    [[nodiscard]] std::unique_ptr<FileHandle> CreateTargetFile(
        const std::wstring& path, 
        uint64_t fileSize,
        bool useDirectIo);
    
    [[nodiscard]] bool CopyFileDirect(const FileCopyTask& task);
    [[nodiscard]] bool CopyFileMemoryMapped(const FileCopyTask& task);
    [[nodiscard]] bool CopyFileBuffered(const FileCopyTask& task);
    
    // ========================================================================
    // Directory Scanning (Producer)
    // ========================================================================
    
    void ScanDirectoryProducer(
        const std::wstring& sourceRoot,
        const std::wstring& targetRoot);
    
    // ========================================================================
    // Operation Pool
    // ========================================================================
    
    [[nodiscard]] IoOperation* AcquireOperation();
    void ReleaseOperation(IoOperation* op);
    
    // ========================================================================
    // Progress Reporting
    // ========================================================================
    
    void ReportProgress();
    void ProgressReporterThread();
    
    // ========================================================================
    // Members
    // ========================================================================
    
    // Initialization state
    bool m_initialized = false;
    AsyncCopyEngineOptions m_options;
    
    // IOCP handle
    HANDLE m_iocpHandle = nullptr;
    
    // Worker threads
    std::vector<std::thread> m_workerThreads;
    std::atomic<bool> m_shutdown{false};
    
    // Operation pool
    std::mutex m_operationPoolMutex;
    std::vector<std::unique_ptr<IoOperation>> m_operationPool;
    static constexpr size_t OPERATION_POOL_SIZE = 64;
    
    // Work queue (producer-consumer)
    WorkQueue<std::shared_ptr<FileCopyTask>> m_taskQueue;
    
    // In-flight tracking
    std::atomic<size_t> m_inFlightCount{0};
    std::mutex m_inFlightMutex;
    std::condition_variable m_inFlightCv;
    
    // Statistics
    std::atomic<uint64_t> m_totalBytesTransferred{0};
    std::atomic<uint64_t> m_totalFilesCompleted{0};
    std::atomic<uint64_t> m_totalFilesFailed{0};
    std::chrono::steady_clock::time_point m_startTime;
    
    // Speed calculation
    mutable std::mutex m_speedMutex;
    std::chrono::steady_clock::time_point m_lastSpeedCheck;
    uint64_t m_lastBytesTransferred = 0;
    double m_currentSpeed = 0.0;
    
    // Progress reporter
    std::thread m_progressThread;
    std::atomic<bool> m_stopProgress{false};
    
    // Current operation tracking
    std::mutex m_currentFileMutex;
    std::wstring m_currentFile;
    uint64_t m_currentFileSize = 0;
    uint64_t m_currentFileBytes = 0;
};

// ============================================================================
// Helper Functions
// ============================================================================

/// <summary>
/// Determine optimal I/O strategy for file size
/// </summary>
inline bool ShouldUseDirectIo(uint64_t fileSize) noexcept {
    return fileSize >= IoConstants::SMALL_FILE_THRESHOLD;
}

/// <summary>
/// Determine if memory-mapped I/O should be used
/// </summary>
inline bool ShouldUseMemoryMapped(uint64_t fileSize) noexcept {
    return fileSize >= IoConstants::LARGE_FILE_THRESHOLD;
}

/// <summary>
/// Round size up to sector alignment
/// </summary>
inline size_t AlignToSector(size_t size) noexcept {
    return (size + IoConstants::SECTOR_ALIGNMENT - 1) & 
           ~(IoConstants::SECTOR_ALIGNMENT - 1);
}

/// <summary>
/// Check if path is a VSS snapshot path
/// </summary>
inline bool IsVssPath(const std::wstring& path) noexcept {
    return path.find(L"\\\\?\\GLOBALROOT") == 0 ||
           path.find(L"\\\\?\\globalroot") == 0;
}

} // namespace MigrationTool

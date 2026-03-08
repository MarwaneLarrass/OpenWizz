// ============================================================================
// AsyncCopyEngine.cpp
// High-Performance IOCP-Based Async File Copy Engine Implementation
// OpenWizz Profile Migration Tool
//
// Features:
// - I/O Completion Ports with multiple worker threads
// - 10-20 in-flight operations for disk latency masking
// - Direct I/O for large files (bypasses file system cache)
// - Memory-mapped I/O for very large files
// - Producer-consumer pattern for directory traversal
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "../include/AsyncCopyEngine.hpp"
#include "../include/Logging.hpp"
#include <windows.h>
#include <algorithm>
#include <numeric>
#include <chrono>
#include <format>
#include <filesystem>

namespace fs = std::filesystem;

namespace MigrationTool {

// ============================================================================
// AsyncCopyEngine Implementation
// ============================================================================

AsyncCopyEngine::AsyncCopyEngine() = default;

AsyncCopyEngine::~AsyncCopyEngine() {
    Shutdown();
}

bool AsyncCopyEngine::Initialize(const AsyncCopyEngineOptions& options) {
    if (m_initialized) {
        Shutdown();
    }
    
    m_options = options;
    m_startTime = std::chrono::steady_clock::now();
    m_lastSpeedCheck = m_startTime;
    
    // Create IOCP
    m_iocpHandle = CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, 0);
    if (!m_iocpHandle) {
        OwLog::Error(std::format(L"Failed to create IOCP: {}", GetLastError()), L"AsyncCopyEngine");
        return false;
    }
    
    // Determine worker thread count
    size_t threadCount = options.workerThreads;
    if (threadCount == 0) {
        SYSTEM_INFO sysInfo;
        GetSystemInfo(&sysInfo);
        threadCount = sysInfo.dwNumberOfProcessors;
        // For I/O bound work, use 2x CPU count
        threadCount = std::max<size_t>(2, std::min<size_t>(threadCount * 2, 16));
    }
    
    // Pre-allocate operation pool
    m_operationPool.reserve(OPERATION_POOL_SIZE);
    for (size_t i = 0; i < OPERATION_POOL_SIZE; ++i) {
        m_operationPool.emplace_back(std::make_unique<IoOperation>());
    }
    
    // Start worker threads
    m_shutdown = false;
    m_workerThreads.reserve(threadCount);
    for (size_t i = 0; i < threadCount; ++i) {
        m_workerThreads.emplace_back(&AsyncCopyEngine::IoWorkerThread, this);
    }
    
    // Start progress reporter if callback provided
    if (options.progressCallback) {
        m_stopProgress = false;
        m_progressThread = std::jthread(&AsyncCopyEngine::ProgressReporterThread, this);
    }
    
    m_initialized = true;
    OwLog::Info(std::format(L"AsyncCopyEngine initialized with {} worker threads, {} max in-flight ops",
        threadCount, options.maxInFlightOps), L"AsyncCopyEngine");
    
    return true;
}

void AsyncCopyEngine::Shutdown() {
    if (!m_initialized) return;
    
    // Signal shutdown
    m_shutdown = true;
    m_taskQueue.Shutdown();
    
    // Post completion packets to wake up workers
    for (size_t i = 0; i < m_workerThreads.size(); ++i) {
        PostQueuedCompletionStatus(m_iocpHandle, 0, 0, nullptr);
    }
    
    // Wait for workers
    for (auto& thread : m_workerThreads) {
        if (thread.joinable()) {
            thread.join();
        }
    }
    m_workerThreads.clear();
    
    // Stop progress reporter
    m_stopProgress = true;
    if (m_progressThread.joinable()) {
        m_progressThread.join();
    }
    
    // Close IOCP
    if (m_iocpHandle) {
        CloseHandle(m_iocpHandle);
        m_iocpHandle = nullptr;
    }
    
    // Clear pools
    {
        std::scoped_lock lock(m_operationPoolMutex);
        m_operationPool.clear();
    }
    
    m_initialized = false;
    
    OwLog::Info(L"AsyncCopyEngine shutdown complete", L"AsyncCopyEngine");
}

// ============================================================================
// IOCP Worker Thread
// ============================================================================

void AsyncCopyEngine::IoWorkerThread() {
    while (!m_shutdown) [[likely]] {
        DWORD bytesTransferred = 0;
        ULONG_PTR completionKey = 0;
        LPOVERLAPPED overlapped = nullptr;
        
        BOOL result = GetQueuedCompletionStatus(
            m_iocpHandle,
            &bytesTransferred,
            &completionKey,
            &overlapped,
            IoConstants::IO_TIMEOUT_MS);
        
        if (m_shutdown) [[unlikely]] break;
        
        if (!result) [[unlikely]] {
            DWORD error = GetLastError();
            if (error == WAIT_TIMEOUT) [[likely]] {
                continue;
            }
            
            if (overlapped) {
                // Error on specific operation
                auto* op = reinterpret_cast<IoOperation*>(overlapped); // NOSONAR S3630 - IOCP OVERLAPPED-to-container cast
                ProcessCompletedIo(op, 0, error);
            }
            continue;
        }
        
        if (!overlapped) [[unlikely]] {
            // Shutdown signal or spurious wakeup
            continue;
        }
        
        // Process completed operation - common path
        auto* op = reinterpret_cast<IoOperation*>(overlapped); // NOSONAR S3630 - IOCP pattern
        ProcessCompletedIo(op, bytesTransferred, 0);
    }
}

void AsyncCopyEngine::ProcessCompletedIo(IoOperation* op, DWORD bytesTransferred, DWORD error) {
    if (!op) [[unlikely]] return;
    
    op->bytesTransferred = bytesTransferred;
    op->errorCode = error;
    
    if (error != 0) [[unlikely]] {
        op->state = IoOpState::Failed;
        
        // Format error message
        wchar_t* msgBuf = nullptr;
        FormatMessageW(
            FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM,
            nullptr, error, 0, (LPWSTR)&msgBuf, 0, nullptr);
        op->errorMessage = msgBuf ? msgBuf : L"Unknown error";
        if (msgBuf) LocalFree(msgBuf);
        
        OwLog::Warn(std::format(L"I/O error on {}: {} ({})",
            op->filePath, op->errorMessage, error), L"AsyncCopyEngine");
    } else {
        op->state = IoOpState::Completed;
        m_totalBytesTransferred.fetch_add(bytesTransferred, std::memory_order_relaxed);
    }
    
    // Decrement in-flight count
    m_inFlightCount.fetch_sub(1, std::memory_order_release);
    m_inFlightCv.notify_one();
    
    // Resume coroutine if waiting
    if (op->continuation) [[unlikely]] {
        op->continuation.resume();
    }
}

// ============================================================================
// Operation Pool
// ============================================================================

IoOperation* AsyncCopyEngine::AcquireOperation() {
    std::scoped_lock lock(m_operationPoolMutex);
    
    if (!m_operationPool.empty()) [[likely]] {
        auto op = std::move(m_operationPool.back());
        m_operationPool.pop_back();
        
        // Reset the operation efficiently
        auto* ptr = op.release();
        std::memset(&ptr->overlapped, 0, sizeof(OVERLAPPED));
        ptr->state = IoOpState::Pending;
        ptr->bytesRequested = 0;
        ptr->bytesTransferred = 0;
        ptr->errorCode = 0;
        ptr->errorMessage.clear();
        ptr->continuation = nullptr;
        
        return ptr;
    }
    
    // Pool exhausted, create new (rare path)
    return std::make_unique<IoOperation>().release();
}

void AsyncCopyEngine::ReleaseOperation(IoOperation* op) {
    if (!op) [[unlikely]] return;
    
    std::scoped_lock lock(m_operationPoolMutex);

    if (m_operationPool.size() < OPERATION_POOL_SIZE) [[likely]] {
        m_operationPool.push_back(std::unique_ptr<IoOperation>(op));
    } else {
        std::unique_ptr<IoOperation>{ op }; // destroys cleanly
    }
}

// ============================================================================
// File Handle Management
// ============================================================================

std::unique_ptr<AsyncCopyEngine::FileHandle> AsyncCopyEngine::OpenSourceFile(
    const std::wstring& path, 
    uint64_t fileSize) {
    
    auto fh = std::make_unique<FileHandle>();
    
    DWORD flags = FILE_FLAG_OVERLAPPED | FILE_FLAG_SEQUENTIAL_SCAN;
    
    // Use Direct I/O for large files
    if (m_options.enableDirectIo && fileSize >= IoConstants::SMALL_FILE_THRESHOLD) {
        flags |= FILE_FLAG_NO_BUFFERING;
        fh->useDirectIo = true;
    }
    
    fh->handle = CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ,
        nullptr,
        OPEN_EXISTING,
        flags,
        nullptr);
    
    if (fh->handle == INVALID_HANDLE_VALUE) {
        OwLog::Warn(std::format(L"Failed to open source file: {} (error {})",
            path, GetLastError()), L"AsyncCopyEngine");
        return nullptr;
    }
    
    // Associate with IOCP
    if (!CreateIoCompletionPort(fh->handle, m_iocpHandle, 0, 0)) {
        OwLog::Warn(std::format(L"Failed to associate source file with IOCP: {}",
            path), L"AsyncCopyEngine");
        return nullptr;
    }
    
    return fh;
}

std::unique_ptr<AsyncCopyEngine::FileHandle> AsyncCopyEngine::CreateTargetFile(
    const std::wstring& path, 
    uint64_t fileSize,
    bool useDirectIo) {
    
    auto fh = std::make_unique<FileHandle>();
    
    // Ensure parent directory exists
    fs::path targetPath(path);
    if (targetPath.has_parent_path()) {
        std::error_code ec;
        fs::create_directories(targetPath.parent_path(), ec);
    }
    
    DWORD flags = FILE_FLAG_OVERLAPPED;
    
    if (useDirectIo && m_options.enableDirectIo && fileSize >= IoConstants::SMALL_FILE_THRESHOLD) {
        flags |= FILE_FLAG_NO_BUFFERING;
        fh->useDirectIo = true;
    }
    
    if (m_options.enableWriteThrough) {
        flags |= FILE_FLAG_WRITE_THROUGH;
        fh->useWriteThrough = true;
    }
    
    fh->handle = CreateFileW(
        path.c_str(),
        GENERIC_WRITE,
        0,  // No sharing during write
        nullptr,
        CREATE_ALWAYS,
        flags,
        nullptr);
    
    if (fh->handle == INVALID_HANDLE_VALUE) {
        OwLog::Warn(std::format(L"Failed to create target file: {} (error {})",
            path, GetLastError()), L"AsyncCopyEngine");
        return nullptr;
    }
    
    // Pre-allocate file for better performance
    if (fileSize > 0) {
        auto liSize = std::bit_cast<LARGE_INTEGER>(static_cast<int64_t>(fileSize));

        // For Direct I/O, round up to sector
        if (fh->useDirectIo) {
            liSize = std::bit_cast<LARGE_INTEGER>(
                static_cast<int64_t>(AlignToSector(static_cast<size_t>(fileSize))));
        }
        
        if (!SetFilePointerEx(fh->handle, liSize, nullptr, FILE_BEGIN) ||
            !SetEndOfFile(fh->handle)) {
            OwLog::Warn(std::format(L"Failed to pre-allocate target file: {} (error {})",
                path, GetLastError()), L"AsyncCopyEngine");
        }
        auto zero = std::bit_cast<LARGE_INTEGER>(int64_t{0});
        (void)SetFilePointerEx(fh->handle, zero, nullptr, FILE_BEGIN);
    }
    
    // Associate with IOCP
    if (!CreateIoCompletionPort(fh->handle, m_iocpHandle, 0, 0)) {
        OwLog::Warn(std::format(L"Failed to associate target file with IOCP: {}",
            path), L"AsyncCopyEngine");
        return nullptr;
    }
    
    return fh;
}

// ============================================================================
// Async Read/Write
// ============================================================================

IoAwaitable AsyncCopyEngine::AsyncRead(
    HANDLE fileHandle,
    AlignedBuffer& buffer,
    uint64_t offset,
    size_t bytesToRead) {
    
    auto* op = AcquireOperation();
    op->type = IoOpType::Read;
    op->fileHandle = fileHandle;
    op->SetOffset(offset);
    op->bytesRequested = bytesToRead;
    
    // Wait if too many in-flight
    {
        std::unique_lock<std::mutex> lock(m_inFlightMutex);
        m_inFlightCv.wait(lock, [this] {
            return m_inFlightCount.load() < m_options.maxInFlightOps || m_shutdown;
        });
    }
    
    if (m_shutdown) {
        op->state = IoOpState::Cancelled;
        return IoAwaitable(op);
    }
    
    m_inFlightCount.fetch_add(1);
    op->state = IoOpState::InProgress;
    
    // Issue async read
    BOOL result = ReadFile(
        fileHandle,
        buffer.RawPtr(),
        static_cast<DWORD>(bytesToRead),
        nullptr,
        &op->overlapped);
    
    if (!result) {
        DWORD error = GetLastError();
        if (error != ERROR_IO_PENDING) {
            op->state = IoOpState::Failed;
            op->errorCode = error;
            m_inFlightCount.fetch_sub(1);
        }
    }
    
    return IoAwaitable(op);
}

IoAwaitable AsyncCopyEngine::AsyncWrite(
    HANDLE fileHandle,
    const AlignedBuffer& buffer,
    uint64_t offset,
    size_t bytesToWrite) {
    
    auto* op = AcquireOperation();
    op->type = IoOpType::Write;
    op->fileHandle = fileHandle;
    op->SetOffset(offset);
    op->bytesRequested = bytesToWrite;
    
    // Wait if too many in-flight
    {
        std::unique_lock<std::mutex> lock(m_inFlightMutex);
        m_inFlightCv.wait(lock, [this] {
            return m_inFlightCount.load() < m_options.maxInFlightOps || m_shutdown;
        });
    }
    
    if (m_shutdown) {
        op->state = IoOpState::Cancelled;
        return IoAwaitable(op);
    }
    
    m_inFlightCount.fetch_add(1);
    op->state = IoOpState::InProgress;
    
    // Issue async write
    BOOL result = WriteFile(
        fileHandle,
        buffer.RawPtr(),
        static_cast<DWORD>(bytesToWrite),
        nullptr,
        &op->overlapped);
    
    if (!result) {
        DWORD error = GetLastError();
        if (error != ERROR_IO_PENDING) {
            op->state = IoOpState::Failed;
            op->errorCode = error;
            m_inFlightCount.fetch_sub(1);
        }
    }
    
    return IoAwaitable(op);
}

// ============================================================================
// File Copy Strategies
// ============================================================================

bool AsyncCopyEngine::CopyFileBuffered(const FileCopyTask& task) {
    // Standard buffered copy for small files
    auto sourceHandle = OpenSourceFile(task.sourcePath, task.fileSize);
    if (!sourceHandle) return false;
    
    auto targetHandle = CreateTargetFile(task.targetPath, task.fileSize, false);
    if (!targetHandle) return false;
    
    AlignedBuffer buffer(m_options.bufferSize);
    if (!buffer.IsValid()) return false;
    
    uint64_t offset = 0;
    uint64_t remaining = task.fileSize;
    
    while (remaining > 0 && !m_shutdown) {
        // Check pause
        while (m_options.pauseFlag && m_options.pauseFlag->load() && !m_shutdown) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        
        // Check cancel
        if (m_options.cancelFlag && m_options.cancelFlag->load()) {
            return false;
        }
        
        auto toRead = static_cast<size_t>(std::min<uint64_t>(remaining, buffer.Capacity()));
        
        // Sync read (for small files, async overhead isn't worth it)
        DWORD bytesRead = 0;
        OVERLAPPED ovlRead = {};
        ovlRead.Offset = static_cast<DWORD>(offset & 0xFFFFFFFF);
        ovlRead.OffsetHigh = static_cast<DWORD>(offset >> 32);
        ovlRead.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        
        BOOL readResult = ReadFile(
            sourceHandle->handle,
            buffer.RawPtr(),
            static_cast<DWORD>(toRead),
            nullptr,
            &ovlRead);
        
        if (!readResult && GetLastError() == ERROR_IO_PENDING) {
            WaitForSingleObject(ovlRead.hEvent, INFINITE);
            GetOverlappedResult(sourceHandle->handle, &ovlRead, &bytesRead, FALSE);
        } else if (readResult) {
            GetOverlappedResult(sourceHandle->handle, &ovlRead, &bytesRead, FALSE);
        } else {
            CloseHandle(ovlRead.hEvent);
            return false;
        }
        CloseHandle(ovlRead.hEvent);
        
        if (bytesRead == 0) break;
        
        // Sync write
        DWORD bytesWritten = 0;
        OVERLAPPED ovlWrite = {};
        ovlWrite.Offset = static_cast<DWORD>(offset & 0xFFFFFFFF);
        ovlWrite.OffsetHigh = static_cast<DWORD>(offset >> 32);
        ovlWrite.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        
        BOOL writeResult = WriteFile(
            targetHandle->handle,
            buffer.RawPtr(),
            bytesRead,
            nullptr,
            &ovlWrite);
        
        if (!writeResult && GetLastError() == ERROR_IO_PENDING) {
            WaitForSingleObject(ovlWrite.hEvent, INFINITE);
            GetOverlappedResult(targetHandle->handle, &ovlWrite, &bytesWritten, FALSE);
        } else if (writeResult) {
            GetOverlappedResult(targetHandle->handle, &ovlWrite, &bytesWritten, FALSE);
        } else {
            CloseHandle(ovlWrite.hEvent);
            return false;
        }
        CloseHandle(ovlWrite.hEvent);
        
        offset += bytesRead;
        remaining -= bytesRead;
        m_totalBytesTransferred += bytesRead;
    }
    
    return remaining == 0;
}

bool AsyncCopyEngine::CopyFileDirect(const FileCopyTask& task) {
    // Direct I/O copy for large files (bypasses cache)
    auto sourceHandle = OpenSourceFile(task.sourcePath, task.fileSize);
    if (!sourceHandle) return false;
    
    auto targetHandle = CreateTargetFile(task.targetPath, task.fileSize, true);
    if (!targetHandle) return false;
    
    // Larger buffer for direct I/O
    size_t bufferSize = IoConstants::DIRECT_IO_BUFFER_SIZE;
    
    // Multiple buffers for pipelining
    constexpr size_t NUM_BUFFERS = 4;
    std::vector<AlignedBuffer> buffers;
    buffers.reserve(NUM_BUFFERS);
    for (size_t i = 0; i < NUM_BUFFERS; ++i) {
        buffers.emplace_back(bufferSize);
        if (!buffers.back().IsValid()) {
            return false;
        }
    }
    
    uint64_t offset = 0;
    uint64_t remaining = task.fileSize;
    size_t bufferIndex = 0;
    
    // Issue initial reads
    std::vector<OVERLAPPED> readOvls(NUM_BUFFERS);
    std::vector<HANDLE> readEvents(NUM_BUFFERS);
    std::vector<bool> readPending(NUM_BUFFERS, false);
    std::vector<DWORD> readSizes(NUM_BUFFERS, 0);
    
    for (size_t i = 0; i < NUM_BUFFERS && remaining > 0; ++i) {
        readEvents[i] = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        std::memset(&readOvls[i], 0, sizeof(OVERLAPPED));
        
        uint64_t thisOffset = offset + i * bufferSize;
        auto thisSize = static_cast<size_t>(std::min<uint64_t>(remaining - i * bufferSize, bufferSize));
        
        // Round up for sector alignment
        thisSize = AlignToSector(thisSize);
        
        readOvls[i].Offset = static_cast<DWORD>(thisOffset & 0xFFFFFFFF);
        readOvls[i].OffsetHigh = static_cast<DWORD>(thisOffset >> 32);
        readOvls[i].hEvent = readEvents[i];
        readSizes[i] = static_cast<DWORD>(thisSize);
        
        BOOL result = ReadFile(
            sourceHandle->handle,
            buffers[i].RawPtr(),
            readSizes[i],
            nullptr,
            &readOvls[i]);
        
        if (!result && GetLastError() != ERROR_IO_PENDING) {
            // Error
        } else {
            readPending[i] = true;
        }
    }
    
    // Process reads and writes in pipeline
    uint64_t writeOffset = 0;
    
    while (remaining > 0 && !m_shutdown) {
        // Check cancel/pause
        if (m_options.cancelFlag && m_options.cancelFlag->load()) {
            break;
        }
        
        // Wait for current read
        if (readPending[bufferIndex]) {
            WaitForSingleObject(readEvents[bufferIndex], INFINITE);
            
            DWORD bytesRead = 0;
            GetOverlappedResult(sourceHandle->handle, &readOvls[bufferIndex], &bytesRead, FALSE);
            readPending[bufferIndex] = false;
            
            // Calculate actual bytes to write (may be less than sector-aligned read)
            auto bytesToWrite = static_cast<size_t>(std::min<uint64_t>(remaining, bytesRead));
            
            // For Direct I/O, must write aligned
            if (targetHandle->useDirectIo) {
                bytesToWrite = AlignToSector(bytesToWrite);
            }
            
            // Write
            OVERLAPPED writeOvl = {};
            writeOvl.Offset = static_cast<DWORD>(writeOffset & 0xFFFFFFFF);
            writeOvl.OffsetHigh = static_cast<DWORD>(writeOffset >> 32);
            writeOvl.hEvent = readEvents[bufferIndex];  // Reuse event
            ResetEvent(writeOvl.hEvent);
            
            BOOL writeResult = WriteFile(
                targetHandle->handle,
                buffers[bufferIndex].RawPtr(),
                static_cast<DWORD>(bytesToWrite),
                nullptr,
                &writeOvl);
            
            if (!writeResult && GetLastError() == ERROR_IO_PENDING) {
                WaitForSingleObject(writeOvl.hEvent, INFINITE);
            }
            
            // Calculate actual bytes transferred
            auto actualBytes = static_cast<size_t>(std::min<uint64_t>(remaining, bytesRead));
            writeOffset += actualBytes;
            remaining -= actualBytes;
            m_totalBytesTransferred += actualBytes;
            
            // Issue next read if needed
            if (remaining > 0) {
                uint64_t nextOffset = offset + NUM_BUFFERS * bufferSize;
                offset += bufferSize;
                
                if (nextOffset < task.fileSize) {
                    std::memset(&readOvls[bufferIndex], 0, sizeof(OVERLAPPED));
                    readOvls[bufferIndex].Offset = static_cast<DWORD>(nextOffset & 0xFFFFFFFF);
                    readOvls[bufferIndex].OffsetHigh = static_cast<DWORD>(nextOffset >> 32);
                    readOvls[bufferIndex].hEvent = readEvents[bufferIndex];
                    ResetEvent(readEvents[bufferIndex]);
                    
                    auto nextSize = static_cast<size_t>(std::min<uint64_t>(
                        task.fileSize - nextOffset, bufferSize));
                    nextSize = AlignToSector(nextSize);
                    readSizes[bufferIndex] = static_cast<DWORD>(nextSize);
                    
                    ReadFile(
                        sourceHandle->handle,
                        buffers[bufferIndex].RawPtr(),
                        readSizes[bufferIndex],
                        nullptr,
                        &readOvls[bufferIndex]);
                    readPending[bufferIndex] = true;
                }
            }
        }
        
        bufferIndex = (bufferIndex + 1) % NUM_BUFFERS;
    }
    
    // Cleanup events
    for (auto& event : readEvents) {
        if (event) CloseHandle(event);
    }
    
    // If using Direct I/O, set actual file size
    if (targetHandle->useDirectIo && task.fileSize > 0) {
        LARGE_INTEGER actualSize;
        actualSize.QuadPart = static_cast<LONGLONG>(task.fileSize);
        SetFilePointerEx(targetHandle->handle, actualSize, nullptr, FILE_BEGIN);
        SetEndOfFile(targetHandle->handle);
    }
    
    return remaining == 0;
}

bool AsyncCopyEngine::CopyFileMemoryMapped(const FileCopyTask& task) {
    // Memory-mapped copy for very large files
    
    // Open source
    HANDLE hSource = CreateFileW(
        task.sourcePath.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    
    if (hSource == INVALID_HANDLE_VALUE) return false;
    
    // Create source mapping
    HANDLE hSourceMapping = CreateFileMappingW(hSource, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!hSourceMapping) {
        CloseHandle(hSource);
        return false;
    }
    
    // Ensure target directory exists
    fs::path targetPath(task.targetPath);
    if (targetPath.has_parent_path()) {
        std::error_code ec;
        fs::create_directories(targetPath.parent_path(), ec);
    }
    
    // Create target
    HANDLE hTarget = CreateFileW(
        task.targetPath.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    
    if (hTarget == INVALID_HANDLE_VALUE) {
        CloseHandle(hSourceMapping);
        CloseHandle(hSource);
        return false;
    }
    
    // Pre-allocate target
    const auto liSize = std::bit_cast<LARGE_INTEGER>(static_cast<int64_t>(task.fileSize));
    SetFilePointerEx(hTarget, liSize, nullptr, FILE_BEGIN);
    SetEndOfFile(hTarget);
    
    // Create target mapping
    HANDLE hTargetMapping = CreateFileMappingW(hTarget, nullptr, PAGE_READWRITE, 0, 0, nullptr);
    if (!hTargetMapping) {
        CloseHandle(hTarget);
        CloseHandle(hSourceMapping);
        CloseHandle(hSource);
        return false;
    }
    
    // Copy in 1GB views
    constexpr uint64_t VIEW_SIZE = 1024ULL * 1024 * 1024;
    uint64_t offset = 0;
    uint64_t remaining = task.fileSize;
    bool success = true;
    
    while (remaining > 0 && !m_shutdown && success) {
        // Check cancel
        if (m_options.cancelFlag && m_options.cancelFlag->load()) {
            success = false;
            break;
        }
        
        uint64_t viewSize = std::min(remaining, VIEW_SIZE);
        
        const auto offsetLow  = static_cast<DWORD>(offset & 0xFFFFFFFFULL);
        const auto offsetHigh = static_cast<DWORD>(offset >> 32);

        void* srcView = MapViewOfFile(
            hSourceMapping, 
            FILE_MAP_READ,
            offsetHigh, 
            offsetLow, 
            static_cast<SIZE_T>(viewSize));

        if (!srcView) {
            success = false;
            break;
        }

        void* dstView = MapViewOfFile(
            hTargetMapping, 
            FILE_MAP_WRITE,
            offsetHigh, 
            offsetLow, 
            static_cast<SIZE_T>(viewSize));
        
        if (!dstView) {
            UnmapViewOfFile(srcView);
            success = false;
            break;
        }
        
        // Copy with SSE/AVX optimized memcpy
        std::memcpy(dstView, srcView, static_cast<size_t>(viewSize));
        
        // Flush to disk
        FlushViewOfFile(dstView, static_cast<SIZE_T>(viewSize));
        
        UnmapViewOfFile(srcView);
        UnmapViewOfFile(dstView);
        
        offset += viewSize;
        remaining -= viewSize;
        m_totalBytesTransferred += viewSize;
    }
    
    CloseHandle(hTargetMapping);
    CloseHandle(hTarget);
    CloseHandle(hSourceMapping);
    CloseHandle(hSource);
    
    return success && remaining == 0;
}

// ============================================================================
// Directory Scanning (Producer Thread)
// ============================================================================

void AsyncCopyEngine::ScanDirectoryProducer(
    const std::wstring& sourceRoot,
    const std::wstring& targetRoot) {
    
    std::error_code ec;
    
    for (auto& entry : fs::recursive_directory_iterator(
            sourceRoot, 
            fs::directory_options::skip_permission_denied, 
            ec)) {
        
        if (m_shutdown || (m_options.cancelFlag && m_options.cancelFlag->load())) {
            break;
        }
        
        if (entry.is_regular_file(ec)) {
            // Calculate relative path
            fs::path relativePath = fs::relative(entry.path(), sourceRoot, ec);
            if (ec) continue;
            
            auto targetPath = fs::path(targetRoot) / relativePath;
            uint64_t fileSize = entry.file_size(ec);
            if (ec) {
                fileSize = 0;
                ec.clear();
            }
            
            // Create task
            auto task = std::make_shared<FileCopyTask>();
            task->sourcePath = entry.path().wstring();
            task->targetPath = targetPath.wstring();
            task->fileSize = fileSize;
            task->useDirectIo = ShouldUseDirectIo(fileSize);
            task->useMemoryMapped = ShouldUseMemoryMapped(fileSize);
            
            m_taskQueue.Push(task);
        }
        else if (entry.is_directory(ec)) {
            // Ensure target directory exists
            fs::path relativePath = fs::relative(entry.path(), sourceRoot, ec);
            if (!ec) {
                auto targetDir = fs::path(targetRoot) / relativePath;
                fs::create_directories(targetDir, ec);
            }
        }
    }
    
    // Signal end of scanning by pushing null
    m_taskQueue.Shutdown();
}

// ============================================================================
// Directory Copy
// ============================================================================

AsyncCopyResult AsyncCopyEngine::CopyDirectory(
    const std::wstring& sourceDir,
    const std::wstring& targetDir) {
    
    AsyncCopyResult result;
    m_startTime = std::chrono::steady_clock::now();
    
    if (!m_initialized) {
        result.errorMessage = L"Engine not initialized";
        return result;
    }
    
    // Validate source
    if (!fs::exists(sourceDir)) {
        result.errorMessage = L"Source directory does not exist";
        return result;
    }
    
    // Ensure target exists
    std::error_code ec;
    fs::create_directories(targetDir, ec);
    
    OwLog::Info(std::format(L"Starting directory copy: {} -> {}", sourceDir, targetDir), 
        L"AsyncCopyEngine");
    
    // Start producer thread
    std::jthread producer(&AsyncCopyEngine::ScanDirectoryProducer, this, sourceDir, targetDir);
    
    // Consumer loop
    std::vector<std::future<bool>> futures;
    
    while (!m_shutdown) {
        auto taskOpt = m_taskQueue.Pop();
        if (!taskOpt) break;  // Queue shutdown
        
        auto task = *taskOpt;
        
        // Update current file
        {
            std::scoped_lock lock(m_currentFileMutex);
            m_currentFile = task->sourcePath;
            m_currentFileSize = task->fileSize;
            m_currentFileBytes = 0;
        }
        
        // Copy based on strategy
        bool copySuccess = false;
        
        if (task->useMemoryMapped && m_options.enableMemoryMapped) {
            copySuccess = CopyFileMemoryMapped(*task);
        }
        else if (task->useDirectIo && m_options.enableDirectIo) {
            copySuccess = CopyFileDirect(*task);
        }
        else {
            copySuccess = CopyFileBuffered(*task);
        }
        
        if (copySuccess) {
            m_totalFilesCompleted.fetch_add(1);
        }
        else {
            m_totalFilesFailed.fetch_add(1);
            result.failedFiles.emplace_back(task->sourcePath, L"Copy failed");
        }
    }
    
    producer.join();
    
    // Calculate results
    auto endTime = std::chrono::steady_clock::now();
    result.totalTimeSeconds = std::chrono::duration<double>(endTime - m_startTime).count();
    result.bytesTransferred = m_totalBytesTransferred.load();
    result.filesCompleted = static_cast<size_t>(m_totalFilesCompleted.load());
    result.filesFailed = static_cast<size_t>(m_totalFilesFailed.load());
    result.averageSpeedMBps = result.totalTimeSeconds > 0 
        ? (static_cast<double>(result.bytesTransferred) / (1024.0 * 1024.0)) / result.totalTimeSeconds 
        : 0.0;
    result.success = result.filesFailed == 0;

    OwLog::Info(std::format(L"Copy complete: {} files, {:.2f} MB, {:.2f} MB/s",
        result.filesCompleted,
        static_cast<double>(result.bytesTransferred) / (1024.0 * 1024.0),
        result.averageSpeedMBps), L"AsyncCopyEngine");
    
    return result;
}

AsyncCopyResult AsyncCopyEngine::CopyFromVssSnapshot(
    const std::wstring& vssPath,
    const std::wstring& targetDir) {
    
    // VSS paths are handled the same way, Windows APIs work with them directly
    return CopyDirectory(vssPath, targetDir);
}

AsyncCopyResult AsyncCopyEngine::CopyFiles(
    const std::vector<std::pair<std::wstring, std::wstring>>& filePairs) {
    
    AsyncCopyResult result;
    m_startTime = std::chrono::steady_clock::now();
    
    if (!m_initialized) {
        result.errorMessage = L"Engine not initialized";
        return result;
    }
    
    for (const auto& [source, target] : filePairs) {
        if (m_shutdown || (m_options.cancelFlag && m_options.cancelFlag->load())) {
            break;
        }
        
        // Get file size
        std::error_code ec;
        uint64_t fileSize = fs::file_size(source, ec);
        if (ec) fileSize = 0;
        
        FileCopyTask task;
        task.sourcePath = source;
        task.targetPath = target;
        task.fileSize = fileSize;
        task.useDirectIo = ShouldUseDirectIo(fileSize);
        task.useMemoryMapped = ShouldUseMemoryMapped(fileSize);
        
        bool copySuccess = false;
        if (task.useMemoryMapped && m_options.enableMemoryMapped) {
            copySuccess = CopyFileMemoryMapped(task);
        }
        else if (task.useDirectIo && m_options.enableDirectIo) {
            copySuccess = CopyFileDirect(task);
        }
        else {
            copySuccess = CopyFileBuffered(task);
        }
        
        if (copySuccess) {
            result.filesCompleted++;
            result.bytesTransferred += fileSize;
        }
        else {
            result.filesFailed++;
            result.failedFiles.emplace_back(source, L"Copy failed");
        }
    }
    
    auto endTime = std::chrono::steady_clock::now();
    result.totalTimeSeconds = std::chrono::duration<double>(endTime - m_startTime).count();
    result.averageSpeedMBps = result.totalTimeSeconds > 0 
        ? (static_cast<double>(result.bytesTransferred) / (1024.0 * 1024.0)) / result.totalTimeSeconds 
        : 0.0;
    result.success = result.filesFailed == 0;

    return result;
}

// ============================================================================
// Progress Reporting
// ============================================================================

double AsyncCopyEngine::GetCurrentSpeedMBps() const noexcept {
    std::scoped_lock lock(m_speedMutex);
    return m_currentSpeed;
}

void AsyncCopyEngine::ReportProgress() {
    if (!m_options.progressCallback) return;
    
    AsyncCopyProgress progress;
    
    {
        std::scoped_lock lock(m_currentFileMutex);
        progress.currentFile = m_currentFile;
        progress.currentFileSize = m_currentFileSize;
        progress.currentFileBytes = m_currentFileBytes;
    }

    progress.bytesTransferred = m_totalBytesTransferred.load();
    progress.filesCompleted = static_cast<size_t>(m_totalFilesCompleted.load());
    progress.filesFailed = static_cast<size_t>(m_totalFilesFailed.load());
    progress.inFlightOperations = m_inFlightCount.load();

    // Calculate speed
    auto now = std::chrono::steady_clock::now();
    {
        std::scoped_lock lock(m_speedMutex);
        double elapsed = std::chrono::duration<double>(now - m_lastSpeedCheck).count();
        if (elapsed >= 0.5) {  // Update every 500ms
            uint64_t bytesDelta = progress.bytesTransferred - m_lastBytesTransferred;
            m_currentSpeed = (static_cast<double>(bytesDelta) / (1024.0 * 1024.0)) / elapsed;
            m_lastBytesTransferred = progress.bytesTransferred;
            m_lastSpeedCheck = now;
        }
        progress.speedMBps = m_currentSpeed;
    }
    
    progress.isPaused = m_options.pauseFlag && m_options.pauseFlag->load();
    progress.isCancelled = m_options.cancelFlag && m_options.cancelFlag->load();
    
    m_options.progressCallback(progress);
}

void AsyncCopyEngine::ProgressReporterThread() {
    while (!m_stopProgress && !m_shutdown) {
        ReportProgress();
        std::this_thread::sleep_for(std::chrono::milliseconds(m_options.progressIntervalMs));
    }
}

} // namespace MigrationTool

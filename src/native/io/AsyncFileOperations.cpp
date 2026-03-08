// ============================================================================
// AsyncFileOperations.cpp
// High-Performance Async File Operations Implementation
// OpenWizz Profile Migration Tool
//
// ITERATION 6 OPTIMIZATIONS:
// - Disk-aware buffer sizing (larger for SSD, smaller for HDD)
// - Buffer pool to reduce allocations
// - Memory-mapped file support for large files (>100MB)
// - Prefetching for sequential reads
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../include/AsyncFileOperations.hpp"
#include "../include/Common.hpp"
#include "../include/Logging.hpp"
#include <windows.h>
#include <wincrypt.h>
#include <winioctl.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <unordered_set>

#pragma comment(lib, "advapi32.lib")

namespace fs = std::filesystem;

namespace MigrationTool {

// =========================================================================
// ITERATION 6: DISK TYPE DETECTION FOR BUFFER SIZING
// DiskType is now defined in Common.hpp
// =========================================================================

static DiskType DetectDiskType(const std::wstring& path) {
        if (path.empty()) return DiskType::Unknown;
        if (path.length() >= 2 && path[0] == L'\\' && path[1] == L'\\') {
            return DiskType::Network;
        }
        if (path.length() < 2 || path[1] != L':') {
            return DiskType::SSD;  // Default for relative paths
        }

        wchar_t volumePath[4] = { path[0], L':', L'\\', L'\0' };
        UINT driveType = GetDriveTypeW(volumePath);
        
        switch (driveType) {
            case DRIVE_REMOTE: return DiskType::Network;
            case DRIVE_REMOVABLE: return DiskType::Removable;
            case DRIVE_CDROM: return DiskType::Removable;
        }

        wchar_t physicalDrive[16];
        swprintf_s(physicalDrive, 16, L"\\\\.\\%c:", path[0]);

        HANDLE hDevice = CreateFileW(physicalDrive, 0,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr, OPEN_EXISTING, 0, nullptr);

        if (hDevice == INVALID_HANDLE_VALUE) {
            return DiskType::SSD;
        }

        STORAGE_PROPERTY_QUERY query = {};
        query.PropertyId = StorageDeviceSeekPenaltyProperty;
        query.QueryType = PropertyStandardQuery;

        DEVICE_SEEK_PENALTY_DESCRIPTOR seekPenalty = {};
        DWORD bytesReturned = 0;

        BOOL result = DeviceIoControl(hDevice, IOCTL_STORAGE_QUERY_PROPERTY,
            &query, sizeof(query), &seekPenalty, sizeof(seekPenalty),
            &bytesReturned, nullptr);

        CloseHandle(hDevice);

        if (result && bytesReturned >= sizeof(DEVICE_SEEK_PENALTY_DESCRIPTOR)) {
            return seekPenalty.IncursSeekPenalty ? DiskType::HDD : DiskType::SSD;
        }

        return DiskType::SSD;
    }

    // =========================================================================
    // ITERATION 6: ADAPTIVE BUFFER SIZING
    // =========================================================================

    static size_t GetOptimalBufferSize(DiskType srcType, DiskType dstType, uint64_t fileSize) {
        // Base buffer sizes by disk type
        size_t baseSize;
        
        // If either is HDD, use smaller buffer to avoid too much seek latency
        if (srcType == DiskType::HDD || dstType == DiskType::HDD) {
            baseSize = 256 * 1024;  // 256 KB for HDD
        }
        else if (srcType == DiskType::Network || dstType == DiskType::Network) {
            baseSize = 1024 * 1024;  // 1 MB for network
        }
        else {
            baseSize = 4 * 1024 * 1024;  // 4 MB for SSD
        }

        // Adjust based on file size
        if (fileSize < 1024 * 1024) {
            // Small files: use smaller buffer
            return std::min(baseSize, static_cast<size_t>(64 * 1024));
        }
        else if (fileSize > 100 * 1024 * 1024) {
            // Large files: use larger buffer on SSD
            if (srcType == DiskType::SSD && dstType == DiskType::SSD) {
                return 8 * 1024 * 1024;  // 8 MB for large SSD-to-SSD
            }
        }

        return baseSize;
    }

    // =========================================================================
    // ITERATION 6: BUFFER POOL
    // =========================================================================

    class BufferPool {
    public:
        static constexpr size_t SMALL_BUFFER = 256 * 1024;    // 256 KB
        static constexpr size_t MEDIUM_BUFFER = 1024 * 1024;  // 1 MB
        static constexpr size_t LARGE_BUFFER = 4 * 1024 * 1024;  // 4 MB
        static constexpr size_t XLARGE_BUFFER = 8 * 1024 * 1024; // 8 MB
        static constexpr size_t MAX_POOLED_BUFFERS = 8;

        struct BufferHandle {
            void* data;
            size_t size;
            BufferPool* pool;
            bool isValid;

            BufferHandle() : data(nullptr), size(0), pool(nullptr), isValid(false) {}
            BufferHandle(void* d, size_t s, BufferPool* p, bool valid = true) 
                : data(d), size(s), pool(p), isValid(valid) {}
            
            ~BufferHandle() {
                if (pool && data) {
                    pool->Release(data, size);
                }
            }

            BufferHandle(const BufferHandle&) = delete;
            BufferHandle& operator=(const BufferHandle&) = delete;
            
            BufferHandle(BufferHandle&& other) noexcept 
                : data(other.data), size(other.size), pool(other.pool), isValid(other.isValid) {
                other.data = nullptr;
                other.pool = nullptr;
                other.isValid = false;
            }
            
            BufferHandle& operator=(BufferHandle&& other) noexcept {
                if (this != &other) {
                    // Release current buffer if any
                    if (pool && data) {
                        pool->Release(data, size);
                    }
                    // Take ownership of other's buffer
                    data = other.data;
                    size = other.size;
                    pool = other.pool;
                    isValid = other.isValid;
                    // Invalidate other
                    other.data = nullptr;
                    other.pool = nullptr;
                    other.isValid = false;
                }
                return *this;
            }
            
            explicit operator bool() const { return isValid && data != nullptr; }
        };

        BufferHandle Acquire(size_t requestedSize) {
            // Round up to nearest pool size
            size_t poolSize;
            if (requestedSize <= SMALL_BUFFER) poolSize = SMALL_BUFFER;
            else if (requestedSize <= MEDIUM_BUFFER) poolSize = MEDIUM_BUFFER;
            else if (requestedSize <= LARGE_BUFFER) poolSize = LARGE_BUFFER;
            else poolSize = XLARGE_BUFFER;

            std::lock_guard<std::mutex> lock(m_mutex);

            // Check pool for matching buffer
            auto& pool = GetPool(poolSize);
            if (!pool.empty()) {
                void* buf = pool.back();
                pool.pop_back();
                return BufferHandle(buf, poolSize, this, true);
            }

            // Allocate new buffer with VirtualAlloc for alignment
            // No fallback - VirtualAlloc is the only allocator used, ensuring consistent deallocation
            void* buf = VirtualAlloc(nullptr, poolSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            if (!buf) {
                // Memory pressure - return invalid handle rather than risking inconsistent allocation
                OwLog::Error(L"BufferPool: VirtualAlloc failed for size " + 
                    std::to_wstring(poolSize) + L", system may be under memory pressure", L"AsyncFileOps");
                return BufferHandle(nullptr, 0, nullptr, false);
            }

            return BufferHandle(buf, poolSize, this, true);
        }

        void Release(void* buffer, size_t size) {
            if (!buffer) return;

            std::lock_guard<std::mutex> lock(m_mutex);
            
            auto& pool = GetPool(size);
            if (pool.size() < MAX_POOLED_BUFFERS) {
                pool.push_back(buffer);
            } else {
                VirtualFree(buffer, 0, MEM_RELEASE);
            }
        }

        void Clear() {
            std::lock_guard<std::mutex> lock(m_mutex);
            for (auto* buf : m_smallBuffers) VirtualFree(buf, 0, MEM_RELEASE);
            for (auto* buf : m_mediumBuffers) VirtualFree(buf, 0, MEM_RELEASE);
            for (auto* buf : m_largeBuffers) VirtualFree(buf, 0, MEM_RELEASE);
            for (auto* buf : m_xlargeBuffers) VirtualFree(buf, 0, MEM_RELEASE);
            m_smallBuffers.clear();
            m_mediumBuffers.clear();
            m_largeBuffers.clear();
            m_xlargeBuffers.clear();
        }

        ~BufferPool() { Clear(); }

    private:
        std::vector<void*>& GetPool(size_t size) {
            if (size <= SMALL_BUFFER) return m_smallBuffers;
            if (size <= MEDIUM_BUFFER) return m_mediumBuffers;
            if (size <= LARGE_BUFFER) return m_largeBuffers;
            return m_xlargeBuffers;
        }

        std::mutex m_mutex;
        std::vector<void*> m_smallBuffers;
        std::vector<void*> m_mediumBuffers;
        std::vector<void*> m_largeBuffers;
        std::vector<void*> m_xlargeBuffers;
    };

    static BufferPool g_bufferPool;

    // =========================================================================
    // ITERATION 6: MEMORY-MAPPED FILE COPY FOR LARGE FILES
    // =========================================================================

    static bool CopyFileMemoryMapped(
        const std::wstring& source,
        const std::wstring& target,
        uint64_t& bytesCopied,
        std::atomic<bool>& cancelled)
    {
        bytesCopied = 0;

        HANDLE hSource = CreateFileW(source.c_str(), GENERIC_READ, FILE_SHARE_READ,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        
        if (hSource == INVALID_HANDLE_VALUE) return false;

        LARGE_INTEGER fileSize;
        if (!GetFileSizeEx(hSource, &fileSize)) {
            CloseHandle(hSource);
            return false;
        }

        // Create file mapping for source
        HANDLE hSourceMapping = CreateFileMappingW(hSource, nullptr, PAGE_READONLY, 0, 0, nullptr);
        if (!hSourceMapping) {
            CloseHandle(hSource);
            return false;
        }

        // Create destination file
        HANDLE hDest = CreateFileW(target.c_str(), GENERIC_READ | GENERIC_WRITE, 0,
            nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        
        if (hDest == INVALID_HANDLE_VALUE) {
            CloseHandle(hSourceMapping);
            CloseHandle(hSource);
            return false;
        }

        // Pre-allocate destination
        SetFilePointerEx(hDest, fileSize, nullptr, FILE_BEGIN);
        SetEndOfFile(hDest);

        // Create file mapping for destination
        HANDLE hDestMapping = CreateFileMappingW(hDest, nullptr, PAGE_READWRITE, 0, 0, nullptr);
        if (!hDestMapping) {
            CloseHandle(hDest);
            CloseHandle(hSourceMapping);
            CloseHandle(hSource);
            DeleteFileW(target.c_str());
            return false;
        }

        // Copy in chunks (1GB max per view)
        constexpr uint64_t VIEW_SIZE = 1024ULL * 1024 * 1024;
        uint64_t offset = 0;
        uint64_t remaining = static_cast<uint64_t>(fileSize.QuadPart);
        bool success = true;

        while (remaining > 0 && !cancelled.load()) {
            uint64_t chunkSize = std::min(remaining, VIEW_SIZE);
            
            LARGE_INTEGER liOffset;
            liOffset.QuadPart = offset;

            void* srcView = MapViewOfFile(hSourceMapping, FILE_MAP_READ,
                liOffset.HighPart, liOffset.LowPart, static_cast<SIZE_T>(chunkSize));
            
            if (!srcView) {
                success = false;
                break;
            }

            void* dstView = MapViewOfFile(hDestMapping, FILE_MAP_WRITE,
                liOffset.HighPart, liOffset.LowPart, static_cast<SIZE_T>(chunkSize));
            
            if (!dstView) {
                UnmapViewOfFile(srcView);
                success = false;
                break;
            }

            memcpy(dstView, srcView, static_cast<size_t>(chunkSize));
            FlushViewOfFile(dstView, static_cast<SIZE_T>(chunkSize));

            UnmapViewOfFile(srcView);
            UnmapViewOfFile(dstView);

            offset += chunkSize;
            remaining -= chunkSize;
            bytesCopied = offset;
        }

        CloseHandle(hDestMapping);
        CloseHandle(hDest);
        CloseHandle(hSourceMapping);
        CloseHandle(hSource);

        if (!success || cancelled.load()) {
            DeleteFileW(target.c_str());
            return false;
        }

        return true;
    }

    // =========================================================================
    // SHA-256 Implementation using Windows CryptoAPI (unchanged)
    // =========================================================================

    class SHA256Context {
    public:
        SHA256Context() : m_hProv(0), m_hHash(0) {
            if (!CryptAcquireContextW(&m_hProv, nullptr, nullptr, 
                                       PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) {
                throw std::runtime_error("CryptAcquireContext failed");
            }
            if (!CryptCreateHash(m_hProv, CALG_SHA_256, 0, 0, &m_hHash)) {
                CryptReleaseContext(m_hProv, 0);
                throw std::runtime_error("CryptCreateHash failed");
            }
        }

        ~SHA256Context() {
            if (m_hHash) CryptDestroyHash(m_hHash);
            if (m_hProv) CryptReleaseContext(m_hProv, 0);
        }

        void Update(const void* data, size_t length) {
            if (!CryptHashData(m_hHash, static_cast<const BYTE*>(data), 
                              static_cast<DWORD>(length), 0)) {
                throw std::runtime_error("CryptHashData failed");
            }
        }

        std::wstring Finalize() {
            BYTE hash[32];
            DWORD hashLen = sizeof(hash);
            if (!CryptGetHashParam(m_hHash, HP_HASHVAL, hash, &hashLen, 0)) {
                throw std::runtime_error("CryptGetHashParam failed");
            }

            std::wstringstream ss;
            ss << std::hex << std::setfill(L'0');
            for (DWORD i = 0; i < hashLen; i++) {
                ss << std::setw(2) << hash[i];
            }
            return ss.str();
        }

    private:
        HCRYPTPROV m_hProv;
        HCRYPTHASH m_hHash;
    };

    // =========================================================================
    // AsyncFileOperations Implementation (ITERATION 6 optimized)
    // =========================================================================

    AsyncFileOperations::AsyncFileOperations() {
        // Default initialization
    }

    AsyncFileOperations::~AsyncFileOperations() {
        Cancel();
        ShutdownThreadPool();
    }

    void AsyncFileOperations::SetProgressCallback(AsyncProgressCallback callback) {
        std::lock_guard<std::mutex> lock(m_callbackMutex);
        m_progressCallback = callback;
    }

    void AsyncFileOperations::SetLogCallback(AsyncLogCallback callback) {
        std::lock_guard<std::mutex> lock(m_callbackMutex);
        m_logCallback = callback;
    }

    void AsyncFileOperations::InitializeThreadPool(int threadCount) {
        ShutdownThreadPool();
        
        m_stopWorkers = false;
        int count = threadCount > 0 ? threadCount : GetOptimalThreadCount();
        
        for (int i = 0; i < count; i++) {
            m_workers.emplace_back(&AsyncFileOperations::WorkerThread, this);
        }
        
        Log(LOG_INFO, L"Thread pool initialized with " + std::to_wstring(count) + L" workers");
    }

    void AsyncFileOperations::ShutdownThreadPool() {
        {
            std::lock_guard<std::mutex> lock(m_queueMutex);
            m_stopWorkers = true;
        }
        m_queueCondition.notify_all();
        m_pauseCondition.notify_all();
        
        for (auto& worker : m_workers) {
            if (worker.joinable()) {
                worker.join();
            }
        }
        m_workers.clear();
    }

    void AsyncFileOperations::WorkerThread() {
        while (true) {
            std::function<void()> task;
            
            {
                std::unique_lock<std::mutex> lock(m_queueMutex);
                m_queueCondition.wait(lock, [this] {
                    return m_stopWorkers || !m_taskQueue.empty();
                });
                
                if (m_stopWorkers && m_taskQueue.empty()) {
                    return;
                }
                
                task = std::move(m_taskQueue.front());
                m_taskQueue.pop();
            }
            
            // Check for pause
            WaitIfPaused();
            
            if (!m_isCancelled) {
                task();
            }
        }
    }

    void AsyncFileOperations::EnqueueTask(std::function<void()> task) {
        {
            std::lock_guard<std::mutex> lock(m_queueMutex);
            m_taskQueue.push(std::move(task));
        }
        m_queueCondition.notify_one();
    }

    void AsyncFileOperations::WaitIfPaused() {
        std::unique_lock<std::mutex> lock(m_pauseMutex);
        m_pauseCondition.wait(lock, [this] {
            return !m_isPaused || m_isCancelled;
        });
    }

    void AsyncFileOperations::Pause() {
        m_isPaused = true;
        Log(LOG_INFO, L"Operation paused");
        ReportProgress(L"", L"Paused");
    }

    void AsyncFileOperations::Resume() {
        m_isPaused = false;
        m_pauseCondition.notify_all();
        Log(LOG_INFO, L"Operation resumed");
    }

    void AsyncFileOperations::Cancel() {
        m_isCancelled = true;
        m_isPaused = false;
        m_pauseCondition.notify_all();
        m_queueCondition.notify_all();
        Log(LOG_WARNING, L"Operation cancelled");
    }

    void AsyncFileOperations::Log(int level, const std::wstring& message) {
        // Log to internal system
        switch (level) {
        case LOG_DEBUG:   OwLog::Debug(message, L"AsyncOps"); break;
        case LOG_INFO:    OwLog::Info(message, L"AsyncOps"); break;
        case LOG_WARNING: OwLog::Warn(message, L"AsyncOps"); break;
        case LOG_ERROR:   OwLog::Error(message, L"AsyncOps"); break;
        case LOG_SUCCESS: OwLog::Success(message, L"AsyncOps"); break;
        }
        
        // Callback
        std::lock_guard<std::mutex> lock(m_callbackMutex);
        if (m_logCallback) {
            m_logCallback(level, message);
        }
    }

    void AsyncFileOperations::ReportProgress(const std::wstring& currentFile, const std::wstring& stage) {
        FileOperationProgress progress;
        progress.currentFile = currentFile;
        progress.currentStage = stage;
        progress.bytesProcessed = m_bytesProcessed.load();
        progress.totalBytes = m_totalBytes;
        progress.filesProcessed = m_filesProcessed.load();
        progress.totalFiles = m_totalFiles;
        progress.isPaused = m_isPaused.load();
        progress.isCancelled = m_isCancelled.load();
        
        // Calculate speed
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - m_lastProgressTime).count();
        
        if (elapsed > 100) {  // Update speed every 100ms minimum
            uint64_t currentBytes = m_bytesProcessed.load();
            uint64_t bytesDelta = currentBytes - m_lastProgressBytes;
            
            if (elapsed > 0) {
                progress.speedMBps = (bytesDelta / 1024.0 / 1024.0) / (elapsed / 1000.0);
            }
            
            m_lastProgressTime = now;
            m_lastProgressBytes = currentBytes;
            
            // Calculate ETA
            if (progress.speedMBps > 0 && m_totalBytes > currentBytes) {
                uint64_t remainingBytes = m_totalBytes - currentBytes;
                double remainingMB = remainingBytes / 1024.0 / 1024.0;
                progress.estimatedSecondsRemaining = static_cast<int>(remainingMB / progress.speedMBps);
            }
        }
        
        // Calculate overall percentage
        if (m_totalBytes > 0) {
            progress.overallPercent = static_cast<int>((progress.bytesProcessed * 100) / m_totalBytes);
        } else if (m_totalFiles > 0) {
            progress.overallPercent = static_cast<int>((progress.filesProcessed * 100) / m_totalFiles);
        }
        
        // Build status message
        std::wstringstream status;
        status << L"Processing " << progress.filesProcessed << L"/" << progress.totalFiles << L" files";
        if (progress.speedMBps > 0.1) {
            status << L" (" << std::fixed << std::setprecision(1) << progress.speedMBps << L" MB/s)";
        }
        progress.statusMessage = status.str();
        
        // Callback
        std::lock_guard<std::mutex> lock(m_callbackMutex);
        if (m_progressCallback) {
            m_progressCallback(progress);
        }
    }

    std::wstring AsyncFileOperations::CalculateSHA256(const std::wstring& filePath) {
        try {
            SHA256Context ctx;
            
            HANDLE hFile = CreateFileW(
                filePath.c_str(),
                GENERIC_READ,
                FILE_SHARE_READ,
                nullptr,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                nullptr
            );
            
            if (hFile == INVALID_HANDLE_VALUE) {
                return L"";
            }
            
            std::vector<BYTE> buffer(1024 * 1024);  // 1 MB buffer
            DWORD bytesRead;
            
            while (ReadFile(hFile, buffer.data(), static_cast<DWORD>(buffer.size()), &bytesRead, nullptr) && bytesRead > 0) {
                ctx.Update(buffer.data(), bytesRead);
            }
            
            CloseHandle(hFile);
            return ctx.Finalize();
        }
        catch (...) {
            return L"";
        }
    }

    bool AsyncFileOperations::VerifyIntegrity(
        const std::wstring& sourceFile,
        const std::wstring& targetFile) {
        
        std::wstring srcHash = CalculateSHA256(sourceFile);
        std::wstring dstHash = CalculateSHA256(targetFile);
        
        if (srcHash.empty() || dstHash.empty()) {
            return false;
        }
        
        return srcHash == dstHash;
    }

    std::vector<std::pair<std::wstring, std::wstring>> AsyncFileOperations::ScanDirectory(
        const std::wstring& sourceDir,
        const std::wstring& targetDir,
        const AsyncCopyOptions& options) {
        
        std::vector<std::pair<std::wstring, std::wstring>> filePairs;
        
        // =====================================================================
        // EXCLUSION TRACKING: Track what files are being excluded for reporting
        // =====================================================================
        uint64_t excludedCount = 0;
        uint64_t excludedBytes = 0;
        
        auto shouldExclude = [&options, &excludedCount, &excludedBytes](const std::wstring& path, uint64_t fileSize) -> bool {
            // Check patterns
            for (const auto& pattern : options.excludePatterns) {
                if (path.find(pattern) != std::wstring::npos) {
                    excludedCount++;
                    excludedBytes += fileSize;
                    
                    // Log detailed exclusion for large files (>10MB)
                    if (fileSize > 10 * 1024 * 1024) {
                        OwLog::Debug(std::format(L"Excluded (pattern '{}'): {} ({:.1f} MB)", 
                            pattern, path, fileSize / 1024.0 / 1024.0), L"FileCopy");
                    }
                    return true;
                }
            }
            
            // Check extensions
            fs::path p(path);
            std::wstring ext = p.extension().wstring();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
            
            for (const auto& excludeExt : options.excludeExtensions) {
                if (ext == excludeExt) {
                    excludedCount++;
                    excludedBytes += fileSize;
                    return true;
                }
            }
            
            return false;
        };
        
        try {
            for (const auto& entry : fs::recursive_directory_iterator(
                sourceDir, fs::directory_options::skip_permission_denied)) {
                
                if (m_isCancelled) break;
                
                if (entry.is_regular_file()) {
                    std::wstring srcPath = entry.path().wstring();
                    uint64_t fileSize = entry.file_size();
                    
                    if (shouldExclude(srcPath, fileSize)) {
                        continue;
                    }
                    
                    // Skip symlinks unless explicitly following
                    if (entry.is_symlink() && !options.followSymlinks) {
                        continue;
                    }
                    
                    // Calculate relative path
                    fs::path relativePath = fs::relative(entry.path(), sourceDir);
                    fs::path dstPath = fs::path(targetDir) / relativePath;
                    
                    filePairs.emplace_back(srcPath, dstPath.wstring());
                    m_totalBytes += fileSize;
                }
            }
        }
        catch (const std::exception& e) {
            Log(LOG_ERROR, L"Error scanning directory: " + 
                std::wstring(e.what(), e.what() + strlen(e.what())));
        }
        
        // =====================================================================
        // EXCLUSION SUMMARY: Report what was excluded for transparency
        // =====================================================================
        if (excludedCount > 0) {
            std::wstring summary = std::format(
                L"File Exclusion Summary: {} files ({:.2f} GB) excluded by filters. "
                L"To include all files, use fullCopy mode.",
                excludedCount,
                excludedBytes / 1024.0 / 1024.0 / 1024.0);
            
            OwLog::Warn(summary, L"FileCopy");
            Log(LOG_WARNING, summary);
        }
        
        return filePairs;
    }

    bool AsyncFileOperations::CopySingleFileInternal(
        const std::wstring& source,
        const std::wstring& target,
        const AsyncCopyOptions& options,
        std::wstring& outChecksum) {
        
        outChecksum.clear();
        
        // Create parent directory
        fs::path targetPath(target);
        if (targetPath.has_parent_path()) {
            try {
                fs::create_directories(targetPath.parent_path());
            }
            catch (...) {
                // Directory might already exist
            }
        }

        // Get file size first
        LARGE_INTEGER fileSize;
        {
            HANDLE hFile = CreateFileW(source.c_str(), GENERIC_READ, FILE_SHARE_READ,
                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (hFile == INVALID_HANDLE_VALUE) {
                DWORD error = GetLastError();
                Log(LOG_ERROR, L"Cannot open source file: " + source + L" (Error: " + std::to_wstring(error) + L")");
                return false;
            }
            GetFileSizeEx(hFile, &fileSize);
            CloseHandle(hFile);
        }

        // ITERATION 6: Choose copy method based on file size and disk type
        DiskType srcType = DetectDiskType(source);
        DiskType dstType = DetectDiskType(target);

        // For large files on SSD, use memory-mapped copy
        if (fileSize.QuadPart > 100 * 1024 * 1024 && 
            srcType == DiskType::SSD && dstType == DiskType::SSD) {
            
            uint64_t copied = 0;
            if (CopyFileMemoryMapped(source, target, copied, m_isCancelled)) {
                m_bytesProcessed += copied;
                
                // Calculate checksum if needed
                if (options.verifyChecksums) {
                    outChecksum = CalculateSHA256(target);
                }
                
                if (options.preserveTimestamps) {
                    try { fs::last_write_time(target, fs::last_write_time(source)); }
                    catch (...) {}
                }
                
                return true;
            }
            // Fall through to standard copy on failure
        }

        // ITERATION 6: Get optimal buffer size
        size_t bufferSize = GetOptimalBufferSize(srcType, dstType, fileSize.QuadPart);
        
        // Use buffer from pool
        auto bufferHandle = g_bufferPool.Acquire(bufferSize);
        if (!bufferHandle.data) {
            Log(LOG_ERROR, L"Failed to allocate buffer for: " + source);
            return false;
        }

        // Open source file with sequential scan hint
        HANDLE hSource = CreateFileW(
            source.c_str(),
            GENERIC_READ,
            FILE_SHARE_READ,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
            nullptr
        );
        
        if (hSource == INVALID_HANDLE_VALUE) {
            DWORD error = GetLastError();
            Log(LOG_ERROR, L"Cannot open source file: " + source + L" (Error: " + std::to_wstring(error) + L")");
            return false;
        }
        
        // Open destination file
        HANDLE hDest = CreateFileW(
            target.c_str(),
            GENERIC_WRITE,
            0,
            nullptr,
            options.overwriteExisting ? CREATE_ALWAYS : CREATE_NEW,
            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN | FILE_FLAG_WRITE_THROUGH,
            nullptr
        );
        
        if (hDest == INVALID_HANDLE_VALUE) {
            DWORD error = GetLastError();
            CloseHandle(hSource);
            
            if (error == ERROR_FILE_EXISTS && !options.overwriteExisting) {
                Log(LOG_INFO, L"Skipped (exists): " + target);
                return true;
            }
            
            Log(LOG_ERROR, L"Cannot create target file: " + target + L" (Error: " + std::to_wstring(error) + L")");
            return false;
        }

        // Pre-allocate destination for better performance
        if (fileSize.QuadPart > 0) {
            SetFilePointerEx(hDest, fileSize, nullptr, FILE_BEGIN);
            SetEndOfFile(hDest);
            SetFilePointerEx(hDest, {0}, nullptr, FILE_BEGIN);
        }
        
        // Copy with optional checksum
        DWORD bytesRead, bytesWritten;
        uint64_t totalCopied = 0;
        bool success = true;
        
        std::unique_ptr<SHA256Context> hashCtx;
        if (options.verifyChecksums) {
            try {
                hashCtx = std::make_unique<SHA256Context>();
            }
            catch (...) {
                // Continue without checksum
            }
        }
        
        while (ReadFile(hSource, bufferHandle.data, static_cast<DWORD>(bufferHandle.size), &bytesRead, nullptr) && bytesRead > 0) {
            WaitIfPaused();
            if (m_isCancelled) {
                success = false;
                break;
            }
            
            if (hashCtx) {
                hashCtx->Update(bufferHandle.data, bytesRead);
            }
            
            if (!WriteFile(hDest, bufferHandle.data, bytesRead, &bytesWritten, nullptr) || bytesWritten != bytesRead) {
                DWORD error = GetLastError();
                Log(LOG_ERROR, L"Write failed: " + target + L" (Error: " + std::to_wstring(error) + L")");
                success = false;
                break;
            }
            
            totalCopied += bytesRead;
            m_bytesProcessed += bytesRead;
            
            ReportProgress(fs::path(source).filename().wstring(), L"Copying Files");
        }
        
        CloseHandle(hSource);
        CloseHandle(hDest);
        
        if (!success) {
            DeleteFileW(target.c_str());
            return false;
        }
        
        if (hashCtx) {
            try {
                outChecksum = hashCtx->Finalize();
            }
            catch (...) {}
        }
        
        if (options.preserveTimestamps) {
            try {
                fs::last_write_time(target, fs::last_write_time(source));
            }
            catch (...) {}
        }
        
        return true;
    }

    FileOperationResult AsyncFileOperations::CopyDirectoryAsync(
        const std::wstring& sourceDir,
        const std::wstring& targetDir,
        const AsyncCopyOptions& options) {
        
        FileOperationResult result;
        result.success = false;
        
        // Reset state
        m_isPaused = false;
        m_isCancelled = false;
        m_isRunning = true;
        m_bytesProcessed = 0;
        m_filesProcessed = 0;
        m_filesFailed = 0;
        m_totalBytes = 0;
        m_totalFiles = 0;
        m_lastProgressBytes = 0;
        
        m_startTime = std::chrono::steady_clock::now();
        m_lastProgressTime = m_startTime;
        
        // Save state for resume
        {
            std::lock_guard<std::mutex> lock(m_stateMutex);
            m_currentState.sourceRoot = sourceDir;
            m_currentState.targetRoot = targetDir;
            m_currentState.completedFiles.clear();
        }
        
        Log(LOG_INFO, L"Starting async copy from " + sourceDir + L" to " + targetDir);
        ReportProgress(L"", L"Scanning files...");
        
        // Scan directory for files
        auto filePairs = ScanDirectory(sourceDir, targetDir, options);
        
        if (m_isCancelled) {
            result.errorMessage = L"Operation cancelled";
            m_isRunning = false;
            return result;
        }
        
        m_totalFiles = static_cast<int>(filePairs.size());
        
        Log(LOG_INFO, L"Found " + std::to_wstring(m_totalFiles) + L" files (" + FormatBytes(m_totalBytes) + L")");
        
        if (filePairs.empty()) {
            result.success = true;
            result.errorMessage = L"No files to copy";
            m_isRunning = false;
            return result;
        }
        
        // Initialize thread pool
        InitializeThreadPool(options.threadCount);
        
        // Mutex for result aggregation
        std::mutex resultMutex;
        std::atomic<int> completedTasks{0};
        int totalTasks = static_cast<int>(filePairs.size());
        
        // Enqueue all file copy tasks
        for (const auto& [src, dst] : filePairs) {
            if (m_isCancelled) break;
            
            EnqueueTask([this, src, dst, &options, &result, &resultMutex, &completedTasks, totalTasks]() {
                std::wstring checksum;
                bool success = false;
                
                // Retry logic
                for (int attempt = 0; attempt <= options.maxRetries; attempt++) {
                    if (m_isCancelled) break;
                    
                    success = CopySingleFileInternal(src, dst, options, checksum);
                    
                    if (success) {
                        // Verify checksum if we have one
                        if (options.verifyChecksums && !checksum.empty()) {
                            std::wstring dstChecksum = CalculateSHA256(dst);
                            if (checksum != dstChecksum) {
                                Log(LOG_ERROR, L"Checksum mismatch: " + src);
                                success = false;
                                DeleteFileW(dst.c_str());
                                
                                std::lock_guard<std::mutex> lock(resultMutex);
                                result.checksumMismatches++;
                            } else {
                                std::lock_guard<std::mutex> lock(resultMutex);
                                result.checksums[src] = checksum;
                            }
                        }
                        break;
                    }
                    
                    if (attempt < options.maxRetries) {
                        Log(LOG_WARNING, L"Retry " + std::to_wstring(attempt + 1) + L" for: " + src);
                        std::this_thread::sleep_for(std::chrono::milliseconds(options.retryDelayMs));
                    }
                }
                
                if (success) {
                    m_filesProcessed++;
                    Log(LOG_DEBUG, L"Copied: " + src);
                    
                    // Save to completed list for resume
                    {
                        std::lock_guard<std::mutex> lock(m_stateMutex);
                        m_currentState.completedFiles.push_back(src);
                    }
                } else {
                    m_filesFailed++;
                    Log(LOG_ERROR, L"Failed: " + src);
                }
                
                completedTasks++;
                
                // Report progress
                ReportProgress(fs::path(src).filename().wstring(), L"Copying Files");
            });
        }
        
        // Wait for all tasks to complete
        while (completedTasks < totalTasks && !m_isCancelled) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            ReportProgress(L"", L"Copying Files");
        }
        
        // Shutdown thread pool
        ShutdownThreadPool();
        
        // Calculate final statistics
        auto endTime = std::chrono::steady_clock::now();
        result.totalTimeSec = std::chrono::duration<double>(endTime - m_startTime).count();
        result.bytesProcessed = m_bytesProcessed.load();
        result.filesProcessed = m_filesProcessed.load();
        result.filesFailed = m_filesFailed.load();
        
        if (result.totalTimeSec > 0) {
            result.averageSpeedMBps = (result.bytesProcessed / 1024.0 / 1024.0) / result.totalTimeSec;
        }
        
        result.success = (result.filesFailed == 0 && !m_isCancelled);
        
        if (m_isCancelled) {
            result.errorMessage = L"Operation cancelled by user";
        } else if (result.filesFailed > 0) {
            result.errorMessage = std::to_wstring(result.filesFailed) + L" files failed to copy";
        }
        
        Log(LOG_SUCCESS, L"Copy complete: " + std::to_wstring(result.filesProcessed) + L" files, " +
            FormatBytes(result.bytesProcessed) + L" in " + 
            std::to_wstring(static_cast<int>(result.totalTimeSec)) + L"s (" +
            std::to_wstring(static_cast<int>(result.averageSpeedMBps)) + L" MB/s)");
        
        m_isRunning = false;
        return result;
    }

    FileOperationResult AsyncFileOperations::CopyFilesAsync(
        const std::vector<std::pair<std::wstring, std::wstring>>& filePairs,
        const AsyncCopyOptions& options) {
        
        FileOperationResult result;
        
        // Calculate total size
        m_totalBytes = 0;
        for (const auto& [src, dst] : filePairs) {
            try {
                if (fs::exists(src) && fs::is_regular_file(src)) {
                    m_totalBytes += fs::file_size(src);
                }
            }
            catch (...) {}
        }
        
        m_totalFiles = static_cast<int>(filePairs.size());
        
        // Use same logic as directory copy
        m_isPaused = false;
        m_isCancelled = false;
        m_isRunning = true;
        m_bytesProcessed = 0;
        m_filesProcessed = 0;
        m_filesFailed = 0;
        m_lastProgressBytes = 0;
        
        m_startTime = std::chrono::steady_clock::now();
        m_lastProgressTime = m_startTime;
        
        InitializeThreadPool(options.threadCount);
        
        std::atomic<int> completedTasks{0};
        int totalTasks = static_cast<int>(filePairs.size());
        std::mutex resultMutex;
        
        for (const auto& [src, dst] : filePairs) {
            if (m_isCancelled) break;
            
            EnqueueTask([this, src, dst, &options, &result, &resultMutex, &completedTasks]() {
                std::wstring checksum;
                bool success = CopySingleFileInternal(src, dst, options, checksum);
                
                if (success) {
                    m_filesProcessed++;
                    if (!checksum.empty()) {
                        std::lock_guard<std::mutex> lock(resultMutex);
                        result.checksums[src] = checksum;
                    }
                } else {
                    m_filesFailed++;
                }
                
                completedTasks++;
                ReportProgress(fs::path(src).filename().wstring(), L"Copying Files");
            });
        }
        
        while (completedTasks < totalTasks && !m_isCancelled) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        
        ShutdownThreadPool();
        
        auto endTime = std::chrono::steady_clock::now();
        result.totalTimeSec = std::chrono::duration<double>(endTime - m_startTime).count();
        result.bytesProcessed = m_bytesProcessed.load();
        result.filesProcessed = m_filesProcessed.load();
        result.filesFailed = m_filesFailed.load();
        
        if (result.totalTimeSec > 0) {
            result.averageSpeedMBps = (result.bytesProcessed / 1024.0 / 1024.0) / result.totalTimeSec;
        }
        
        result.success = (result.filesFailed == 0 && !m_isCancelled);
        
        m_isRunning = false;
        return result;
    }

    OperationState AsyncFileOperations::SaveState() const {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        OperationState state = m_currentState;
        state.processedBytes = m_bytesProcessed.load();
        state.totalBytes = m_totalBytes;
        return state;
    }

    FileOperationResult AsyncFileOperations::ResumeFromState(
        const OperationState& state,
        const AsyncCopyOptions& options) {
        
        Log(LOG_INFO, L"Resuming from saved state...");
        Log(LOG_INFO, L"Completed: " + std::to_wstring(state.completedFiles.size()) + L" files");
        
        // Scan directory again
        auto allFiles = ScanDirectory(state.sourceRoot, state.targetRoot, options);
        
        // Filter out already completed files
        std::vector<std::pair<std::wstring, std::wstring>> remainingFiles;
        std::unordered_set<std::wstring> completedSet(
            state.completedFiles.begin(), state.completedFiles.end());
        
        for (const auto& [src, dst] : allFiles) {
            if (completedSet.find(src) == completedSet.end()) {
                remainingFiles.emplace_back(src, dst);
            }
        }
        
        Log(LOG_INFO, L"Remaining: " + std::to_wstring(remainingFiles.size()) + L" files");
        
        return CopyFilesAsync(remainingFiles, options);
    }

    // =========================================================================
    // Utility Functions Implementation (unchanged)
    // =========================================================================

    int GetOptimalThreadCount() {
        int cores = std::thread::hardware_concurrency();
        return std::min(std::max(cores, 2), 8);
    }

    std::wstring FormatBytes(uint64_t bytes) {
        const wchar_t* units[] = { L"B", L"KB", L"MB", L"GB", L"TB" };
        int unit = 0;
        double size = static_cast<double>(bytes);
        
        while (size >= 1024.0 && unit < 4) {
            size /= 1024.0;
            unit++;
        }
        
        std::wstringstream ss;
        ss << std::fixed << std::setprecision(unit == 0 ? 0 : 1) << size << L" " << units[unit];
        return ss.str();
    }

    std::wstring FormatDuration(int seconds) {
        if (seconds < 0) return L"calculating...";
        if (seconds < 60) return std::to_wstring(seconds) + L"s";
        
        int minutes = seconds / 60;
        int secs = seconds % 60;
        
        if (minutes < 60) {
            return std::to_wstring(minutes) + L"m " + std::to_wstring(secs) + L"s";
        }
        
        int hours = minutes / 60;
        minutes = minutes % 60;
        
        return std::to_wstring(hours) + L"h " + std::to_wstring(minutes) + L"m";
    }

} // namespace MigrationTool

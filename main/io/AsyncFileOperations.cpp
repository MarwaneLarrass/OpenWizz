// ============================================================================
// AsyncFileOperations.cpp
// High-Performance Async File Operations Implementation
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../header/AsyncFileOperations.hpp"
#include "../header/Logging.hpp"
#include <windows.h>
#include <wincrypt.h>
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
    // SHA-256 Implementation using Windows CryptoAPI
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
    // AsyncFileOperations Implementation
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
        
        auto shouldExclude = [&options](const std::wstring& path) -> bool {
            // Check patterns
            for (const auto& pattern : options.excludePatterns) {
                if (path.find(pattern) != std::wstring::npos) {
                    return true;
                }
            }
            
            // Check extensions
            fs::path p(path);
            std::wstring ext = p.extension().wstring();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
            
            for (const auto& excludeExt : options.excludeExtensions) {
                if (ext == excludeExt) {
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
                    
                    if (shouldExclude(srcPath)) {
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
                    m_totalBytes += entry.file_size();
                }
            }
        }
        catch (const std::exception& e) {
            Log(LOG_ERROR, L"Error scanning directory: " + 
                std::wstring(e.what(), e.what() + strlen(e.what())));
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
        
        // Open source file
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
        
        // Get file size
        LARGE_INTEGER fileSize;
        if (!GetFileSizeEx(hSource, &fileSize)) {
            CloseHandle(hSource);
            return false;
        }
        
        // Open destination file
        HANDLE hDest = CreateFileW(
            target.c_str(),
            GENERIC_WRITE,
            0,
            nullptr,
            options.overwriteExisting ? CREATE_ALWAYS : CREATE_NEW,
            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH,
            nullptr
        );
        
        if (hDest == INVALID_HANDLE_VALUE) {
            DWORD error = GetLastError();
            CloseHandle(hSource);
            
            if (error == ERROR_FILE_EXISTS && !options.overwriteExisting) {
                Log(LOG_INFO, L"Skipped (exists): " + target);
                return true;  // Not an error
            }
            
            Log(LOG_ERROR, L"Cannot create target file: " + target + L" (Error: " + std::to_wstring(error) + L")");
            return false;
        }
        
        // Copy with optional checksum
        std::vector<BYTE> buffer(options.bufferSize);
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
        
        while (ReadFile(hSource, buffer.data(), static_cast<DWORD>(buffer.size()), &bytesRead, nullptr) && bytesRead > 0) {
            // Check for pause/cancel
            WaitIfPaused();
            if (m_isCancelled) {
                success = false;
                break;
            }
            
            // Update hash
            if (hashCtx) {
                hashCtx->Update(buffer.data(), bytesRead);
            }
            
            // Write to destination
            if (!WriteFile(hDest, buffer.data(), bytesRead, &bytesWritten, nullptr) || bytesWritten != bytesRead) {
                DWORD error = GetLastError();
                Log(LOG_ERROR, L"Write failed: " + target + L" (Error: " + std::to_wstring(error) + L")");
                success = false;
                break;
            }
            
            totalCopied += bytesRead;
            m_bytesProcessed += bytesRead;
            
            // Report progress periodically
            ReportProgress(fs::path(source).filename().wstring(), L"Copying Files");
        }
        
        CloseHandle(hSource);
        CloseHandle(hDest);
        
        if (!success) {
            // Clean up failed copy
            DeleteFileW(target.c_str());
            return false;
        }
        
        // Get checksum
        if (hashCtx) {
            try {
                outChecksum = hashCtx->Finalize();
            }
            catch (...) {
                // Checksum failed but copy succeeded
            }
        }
        
        // Preserve timestamps
        if (options.preserveTimestamps) {
            try {
                fs::last_write_time(target, fs::last_write_time(source));
            }
            catch (...) {
                // Non-critical
            }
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
    // Utility Functions
    // =========================================================================

    int GetOptimalThreadCount() {
        int cores = std::thread::hardware_concurrency();
        // Use cores for I/O bound work, but cap at 8 for disk operations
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

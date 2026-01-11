// ============================================================================
// AsyncFileOperations.hpp
// High-Performance Async File Operations with Progress Reporting
// OpenWizz Profile Migration Tool
//
// Features:
// - Multi-threaded file copying with thread pool
// - Real-time progress with speed (MB/s) and ETA
// - SHA-256 checksum verification for integrity
// - Pause/Resume capability
// - Detailed logging per-file
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <functional>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <queue>
#include <chrono>
#include <memory>
#include <unordered_map>

namespace MigrationTool {

    // =========================================================================
    // Progress Structures
    // =========================================================================

    /// <summary>
    /// Detailed progress information for UI updates
    /// </summary>
    struct FileOperationProgress {
        // Current operation info
        std::wstring currentFile;           // Current file being processed
        std::wstring currentStage;          // Stage name (e.g., "Copying Files", "Compressing")
        int stageNumber = 0;                // Current stage (1-based)
        int totalStages = 0;                // Total number of stages
        
        // File progress
        uint64_t bytesProcessed = 0;        // Bytes processed so far
        uint64_t totalBytes = 0;            // Total bytes to process
        int filesProcessed = 0;             // Files completed
        int totalFiles = 0;                 // Total files to process
        
        // Speed and timing
        double speedMBps = 0.0;             // Current speed in MB/s
        int estimatedSecondsRemaining = -1; // ETA in seconds (-1 = unknown)
        
        // Overall percentage (0-100)
        int overallPercent = 0;
        
        // Status
        bool isPaused = false;
        bool isCancelled = false;
        std::wstring statusMessage;
    };

    /// <summary>
    /// Callback for progress updates
    /// </summary>
    using AsyncProgressCallback = std::function<void(const FileOperationProgress&)>;

    /// <summary>
    /// Callback for logging
    /// </summary>
    using AsyncLogCallback = std::function<void(int level, const std::wstring& message)>;

    // Log levels
    constexpr int LOG_DEBUG = 0;
    constexpr int LOG_INFO = 1;
    constexpr int LOG_WARNING = 2;
    constexpr int LOG_ERROR = 3;
    constexpr int LOG_SUCCESS = 4;

    // =========================================================================
    // File Operation Result
    // =========================================================================

    struct FileOperationResult {
        bool success = false;
        std::wstring errorMessage;
        
        // Statistics
        uint64_t bytesProcessed = 0;
        int filesProcessed = 0;
        int filesFailed = 0;
        double totalTimeSec = 0.0;
        double averageSpeedMBps = 0.0;
        
        // Checksum results (if enabled)
        std::unordered_map<std::wstring, std::wstring> checksums;  // path -> SHA256
        int checksumMismatches = 0;
    };

    // =========================================================================
    // Async File Options
    // =========================================================================

    struct AsyncCopyOptions {
        // Threading
        int threadCount = 4;                // Number of worker threads (0 = auto)
        
        // Behavior
        bool overwriteExisting = true;      // Overwrite existing files
        bool verifyChecksums = true;        // Verify SHA-256 after copy
        bool preserveTimestamps = true;     // Preserve file modification times
        bool followSymlinks = false;        // Follow symbolic links
        
        // Performance tuning
        size_t bufferSize = 4 * 1024 * 1024;  // 4 MB buffer per thread
        int maxRetries = 3;                    // Retry count for failed files
        int retryDelayMs = 500;                // Delay between retries
        
        // Progress reporting
        int progressIntervalMs = 100;          // How often to report progress
        
        // Exclusion patterns
        std::vector<std::wstring> excludePatterns;
        std::vector<std::wstring> excludeExtensions;
    };

    // =========================================================================
    // Pause/Resume State
    // =========================================================================

    struct OperationState {
        std::vector<std::wstring> pendingFiles;
        std::vector<std::wstring> completedFiles;
        std::wstring currentFile;
        uint64_t currentFileOffset = 0;
        std::wstring sourceRoot;
        std::wstring targetRoot;
        uint64_t totalBytes = 0;
        uint64_t processedBytes = 0;
    };

    // =========================================================================
    // AsyncFileOperations Class
    // =========================================================================

    class AsyncFileOperations {
    public:
        AsyncFileOperations();
        ~AsyncFileOperations();

        // Disable copy
        AsyncFileOperations(const AsyncFileOperations&) = delete;
        AsyncFileOperations& operator=(const AsyncFileOperations&) = delete;

        // =====================================================================
        // Configuration
        // =====================================================================

        /// <summary>
        /// Set progress callback for real-time updates
        /// </summary>
        void SetProgressCallback(AsyncProgressCallback callback);

        /// <summary>
        /// Set logging callback
        /// </summary>
        void SetLogCallback(AsyncLogCallback callback);

        // =====================================================================
        // Operations
        // =====================================================================

        /// <summary>
        /// Copy a directory tree asynchronously with progress
        /// </summary>
        FileOperationResult CopyDirectoryAsync(
            const std::wstring& sourceDir,
            const std::wstring& targetDir,
            const AsyncCopyOptions& options);

        /// <summary>
        /// Copy multiple files in parallel
        /// </summary>
        FileOperationResult CopyFilesAsync(
            const std::vector<std::pair<std::wstring, std::wstring>>& filePairs,
            const AsyncCopyOptions& options);

        /// <summary>
        /// Calculate SHA-256 checksum of a file
        /// </summary>
        std::wstring CalculateSHA256(const std::wstring& filePath);

        /// <summary>
        /// Verify integrity of copied files
        /// </summary>
        bool VerifyIntegrity(
            const std::wstring& sourceFile,
            const std::wstring& targetFile);

        // =====================================================================
        // Pause/Resume/Cancel
        // =====================================================================

        /// <summary>
        /// Pause the current operation
        /// </summary>
        void Pause();

        /// <summary>
        /// Resume a paused operation
        /// </summary>
        void Resume();

        /// <summary>
        /// Cancel the current operation
        /// </summary>
        void Cancel();

        /// <summary>
        /// Check if operation is paused
        /// </summary>
        bool IsPaused() const { return m_isPaused.load(); }

        /// <summary>
        /// Check if operation is cancelled
        /// </summary>
        bool IsCancelled() const { return m_isCancelled.load(); }

        /// <summary>
        /// Check if operation is running
        /// </summary>
        bool IsRunning() const { return m_isRunning.load(); }

        /// <summary>
        /// Save current state for resume
        /// </summary>
        OperationState SaveState() const;

        /// <summary>
        /// Resume from saved state
        /// </summary>
        FileOperationResult ResumeFromState(
            const OperationState& state,
            const AsyncCopyOptions& options);

    private:
        // Thread pool
        std::vector<std::thread> m_workers;
        std::queue<std::function<void()>> m_taskQueue;
        std::mutex m_queueMutex;
        std::condition_variable m_queueCondition;
        std::atomic<bool> m_stopWorkers{false};

        // State
        std::atomic<bool> m_isPaused{false};
        std::atomic<bool> m_isCancelled{false};
        std::atomic<bool> m_isRunning{false};
        std::condition_variable m_pauseCondition;
        std::mutex m_pauseMutex;

        // Progress tracking
        std::atomic<uint64_t> m_bytesProcessed{0};
        std::atomic<int> m_filesProcessed{0};
        std::atomic<int> m_filesFailed{0};
        uint64_t m_totalBytes = 0;
        int m_totalFiles = 0;
        
        // Speed calculation
        std::chrono::steady_clock::time_point m_startTime;
        std::chrono::steady_clock::time_point m_lastProgressTime;
        uint64_t m_lastProgressBytes = 0;

        // Callbacks
        AsyncProgressCallback m_progressCallback;
        AsyncLogCallback m_logCallback;
        std::mutex m_callbackMutex;

        // Current state for pause/resume
        mutable std::mutex m_stateMutex;
        OperationState m_currentState;

        // Internal methods
        void InitializeThreadPool(int threadCount);
        void ShutdownThreadPool();
        void WorkerThread();
        void EnqueueTask(std::function<void()> task);

        bool CopySingleFileInternal(
            const std::wstring& source,
            const std::wstring& target,
            const AsyncCopyOptions& options,
            std::wstring& outChecksum);

        void ReportProgress(const std::wstring& currentFile, const std::wstring& stage);
        void Log(int level, const std::wstring& message);
        void WaitIfPaused();

        std::vector<std::pair<std::wstring, std::wstring>> ScanDirectory(
            const std::wstring& sourceDir,
            const std::wstring& targetDir,
            const AsyncCopyOptions& options);
    };

    // =========================================================================
    // Utility Functions
    // =========================================================================

    /// <summary>
    /// Get optimal thread count for this system
    /// </summary>
    int GetOptimalThreadCount();

    /// <summary>
    /// Format bytes as human-readable string (e.g., "4.5 GB")
    /// </summary>
    std::wstring FormatBytes(uint64_t bytes);

    /// <summary>
    /// Format seconds as human-readable duration (e.g., "5m 30s")
    /// </summary>
    std::wstring FormatDuration(int seconds);

} // namespace MigrationTool

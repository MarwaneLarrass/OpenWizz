// ============================================================================
// ParallelOperations.hpp
// Thread-safe parallel import/export queue management
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <functional>
#include <memory>
#include <cstdint>
#include <map>

namespace MigrationTool {

    /// <summary>
    /// Operation type
    /// </summary>
    enum class ParallelOpType {
        Export,
        Import,
        Verify,
        Compress,
        Decompress
    };

    /// <summary>
    /// Operation status
    /// </summary>
    enum class ParallelOpStatus {
        Queued,
        Running,
        Paused,
        Completed,
        Failed,
        Cancelled
    };

    /// <summary>
    /// Priority level for operations
    /// </summary>
    enum class OpPriority {
        Low = 0,
        Normal = 1,
        High = 2,
        Critical = 3
    };

    /// <summary>
    /// Single operation item in the queue
    /// </summary>
    struct ParallelOperation {
        std::wstring operationId;
        ParallelOpType type = ParallelOpType::Export;
        ParallelOpStatus status = ParallelOpStatus::Queued;
        OpPriority priority = OpPriority::Normal;

        // Operation details
        std::wstring sourcePath;
        std::wstring destinationPath;
        std::wstring profileName;
        std::wstring password;

        // Progress
        int32_t percentComplete = 0;
        uint64_t bytesProcessed = 0;
        uint64_t totalBytes = 0;
        double speedMBps = 0.0;
        int64_t estimatedRemainingMs = 0;
        std::wstring currentFile;
        std::wstring statusMessage;

        // Timing
        int64_t queuedTime = 0;
        int64_t startedTime = 0;
        int64_t completedTime = 0;

        // Result
        bool success = false;
        std::wstring errorMessage;
        std::wstring resultPath;

        // Comparison for priority queue
        bool operator<(const ParallelOperation& other) const {
            return static_cast<int>(priority) < static_cast<int>(other.priority);
        }
    };

    /// <summary>
    /// Callback for operation events
    /// </summary>
    using OperationCallback = std::function<void(const ParallelOperation&)>;

    /// <summary>
    /// Configuration for parallel operations
    /// </summary>
    struct ParallelConfig {
        uint32_t maxConcurrentOps = 2;      // Max parallel operations
        uint32_t maxQueueSize = 100;        // Max queued operations
        bool pauseOnError = false;          // Pause queue on error
        bool autoRetry = true;              // Auto-retry failed operations
        uint32_t maxRetries = 3;            // Max retry count
        uint32_t retryDelayMs = 5000;       // Delay between retries
    };

    /// <summary>
    /// Queue statistics
    /// </summary>
    struct QueueStats {
        uint32_t totalQueued = 0;
        uint32_t running = 0;
        uint32_t completed = 0;
        uint32_t failed = 0;
        uint32_t cancelled = 0;
        uint64_t totalBytesProcessed = 0;
        int64_t totalTimeMs = 0;
        double averageSpeedMBps = 0.0;
    };

    /// <summary>
    /// Parallel operations manager
    /// </summary>
    class ParallelOperationsManager {
    public:
        ParallelOperationsManager();
        ~ParallelOperationsManager();

        // Non-copyable
        ParallelOperationsManager(const ParallelOperationsManager&) = delete;
        ParallelOperationsManager& operator=(const ParallelOperationsManager&) = delete;

        /// <summary>
        /// Initialize the manager with configuration
        /// </summary>
        bool Initialize(const ParallelConfig& config);

        /// <summary>
        /// Shutdown the manager and wait for operations to complete
        /// </summary>
        void Shutdown(bool waitForCompletion = true);

        /// <summary>
        /// Queue an export operation
        /// </summary>
        std::wstring QueueExport(
            const std::wstring& sourcePath,
            const std::wstring& destinationPath,
            const std::wstring& profileName,
            const std::wstring& password = L"",
            OpPriority priority = OpPriority::Normal);

        /// <summary>
        /// Queue an import operation
        /// </summary>
        std::wstring QueueImport(
            const std::wstring& archivePath,
            const std::wstring& destinationUser,
            const std::wstring& password = L"",
            OpPriority priority = OpPriority::Normal);

        /// <summary>
        /// Queue a verification operation
        /// </summary>
        std::wstring QueueVerify(
            const std::wstring& archivePath,
            OpPriority priority = OpPriority::Normal);

        /// <summary>
        /// Cancel a specific operation
        /// </summary>
        bool CancelOperation(const std::wstring& operationId);

        /// <summary>
        /// Cancel all pending operations
        /// </summary>
        void CancelAll();

        /// <summary>
        /// Pause the queue (stop starting new operations)
        /// </summary>
        void PauseQueue();

        /// <summary>
        /// Resume the queue
        /// </summary>
        void ResumeQueue();

        /// <summary>
        /// Get operation by ID
        /// </summary>
        bool GetOperation(const std::wstring& operationId, ParallelOperation& op);

        /// <summary>
        /// Get all operations
        /// </summary>
        std::vector<ParallelOperation> GetAllOperations();

        /// <summary>
        /// Get queue statistics
        /// </summary>
        QueueStats GetStats();

        /// <summary>
        /// Set callback for operation start
        /// </summary>
        void SetOnOperationStarted(OperationCallback callback);

        /// <summary>
        /// Set callback for operation progress
        /// </summary>
        void SetOnOperationProgress(OperationCallback callback);

        /// <summary>
        /// Set callback for operation completion
        /// </summary>
        void SetOnOperationCompleted(OperationCallback callback);

        /// <summary>
        /// Set callback for operation failure
        /// </summary>
        void SetOnOperationFailed(OperationCallback callback);

        /// <summary>
        /// Get configuration
        /// </summary>
        const ParallelConfig& GetConfig() const { return m_config; }

        /// <summary>
        /// Update configuration
        /// </summary>
        void UpdateConfig(const ParallelConfig& config);

        /// <summary>
        /// Check if queue is paused
        /// </summary>
        bool IsPaused() const { return m_paused.load(); }

        /// <summary>
        /// Check if manager is running
        /// </summary>
        bool IsRunning() const { return m_running.load(); }

    private:
        void WorkerThread();
        void ProcessOperation(ParallelOperation& op);
        void ProcessExport(ParallelOperation& op);
        void ProcessImport(ParallelOperation& op);
        void ProcessVerify(ParallelOperation& op);
        
        std::wstring GenerateOperationId();
        void UpdateOperation(const ParallelOperation& op);
        void NotifyCallback(OperationCallback& callback, const ParallelOperation& op);

        ParallelConfig m_config;
        
        std::priority_queue<ParallelOperation> m_queue;
        std::map<std::wstring, ParallelOperation> m_operations;
        std::vector<std::thread> m_workers;
        
        std::mutex m_queueMutex;
        std::mutex m_opMutex;
        std::condition_variable m_queueCond;
        
        std::atomic<bool> m_running{false};
        std::atomic<bool> m_paused{false};
        std::atomic<bool> m_shutdown{false};
        std::atomic<uint32_t> m_activeOperations{0};

        OperationCallback m_onStarted;
        OperationCallback m_onProgress;
        OperationCallback m_onCompleted;
        OperationCallback m_onFailed;
        std::mutex m_callbackMutex;

        QueueStats m_stats;
        std::mutex m_statsMutex;
    };

    // =========================================================================
    // Exported C API for DLL
    // =========================================================================

    struct ExportedParallelOperation {
        wchar_t operationId[64];
        int32_t type;           // ParallelOpType
        int32_t status;         // ParallelOpStatus
        int32_t priority;       // OpPriority
        wchar_t sourcePath[512];
        wchar_t destinationPath[512];
        wchar_t profileName[128];
        int32_t percentComplete;
        uint64_t bytesProcessed;
        uint64_t totalBytes;
        double speedMBps;
        int64_t estimatedRemainingMs;
        wchar_t currentFile[256];
        wchar_t statusMessage[256];
        int64_t queuedTime;
        int64_t startedTime;
        int64_t completedTime;
        int32_t success;
        wchar_t errorMessage[512];
    };

    struct ExportedQueueStats {
        int32_t totalQueued;
        int32_t running;
        int32_t completed;
        int32_t failed;
        int32_t cancelled;
        uint64_t totalBytesProcessed;
        int64_t totalTimeMs;
        double averageSpeedMBps;
    };

} // namespace MigrationTool

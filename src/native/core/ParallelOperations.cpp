// ============================================================================
// ParallelOperations.cpp
// Implementation of parallel import/export operations
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "../include/ParallelOperations.hpp"
#include "../include/Logging.hpp"
#include "../include/Compression.hpp"
#include "../include/ArchiveVerification.hpp"
#include <windows.h>
#include <chrono>
#include <random>
#include <format>

namespace MigrationTool {

    // =========================================================================
    // ParallelOperationsManager Implementation
    // =========================================================================

    ParallelOperationsManager::ParallelOperationsManager() = default;

    ParallelOperationsManager::~ParallelOperationsManager() {
        Shutdown(false);
    }

    bool ParallelOperationsManager::Initialize(const ParallelConfig& config) {
        if (m_running.load()) {
            return false;
        }

        m_config = config;
        m_running = true;
        m_shutdown = false;
        m_paused = false;

        // Start worker threads
        for (uint32_t i = 0; i < config.maxConcurrentOps; i++) {
            m_workers.emplace_back(&ParallelOperationsManager::WorkerThread, this);
        }

        OwLog::Info(std::format(L"Parallel operations manager started with {} workers",
            config.maxConcurrentOps), L"ParallelOps");

        return true;
    }

    void ParallelOperationsManager::Shutdown(bool waitForCompletion) {
        if (!m_running.load()) {
            return;
        }

        OwLog::Info(L"Shutting down parallel operations manager", L"ParallelOps");

        if (!waitForCompletion) {
            CancelAll();
        }

        m_shutdown = true;
        m_queueCond.notify_all();

        // Wait for workers to finish
        for (auto& worker : m_workers) {
            if (worker.joinable()) {
                worker.join();
            }
        }
        m_workers.clear();

        m_running = false;
    }

    std::wstring ParallelOperationsManager::QueueExport(
        const std::wstring& sourcePath,
        const std::wstring& destinationPath,
        const std::wstring& profileName,
        const std::wstring& password,
        OpPriority priority) {

        ParallelOperation op;
        op.operationId = GenerateOperationId();
        op.type = ParallelOpType::Export;
        op.status = ParallelOpStatus::Queued;
        op.priority = priority;
        op.sourcePath = sourcePath;
        op.destinationPath = destinationPath;
        op.profileName = profileName;
        op.password = password;
        op.statusMessage = L"Queued for export";

        auto now = std::chrono::system_clock::now();
        op.queuedTime = std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()).count();

        {
            std::lock_guard<std::mutex> lock(m_queueMutex);
            m_queue.push(op);
        }

        {
            std::lock_guard<std::mutex> lock(m_opMutex);
            m_operations[op.operationId] = op;
        }

        {
            std::lock_guard<std::mutex> lock(m_statsMutex);
            m_stats.totalQueued++;
        }

        m_queueCond.notify_one();

        OwLog::Info(std::format(L"Queued export operation: {}", op.operationId),
            L"ParallelOps");

        return op.operationId;
    }

    std::wstring ParallelOperationsManager::QueueImport(
        const std::wstring& archivePath,
        const std::wstring& destinationUser,
        const std::wstring& password,
        OpPriority priority) {

        ParallelOperation op;
        op.operationId = GenerateOperationId();
        op.type = ParallelOpType::Import;
        op.status = ParallelOpStatus::Queued;
        op.priority = priority;
        op.sourcePath = archivePath;
        op.destinationPath = destinationUser;
        op.password = password;
        op.statusMessage = L"Queued for import";

        auto now = std::chrono::system_clock::now();
        op.queuedTime = std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()).count();

        {
            std::lock_guard<std::mutex> lock(m_queueMutex);
            m_queue.push(op);
        }

        {
            std::lock_guard<std::mutex> lock(m_opMutex);
            m_operations[op.operationId] = op;
        }

        {
            std::lock_guard<std::mutex> lock(m_statsMutex);
            m_stats.totalQueued++;
        }

        m_queueCond.notify_one();

        return op.operationId;
    }

    std::wstring ParallelOperationsManager::QueueVerify(
        const std::wstring& archivePath,
        OpPriority priority) {

        ParallelOperation op;
        op.operationId = GenerateOperationId();
        op.type = ParallelOpType::Verify;
        op.status = ParallelOpStatus::Queued;
        op.priority = priority;
        op.sourcePath = archivePath;
        op.statusMessage = L"Queued for verification";

        auto now = std::chrono::system_clock::now();
        op.queuedTime = std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()).count();

        {
            std::lock_guard<std::mutex> lock(m_queueMutex);
            m_queue.push(op);
        }

        {
            std::lock_guard<std::mutex> lock(m_opMutex);
            m_operations[op.operationId] = op;
        }

        {
            std::lock_guard<std::mutex> lock(m_statsMutex);
            m_stats.totalQueued++;
        }

        m_queueCond.notify_one();

        return op.operationId;
    }

    bool ParallelOperationsManager::CancelOperation(const std::wstring& operationId) {
        std::lock_guard<std::mutex> lock(m_opMutex);

        auto it = m_operations.find(operationId);
        if (it == m_operations.end()) {
            return false;
        }

        if (it->second.status == ParallelOpStatus::Queued) {
            it->second.status = ParallelOpStatus::Cancelled;
            
            std::lock_guard<std::mutex> statsLock(m_statsMutex);
            m_stats.cancelled++;
            
            return true;
        }

        // TODO: Handle cancellation of running operations
        return false;
    }

    void ParallelOperationsManager::CancelAll() {
        std::lock_guard<std::mutex> lock(m_opMutex);

        for (auto& [id, op] : m_operations) {
            if (op.status == ParallelOpStatus::Queued) {
                op.status = ParallelOpStatus::Cancelled;
            }
        }

        // Clear the queue
        std::lock_guard<std::mutex> queueLock(m_queueMutex);
        while (!m_queue.empty()) {
            m_queue.pop();
        }
    }

    void ParallelOperationsManager::PauseQueue() {
        m_paused = true;
        OwLog::Info(L"Queue paused", L"ParallelOps");
    }

    void ParallelOperationsManager::ResumeQueue() {
        m_paused = false;
        m_queueCond.notify_all();
        OwLog::Info(L"Queue resumed", L"ParallelOps");
    }

    bool ParallelOperationsManager::GetOperation(
        const std::wstring& operationId,
        ParallelOperation& op) {

        std::lock_guard<std::mutex> lock(m_opMutex);

        auto it = m_operations.find(operationId);
        if (it == m_operations.end()) {
            return false;
        }

        op = it->second;
        return true;
    }

    std::vector<ParallelOperation> ParallelOperationsManager::GetAllOperations() {
        std::lock_guard<std::mutex> lock(m_opMutex);

        std::vector<ParallelOperation> result;
        result.reserve(m_operations.size());

        for (const auto& [id, op] : m_operations) {
            result.push_back(op);
        }

        return result;
    }

    QueueStats ParallelOperationsManager::GetStats() {
        std::lock_guard<std::mutex> lock(m_statsMutex);
        
        QueueStats stats = m_stats;
        stats.running = m_activeOperations.load();
        
        return stats;
    }

    void ParallelOperationsManager::SetOnOperationStarted(OperationCallback callback) {
        std::lock_guard<std::mutex> lock(m_callbackMutex);
        m_onStarted = std::move(callback);
    }

    void ParallelOperationsManager::SetOnOperationProgress(OperationCallback callback) {
        std::lock_guard<std::mutex> lock(m_callbackMutex);
        m_onProgress = std::move(callback);
    }

    void ParallelOperationsManager::SetOnOperationCompleted(OperationCallback callback) {
        std::lock_guard<std::mutex> lock(m_callbackMutex);
        m_onCompleted = std::move(callback);
    }

    void ParallelOperationsManager::SetOnOperationFailed(OperationCallback callback) {
        std::lock_guard<std::mutex> lock(m_callbackMutex);
        m_onFailed = std::move(callback);
    }

    void ParallelOperationsManager::UpdateConfig(const ParallelConfig& config) {
        // Update config (thread count changes require restart)
        m_config.pauseOnError = config.pauseOnError;
        m_config.autoRetry = config.autoRetry;
        m_config.maxRetries = config.maxRetries;
        m_config.retryDelayMs = config.retryDelayMs;
        m_config.maxQueueSize = config.maxQueueSize;
    }

    void ParallelOperationsManager::WorkerThread() {
        while (!m_shutdown.load()) {
            ParallelOperation op;

            {
                std::unique_lock<std::mutex> lock(m_queueMutex);

                // Wait for work or shutdown
                m_queueCond.wait(lock, [this] {
                    return m_shutdown.load() || 
                           (!m_paused.load() && !m_queue.empty());
                });

                if (m_shutdown.load()) {
                    break;
                }

                if (m_queue.empty()) {
                    continue;
                }

                op = m_queue.top();
                m_queue.pop();
            }

            // Check if operation was cancelled
            {
                std::lock_guard<std::mutex> lock(m_opMutex);
                auto it = m_operations.find(op.operationId);
                if (it != m_operations.end() && 
                    it->second.status == ParallelOpStatus::Cancelled) {
                    continue;
                }
            }

            m_activeOperations++;
            ProcessOperation(op);
            m_activeOperations--;
        }
    }

    void ParallelOperationsManager::ProcessOperation(ParallelOperation& op) {
        auto startTime = std::chrono::system_clock::now();
        op.startedTime = std::chrono::duration_cast<std::chrono::milliseconds>(
            startTime.time_since_epoch()).count();
        op.status = ParallelOpStatus::Running;

        UpdateOperation(op);
        NotifyCallback(m_onStarted, op);

        try {
            switch (op.type) {
                case ParallelOpType::Export:
                    ProcessExport(op);
                    break;
                case ParallelOpType::Import:
                    ProcessImport(op);
                    break;
                case ParallelOpType::Verify:
                    ProcessVerify(op);
                    break;
                default:
                    op.errorMessage = L"Unknown operation type";
                    op.success = false;
                    break;
            }
        }
        catch (const std::exception& e) {
            op.success = false;
            op.errorMessage = std::format(L"Exception: {}",
                std::wstring(e.what(), e.what() + strlen(e.what())));
        }

        auto endTime = std::chrono::system_clock::now();
        op.completedTime = std::chrono::duration_cast<std::chrono::milliseconds>(
            endTime.time_since_epoch()).count();

        op.status = op.success ? ParallelOpStatus::Completed : ParallelOpStatus::Failed;
        UpdateOperation(op);

        // Update stats
        {
            std::lock_guard<std::mutex> lock(m_statsMutex);
            if (op.success) {
                m_stats.completed++;
            } else {
                m_stats.failed++;
            }
            m_stats.totalBytesProcessed += op.bytesProcessed;
            m_stats.totalTimeMs += (op.completedTime - op.startedTime);
        }

        if (op.success) {
            NotifyCallback(m_onCompleted, op);
        } else {
            NotifyCallback(m_onFailed, op);

            if (m_config.pauseOnError) {
                PauseQueue();
            }
        }
    }

    void ParallelOperationsManager::ProcessExport(ParallelOperation& op) {
        op.statusMessage = L"Starting export...";
        UpdateOperation(op);

        // TODO: Call actual export logic
        // For now, simulate the operation
        CompressionOptions options;
        options.format = OwCompressionFormat::WizzFolder;
        options.level = 6;

        std::vector<std::wstring> sourcePaths = { op.sourcePath };
        
        auto result = CreateArchive(sourcePaths, op.destinationPath, options);

        op.success = result.success;
        op.bytesProcessed = result.inputBytes;
        op.totalBytes = result.inputBytes;
        op.resultPath = op.destinationPath;
        op.errorMessage = result.message;

        if (op.success) {
            op.statusMessage = L"Export completed successfully";
        } else {
            op.statusMessage = L"Export failed: " + result.message;
        }
    }

    void ParallelOperationsManager::ProcessImport(ParallelOperation& op) {
        op.statusMessage = L"Starting import...";
        UpdateOperation(op);

        // TODO: Call actual import logic
        CompressionOptions options;
        options.password = op.password;

        auto result = ExtractArchive(op.sourcePath, op.destinationPath, options);

        op.success = result.success;
        op.bytesProcessed = result.outputBytes;
        op.totalBytes = result.outputBytes;
        op.errorMessage = result.message;

        if (op.success) {
            op.statusMessage = L"Import completed successfully";
        } else {
            op.statusMessage = L"Import failed: " + result.message;
        }
    }

    void ParallelOperationsManager::ProcessVerify(ParallelOperation& op) {
        op.statusMessage = L"Verifying archive...";
        UpdateOperation(op);

        ArchiveVerifier verifier;
        auto result = verifier.Verify(op.sourcePath, VerificationLevel::Standard);

        op.success = result.success && !result.HasErrors();
        op.bytesProcessed = result.archiveSize;
        op.totalBytes = result.archiveSize;

        if (op.success) {
            op.statusMessage = std::format(L"Verified: {} files OK", result.verifiedOK);
        } else {
            op.statusMessage = L"Verification failed";
            op.errorMessage = result.errorMessage;
        }
    }

    std::wstring ParallelOperationsManager::GenerateOperationId() {
        auto now = std::chrono::system_clock::now();
        auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()).count();

        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_int_distribution<> dis(0, 0xFFFF);

        return std::format(L"op_{:X}_{:04X}", timestamp, dis(gen));
    }

    void ParallelOperationsManager::UpdateOperation(const ParallelOperation& op) {
        std::lock_guard<std::mutex> lock(m_opMutex);
        m_operations[op.operationId] = op;
    }

    void ParallelOperationsManager::NotifyCallback(
        OperationCallback& callback,
        const ParallelOperation& op) {

        std::lock_guard<std::mutex> lock(m_callbackMutex);
        if (callback) {
            try {
                callback(op);
            }
            catch (...) {
                // Ignore callback exceptions
            }
        }
    }

} // namespace MigrationTool

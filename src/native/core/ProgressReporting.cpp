// ============================================================================
// ProgressReporting.cpp
// Implementation of progress reporting for compression operations
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "../include/ProgressReporting.hpp"
#include <algorithm>
#include <mutex>

namespace MigrationTool {

    void ProgressTracker::Start(uint64_t totalBytes, bool isCompressing) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        m_bytesProcessed = 0;
        m_outputBytes = 0;
        m_totalBytes = totalBytes;
        m_cancelled = false;
        m_complete = false;
        m_isCompressing = isCompressing;
        m_speedMBps = 0.0;
        m_currentFile.clear();
        m_statusMessage = isCompressing ? L"Starting compression..." : L"Starting extraction...";
        
        m_startTime = std::chrono::steady_clock::now();
        m_lastUpdateTime = m_startTime;
    }

    void ProgressTracker::Update(uint64_t bytesProcessed, const std::wstring& currentFile) {
        m_bytesProcessed = bytesProcessed;
        
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (!currentFile.empty()) {
                m_currentFile = currentFile;
            }
            CalculateSpeed();
        }

        NotifyProgress();
    }

    void ProgressTracker::UpdateOutput(uint64_t outputBytes) {
        m_outputBytes = outputBytes;
    }

    void ProgressTracker::SetStatus(const std::wstring& status) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_statusMessage = status;
    }

    void ProgressTracker::Complete() {
        m_complete = true;
        
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_bytesProcessed = m_totalBytes.load();
            m_statusMessage = m_isCompressing ? L"Compression complete" : L"Extraction complete";
            CalculateSpeed();
        }

        NotifyProgress();
    }

    void ProgressTracker::Cancel() {
        m_cancelled = true;
    }

    bool ProgressTracker::IsCancelled() const {
        return m_cancelled.load();
    }

    bool ProgressTracker::IsComplete() const {
        return m_complete.load();
    }

    CompressionProgress ProgressTracker::GetProgress() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        CompressionProgress progress;
        progress.bytesProcessed = m_bytesProcessed.load();
        progress.totalBytes = m_totalBytes.load();
        progress.speedMBps = m_speedMBps;
        progress.currentFile = m_currentFile;
        progress.statusMessage = m_statusMessage;
        progress.isCompressing = m_isCompressing.load();

        // Calculate percent
        if (progress.totalBytes > 0) {
            progress.percentComplete = static_cast<int32_t>(
                (progress.bytesProcessed * 100) / progress.totalBytes);
            progress.percentComplete = std::clamp(progress.percentComplete, 0, 100);
        }

        // Calculate compression ratio
        uint64_t outputBytes = m_outputBytes.load();
        if (progress.bytesProcessed > 0 && outputBytes > 0) {
            if (progress.isCompressing) {
                progress.compressionRatio = static_cast<double>(outputBytes) / 
                                           static_cast<double>(progress.bytesProcessed);
            } else {
                progress.compressionRatio = static_cast<double>(progress.bytesProcessed) / 
                                           static_cast<double>(outputBytes);
            }
        }

        // Calculate remaining time
        if (m_speedMBps > 0.0 && progress.totalBytes > progress.bytesProcessed) {
            uint64_t remainingBytes = progress.totalBytes - progress.bytesProcessed;
            double remainingMB = static_cast<double>(remainingBytes) / (1024.0 * 1024.0);
            double remainingSeconds = remainingMB / m_speedMBps;
            progress.estimatedRemainingMs = static_cast<int64_t>(remainingSeconds * 1000.0);
        }

        return progress;
    }

    void ProgressTracker::SetCallback(CompressionProgressCallback callback) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_callback = std::move(callback);
    }

    bool ProgressTracker::NotifyProgress() {
        if (m_cancelled.load()) {
            return false;
        }

        CompressionProgressCallback callback;
        CompressionProgress progress;
        
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            callback = m_callback;
            if (!callback) {
                return true;
            }
        }

        progress = GetProgress();

        bool continueOperation = callback(progress);
        if (!continueOperation) {
            m_cancelled = true;
        }

        return continueOperation;
    }

    void ProgressTracker::CalculateSpeed() {
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            now - m_startTime).count();

        if (elapsed > 100) {  // At least 100ms elapsed
            uint64_t bytes = m_bytesProcessed.load();
            double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
            double seconds = static_cast<double>(elapsed) / 1000.0;
            m_speedMBps = mb / seconds;
        }

        m_lastUpdateTime = now;
    }

} // namespace MigrationTool

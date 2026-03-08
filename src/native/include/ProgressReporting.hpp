// ============================================================================
// ProgressReporting.hpp
// Real-time progress reporting for compression/decompression operations
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include <string>
#include <functional>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>

namespace MigrationTool {

    /// <summary>
    /// Progress information for compression/decompression operations
    /// </summary>
    struct CompressionProgress {
        uint64_t bytesProcessed = 0;
        uint64_t totalBytes = 0;
        double speedMBps = 0.0;
        double compressionRatio = 0.0;
        int32_t percentComplete = 0;
        int64_t estimatedRemainingMs = 0;
        std::wstring currentFile;
        std::wstring statusMessage;
        bool isCompressing = true;  // false = decompressing
    };

    /// <summary>
    /// Progress callback type for compression operations
    /// Returns false to cancel the operation
    /// </summary>
    using CompressionProgressCallback = std::function<bool(const CompressionProgress&)>;

    /// <summary>
    /// Thread-safe progress tracker for long-running operations
    /// </summary>
    class ProgressTracker {
    public:
        ProgressTracker() = default;
        ~ProgressTracker() = default;

        // Non-copyable
        ProgressTracker(const ProgressTracker&) = delete;
        ProgressTracker& operator=(const ProgressTracker&) = delete;

        /// <summary>
        /// Initialize tracker for a new operation
        /// </summary>
        void Start(uint64_t totalBytes, bool isCompressing = true);

        /// <summary>
        /// Update progress with bytes processed
        /// </summary>
        void Update(uint64_t bytesProcessed, const std::wstring& currentFile = L"");

        /// <summary>
        /// Update progress with output bytes (for ratio calculation)
        /// </summary>
        void UpdateOutput(uint64_t outputBytes);

        /// <summary>
        /// Set status message
        /// </summary>
        void SetStatus(const std::wstring& status);

        /// <summary>
        /// Mark operation as complete
        /// </summary>
        void Complete();

        /// <summary>
        /// Request cancellation
        /// </summary>
        void Cancel();

        /// <summary>
        /// Check if cancellation was requested
        /// </summary>
        bool IsCancelled() const;

        /// <summary>
        /// Check if operation is complete
        /// </summary>
        bool IsComplete() const;

        /// <summary>
        /// Get current progress snapshot
        /// </summary>
        CompressionProgress GetProgress() const;

        /// <summary>
        /// Set callback for progress updates
        /// </summary>
        void SetCallback(CompressionProgressCallback callback);

        /// <summary>
        /// Notify callback with current progress
        /// Returns false if cancelled
        /// </summary>
        bool NotifyProgress();

    private:
        void CalculateSpeed();

        std::atomic<uint64_t> m_bytesProcessed{0};
        std::atomic<uint64_t> m_outputBytes{0};
        std::atomic<uint64_t> m_totalBytes{0};
        std::atomic<bool> m_cancelled{false};
        std::atomic<bool> m_complete{false};
        std::atomic<bool> m_isCompressing{true};

        std::chrono::steady_clock::time_point m_startTime;
        std::chrono::steady_clock::time_point m_lastUpdateTime;
        
        std::wstring m_currentFile;
        std::wstring m_statusMessage;
        double m_speedMBps = 0.0;

        CompressionProgressCallback m_callback;
        mutable std::mutex m_mutex;
    };

    /// <summary>
    /// RAII helper for scoped progress tracking
    /// </summary>
    class ScopedProgress {
    public:
        ScopedProgress(ProgressTracker& tracker, uint64_t totalBytes, bool isCompressing = true)
            : m_tracker(tracker) {
            m_tracker.Start(totalBytes, isCompressing);
        }

        ~ScopedProgress() {
            if (!m_tracker.IsComplete()) {
                m_tracker.Complete();
            }
        }

        void Update(uint64_t bytes, const std::wstring& file = L"") {
            m_tracker.Update(bytes, file);
        }

        bool IsCancelled() const {
            return m_tracker.IsCancelled();
        }

    private:
        ProgressTracker& m_tracker;
    };

} // namespace MigrationTool

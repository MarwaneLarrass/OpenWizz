// ============================================================================
// ProgressCallback.hpp
// Progress reporting callback mechanism for long operations
//
// Purpose:
// - Allow UI to receive progress updates during operations
// - Support cancellation from UI thread
// - Thread-safe callback handling
//
// Copyright (c) 2025 - OpenWizz
// ============================================================================

#pragma once

#include <string>
#include <functional>
#include <atomic>
#include <memory>

namespace MigrationTool {

    /// <summary>
    /// Progress update information
    /// </summary>
    struct ProgressInfo {
        int percentComplete;          // 0-100
        std::wstring currentOperation; // Human-readable description
        uint64_t bytesProcessed;       // Total bytes processed
        uint64_t totalBytes;           // Total bytes to process (0 if unknown)
        uint64_t filesProcessed;       // Number of files processed
        uint64_t totalFiles;           // Total files to process (0 if unknown)
    };

    /// <summary>
    /// Progress callback function type
    /// Return false to request cancellation
    /// </summary>
    using ProgressCallback = std::function<bool(const ProgressInfo&)>;

    /// <summary>
    /// Thread-safe progress reporter
    /// </summary>
    class ProgressReporter {
    public:
        ProgressReporter() 
            : m_cancelled(false)
            , m_callback(nullptr) 
        {}

        /// <summary>
        /// Sets the progress callback function
        /// </summary>
        void SetCallback(ProgressCallback callback) {
            m_callback = callback;
        }

        /// <summary>
        /// Reports progress to the callback
        /// </summary>
        /// <returns>true if operation should continue, false if cancelled</returns>
        bool ReportProgress(const ProgressInfo& info) {
            if (m_cancelled.load(std::memory_order_acquire)) {
                return false;
            }

            if (m_callback) {
                bool shouldContinue = m_callback(info);
                if (!shouldContinue) {
                    m_cancelled.store(true, std::memory_order_release);
                    return false;
                }
            }

            return true;
        }

        /// <summary>
        /// Reports progress with simplified parameters
        /// </summary>
        bool ReportProgress(int percent, const std::wstring& operation) {
            ProgressInfo info{};
            info.percentComplete = percent;
            info.currentOperation = operation;
            return ReportProgress(info);
        }

        /// <summary>
        /// Checks if operation has been cancelled
        /// </summary>
        bool IsCancelled() const {
            return m_cancelled.load(std::memory_order_acquire);
        }

        /// <summary>
        /// Requests cancellation
        /// </summary>
        void Cancel() {
            m_cancelled.store(true, std::memory_order_release);
        }

        /// <summary>
        /// Resets the cancellation state
        /// </summary>
        void Reset() {
            m_cancelled.store(false, std::memory_order_release);
        }

    private:
        std::atomic<bool> m_cancelled;
        ProgressCallback m_callback;
    };

    /// <summary>
    /// RAII helper to ensure progress reaches 100% on completion
    /// </summary>
    class ScopedProgress {
    public:
        ScopedProgress(ProgressReporter* reporter, const std::wstring& operation)
            : m_reporter(reporter)
            , m_operation(operation)
        {
            if (m_reporter) {
                m_reporter->ReportProgress(0, operation);
            }
        }

        ~ScopedProgress() {
            if (m_reporter && !m_reporter->IsCancelled()) {
                m_reporter->ReportProgress(100, m_operation + L" - Complete");
            }
        }

        bool Report(int percent, const std::wstring& status = L"") {
            if (!m_reporter) return true;
            
            std::wstring msg = m_operation;
            if (!status.empty()) {
                msg += L" - " + status;
            }
            
            return m_reporter->ReportProgress(percent, msg);
        }

    private:
        ProgressReporter* m_reporter;
        std::wstring m_operation;
    };

} // namespace MigrationTool

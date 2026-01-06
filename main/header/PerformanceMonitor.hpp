// ============================================================================
// PerformanceMonitor.hpp
// Performance monitoring and metrics collection
//
// Purpose:
// - Track operation timings
// - Monitor memory usage
// - Collect performance statistics
// - Identify bottlenecks
//
// Copyright (c) 2025 - OpenWizz
// ============================================================================

#pragma once

#include <string>
#include <chrono>
#include <atomic>
#include <unordered_map>
#include <vector>
#include <mutex>

namespace MigrationTool {
namespace Performance {

    using Clock = std::chrono::steady_clock;
    using TimePoint = std::chrono::steady_clock::time_point;
    using Duration = std::chrono::milliseconds;

    // =========================================================================
    // Performance Metrics
    // =========================================================================

    struct OperationMetrics {
        std::wstring operationName;
        uint64_t callCount;
        uint64_t totalDurationMs;
        uint64_t minDurationMs;
        uint64_t maxDurationMs;
        uint64_t avgDurationMs;
        uint64_t lastDurationMs;
        TimePoint lastExecutionTime;
    };

    struct MemoryMetrics {
        uint64_t currentUsageBytes;
        uint64_t peakUsageBytes;
        uint64_t totalAllocations;
        uint64_t totalDeallocations;
    };

    struct SystemMetrics {
        uint64_t cpuUsagePercent;
        uint64_t availableMemoryMB;
        uint64_t diskSpaceMB;
        uint64_t networkBytesPerSec;
    };

    // =========================================================================
    // Performance Timer (RAII)
    // =========================================================================

    /// <summary>
    /// RAII timer that automatically records operation duration
    /// Usage: { PerformanceTimer timer("OperationName"); ... }
    /// </summary>
    class PerformanceTimer {
    public:
        explicit PerformanceTimer(const std::wstring& operationName);
        ~PerformanceTimer();

        // Get elapsed time without stopping
        Duration Elapsed() const;

        // Manual stop (called automatically by destructor)
        void Stop();

    private:
        std::wstring m_operationName;
        TimePoint m_startTime;
        bool m_stopped;
    };

    // =========================================================================
    // Performance Monitor (Singleton)
    // =========================================================================

    class PerformanceMonitor {
    public:
        static PerformanceMonitor& Instance();

        // Non-copyable, non-movable
        PerformanceMonitor(const PerformanceMonitor&) = delete;
        PerformanceMonitor& operator=(const PerformanceMonitor&) = delete;

        /// <summary>
        /// Records an operation timing
        /// </summary>
        void RecordOperation(const std::wstring& name, Duration duration);

        /// <summary>
        /// Gets metrics for a specific operation
        /// </summary>
        OperationMetrics GetOperationMetrics(const std::wstring& name) const;

        /// <summary>
        /// Gets all operation metrics
        /// </summary>
        std::vector<OperationMetrics> GetAllMetrics() const;

        /// <summary>
        /// Resets all metrics
        /// </summary>
        void Reset();

        /// <summary>
        /// Gets current memory usage metrics
        /// </summary>
        MemoryMetrics GetMemoryMetrics() const;

        /// <summary>
        /// Gets system-wide metrics
        /// </summary>
        SystemMetrics GetSystemMetrics() const;

        /// <summary>
        /// Exports metrics to a JSON string
        /// </summary>
        std::wstring ExportMetricsJson() const;

        /// <summary>
        /// Exports metrics to a file
        /// </summary>
        bool ExportMetricsToFile(const std::wstring& filePath) const;

        /// <summary>
        /// Enables or disables metric collection
        /// </summary>
        void SetEnabled(bool enabled);

        /// <summary>
        /// Checks if monitoring is enabled
        /// </summary>
        bool IsEnabled() const;

    private:
        PerformanceMonitor();
        ~PerformanceMonitor() = default;

        struct OperationData {
            std::atomic<uint64_t> callCount{ 0 };
            std::atomic<uint64_t> totalDurationMs{ 0 };
            std::atomic<uint64_t> minDurationMs{ UINT64_MAX };
            std::atomic<uint64_t> maxDurationMs{ 0 };
            std::atomic<uint64_t> lastDurationMs{ 0 };
            TimePoint lastExecutionTime;
        };

        mutable std::mutex m_mutex;
        std::unordered_map<std::wstring, OperationData> m_operations;
        std::atomic<bool> m_enabled{ true };

        // Memory tracking
        mutable std::atomic<uint64_t> m_peakMemoryUsage{ 0 };
        std::atomic<uint64_t> m_totalAllocations{ 0 };
        std::atomic<uint64_t> m_totalDeallocations{ 0 };

        void UpdateMemoryMetrics();
    };

    // =========================================================================
    // Convenience Macros
    // =========================================================================

#ifdef ENABLE_PERFORMANCE_MONITORING
    #define PERF_TIMER(name) MigrationTool::Performance::PerformanceTimer __perfTimer##__LINE__(name)
    #define PERF_SCOPE(name) PERF_TIMER(L#name)
#else
    #define PERF_TIMER(name) ((void)0)
    #define PERF_SCOPE(name) ((void)0)
#endif

    // =========================================================================
    // Utility Functions
    // =========================================================================

    /// <summary>
    /// Formats duration as human-readable string
    /// </summary>
    std::wstring FormatDuration(Duration duration);

    /// <summary>
    /// Formats bytes as human-readable string (KB, MB, GB)
    /// </summary>
    std::wstring FormatBytes(uint64_t bytes);

    /// <summary>
    /// Gets current process memory usage in bytes
    /// </summary>
    uint64_t GetProcessMemoryUsage();

    /// <summary>
    /// Gets available system memory in bytes
    /// </summary>
    uint64_t GetAvailableSystemMemory();

} // namespace Performance
} // namespace MigrationTool

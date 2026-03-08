// ============================================================================
// PerformanceMonitor.cpp
// Implementation of performance monitoring system
//
// Copyright (c) 2025 - OpenWizz
// ============================================================================

#include "../include/PerformanceMonitor.hpp"
#include "../include/Logging.hpp"
#include <Windows.h>
#include <Psapi.h>
#include <sstream>
#include <iomanip>
#include <fstream>
#include <algorithm>

#pragma comment(lib, "psapi.lib")

namespace MigrationTool {
namespace Performance {

    // =========================================================================
    // PerformanceTimer Implementation
    // =========================================================================

    PerformanceTimer::PerformanceTimer(const std::wstring& operationName)
        : m_operationName(operationName)
        , m_startTime(Clock::now())
        , m_stopped(false)
    {
    }

    PerformanceTimer::~PerformanceTimer() {
        if (!m_stopped) {
            Stop();
        }
    }

    Duration PerformanceTimer::Elapsed() const {
        return std::chrono::duration_cast<Duration>(Clock::now() - m_startTime);
    }

    void PerformanceTimer::Stop() {
        if (m_stopped) return;
        
        auto duration = Elapsed();
        PerformanceMonitor::Instance().RecordOperation(m_operationName, duration);
        m_stopped = true;
    }

    // =========================================================================
    // PerformanceMonitor Implementation
    // =========================================================================

    PerformanceMonitor::PerformanceMonitor() {
        OwLog::Debug(L"PerformanceMonitor initialized", L"Performance");
    }

    PerformanceMonitor& PerformanceMonitor::Instance() {
        static PerformanceMonitor instance;
        return instance;
    }

    void PerformanceMonitor::RecordOperation(const std::wstring& name, Duration duration) {
        if (!m_enabled.load(std::memory_order_relaxed)) {
            return;
        }

        uint64_t durationMs = duration.count();

        std::lock_guard<std::mutex> lock(m_mutex);
        
        auto& data = m_operations[name];
        data.callCount.fetch_add(1, std::memory_order_relaxed);
        data.totalDurationMs.fetch_add(durationMs, std::memory_order_relaxed);
        data.lastDurationMs.store(durationMs, std::memory_order_relaxed);
        data.lastExecutionTime = Clock::now();

        // Update min/max atomically
        uint64_t currentMin = data.minDurationMs.load(std::memory_order_relaxed);
        while (durationMs < currentMin) {
            if (data.minDurationMs.compare_exchange_weak(currentMin, durationMs, 
                std::memory_order_relaxed)) {
                break;
            }
        }

        uint64_t currentMax = data.maxDurationMs.load(std::memory_order_relaxed);
        while (durationMs > currentMax) {
            if (data.maxDurationMs.compare_exchange_weak(currentMax, durationMs,
                std::memory_order_relaxed)) {
                break;
            }
        }

        // Log slow operations
        if (durationMs > 5000) { // > 5 seconds
            OwLog::Warn(L"Slow operation detected: " + name + 
                L" took " + std::to_wstring(durationMs) + L"ms", 
                L"Performance");
        }
    }

    OperationMetrics PerformanceMonitor::GetOperationMetrics(const std::wstring& name) const {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        auto it = m_operations.find(name);
        if (it == m_operations.end()) {
            return OperationMetrics{};
        }

        const auto& data = it->second;
        OperationMetrics metrics{};
        metrics.operationName = name;
        metrics.callCount = data.callCount.load(std::memory_order_relaxed);
        metrics.totalDurationMs = data.totalDurationMs.load(std::memory_order_relaxed);
        metrics.minDurationMs = data.minDurationMs.load(std::memory_order_relaxed);
        metrics.maxDurationMs = data.maxDurationMs.load(std::memory_order_relaxed);
        metrics.lastDurationMs = data.lastDurationMs.load(std::memory_order_relaxed);
        metrics.lastExecutionTime = data.lastExecutionTime;

        if (metrics.callCount > 0) {
            metrics.avgDurationMs = metrics.totalDurationMs / metrics.callCount;
        }

        return metrics;
    }

    std::vector<OperationMetrics> PerformanceMonitor::GetAllMetrics() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        std::vector<OperationMetrics> result;
        result.reserve(m_operations.size());

        for (const auto& pair : m_operations) {
            OperationMetrics metrics{};
            metrics.operationName = pair.first;
            metrics.callCount = pair.second.callCount.load(std::memory_order_relaxed);
            metrics.totalDurationMs = pair.second.totalDurationMs.load(std::memory_order_relaxed);
            metrics.minDurationMs = pair.second.minDurationMs.load(std::memory_order_relaxed);
            metrics.maxDurationMs = pair.second.maxDurationMs.load(std::memory_order_relaxed);
            metrics.lastDurationMs = pair.second.lastDurationMs.load(std::memory_order_relaxed);
            metrics.lastExecutionTime = pair.second.lastExecutionTime;

            if (metrics.callCount > 0) {
                metrics.avgDurationMs = metrics.totalDurationMs / metrics.callCount;
            }

            result.push_back(metrics);
        }

        // Sort by total duration (descending)
        std::sort(result.begin(), result.end(), 
            [](const OperationMetrics& a, const OperationMetrics& b) {
                return a.totalDurationMs > b.totalDurationMs;
            });

        return result;
    }

    void PerformanceMonitor::Reset() {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_operations.clear();
        OwLog::Info(L"Performance metrics reset", L"Performance");
    }

    MemoryMetrics PerformanceMonitor::GetMemoryMetrics() const {
        MemoryMetrics metrics{};
        
        metrics.currentUsageBytes = GetProcessMemoryUsage();
        metrics.peakUsageBytes = m_peakMemoryUsage.load(std::memory_order_relaxed);
        metrics.totalAllocations = m_totalAllocations.load(std::memory_order_relaxed);
        metrics.totalDeallocations = m_totalDeallocations.load(std::memory_order_relaxed);

        // Update peak if current is higher
        uint64_t currentPeak = metrics.peakUsageBytes;
        while (metrics.currentUsageBytes > currentPeak) {
            if (m_peakMemoryUsage.compare_exchange_weak(currentPeak, metrics.currentUsageBytes,
                std::memory_order_relaxed)) {
                break;
            }
        }

        return metrics;
    }

    SystemMetrics PerformanceMonitor::GetSystemMetrics() const {
        SystemMetrics metrics{};

        // Get available memory
        MEMORYSTATUSEX memStatus{};
        memStatus.dwLength = sizeof(memStatus);
        if (GlobalMemoryStatusEx(&memStatus)) {
            metrics.availableMemoryMB = memStatus.ullAvailPhys / (1024 * 1024);
        }

        // Note: CPU usage and network metrics require more complex implementation
        metrics.cpuUsagePercent = 0;
        metrics.networkBytesPerSec = 0;
        
        // Get disk space (for C: drive)
        ULARGE_INTEGER freeBytesAvailable{};
        if (GetDiskFreeSpaceExW(L"C:\\", &freeBytesAvailable, nullptr, nullptr)) {
            metrics.diskSpaceMB = freeBytesAvailable.QuadPart / (1024 * 1024);
        }

        return metrics;
    }

    std::wstring PerformanceMonitor::ExportMetricsJson() const {
        std::wstringstream ss;
        ss << L"{\n";
        ss << L"  \"timestamp\": " << std::chrono::system_clock::now().time_since_epoch().count() << L",\n";
        ss << L"  \"operations\": [\n";

        auto allMetrics = GetAllMetrics();
        for (size_t i = 0; i < allMetrics.size(); ++i) {
            const auto& m = allMetrics[i];
            ss << L"    {\n";
            ss << L"      \"name\": \"" << m.operationName << L"\",\n";
            ss << L"      \"callCount\": " << m.callCount << L",\n";
            ss << L"      \"totalMs\": " << m.totalDurationMs << L",\n";
            ss << L"      \"avgMs\": " << m.avgDurationMs << L",\n";
            ss << L"      \"minMs\": " << m.minDurationMs << L",\n";
            ss << L"      \"maxMs\": " << m.maxDurationMs << L",\n";
            ss << L"      \"lastMs\": " << m.lastDurationMs << L"\n";
            ss << L"    }";
            if (i < allMetrics.size() - 1) ss << L",";
            ss << L"\n";
        }

        ss << L"  ],\n";

        auto memMetrics = GetMemoryMetrics();
        ss << L"  \"memory\": {\n";
        ss << L"    \"currentMB\": " << (memMetrics.currentUsageBytes / (1024 * 1024)) << L",\n";
        ss << L"    \"peakMB\": " << (memMetrics.peakUsageBytes / (1024 * 1024)) << L",\n";
        ss << L"    \"allocations\": " << memMetrics.totalAllocations << L",\n";
        ss << L"    \"deallocations\": " << memMetrics.totalDeallocations << L"\n";
        ss << L"  }\n";
        ss << L"}\n";

        return ss.str();
    }

    bool PerformanceMonitor::ExportMetricsToFile(const std::wstring& filePath) const {
        try {
            std::wofstream file(filePath);
            if (!file.is_open()) {
                return false;
            }

            file << ExportMetricsJson();
            file.close();

            OwLog::Success(L"Metrics exported to: " + filePath, L"Performance");
            return true;
        }
        catch (...) {
            OwLog::Error(L"Failed to export metrics to: " + filePath, L"Performance");
            return false;
        }
    }

    void PerformanceMonitor::SetEnabled(bool enabled) {
        m_enabled.store(enabled, std::memory_order_relaxed);
        OwLog::Info(enabled ? L"Performance monitoring enabled" : L"Performance monitoring disabled", 
            L"Performance");
    }

    bool PerformanceMonitor::IsEnabled() const {
        return m_enabled.load(std::memory_order_relaxed);
    }

    // =========================================================================
    // Utility Functions Implementation
    // =========================================================================

    std::wstring FormatDuration(Duration duration) {
        uint64_t ms = duration.count();
        
        if (ms < 1000) {
            return std::to_wstring(ms) + L"ms";
        }
        else if (ms < 60000) {
            double seconds = ms / 1000.0;
            std::wstringstream ss;
            ss << std::fixed << std::setprecision(2) << seconds << L"s";
            return ss.str();
        }
        else {
            uint64_t minutes = ms / 60000;
            uint64_t seconds = (ms % 60000) / 1000;
            return std::to_wstring(minutes) + L"m " + std::to_wstring(seconds) + L"s";
        }
    }

    std::wstring FormatBytes(uint64_t bytes) {
        const uint64_t KB = 1024;
        const uint64_t MB = KB * 1024;
        const uint64_t GB = MB * 1024;

        std::wstringstream ss;
        ss << std::fixed << std::setprecision(2);

        if (bytes < KB) {
            ss << bytes << L" B";
        }
        else if (bytes < MB) {
            ss << (bytes / static_cast<double>(KB)) << L" KB";
        }
        else if (bytes < GB) {
            ss << (bytes / static_cast<double>(MB)) << L" MB";
        }
        else {
            ss << (bytes / static_cast<double>(GB)) << L" GB";
        }

        return ss.str();
    }

    uint64_t GetProcessMemoryUsage() {
        PROCESS_MEMORY_COUNTERS_EX pmc{};
        pmc.cb = sizeof(pmc);

        HANDLE hProcess = GetCurrentProcess();
        if (GetProcessMemoryInfo(hProcess, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
            return pmc.WorkingSetSize;
        }

        return 0;
    }

    uint64_t GetAvailableSystemMemory() {
        MEMORYSTATUSEX memStatus{};
        memStatus.dwLength = sizeof(memStatus);
        
        if (GlobalMemoryStatusEx(&memStatus)) {
            return memStatus.ullAvailPhys;
        }

        return 0;
    }

} // namespace Performance
} // namespace MigrationTool

// ============================================================================
// Logging.hpp - OpenWizz component
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================
#pragma once

#include <string>
#include <vector>
#include <chrono>
#include <cstdint>
#include <initializer_list>
#include <utility>

namespace MigrationTool {

    enum class LogLevel {
        Debug = 0,
        Info = 1,
        Warn = 2,
        Error = 3,
        Fatal = 4,
        Success = 5
    };

    // =========================================================================
    // Structured Key-Value Context
    // =========================================================================

    using LogField = std::pair<std::wstring, std::wstring>;

    struct LogEvent {
        LogLevel level;
        std::wstring message;
        std::wstring module;
        std::wstring operation;
        int64_t timestamp; // Unix timestamp ms
        std::vector<LogField> fields;  // structured key-value context
    };

    struct LogMetricsSnapshot {
        uint64_t totalLogs;
        uint64_t droppedLogs;
        uint64_t errorLogs;
    };

    namespace OwLog {
        // =====================================================================
        // Configuration and Lifecycle
        // =====================================================================
        
        /// <summary>
        /// Initializes the logging system
        /// </summary>
        /// <param name="logFilePath">Path to log file</param>
        /// <param name="enableConsole">Enable console output with colors</param>
        /// <param name="enableJson">Use JSON format for file logging</param>
        /// <param name="asyncMode">Enable asynchronous logging (better performance)</param>
        void Initialize(
            const std::wstring& logFilePath, 
            bool enableConsole = true, 
            bool enableJson = false,
            bool asyncMode = true);

        /// <summary>
        /// Shuts down the logging system and flushes all pending logs
        /// </summary>
        void Shutdown();

        /// <summary>
        /// Sets the minimum log level to write (for filtering)
        /// </summary>
        /// <param name="level">Minimum level (Debug, Info, Warn, Error, Fatal)</param>
        void SetMinLogLevel(LogLevel level);

        // =====================================================================
        // Logging Functions
        // =====================================================================

        /// <summary>
        /// Generic write function
        /// </summary>
        /// <param name="level">Log level</param>
        /// <param name="message">Log message</param>
        /// <param name="module">Module/component name (optional)</param>
        /// <param name="operation">Operation name (optional)</param>
        void Write(
            LogLevel level,
            const std::wstring& message,
            const std::wstring& module = L"",
            const std::wstring& operation = L"");

        /// <summary>
        /// Write with structured key-value context fields
        /// </summary>
        void Write(
            LogLevel level,
            const std::wstring& message,
            const std::wstring& module,
            const std::wstring& operation,
            std::initializer_list<LogField> fields);

        // =====================================================================
        // Convenience Shortcuts
        // =====================================================================

        void Info(const std::wstring& msg, const std::wstring& module = L"");
        void Warn(const std::wstring& msg, const std::wstring& module = L"");
        void Error(const std::wstring& msg, const std::wstring& module = L"");
        void Success(const std::wstring& msg, const std::wstring& module = L"");
        void Debug(const std::wstring& msg, const std::wstring& module = L"");

        // =====================================================================
        // Query Functions
        // =====================================================================

        /// <summary>
        /// Gets recent log events (thread-safe)
        /// </summary>
        /// <param name="maxCount">Maximum number of events to retrieve</param>
        /// <returns>Vector of log events (most recent first)</returns>
        std::vector<LogEvent> GetRecentEvents(size_t maxCount = 100);

        /// <summary>
        /// Gets logging performance metrics
        /// </summary>
        /// <returns>Snapshot of current metrics</returns>
        LogMetricsSnapshot GetMetrics();

    } // namespace OwLog

    // =========================================================================
    // RAII Log Scope Helper
    // =========================================================================

    /// <summary>
    /// RAII helper for automatic scope logging
    /// Logs entry and exit of a scope with timing
    /// </summary>
    class ScopedLog {
    public:
        ScopedLog(const std::wstring& scopeName, const std::wstring& module = L"")
            : m_scopeName(scopeName)
            , m_module(module)
            , m_start(std::chrono::steady_clock::now())
        {
            OwLog::Debug(L"Entering: " + scopeName, module);
        }

        ~ScopedLog() {
            auto end = std::chrono::steady_clock::now();
            auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - m_start).count();
            OwLog::Debug(
                m_scopeName + L" completed in " + std::to_wstring(duration) + L"ms",
                m_module
            );
        }

    private:
        std::wstring m_scopeName;
        std::wstring m_module;
        std::chrono::steady_clock::time_point m_start;
    };

} // namespace MigrationTool

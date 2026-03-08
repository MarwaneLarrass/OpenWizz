// ============================================================================
// Logging.cpp - OpenWizz component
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
#include "../include/Logging.hpp"
#include "../include/Common.hpp"
#include <windows.h>
#include <iostream>
#include <fstream>
#include <mutex>
#include <deque>
#include <iomanip>
#include <sstream>
#include <thread>
#include <condition_variable>
#include <atomic>

namespace fs = std::filesystem;

namespace MigrationTool {
    namespace OwLog {

        // =========================================================================
        // Internal State
        // =========================================================================

        static std::mutex g_logMutex;
        static std::ofstream g_logFile;  // Use narrow stream for UTF-8
        static std::atomic<bool> g_consoleEnabled{ true };
        static std::atomic<bool> g_jsonEnabled{ false };
        static std::atomic<bool> g_initialized{ false };
        static std::atomic<LogLevel> g_minLogLevel{ LogLevel::Debug };

        // Circular buffer for recent events
        static std::deque<LogEvent> g_recentEvents;
        static const size_t MAX_EVENT_HISTORY = 500;

        // Async logging
        static std::thread g_logThread;
        static std::deque<LogEvent> g_logQueue;
        static std::mutex g_queueMutex;
        static std::condition_variable g_queueCV;
        static std::atomic<bool> g_asyncMode{ false };
        static std::atomic<bool> g_shutdownRequested{ false };

        // Metrics
        struct LogMetrics {
            std::atomic<uint64_t> totalLogs{ 0 };
            std::atomic<uint64_t> droppedLogs{ 0 };
            std::atomic<uint64_t> errorLogs{ 0 };
        };
        static LogMetrics g_metrics;

        // =========================================================================
        // UTF-8 Conversion Helpers (Using Windows API)
        // =========================================================================

        static std::string WideToUtf8(const std::wstring& wstr) {
            if (wstr.empty()) return std::string();
            
            int size = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), 
                static_cast<int>(wstr.length()), nullptr, 0, nullptr, nullptr);
            if (size <= 0) return std::string();
            
            std::string result(size, 0);
            WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), 
                static_cast<int>(wstr.length()), &result[0], size, nullptr, nullptr);
            return result;
        }

        // =========================================================================
        // Internal Helpers
        // =========================================================================

        static std::wstring GetTimeStr() {
            auto now = std::chrono::system_clock::now();
            auto time_t = std::chrono::system_clock::to_time_t(now);
            auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                now.time_since_epoch()) % 1000;

            std::wstringstream ss;
            tm timeInfo;
            localtime_s(&timeInfo, &time_t);
            ss << std::put_time(&timeInfo, L"%Y-%m-%d %H:%M:%S")
               << L"." << std::setfill(L'0') << std::setw(3) << ms.count();
            return ss.str();
        }

        static int64_t GetTimestampMs() {
            return std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
        }

        static void SetConsoleColor(LogLevel level) {
            if (!g_consoleEnabled.load(std::memory_order_relaxed)) return;

            HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
            WORD color = 7;

            switch (level) {
            case LogLevel::Debug:   color = 8;  break;  // Gray
            case LogLevel::Info:    color = 7;  break;  // White
            case LogLevel::Warn:    color = 14; break;  // Yellow
            case LogLevel::Error:   color = 12; break;  // Red
            case LogLevel::Fatal:   color = 79; break;  // White on Red
            case LogLevel::Success: color = 10; break;  // Green
            }
            SetConsoleTextAttribute(hConsole, color);
        }

        static void ResetConsoleColor() {
            if (!g_consoleEnabled.load(std::memory_order_relaxed)) return;
            SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE), 7);
        }

        static std::wstring LevelToString(LogLevel level) {
            switch (level) {
            case LogLevel::Debug:   return L"DEBUG";
            case LogLevel::Info:    return L"INFO ";
            case LogLevel::Warn:    return L"WARN ";
            case LogLevel::Error:   return L"ERROR";
            case LogLevel::Fatal:   return L"FATAL";
            case LogLevel::Success: return L"OK   ";
            default: return L"?????";
            }
        }

        static std::wstring EscapeJson(const std::wstring& s) {
            std::wstring result;
            result.reserve(s.length() + 16);
            
            for (wchar_t c : s) {
                switch (c) {
                case L'"':  result += L"\\\""; break;
                case L'\\': result += L"\\\\"; break;
                case L'\b': result += L"\\b";  break;
                case L'\f': result += L"\\f";  break;
                case L'\n': result += L"\\n";  break;
                case L'\r': result += L"\\r";  break;
                case L'\t': result += L"\\t";  break;
                default:    result += c;       break;
                }
            }
            return result;
        }

        static void WriteEventInternal(const LogEvent& evt, const std::wstring& timeStr) {
            std::wstring levelStr = LevelToString(evt.level);

            // Store in memory buffer
            g_recentEvents.push_back(evt);
            if (g_recentEvents.size() > MAX_EVENT_HISTORY) {
                g_recentEvents.pop_front();
            }

            // Console output
            if (g_consoleEnabled.load(std::memory_order_relaxed)) {
                SetConsoleColor(evt.level);
                std::wcout << L"[" << timeStr << L"] [" << levelStr << L"] ";
                if (!evt.module.empty()) std::wcout << L"[" << evt.module << L"] ";
                std::wcout << evt.message;
                for (const auto& [k, v] : evt.fields) {
                    std::wcout << L" " << k << L"=" << v;
                }
                std::wcout << std::endl;
                ResetConsoleColor();
            }

            // File output (UTF-8)
            if (g_logFile.is_open()) {
                std::wstringstream line;

                if (g_jsonEnabled.load(std::memory_order_relaxed)) {
                    line << L"{\"ts\":" << evt.timestamp
                         << L",\"lvl\":\"" << levelStr << L"\""
                         << L",\"mod\":\"" << EscapeJson(evt.module) << L"\""
                         << L",\"op\":\"" << EscapeJson(evt.operation) << L"\""
                         << L",\"msg\":\"" << EscapeJson(evt.message) << L"\"";
                    for (const auto& [k, v] : evt.fields) {
                        line << L",\"" << EscapeJson(k) << L"\":\"" << EscapeJson(v) << L"\"";
                    }
                    line << L"}\n";
                } else {
                    line << L"[" << timeStr << L"] [" << levelStr << L"] ";
                    if (!evt.module.empty()) line << L"[" << evt.module << L"] ";
                    line << evt.message;
                    for (const auto& [k, v] : evt.fields) {
                        line << L" " << k << L"=" << v;
                    }
                    line << L"\n";
                }

                g_logFile << WideToUtf8(line.str());
                // Flush is deferred to batch boundary for performance
            }
        }

        static void AsyncLogThread() {
            while (true) {
                std::vector<LogEvent> batch;
                
                {
                    std::unique_lock<std::mutex> lock(g_queueMutex);
                    g_queueCV.wait(lock, [] {
                        return !g_logQueue.empty() || g_shutdownRequested.load();
                    });

                    if (g_shutdownRequested.load() && g_logQueue.empty()) {
                        break;
                    }

                    const size_t batchSize = 50;
                    size_t count = (std::min)(g_logQueue.size(), batchSize);
                    batch.reserve(count);
                    
                    for (size_t i = 0; i < count; ++i) {
                        batch.push_back(std::move(g_logQueue.front()));
                        g_logQueue.pop_front();
                    }
                }

                std::lock_guard<std::mutex> logLock(g_logMutex);
                for (const auto& evt : batch) {
                    WriteEventInternal(evt, GetTimeStr());
                }
                // Flush once per batch instead of per-event
                if (g_logFile.is_open()) {
                    g_logFile.flush();
                }
            }
        }

        // =========================================================================
        // Public API
        // =========================================================================

        void Initialize(const std::wstring& logFilePath, bool enableConsole, 
                       bool enableJson, bool asyncMode) {
            std::lock_guard<std::mutex> lock(g_logMutex);

            if (g_initialized.load()) return;

            g_consoleEnabled.store(enableConsole, std::memory_order_relaxed);
            g_jsonEnabled.store(enableJson, std::memory_order_relaxed);
            g_asyncMode.store(asyncMode, std::memory_order_relaxed);

            // Create log directory
            fs::path p(logFilePath);
            if (p.has_parent_path()) {
                try { fs::create_directories(p.parent_path()); }
                catch (...) {}
            }

            // Open file as UTF-8 binary
            g_logFile.open(logFilePath, std::ios::out | std::ios::app | std::ios::binary);
            
            if (g_logFile.is_open()) {
                std::string header = WideToUtf8(L"\n=== OpenWizz Session Started: " + 
                    GetTimeStr() + L" ===\n");
                g_logFile << header;
            }

            if (asyncMode) {
                g_shutdownRequested.store(false);
                g_logThread = std::thread(AsyncLogThread);
            }

            g_initialized.store(true);
        }

        void Shutdown() {
            if (!g_initialized.load()) return;

            if (g_asyncMode.load()) {
                g_shutdownRequested.store(true);
                g_queueCV.notify_all();
                
                if (g_logThread.joinable()) {
                    g_logThread.join();
                }
            }

            std::lock_guard<std::mutex> lock(g_logMutex);
            if (g_logFile.is_open()) {
                std::wstringstream footer;
                footer << L"=== Session Ended | Logs: " << g_metrics.totalLogs.load()
                       << L" | Errors: " << g_metrics.errorLogs.load() << L" ===\n";
                g_logFile << WideToUtf8(footer.str());
                g_logFile.close();
            }
            
            g_initialized.store(false);
        }

        void SetMinLogLevel(LogLevel level) {
            g_minLogLevel.store(level, std::memory_order_relaxed);
        }

        void Write(LogLevel level, const std::wstring& message, 
                  const std::wstring& module, const std::wstring& operation) {
            if (level < g_minLogLevel.load(std::memory_order_relaxed)) {
                return;
            }

            g_metrics.totalLogs.fetch_add(1, std::memory_order_relaxed);

            if (level == LogLevel::Error || level == LogLevel::Fatal) {
                g_metrics.errorLogs.fetch_add(1, std::memory_order_relaxed);
            }

            LogEvent evt = { level, message, module, operation, GetTimestampMs(), {} };

            if (g_asyncMode.load(std::memory_order_relaxed)) {
                const size_t MAX_QUEUE_SIZE = 1000;
                
                std::lock_guard<std::mutex> lock(g_queueMutex);
                if (g_logQueue.size() < MAX_QUEUE_SIZE) {
                    g_logQueue.push_back(std::move(evt));
                    g_queueCV.notify_one();
                } else {
                    g_metrics.droppedLogs.fetch_add(1, std::memory_order_relaxed);
                }
            } else {
                std::lock_guard<std::mutex> lock(g_logMutex);
                WriteEventInternal(evt, GetTimeStr());
                // Flush immediately for errors to ensure they're persisted
                if ((level >= LogLevel::Error) && g_logFile.is_open()) {
                    g_logFile.flush();
                }
            }
        }

        void Write(LogLevel level, const std::wstring& message,
                  const std::wstring& module, const std::wstring& operation,
                  std::initializer_list<LogField> fields) {
            if (level < g_minLogLevel.load(std::memory_order_relaxed)) {
                return;
            }

            g_metrics.totalLogs.fetch_add(1, std::memory_order_relaxed);

            if (level == LogLevel::Error || level == LogLevel::Fatal) {
                g_metrics.errorLogs.fetch_add(1, std::memory_order_relaxed);
            }

            LogEvent evt = { level, message, module, operation, GetTimestampMs(),
                             std::vector<LogField>(fields) };

            if (g_asyncMode.load(std::memory_order_relaxed)) {
                const size_t MAX_QUEUE_SIZE = 1000;
                
                std::lock_guard<std::mutex> lock(g_queueMutex);
                if (g_logQueue.size() < MAX_QUEUE_SIZE) {
                    g_logQueue.push_back(std::move(evt));
                    g_queueCV.notify_one();
                } else {
                    g_metrics.droppedLogs.fetch_add(1, std::memory_order_relaxed);
                }
            } else {
                std::lock_guard<std::mutex> lock(g_logMutex);
                WriteEventInternal(evt, GetTimeStr());
                if ((level >= LogLevel::Error) && g_logFile.is_open()) {
                    g_logFile.flush();
                }
            }
        }

        void Info(const std::wstring& msg, const std::wstring& module) {
            Write(LogLevel::Info, msg, module);
        }
        
        void Warn(const std::wstring& msg, const std::wstring& module) {
            Write(LogLevel::Warn, msg, module);
        }
        
        void Error(const std::wstring& msg, const std::wstring& module) {
            Write(LogLevel::Error, msg, module);
        }
        
        void Success(const std::wstring& msg, const std::wstring& module) {
            Write(LogLevel::Success, msg, module);
        }
        
        void Debug(const std::wstring& msg, const std::wstring& module) {
            Write(LogLevel::Debug, msg, module);
        }

        std::vector<LogEvent> GetRecentEvents(size_t maxCount) {
            std::lock_guard<std::mutex> lock(g_logMutex);
            std::vector<LogEvent> result;
            result.reserve((std::min)(maxCount, g_recentEvents.size()));

            size_t count = 0;
            for (auto it = g_recentEvents.rbegin(); it != g_recentEvents.rend(); ++it) {
                result.push_back(*it);
                if (++count >= maxCount) break;
            }
            return result;
        }

        LogMetricsSnapshot GetMetrics() {
            return LogMetricsSnapshot{
                g_metrics.totalLogs.load(std::memory_order_relaxed),
                g_metrics.droppedLogs.load(std::memory_order_relaxed),
                g_metrics.errorLogs.load(std::memory_order_relaxed)
            };
        }

    } // namespace OwLog
} // namespace MigrationTool

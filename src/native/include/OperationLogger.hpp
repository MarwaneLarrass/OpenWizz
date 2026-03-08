// ============================================================================
// OperationLogger.hpp - Dedicated File Logging for Import/Export/Compression
// OpenWizz Profile Migration Tool
//
// Purpose: Creates separate log files for each operation type to help diagnose
// silent failures during profile migration.
//
// Log files created:
// - import.log: All import operations and user creation
// - export.log: All export operations
// - compression.log: Archive creation/extraction operations
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#pragma once

#include <Windows.h>
#include <string>
#include <fstream>
#include <mutex>
#include <memory>
#include <chrono>

namespace MigrationTool {

    // =========================================================================
    // Operation Types
    // =========================================================================

    enum class OperationType {
        Import,
        Export,
        Compression,
        UserAccount,
        FileSystem
    };

    // =========================================================================
    // Log Entry Severity
    // =========================================================================

    enum class LogSeverity {
        Trace,      // Very detailed debugging info
        Debug,      // Debug information
        Info,       // Normal operation info
        Warning,    // Potential issues
        Error,      // Errors that don't stop operation
        Critical,   // Critical errors that stop operation
        Success     // Successful completion markers
    };

    // =========================================================================
    // Operation Log Entry Structure
    // =========================================================================

    struct OperationLogEntry {
        LogSeverity severity = LogSeverity::Info;
        std::wstring message;
        std::wstring context;       // Function/method name
        std::wstring details;       // Additional details (error codes, etc.)
        DWORD winErrorCode = 0;     // Windows GetLastError() value
        DWORD netApiStatus = 0;     // NetAPI status code (for user operations)
        HRESULT hresult = S_OK;     // COM HRESULT (for some Windows APIs)
    };

    // =========================================================================
    // IOperationLogger Interface
    // =========================================================================

    class IOperationLogger {
    public:
        virtual ~IOperationLogger() = default;

        virtual void Log(const OperationLogEntry& entry) = 0;
        virtual void Log(LogSeverity severity, const std::wstring& message,
                        const std::wstring& context = L"") = 0;

        // Convenience methods
        virtual void Trace(const std::wstring& msg, const std::wstring& ctx = L"") = 0;
        virtual void Debug(const std::wstring& msg, const std::wstring& ctx = L"") = 0;
        virtual void Info(const std::wstring& msg, const std::wstring& ctx = L"") = 0;
        virtual void Warn(const std::wstring& msg, const std::wstring& ctx = L"") = 0;
        virtual void Error(const std::wstring& msg, const std::wstring& ctx = L"") = 0;
        virtual void Critical(const std::wstring& msg, const std::wstring& ctx = L"") = 0;
        virtual void Success(const std::wstring& msg, const std::wstring& ctx = L"") = 0;

        // Error logging with Windows error codes
        virtual void LogWinError(const std::wstring& operation, DWORD errorCode,
                                const std::wstring& context = L"") = 0;
        virtual void LogNetApiError(const std::wstring& operation, DWORD netApiStatus,
                                   const std::wstring& context = L"") = 0;
        virtual void LogHResult(const std::wstring& operation, HRESULT hr,
                               const std::wstring& context = L"") = 0;

        // Flush logs to disk
        virtual void Flush() = 0;
    };

    // =========================================================================
    // FileOperationLogger Implementation
    // =========================================================================

    class FileOperationLogger : public IOperationLogger {
    public:
        /// <summary>
        /// Creates a file-based operation logger
        /// </summary>
        /// <param name="logFilePath">Full path to the log file</param>
        /// <param name="operationType">Type of operation for context</param>
        /// <param name="appendMode">Append to existing log (default: true)</param>
        FileOperationLogger(const std::wstring& logFilePath, 
                           OperationType operationType,
                           bool appendMode = true);

        ~FileOperationLogger();

        // IOperationLogger implementation
        void Log(const OperationLogEntry& entry) override;
        void Log(LogSeverity severity, const std::wstring& message,
                const std::wstring& context = L"") override;

        void Trace(const std::wstring& msg, const std::wstring& ctx = L"") override;
        void Debug(const std::wstring& msg, const std::wstring& ctx = L"") override;
        void Info(const std::wstring& msg, const std::wstring& ctx = L"") override;
        void Warn(const std::wstring& msg, const std::wstring& ctx = L"") override;
        void Error(const std::wstring& msg, const std::wstring& ctx = L"") override;
        void Critical(const std::wstring& msg, const std::wstring& ctx = L"") override;
        void Success(const std::wstring& msg, const std::wstring& ctx = L"") override;

        void LogWinError(const std::wstring& operation, DWORD errorCode,
                        const std::wstring& context = L"") override;
        void LogNetApiError(const std::wstring& operation, DWORD netApiStatus,
                           const std::wstring& context = L"") override;
        void LogHResult(const std::wstring& operation, HRESULT hr,
                       const std::wstring& context = L"") override;

        void Flush() override;

        /// <summary>
        /// Get the path to the log file
        /// </summary>
        const std::wstring& GetLogPath() const { return m_logPath; }

        /// <summary>
        /// Check if the log file is valid and writable
        /// </summary>
        bool IsValid() const { return m_isValid; }

    private:
        std::wstring m_logPath;
        OperationType m_opType;
        std::ofstream m_file;
        std::mutex m_mutex;
        bool m_isValid;

        void WriteEntry(const std::wstring& formatted);
        std::wstring FormatEntry(const OperationLogEntry& entry);
        std::wstring GetTimestamp();
        std::wstring SeverityToString(LogSeverity severity);
        std::wstring OperationTypeToString(OperationType type);
        std::wstring FormatWindowsError(DWORD errorCode);
        std::wstring FormatNetApiStatus(DWORD status);
        std::wstring WideToUtf8String(const std::wstring& wstr);
        std::string WideToUtf8(const std::wstring& wstr);
    };

    // =========================================================================
    // Global Operation Logger Factory
    // =========================================================================

    namespace OpLogger {

        /// <summary>
        /// Initialize the operation logging system
        /// Creates log files in the specified directory
        /// </summary>
        /// <param name="logDirectory">Directory to store log files</param>
        void Initialize(const std::wstring& logDirectory);

        /// <summary>
        /// Shutdown and flush all operation loggers
        /// </summary>
        void Shutdown();

        /// <summary>
        /// Get the import operation logger
        /// </summary>
        IOperationLogger* Import();

        /// <summary>
        /// Get the export operation logger
        /// </summary>
        IOperationLogger* Export();

        /// <summary>
        /// Get the compression operation logger
        /// </summary>
        IOperationLogger* Compression();

        /// <summary>
        /// Get the user account operation logger
        /// </summary>
        IOperationLogger* UserAccount();

        /// <summary>
        /// Get the file system operation logger
        /// </summary>
        IOperationLogger* FileSystem();

        /// <summary>
        /// Check if operation logging is initialized
        /// </summary>
        bool IsInitialized();

        /// <summary>
        /// Get the log directory path
        /// </summary>
        std::wstring GetLogDirectory();

    } // namespace OpLogger

    // =========================================================================
    // RAII Operation Scope Logger
    // =========================================================================

    /// <summary>
    /// RAII helper for logging operation entry/exit with timing
    /// </summary>
    class OperationScope {
    public:
        OperationScope(IOperationLogger* logger, const std::wstring& operationName,
                      const std::wstring& context = L"");
        ~OperationScope();

        void SetSuccess(bool success) { m_success = success; }
        void AddDetail(const std::wstring& detail);

    private:
        IOperationLogger* m_logger;
        std::wstring m_opName;
        std::wstring m_context;
        std::wstring m_details;
        std::chrono::steady_clock::time_point m_start;
        bool m_success;
    };

} // namespace MigrationTool

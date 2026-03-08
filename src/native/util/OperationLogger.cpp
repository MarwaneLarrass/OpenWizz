// ============================================================================
// OperationLogger.cpp - Dedicated File Logging Implementation
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../include/OperationLogger.hpp"
#include <Windows.h>
#include <lm.h>
#include <iomanip>
#include <sstream>
#include <filesystem>
#include <memory>

#pragma comment(lib, "netapi32.lib")

namespace fs = std::filesystem;

namespace MigrationTool {

    // =========================================================================
    // FileOperationLogger Implementation
    // =========================================================================

    FileOperationLogger::FileOperationLogger(const std::wstring& logFilePath,
                                             OperationType operationType,
                                             bool appendMode)
        : m_logPath(logFilePath)
        , m_opType(operationType)
        , m_isValid(false)
    {
        try {
            // Ensure directory exists
            fs::path p(logFilePath);
            if (p.has_parent_path()) {
                fs::create_directories(p.parent_path());
            }

            // Open file
            auto mode = std::ios::out | std::ios::binary;
            if (appendMode) {
                mode |= std::ios::app;
            }

            m_file.open(logFilePath, mode);
            m_isValid = m_file.is_open();

            if (m_isValid) {
                // Write session header
                std::wstringstream header;
                header << L"\n";
                header << L"================================================================================\n";
                header << L"OpenWizz " << OperationTypeToString(operationType) << L" Log\n";
                header << L"Session Started: " << GetTimestamp() << L"\n";
                header << L"================================================================================\n";
                WriteEntry(header.str());
            }
        }
        catch (...) {
            m_isValid = false;
        }
    }

    FileOperationLogger::~FileOperationLogger() {
        if (m_isValid) {
            std::wstringstream footer;
            footer << L"================================================================================\n";
            footer << L"Session Ended: " << GetTimestamp() << L"\n";
            footer << L"================================================================================\n\n";
            WriteEntry(footer.str());
        }

        if (m_file.is_open()) {
            m_file.close();
        }
    }

    void FileOperationLogger::Log(const OperationLogEntry& entry) {
        if (!m_isValid) return;
        WriteEntry(FormatEntry(entry));
    }

    void FileOperationLogger::Log(LogSeverity severity, const std::wstring& message,
                                  const std::wstring& context) {
        OperationLogEntry entry;
        entry.severity = severity;
        entry.message = message;
        entry.context = context;
        Log(entry);
    }

    void FileOperationLogger::Trace(const std::wstring& msg, const std::wstring& ctx) {
        Log(LogSeverity::Trace, msg, ctx);
    }

    void FileOperationLogger::Debug(const std::wstring& msg, const std::wstring& ctx) {
        Log(LogSeverity::Debug, msg, ctx);
    }

    void FileOperationLogger::Info(const std::wstring& msg, const std::wstring& ctx) {
        Log(LogSeverity::Info, msg, ctx);
    }

    void FileOperationLogger::Warn(const std::wstring& msg, const std::wstring& ctx) {
        Log(LogSeverity::Warning, msg, ctx);
    }

    void FileOperationLogger::Error(const std::wstring& msg, const std::wstring& ctx) {
        Log(LogSeverity::Error, msg, ctx);
    }

    void FileOperationLogger::Critical(const std::wstring& msg, const std::wstring& ctx) {
        Log(LogSeverity::Critical, msg, ctx);
    }

    void FileOperationLogger::Success(const std::wstring& msg, const std::wstring& ctx) {
        Log(LogSeverity::Success, msg, ctx);
    }

    void FileOperationLogger::LogWinError(const std::wstring& operation, DWORD errorCode,
                                          const std::wstring& context) {
        OperationLogEntry entry;
        entry.severity = LogSeverity::Error;
        entry.message = operation + L" failed";
        entry.context = context;
        entry.winErrorCode = errorCode;
        entry.details = FormatWindowsError(errorCode);
        Log(entry);
    }

    void FileOperationLogger::LogNetApiError(const std::wstring& operation, DWORD netApiStatus,
                                             const std::wstring& context) {
        OperationLogEntry entry;
        entry.severity = LogSeverity::Error;
        entry.message = operation + L" failed";
        entry.context = context;
        entry.netApiStatus = netApiStatus;
        entry.details = FormatNetApiStatus(netApiStatus);
        Log(entry);
    }

    void FileOperationLogger::LogHResult(const std::wstring& operation, HRESULT hr,
                                         const std::wstring& context) {
        OperationLogEntry entry;
        entry.severity = FAILED(hr) ? LogSeverity::Error : LogSeverity::Info;
        entry.message = operation + (FAILED(hr) ? L" failed" : L" succeeded");
        entry.context = context;
        entry.hresult = hr;
        
        std::wstringstream details;
        details << L"HRESULT: 0x" << std::hex << std::uppercase << hr;
        entry.details = details.str();
        
        Log(entry);
    }

    void FileOperationLogger::Flush() {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_file.is_open()) {
            m_file.flush();
        }
    }

    void FileOperationLogger::WriteEntry(const std::wstring& formatted) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_file.is_open()) {
            // Convert to UTF-8
            std::string utf8 = WideToUtf8(formatted);
            m_file << utf8;
            m_file.flush();
        }
    }

    std::wstring FileOperationLogger::FormatEntry(const OperationLogEntry& entry) {
        std::wstringstream ss;
        
        ss << L"[" << GetTimestamp() << L"] ";
        ss << L"[" << SeverityToString(entry.severity) << L"] ";
        
        if (!entry.context.empty()) {
            ss << L"[" << entry.context << L"] ";
        }
        
        ss << entry.message;
        
        // Add error details
        if (entry.winErrorCode != 0) {
            ss << L"\n    Windows Error: " << entry.winErrorCode 
               << L" - " << FormatWindowsError(entry.winErrorCode);
        }
        
        if (entry.netApiStatus != 0) {
            ss << L"\n    NetAPI Status: " << entry.netApiStatus 
               << L" - " << FormatNetApiStatus(entry.netApiStatus);
        }
        
        if (entry.hresult != S_OK) {
            ss << L"\n    HRESULT: 0x" << std::hex << std::uppercase << entry.hresult;
        }
        
        if (!entry.details.empty()) {
            ss << L"\n    Details: " << entry.details;
        }
        
        ss << L"\n";
        
        return ss.str();
    }

    std::wstring FileOperationLogger::GetTimestamp() {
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

    std::wstring FileOperationLogger::SeverityToString(LogSeverity severity) {
        switch (severity) {
        case LogSeverity::Trace:    return L"TRACE";
        case LogSeverity::Debug:    return L"DEBUG";
        case LogSeverity::Info:     return L"INFO ";
        case LogSeverity::Warning:  return L"WARN ";
        case LogSeverity::Error:    return L"ERROR";
        case LogSeverity::Critical: return L"CRIT ";
        case LogSeverity::Success:  return L"OK   ";
        default: return L"?????";
        }
    }

    std::wstring FileOperationLogger::OperationTypeToString(OperationType type) {
        switch (type) {
        case OperationType::Import:      return L"Import";
        case OperationType::Export:      return L"Export";
        case OperationType::Compression: return L"Compression";
        case OperationType::UserAccount: return L"UserAccount";
        case OperationType::FileSystem:  return L"FileSystem";
        default: return L"Unknown";
        }
    }

    std::wstring FileOperationLogger::FormatWindowsError(DWORD errorCode) {
        LPWSTR messageBuffer = nullptr;
        DWORD size = FormatMessageW(
            FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
            nullptr, errorCode, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
            reinterpret_cast<LPWSTR>(&messageBuffer), 0, nullptr);

        std::wstring message;
        if (size > 0 && messageBuffer != nullptr) {
            message = messageBuffer;
            // Remove trailing newlines
            while (!message.empty() && (message.back() == L'\n' || message.back() == L'\r')) {
                message.pop_back();
            }
            LocalFree(messageBuffer);
        }
        else {
            message = L"Unknown error";
        }

        return message;
    }

    std::wstring FileOperationLogger::FormatNetApiStatus(DWORD status) {
        // Common NetAPI error codes
        switch (status) {
        case NERR_Success:           return L"Success";
        case ERROR_ACCESS_DENIED:    return L"Access denied - Administrator privileges required";
        case NERR_UserExists:        return L"User already exists";
        case NERR_BadUsername:       return L"Invalid username format";
        case NERR_PasswordTooShort:  return L"Password does not meet complexity requirements";
        case NERR_InvalidComputer:   return L"Invalid computer name";
        case NERR_NotPrimary:        return L"Operation requires primary domain controller";
        case NERR_UserNotFound:      return L"User not found";
        case NERR_GroupNotFound:     return L"Group not found";
        case NERR_BadPassword:       return L"Invalid password";
        case NERR_ACFNotFound:       return L"User account database not found";
        case NERR_ACFNotLoaded:      return L"User account database not loaded";
        case NERR_ACFNoRoom:         return L"User account database is full";
        case NERR_ACFFileIOFail:     return L"User account database I/O failure";
        case NERR_ACFTooManyLists:   return L"Too many user accounts";
        default: {
            std::wstringstream ss;
            ss << L"Unknown NetAPI error (code: " << status << L")";
            return ss.str();
        }
        }
    }

    std::wstring FileOperationLogger::WideToUtf8String(const std::wstring& wstr) {
        // This function name is misleading - it actually just returns the wstring
        // For actual UTF-8 conversion we use WideToUtf8
        return wstr;
    }

    std::string FileOperationLogger::WideToUtf8(const std::wstring& wstr) {
        if (wstr.empty()) return "";

        int size = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(),
            static_cast<int>(wstr.length()), nullptr, 0, nullptr, nullptr);
        if (size <= 0) return "";

        std::string result(size, 0);
        WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(),
            static_cast<int>(wstr.length()), &result[0], size, nullptr, nullptr);

        return result;
    }

    // =========================================================================
    // OperationScope Implementation
    // =========================================================================

    OperationScope::OperationScope(IOperationLogger* logger, const std::wstring& operationName,
                                   const std::wstring& context)
        : m_logger(logger)
        , m_opName(operationName)
        , m_context(context)
        , m_start(std::chrono::steady_clock::now())
        , m_success(false)
    {
        if (m_logger) {
            m_logger->Info(L">>> Starting: " + operationName, context);
        }
    }

    OperationScope::~OperationScope() {
        auto end = std::chrono::steady_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - m_start).count();

        if (m_logger) {
            std::wstringstream ss;
            ss << L"<<< " << (m_success ? L"Completed" : L"FAILED") << L": " << m_opName
               << L" [" << duration << L"ms]";
            
            if (!m_details.empty()) {
                ss << L" - " << m_details;
            }

            if (m_success) {
                m_logger->Success(ss.str(), m_context);
            }
            else {
                m_logger->Error(ss.str(), m_context);
            }
        }
    }

    void OperationScope::AddDetail(const std::wstring& detail) {
        if (!m_details.empty()) {
            m_details += L"; ";
        }
        m_details += detail;
    }

    // =========================================================================
    // Global Operation Logger Factory
    // =========================================================================

    namespace OpLogger {

        static std::unique_ptr<FileOperationLogger> g_importLogger;
        static std::unique_ptr<FileOperationLogger> g_exportLogger;
        static std::unique_ptr<FileOperationLogger> g_compressionLogger;
        static std::unique_ptr<FileOperationLogger> g_userAccountLogger;
        static std::unique_ptr<FileOperationLogger> g_fileSystemLogger;
        static std::wstring g_logDirectory;
        static std::mutex g_initMutex;
        static bool g_initialized = false;

        // Null logger for when logging is not initialized
        class NullLogger : public IOperationLogger {
        public:
            void Log(const OperationLogEntry&) override {}
            void Log(LogSeverity, const std::wstring&, const std::wstring&) override {}
            void Trace(const std::wstring&, const std::wstring&) override {}
            void Debug(const std::wstring&, const std::wstring&) override {}
            void Info(const std::wstring&, const std::wstring&) override {}
            void Warn(const std::wstring&, const std::wstring&) override {}
            void Error(const std::wstring&, const std::wstring&) override {}
            void Critical(const std::wstring&, const std::wstring&) override {}
            void Success(const std::wstring&, const std::wstring&) override {}
            void LogWinError(const std::wstring&, DWORD, const std::wstring&) override {}
            void LogNetApiError(const std::wstring&, DWORD, const std::wstring&) override {}
            void LogHResult(const std::wstring&, HRESULT, const std::wstring&) override {}
            void Flush() override {}
        };
        
        static NullLogger g_nullLogger;

        void Initialize(const std::wstring& logDirectory) {
            std::lock_guard<std::mutex> lock(g_initMutex);
            
            if (g_initialized) return;

            g_logDirectory = logDirectory;

            // Ensure directory exists
            try {
                fs::create_directories(logDirectory);
            }
            catch (...) {}

            // Create loggers
            g_importLogger = std::make_unique<FileOperationLogger>(
                logDirectory + L"\\import.log", OperationType::Import);

            g_exportLogger = std::make_unique<FileOperationLogger>(
                logDirectory + L"\\export.log", OperationType::Export);

            g_compressionLogger = std::make_unique<FileOperationLogger>(
                logDirectory + L"\\compression.log", OperationType::Compression);

            g_userAccountLogger = std::make_unique<FileOperationLogger>(
                logDirectory + L"\\useraccount.log", OperationType::UserAccount);

            g_fileSystemLogger = std::make_unique<FileOperationLogger>(
                logDirectory + L"\\filesystem.log", OperationType::FileSystem);

            g_initialized = true;
        }

        void Shutdown() {
            std::lock_guard<std::mutex> lock(g_initMutex);

            if (g_importLogger) { g_importLogger->Flush(); g_importLogger.reset(); }
            if (g_exportLogger) { g_exportLogger->Flush(); g_exportLogger.reset(); }
            if (g_compressionLogger) { g_compressionLogger->Flush(); g_compressionLogger.reset(); }
            if (g_userAccountLogger) { g_userAccountLogger->Flush(); g_userAccountLogger.reset(); }
            if (g_fileSystemLogger) { g_fileSystemLogger->Flush(); g_fileSystemLogger.reset(); }

            g_initialized = false;
        }

        IOperationLogger* Import() {
            return g_importLogger ? static_cast<IOperationLogger*>(g_importLogger.get()) : static_cast<IOperationLogger*>(&g_nullLogger);
        }

        IOperationLogger* Export() {
            return g_exportLogger ? static_cast<IOperationLogger*>(g_exportLogger.get()) : static_cast<IOperationLogger*>(&g_nullLogger);
        }

        IOperationLogger* Compression() {
            return g_compressionLogger ? static_cast<IOperationLogger*>(g_compressionLogger.get()) : static_cast<IOperationLogger*>(&g_nullLogger);
        }

        IOperationLogger* UserAccount() {
            return g_userAccountLogger ? static_cast<IOperationLogger*>(g_userAccountLogger.get()) : static_cast<IOperationLogger*>(&g_nullLogger);
        }

        IOperationLogger* FileSystem() {
            return g_fileSystemLogger ? static_cast<IOperationLogger*>(g_fileSystemLogger.get()) : static_cast<IOperationLogger*>(&g_nullLogger);
        }

        bool IsInitialized() {
            return g_initialized;
        }

        std::wstring GetLogDirectory() {
            return g_logDirectory;
        }

    } // namespace OpLogger

} // namespace MigrationTool

// ============================================================================
// ProcessRunner.hpp
// Helper class for external process execution with output capture
//
// Responsibilities:
// - Execute external commands silently with timeout support
// - Capture STDOUT and STDERR (ALWAYS, even on success)
// - Build command lines for tar.exe and 7z.exe
// - Resolve executable paths (portable mode support)
//
// Performance Optimizations:
// - 64KB pipe buffer for reduced context switching
// - HIGH_PRIORITY_CLASS for maximum compression speed
// - Multi-threading enabled (-mmt=on) for 7-Zip operations
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include <windows.h>
#include <string>
#include <vector>
#include <functional>
#include <string_view>

namespace MigrationTool {

    // =========================================================================
    // Performance Constants
    // =========================================================================

    /// <summary>
    /// Optimized pipe buffer size (64KB instead of default 4KB)
    /// Reduces context switching during large file transfers
    /// </summary>
    constexpr size_t PIPE_BUFFER_SIZE = 65536;  // 64KB

    /// <summary>
    /// Process creation flags for compression executables
    /// HIGH_PRIORITY_CLASS for maximum speed (user preference)
    /// </summary>
    constexpr DWORD COMPRESSION_PROCESS_FLAGS = CREATE_NO_WINDOW | HIGH_PRIORITY_CLASS;

    // =========================================================================
    // Process Execution Result
    // =========================================================================

    /// <summary>
    /// Contains the complete result of a process execution including captured output
    /// </summary>
    struct ProcessResult {
        DWORD exitCode = 0;
        std::string stdoutData;
        std::string stderrData;
        bool timedOut = false;
        bool processCreated = true;
        DWORD lastError = 0;
        
        /// <summary>
        /// Check if the process executed successfully (exit code 0)
        /// </summary>
        [[nodiscard]] bool IsSuccess() const noexcept { 
            return processCreated && !timedOut && exitCode == 0; 
        }
        
        /// <summary>
        /// Check if there were any warnings (stderr has content but exit code is 0)
        /// </summary>
        [[nodiscard]] bool HasWarnings() const noexcept { 
            return IsSuccess() && !stderrData.empty(); 
        }
        
        /// <summary>
        /// Check if there were errors
        /// </summary>
        [[nodiscard]] bool HasErrors() const noexcept { 
            return !IsSuccess() || !stderrData.empty(); 
        }
    };

    // =========================================================================
    // Executable Info
    // =========================================================================

    /// <summary>
    /// Information about a resolved executable
    /// </summary>
    struct ExecutableInfo {
        std::wstring fullPath;
        bool isPortable = false;  // Found in app directory vs system PATH
        bool found = false;
        
        [[nodiscard]] explicit operator bool() const noexcept { return found; }
    };

    // =========================================================================
    // ProcessRunner Class
    // =========================================================================

    /// <summary>
    /// Helper class for executing external processes with full output capture.
    /// Designed to fix "silent failures" where tar.exe returns 0 but emits warnings.
    /// 
    /// Performance Features:
    /// - 64KB pipe buffers (vs 4KB default) for reduced syscalls
    /// - HIGH_PRIORITY_CLASS for compression processes
    /// - Multi-threading support for 7-Zip (-mmt=on)
    /// </summary>
    class ProcessRunner {
    public:
        // Default timeout: 10 minutes
        static constexpr DWORD DEFAULT_TIMEOUT_MS = 600000;

        ProcessRunner() = default;
        ~ProcessRunner() = default;

        // Non-copyable
        ProcessRunner(const ProcessRunner&) = delete;
        ProcessRunner& operator=(const ProcessRunner&) = delete;

        // =====================================================================
        // Core Execution
        // =====================================================================

        /// <summary>
        /// Execute a command and capture all output.
        /// CRITICAL: Always captures STDERR even when exit code is 0.
        /// Uses HIGH_PRIORITY_CLASS for maximum speed.
        /// </summary>
        /// <param name="commandLine">Full command line to execute</param>
        /// <param name="timeoutMs">Timeout in milliseconds (default 10 minutes)</param>
        /// <returns>ProcessResult with exit code and captured stdout/stderr</returns>
        [[nodiscard]] ProcessResult Execute(
            const std::wstring& commandLine,
            DWORD timeoutMs = DEFAULT_TIMEOUT_MS);

        /// <summary>
        /// Execute a command with a progress callback for long operations
        /// </summary>
        [[nodiscard]] ProcessResult ExecuteWithProgress(
            const std::wstring& commandLine,
            std::function<void(const std::string& output)> onOutput,
            DWORD timeoutMs = DEFAULT_TIMEOUT_MS);

        // =====================================================================
        // Executable Resolution (Portable Mode Support)
        // =====================================================================

        /// <summary>
        /// Resolve 7z.exe path - checks portable locations first, then PATH.
        /// Portable locations checked:
        ///   - Same directory as DLL
        ///   - bin\ subdirectory
        ///   - tools\ subdirectory
        ///   - Parent directory
        /// Also checks for 7zr.exe (standalone console version)
        /// </summary>
        [[nodiscard]] static ExecutableInfo Resolve7zPath();

        /// <summary>
        /// Resolve tar.exe path - checks System32 and PATH
        /// </summary>
        [[nodiscard]] static ExecutableInfo ResolveTarPath();

        /// <summary>
        /// Get the directory where the current DLL/EXE is located
        /// </summary>
        [[nodiscard]] static std::wstring GetModuleDirectory();

        // =====================================================================
        // Command Building (all const& for zero-copy)
        // =====================================================================

        /// <summary>
        /// Build tar command for archive creation
        /// </summary>
        [[nodiscard]] static std::wstring BuildTarCreateCommand(
            const std::wstring& tarPath,
            const std::wstring& archivePath,
            const std::wstring& workingDir,
            const std::vector<std::wstring>& relativePaths);

        /// <summary>
        /// Build tar command for archive extraction
        /// </summary>
        [[nodiscard]] static std::wstring BuildTarExtractCommand(
            const std::wstring& tarPath,
            const std::wstring& archivePath,
            const std::wstring& destinationFolder);

        /// <summary>
        /// Build 7z command for archive creation.
        /// Automatically includes -mmt=on for multi-threading.
        /// </summary>
        /// <param name="sevenZipPath">Full path to 7z.exe</param>
        /// <param name="archivePath">Output archive path</param>
        /// <param name="listFilePath">Path to file containing list of items to archive</param>
        /// <param name="compressionLevel">Compression level 0-9</param>
        /// <param name="solidArchive">Create solid archive</param>
        /// <param name="password">Optional encryption password</param>
        [[nodiscard]] static std::wstring Build7zCreateCommand(
            const std::wstring& sevenZipPath,
            const std::wstring& archivePath,
            const std::wstring& listFilePath,
            int compressionLevel = 5,
            bool solidArchive = false,
            const std::wstring& password = L"");

        /// <summary>
        /// Build 7z command for archive extraction.
        /// Automatically includes -mmt=on for multi-threading.
        /// </summary>
        [[nodiscard]] static std::wstring Build7zExtractCommand(
            const std::wstring& sevenZipPath,
            const std::wstring& archivePath,
            const std::wstring& destinationFolder,
            const std::wstring& password = L"");

        // =====================================================================
        // Utilities
        // =====================================================================

        /// <summary>
        /// Escape a path for use in command line arguments
        /// </summary>
        [[nodiscard]] static std::wstring EscapePath(const std::wstring& path);

        /// <summary>
        /// Convert UTF-8 string to wide string
        /// </summary>
        [[nodiscard]] static std::wstring Utf8ToWide(const std::string& str);

    private:
        /// <summary>
        /// RAII wrapper for Windows HANDLEs
        /// </summary>
        class ScopedHandle {
        public:
            explicit ScopedHandle(HANDLE h = INVALID_HANDLE_VALUE) noexcept : m_handle(h) {}
            ~ScopedHandle() {
                if (m_handle && m_handle != INVALID_HANDLE_VALUE) {
                    CloseHandle(m_handle);
                }
            }
            ScopedHandle(const ScopedHandle&) = delete;
            ScopedHandle& operator=(const ScopedHandle&) = delete;
            
            // Move support
            ScopedHandle(ScopedHandle&& other) noexcept : m_handle(other.release()) {}
            ScopedHandle& operator=(ScopedHandle&& other) noexcept {
                if (this != &other) {
                    if (m_handle && m_handle != INVALID_HANDLE_VALUE) {
                        CloseHandle(m_handle);
                    }
                    m_handle = other.release();
                }
                return *this;
            }
            
            [[nodiscard]] HANDLE get() const noexcept { return m_handle; }
            HANDLE release() noexcept { HANDLE h = m_handle; m_handle = INVALID_HANDLE_VALUE; return h; }
        private:
            HANDLE m_handle;
        };

        /// <summary>
        /// Read all data from a pipe handle using optimized 64KB buffer
        /// </summary>
        [[nodiscard]] static std::string ReadPipeToEnd(HANDLE hPipe);
    };

} // namespace MigrationTool

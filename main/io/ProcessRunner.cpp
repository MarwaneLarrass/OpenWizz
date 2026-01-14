// ============================================================================
// ProcessRunner.cpp
// Helper class for external process execution with output capture
//
// CRITICAL FIX: This implementation ALWAYS captures STDERR even when exit 
// code is 0. tar.exe often emits warnings to stderr while returning success,
// which caused "silent failures" in the original implementation.
//
// PERFORMANCE OPTIMIZATIONS:
// - 64KB pipe buffer (vs 4KB default) - reduces context switching
// - HIGH_PRIORITY_CLASS for compression processes
// - Multi-threading enabled (-mmt=on) for 7-Zip
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#include "../header/ProcessRunner.hpp"
#include "../header/OperationLogger.hpp"
#include <iostream>
#include <sstream>
#include <algorithm>
#include <memory>

namespace MigrationTool {

    // =========================================================================
    // Logging Helpers (internal to this module)
    // =========================================================================

    namespace {
        constexpr wchar_t LOG_PREFIX[] = L"[PROCESS]";

        void LogInfo(const std::wstring& msg) {
            std::wcout << LOG_PREFIX << L" " << msg << std::endl;
            if (OpLogger::IsInitialized()) {
                OpLogger::Compression()->Info(msg, L"ProcessRunner");
            }
        }

        void LogWarning(const std::wstring& msg) {
            std::wcout << LOG_PREFIX << L"-WARN " << msg << std::endl;
            if (OpLogger::IsInitialized()) {
                OpLogger::Compression()->Warn(msg, L"ProcessRunner");
            }
        }

        void LogError(const std::wstring& msg) {
            std::wcerr << LOG_PREFIX << L"-ERROR " << msg << std::endl;
            if (OpLogger::IsInitialized()) {
                OpLogger::Compression()->Error(msg, L"ProcessRunner");
            }
        }

        void LogDebug(const std::wstring& msg) {
            if (OpLogger::IsInitialized()) {
                OpLogger::Compression()->Debug(msg, L"ProcessRunner");
            }
        }
    }

    // =========================================================================
    // ProcessRunner Implementation
    // =========================================================================

    ProcessResult ProcessRunner::Execute(
        const std::wstring& commandLine,
        DWORD timeoutMs) {

        ProcessResult result;
        result.exitCode = 0;
        result.timedOut = false;
        result.processCreated = false;
        result.lastError = 0;

        LogInfo(L"Executing: " + commandLine);
        LogDebug(L"Timeout: " + std::to_wstring(timeoutMs / 1000) + L" seconds");
        LogDebug(L"Process priority: HIGH_PRIORITY_CLASS (optimized for speed)");

        // Setup security attributes for inheritable handles
        SECURITY_ATTRIBUTES sa;
        sa.nLength = sizeof(SECURITY_ATTRIBUTES);
        sa.bInheritHandle = TRUE;
        sa.lpSecurityDescriptor = NULL;

        // Create pipes for stdout and stderr with OPTIMIZED 64KB buffer
        // This reduces context switching during large file transfers
        HANDLE hStdOutRead = NULL, hStdOutWrite = NULL;
        HANDLE hStdErrRead = NULL, hStdErrWrite = NULL;

        if (!CreatePipe(&hStdOutRead, &hStdOutWrite, &sa, static_cast<DWORD>(PIPE_BUFFER_SIZE))) {
            result.lastError = GetLastError();
            LogError(L"Failed to create stdout pipe, error: " + std::to_wstring(result.lastError));
            return result;
        }
        ScopedHandle scopedStdOutRead(hStdOutRead);
        ScopedHandle scopedStdOutWrite(hStdOutWrite);

        if (!CreatePipe(&hStdErrRead, &hStdErrWrite, &sa, static_cast<DWORD>(PIPE_BUFFER_SIZE))) {
            result.lastError = GetLastError();
            LogError(L"Failed to create stderr pipe, error: " + std::to_wstring(result.lastError));
            return result;
        }
        ScopedHandle scopedStdErrRead(hStdErrRead);
        ScopedHandle scopedStdErrWrite(hStdErrWrite);

        // Ensure read handles are not inherited
        SetHandleInformation(hStdOutRead, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(hStdErrRead, HANDLE_FLAG_INHERIT, 0);

        // Setup startup info
        STARTUPINFOW si;
        ZeroMemory(&si, sizeof(si));
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdOutput = hStdOutWrite;
        si.hStdError = hStdErrWrite;
        si.hStdInput = NULL;

        PROCESS_INFORMATION pi;
        ZeroMemory(&pi, sizeof(pi));

        // Create modifiable copy of command line (required by CreateProcessW)
        std::vector<wchar_t> cmdBuf(commandLine.begin(), commandLine.end());
        cmdBuf.push_back(0);

        // Create the process with HIGH_PRIORITY_CLASS for maximum compression speed
        // User preference: Speed over CPU usage
        if (!CreateProcessW(
            NULL,
            cmdBuf.data(),
            NULL,
            NULL,
            TRUE,  // Inherit handles
            COMPRESSION_PROCESS_FLAGS,  // HIGH_PRIORITY_CLASS | CREATE_NO_WINDOW
            NULL,
            NULL,
            &si,
            &pi)) {

            result.lastError = GetLastError();
            LogError(L"CreateProcess failed with error: " + std::to_wstring(result.lastError));
            return result;
        }

        result.processCreated = true;
        LogDebug(L"Process created with PID: " + std::to_wstring(pi.dwProcessId));

        // Close write ends of pipes in parent (important for reading to detect EOF)
        scopedStdOutWrite.release();
        CloseHandle(hStdOutWrite);
        scopedStdErrWrite.release();
        CloseHandle(hStdErrWrite);

        ScopedHandle hProcess(pi.hProcess);
        ScopedHandle hThread(pi.hThread);

        // Wait for process completion with timeout
        DWORD waitResult = WaitForSingleObject(pi.hProcess, timeoutMs);

        if (waitResult == WAIT_TIMEOUT) {
            LogError(L"Process execution timeout after " + std::to_wstring(timeoutMs / 1000) + L" seconds");
            TerminateProcess(pi.hProcess, ERROR_TIMEOUT);
            result.timedOut = true;
            result.exitCode = ERROR_TIMEOUT;
            return result;
        }

        if (waitResult != WAIT_OBJECT_0) {
            result.lastError = GetLastError();
            LogError(L"WaitForSingleObject failed with error: " + std::to_wstring(result.lastError));
            result.exitCode = result.lastError;
            return result;
        }

        // =====================================================================
        // CRITICAL: Always read BOTH stdout and stderr
        // This is the fix for "silent failures" - tar.exe often returns 0
        // but emits important warnings to stderr
        // =====================================================================

        result.stdoutData = ReadPipeToEnd(hStdOutRead);
        result.stderrData = ReadPipeToEnd(hStdErrRead);

        // Get exit code
        if (!GetExitCodeProcess(pi.hProcess, &result.exitCode)) {
            result.lastError = GetLastError();
            LogError(L"GetExitCodeProcess failed with error: " + std::to_wstring(result.lastError));
            result.exitCode = result.lastError;
            return result;
        }

        // =====================================================================
        // ENHANCED LOGGING: Always log stderr content
        // This ensures STDERR warnings are propagated to Compression.cpp and OpLogger
        // =====================================================================

        if (!result.stderrData.empty()) {
            std::wstring stderrWide = Utf8ToWide(result.stderrData);
            
            // Split by lines and log each
            std::wstringstream ss(stderrWide);
            std::wstring line;
            while (std::getline(ss, line)) {
                // Trim whitespace
                size_t start = line.find_first_not_of(L" \t\r\n");
                size_t end = line.find_last_not_of(L" \t\r\n");
                if (start != std::wstring::npos && end != std::wstring::npos) {
                    line = line.substr(start, end - start + 1);
                }
                
                if (!line.empty()) {
                    if (result.exitCode == 0) {
                        // Success but with warnings - this is the "silent failure" case
                        // CRITICAL: These warnings MUST be logged to OpLogger
                        LogWarning(L"[STDERR-WARNING] " + line);
                    } else {
                        // Actual error
                        LogError(L"[STDERR-ERROR] " + line);
                    }
                }
            }
        }

        // Log stdout only on error (usually not useful on success)
        if (result.exitCode != 0 && !result.stdoutData.empty()) {
            LogError(L"STDOUT: " + Utf8ToWide(result.stdoutData));
        }

        LogInfo(L"Process completed with exit code: " + std::to_wstring(result.exitCode));
        
        if (result.HasWarnings()) {
            LogWarning(L"Process succeeded but produced warnings - check stderr output above");
        }

        return result;
    }

    ProcessResult ProcessRunner::ExecuteWithProgress(
        const std::wstring& commandLine,
        std::function<void(const std::string& output)> onOutput,
        DWORD timeoutMs) {

        // For now, just use the standard execute
        // Progress callback could be implemented with async pipe reading in the future
        auto result = Execute(commandLine, timeoutMs);
        
        if (onOutput && !result.stdoutData.empty()) {
            onOutput(result.stdoutData);
        }
        
        return result;
    }

    // =========================================================================
    // Executable Resolution
    // =========================================================================

    std::wstring ProcessRunner::GetModuleDirectory() {
        wchar_t modulePath[MAX_PATH] = { 0 };
        HMODULE hModule = NULL;

        // Get handle to current module (DLL) using the address of this function
        if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&GetModuleDirectory),
            &hModule)) {
            // Fallback to main executable
            hModule = NULL;
        }

        DWORD pathLen = GetModuleFileNameW(hModule, modulePath, MAX_PATH);
        if (pathLen == 0 || pathLen >= MAX_PATH) {
            return std::wstring();
        }

        std::wstring fullPath(modulePath);
        size_t lastSlash = fullPath.find_last_of(L"\\/");
        if (lastSlash != std::wstring::npos) {
            return fullPath.substr(0, lastSlash);
        }

        return std::wstring();
    }

    ExecutableInfo ProcessRunner::Resolve7zPath() {
        ExecutableInfo info;
        info.found = false;
        info.isPortable = false;

        std::wstring moduleDir = GetModuleDirectory();

        // Portable paths to check (relative to module directory)
        const std::vector<std::wstring> portablePaths = {
            L"7z.exe",           // Same directory as DLL
            L"bin\\7z.exe",      // bin subdirectory
            L"tools\\7z.exe",    // tools subdirectory
            L"7zip\\7z.exe",     // 7zip subdirectory
            L"..\\7z.exe",       // Parent directory
            L"..\\bin\\7z.exe",  // Parent's bin directory
        };

        // Also check for 7zr.exe (standalone console version - smaller)
        const std::vector<std::wstring> portablePathsConsole = {
            L"7zr.exe",
            L"bin\\7zr.exe",
            L"tools\\7zr.exe",
        };

        // Check portable paths first (priority for portable mode)
        if (!moduleDir.empty()) {
            for (const auto& relPath : portablePaths) {
                std::wstring fullPath = moduleDir + L"\\" + relPath;
                if (GetFileAttributesW(fullPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
                    LogInfo(L"Found portable 7z.exe at: " + fullPath);
                    info.fullPath = std::move(fullPath);
                    info.found = true;
                    info.isPortable = true;
                    return info;
                }
            }

            // Check for 7zr.exe (console standalone)
            for (const auto& relPath : portablePathsConsole) {
                std::wstring fullPath = moduleDir + L"\\" + relPath;
                if (GetFileAttributesW(fullPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
                    LogInfo(L"Found portable 7zr.exe at: " + fullPath);
                    info.fullPath = std::move(fullPath);
                    info.found = true;
                    info.isPortable = true;
                    return info;
                }
            }
        }

        // Fall back to system PATH
        WCHAR pathBuffer[MAX_PATH];
        if (SearchPathW(NULL, L"7z.exe", NULL, MAX_PATH, pathBuffer, NULL) != 0) {
            LogInfo(L"Found 7z.exe in system PATH: " + std::wstring(pathBuffer));
            info.fullPath = pathBuffer;
            info.found = true;
            info.isPortable = false;
            return info;
        }

        // Try 7zr.exe in PATH as last resort
        if (SearchPathW(NULL, L"7zr.exe", NULL, MAX_PATH, pathBuffer, NULL) != 0) {
            LogInfo(L"Found 7zr.exe in system PATH: " + std::wstring(pathBuffer));
            info.fullPath = pathBuffer;
            info.found = true;
            info.isPortable = false;
            return info;
        }

        LogWarning(L"7z.exe not found in portable paths or system PATH");
        return info;
    }

    ExecutableInfo ProcessRunner::ResolveTarPath() {
        ExecutableInfo info;
        info.found = false;
        info.isPortable = false;

        WCHAR pathBuffer[MAX_PATH];

        // tar.exe is typically in System32 on Windows 10+
        if (SearchPathW(NULL, L"tar.exe", NULL, MAX_PATH, pathBuffer, NULL) != 0) {
            info.fullPath = pathBuffer;
            info.found = true;
            LogInfo(L"Found tar.exe at: " + info.fullPath);
            return info;
        }

        // Also check Windows\System32 explicitly
        wchar_t systemDir[MAX_PATH];
        if (GetSystemDirectoryW(systemDir, MAX_PATH) != 0) {
            std::wstring tarPath = std::wstring(systemDir) + L"\\tar.exe";
            if (GetFileAttributesW(tarPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
                info.fullPath = std::move(tarPath);
                info.found = true;
                LogInfo(L"Found tar.exe at: " + info.fullPath);
                return info;
            }
        }

        LogWarning(L"tar.exe not found (Windows 10+ required)");
        return info;
    }

    // =========================================================================
    // Command Building
    // =========================================================================

    std::wstring ProcessRunner::EscapePath(const std::wstring& path) {
        std::wstring escaped = path;
        size_t pos = 0;

        // Escape double quotes
        while ((pos = escaped.find(L'"', pos)) != std::wstring::npos) {
            escaped.replace(pos, 1, L"\\\"");
            pos += 2;
        }

        return escaped;
    }

    std::wstring ProcessRunner::BuildTarCreateCommand(
        const std::wstring& tarPath,
        const std::wstring& archivePath,
        const std::wstring& workingDir,
        const std::vector<std::wstring>& relativePaths) {

        std::wstringstream cmd;

        // Use cmd.exe to change directory first, then run tar
        // This avoids issues with absolute paths in tar
        cmd << L"cmd.exe /c cd /d \"" << EscapePath(workingDir) << L"\" && ";
        cmd << L"\"" << EscapePath(tarPath) << L"\" -a -c -f \"" << EscapePath(archivePath) << L"\"";

        for (const auto& path : relativePaths) {
            cmd << L" \"" << EscapePath(path) << L"\"";
        }

        return cmd.str();
    }

    std::wstring ProcessRunner::BuildTarExtractCommand(
        const std::wstring& tarPath,
        const std::wstring& archivePath,
        const std::wstring& destinationFolder) {

        std::wstringstream cmd;
        cmd << L"\"" << EscapePath(tarPath) << L"\" -x -f \"" << EscapePath(archivePath) << L"\"";
        cmd << L" -C \"" << EscapePath(destinationFolder) << L"\"";
        return cmd.str();
    }

    std::wstring ProcessRunner::Build7zCreateCommand(
        const std::wstring& sevenZipPath,
        const std::wstring& archivePath,
        const std::wstring& listFilePath,
        int compressionLevel,
        bool solidArchive,
        const std::wstring& password) {

        std::wstringstream cmd;
        cmd << L"\"" << EscapePath(sevenZipPath) << L"\" a -t7z";

        // OPTIMIZATION: Enable multi-threading for all CPU cores
        cmd << L" -mmt=on";

        // Compression level (0-9)
        if (compressionLevel >= 0 && compressionLevel <= 9) {
            cmd << L" -mx=" << compressionLevel;
        }

        // Solid archive
        if (solidArchive) {
            cmd << L" -ms=on";
        }

        // Password encryption
        if (!password.empty()) {
            cmd << L" -p\"" << EscapePath(password) << L"\"";
            cmd << L" -mhe=on";  // Encrypt file headers for stronger security
        }

        cmd << L" \"" << EscapePath(archivePath) << L"\" @\"" << EscapePath(listFilePath) << L"\"";

        return cmd.str();
    }

    std::wstring ProcessRunner::Build7zExtractCommand(
        const std::wstring& sevenZipPath,
        const std::wstring& archivePath,
        const std::wstring& destinationFolder,
        const std::wstring& password) {

        std::wstringstream cmd;
        cmd << L"\"" << EscapePath(sevenZipPath) << L"\" x";
        
        // OPTIMIZATION: Enable multi-threading for extraction
        cmd << L" -mmt=on";
        
        cmd << L" \"" << EscapePath(archivePath) << L"\" -y";
        cmd << L" -o\"" << EscapePath(destinationFolder) << L"\"";

        // Add password if provided
        if (!password.empty()) {
            cmd << L" -p\"" << EscapePath(password) << L"\"";
        }

        return cmd.str();
    }

    // =========================================================================
    // Utilities
    // =========================================================================

    std::wstring ProcessRunner::Utf8ToWide(const std::string& str) {
        if (str.empty()) return std::wstring();

        int sizeNeeded = MultiByteToWideChar(CP_UTF8, 0, str.c_str(),
            static_cast<int>(str.size()), NULL, 0);
        if (sizeNeeded <= 0) return std::wstring();

        std::wstring result(static_cast<size_t>(sizeNeeded), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, str.c_str(),
            static_cast<int>(str.size()), &result[0], sizeNeeded);
        return result;
    }

    std::string ProcessRunner::ReadPipeToEnd(HANDLE hPipe) {
        std::string data;
        
        // Use heap allocation to avoid C6262 warning (64KB+ stack)
        auto buffer = std::make_unique<char[]>(PIPE_BUFFER_SIZE);
        DWORD bytesRead;

        // Reserve some initial capacity to reduce reallocations
        data.reserve(PIPE_BUFFER_SIZE);

        while (ReadFile(hPipe, buffer.get(), PIPE_BUFFER_SIZE, &bytesRead, NULL) && bytesRead > 0) {
            data.append(buffer.get(), bytesRead);
        }

        return data;
    }

} // namespace MigrationTool

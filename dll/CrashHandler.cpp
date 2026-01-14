// ============================================================================
// CrashHandler.cpp - Crash handling and process management for OpenWizz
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

#include "pch.h"
#include <Windows.h>
#include <TlHelp32.h>
#include <Psapi.h>
#include <string>
#include <vector>
#include <algorithm>

#pragma comment(lib, "Psapi.lib")

namespace {
    // Watchdog thread handle
    HANDLE g_watchdogThread = nullptr;
    volatile bool g_watchdogRunning = false;
    volatile DWORD g_mainThreadId = 0;
    volatile DWORD g_watchdogTimeoutMs = 30000; // 30 seconds default timeout
    volatile LONG g_heartbeat = 0;
    
    // Original exception filter
    LPTOP_LEVEL_EXCEPTION_FILTER g_originalExceptionFilter = nullptr;
    
    // Crash dump path
    wchar_t g_crashDumpPath[MAX_PATH] = { 0 };
}

// Forward declarations
LONG WINAPI OpenWizzExceptionFilter(EXCEPTION_POINTERS* exceptionInfo);
DWORD WINAPI WatchdogThreadProc(LPVOID param);

/// <summary>
/// Find process IDs by executable name
/// </summary>
std::vector<DWORD> FindProcessesByName(const wchar_t* processName) {
    std::vector<DWORD> pids;
    
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return pids;
    }
    
    PROCESSENTRY32W entry = { sizeof(PROCESSENTRY32W) };
    
    if (Process32FirstW(snapshot, &entry)) {
        do {
            if (_wcsicmp(entry.szExeFile, processName) == 0) {
                pids.push_back(entry.th32ProcessID);
            }
        } while (Process32NextW(snapshot, &entry));
    }
    
    CloseHandle(snapshot);
    return pids;
}

/// <summary>
/// Terminate a process by PID
/// </summary>
bool TerminateProcessById(DWORD pid, DWORD exitCode = 1) {
    HANDLE process = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (process == nullptr) {
        return false;
    }
    
    bool result = TerminateProcess(process, exitCode) != FALSE;
    CloseHandle(process);
    return result;
}

/// <summary>
/// Kill all OpenWizz processes except current one
/// </summary>
extern "C" __declspec(dllexport) int __stdcall KillOtherOpenWizzProcesses() {
    DWORD currentPid = GetCurrentProcessId();
    int killed = 0;
    
    // Kill OpenWizz.UI.exe processes
    auto uiPids = FindProcessesByName(L"OpenWizz.UI.exe");
    for (DWORD pid : uiPids) {
        if (pid != currentPid) {
            if (TerminateProcessById(pid)) {
                killed++;
            }
        }
    }
    
    // Also check for OpenWizz.exe (if main console app)
    auto mainPids = FindProcessesByName(L"OpenWizz.exe");
    for (DWORD pid : mainPids) {
        if (pid != currentPid) {
            if (TerminateProcessById(pid)) {
                killed++;
            }
        }
    }
    
    return killed;
}

/// <summary>
/// Kill a specific process by name
/// </summary>
extern "C" __declspec(dllexport) int __stdcall KillProcessByName(const wchar_t* processName) {
    if (processName == nullptr) return 0;
    
    DWORD currentPid = GetCurrentProcessId();
    int killed = 0;
    
    auto pids = FindProcessesByName(processName);
    for (DWORD pid : pids) {
        if (pid != currentPid) {
            if (TerminateProcessById(pid)) {
                killed++;
            }
        }
    }
    
    return killed;
}

/// <summary>
/// Check if another instance of OpenWizz is running
/// </summary>
extern "C" __declspec(dllexport) bool __stdcall IsAnotherInstanceRunning() {
    DWORD currentPid = GetCurrentProcessId();
    
    auto uiPids = FindProcessesByName(L"OpenWizz.UI.exe");
    for (DWORD pid : uiPids) {
        if (pid != currentPid) {
            return true;
        }
    }
    
    return false;
}

/// <summary>
/// Get count of running OpenWizz instances
/// </summary>
extern "C" __declspec(dllexport) int __stdcall GetOpenWizzInstanceCount() {
    auto uiPids = FindProcessesByName(L"OpenWizz.UI.exe");
    return static_cast<int>(uiPids.size());
}

/// <summary>
/// Exception filter for crash handling
/// </summary>
LONG WINAPI OpenWizzExceptionFilter(EXCEPTION_POINTERS* exceptionInfo) {
    // Log the crash
    OutputDebugStringW(L"[OpenWizz] CRASH DETECTED!\n");
    
    // Get exception code
    DWORD exceptionCode = exceptionInfo->ExceptionRecord->ExceptionCode;
    
    wchar_t msg[256];
    swprintf_s(msg, L"[OpenWizz] Exception code: 0x%08X at address: 0x%p\n",
        exceptionCode, exceptionInfo->ExceptionRecord->ExceptionAddress);
    OutputDebugStringW(msg);
    
    // Stop the watchdog
    g_watchdogRunning = false;
    
    // Call original handler if exists
    if (g_originalExceptionFilter != nullptr) {
        return g_originalExceptionFilter(exceptionInfo);
    }
    
    return EXCEPTION_CONTINUE_SEARCH;
}

/// <summary>
/// Watchdog thread - monitors for hangs
/// </summary>
DWORD WINAPI WatchdogThreadProc(LPVOID param) {
    LONG lastHeartbeat = InterlockedCompareExchange(&g_heartbeat, 0, 0);
    ULONGLONG lastActivityTime = GetTickCount64();
    
    while (g_watchdogRunning) {
        Sleep(1000); // Check every second
        
        LONG currentHeartbeat = InterlockedCompareExchange(&g_heartbeat, 0, 0);
        
        if (currentHeartbeat != lastHeartbeat) {
            // Activity detected
            lastHeartbeat = currentHeartbeat;
            lastActivityTime = GetTickCount64();
        }
        else {
            // No activity - check timeout
            ULONGLONG elapsed = GetTickCount64() - lastActivityTime;
            if (elapsed > g_watchdogTimeoutMs) {
                OutputDebugStringW(L"[OpenWizz] WATCHDOG: Application appears hung! Terminating...\n");
                
                // Force terminate
                TerminateProcess(GetCurrentProcess(), 0xDEAD);
            }
        }
    }
    
    return 0;
}

/// <summary>
/// Send heartbeat to watchdog (call regularly from main thread)
/// </summary>
extern "C" __declspec(dllexport) void __stdcall Heartbeat() {
    InterlockedIncrement(&g_heartbeat);
}

/// <summary>
/// Initialize crash handler and watchdog
/// </summary>
extern "C" __declspec(dllexport) bool __stdcall InitializeCrashHandler(DWORD watchdogTimeoutMs) {
    // Set exception filter
    g_originalExceptionFilter = SetUnhandledExceptionFilter(OpenWizzExceptionFilter);
    
    // Store main thread ID
    g_mainThreadId = GetCurrentThreadId();
    
    // Set watchdog timeout (0 = disabled)
    g_watchdogTimeoutMs = watchdogTimeoutMs;
    
    if (watchdogTimeoutMs > 0) {
        // Start watchdog thread
        g_watchdogRunning = true;
        g_watchdogThread = CreateThread(nullptr, 0, WatchdogThreadProc, nullptr, 0, nullptr);
        
        if (g_watchdogThread == nullptr) {
            OutputDebugStringW(L"[OpenWizz] Failed to start watchdog thread\n");
            return false;
        }
    }
    
    OutputDebugStringW(L"[OpenWizz] Crash handler initialized\n");
    return true;
}

/// <summary>
/// Shutdown crash handler
/// </summary>
extern "C" __declspec(dllexport) void __stdcall ShutdownCrashHandler() {
    // Stop watchdog
    g_watchdogRunning = false;
    
    if (g_watchdogThread != nullptr) {
        WaitForSingleObject(g_watchdogThread, 5000);
        CloseHandle(g_watchdogThread);
        g_watchdogThread = nullptr;
    }
    
    // Restore original exception filter
    if (g_originalExceptionFilter != nullptr) {
        SetUnhandledExceptionFilter(g_originalExceptionFilter);
        g_originalExceptionFilter = nullptr;
    }
    
    OutputDebugStringW(L"[OpenWizz] Crash handler shutdown\n");
}

/// <summary>
/// Force terminate current process (emergency)
/// </summary>
extern "C" __declspec(dllexport) void __stdcall ForceTerminate(DWORD exitCode) {
    g_watchdogRunning = false;
    TerminateProcess(GetCurrentProcess(), exitCode);
}

/// <summary>
/// Check if process is responding (send WM_NULL and wait)
/// </summary>
extern "C" __declspec(dllexport) bool __stdcall IsProcessResponding(DWORD pid, DWORD timeoutMs) {
    HANDLE process = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (process == nullptr) {
        return false;
    }
    
    // Find main window of process
    struct EnumData {
        DWORD pid;
        HWND hwnd;
    } data = { pid, nullptr };
    
    EnumWindows([](HWND hwnd, LPARAM lParam) -> BOOL {
        auto* pData = reinterpret_cast<EnumData*>(lParam);
        DWORD windowPid;
        GetWindowThreadProcessId(hwnd, &windowPid);
        
        if (windowPid == pData->pid && IsWindowVisible(hwnd)) {
            pData->hwnd = hwnd;
            return FALSE; // Stop enumeration
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&data));
    
    CloseHandle(process);
    
    if (data.hwnd == nullptr) {
        return true; // No window, assume responding
    }
    
    // Send message with timeout
    DWORD_PTR result;
    LRESULT sent = SendMessageTimeoutW(data.hwnd, WM_NULL, 0, 0, 
        SMTO_ABORTIFHUNG, timeoutMs, &result);
    
    return sent != 0;
}

// ============================================================================
// KillOpenWizz.cpp - Standalone utility to kill OpenWizz processes
//
// This small utility can be run before building to ensure no OpenWizz
// processes are locking files. Can be added as a pre-build event.
//
// Compile with: cl /EHsc /O2 KillOpenWizz.cpp /Fe:KillOpenWizz.exe
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <TlHelp32.h>
#include <iostream>
#include <vector>
#include <string>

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

bool TerminateProcessById(DWORD pid) {
    HANDLE process = OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (process == nullptr) {
        std::wcout << L"  [!] Cannot open process " << pid << L" (Access denied or already terminated)\n";
        return false;
    }
    
    if (TerminateProcess(process, 1)) {
        // Wait a bit for process to terminate
        WaitForSingleObject(process, 3000);
        CloseHandle(process);
        return true;
    }
    
    CloseHandle(process);
    return false;
}

int wmain(int argc, wchar_t* argv[]) {
    std::wcout << L"=== OpenWizz Process Killer ===\n\n";
    
    bool silent = false;
    bool waitForInput = true;
    
    // Parse arguments
    for (int i = 1; i < argc; i++) {
        if (_wcsicmp(argv[i], L"/s") == 0 || _wcsicmp(argv[i], L"-s") == 0 ||
            _wcsicmp(argv[i], L"/silent") == 0 || _wcsicmp(argv[i], L"--silent") == 0) {
            silent = true;
            waitForInput = false;
        }
        if (_wcsicmp(argv[i], L"/nowait") == 0 || _wcsicmp(argv[i], L"--nowait") == 0) {
            waitForInput = false;
        }
    }
    
    int killed = 0;
    
    // Process names to kill
    const wchar_t* processNames[] = {
        L"OpenWizz.UI.exe",
        L"OpenWizz.exe"
    };
    
    for (const wchar_t* name : processNames) {
        if (!silent) std::wcout << L"Looking for: " << name << L"\n";
        
        auto pids = FindProcessesByName(name);
        
        if (pids.empty()) {
            if (!silent) std::wcout << L"  No instances found.\n";
        }
        else {
            for (DWORD pid : pids) {
                std::wcout << L"  Found PID " << pid << L" - ";
                
                if (TerminateProcessById(pid)) {
                    std::wcout << L"TERMINATED\n";
                    killed++;
                }
                else {
                    std::wcout << L"FAILED\n";
                }
            }
        }
    }
    
    std::wcout << L"\n";
    
    if (killed > 0) {
        std::wcout << L"Killed " << killed << L" process(es).\n";
        // Give Windows time to release file handles
        Sleep(1000);
    }
    else {
        std::wcout << L"No OpenWizz processes were running.\n";
    }
    
    if (waitForInput) {
        std::wcout << L"\nPress Enter to exit...";
        std::wcin.get();
    }
    
    return killed > 0 ? 0 : 1; // Return 0 if killed something, 1 if nothing was running
}

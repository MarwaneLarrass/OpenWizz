// ============================================================================
// Copyright (C) 2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY, without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

#include "../include/EarlyDiagnostics.hpp"
#include <sstream>
#include <chrono>
#include <psapi.h>
#include <versionhelpers.h>

#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "version.lib")

namespace OpenWizz {
namespace Diagnostics {

    // ========================================================================
    // Critical Dependencies
    // ========================================================================
    // Only application-specific DLLs that must exist in the app directory.
    // System DLLs (kernel32, advapi32, etc.) live in System32 and must NOT
    // be listed here — CheckCriticalFiles looks in the app directory only.
    const wchar_t* EarlyDiagnostics::CRITICAL_DLLS[] = {
        L"OpenWizz.dll",
        nullptr
    };

    const wchar_t* EarlyDiagnostics::VC_RUNTIME_DLLS[] = {
        L"vcruntime140.dll",
        L"msvcp140.dll",
        L"vcruntime140_1.dll",  // For x64 applications
        nullptr
    };

    // ========================================================================
    // DiagnosticReport Methods
    // ========================================================================
    bool DiagnosticReport::HasCriticalIssues() const {
        for (const auto& issue : issues) {
            if (issue.severity == DiagnosticSeverity::Critical) {
                return true;
            }
        }
        return false;
    }

    bool DiagnosticReport::HasErrors() const {
        for (const auto& issue : issues) {
            if (issue.severity == DiagnosticSeverity::Error ||
                issue.severity == DiagnosticSeverity::Critical) {
                return true;
            }
        }
        return false;
    }

    bool DiagnosticReport::IsHealthy() const {
        return !HasErrors();
    }

    int DiagnosticReport::GetCriticalCount() const {
        int count = 0;
        for (const auto& issue : issues) {
            if (issue.severity == DiagnosticSeverity::Critical) count++;
        }
        return count;
    }

    int DiagnosticReport::GetErrorCount() const {
        int count = 0;
        for (const auto& issue : issues) {
            if (issue.severity == DiagnosticSeverity::Error) count++;
        }
        return count;
    }

    int DiagnosticReport::GetWarningCount() const {
        int count = 0;
        for (const auto& issue : issues) {
            if (issue.severity == DiagnosticSeverity::Warning) count++;
        }
        return count;
    }

    // ========================================================================
    // EarlyDiagnostics Constructor/Destructor
    // ========================================================================
    EarlyDiagnostics::EarlyDiagnostics() {
    }

    EarlyDiagnostics::~EarlyDiagnostics() {
    }

    // ========================================================================
    // Main Diagnostic Runner
    // ========================================================================
    DiagnosticReport EarlyDiagnostics::RunDiagnostics() {
        auto startTime = std::chrono::high_resolution_clock::now();
        
        DiagnosticReport report;

        // Run all diagnostic checks
        CheckOperatingSystem(report.issues);
        CheckProcessArchitecture(report.issues);
        CheckSystemResources(report.issues);
        CheckMemoryAvailability(report.issues);
        CheckDiskSpace(report.issues);
        CheckAdministratorPrivileges(report.issues);
        CheckApplicationDirectory(report.issues);
        CheckCriticalFiles(report.issues);
        CheckVCRuntimeDependencies(report.issues);
        CheckNativeDependencies(report.issues);

        auto endTime = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime);
        report.durationMs = duration.count();
        
        // Check if we have early failures that would prevent .NET from loading
        report.hasEarlyFailures = report.HasCriticalIssues();

        return report;
    }

    // ========================================================================
    // Operating System Check
    // ========================================================================
    void EarlyDiagnostics::CheckOperatingSystem(std::vector<DiagnosticIssue>& issues) {
        if (!IsWindows10OrGreater()) {
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Critical;
            issue.category = L"Operating System";
            issue.title = L"Unsupported Windows version";
            issue.description = L"OpenWizz requires Windows 10 or later. Your Windows version is too old.";
            issue.suggestedFix = L"Upgrade to Windows 10 or Windows 11.";
            issues.push_back(issue);
        } else {
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Info;
            issue.category = L"Operating System";
            issue.title = L"Operating system check passed";
            issue.description = L"Running on Windows 10 or later.";
            issues.push_back(issue);
        }
    }

    // ========================================================================
    // Process Architecture Check
    // ========================================================================
    void EarlyDiagnostics::CheckProcessArchitecture(std::vector<DiagnosticIssue>& issues) {
        if (!IsRunningAs64Bit()) {
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Critical;
            issue.category = L"Process Architecture";
            issue.title = L"32-bit process detected";
            issue.description = L"OpenWizz requires a 64-bit process. The application is running as 32-bit.";
            issue.suggestedFix = L"Ensure you're running the 64-bit version of OpenWizz.";
            issues.push_back(issue);
        } else {
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Info;
            issue.category = L"Process Architecture";
            issue.title = L"Running as 64-bit process";
            issue.description = L"Application is correctly running as a 64-bit process.";
            issues.push_back(issue);
        }
    }

    // ========================================================================
    // System Resources Check
    // ========================================================================
    void EarlyDiagnostics::CheckSystemResources(std::vector<DiagnosticIssue>& issues) {
        SYSTEM_INFO sysInfo;
        GetSystemInfo(&sysInfo);

        DiagnosticIssue issue;
        issue.severity = DiagnosticSeverity::Info;
        issue.category = L"System Resources";
        issue.title = L"System information collected";
        
        std::wstringstream ss;
        ss << L"CPU: " << sysInfo.dwNumberOfProcessors << L" processor(s), ";
        ss << L"Page size: " << sysInfo.dwPageSize << L" bytes";
        issue.description = ss.str();
        
        issues.push_back(issue);
    }

    // ========================================================================
    // Memory Check
    // ========================================================================
    void EarlyDiagnostics::CheckMemoryAvailability(std::vector<DiagnosticIssue>& issues) {
        ULONGLONG availableMemMB = GetAvailablePhysicalMemoryMB();

        if (availableMemMB < MIN_MEMORY_MB) {
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Critical;
            issue.category = L"Memory";
            issue.title = L"Insufficient memory";
            
            std::wstringstream ss;
            ss << L"Only " << availableMemMB << L" MB of RAM available. Minimum required: " << MIN_MEMORY_MB << L" MB.";
            issue.description = ss.str();
            issue.suggestedFix = L"Close other applications or add more RAM to your system.";
            
            issues.push_back(issue);
        } else if (availableMemMB < RECOMMENDED_MEMORY_MB) {
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Warning;
            issue.category = L"Memory";
            issue.title = L"Low memory";
            
            std::wstringstream ss;
            ss << L"Only " << availableMemMB << L" MB of RAM available. Recommended: " << RECOMMENDED_MEMORY_MB << L" MB.";
            issue.description = ss.str();
            issue.suggestedFix = L"Close unnecessary applications for better performance.";
            
            issues.push_back(issue);
        } else {
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Info;
            issue.category = L"Memory";
            issue.title = L"Sufficient memory available";
            
            std::wstringstream ss;
            ss << availableMemMB << L" MB of RAM available.";
            issue.description = ss.str();
            
            issues.push_back(issue);
        }
    }

    // ========================================================================
    // Disk Space Check
    // ========================================================================
    void EarlyDiagnostics::CheckDiskSpace(std::vector<DiagnosticIssue>& issues) {
        std::wstring appDir = GetApplicationDirectory();
        ULONGLONG freeDiskMB = GetAvailableDiskSpaceMB(appDir.c_str());

        if (freeDiskMB < MIN_DISK_SPACE_MB) {
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Error;
            issue.category = L"Disk Space";
            issue.title = L"Insufficient disk space";
            
            std::wstringstream ss;
            ss << L"Only " << freeDiskMB << L" MB available on drive. Minimum required: " << MIN_DISK_SPACE_MB << L" MB.";
            issue.description = ss.str();
            issue.suggestedFix = L"Free up disk space before running OpenWizz.";
            
            issues.push_back(issue);
        } else {
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Info;
            issue.category = L"Disk Space";
            issue.title = L"Sufficient disk space";
            
            std::wstringstream ss;
            ss << freeDiskMB << L" MB available on drive.";
            issue.description = ss.str();
            
            issues.push_back(issue);
        }
    }

    // ========================================================================
    // Administrator Privileges Check
    // ========================================================================
    void EarlyDiagnostics::CheckAdministratorPrivileges(std::vector<DiagnosticIssue>& issues) {
        if (!IsRunningAsAdministrator()) {
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Warning;
            issue.category = L"Privileges";
            issue.title = L"Not running as administrator";
            issue.description = L"OpenWizz is not running with administrator privileges. Some features may be limited.";
            issue.suggestedFix = L"Right-click OpenWizz and select 'Run as administrator' for full functionality.";
            issues.push_back(issue);
        } else {
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Info;
            issue.category = L"Privileges";
            issue.title = L"Running as administrator";
            issue.description = L"Application has administrator privileges.";
            issues.push_back(issue);
        }
    }

    // ========================================================================
    // Application Directory Check
    // ========================================================================
    void EarlyDiagnostics::CheckApplicationDirectory(std::vector<DiagnosticIssue>& issues) {
        std::wstring appDir = GetApplicationDirectory();
        
        if (appDir.empty()) {
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Critical;
            issue.category = L"Application Directory";
            issue.title = L"Cannot determine application directory";
            issue.description = L"Failed to get the application's installation directory.";
            issue.errorCode = GetLastError();
            issues.push_back(issue);
            return;
        }

        // Check if directory is writable
        std::wstring testFile = appDir + L"\\test.tmp";
        HANDLE hFile = CreateFileW(
            testFile.c_str(),
            GENERIC_WRITE,
            0,
            nullptr,
            CREATE_ALWAYS,
            FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE,
            nullptr
        );

        if (hFile == INVALID_HANDLE_VALUE) {
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Warning;
            issue.category = L"Application Directory";
            issue.title = L"Application directory is not writable";
            issue.description = L"Cannot write to the application directory. Logs and settings may not be saved.";
            issue.suggestedFix = L"Run as administrator or install to a different location.";
            issue.errorCode = GetLastError();
            issues.push_back(issue);
        } else {
            CloseHandle(hFile);
            
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Info;
            issue.category = L"Application Directory";
            issue.title = L"Application directory accessible";
            issue.description = L"Application directory is readable and writable.";
            issues.push_back(issue);
        }
    }

    // ========================================================================
    // Critical Files Check
    // ========================================================================
    void EarlyDiagnostics::CheckCriticalFiles(std::vector<DiagnosticIssue>& issues) {
        std::wstring appDir = GetApplicationDirectory();
        
        for (int i = 0; CRITICAL_DLLS[i] != nullptr; i++) {
            std::wstring dllPath = appDir + L"\\" + CRITICAL_DLLS[i];
            
            if (!FileExistsAndReadable(dllPath)) {
                DiagnosticIssue issue;
                issue.severity = DiagnosticSeverity::Critical;
                issue.category = L"Critical Files";
                issue.title = L"Missing critical file";
                
                std::wstringstream ss;
                ss << L"Critical file '" << CRITICAL_DLLS[i] << L"' is missing or inaccessible.";
                issue.description = ss.str();
                issue.suggestedFix = L"Reinstall OpenWizz to restore missing files.";
                issue.errorCode = GetLastError();
                
                issues.push_back(issue);
            }
        }
    }

    // ========================================================================
    // VC++ Runtime Dependencies Check
    // ========================================================================
    void EarlyDiagnostics::CheckVCRuntimeDependencies(std::vector<DiagnosticIssue>& issues) {
        bool allFound = true;
        std::wstring missingDlls;

        for (int i = 0; VC_RUNTIME_DLLS[i] != nullptr; i++) {
            std::wstring errorMsg;
            if (!CheckDllDependency(VC_RUNTIME_DLLS[i], errorMsg)) {
                allFound = false;
                if (!missingDlls.empty()) missingDlls += L", ";
                missingDlls += VC_RUNTIME_DLLS[i];
            }
        }

        if (!allFound) {
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Critical;
            issue.category = L"VC++ Runtime";
            issue.title = L"Missing Visual C++ Runtime";
            
            std::wstringstream ss;
            ss << L"Missing VC++ Runtime DLLs: " << missingDlls << L". ";
            ss << L"The application cannot run without these components.";
            issue.description = ss.str();
            issue.suggestedFix = L"Install Visual C++ Redistributable (x64) from: https://aka.ms/vs/17/release/vc_redist.x64.exe";
            
            issues.push_back(issue);
        } else {
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Info;
            issue.category = L"VC++ Runtime";
            issue.title = L"VC++ Runtime available";
            issue.description = L"All required Visual C++ Runtime components are present.";
            issues.push_back(issue);
        }
    }

    // ========================================================================
    // Native Dependencies Check
    // ========================================================================
    void EarlyDiagnostics::CheckNativeDependencies(std::vector<DiagnosticIssue>& issues) {
        std::wstring appDir = GetApplicationDirectory();
        std::wstring mainDll = appDir + L"\\OpenWizz.dll";

        if (!FileExistsAndReadable(mainDll)) {
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Critical;
            issue.category = L"Native Dependencies";
            issue.title = L"OpenWizz.dll not found";
            issue.description = L"The main native library OpenWizz.dll is missing.";
            issue.suggestedFix = L"Reinstall OpenWizz.";
            issues.push_back(issue);
            return;
        }

        // Try to load the DLL
        HMODULE hMod = LoadLibraryExW(mainDll.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!hMod) {
            DWORD error = GetLastError();
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Critical;
            issue.category = L"Native Dependencies";
            issue.title = L"Failed to load OpenWizz.dll";
            
            std::wstringstream ss;
            ss << L"Cannot load OpenWizz.dll. Error code: " << error << L". ";
            ss << L"This usually indicates missing dependencies or a corrupted file.";
            issue.description = ss.str();
            issue.suggestedFix = L"Install Visual C++ Redistributable or reinstall OpenWizz.";
            issue.errorCode = error;
            
            issues.push_back(issue);
        } else {
            FreeLibrary(hMod);
            
            DiagnosticIssue issue;
            issue.severity = DiagnosticSeverity::Info;
            issue.category = L"Native Dependencies";
            issue.title = L"OpenWizz.dll loaded successfully";
            issue.description = L"Main native library is present and loadable.";
            issues.push_back(issue);
        }
    }

    // ========================================================================
    // Helper Methods
    // ========================================================================
    bool EarlyDiagnostics::IsWindows10OrGreater() {
        return ::IsWindows10OrGreater();
    }

    bool EarlyDiagnostics::CheckDllDependency(const wchar_t* dllName, std::wstring& errorMessage) {
        HMODULE hMod = LoadLibraryExW(dllName, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!hMod) {
            DWORD error = GetLastError();
            std::wstringstream ss;
            ss << L"Failed to load " << dllName << L" (error " << error << L")";
            errorMessage = ss.str();
            return false;
        }
        FreeLibrary(hMod);
        return true;
    }

    ULONGLONG EarlyDiagnostics::GetAvailablePhysicalMemoryMB() {
        MEMORYSTATUSEX memStatus;
        memStatus.dwLength = sizeof(memStatus);
        if (GlobalMemoryStatusEx(&memStatus)) {
            return memStatus.ullAvailPhys / (1024 * 1024);
        }
        return 0;
    }

    ULONGLONG EarlyDiagnostics::GetAvailableDiskSpaceMB(const wchar_t* path) {
        ULARGE_INTEGER freeBytesAvailable;
        if (GetDiskFreeSpaceExW(path, &freeBytesAvailable, nullptr, nullptr)) {
            return freeBytesAvailable.QuadPart / (1024 * 1024);
        }
        return 0;
    }

    bool EarlyDiagnostics::IsRunningAs64Bit() {
#ifdef _WIN64
        return true;
#else
        return false;
#endif
    }

    bool EarlyDiagnostics::IsRunningAsAdministrator() {
        BOOL isAdmin = FALSE;
        PSID adminGroup = nullptr;
        
        SID_IDENTIFIER_AUTHORITY ntAuthority = SECURITY_NT_AUTHORITY;
        if (AllocateAndInitializeSid(&ntAuthority, 2, SECURITY_BUILTIN_DOMAIN_RID,
            DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &adminGroup)) {
            CheckTokenMembership(nullptr, adminGroup, &isAdmin);
            FreeSid(adminGroup);
        }
        
        return isAdmin != FALSE;
    }

    std::wstring EarlyDiagnostics::GetApplicationDirectory() {
        wchar_t buffer[MAX_PATH];
        DWORD length = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
        if (length == 0) {
            return std::wstring();
        }

        std::wstring path(buffer);
        size_t lastSlash = path.find_last_of(L"\\/");
        if (lastSlash != std::wstring::npos) {
            return path.substr(0, lastSlash);
        }
        return path;
    }

    bool EarlyDiagnostics::FileExistsAndReadable(const std::wstring& filePath) {
        DWORD attribs = GetFileAttributesW(filePath.c_str());
        return (attribs != INVALID_FILE_ATTRIBUTES && !(attribs & FILE_ATTRIBUTE_DIRECTORY));
    }

    // ========================================================================
    // C Export Functions
    // ========================================================================
    extern "C" {
        __declspec(dllexport) void* __stdcall RunEarlyDiagnostics() {
            try {
                EarlyDiagnostics diagnostics;
                DiagnosticReport report = diagnostics.RunDiagnostics();
                
                // Allocate and return heap copy
                DiagnosticReport* reportCopy = new DiagnosticReport(report);
                return reportCopy;
            }
            catch (...) {
                return nullptr;
            }
        }

        __declspec(dllexport) int __stdcall GetDiagnosticIssueCount(void* reportHandle) {
            if (!reportHandle) return 0;
            DiagnosticReport* report = static_cast<DiagnosticReport*>(reportHandle);
            return static_cast<int>(report->issues.size());
        }

        __declspec(dllexport) bool __stdcall GetDiagnosticIssue(
            void* reportHandle,
            int index,
            int* severity,
            wchar_t* category, int categoryLen,
            wchar_t* title, int titleLen,
            wchar_t* description, int descLen,
            wchar_t* suggestedFix, int fixLen,
            DWORD* errorCode)
        {
            if (!reportHandle) return false;
            DiagnosticReport* report = static_cast<DiagnosticReport*>(reportHandle);
            
            if (index < 0 || index >= static_cast<int>(report->issues.size())) {
                return false;
            }

            const DiagnosticIssue& issue = report->issues[index];
            
            *severity = static_cast<int>(issue.severity);
            *errorCode = issue.errorCode;
            
            wcsncpy_s(category, categoryLen, issue.category.c_str(), _TRUNCATE);
            wcsncpy_s(title, titleLen, issue.title.c_str(), _TRUNCATE);
            wcsncpy_s(description, descLen, issue.description.c_str(), _TRUNCATE);
            wcsncpy_s(suggestedFix, fixLen, issue.suggestedFix.c_str(), _TRUNCATE);
            
            return true;
        }

        __declspec(dllexport) bool __stdcall GetDiagnosticStatistics(
            void* reportHandle,
            int* criticalCount,
            int* errorCount,
            int* warningCount,
            int* infoCount,
            ULONGLONG* durationMs,
            bool* hasEarlyFailures)
        {
            if (!reportHandle) return false;
            DiagnosticReport* report = static_cast<DiagnosticReport*>(reportHandle);
            
            *criticalCount = report->GetCriticalCount();
            *errorCount = report->GetErrorCount();
            *warningCount = report->GetWarningCount();
            *infoCount = static_cast<int>(report->issues.size()) - *criticalCount - *errorCount - *warningCount;
            *durationMs = report->durationMs;
            *hasEarlyFailures = report->hasEarlyFailures;
            
            return true;
        }

        __declspec(dllexport) void __stdcall FreeDiagnosticReport(void* reportHandle) {
            if (reportHandle) {
                DiagnosticReport* report = static_cast<DiagnosticReport*>(reportHandle);
                delete report;
            }
        }
    }

} // namespace Diagnostics
} // namespace OpenWizz

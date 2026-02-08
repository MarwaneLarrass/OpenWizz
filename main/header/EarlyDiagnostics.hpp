// ============================================================================
// EarlyDiagnostics.hpp - Pre-.NET System Diagnostics
// Runs BEFORE .NET runtime loads to detect critical system issues
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
// ============================================================================

#pragma once

#include <windows.h>
#include <string>
#include <vector>
#include <memory>

namespace OpenWizz {
namespace Diagnostics {

    // ========================================================================
    // Diagnostic Severity Levels
    // ========================================================================
    enum class DiagnosticSeverity : int {
        Info = 0,
        Warning = 1,
        Error = 2,
        Critical = 3
    };

    // ========================================================================
    // Diagnostic Issue Structure
    // ========================================================================
    struct DiagnosticIssue {
        DiagnosticSeverity severity;
        std::wstring category;
        std::wstring title;
        std::wstring description;
        std::wstring suggestedFix;
        DWORD errorCode;          // Win32 error code if applicable
        
        DiagnosticIssue()
            : severity(DiagnosticSeverity::Info)
            , errorCode(0)
        {}
    };

    // ========================================================================
    // Diagnostic Report Structure
    // ========================================================================
    struct DiagnosticReport {
        std::vector<DiagnosticIssue> issues;
        ULONGLONG durationMs;
        bool hasEarlyFailures;
        
        DiagnosticReport()
            : durationMs(0)
            , hasEarlyFailures(false)
        {}
        
        bool HasCriticalIssues() const;
        bool HasErrors() const;
        bool IsHealthy() const;
        int GetCriticalCount() const;
        int GetErrorCount() const;
        int GetWarningCount() const;
    };

    // ========================================================================
    // Early Diagnostics Engine
    // Performs critical system checks BEFORE .NET runtime initialization
    // ========================================================================
    class EarlyDiagnostics {
    public:
        EarlyDiagnostics();
        ~EarlyDiagnostics();

        // Run comprehensive early diagnostics
        DiagnosticReport RunDiagnostics();

        // Individual check methods (can be called separately)
        void CheckOperatingSystem(std::vector<DiagnosticIssue>& issues);
        void CheckSystemResources(std::vector<DiagnosticIssue>& issues);
        void CheckNativeDependencies(std::vector<DiagnosticIssue>& issues);
        void CheckVCRuntimeDependencies(std::vector<DiagnosticIssue>& issues);
        void CheckDiskSpace(std::vector<DiagnosticIssue>& issues);
        void CheckMemoryAvailability(std::vector<DiagnosticIssue>& issues);
        void CheckProcessArchitecture(std::vector<DiagnosticIssue>& issues);
        void CheckAdministratorPrivileges(std::vector<DiagnosticIssue>& issues);
        void CheckApplicationDirectory(std::vector<DiagnosticIssue>& issues);
        void CheckCriticalFiles(std::vector<DiagnosticIssue>& issues);

    private:
        // Helper methods
        bool IsWindows10OrGreater();
        bool CheckDllDependency(const wchar_t* dllName, std::wstring& errorMessage);
        ULONGLONG GetAvailablePhysicalMemoryMB();
        ULONGLONG GetAvailableDiskSpaceMB(const wchar_t* path);
        bool IsRunningAs64Bit();
        bool IsRunningAsAdministrator();
        std::wstring GetApplicationDirectory();
        bool FileExistsAndReadable(const std::wstring& filePath);
        
        // Minimum requirements
        static constexpr ULONGLONG MIN_MEMORY_MB = 512;
        static constexpr ULONGLONG MIN_DISK_SPACE_MB = 100;
        static constexpr ULONGLONG RECOMMENDED_MEMORY_MB = 2048;
        
        // Critical DLLs to check
        static const wchar_t* CRITICAL_DLLS[];
        static const wchar_t* VC_RUNTIME_DLLS[];
    };

    // ========================================================================
    // C Export Functions (for C# P/Invoke)
    // ========================================================================
    extern "C" {
        // Run diagnostics and return report handle
        __declspec(dllexport) void* __stdcall RunEarlyDiagnostics();
        
        // Get issue count from report
        __declspec(dllexport) int __stdcall GetDiagnosticIssueCount(void* reportHandle);
        
        // Get specific issue from report
        __declspec(dllexport) bool __stdcall GetDiagnosticIssue(
            void* reportHandle,
            int index,
            int* severity,
            wchar_t* category,
            int categoryLen,
            wchar_t* title,
            int titleLen,
            wchar_t* description,
            int descLen,
            wchar_t* suggestedFix,
            int fixLen,
            DWORD* errorCode
        );
        
        // Get report statistics
        __declspec(dllexport) bool __stdcall GetDiagnosticStatistics(
            void* reportHandle,
            int* criticalCount,
            int* errorCount,
            int* warningCount,
            int* infoCount,
            ULONGLONG* durationMs,
            bool* hasEarlyFailures
        );
        
        // Free diagnostic report
        __declspec(dllexport) void __stdcall FreeDiagnosticReport(void* reportHandle);
    }

} // namespace Diagnostics
} // namespace OpenWizz

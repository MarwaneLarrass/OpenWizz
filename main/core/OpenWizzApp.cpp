// ============================================================================
// OpenWizzApp.cpp - Main application class implementation
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
// ============================================================================

#include "header/OpenWizzApp.hpp"

namespace MigrationTool {

OpenWizzApp::OpenWizzApp() : m_initialized(false) {}

bool OpenWizzApp::Initialize() {
    Console::Initialize();
    
    // Initialize logging system
    try {
        // Get application directory
        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(NULL, exePath, MAX_PATH);
        std::wstring exeDir(exePath);
        size_t pos = exeDir.find_last_of(L"\\/");
        if (pos != std::wstring::npos) {
            exeDir = exeDir.substr(0, pos);
        }
        
        // Create logs directory at root
        std::wstring logsDir = exeDir + L"\\logs";
        std::filesystem::create_directories(logsDir);
        
        std::wstring logPath = logsDir + L"\\openwizz.log";
        OwLog::Initialize(logPath, false, false, true);
        OwLog::Info(L"OpenWizz started", L"Core");
    } catch (...) {
        Console::PrintWarning(L"Logging system unavailable");
    }

    // Load user settings
    m_settings.LoadSettings();
    OwLog::Info(L"Settings loaded", L"Settings");

    // Check for first launch
    bool firstLaunch = IsFirstLaunch();
    
    // Mark first launch complete immediately to avoid repeated prompts
    if (firstLaunch) {
        MarkFirstLaunchComplete();
    }
    
    // Check dependencies only on first launch
    if (firstLaunch) {
        Console::PrintInfo(L"Checking required dependencies...");
        
        auto depResult = PerformFirstLaunchSetup(false);  // Interactive mode
        
        if (!depResult.success && depResult.failed > 0) {
            Console::PrintWarning(L"Some dependencies could not be installed");
            Console::PrintInfo(L"Application may have limited functionality");
            
            // Show what failed
            for (const auto& error : depResult.errors) {
                Console::PrintError(error);
            }
            
            if (!Console::Confirm(L"\nContinue anyway?")) {
                return false;
            }
        } else if (depResult.success) {
            if (depResult.installed > 0 || depResult.updated > 0) {
                Console::PrintSuccess(depResult.message);
            }
        }
    }

    // Verify administrator privileges
    if (!OwSecurity::IsRunAsAdmin()) {
        Console::PrintError(L"Administrator privileges required");
        Console::PrintInfo(L"Please run this application as Administrator");
        OwLog::Error(L"Not running as administrator", L"Security");
        return false;
    }

    // Enable required system privileges
    if (!OwSecurity::EnableCorePrivileges()) {
        Console::PrintWarning(L"Some privileges could not be enabled");
        OwLog::Warn(L"Could not enable all privileges", L"Security");
    }

    // Initialize core migration engine
    if (!m_coreApi.Initialize()) {
        Console::PrintError(L"Failed to initialize migration engine");
        OwLog::Error(L"CoreApi initialization failed", L"Core");
        return false;
    }

    m_initialized = true;
    OwLog::Success(L"Application initialized", L"Core");
    return true;
}

void OpenWizzApp::Shutdown() {
    if (m_initialized) {
        m_settings.SaveSettings();
        m_coreApi.Shutdown();
        OwLog::Info(L"OpenWizz shutdown complete", L"Core");
        OwLog::Shutdown();
    }
}

int OpenWizzApp::Run(int argc, wchar_t* argv[]) {
    if (!m_initialized) return 1;

    if (argc > 1) {
        return RunCommandLine(argc, argv);
    }

    return RunInteractive();
}

// ============================================================================
// First Launch Detection
// ============================================================================

bool OpenWizzApp::IsFirstLaunch() {
    std::wstring markerPath = GetFirstLaunchMarkerPath();
    return !std::filesystem::exists(markerPath);
}

void OpenWizzApp::MarkFirstLaunchComplete() {
    std::wstring markerPath = GetFirstLaunchMarkerPath();
    
    try {
        std::wofstream marker(markerPath);
        marker << L"OpenWizz first launch completed\n";
        marker << L"Version: " << APP_VERSION << L"\n";
        marker.close();
    } catch (...) {
        // Non-critical, continue anyway
    }
}

std::wstring OpenWizzApp::GetFirstLaunchMarkerPath() {
    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(NULL, exePath, MAX_PATH);
    
    std::wstring dir(exePath);
    size_t pos = dir.find_last_of(L"\\/");
    if (pos != std::wstring::npos) {
        dir = dir.substr(0, pos);
    }
    
    return dir + L"\\.openwizz_initialized";
}

} // namespace MigrationTool

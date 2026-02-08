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
        if (GetModuleFileNameW(NULL, exePath, MAX_PATH) == 0) {
            Console::PrintError(L"Failed to get application path");
            return false;
        }
        
        std::wstring exeDir(exePath);
        size_t pos = exeDir.find_last_of(L"\\/");
        if (pos != std::wstring::npos) {
            exeDir = exeDir.substr(0, pos);
        }
        
        // Create logs directory at root
        std::wstring logsDir = exeDir + L"\\logs";
        
        try {
            std::filesystem::create_directories(logsDir);
        } catch (const std::filesystem::filesystem_error& e) {
            Console::PrintWarning(L"Failed to create logs directory: " + 
                                std::wstring(e.what(), e.what() + strlen(e.what())));
        }
        
        std::wstring logPath = logsDir + L"\\openwizz.log";
        
        if (!OwLog::Initialize(logPath, false, false, true)) {
            Console::PrintWarning(L"Logging system initialization failed");
        } else {
            OwLog::Info(L"OpenWizz " + std::wstring(APP_VERSION) + L" started", L"Core");
        }
        
    } catch (const std::exception& e) {
        Console::PrintWarning(L"Logging system unavailable: " + 
                            std::wstring(e.what(), e.what() + strlen(e.what())));
    } catch (...) {
        Console::PrintWarning(L"Logging system unavailable (unknown error)");
    }

    // Load user settings
    try {
        m_settings.LoadSettings();
        OwLog::Info(L"Settings loaded successfully", L"Settings");
    } catch (const std::exception& e) {
        Console::PrintWarning(L"Failed to load settings: " + 
                            std::wstring(e.what(), e.what() + strlen(e.what())));
        OwLog::Warn(L"Using default settings", L"Settings");
    }

    // Check for first launch
    bool firstLaunch = false;
    try {
        firstLaunch = IsFirstLaunch();
        
        // Mark first launch complete immediately to avoid repeated prompts
        if (firstLaunch) {
            MarkFirstLaunchComplete();
        }
    } catch (const std::exception& e) {
        OwLog::Warn(L"First launch detection failed: " + 
                   std::wstring(e.what(), e.what() + strlen(e.what())), L"Core");
    }
    
    // Check dependencies only on first launch
    if (firstLaunch) {
        Console::PrintInfo(L"Performing first-time setup...");
        Console::PrintInfo(L"Checking required dependencies...");
        
        try {
            auto depResult = PerformFirstLaunchSetup(false);  // Interactive mode
            
            if (!depResult.success && depResult.failed > 0) {
                Console::PrintWarning(L"Some dependencies could not be installed");
                Console::PrintInfo(L"Application may have limited functionality");
                
                // Show what failed
                for (const auto& error : depResult.errors) {
                    Console::PrintError(L"  - " + error);
                }
                
                OwLog::Warn(L"Dependency check completed with failures", L"Dependencies");
                
                if (!Console::Confirm(L"\nContinue anyway?")) {
                    OwLog::Info(L"User cancelled initialization", L"Core");
                    return false;
                }
            } else if (depResult.success) {
                if (depResult.installed > 0 || depResult.updated > 0) {
                    Console::PrintSuccess(depResult.message);
                    OwLog::Success(L"Dependencies installed successfully", L"Dependencies");
                }
            }
        } catch (const std::exception& e) {
            Console::PrintError(L"Dependency check failed: " + 
                              std::wstring(e.what(), e.what() + strlen(e.what())));
            OwLog::Error(L"Dependency check exception", L"Dependencies");
            
            if (!Console::Confirm(L"\nContinue without dependency check?")) {
                return false;
            }
        }
    }

    // Verify administrator privileges
    if (!OwSecurity::IsRunAsAdmin()) {
        Console::PrintError(L"Administrator privileges required");
        Console::PrintInfo(L"Please run this application as Administrator");
        Console::PrintInfo(L"Right-click the executable and select 'Run as administrator'");
        OwLog::Error(L"Not running as administrator", L"Security");
        return false;
    }

    // Enable required system privileges
    try {
        if (!OwSecurity::EnableCorePrivileges()) {
            Console::PrintWarning(L"Some system privileges could not be enabled");
            Console::PrintInfo(L"Certain features may be unavailable");
            OwLog::Warn(L"Could not enable all privileges", L"Security");
        } else {
            OwLog::Info(L"System privileges enabled", L"Security");
        }
    } catch (const std::exception& e) {
        Console::PrintWarning(L"Privilege initialization failed: " + 
                            std::wstring(e.what(), e.what() + strlen(e.what())));
        OwLog::Warn(L"Continuing with available privileges", L"Security");
    }

    // Initialize core migration engine
    try {
        if (!m_coreApi.Initialize()) {
            Console::PrintError(L"Failed to initialize migration engine");
            Console::PrintInfo(L"Check the log file for detailed error information");
            OwLog::Error(L"CoreApi initialization failed", L"Core");
            return false;
        }
        OwLog::Success(L"Migration engine initialized", L"Core");
    } catch (const std::exception& e) {
        Console::PrintError(L"Migration engine initialization exception: " + 
                          std::wstring(e.what(), e.what() + strlen(e.what())));
        OwLog::Error(L"CoreApi initialization exception", L"Core");
        return false;
    }

    m_initialized = true;
    OwLog::Success(L"Application initialized successfully", L"Core");
    return true;
}

void OpenWizzApp::Shutdown() {
    if (!m_initialized) {
        return;
    }
    
    try {
        OwLog::Info(L"Shutting down application...", L"Core");
        
        // Save settings
        try {
            m_settings.SaveSettings();
            OwLog::Info(L"Settings saved successfully", L"Settings");
        } catch (const std::exception& e) {
            OwLog::Error(L"Failed to save settings: " + 
                        std::wstring(e.what(), e.what() + strlen(e.what())), L"Settings");
        }
        
        // Shutdown core API
        try {
            m_coreApi.Shutdown();
            OwLog::Info(L"Core API shutdown complete", L"Core");
        } catch (const std::exception& e) {
            OwLog::Error(L"Core API shutdown error: " + 
                        std::wstring(e.what(), e.what() + strlen(e.what())), L"Core");
        }
        
        OwLog::Info(L"OpenWizz shutdown complete", L"Core");
        OwLog::Shutdown();
        
    } catch (...) {
        // Ensure clean shutdown even if logging fails
        try {
            OwLog::Shutdown();
        } catch (...) {
            // Suppress any final exceptions
        }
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

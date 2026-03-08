// ============================================================================
// OpenWizzApp.hpp - Main application class header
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

#include <string>
#include <vector>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

#include <windows.h>
#include <winternl.h>

#include "Common.hpp"
#include "ErrorHandling.hpp"
#include "Privileges.hpp"
#include "CoreApi.hpp"
#include "Logging.hpp"
#include "SettingsManager.hpp"
#include "Console.hpp"
#include "DependencyManager.hpp"
#include "SmartFilter.hpp"
#include "SystemEssentials.hpp"
#include "ForensicMode.hpp"

namespace MigrationTool {

// Application constants
constexpr const wchar_t* APP_NAME = L"OpenWizz";
constexpr const wchar_t* APP_VERSION = L"2.3.0";
constexpr const wchar_t* APP_BUILD = L"Professional-Advanced";

/// <summary>
/// Main application class for OpenWizz CLI
/// </summary>
class OpenWizzApp {
public:
    OpenWizzApp();
    
    /// <summary>
    /// Initialize application components
    /// </summary>
    bool Initialize();
    
    /// <summary>
    /// Clean up and save settings before exit
    /// </summary>
    void Shutdown();
    
    /// <summary>
    /// Run application in interactive or command-line mode
    /// </summary>
    int Run(int argc, wchar_t* argv[]);

private:
    CoreApi m_coreApi;
    SettingsManager m_settings;
    bool m_initialized;

    // First Launch Detection
    bool IsFirstLaunch();
    void MarkFirstLaunchComplete();
    std::wstring GetFirstLaunchMarkerPath();

    // Interactive Mode
    int RunInteractive();
    void ShowMainMenu();
    void ShowSystemStatus();
    std::wstring GetWindowsVersion();

    // Profile Operations
    void ListProfiles();
    void ExportProfile();
    void ImportProfile();

    // System Features
    void ShowSystemDiagnostics();
    void CheckDependencies();
    void ShowSettings();

    // System Essentials Stubs
    void ExtractProductKeys();
    void ExportDrivers();
    void RepairAppXApps();
    void ExportAllEssentials();

    // Command Line
    int RunCommandLine(int argc, wchar_t* argv[]);
    void PrintHelp();

    // Advanced Features v2.3
    void ShowSmartFilterAnalyzer();
    void ShowSystemEssentials();
    void ShowDeadDiskRecovery();
};

} // namespace MigrationTool

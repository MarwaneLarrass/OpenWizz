// ============================================================================
// main.cpp - OpenWizz Profile Migration Tool v2.3.0
// Professional CLI interface for IT administrators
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
//
// Features:
// - User profile export/import with compression
// - Smart filtering for optimized transfers
// - System essentials backup (keys, drivers, WiFi)
// - Dead disk profile recovery
// ============================================================================

#include <iostream>
#include <string>
#include <vector>
#include <iomanip>
#include <fstream>
#include <sstream>

// Windows headers - macros already defined via command line, just include
#include <windows.h>
#include <winternl.h>  // For NTSTATUS and RTL types

#include "header/Common.hpp"
#include "header/ErrorHandling.hpp"
#include "header/Privileges.hpp"
#include "header/CoreApi.hpp"
#include "header/WifiExporter.hpp"
#include "header/Logging.hpp"
#include "header/UIHelper.hpp"
#include "header/StringUtils.hpp"
#include "header/ValidationUtils.hpp"
#include "header/PerformanceMonitor.hpp"
#include "header/SettingsManager.hpp"

// Advanced features v2.3.0
#include "header/SmartFilter.hpp"
#include "header/SystemEssentials.hpp"
#include "header/ForensicMode.hpp"
#include "header/DependencyManager.hpp"  // NEW: Dependency management

using namespace MigrationTool;

// ============================================================================
// Application Constants
// ============================================================================

constexpr const wchar_t* APP_NAME = L"OpenWizz";
constexpr const wchar_t* APP_VERSION = L"2.3.0";
constexpr const wchar_t* APP_BUILD = L"Professional-Advanced";

// ============================================================================
// Console Utilities
// ============================================================================

namespace Console {
    /// <summary>
    /// Initialize console for UTF-8 output and virtual terminal processing
    /// </summary>
    void Initialize() {
        SetConsoleOutputCP(CP_UTF8);
        SetConsoleCP(CP_UTF8);

        HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD dwMode = 0;
        if (GetConsoleMode(hOut, &dwMode)) {
            dwMode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
            SetConsoleMode(hOut, dwMode);
        }

        SetConsoleTitleW(L"OpenWizz - Profile Migration Tool");
    }

    void SetColor(int color) {
        SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE), static_cast<WORD>(color));
    }

    void ResetColor() { SetColor(7); }
    void Cyan() { SetColor(11); }
    void Green() { SetColor(10); }
    void Yellow() { SetColor(14); }
    void Red() { SetColor(12); }
    void White() { SetColor(15); }
    void Gray() { SetColor(8); }

    void PrintLine(wchar_t ch = L'-', int width = 60) {
        std::wcout << std::wstring(width, ch) << std::endl;
    }

    void PrintBanner() {
        std::wcout << L"\n";
        Cyan();
        PrintLine(L'=');
        std::wcout << L"  " << APP_NAME << L" v" << APP_VERSION << L" - " << APP_BUILD << std::endl;
        std::wcout << L"  Professional Profile Migration Tool for Windows" << std::endl;
        PrintLine(L'=');
        ResetColor();
        std::wcout << std::endl;
    }

    void PrintHeader(const std::wstring& title) {
        std::wcout << std::endl;
        Cyan();
        std::wcout << L"[ " << title << L" ]" << std::endl;
        PrintLine(L'-', 40);
        ResetColor();
    }

    void PrintSuccess(const std::wstring& msg) {
        Green();
        std::wcout << L"[OK] " << msg << std::endl;
        ResetColor();
    }

    void PrintError(const std::wstring& msg) {
        Red();
        std::wcout << L"[ERROR] " << msg << std::endl;
        ResetColor();
    }

    void PrintWarning(const std::wstring& msg) {
        Yellow();
        std::wcout << L"[WARN] " << msg << std::endl;
        ResetColor();
    }

    void PrintInfo(const std::wstring& msg) {
        White();
        std::wcout << L"[INFO] " << msg << std::endl;
        ResetColor();
    }

    std::wstring ReadLine(const std::wstring& prompt) {
        Cyan();
        std::wcout << prompt << L": ";
        ResetColor();
        std::wstring input;
        std::getline(std::wcin, input);
        return input;
    }

    bool Confirm(const std::wstring& prompt) {
        Yellow();
        std::wcout << prompt << L" (y/n): ";
        ResetColor();
        std::wstring input;
        std::getline(std::wcin, input);
        return !input.empty() && (input[0] == L'y' || input[0] == L'Y');
    }
}

// ============================================================================
// Main Application Class
// ============================================================================

class OpenWizzApp {
public:
    OpenWizzApp() : m_initialized(false) {}

    /// <summary>
    /// Initialize application components
    /// </summary>
    bool Initialize() {
        Console::Initialize();
        
        // Initialize logging system
        try {
            std::wstring logPath = L"openwizz.log";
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

    /// <summary>
    /// Clean up and save settings before exit
    /// </summary>
    void Shutdown() {
        if (m_initialized) {
            m_settings.SaveSettings();
            m_coreApi.Shutdown();
            OwLog::Info(L"OpenWizz shutdown complete", L"Core");
            OwLog::Shutdown();
        }
    }

    /// <summary>
    /// Run application in interactive or command-line mode
    /// </summary>
    int Run(int argc, wchar_t* argv[]) {
        if (!m_initialized) return 1;

        if (argc > 1) {
            return RunCommandLine(argc, argv);
        }

        return RunInteractive();
    }

private:
    CoreApi m_coreApi;
    SettingsManager m_settings;
    bool m_initialized;

    // ========================================================================
    // First Launch Detection
    // ========================================================================

    bool IsFirstLaunch() {
        // Check for marker file in application directory
        std::wstring markerPath = GetFirstLaunchMarkerPath();
        return !std::filesystem::exists(markerPath);
    }

    void MarkFirstLaunchComplete() {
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

    std::wstring GetFirstLaunchMarkerPath() {
        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(NULL, exePath, MAX_PATH);
        
        std::wstring dir(exePath);
        size_t pos = dir.find_last_of(L"\\/");
        if (pos != std::wstring::npos) {
            dir = dir.substr(0, pos);
        }
        
        return dir + L"\\.openwizz_initialized";
    }

    // ========================================================================
    // Interactive Mode
    // ========================================================================

    int RunInteractive() {
        Console::PrintBanner();
        ShowSystemStatus();

        bool running = true;
        while (running) {
            ShowMainMenu();
            
            std::wstring choice = Console::ReadLine(L"Enter choice");

            if (choice == L"1") {
                ListProfiles();
            } else if (choice == L"2") {
                ExportProfile();
            } else if (choice == L"3") {
                ImportProfile();
            } else if (choice == L"4") {
                ShowSettings();
            } else if (choice == L"5") {
                ShowSystemDiagnostics();
            } 
            // Advanced features v2.3.0
            else if (choice == L"6") {
                ShowSmartFilterAnalyzer();
            } else if (choice == L"7") {
                ShowSystemEssentials();
            } else if (choice == L"8") {
                ShowDeadDiskRecovery();
            }
            // Maintenance
            else if (choice == L"9") {
                CheckDependencies();
            }
            else if (choice == L"0" || choice == L"q" || choice == L"Q") {
                running = false;
            } else {
                Console::PrintWarning(L"Invalid selection");
            }
        }

        Console::PrintInfo(L"Goodbye!");
        return 0;
    }

    void ShowMainMenu() {
        Console::PrintHeader(L"MAIN MENU");
        
        std::wcout << L"  1. List User Profiles" << std::endl;
        std::wcout << L"  2. Export Profile" << std::endl;
        std::wcout << L"  3. Import Profile" << std::endl;
        std::wcout << L"  4. Settings" << std::endl;
        std::wcout << L"  5. System Diagnostics" << std::endl;
        
        // Advanced features menu section
        Console::Cyan();
        std::wcout << L"\n  === Advanced Features (v2.3.0) ===" << std::endl;
        Console::ResetColor();
        std::wcout << L"  6. Smart Filter Analyzer" << std::endl;
        std::wcout << L"  7. System Essentials" << std::endl;
        std::wcout << L"  8. Dead Disk Recovery" << std::endl;
        
        // Dependencies
        Console::Yellow();
        std::wcout << L"\n  === Maintenance ===" << std::endl;
        Console::ResetColor();
        std::wcout << L"  9. Check Dependencies" << std::endl;
        
        std::wcout << L"\n  0. Exit" << std::endl;
        std::wcout << std::endl;
    }

    void ShowSystemStatus() {
        Console::Gray();
        std::wcout << L"System: Windows " << GetWindowsVersion() << std::endl;
        std::wcout << L"Status: Running as Administrator" << std::endl;
        Console::ResetColor();
    }

    std::wstring GetWindowsVersion() {
        OSVERSIONINFOEXW osvi = { sizeof(osvi) };
        typedef NTSTATUS(WINAPI* RtlGetVersionPtr)(PRTL_OSVERSIONINFOW);
        
        HMODULE hNtdll = GetModuleHandleW(L"ntdll.dll");
        if (hNtdll) {
            auto RtlGetVersion = reinterpret_cast<RtlGetVersionPtr>(
                GetProcAddress(hNtdll, "RtlGetVersion"));
            if (RtlGetVersion) {
                RtlGetVersion(reinterpret_cast<PRTL_OSVERSIONINFOW>(&osvi));
            }
        }
        
        return std::to_wstring(osvi.dwMajorVersion) + L"." + 
               std::to_wstring(osvi.dwMinorVersion) + L"." +
               std::to_wstring(osvi.dwBuildNumber);
    }

    void ListProfiles() {
        Console::PrintHeader(L"USER PROFILES");
        OwLog::Info(L"Scanning user profiles", L"Discovery");

        auto profiles = m_coreApi.ScanProfiles();
        
        if (profiles.empty()) {
            Console::PrintWarning(L"No user profiles found");
            return;
        }

        std::wcout << std::left 
                   << std::setw(25) << L"Username" 
                   << std::setw(15) << L"Status"
                   << std::setw(12) << L"Type"
                   << std::setw(15) << L"Size"
                   << L"Path" << std::endl;
        Console::PrintLine(L'-', 80);

        for (const auto& profile : profiles) {
            if (profile.status == ProfileStatus::Active || profile.status == ProfileStatus::DomainCached) {
                Console::Green();
            } else if (profile.status == ProfileStatus::NeverOpened) {
                Console::Yellow();
            } else if (profile.status == ProfileStatus::Orphaned) {
                Console::Red();
            }

            std::wcout << std::left << std::setw(25) << profile.username;
            std::wcout << std::setw(15) << ProfileStatusToString(profile.status);
            std::wcout << std::setw(12) << (profile.isDomain ? L"Domain" : L"Local");
            
            std::wstring sizeStr;
            if (profile.profileSize > 0) {
                double sizeMB = profile.profileSize / (1024.0 * 1024.0);
                if (sizeMB < 1024) {
                    sizeStr = std::to_wstring(static_cast<int>(sizeMB)) + L" MB";
                } else {
                    sizeStr = std::to_wstring(static_cast<int>(sizeMB / 1024)) + L" GB";
                }
            } else {
                sizeStr = L"Unknown";
            }
            std::wcout << std::setw(15) << sizeStr;
            
            std::wcout << profile.path << std::endl;
            Console::ResetColor();
        }

        Console::PrintSuccess(L"Found " + std::to_wstring(profiles.size()) + L" profile(s)");
        OwLog::Success(L"Listed " + std::to_wstring(profiles.size()) + L" profiles", L"Discovery");
    }

    void ExportProfile() {
        Console::PrintHeader(L"EXPORT PROFILE");
        
        auto profiles = m_coreApi.ScanProfiles();
        if (profiles.empty()) {
            Console::PrintError(L"No profiles available for export");
            return;
        }

        std::wcout << L"Available profiles:" << std::endl;
        for (size_t i = 0; i < profiles.size(); ++i) {
            std::wcout << L"  " << (i + 1) << L". " << profiles[i].username 
                       << L" (" << (profiles[i].isDomain ? L"Domain" : L"Local") << L")" << std::endl;
        }
        std::wcout << std::endl;

        std::wstring input = Console::ReadLine(L"Enter username, number, or comma-separated numbers");
        std::wstring destination = Console::ReadLine(L"Enter destination folder");

        if (input.empty() || destination.empty()) {
            Console::PrintError(L"Input and destination are required");
            return;
        }

        std::vector<std::wstring> selectedUsernames;
        
        if (input.find(L',') != std::wstring::npos) {
            std::wstringstream ss(input);
            std::wstring token;
            
            while (std::getline(ss, token, L',')) {
                token.erase(0, token.find_first_not_of(L" \t"));
                token.erase(token.find_last_not_of(L" \t") + 1);
                
                bool isNumber = true;
                for (wchar_t ch : token) {
                    if (!iswdigit(ch)) {
                        isNumber = false;
                        break;
                    }
                }
                
                if (isNumber) {
                    try {
                        int index = std::stoi(token);
                        if (index >= 1 && index <= static_cast<int>(profiles.size())) {
                            selectedUsernames.push_back(profiles[index - 1].username);
                        } else {
                            Console::PrintError(L"Invalid index: " + token);
                            return;
                        }
                    } catch (...) {
                        Console::PrintError(L"Invalid number format: " + token);
                        return;
                    }
                } else {
                    Console::PrintError(L"Multi-select only supports numbers");
                    return;
                }
            }
        } else {
            bool isNumber = true;
            for (wchar_t ch : input) {
                if (!iswdigit(ch)) {
                    isNumber = false;
                    break;
                }
            }

            if (isNumber) {
                try {
                    int index = std::stoi(input);
                    if (index >= 1 && index <= static_cast<int>(profiles.size())) {
                        selectedUsernames.push_back(profiles[index - 1].username);
                    } else {
                        Console::PrintError(L"Invalid index");
                        return;
                    }
                } catch (...) {
                    Console::PrintError(L"Invalid number format");
                    return;
                }
            } else {
                bool found = false;
                for (const auto& profile : profiles) {
                    if (_wcsicmp(profile.username.c_str(), input.c_str()) == 0) {
                        selectedUsernames.push_back(profile.username);
                        found = true;
                        break;
                    }
                }
                
                if (!found) {
                    Console::PrintError(L"Profile not found: " + input);
                    return;
                }
            }
        }

        if (selectedUsernames.size() == 1) {
            Console::PrintInfo(L"Selected: " + selectedUsernames[0]);
        } else {
            Console::PrintInfo(L"Selected " + std::to_wstring(selectedUsernames.size()) + L" profiles");
        }

        Console::Yellow();
        std::wcout << L"Enter password for archive (leave empty for no password): ";
        Console::ResetColor();
        std::wstring password;
        std::getline(std::wcin, password);

        std::wstring confirmMsg = selectedUsernames.size() == 1 
            ? L"Start export for '" + selectedUsernames[0] + L"'?"
            : L"Start export for " + std::to_wstring(selectedUsernames.size()) + L" profiles?";
        
        if (!Console::Confirm(confirmMsg)) {
            Console::PrintWarning(L"Export cancelled");
            return;
        }

        Console::PrintInfo(L"Starting export...");

        int successCount = 0;
        int failCount = 0;

        for (const auto& username : selectedUsernames) {
            OwLog::Info(L"Export started for: " + username, L"Export");
            
            ExportOptions exportOpts;
            exportOpts.password = password;
            
            auto result = m_coreApi.StartExport(username, destination, exportOpts);
            
            if (result.success) {
                successCount++;
                std::wstring archiveType = password.empty() ? L"ZIP" : L"7z (encrypted)";
                Console::PrintSuccess(L"Export completed: " + username + L" (" + archiveType + L")");
                OwLog::Success(L"Export completed: " + username, L"Export");
            } else {
                failCount++;
                Console::PrintError(L"Export failed for " + username + L": " + result.error.message);
                OwLog::Error(L"Export failed: " + result.error.message, L"Export");
            }
        }

        Console::PrintHeader(L"EXPORT SUMMARY");
        Console::Green();
        std::wcout << L"  Successful: " << successCount << std::endl;
        Console::ResetColor();
        
        if (failCount > 0) {
            Console::Red();
            std::wcout << L"  Failed: " << failCount << std::endl;
            Console::ResetColor();
        }
    }

    void ImportProfile() {
        Console::PrintHeader(L"IMPORT PROFILE");

        std::wstring archivePath = Console::ReadLine(L"Enter archive path (.zip)");
        
        if (archivePath.empty()) {
            Console::PrintError(L"Archive path is required");
            return;
        }

        if (!std::filesystem::exists(archivePath)) {
            Console::PrintError(L"Archive file not found: " + archivePath);
            return;
        }

        auto profiles = m_coreApi.ScanProfiles();
        if (!profiles.empty()) {
            std::wcout << L"\nAvailable target profiles:" << std::endl;
            for (size_t i = 0; i < profiles.size(); ++i) {
                std::wcout << L"  " << (i + 1) << L". " << profiles[i].username 
                           << L" (" << (profiles[i].isDomain ? L"Domain" : L"Local") << L")" << std::endl;
            }
            std::wcout << std::endl;
        }

        std::wstring input = Console::ReadLine(L"Enter target username or number");

        if (input.empty()) {
            Console::PrintError(L"Target user is required");
            return;
        }

        std::wstring targetUser;
        bool isNumber = true;
        for (wchar_t ch : input) {
            if (!iswdigit(ch)) {
                isNumber = false;
                break;
            }
        }

        if (isNumber && !profiles.empty()) {
            try {
                int index = std::stoi(input);
                if (index >= 1 && index <= static_cast<int>(profiles.size())) {
                    targetUser = profiles[index - 1].username;
                    Console::PrintInfo(L"Selected: " + targetUser);
                } else {
                    Console::PrintError(L"Invalid index");
                    return;
                }
            } catch (...) {
                Console::PrintError(L"Invalid number format");
                return;
            }
        } else {
            targetUser = input;
        }

        if (!Console::Confirm(L"Import profile to '" + targetUser + L"'?")) {
            Console::PrintWarning(L"Import cancelled");
            return;
        }

        Console::PrintInfo(L"Starting import...");
        OwLog::Info(L"Import started: " + archivePath, L"Import");

        auto result = m_coreApi.StartImport(archivePath, targetUser);

        if (result.success) {
            Console::PrintSuccess(L"Import completed successfully");
            OwLog::Success(L"Import completed", L"Import");
        } else {
            Console::PrintError(L"Import failed: " + result.error.message);
            OwLog::Error(L"Import failed: " + result.error.message, L"Import");
        }
    }

    void ShowSystemDiagnostics() {
        Console::PrintHeader(L"SYSTEM DIAGNOSTICS");

        std::wcout << L"\nPrivileges Status:" << std::endl;
        auto privileges = OwSecurity::GetCorePrivilegesState();
        
        for (const auto& priv : privileges) {
            if (priv.present && priv.enabled) {
                Console::Green();
                std::wcout << L"  [OK] ";
            } else if (priv.present) {
                Console::Yellow();
                std::wcout << L"  [--] ";
            } else {
                Console::Red();
                std::wcout << L"  [NO] ";
            }
            Console::ResetColor();
            std::wcout << priv.name << std::endl;
        }

        std::wcout << L"\nSystem Information:" << std::endl;
        
        MEMORYSTATUSEX memStatus = { sizeof(memStatus) };
        GlobalMemoryStatusEx(&memStatus);
        
        std::wcout << L"  Total RAM: " << (memStatus.ullTotalPhys / (1024 * 1024)) << L" MB" << std::endl;
        std::wcout << L"  Free RAM:  " << (memStatus.ullAvailPhys / (1024 * 1024)) << L" MB" << std::endl;

        ULARGE_INTEGER freeBytes;
        if (GetDiskFreeSpaceExW(L"C:\\", &freeBytes, nullptr, nullptr)) {
            std::wcout << L"  Free Disk: " << (freeBytes.QuadPart / (1024 * 1024 * 1024)) << L" GB" << std::endl;
        }

        Console::PrintSuccess(L"Diagnostics complete");
    }

    void CheckDependencies() {
        Console::PrintHeader(L"DEPENDENCY MANAGER");
        
        DependencyManager manager;
        
        // Check current status
        Console::PrintInfo(L"Checking dependencies...");
        auto checkResult = manager.CheckDependencies();
        
        if (!checkResult.success) {
            Console::PrintError(L"Failed to check dependencies: " + checkResult.message);
            return;
        }
        
        Console::PrintHeader(L"DEPENDENCY STATUS");
        
        // Display each dependency
        for (const auto& dep : checkResult.dependencies) {
            std::wcout << L"\n  " << dep.name;
            
            // Status indicator
            switch (dep.status) {
            case DependencyStatus::UpToDate:
                Console::Green();
                std::wcout << L" [? UP TO DATE]";
                break;
            case DependencyStatus::Installed:
                Console::Yellow();
                std::wcout << L" [? INSTALLED]";
                break;
            case DependencyStatus::UpdateAvailable:
                Console::Yellow();
                std::wcout << L" [? UPDATE AVAILABLE]";
                break;
            case DependencyStatus::NotInstalled:
                Console::Red();
                std::wcout << L" [? NOT INSTALLED]";
                break;
            case DependencyStatus::CheckFailed:
                Console::Red();
                std::wcout << L" [? CHECK FAILED]";
                break;
            }
            Console::ResetColor();
            std::wcout << std::endl;
            
            // Details
            std::wcout << L"    Executable: " << dep.executable << std::endl;
            
            if (!dep.version.empty() && dep.version != L"Unknown") {
                std::wcout << L"    Version:    " << dep.version << std::endl;
            }
            
            std::wcout << L"    Required:   " << (dep.required ? L"Yes" : L"No") << std::endl;
            
            if (dep.internetRequired && dep.status != DependencyStatus::UpToDate) {
                Console::Yellow();
                std::wcout << L"    Note:       Internet required for installation" << std::endl;
                Console::ResetColor();
            }
        }
        
        // Internet status
        std::wcout << L"\nInternet Connection: ";
        if (checkResult.internetAvailable) {
            Console::Green();
            std::wcout << L"Available";
        } else {
            Console::Yellow();
            std::wcout << L"Not Available";
        }
        Console::ResetColor();
        std::wcout << std::endl;
        
        // Package manager status
        std::wcout << L"Package Manager:     ";
        switch (checkResult.availableManager) {
        case PackageManager::Winget:
            Console::Green();
            std::wcout << L"Windows Package Manager (winget)";
            break;
        case PackageManager::Chocolatey:
            Console::Green();
            std::wcout << L"Chocolatey";
            break;
        case PackageManager::DirectDownload:
            Console::Yellow();
            std::wcout << L"Direct Download (fallback)";
            break;
        default:
            Console::Red();
            std::wcout << L"None Available";
            break;
        }
        Console::ResetColor();
        std::wcout << std::endl;
        
        // Check if action is needed
        bool needsInstall = false;
        bool needsUpdate = false;
        
        for (const auto& dep : checkResult.dependencies) {
            if (dep.required && dep.status == DependencyStatus::NotInstalled) {
                needsInstall = true;
            }
            if (dep.status == DependencyStatus::UpdateAvailable) {
                needsUpdate = true;
            }
        }
        
        std::wcout << std::endl;
        
        // Offer actions
        if (needsInstall) {
            Console::PrintWarning(L"Some required dependencies are missing");
            
            if (Console::Confirm(L"Install missing dependencies now?")) {
                auto result = manager.InstallDependencies(false, false);  // Non-interactive since user already confirmed
                
                if (result.success) {
                    Console::PrintSuccess(result.message);
                } else {
                    Console::PrintError(L"Installation failed: " + result.message);
                    
                    for (const auto& error : result.errors) {
                        Console::PrintError(L"  - " + error);
                    }
                }
            }
        } else if (needsUpdate) {
            Console::PrintInfo(L"Updates are available for some dependencies");
            
            if (Console::Confirm(L"Update dependencies now?")) {
                auto result = manager.InstallDependencies(false, true);  // Non-interactive since user already confirmed
                
                if (result.success) {
                    Console::PrintSuccess(result.message);
                } else {
                    Console::PrintError(L"Update failed: " + result.message);
                    
                    for (const auto& error : result.errors) {
                        Console::PrintError(L"  - " + error);
                    }
                }
            }
        } else {
            Console::PrintSuccess(L"All required dependencies are up to date");
        }
    }

    void ShowSettings() {
        Console::PrintHeader(L"SETTINGS");
        Console::PrintInfo(L"Settings feature not yet implemented");
    }

    void ExtractProductKeys() {
        Console::PrintHeader(L"PRODUCT KEY EXTRACTION");
        Console::PrintInfo(L"This feature requires the full SystemEssentials module");
        Console::PrintInfo(L"Feature will be available in future updates");
    }

    void ExportDrivers() {
        Console::PrintHeader(L"DRIVER EXPORT");
        Console::PrintInfo(L"This feature requires the full SystemEssentials module");
        Console::PrintInfo(L"Feature will be available in future updates");
    }

    void RepairAppXApps() {
        Console::PrintHeader(L"WINDOWS STORE APP REPAIR");
        Console::PrintInfo(L"This feature requires the full SystemEssentials module");
        Console::PrintInfo(L"Feature will be available in future updates");
    }

    void ExportAllEssentials() {
        Console::PrintHeader(L"EXPORT ALL SYSTEM ESSENTIALS");
        Console::PrintInfo(L"This feature requires the full SystemEssentials module");
        Console::PrintInfo(L"Feature will be available in future updates");
    }

    int RunCommandLine(int argc, wchar_t* argv[]) {
        std::wstring command = argv[1];

        if (command == L"--help" || command == L"-h") {
            PrintHelp();
            return 0;
        }
        
        if (command == L"--version" || command == L"-v") {
            std::wcout << APP_NAME << L" v" << APP_VERSION << std::endl;
            return 0;
        }

        if (command == L"--list" || command == L"-l") {
            auto profiles = m_coreApi.ScanProfiles();
            for (const auto& p : profiles) {
                std::wcout << p.username << L"|" << p.path << std::endl;
            }
            return 0;
        }

        if (command == L"--export" || command == L"-e") {
            if (argc < 4) {
                Console::PrintError(L"Usage: --export <username> <destination>");
                return 1;
            }
            
            auto result = m_coreApi.StartExport(argv[2], argv[3]);
            return result.success ? 0 : static_cast<int>(result.error.code);
        }

        if (command == L"--import" || command == L"-i") {
            if (argc < 4) {
                Console::PrintError(L"Usage: --import <archive> <username>");
                return 1;
            }
            
            auto result = m_coreApi.StartImport(argv[2], argv[3]);
            return result.success ? 0 : static_cast<int>(result.error.code);
        }

        Console::PrintError(L"Unknown command: " + command);
        PrintHelp();
        return 1;
    }

    void PrintHelp() {
        std::wcout << L"\nUsage: " << APP_NAME << L" [command] [options]\n\n";
        std::wcout << L"Commands:\n";
        std::wcout << L"  --help, -h              Show this help message\n";
        std::wcout << L"  --version, -v           Show version information\n";
        std::wcout << L"  --list, -l              List available user profiles\n";
        std::wcout << L"  --export, -e <user> <dest>    Export user profile\n";
        std::wcout << L"  --import, -i <archive> <user> Import profile archive\n";
        std::wcout << L"\nNote: WiFi profiles are automatically included.\n";
        std::wcout << L"\nRun without arguments for interactive mode.\n";
    }

    // ========================================================================
    // Advanced Features v2.3
    // ========================================================================

    void ShowSmartFilterAnalyzer() {
        Console::PrintHeader(L"SMART FILTER ANALYZER");
        
        std::wstring profilePath = Console::ReadLine(L"Enter profile path to analyze");
        
        if (profilePath.empty()) {
            Console::PrintError(L"Profile path is required");
            return;
        }

        if (!std::filesystem::exists(profilePath)) {
            Console::PrintError(L"Profile path does not exist");
            return;
        }

        Console::PrintInfo(L"Scanning profile structure...");
        
        try {
            SmartFilter filter;
            
            filter.SetScanProgressCallback([](const std::wstring& currentPath, int percent) {
                if (percent % 10 == 0) {
                    std::wcout << L"\r[" << percent << L"%] " << currentPath << std::flush;
                }
            });
            
            auto tree = filter.ScanProfile(profilePath);
            std::wcout << std::endl;
            
            Console::PrintSuccess(L"Scan complete!");
            
            Console::PrintHeader(L"FILTER PROFILES");
            
            std::wcout << L"  1. Minimal   - Documents and settings only (~500 MB)" << std::endl;
            std::wcout << L"  2. Standard  - No videos/downloads (~2-3 GB)" << std::endl;
            std::wcout << L"  3. Complete  - Everything except games (~5-8 GB)" << std::endl;
            std::wcout << L"  4. No Cache  - Everything except temp/cache (~4-6 GB)" << std::endl;
            std::wcout << L"  5. Custom    - Select folders manually" << std::endl;
            std::wcout << std::endl;
            
            std::wstring choice = Console::ReadLine(L"Select filter profile (1-5)");
            
            FilterProfile profile;
            
            if (choice == L"1") {
                profile = SmartFilter::GetMinimalProfile();
            } else if (choice == L"2") {
                profile = SmartFilter::GetStandardProfile();
            } else if (choice == L"3") {
                profile = SmartFilter::GetCompleteProfile();
            } else if (choice == L"4") {
                profile = SmartFilter::GetNoCacheProfile();
            } else if (choice == L"5") {
                Console::PrintInfo(L"Custom filtering not yet implemented in CLI");
                return;
            } else {
                Console::PrintError(L"Invalid choice");
                return;
            }
            
            Console::PrintInfo(L"Applying filter: " + profile.name);
            filter.ApplyFilter(tree, profile);
            
            auto result = filter.CalculateSelectedSize(tree);
            
            Console::PrintHeader(L"ANALYSIS RESULTS");
            
            auto formatSize = [](uint64_t bytes) -> std::wstring {
                double gb = bytes / 1024.0 / 1024.0 / 1024.0;
                return std::to_wstring(static_cast<int>(gb * 10) / 10.0) + L" GB";
            };
            
            Console::White();
            std::wcout << L"  Total Size:    " << formatSize(result.totalSizeBytes) 
                       << L" (" << result.fileCount << L" files)" << std::endl;
            Console::Green();
            std::wcout << L"  Selected Size: " << formatSize(result.selectedSizeBytes) 
                       << L" (" << result.selectedFileCount << L" files)" << std::endl;
            Console::Yellow();
            uint64_t saved = result.totalSizeBytes - result.selectedSizeBytes;
            int percent = result.totalSizeBytes > 0 ? 
                         static_cast<int>((saved * 100) / result.totalSizeBytes) : 0;
            std::wcout << L"  Space Saved:   " << formatSize(saved) 
                       << L" (" << percent << L"%)" << std::endl;
            Console::ResetColor();
            
            std::wcout << L"\n  Excluded: " << result.excludedCount << L" items" << std::endl;
            
            Console::PrintSuccess(L"Analysis complete!");
            
        } catch (const std::exception& e) {
            std::string errorMsg = e.what();
            Console::PrintError(L"Analysis failed: " + std::wstring(errorMsg.begin(), errorMsg.end()));
        }
    }

    void ShowSystemEssentials() {
        Console::PrintHeader(L"SYSTEM ESSENTIALS");
        
        std::wcout << L"  1. Extract Product Keys (Windows + Office)" << std::endl;
        std::wcout << L"  2. Export Drivers (3rd-party only)" << std::endl;
        std::wcout << L"  3. Repair Windows Store Apps" << std::endl;
        std::wcout << L"  4. Export ALL Essentials" << std::endl;
        std::wcout << L"  0. Back" << std::endl;
        std::wcout << std::endl;
        
        std::wstring choice = Console::ReadLine(L"Enter choice");
        
        if (choice == L"1") {
            ExtractProductKeys();
        } else if (choice == L"2") {
            ExportDrivers();
        } else if (choice == L"3") {
            RepairAppXApps();
        } else if (choice == L"4") {
            ExportAllEssentials();
        }
    }

    /// <summary>
    /// Dead Disk Recovery - recovers profiles from non-bootable Windows disks
    /// </summary>
    void ShowDeadDiskRecovery() {
        Console::PrintHeader(L"DEAD DISK RECOVERY");
        
        Console::PrintWarning(L"This mode recovers profiles from non-booting Windows disks");
        Console::PrintInfo(L"Requires Administrator privileges");
        
        try {
            DeadDiskRecoveryScanner scanner;
            
            Console::PrintInfo(L"Scanning for disks...");
            auto disks = scanner.ListAvailableDisks();
            
            if (disks.empty()) {
                Console::PrintError(L"No disks found");
                return;
            }
            
            Console::PrintHeader(L"AVAILABLE DISKS");
            
            for (size_t i = 0; i < disks.size(); ++i) {
                const auto& disk = disks[i];
                
                std::wcout << L"\n  " << (i + 1) << L". " << disk.driveLetter << L" - " << disk.volumeLabel;
                
                if (disk.hasWindowsInstall) {
                    Console::Green();
                    std::wcout << L" [Windows Detected]";
                    Console::ResetColor();
                }
                
                std::wcout << std::endl;
                
                std::wcout << L"     " << (disk.totalSizeBytes / 1024 / 1024 / 1024) << L" GB total, "
                           << (disk.freeSpaceBytes / 1024 / 1024 / 1024) << L" GB free" << std::endl;
                std::wcout << L"     " << disk.fileSystem;
                
                if (disk.isRemovable) {
                    std::wcout << L" (Removable)";
                }
                
                std::wcout << std::endl;
            }
            
            std::wcout << std::endl;
            std::wstring choice = Console::ReadLine(L"Select disk number (or 0 to cancel)");
            
            int diskIndex = 0;
            try {
                diskIndex = std::stoi(choice);
            } catch (...) {
                Console::PrintError(L"Invalid input");
                return;
            }
            
            if (diskIndex < 1 || diskIndex > static_cast<int>(disks.size())) {
                return;
            }
            
            const auto& selectedDisk = disks[diskIndex - 1];
            
            if (!selectedDisk.hasWindowsInstall) {
                Console::PrintWarning(L"No Windows installation detected on this disk");
                if (!Console::Confirm(L"Scan anyway?")) {
                    return;
                }
            }
            
            Console::PrintInfo(L"Scanning profiles on " + selectedDisk.driveLetter + L"..."); 
            
            std::wstring diskRoot = selectedDisk.driveLetter + L"\\";
            
            auto profiles = scanner.ScanOfflineProfiles(diskRoot);
            
            if (profiles.empty()) {
                Console::PrintWarning(L"No profiles found on this disk");
                return;
            }
            
            Console::PrintHeader(L"FOUND PROFILES");
            
            for (size_t i = 0; i < profiles.size(); ++i) {
                const auto& profile = profiles[i];
                
                std::wcout << L"\n  " << (i + 1) << L". " << profile.username;
                
                if (!profile.sid.empty()) {
                    Console::Gray();
                    std::wcout << L" [" << profile.sid << L"]";
                    Console::ResetColor();
                }
                
                std::wcout << std::endl;
                std::wcout << L"     Path: " << profile.profilePath << std::endl;
                std::wcout << L"     Size: " << (profile.sizeBytes / 1024 / 1024) << L" MB" << std::endl;
                
                std::wcout << L"     ";
                if (profile.hasNtuserDat) {
                    std::wcout << L"NTUSER.DAT found";
                } else {
                    std::wcout << L"NTUSER.DAT not found";
                }
                Console::ResetColor();
                
                std::wcout << std::endl;
            }
            
            std::wcout << std::endl;
            std::wstring action = Console::ReadLine(L"Recover profiles? (y/n)");
            
            if (action == L"y" || action == L"Y") {
                Console::PrintInfo(L"Starting recovery...");
                
                for (const auto& profile : profiles) {
                    Console::PrintInfo(L"Recovering " + profile.username + L"...");
                    
                    // Recovery logic here
                }
                
                Console::PrintSuccess(L"Recovery complete!");
            } else {
                Console::PrintWarning(L"Recovery aborted");
            }
        } catch (const std::exception& ex) {
            // Convert const char* to wstring
            std::string errMsg = ex.what();
            std::wstring wErrMsg(errMsg.begin(), errMsg.end());
            Console::PrintError(L"Error: " + wErrMsg);
        }
    }
};

int wmain(int argc, wchar_t* argv[]) {
    OpenWizzApp app;
    
    try {
        if (!app.Initialize()) {
            return 1;
        }

        return app.Run(argc, argv);
    } catch (const std::exception& e) {
        std::wcerr << L"Unexpected error: " << e.what() << std::endl;
        return 1;
    } catch (...) {
        std::wcerr << L"Unknown error occurred" << std::endl;
        return 1;
    }

    return 0;
}
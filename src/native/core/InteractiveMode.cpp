// ============================================================================
// InteractiveMode.cpp - Interactive CLI mode and profile operations
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
// ============================================================================

#include "../include/OpenWizzApp.hpp"

namespace MigrationTool {

int OpenWizzApp::RunInteractive() {
    Console::PrintBanner(APP_NAME, APP_VERSION, APP_BUILD);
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

void OpenWizzApp::ShowMainMenu() {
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

void OpenWizzApp::ShowSystemStatus() {
    Console::Gray();
    std::wcout << L"System: Windows " << GetWindowsVersion() << std::endl;
    std::wcout << L"Status: Running as Administrator" << std::endl;
    Console::ResetColor();
}

std::wstring OpenWizzApp::GetWindowsVersion() {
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

void OpenWizzApp::ListProfiles() {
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

void OpenWizzApp::ExportProfile() {
    Console::PrintHeader(L"EXPORT PROFILE");
    
    auto profiles = m_coreApi.ScanProfiles();
    if (profiles.empty()) {
        Console::PrintError(L"No profiles available for export");
        OwLog::Warn(L"Export cancelled - no profiles found", L"Export");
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
        OwLog::Warn(L"Export cancelled - missing input", L"Export");
        return;
    }
    
    // Validate destination path
    try {
        std::filesystem::path destPath(destination);
        if (!std::filesystem::exists(destPath)) {
            if (!Console::Confirm(L"Destination directory does not exist. Create it?")) {
                Console::PrintWarning(L"Export cancelled");
                return;
            }
            
            try {
                std::filesystem::create_directories(destPath);
                Console::PrintSuccess(L"Created destination directory");
            } catch (const std::filesystem::filesystem_error& e) {
                Console::PrintError(L"Failed to create directory: " + 
                                  std::wstring(e.what(), e.what() + strlen(e.what())));
                return;
            }
        }
        
        // Check if directory is writable
        std::wstring testFile = destPath.wstring() + L"\\.openwizz_test";
        try {
            std::wofstream test(testFile);
            if (!test) {
                Console::PrintError(L"Destination directory is not writable");
                return;
            }
            test.close();
            std::filesystem::remove(testFile);
        } catch (...) {
            Console::PrintError(L"Cannot write to destination directory");
            return;
        }
        
    } catch (const std::exception& e) {
        Console::PrintError(L"Invalid destination path: " + 
                          std::wstring(e.what(), e.what() + strlen(e.what())));
        return;
    }

    std::vector<std::wstring> selectedUsernames;
    
    if (input.find(L',') != std::wstring::npos) {
        std::wstringstream ss(input);
        std::wstring token;
        
        while (std::getline(ss, token, L',')) {
            token.erase(0, token.find_first_not_of(L" \t"));
            token.erase(token.find_last_not_of(L" \t") + 1);
            
            if (token.empty()) continue;
            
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
                        Console::PrintError(L"Invalid index: " + token + L" (valid range: 1-" + 
                                          std::to_wstring(profiles.size()) + L")");
                        return;
                    }
                } catch (const std::exception& e) {
                    Console::PrintError(L"Invalid number format: " + token);
                    OwLog::Error(L"Number parse error: " + 
                               std::wstring(e.what(), e.what() + strlen(e.what())), L"Export");
                    return;
                }
            } else {
                Console::PrintError(L"Multi-select only supports numbers, not usernames");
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
                    Console::PrintError(L"Invalid index (valid range: 1-" + 
                                      std::to_wstring(profiles.size()) + L")");
                    return;
                }
            } catch (const std::exception& e) {
                Console::PrintError(L"Invalid number format");
                OwLog::Error(L"Number parse error: " + 
                           std::wstring(e.what(), e.what() + strlen(e.what())), L"Export");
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
                Console::PrintInfo(L"Available profiles are listed above");
                return;
            }
        }
    }
    
    if (selectedUsernames.empty()) {
        Console::PrintError(L"No profiles selected");
        return;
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
        Console::PrintWarning(L"Export cancelled by user");
        OwLog::Info(L"Export cancelled by user", L"Export");
        return;
    }

    Console::PrintInfo(L"Starting export...");
    OwLog::Info(L"Exporting " + std::to_wstring(selectedUsernames.size()) + L" profile(s)", L"Export");

    int successCount = 0;
    int failCount = 0;

    for (const auto& username : selectedUsernames) {
        OwLog::Info(L"Export started for: " + username, L"Export");
        
        try {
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
                Console::PrintError(L"Export failed for " + username);
                
                if (!result.error.message.empty()) {
                    Console::PrintError(L"  Reason: " + result.error.message);
                }
                
                ErrorHandling::LogError(result.error);
                
                if (selectedUsernames.size() > 1) {
                    if (!Console::Confirm(L"Continue with remaining profiles?")) {
                        Console::PrintWarning(L"Export batch cancelled");
                        break;
                    }
                }
            }
        } catch (const std::exception& e) {
            failCount++;
            Console::PrintError(L"Export exception for " + username + L": " + 
                              std::wstring(e.what(), e.what() + strlen(e.what())));
            OwLog::Error(L"Export exception: " + username, L"Export");
            
            if (selectedUsernames.size() > 1) {
                if (!Console::Confirm(L"Continue with remaining profiles?")) {
                    break;
                }
            }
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
    
    OwLog::Info(L"Export summary: " + std::to_wstring(successCount) + L" succeeded, " + 
                std::to_wstring(failCount) + L" failed", L"Export");
}

void OpenWizzApp::ImportProfile() {
    Console::PrintHeader(L"IMPORT PROFILE");

    std::wstring archivePath = Console::ReadLine(L"Enter archive path (.zip or .7z)");
    
    if (archivePath.empty()) {
        Console::PrintError(L"Archive path is required");
        OwLog::Warn(L"Import cancelled - no path provided", L"Import");
        return;
    }
    
    // Validate archive path
    try {
        if (!std::filesystem::exists(archivePath)) {
            Console::PrintError(L"Archive file not found: " + archivePath);
            OwLog::Error(L"Archive not found: " + archivePath, L"Import");
            return;
        }
        
        // Check file extension
        std::filesystem::path path(archivePath);
        std::wstring ext = path.extension().wstring();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
        
        if (ext != L".zip" && ext != L".7z") {
            Console::PrintWarning(L"Warning: Expected .zip or .7z archive");
            if (!Console::Confirm(L"Continue anyway?")) {
                Console::PrintWarning(L"Import cancelled");
                return;
            }
        }
        
        // Check file size
        auto fileSize = std::filesystem::file_size(archivePath);
        if (fileSize == 0) {
            Console::PrintError(L"Archive file is empty");
            return;
        }
        
        double sizeMB = fileSize / (1024.0 * 1024.0);
        Console::PrintInfo(L"Archive size: " + std::to_wstring(static_cast<int>(sizeMB)) + L" MB");
        
    } catch (const std::filesystem::filesystem_error& e) {
        Console::PrintError(L"Filesystem error: " + 
                          std::wstring(e.what(), e.what() + strlen(e.what())));
        return;
    } catch (const std::exception& e) {
        Console::PrintError(L"Error validating archive: " + 
                          std::wstring(e.what(), e.what() + strlen(e.what())));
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
        OwLog::Warn(L"Import cancelled - no target user", L"Import");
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
                Console::PrintError(L"Invalid index (valid range: 1-" + 
                                  std::to_wstring(profiles.size()) + L")");
                return;
            }
        } catch (const std::exception& e) {
            Console::PrintError(L"Invalid number format");
            OwLog::Error(L"Number parse error: " + 
                       std::wstring(e.what(), e.what() + strlen(e.what())), L"Import");
            return;
        }
    } else {
        targetUser = input;
        
        // Verify username is valid
        if (targetUser.find_first_of(L"\\/:*?\"<>|") != std::wstring::npos) {
            Console::PrintError(L"Invalid username - contains illegal characters");
            return;
        }
    }
    
    // Warning about overwriting
    Console::PrintWarning(L"WARNING: This will overwrite existing profile data!");
    Console::PrintInfo(L"Target user: " + targetUser);
    Console::PrintInfo(L"Archive: " + archivePath);

    if (!Console::Confirm(L"\nProceed with import?")) {
        Console::PrintWarning(L"Import cancelled by user");
        OwLog::Info(L"Import cancelled by user", L"Import");
        return;
    }

    Console::PrintInfo(L"Starting import...");
    Console::PrintInfo(L"This may take several minutes depending on profile size");
    OwLog::Info(L"Import started: " + archivePath + L" -> " + targetUser, L"Import");

    try {
        auto result = m_coreApi.StartImport(archivePath, targetUser);

        if (result.success) {
            Console::PrintSuccess(L"Import completed successfully");
            Console::PrintInfo(L"Target user: " + targetUser);
            
            if (!result.additionalInfo.empty()) {
                Console::PrintInfo(result.additionalInfo);
            }
            
            OwLog::Success(L"Import completed for: " + targetUser, L"Import");
        } else {
            Console::PrintError(L"Import failed");
            
            if (!result.error.message.empty()) {
                Console::PrintError(L"Reason: " + result.error.message);
            }
            
            ErrorHandling::DisplayError(result.error);
        }
    } catch (const std::filesystem::filesystem_error& e) {
        Console::PrintError(L"Filesystem error during import: " + 
                          std::wstring(e.what(), e.what() + strlen(e.what())));
        OwLog::Error(L"Import filesystem error", L"Import");
    } catch (const std::exception& e) {
        Console::PrintError(L"Import exception: " + 
                          std::wstring(e.what(), e.what() + strlen(e.what())));
        OwLog::Error(L"Import exception", L"Import");
    }
}

void OpenWizzApp::ShowSettings() {
    Console::PrintHeader(L"SETTINGS");
    Console::PrintInfo(L"Settings feature not yet implemented");
}

void OpenWizzApp::ExtractProductKeys() {
    Console::PrintHeader(L"PRODUCT KEY EXTRACTION");
    Console::PrintInfo(L"This feature requires the full SystemEssentials module");
    Console::PrintInfo(L"Feature will be available in future updates");
}

void OpenWizzApp::ExportDrivers() {
    Console::PrintHeader(L"DRIVER EXPORT");
    Console::PrintInfo(L"This feature requires the full SystemEssentials module");
    Console::PrintInfo(L"Feature will be available in future updates");
}

void OpenWizzApp::RepairAppXApps() {
    Console::PrintHeader(L"WINDOWS STORE APP REPAIR");
    Console::PrintInfo(L"This feature requires the full SystemEssentials module");
    Console::PrintInfo(L"Feature will be available in future updates");
}

void OpenWizzApp::ExportAllEssentials() {
    Console::PrintHeader(L"EXPORT ALL SYSTEM ESSENTIALS");
    Console::PrintInfo(L"This feature requires the full SystemEssentials module");
    Console::PrintInfo(L"Feature will be available in future updates");
}

} // namespace MigrationTool

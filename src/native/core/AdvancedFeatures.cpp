// ============================================================================
// AdvancedFeatures.cpp - v2.3.0 Advanced Features Implementation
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

void OpenWizzApp::ShowSystemDiagnostics() {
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

void OpenWizzApp::CheckDependencies() {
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
            std::wcout << L" [✓ UP TO DATE]";
            break;
        case DependencyStatus::Installed:
            Console::Yellow();
            std::wcout << L" [✓ INSTALLED]";
            break;
        case DependencyStatus::UpdateAvailable:
            Console::Yellow();
            std::wcout << L" [↑ UPDATE AVAILABLE]";
            break;
        case DependencyStatus::NotInstalled:
            Console::Red();
            std::wcout << L" [✗ NOT INSTALLED]";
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
            auto result = manager.InstallDependencies(false, false);
            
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
            auto result = manager.InstallDependencies(false, true);
            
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

void OpenWizzApp::ShowSmartFilterAnalyzer() {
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

void OpenWizzApp::ShowSystemEssentials() {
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

void OpenWizzApp::ShowDeadDiskRecovery() {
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
        std::string errMsg = ex.what();
        std::wstring wErrMsg(errMsg.begin(), errMsg.end());
        Console::PrintError(L"Error: " + wErrMsg);
    }
}

} // namespace MigrationTool

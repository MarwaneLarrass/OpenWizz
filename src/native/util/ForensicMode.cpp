// ============================================================================
// ForensicMode.cpp - Dead Disk Recovery Implementation
// OpenWizz Profile Migration Tool v2.3.0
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
// This module implements profile recovery from non-bootable Windows disks.
// Key features:
// - Disk detection and Windows installation validation
// - Offline registry hive loading for accurate profile enumeration
// - User profile extraction with registry and WiFi data
// ============================================================================

#include "../include/ForensicMode.hpp"
#include "../include/Logging.hpp"
#include "../include/Compression.hpp"
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace MigrationTool {

// ============================================================================
// Constructor and Progress Callback
// ============================================================================

DeadDiskRecoveryScanner::DeadDiskRecoveryScanner() : m_progressCallback(nullptr) {}

void DeadDiskRecoveryScanner::SetProgressCallback(ProgressCallback callback) {
    m_progressCallback = callback;
}

void DeadDiskRecoveryScanner::ReportProgress(const std::wstring& status, int percent) {
    if (m_progressCallback) {
        m_progressCallback(status, percent);
    }
    OwLog::Info(L"[" + std::to_wstring(percent) + L"%] " + status, L"DeadDiskRecovery");
}

// ============================================================================
// Disk Detection Methods
// ============================================================================

std::vector<DiskInfo> DeadDiskRecoveryScanner::ListAvailableDisks() {
    std::vector<DiskInfo> disks;
    
    OwLog::Info(L"Scanning for available disks", L"DeadDiskRecovery");
    
    DWORD drivesMask = GetLogicalDrives();
    
    for (wchar_t letter = L'A'; letter <= L'Z'; letter++) {
        if (drivesMask & (1 << (letter - L'A'))) {
            std::wstring driveLetter = std::wstring(1, letter) + L":";
            
            UINT driveType = GetDriveTypeW((driveLetter + L"\\").c_str());
            
            // Include fixed drives and removable drives (USB)
            if (driveType == DRIVE_FIXED || driveType == DRIVE_REMOVABLE) {
                DiskInfo info = GetDiskInfo(driveLetter);
                
                // Check for Windows installation
                info.hasWindowsInstall = ValidateWindowsInstallation(driveLetter + L"\\");
                
                disks.push_back(info);
                
                OwLog::Debug(L"Found disk: " + driveLetter + L" (" + info.volumeLabel + L")" +
                           (info.hasWindowsInstall ? L" [Windows detected]" : L""), L"DeadDiskRecovery");
            }
        }
    }
    
    return disks;
}

DiskInfo DeadDiskRecoveryScanner::GetDiskInfo(const std::wstring& driveLetter) {
    DiskInfo info;
    info.driveLetter = driveLetter;
    
    std::wstring rootPath = driveLetter + L"\\";
    
    // Get volume information
    wchar_t volumeName[MAX_PATH] = {0};
    wchar_t fileSystem[MAX_PATH] = {0};
    DWORD serialNumber = 0;
    DWORD maxComponentLen = 0;
    DWORD fileSystemFlags = 0;
    
    if (GetVolumeInformationW(rootPath.c_str(), volumeName, MAX_PATH,
        &serialNumber, &maxComponentLen, &fileSystemFlags, fileSystem, MAX_PATH)) {
        info.volumeLabel = volumeName;
        info.fileSystem = fileSystem;
    }
    
    // Get disk space
    ULARGE_INTEGER freeBytes, totalBytes, totalFreeBytes;
    if (GetDiskFreeSpaceExW(rootPath.c_str(), &freeBytes, &totalBytes, &totalFreeBytes)) {
        info.totalSizeBytes = totalBytes.QuadPart;
        info.freeSpaceBytes = freeBytes.QuadPart;
    }
    
    // Check if removable
    UINT driveType = GetDriveTypeW(rootPath.c_str());
    info.isRemovable = (driveType == DRIVE_REMOVABLE);
    
    return info;
}

bool DeadDiskRecoveryScanner::ValidateWindowsInstallation(const std::wstring& diskRoot) {
    // Check for essential Windows directories
    std::wstring windowsDir = diskRoot + L"Windows";
    std::wstring system32Dir = diskRoot + L"Windows\\System32";
    std::wstring usersDir = diskRoot + L"Users";
    std::wstring configDir = diskRoot + L"Windows\\System32\\config";
    
    bool hasWindows = fs::exists(windowsDir);
    bool hasSystem32 = fs::exists(system32Dir);
    bool hasUsers = fs::exists(usersDir);
    bool hasConfig = fs::exists(configDir);
    
    // Check for SOFTWARE hive (required for registry-based scanning)
    bool hasSoftwareHive = fs::exists(configDir + L"\\SOFTWARE");
    
    return hasWindows && hasSystem32 && hasUsers && hasConfig && hasSoftwareHive;
}

// ============================================================================
// Profile Scanning Methods
// ============================================================================

std::vector<OfflineProfile> DeadDiskRecoveryScanner::ScanOfflineProfiles(const std::wstring& diskRoot) {
    OwLog::Info(L"Scanning offline profiles on: " + diskRoot, L"DeadDiskRecovery");
    
    ReportProgress(L"Validating Windows installation...", 5);
    
    if (!ValidateWindowsInstallation(diskRoot)) {
        OwLog::Error(L"Not a valid Windows installation: " + diskRoot, L"DeadDiskRecovery");
        return {};
    }
    
    ReportProgress(L"Loading offline registry...", 15);
    
    // Try registry-based scan first (more accurate)
    auto profiles = ScanProfilesFromRegistry(diskRoot);
    
    if (profiles.empty()) {
        // Fall back to direct filesystem scan
        ReportProgress(L"Registry scan failed, using direct scan...", 30);
        profiles = ScanProfilesDirect(diskRoot);
    }
    
    // Calculate profile sizes
    ReportProgress(L"Calculating profile sizes...", 60);
    
    int idx = 0;
    for (auto& profile : profiles) {
        profile.sizeBytes = CalculateFolderSize(profile.profilePath);
        profile.hasNtuserDat = fs::exists(profile.profilePath + L"\\NTUSER.DAT");
        profile.hasAppData = fs::exists(profile.profilePath + L"\\AppData");
        
        idx++;
        int percent = 60 + (idx * 30 / static_cast<int>(profiles.size()));
        ReportProgress(L"Analyzing: " + profile.username, percent);
    }
    
    ReportProgress(L"Scan complete", 100);
    
    OwLog::Success(L"Found " + std::to_wstring(profiles.size()) + L" profile(s)", L"DeadDiskRecovery");
    
    return profiles;
}

std::vector<OfflineProfile> DeadDiskRecoveryScanner::ScanProfilesFromRegistry(const std::wstring& diskRoot) {
    std::vector<OfflineProfile> profiles;
    
    std::wstring softwareHivePath = diskRoot + L"Windows\\System32\\config\\SOFTWARE";
    
    if (!fs::exists(softwareHivePath)) {
        OwLog::Warn(L"SOFTWARE hive not found", L"DeadDiskRecovery");
        return profiles;
    }
    
    // Load offline hive with unique key name
    std::wstring keyName = L"OFFLINE_SOFTWARE_" + std::to_wstring(GetTickCount64());
    
    if (!LoadOfflineHive(softwareHivePath, keyName)) {
        OwLog::Warn(L"Failed to load offline registry (requires admin)", L"DeadDiskRecovery");
        return profiles;
    }
    
    // Open ProfileList key in loaded hive
    HKEY hKey;
    std::wstring profileListPath = keyName + L"\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList";
    
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, profileListPath.c_str(),
        0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        
        DWORD index = 0;
        wchar_t subkeyName[256];
        DWORD subkeyLen;
        
        while (true) {
            subkeyLen = _countof(subkeyName);
            if (RegEnumKeyExW(hKey, index++, subkeyName, &subkeyLen,
                NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
            
            // Only process user SIDs (S-1-5-21-...)
            if (wcsncmp(subkeyName, L"S-1-5-21-", 9) != 0) continue;
            
            HKEY hProfileKey;
            if (RegOpenKeyExW(hKey, subkeyName, 0, KEY_READ, &hProfileKey) == ERROR_SUCCESS) {
                wchar_t profilePath[MAX_PATH] = {0};
                DWORD pathLen = sizeof(profilePath);
                
                if (RegQueryValueExW(hProfileKey, L"ProfileImagePath", NULL, NULL,
                    (LPBYTE)profilePath, &pathLen) == ERROR_SUCCESS) {
                    
                    // Convert path to offline disk path
                    std::wstring offlinePath = ConvertToOfflinePath(profilePath, diskRoot);
                    
                    if (fs::exists(offlinePath)) {
                        OfflineProfile profile;
                        profile.sid = subkeyName;
                        profile.originalPath = profilePath;
                        profile.profilePath = offlinePath;
                        profile.username = ExtractUsernameFromPath(offlinePath);
                        profile.isAccessible = true;
                        
                        profiles.push_back(profile);
                        
                        OwLog::Debug(L"Found profile: " + profile.username + L" (" + profile.sid + L")", 
                                    L"DeadDiskRecovery");
                    }
                }
                
                RegCloseKey(hProfileKey);
            }
        }
        
        RegCloseKey(hKey);
    }
    
    // Unload hive
    UnloadOfflineHive(keyName);
    
    return profiles;
}

std::vector<OfflineProfile> DeadDiskRecoveryScanner::ScanProfilesDirect(const std::wstring& diskRoot) {
    std::vector<OfflineProfile> profiles;
    
    std::wstring usersDir = diskRoot + L"Users";
    
    if (!fs::exists(usersDir)) {
        return profiles;
    }
    
    try {
        for (const auto& entry : fs::directory_iterator(usersDir)) {
            if (!entry.is_directory()) continue;
            
            std::wstring username = entry.path().filename().wstring();
            
            // Skip system folders
            if (username == L"Public" || username == L"Default" || 
                username == L"Default User" || username == L"All Users" ||
                username == L"desktop.ini") {
                continue;
            }
            
            // Check if valid profile (has NTUSER.DAT)
            std::wstring ntuserPath = entry.path().wstring() + L"\\NTUSER.DAT";
            if (fs::exists(ntuserPath)) {
                OfflineProfile profile;
                profile.username = username;
                profile.profilePath = entry.path().wstring();
                profile.originalPath = L"C:\\Users\\" + username;
                profile.sid = L"";  // Unknown without registry access
                profile.isAccessible = true;
                
                profiles.push_back(profile);
                
                OwLog::Debug(L"Found profile (direct): " + username, L"DeadDiskRecovery");
            }
        }
    }
    catch (const std::exception& /*e*/) {
        OwLog::Error(L"Error scanning Users folder", L"DeadDiskRecovery");
    }
    
    return profiles;
}

// ============================================================================
// WiFi Profile Scanning
// ============================================================================

std::vector<OfflineWiFiProfile> DeadDiskRecoveryScanner::ScanOfflineWiFiProfiles(const std::wstring& diskRoot) {
    std::vector<OfflineWiFiProfile> profiles;
    
    std::wstring wifiPath = diskRoot + L"ProgramData\\Microsoft\\Wlansvc\\Profiles\\Interfaces";
    
    if (!fs::exists(wifiPath)) {
        OwLog::Warn(L"WiFi profiles path not found", L"DeadDiskRecovery");
        return profiles;
    }
    
    try {
        // Scan all interface GUIDs
        for (const auto& ifaceEntry : fs::directory_iterator(wifiPath)) {
            if (!ifaceEntry.is_directory()) continue;
            
            // Scan XML files in interface folder
            for (const auto& profileEntry : fs::directory_iterator(ifaceEntry)) {
                if (profileEntry.path().extension() == L".xml") {
                    OfflineWiFiProfile profile;
                    profile.xmlPath = profileEntry.path().wstring();
                    profile.ssid = profileEntry.path().stem().wstring();
                    
                    // Check if password is stored (look for keyMaterial tag)
                    std::wifstream file(profileEntry.path());
                    std::wstringstream buffer;
                    buffer << file.rdbuf();
                    std::wstring content = buffer.str();
                    file.close();
                    
                    profile.hasPassword = content.find(L"<keyMaterial>") != std::wstring::npos;
                    
                    profiles.push_back(profile);
                }
            }
        }
    }
    catch (...) {
        OwLog::Error(L"Error scanning WiFi profiles", L"DeadDiskRecovery");
    }
    
    OwLog::Info(L"Found " + std::to_wstring(profiles.size()) + L" WiFi profile(s)", L"DeadDiskRecovery");
    
    return profiles;
}

// ============================================================================
// Profile Export Methods
// ============================================================================

OfflineExportResult DeadDiskRecoveryScanner::ExportOfflineProfile(
    const OfflineProfile& profile,
    const std::wstring& destinationPath,
    bool includeRegistry,
    bool includeWiFi)
{
    OfflineExportResult result;
    result.success = true;
    
    OwLog::Info(L"Exporting offline profile: " + profile.username, L"DeadDiskRecovery");
    
    // Create staging directory with unique name
    ULONGLONG tickCount = GetTickCount64();
    std::wstring stagingDir = L"C:\\Windows\\Temp\\OpenWizz_Offline_" + 
                              profile.username + L"_" + std::to_wstring(tickCount);
    
    try {
        fs::create_directories(stagingDir);
        fs::create_directories(stagingDir + L"\\Files");
        
        ReportProgress(L"Copying user files...", 10);
        
        // Standard user folders to copy
        const std::vector<std::wstring> folders = {
            L"Desktop", L"Documents", L"Downloads", L"Pictures", 
            L"Videos", L"Music", L"Favorites",
            L"AppData\\Roaming", L"AppData\\Local", L"AppData\\LocalLow",
            L"Contacts", L"Saved Games", L"Links", L"Searches"
        };
        
        int folderIdx = 0;
        for (const auto& folder : folders) {
            std::wstring srcFolder = profile.profilePath + L"\\" + folder;
            std::wstring dstFolder = stagingDir + L"\\Files\\" + folder;
            
            if (fs::exists(srcFolder)) {
                try {
                    fs::create_directories(dstFolder);
                    fs::copy(srcFolder, dstFolder, 
                        fs::copy_options::recursive | fs::copy_options::overwrite_existing);
                    
                    // Count exported files
                    for (const auto& entry : fs::recursive_directory_iterator(
                        dstFolder, fs::directory_options::skip_permission_denied)) {
                        if (entry.is_regular_file()) {
                            result.filesExported++;
                            result.totalBytesExported += entry.file_size();
                        }
                    }
                }
                catch (...) {
                    OwLog::Warn(L"Failed to copy: " + folder, L"DeadDiskRecovery");
                }
            }
            
            folderIdx++;
            int percent = 10 + (folderIdx * 50 / static_cast<int>(folders.size()));
            ReportProgress(L"Copying: " + folder, percent);
        }
        
        // Copy registry hives (unlocked on offline disk)
        if (includeRegistry) {
            ReportProgress(L"Copying registry hives...", 65);
            
            fs::create_directories(stagingDir + L"\\Registry");
            
            // NTUSER.DAT - main user registry hive
            std::wstring ntuserSrc = profile.profilePath + L"\\NTUSER.DAT";
            std::wstring ntuserDst = stagingDir + L"\\Registry\\NTUSER.DAT";
            
            if (fs::exists(ntuserSrc)) {
                try {
                    fs::copy(ntuserSrc, ntuserDst);
                    OwLog::Success(L"NTUSER.DAT copied (offline - unlocked)", L"DeadDiskRecovery");
                }
                catch (...) {
                    OwLog::Warn(L"Failed to copy NTUSER.DAT", L"DeadDiskRecovery");
                }
            }
            
            // UsrClass.dat - user class registration data
            std::wstring usrClassSrc = profile.profilePath + 
                L"\\AppData\\Local\\Microsoft\\Windows\\UsrClass.dat";
            std::wstring usrClassDst = stagingDir + L"\\Registry\\UsrClass.dat";
            
            if (fs::exists(usrClassSrc)) {
                try {
                    fs::copy(usrClassSrc, usrClassDst);
                    OwLog::Success(L"UsrClass.dat copied", L"DeadDiskRecovery");
                }
                catch (...) {
                    OwLog::Warn(L"Failed to copy UsrClass.dat", L"DeadDiskRecovery");
                }
            }
        }
        
        // Copy WiFi profiles
        if (includeWiFi) {
            ReportProgress(L"Copying WiFi profiles...", 75);
            
            // Extract disk root from profile path
            std::wstring diskRoot = profile.profilePath.substr(0, 3);
            CopyOfflineWiFi(diskRoot, stagingDir + L"\\WiFi");
        }
        
        // Create compressed archive
        ReportProgress(L"Creating archive...", 85);
        
        std::vector<std::wstring> items;
        for (const auto& entry : fs::directory_iterator(stagingDir)) {
            items.push_back(entry.path().wstring());
        }
        
        CompressionOptions zipOpts;
        zipOpts.format = OwCompressionFormat::WizzFolder;  // Use folder format (no compression)
        zipOpts.level = 6;
        
        fs::create_directories(destinationPath);
        
        result.archivePath = destinationPath;
        if (!result.archivePath.ends_with(L"\\")) {
            result.archivePath += L"\\";
        }
        result.archivePath += profile.username + L"_offline_profile.zip";
        
        auto zipRes = CreateArchive(items, result.archivePath, zipOpts);
        
        if (zipRes.success) {
            result.profilesExported = 1;
            result.message = L"Profile exported: " + result.archivePath;
            OwLog::Success(result.message, L"DeadDiskRecovery");
        } else {
            result.success = false;
            result.message = L"Archive creation failed: " + zipRes.message;
            OwLog::Error(result.message, L"DeadDiskRecovery");
        }
        
        // Cleanup staging directory
        ReportProgress(L"Cleaning up...", 95);
        fs::remove_all(stagingDir);
        
        ReportProgress(L"Export complete", 100);
    }
    catch (const std::exception& e) {
        result.success = false;
        result.message = L"Export failed";
        OwLog::Error(L"Export failed: " + std::wstring(e.what(), e.what() + strlen(e.what())), 
                    L"DeadDiskRecovery");
        
        // Cleanup on error
        try { fs::remove_all(stagingDir); } catch (...) {}
    }
    
    return result;
}

OfflineExportResult DeadDiskRecoveryScanner::ExportMultipleProfiles(
    const std::vector<OfflineProfile>& profiles,
    const std::wstring& destinationFolder)
{
    OfflineExportResult result;
    result.success = true;
    
    for (const auto& profile : profiles) {
        auto profileResult = ExportOfflineProfile(profile, destinationFolder, true, true);
        
        result.filesExported += profileResult.filesExported;
        result.totalBytesExported += profileResult.totalBytesExported;
        
        if (profileResult.success) {
            result.profilesExported++;
        } else {
            result.success = false;
        }
    }
    
    result.message = L"Exported " + std::to_wstring(result.profilesExported) + 
                     L" of " + std::to_wstring(profiles.size()) + L" profile(s)";
    
    return result;
}

// ============================================================================
// Helper Methods
// ============================================================================

bool DeadDiskRecoveryScanner::LoadOfflineHive(const std::wstring& hivePath, const std::wstring& keyName) {
    // Enable required privileges for registry operations
    HANDLE hToken;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, &hToken)) {
        TOKEN_PRIVILEGES tp;
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        
        LookupPrivilegeValueW(NULL, SE_RESTORE_NAME, &tp.Privileges[0].Luid);
        AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), NULL, NULL);
        
        LookupPrivilegeValueW(NULL, SE_BACKUP_NAME, &tp.Privileges[0].Luid);
        AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), NULL, NULL);
        
        CloseHandle(hToken);
    }
    
    LONG result = RegLoadKeyW(HKEY_LOCAL_MACHINE, keyName.c_str(), hivePath.c_str());
    
    if (result != ERROR_SUCCESS) {
        OwLog::Error(L"Failed to load hive (error: " + std::to_wstring(result) + L")", L"DeadDiskRecovery");
        return false;
    }
    
    return true;
}

void DeadDiskRecoveryScanner::UnloadOfflineHive(const std::wstring& keyName) {
    RegUnLoadKeyW(HKEY_LOCAL_MACHINE, keyName.c_str());
}

std::wstring DeadDiskRecoveryScanner::ConvertToOfflinePath(
    const std::wstring& originalPath, 
    const std::wstring& diskRoot)
{
    if (originalPath.length() < 3) return L"";
    
    // Strip drive letter (e.g., "C:\")
    std::wstring relativePath = originalPath.substr(3);
    
    // Combine with new disk root
    std::wstring offlinePath = diskRoot;
    if (!offlinePath.ends_with(L"\\")) {
        offlinePath += L"\\";
    }
    offlinePath += relativePath;
    
    return offlinePath;
}

std::wstring DeadDiskRecoveryScanner::ExtractUsernameFromPath(const std::wstring& path) {
    size_t lastSlash = path.find_last_of(L"\\/");
    if (lastSlash != std::wstring::npos && lastSlash + 1 < path.length()) {
        return path.substr(lastSlash + 1);
    }
    return path;
}

uint64_t DeadDiskRecoveryScanner::CalculateFolderSize(const std::wstring& path) {
    uint64_t size = 0;
    
    try {
        for (const auto& entry : fs::recursive_directory_iterator(
            path, fs::directory_options::skip_permission_denied)) {
            if (entry.is_regular_file()) {
                try {
                    size += entry.file_size();
                } catch (...) {}
            }
        }
    }
    catch (...) {}
    
    return size;
}

bool DeadDiskRecoveryScanner::CopyOfflineWiFi(const std::wstring& diskRoot, const std::wstring& destPath) {
    std::wstring wifiPath = diskRoot + L"ProgramData\\Microsoft\\Wlansvc\\Profiles\\Interfaces";
    
    if (!fs::exists(wifiPath)) {
        return false;
    }
    
    try {
        fs::create_directories(destPath);
        
        int profileCount = 0;
        
        for (const auto& ifaceEntry : fs::directory_iterator(wifiPath)) {
            if (!ifaceEntry.is_directory()) continue;
            
            for (const auto& profileEntry : fs::directory_iterator(ifaceEntry)) {
                if (profileEntry.path().extension() == L".xml") {
                    std::wstring destFile = destPath + L"\\" + profileEntry.path().filename().wstring();
                    fs::copy(profileEntry, destFile);
                    profileCount++;
                }
            }
        }
        
        OwLog::Success(L"Copied " + std::to_wstring(profileCount) + L" WiFi profile(s)", L"DeadDiskRecovery");
        return true;
    }
    catch (...) {
        return false;
    }
}

} // namespace MigrationTool

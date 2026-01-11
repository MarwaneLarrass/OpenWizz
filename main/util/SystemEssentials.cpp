// ============================================================================
// SystemEssentials.cpp - System Essentials Implementation
// OpenWizz Profile Migration Tool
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
// but WITHOUT ANY WARRANTY, without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

#include "../header/SystemEssentials.hpp"
#include "../header/Logging.hpp"
#include <fstream>
#include <sstream>
#include <filesystem>
#include <SetupAPI.h>
#include <devguid.h>
#include <cfgmgr32.h>

#pragma comment(lib, "setupapi.lib")

namespace fs = std::filesystem;

namespace MigrationTool {

// ============================================================================
// Product Key Extractor Implementation
// ============================================================================

ProductKeyExtractor::ProductKeyExtractor() {}

ProductKeyExportResult ProductKeyExtractor::ExtractAllKeys() {
    ProductKeyExportResult result;
    result.success = true;
    
    OwLog::Info(L"Extracting product keys", L"ProductKeyExtractor");
    
    // Extract Windows key
    ProductKey winKey = ExtractWindowsKey();
    if (winKey.isValid) {
        result.keys.push_back(winKey);
        result.windowsKeysFound++;
        OwLog::Success(L"Windows key extracted: " + winKey.edition, L"ProductKeyExtractor");
    }
    
    // Extract Office keys
    auto officeKeys = ExtractOfficeKeys();
    for (const auto& key : officeKeys) {
        if (key.isValid) {
            result.keys.push_back(key);
            result.officeKeysFound++;
            OwLog::Success(L"Office key extracted: " + key.product, L"ProductKeyExtractor");
        }
    }
    
    result.message = L"Found " + std::to_wstring(result.keys.size()) + L" product key(s)";
    return result;
}

ProductKey ProductKeyExtractor::ExtractWindowsKey() {
    // Try BIOS first (OEM key)
    ProductKey biosKey = ExtractWindowsKeyFromBios();
    if (biosKey.isValid) {
        return biosKey;
    }
    
    // Fall back to registry
    return ExtractWindowsKeyFromRegistry();
}

ProductKey ProductKeyExtractor::ExtractWindowsKeyFromBios() {
    ProductKey key;
    key.product = L"Windows";
    key.source = L"BIOS OEM";
    
    // Try SoftwareProtectionPlatform (Windows 8+)
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\SoftwareProtectionPlatform",
        0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        
        wchar_t keyBuffer[256] = {0};
        DWORD keySize = sizeof(keyBuffer);
        
        if (RegQueryValueExW(hKey, L"BackupProductKeyDefault", NULL, NULL,
            (LPBYTE)keyBuffer, &keySize) == ERROR_SUCCESS && wcslen(keyBuffer) > 0) {
            
            key.key = keyBuffer;
            key.isValid = IsValidKey(key.key);
            
            // Get edition
            wchar_t edition[256] = {0};
            DWORD editionSize = sizeof(edition);
            if (RegQueryValueExW(hKey, L"EditionName", NULL, NULL,
                (LPBYTE)edition, &editionSize) == ERROR_SUCCESS) {
                key.edition = edition;
            }
        }
        
        RegCloseKey(hKey);
    }
    
    return key;
}

ProductKey ProductKeyExtractor::ExtractWindowsKeyFromRegistry() {
    ProductKey key;
    key.product = L"Windows";
    key.source = L"Registry";
    
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
        0, KEY_READ | KEY_WOW64_64KEY, &hKey) != ERROR_SUCCESS) {
        return key;
    }
    
    // Get edition name
    wchar_t edition[256] = {0};
    DWORD editionSize = sizeof(edition);
    if (RegQueryValueExW(hKey, L"ProductName", NULL, NULL,
        (LPBYTE)edition, &editionSize) == ERROR_SUCCESS) {
        key.edition = edition;
        key.product = edition;
    }
    
    // Get DigitalProductId
    BYTE digitalProductId[256];
    DWORD idSize = sizeof(digitalProductId);
    
    if (RegQueryValueExW(hKey, L"DigitalProductId", NULL, NULL,
        digitalProductId, &idSize) == ERROR_SUCCESS && idSize >= 67) {
        
        // Check if Windows 8+ key format
        bool isWin8Plus = (digitalProductId[66] >> 3) & 1;
        
        key.key = DecodeProductKey(digitalProductId, idSize, isWin8Plus);
        key.isValid = IsValidKey(key.key);
    }
    
    RegCloseKey(hKey);
    return key;
}

std::vector<ProductKey> ProductKeyExtractor::ExtractOfficeKeys() {
    std::vector<ProductKey> keys;
    
    // Office registry paths for different versions
    const std::vector<std::pair<std::wstring, std::wstring>> officePaths = {
        {L"SOFTWARE\\Microsoft\\Office\\16.0\\Registration", L"Office 2016/2019/365"},
        {L"SOFTWARE\\Microsoft\\Office\\15.0\\Registration", L"Office 2013"},
        {L"SOFTWARE\\Microsoft\\Office\\14.0\\Registration", L"Office 2010"}
    };
    
    for (const auto& [path, version] : officePaths) {
        HKEY hKey;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path.c_str(),
            0, KEY_READ | KEY_ENUMERATE_SUB_KEYS | KEY_WOW64_32KEY, &hKey) == ERROR_SUCCESS) {
            
            // Enumerate product GUIDs
            wchar_t subkeyName[256];
            DWORD subkeyLen;
            DWORD index = 0;
            
            while (true) {
                subkeyLen = _countof(subkeyName);
                if (RegEnumKeyExW(hKey, index++, subkeyName, &subkeyLen,
                    NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
                
                HKEY hSubKey;
                if (RegOpenKeyExW(hKey, subkeyName, 0, KEY_READ, &hSubKey) == ERROR_SUCCESS) {
                    
                    // Get DigitalProductId
                    BYTE digitalProductId[256];
                    DWORD idSize = sizeof(digitalProductId);
                    
                    if (RegQueryValueExW(hSubKey, L"DigitalProductId", NULL, NULL,
                        digitalProductId, &idSize) == ERROR_SUCCESS && idSize >= 67) {
                        
                        ProductKey key;
                        key.product = L"Microsoft " + version;
                        key.source = L"Registry";
                        key.key = DecodeProductKey(digitalProductId, idSize, false);
                        key.isValid = IsValidKey(key.key);
                        
                        if (key.isValid) {
                            keys.push_back(key);
                        }
                    }
                    
                    RegCloseKey(hSubKey);
                }
            }
            
            RegCloseKey(hKey);
        }
    }
    
    return keys;
}

std::wstring ProductKeyExtractor::DecodeProductKey(const BYTE* digitalProductId, size_t length, bool isWin8Plus) {
    if (length < 67) return L"";
    
    if (isWin8Plus) {
        return DecodeProductKeyWin8Plus(digitalProductId);
    } else {
        return DecodeProductKeyWin7(digitalProductId);
    }
}

std::wstring ProductKeyExtractor::DecodeProductKeyWin7(const BYTE* digitalProductId) {
    const wchar_t* keyChars = L"BCDFGHJKMPQRTVWXY2346789";
    const int keyLength = 25;
    const int keyOffset = 52;
    
    // Copy key data
    BYTE keyData[15];
    memcpy(keyData, digitalProductId + keyOffset, 15);
    
    std::wstring decodedKey;
    
    for (int i = keyLength - 1; i >= 0; i--) {
        int currentByte = 0;
        
        for (int j = 14; j >= 0; j--) {
            currentByte = (currentByte << 8) | keyData[j];
            keyData[j] = static_cast<BYTE>(currentByte / 24);
            currentByte %= 24;
        }
        
        decodedKey = keyChars[currentByte] + decodedKey;
    }
    
    return FormatProductKey(decodedKey);
}

std::wstring ProductKeyExtractor::DecodeProductKeyWin8Plus(const BYTE* digitalProductId) {
    const wchar_t* keyChars = L"BCDFGHJKMPQRTVWXY2346789";
    const int keyLength = 25;
    const int keyOffset = 52;
    
    // Copy key data
    BYTE keyData[15];
    memcpy(keyData, digitalProductId + keyOffset, 15);
    
    // Windows 8+ uses a different bit
    keyData[14] = (keyData[14] & 0xF7) | ((keyData[14] & 0x08) ? 0 : 0x08);
    
    std::wstring decodedKey;
    
    for (int i = keyLength - 1; i >= 0; i--) {
        int currentByte = 0;
        
        for (int j = 14; j >= 0; j--) {
            currentByte = (currentByte << 8) | keyData[j];
            keyData[j] = static_cast<BYTE>(currentByte / 24);
            currentByte %= 24;
        }
        
        decodedKey = keyChars[currentByte] + decodedKey;
    }
    
    // Insert 'N' at position for Windows 8+
    if ((digitalProductId[66] >> 3) & 1) {
        size_t insertPos = decodedKey.find_first_not_of(keyChars[0]);
        if (insertPos != std::wstring::npos && insertPos > 0) {
            decodedKey.insert(insertPos, 1, L'N');
            decodedKey = decodedKey.substr(0, keyLength);
        }
    }
    
    return FormatProductKey(decodedKey);
}

std::wstring ProductKeyExtractor::FormatProductKey(const std::wstring& rawKey) {
    if (rawKey.length() < 25) return rawKey;
    
    std::wstring formatted;
    for (size_t i = 0; i < 25; i++) {
        if (i > 0 && i % 5 == 0) {
            formatted += L'-';
        }
        formatted += rawKey[i];
    }
    return formatted;
}

bool ProductKeyExtractor::IsValidKey(const std::wstring& key) {
    if (key.empty()) return false;
    
    // Remove dashes for validation
    std::wstring cleanKey;
    for (wchar_t c : key) {
        if (c != L'-') cleanKey += c;
    }
    
    // Must be 25 characters
    if (cleanKey.length() != 25) return false;
    
    // Must only contain valid characters
    const std::wstring validChars = L"BCDFGHJKMPQRTVWXY2346789N";
    for (wchar_t c : cleanKey) {
        if (validChars.find(c) == std::wstring::npos) {
            return false;
        }
    }
    
    return true;
}

bool ProductKeyExtractor::ExportToXml(const std::vector<ProductKey>& keys, const std::wstring& outputFile) {
    std::wofstream file(outputFile);
    if (!file.is_open()) {
        OwLog::Error(L"Cannot create file: " + outputFile, L"ProductKeyExtractor");
        return false;
    }
    
    file << L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\n";
    file << L"<ProductKeys exported=\"" << std::time(nullptr) << L"\">\n";
    
    for (const auto& key : keys) {
        file << L"  <Key>\n";
        file << L"    <Product>" << key.product << L"</Product>\n";
        file << L"    <Edition>" << key.edition << L"</Edition>\n";
        file << L"    <Key>" << key.key << L"</Key>\n";
        file << L"    <Source>" << key.source << L"</Source>\n";
        file << L"  </Key>\n";
    }
    
    file << L"</ProductKeys>\n";
    file.close();
    
    OwLog::Success(L"Product keys exported to: " + outputFile, L"ProductKeyExtractor");
    return true;
}

bool ProductKeyExtractor::ExportToText(const std::vector<ProductKey>& keys, const std::wstring& outputFile) {
    std::wofstream file(outputFile);
    if (!file.is_open()) return false;
    
    file << L"OpenWizz - Product Keys\n";
    file << L"=======================\n\n";
    
    for (const auto& key : keys) {
        file << key.product;
        if (!key.edition.empty()) {
            file << L" (" << key.edition << L")";
        }
        file << L"\n";
        file << L"Key: " << key.key << L"\n";
        file << L"Source: " << key.source << L"\n\n";
    }
    
    file << L"\nNote: These keys are for backup purposes only.\n";
    file << L"Do not share or redistribute.\n";
    file.close();
    
    return true;
}

// ============================================================================
// Driver Exporter Implementation
// ============================================================================

DriverExporter::DriverExporter() {}

std::vector<DriverInfo> DriverExporter::ListInstalledDrivers() {
    std::vector<DriverInfo> drivers;
    
    HDEVINFO deviceInfoSet = SetupDiGetClassDevs(NULL, NULL, NULL, 
        DIGCF_PRESENT | DIGCF_ALLCLASSES);
    
    if (deviceInfoSet == INVALID_HANDLE_VALUE) {
        OwLog::Error(L"Failed to get device list", L"DriverExporter");
        return drivers;
    }
    
    SP_DEVINFO_DATA deviceInfoData;
    deviceInfoData.cbSize = sizeof(SP_DEVINFO_DATA);
    
    for (DWORD i = 0; SetupDiEnumDeviceInfo(deviceInfoSet, i, &deviceInfoData); i++) {
        DriverInfo info;
        
        // Get device description
        wchar_t buffer[256];
        if (SetupDiGetDeviceRegistryPropertyW(deviceInfoSet, &deviceInfoData,
            SPDRP_DEVICEDESC, NULL, (LPBYTE)buffer, sizeof(buffer), NULL)) {
            info.driverDescription = buffer;
        }
        
        // Get driver provider
        if (SetupDiGetDeviceRegistryPropertyW(deviceInfoSet, &deviceInfoData,
            SPDRP_MFG, NULL, (LPBYTE)buffer, sizeof(buffer), NULL)) {
            info.providerName = buffer;
        }
        
        // Get class name
        if (SetupDiGetDeviceRegistryPropertyW(deviceInfoSet, &deviceInfoData,
            SPDRP_CLASS, NULL, (LPBYTE)buffer, sizeof(buffer), NULL)) {
            info.className = buffer;
        }
        
        // Get hardware ID
        if (SetupDiGetDeviceRegistryPropertyW(deviceInfoSet, &deviceInfoData,
            SPDRP_HARDWAREID, NULL, (LPBYTE)buffer, sizeof(buffer), NULL)) {
            info.deviceId = buffer;
        }
        
        info.isInbox = IsInboxDriver(info.providerName);
        
        if (!info.driverDescription.empty()) {
            drivers.push_back(info);
        }
    }
    
    SetupDiDestroyDeviceInfoList(deviceInfoSet);
    
    return drivers;
}

std::vector<DriverInfo> DriverExporter::ListThirdPartyDrivers() {
    auto allDrivers = ListInstalledDrivers();
    
    std::vector<DriverInfo> thirdParty;
    for (const auto& driver : allDrivers) {
        if (!driver.isInbox) {
            thirdParty.push_back(driver);
        }
    }
    
    return thirdParty;
}

DriverExportResult DriverExporter::ExportDrivers(const std::wstring& outputFolder) {
    DriverExportResult result;
    result.exportPath = outputFolder;
    
    OwLog::Info(L"Exporting drivers to: " + outputFolder, L"DriverExporter");
    
    // Create output folder
    try {
        fs::create_directories(outputFolder);
    } catch (...) {
        result.success = false;
        result.message = L"Failed to create output folder";
        return result;
    }
    
    // Use DISM to export drivers
    std::wstringstream cmd;
    cmd << L"dism.exe /online /export-driver /destination:\"" << outputFolder << L"\"";
    
    if (ExecuteDismCommand(cmd.str(), 180000)) {  // 3 min timeout
        result.success = true;
        
        // Count exported drivers
        for (const auto& entry : fs::directory_iterator(outputFolder)) {
            if (entry.path().extension() == L".inf") {
                result.driversExported++;
            }
        }
        
        result.message = L"Exported " + std::to_wstring(result.driversExported) + L" driver(s)";
        OwLog::Success(result.message, L"DriverExporter");
    } else {
        result.success = false;
        result.message = L"DISM export failed";
        OwLog::Error(result.message, L"DriverExporter");
    }
    
    return result;
}

bool DriverExporter::ExecuteDismCommand(const std::wstring& command, DWORD timeoutMs) {
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = { 0 };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    
    std::vector<wchar_t> cmdBuf(command.begin(), command.end());
    cmdBuf.push_back(0);
    
    if (!CreateProcessW(NULL, cmdBuf.data(), NULL, NULL, FALSE,
        CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        return false;
    }
    
    DWORD waitResult = WaitForSingleObject(pi.hProcess, timeoutMs);
    
    DWORD exitCode = 0;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    
    return (waitResult == WAIT_OBJECT_0 && exitCode == 0);
}

bool DriverExporter::IsInboxDriver(const std::wstring& providerName) {
    const std::vector<std::wstring> inboxProviders = {
        L"Microsoft", L"(Standard", L"Generic"
    };
    
    for (const auto& provider : inboxProviders) {
        if (providerName.find(provider) != std::wstring::npos) {
            return true;
        }
    }
    
    return false;
}

bool DriverExporter::ExportDriverListToXml(const std::vector<DriverInfo>& drivers, const std::wstring& outputFile) {
    std::wofstream file(outputFile);
    if (!file.is_open()) return false;
    
    file << L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\n";
    file << L"<Drivers count=\"" << drivers.size() << L"\">\n";
    
    for (const auto& driver : drivers) {
        file << L"  <Driver>\n";
        file << L"    <Description>" << driver.driverDescription << L"</Description>\n";
        file << L"    <Provider>" << driver.providerName << L"</Provider>\n";
        file << L"    <Class>" << driver.className << L"</Class>\n";
        file << L"    <DeviceId>" << driver.deviceId << L"</DeviceId>\n";
        file << L"    <IsInbox>" << (driver.isInbox ? L"true" : L"false") << L"</IsInbox>\n";
        file << L"  </Driver>\n";
    }
    
    file << L"</Drivers>\n";
    file.close();
    
    return true;
}

// ============================================================================
// AppX Manager Implementation
// ============================================================================

AppXManager::AppXManager() {}

std::vector<AppXInfo> AppXManager::ListUserApps() {
    std::vector<AppXInfo> apps;
    
    std::wstring psCommand = 
        L"Get-AppxPackage | Select-Object Name,Version,InstallLocation,IsFramework | "
        L"ForEach-Object { $_.Name + '|' + $_.Version + '|' + $_.InstallLocation + '|' + $_.IsFramework }";
    
    std::wstring output = ExecutePowerShell(psCommand);
    
    // Parse output
    std::wistringstream stream(output);
    std::wstring line;
    
    while (std::getline(stream, line)) {
        if (line.empty()) continue;
        
        // Parse: Name|Version|InstallLocation|IsFramework
        std::vector<std::wstring> parts;
        size_t pos = 0;
        while ((pos = line.find(L'|')) != std::wstring::npos) {
            parts.push_back(line.substr(0, pos));
            line.erase(0, pos + 1);
        }
        parts.push_back(line);
        
        if (parts.size() >= 4) {
            AppXInfo app;
            app.packageName = parts[0];
            app.version = parts[1];
            app.installLocation = parts[2];
            app.isFramework = (parts[3] == L"True");
            app.isRegistered = !app.installLocation.empty();
            
            apps.push_back(app);
        }
    }
    
    return apps;
}

AppXRepairResult AppXManager::RepairAllApps() {
    AppXRepairResult result;
    result.success = true;
    
    OwLog::Info(L"Repairing Windows Store apps", L"AppXManager");
    
    auto apps = ListUserApps();
    
    for (const auto& app : apps) {
        if (app.isFramework) continue;  // Skip framework packages
        if (app.installLocation.empty()) continue;
        
        if (ReRegisterApp(app)) {
            result.appsRepaired++;
            result.repairedApps.push_back(app.packageName);
        } else {
            result.appsFailed++;
            result.failedApps.push_back(app.packageName);
        }
    }
    
    result.message = L"Repaired " + std::to_wstring(result.appsRepaired) + 
                     L" apps, " + std::to_wstring(result.appsFailed) + L" failed";
    
    OwLog::Info(result.message, L"AppXManager");
    
    return result;
}

bool AppXManager::ReRegisterApp(const AppXInfo& app) {
    std::wstring manifestPath = app.installLocation + L"\\AppxManifest.xml";
    
    if (!fs::exists(manifestPath)) {
        return false;
    }
    
    std::wstringstream ps;
    ps << L"Add-AppxPackage -Register \"" << manifestPath << L"\" -DisableDevelopmentMode -ErrorAction SilentlyContinue";
    
    std::wstring output = ExecutePowerShell(ps.str());
    
    return output.find(L"error") == std::wstring::npos;
}

bool AppXManager::RepairApp(const std::wstring& packageName) {
    auto apps = ListUserApps();
    
    for (const auto& app : apps) {
        if (app.packageName == packageName) {
            return ReRegisterApp(app);
        }
    }
    
    return false;
}

bool AppXManager::ResetWindowsStore() {
    OwLog::Info(L"Resetting Windows Store", L"AppXManager");
    
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = { 0 };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    
    std::wstring cmd = L"wsreset.exe";
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(0);
    
    if (!CreateProcessW(NULL, cmdBuf.data(), NULL, NULL, FALSE,
        CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        return false;
    }
    
    WaitForSingleObject(pi.hProcess, 30000);
    
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    
    return true;
}

bool AppXManager::GenerateRepairScript(const std::wstring& outputFile) {
    std::wofstream file(outputFile);
    if (!file.is_open()) return false;
    
    file << L"# OpenWizz - AppX Repair Script\n";
    file << L"# Run this script as Administrator to repair Windows Store apps\n\n";
    file << L"Write-Host \"Repairing Windows Store Apps...\" -ForegroundColor Cyan\n\n";
    file << L"$apps = Get-AppxPackage\n";
    file << L"$repaired = 0\n";
    file << L"$failed = 0\n\n";
    file << L"foreach ($app in $apps) {\n";
    file << L"    if ($app.InstallLocation) {\n";
    file << L"        $manifest = Join-Path $app.InstallLocation \"AppxManifest.xml\"\n";
    file << L"        if (Test-Path $manifest) {\n";
    file << L"            try {\n";
    file << L"                Add-AppxPackage -Register $manifest -DisableDevelopmentMode -ErrorAction Stop\n";
    file << L"                $repaired++\n";
    file << L"            } catch {\n";
    file << L"                $failed++\n";
    file << L"            }\n";
    file << L"        }\n";
    file << L"    }\n";
    file << L"}\n\n";
    file << L"Write-Host \"Repair complete: $repaired repaired, $failed failed\" -ForegroundColor Green\n";
    file << L"Write-Host \"Please restart your computer.\" -ForegroundColor Yellow\n";
    file << L"pause\n";
    
    file.close();
    return true;
}

std::wstring AppXManager::ExecutePowerShell(const std::wstring& command) {
    wchar_t tempPath[MAX_PATH];
    GetTempPathW(MAX_PATH, tempPath);
    std::wstring outputFile = std::wstring(tempPath) + L"openwizz_ps_" + 
                              std::to_wstring(GetTickCount()) + L".txt";
    
    std::wstringstream cmd;
    cmd << L"powershell.exe -NoProfile -ExecutionPolicy Bypass -Command \""
        << command << L"\" > \"" << outputFile << L"\" 2>&1";
    
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = { 0 };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    
    std::vector<wchar_t> cmdBuf(cmd.str().begin(), cmd.str().end());
    cmdBuf.push_back(0);
    
    if (!CreateProcessW(NULL, cmdBuf.data(), NULL, NULL, FALSE,
        CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        return L"";
    }
    
    WaitForSingleObject(pi.hProcess, 60000);
    
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    
    // Read output
    std::wifstream file(outputFile);
    std::wstringstream buffer;
    buffer << file.rdbuf();
    file.close();
    
    DeleteFileW(outputFile.c_str());
    
    return buffer.str();
}

// ============================================================================
// System Essentials Implementation
// ============================================================================

SystemEssentials::SystemEssentials() {}

SystemEssentialsResult SystemEssentials::ExportAll(
    const std::wstring& outputFolder,
    const SystemEssentialsOptions& options)
{
    SystemEssentialsResult result;
    result.success = true;
    
    OwLog::Info(L"Exporting system essentials to: " + outputFolder, L"SystemEssentials");
    
    try {
        fs::create_directories(outputFolder);
    } catch (...) {
        result.success = false;
        result.message = L"Failed to create output folder";
        return result;
    }
    
    // Export product keys
    if (options.exportProductKeys) {
        result.productKeyResult = m_keyExtractor.ExtractAllKeys();
        
        if (!result.productKeyResult.keys.empty()) {
            m_keyExtractor.ExportToXml(result.productKeyResult.keys, 
                outputFolder + L"\\ProductKeys.xml");
            m_keyExtractor.ExportToText(result.productKeyResult.keys, 
                outputFolder + L"\\ProductKeys.txt");
        }
    }
    
    // Export drivers
    if (options.exportDrivers) {
        std::wstring driversFolder = outputFolder + L"\\Drivers";
        result.driverResult = m_driverExporter.ExportDrivers(driversFolder);
        
        // Export driver list
        auto drivers = m_driverExporter.ListThirdPartyDrivers();
        m_driverExporter.ExportDriverListToXml(drivers, outputFolder + L"\\DriverList.xml");
        
        // Generate install script
        if (options.generateDriverInstallScript) {
            std::wofstream script(outputFolder + L"\\InstallDrivers.bat");
            if (script.is_open()) {
                script << L"@echo off\n";
                script << L"echo Installing drivers...\n";
                script << L"pnputil /add-driver \"%~dp0Drivers\\*.inf\" /subdirs /install\n";
                script << L"echo Done.\n";
                script << L"pause\n";
                script.close();
            }
        }
    }
    
    result.message = L"System essentials exported successfully";
    OwLog::Success(result.message, L"SystemEssentials");
    
    return result;
}

} // namespace MigrationTool

// ============================================================================
// RegistryExporter.cpp - Exporter implementation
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
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================
#include "../include/RegistryExporter.hpp"
#include "../include/Logging.hpp"
#include <sstream>
#include <fstream>
#include <algorithm>
#include <memory>
#include <shlwapi.h>

#pragma comment(lib, "shlwapi.lib")

namespace MigrationTool {

bool RegistryExporter::ExecuteRegCommand(const std::wstring& command) {
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = { 0 };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;

    std::vector<wchar_t> cmdBuf(command.begin(), command.end());
    cmdBuf.push_back(0);

    if (!CreateProcessW(NULL, cmdBuf.data(), NULL, NULL, FALSE,
        CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        OwLog::Error(L"Failed to execute reg command", L"RegistryExporter");
        return false;
    }

    WaitForSingleObject(pi.hProcess, 30000); // 30 sec timeout

    DWORD exitCode = 0;
    GetExitCodeProcess(pi.hProcess, &exitCode);

    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

    return (exitCode == 0);
}

bool RegistryExporter::ExportBranch(
    const std::wstring& keyPath,
    const std::wstring& outputFile) {
    
    OwLog::Info(L"Exporting registry: " + keyPath, L"RegistryExporter");

    // Use reg.exe export command
    std::wstringstream cmd;
    cmd << L"reg.exe export \"" << keyPath << L"\" \"" << outputFile << L"\" /y";

    bool success = ExecuteRegCommand(cmd.str());

    if (success) {
        OwLog::Success(L"Registry exported: " + outputFile, L"RegistryExporter");
    } else {
        OwLog::Error(L"Failed to export: " + keyPath, L"RegistryExporter");
    }

    return success;
}

bool RegistryExporter::ExportHKCU(
    const std::wstring& username,
    const std::wstring& outputFolder) {
    
    OwLog::Info(L"Exporting full HKCU for: " + username, L"RegistryExporter");

    // Critical registry branches
    const std::vector<std::pair<std::wstring, std::wstring>> branches = {
        {L"HKEY_CURRENT_USER\\Software", L"Software.reg"},
        {L"HKEY_CURRENT_USER\\Software\\Classes", L"Classes.reg"},  // File associations
        {L"HKEY_CURRENT_USER\\Network", L"Network.reg"},
        {L"HKEY_CURRENT_USER\\Printers", L"Printers.reg"},
        {L"HKEY_CURRENT_USER\\Control Panel", L"ControlPanel.reg"},
        {L"HKEY_CURRENT_USER\\Keyboard Layout", L"Keyboard.reg"},
        {L"HKEY_CURRENT_USER\\Environment", L"Environment.reg"},
        {L"HKEY_CURRENT_USER\\Console", L"Console.reg"},
        {L"HKEY_CURRENT_USER\\Volatile Environment", L"VolatileEnvironment.reg"}
    };

    int successCount = 0;
    int failCount = 0;

    for (const auto& [keyPath, fileName] : branches) {
        std::wstring outputFile = outputFolder + L"\\" + fileName;
        
        if (ExportBranch(keyPath, outputFile)) {
            successCount++;
        } else {
            failCount++;
            OwLog::Warn(L"Skipping: " + keyPath, L"RegistryExporter");
        }
    }

    OwLog::Info(L"Registry export complete: " + std::to_wstring(successCount) + 
                L" success, " + std::to_wstring(failCount) + L" failed", 
                L"RegistryExporter");

    return (successCount > 0);
}

bool RegistryExporter::ImportRegFile(const std::wstring& regFile) {
    OwLog::Info(L"Importing registry file: " + regFile, L"RegistryExporter");

    if (!PathFileExistsW(regFile.c_str())) {
        OwLog::Error(L"Registry file not found: " + regFile, L"RegistryExporter");
        return false;
    }

    // Use reg.exe import command
    std::wstringstream cmd;
    cmd << L"reg.exe import \"" << regFile << L"\"";

    bool success = ExecuteRegCommand(cmd.str());

    if (success) {
        OwLog::Success(L"Registry imported: " + regFile, L"RegistryExporter");
    } else {
        OwLog::Error(L"Failed to import: " + regFile, L"RegistryExporter");
    }

    return success;
}

bool RegistryExporter::ExportEnvironmentVariables(const std::wstring& outputFile) {
OwLog::Info(L"Exporting environment variables", L"RegistryExporter");

std::wofstream outFile(outputFile);
if (!outFile.is_open()) {
    OwLog::Error(L"Cannot create file: " + outputFile, L"RegistryExporter");
    return false;
}

outFile << L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\n";
outFile << L"<Environment>\n";

HKEY hKey;
if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Environment", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
    wchar_t valueName[MAX_PATH];
    // Use heap allocation to avoid C6262 warning (65KB+ stack)
    constexpr DWORD VALUE_DATA_SIZE = 32767;
    auto valueData = std::make_unique<wchar_t[]>(VALUE_DATA_SIZE);
    DWORD valueNameLen, valueDataLen, valueType;
    DWORD index = 0;

    while (true) {
        valueNameLen = MAX_PATH;
        valueDataLen = VALUE_DATA_SIZE * sizeof(wchar_t);

        LONG result = RegEnumValueW(hKey, index++, valueName, &valueNameLen,
            NULL, &valueType, (LPBYTE)valueData.get(), &valueDataLen);

            if (result != ERROR_SUCCESS) break;

            if (valueType == REG_SZ || valueType == REG_EXPAND_SZ) {
                outFile << L"  <Variable name=\"" << valueName 
                       << L"\" value=\"" << valueData.get() 
                       << L"\" type=\"" << (valueType == REG_EXPAND_SZ ? L"expandable" : L"string")
                       << L"\" />\n";
            }
        }

        RegCloseKey(hKey);
    }

    outFile << L"</Environment>\n";
    outFile.close();

    OwLog::Success(L"Environment variables exported", L"RegistryExporter");
    return true;
}

bool RegistryExporter::ExportFileAssociations(const std::wstring& outputFile) {
    OwLog::Info(L"Exporting file associations", L"RegistryExporter");

    // Export file associations from HKCU\Software\Classes
    return ExportBranch(L"HKEY_CURRENT_USER\\Software\\Classes", outputFile);
}

bool RegistryExporter::ExportNetworkDrives(const std::wstring& outputFile) {
    OwLog::Info(L"Exporting network drives", L"RegistryExporter");

    std::wofstream outFile(outputFile);
    if (!outFile.is_open()) {
        OwLog::Error(L"Cannot create file: " + outputFile, L"RegistryExporter");
        return false;
    }

    outFile << L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\n";
    outFile << L"<NetworkDrives>\n";

    HKEY hKey;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Network", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        wchar_t subKeyName[MAX_PATH];
        DWORD subKeyLen;
        DWORD index = 0;

        while (true) {
            subKeyLen = MAX_PATH;
            if (RegEnumKeyExW(hKey, index++, subKeyName, &subKeyLen,
                NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;

            HKEY hSubKey;
            std::wstring fullPath = std::wstring(L"Network\\") + subKeyName;
            
            if (RegOpenKeyExW(HKEY_CURRENT_USER, fullPath.c_str(), 0, KEY_READ, &hSubKey) == ERROR_SUCCESS) {
                wchar_t remotePath[MAX_PATH] = {0};
                DWORD pathLen = sizeof(remotePath);

                if (RegQueryValueExW(hSubKey, L"RemotePath", NULL, NULL,
                    (LPBYTE)remotePath, &pathLen) == ERROR_SUCCESS) {
                    
                    outFile << L"  <Drive letter=\"" << subKeyName 
                           << L":\" path=\"" << remotePath << L"\" />\n";
                }

                RegCloseKey(hSubKey);
            }
        }

        RegCloseKey(hKey);
    }

    outFile << L"</NetworkDrives>\n";
    outFile.close();

    OwLog::Success(L"Network drives exported", L"RegistryExporter");
    return true;
}

bool RegistryExporter::ExportPrinters(const std::wstring& outputFile) {
    OwLog::Info(L"Exporting printers", L"RegistryExporter");

    std::wofstream outFile(outputFile);
    if (!outFile.is_open()) {
        OwLog::Error(L"Cannot create file: " + outputFile, L"RegistryExporter");
        return false;
    }

    outFile << L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\n";
    outFile << L"<Printers>\n";

    HKEY hKey;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, 
        L"Printers\\Connections", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        
        wchar_t subKeyName[MAX_PATH];
        DWORD subKeyLen;
        DWORD index = 0;

        while (true) {
            subKeyLen = MAX_PATH;
            if (RegEnumKeyExW(hKey, index++, subKeyName, &subKeyLen,
                NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;

            // Printer connection format: ,,server,printer
            std::wstring printerPath = subKeyName;
            if (printerPath.find(L",,") == 0) {
                printerPath = printerPath.substr(2); // Remove ,,
                std::replace(printerPath.begin(), printerPath.end(), L',', L'\\');
                
                outFile << L"  <Printer path=\"\\\\" << printerPath << L"\" />\n";
            }
        }

        RegCloseKey(hKey);
    }

    // Check for default printer
    wchar_t defaultPrinter[MAX_PATH] = {0};
    DWORD printerLen = MAX_PATH;
    
    HKEY hDefaultKey;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, 
        L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Windows", 
        0, KEY_READ, &hDefaultKey) == ERROR_SUCCESS) {
        
        if (RegQueryValueExW(hDefaultKey, L"Device", NULL, NULL,
            (LPBYTE)defaultPrinter, &printerLen) == ERROR_SUCCESS) {
            
            outFile << L"  <DefaultPrinter name=\"" << defaultPrinter << L"\" />\n";
        }

        RegCloseKey(hDefaultKey);
    }

    outFile << L"</Printers>\n";
    outFile.close();

    OwLog::Success(L"Printers exported", L"RegistryExporter");
    return true;
}

bool RegistryExporter::ExportUsrClassDat(
    const std::wstring& profilePath,
    const std::wstring& outputFolder) {
    
    OwLog::Info(L"Exporting UsrClass.dat", L"RegistryExporter");
    
    // UsrClass.dat location
    std::wstring usrClassSrc = profilePath + L"\\AppData\\Local\\Microsoft\\Windows\\UsrClass.dat";
    std::wstring usrClassDst = outputFolder + L"\\UsrClass.dat";
    
    if (!PathFileExistsW(usrClassSrc.c_str())) {
        OwLog::Warn(L"UsrClass.dat not found: " + usrClassSrc, L"RegistryExporter");
        return false;
    }
    
    // Try to copy directly
    if (CopyFileW(usrClassSrc.c_str(), usrClassDst.c_str(), FALSE)) {
        OwLog::Success(L"UsrClass.dat exported", L"RegistryExporter");
        return true;
    }
    
    // If locked, export HKCU\Software\Classes as fallback
    OwLog::Warn(L"UsrClass.dat locked, exporting HKCU\\Software\\Classes as fallback", L"RegistryExporter");
    return ExportBranch(L"HKEY_CURRENT_USER\\Software\\Classes", outputFolder + L"\\Classes_fallback.reg");
}

} // namespace MigrationTool

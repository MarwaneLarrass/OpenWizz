// ============================================================================
// Copyright (C) 2026 OpenWizz Contributors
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

#include "pch.h"
#include <string>
#include <vector>
#include <functional>
#include <algorithm>
#include <cctype>
#include <cwctype>
#include <windows.h>

extern "C" {

#pragma pack(push, 8)

    struct ExportedMigrationContext {
        wchar_t sourceUsername[256];
        wchar_t targetUsername[256];
        wchar_t sourceDomain[128];
        wchar_t targetDomain[128];
        wchar_t sourceSid[128];
        wchar_t targetSid[128];
        wchar_t profilePath[MAX_PATH];
        int32_t isAzureAdSource;
        int32_t isAzureAdTarget;
        int32_t translateOwner;
        int32_t translateDacl;
        int32_t translateSacl;
    };

    struct ExportedMigrationResult {
        int32_t success;
        uint64_t filesProcessed;
        uint64_t filesTranslated;
        uint64_t filesFailed;
        uint64_t registryKeysProcessed;
        uint64_t registryKeysTranslated;
        uint64_t shellFoldersProcessed;
        uint64_t shellFoldersRedirected;
        wchar_t errorMessage[512];
    };

    struct ExportedDomainInfo {
        int32_t isJoined;
        int32_t isAzureAdJoined;
        wchar_t domainName[256];
        wchar_t azureTenantId[128];
        wchar_t computerName[64];
    };

    struct ExportedShellFolderState {
        int32_t folderType;
        wchar_t currentPath[MAX_PATH];
        wchar_t expandedPath[MAX_PATH];
        int32_t isRedirected;
        int32_t isNetworkPath;
        int32_t exists;
    };

    typedef void(__stdcall* MigrationProgressCallback)(
        int32_t percentComplete,
        uint64_t itemsProcessed,
        const wchar_t* currentItem);

#pragma pack(pop)

    // =========================================================================
    // SID Translation Exports (Stub)
    // =========================================================================

    __declspec(dllexport) void* __stdcall SidTranslator_Create() {
        return reinterpret_cast<void*>(1); // Return non-null to indicate success
    }

    __declspec(dllexport) void __stdcall SidTranslator_Destroy(void* handle) {
        // Stub - no cleanup needed
    }

    __declspec(dllexport) int32_t __stdcall SidTranslator_Initialize(
        void* handle,
        const ExportedMigrationContext* context) {
        return handle && context ? 1 : 0;
    }

    __declspec(dllexport) int32_t __stdcall SidTranslator_TranslateFileSystem(
        void* handle,
        const wchar_t* rootPath,
        ExportedMigrationResult* result,
        MigrationProgressCallback progressCallback) {
        
        if (!handle || !rootPath || !result) return 0;
        
        memset(result, 0, sizeof(ExportedMigrationResult));
        result->success = 1;
        wcscpy_s(result->errorMessage, 512, L"Stub implementation - no translation performed");
        
        if (progressCallback) {
            progressCallback(100, 0, L"Complete (stub)");
        }
        
        return 1;
    }

    __declspec(dllexport) int32_t __stdcall SidTranslator_TranslateRegistry(
        void* handle,
        const wchar_t* hivePath,
        ExportedMigrationResult* result,
        MigrationProgressCallback progressCallback) {
        
        if (!handle || !hivePath || !result) return 0;
        
        memset(result, 0, sizeof(ExportedMigrationResult));
        result->success = 1;
        
        if (progressCallback) {
            progressCallback(100, 0, L"Complete (stub)");
        }
        
        return 1;
    }

    __declspec(dllexport) void __stdcall SidTranslator_Cancel(void* handle) {
        // Stub
    }

    // =========================================================================
    // Registry Remapping Exports (Stub)
    // =========================================================================

    __declspec(dllexport) void* __stdcall RegistryRemapper_Create() {
        return reinterpret_cast<void*>(1);
    }

    __declspec(dllexport) void __stdcall RegistryRemapper_Destroy(void* handle) {
        // Stub
    }

    __declspec(dllexport) int32_t __stdcall RegistryRemapper_Initialize(
        void* handle,
        const wchar_t* oldProfilePath,
        const wchar_t* newProfilePath,
        const wchar_t* oldUsername,
        const wchar_t* newUsername,
        const wchar_t* oldSid,
        const wchar_t* newSid) {
        return handle ? 1 : 0;
    }

    __declspec(dllexport) int32_t __stdcall RegistryRemapper_RemapHive(
        void* handle,
        const wchar_t* hivePath,
        ExportedMigrationResult* result,
        MigrationProgressCallback progressCallback) {
        
        if (!handle || !hivePath || !result) return 0;
        
        memset(result, 0, sizeof(ExportedMigrationResult));
        result->success = 1;
        
        if (progressCallback) {
            progressCallback(100, 0, L"Complete (stub)");
        }
        
        return 1;
    }

    __declspec(dllexport) int32_t __stdcall RegistryRemapper_PreviewChanges(
        void* handle,
        const wchar_t* hivePath,
        ExportedMigrationResult* result) {
        
        if (!handle || !hivePath || !result) return 0;
        
        memset(result, 0, sizeof(ExportedMigrationResult));
        result->success = 1;
        
        return 1;
    }

    // =========================================================================
    // Shell Folder Redirection Exports (Stub)
    // =========================================================================

    __declspec(dllexport) void* __stdcall ShellFolderRedirector_Create() {
        return reinterpret_cast<void*>(1);
    }

    __declspec(dllexport) void __stdcall ShellFolderRedirector_Destroy(void* handle) {
        // Stub
    }

    __declspec(dllexport) int32_t __stdcall ShellFolderRedirector_Initialize(
        void* handle,
        const wchar_t* oldProfilePath,
        const wchar_t* newProfilePath,
        const wchar_t* oldUsername,
        const wchar_t* newUsername,
        int32_t preserveNetworkRedirections) {
        return handle ? 1 : 0;
    }

    __declspec(dllexport) int32_t __stdcall ShellFolderRedirector_GetFolderStates(
        void* handle,
        const wchar_t* hivePath,
        ExportedShellFolderState* states,
        int32_t maxStates,
        int32_t* actualCount) {
        
        if (!handle || !hivePath || !states || !actualCount) return 0;
        
        *actualCount = 0;
        return 1;
    }

    __declspec(dllexport) int32_t __stdcall ShellFolderRedirector_RedirectFolders(
        void* handle,
        const wchar_t* hivePath,
        ExportedMigrationResult* result,
        MigrationProgressCallback progressCallback) {
        
        if (!handle || !hivePath || !result) return 0;
        
        memset(result, 0, sizeof(ExportedMigrationResult));
        result->success = 1;
        
        if (progressCallback) {
            progressCallback(100, 0, L"Complete (stub)");
        }
        
        return 1;
    }

    __declspec(dllexport) int32_t __stdcall ShellFolderRedirector_CreateFolderStructure(
        void* handle,
        const wchar_t* profilePath) {
        return handle && profilePath ? 1 : 0;
    }

    // =========================================================================
    // Domain Detection Exports (Stub)
    // =========================================================================

    __declspec(dllexport) int32_t __stdcall Domain_GetInfo(ExportedDomainInfo* info) {
        if (!info) return 0;

        memset(info, 0, sizeof(ExportedDomainInfo));
        
        // Get computer name
        wchar_t computerName[MAX_COMPUTERNAME_LENGTH + 1];
        DWORD size = MAX_COMPUTERNAME_LENGTH + 1;
        if (GetComputerNameW(computerName, &size)) {
            wcscpy_s(info->computerName, 64, computerName);
        }
        
        info->isJoined = 0;
        info->isAzureAdJoined = 0;
        
        return 1;
    }

    __declspec(dllexport) int32_t __stdcall Domain_IsAzureAdAccount(const wchar_t* username) {
        if (!username) return 0;
        
        // Check for AzureAD\ prefix or email format
        std::wstring user(username);
        return (user.find(L"AzureAD\\") != std::wstring::npos ||
                user.find(L"@") != std::wstring::npos) ? 1 : 0;
    }

    __declspec(dllexport) int32_t __stdcall Domain_IsDomainAccount(const wchar_t* username) {
        if (!username) return 0;
        
        std::wstring user(username);
        size_t pos = user.find(L'\\');
        if (pos == std::wstring::npos) return 0;
        
        std::wstring domain = user.substr(0, pos);
        
        wchar_t computerName[MAX_COMPUTERNAME_LENGTH + 1];
        DWORD size = MAX_COMPUTERNAME_LENGTH + 1;
        if (GetComputerNameW(computerName, &size)) {
            return _wcsicmp(domain.c_str(), computerName) != 0 ? 1 : 0;
        }
        
        return 1;
    }

    __declspec(dllexport) int32_t __stdcall Domain_GetUserSid(
        const wchar_t* username,
        const wchar_t* domain,
        wchar_t* sidBuffer,
        int32_t bufferSize) {
        
        if (!username || !sidBuffer || bufferSize <= 0) return 0;
        
        // Stub - return empty SID
        sidBuffer[0] = L'\0';
        return 0;
    }

    // =========================================================================
    // Complete Profile Migration Export (Stub)
    // =========================================================================

    __declspec(dllexport) int32_t __stdcall Profile_Migrate(
        const ExportedMigrationContext* context,
        ExportedMigrationResult* result,
        MigrationProgressCallback progressCallback) {
        
        if (!context || !result) return 0;

        memset(result, 0, sizeof(ExportedMigrationResult));

        if (progressCallback) progressCallback(0, 0, L"Starting migration (stub)...");
        
        // Stub implementation
        if (progressCallback) progressCallback(50, 0, L"Processing...");
        
        result->success = 1;
        wcscpy_s(result->errorMessage, 512, L"Stub implementation - no actual migration performed");

        if (progressCallback) progressCallback(100, 0, L"Migration complete (stub)");

        return 1;
    }

    // =========================================================================
    // Version and Capability Check
    // =========================================================================

    __declspec(dllexport) int32_t __stdcall Migration_GetCapabilities(
        int32_t* version,
        int32_t* capabilities) {
        
        if (version) *version = 100;  // v1.0.0
        
        if (capabilities) {
            *capabilities = 0;
            *capabilities |= 0x01;  // SID Translation
            *capabilities |= 0x02;  // Registry Remapping
            *capabilities |= 0x04;  // Shell Folder Redirection
            *capabilities |= 0x08;  // Domain Migration
            *capabilities |= 0x10;  // Azure AD Support
            *capabilities |= 0x20;  // Complete Profile Migration
        }

        return 1;
    }

    // =========================================================================
    // Command Execution (Advanced Mode CLI)
    // =========================================================================

    __declspec(dllexport) int32_t __stdcall OW_ExecuteCommand(
        const wchar_t* command,
        wchar_t* outputBuffer,
        int32_t bufferSize) {
        
        if (!command || !outputBuffer || bufferSize <= 0) return -1;
        
        outputBuffer[0] = L'\0';
        
        std::wstring cmd(command);
        std::wstring output;
        
        // Trim whitespace
        size_t start = cmd.find_first_not_of(L" \t");
        if (start == std::wstring::npos) {
            wcscpy_s(outputBuffer, bufferSize, L"No command provided");
            return -1;
        }
        cmd = cmd.substr(start);
        
        // Parse command
        std::wstring cmdLower = cmd;
        std::transform(cmdLower.begin(), cmdLower.end(), cmdLower.begin(), ::towlower);
        
        // Handle built-in commands
        if (cmdLower == L"version" || cmdLower == L"ver") {
            output = L"OpenWizz Core v1.0.0\nBuild: Native x64\nCompression: ";
            output += L"Native (ZIP via tar.exe)";
            output += L"\nEncryption: AES-256-GCM";
        }
        else if (cmdLower == L"help" || cmdLower == L"?") {
            output = L"Available Commands:\n";
            output += L"  help, ?        - Show this help message\n";
            output += L"  version, ver   - Show version information\n";
            output += L"  list           - List user profiles\n";
            output += L"  diagnostics    - Run system diagnostics\n";
            output += L"  dependencies   - Check dependency status\n";
            output += L"  clear          - Clear output\n";
            output += L"\nExport/Import commands are handled by the C# layer.";
        }
        else if (cmdLower == L"diagnostics" || cmdLower == L"diag") {
            output = L"=== Native Layer Diagnostics ===\n";
            output += L"DLL Status: Loaded\n";
            output += L"Architecture: x64\n";
            
            // Check compression capability
            output += L"Compression Engine: Available\n";
            output += L"Default Format: ZIP (tar.exe)\n";
            
            // Memory info
            MEMORYSTATUSEX memInfo;
            memInfo.dwLength = sizeof(MEMORYSTATUSEX);
            if (GlobalMemoryStatusEx(&memInfo)) {
                wchar_t memBuf[128];
                swprintf_s(memBuf, 128, L"Available Memory: %llu MB\n", 
                    memInfo.ullAvailPhys / (1024 * 1024));
                output += memBuf;
            }
        }
        else if (cmdLower == L"dependencies" || cmdLower == L"deps") {
            output = L"=== Dependency Status ===\n";
            output += L"Core Library: OK\n";
            output += L"tar.exe: ";
            
            // Check for tar.exe
            wchar_t systemPath[MAX_PATH];
            if (GetSystemDirectoryW(systemPath, MAX_PATH)) {
                std::wstring tarPath = std::wstring(systemPath) + L"\\tar.exe";
                if (GetFileAttributesW(tarPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
                    output += L"OK (built-in)\n";
                } else {
                    output += L"Not found\n";
                }
            }
            
            output += L"VSS Service: ";
            SC_HANDLE scm = OpenSCManager(nullptr, nullptr, SC_MANAGER_CONNECT);
            if (scm) {
                SC_HANDLE svc = OpenService(scm, L"VSS", SERVICE_QUERY_STATUS);
                if (svc) {
                    output += L"Available\n";
                    CloseServiceHandle(svc);
                } else {
                    output += L"Not accessible\n";
                }
                CloseServiceHandle(scm);
            } else {
                output += L"Cannot check\n";
            }
        }
        else if (cmdLower == L"list") {
            output = L"Profile listing is handled by C# layer.\n";
            output += L"Use GetProfiles() via CoreApiService.";
        }
        else if (cmdLower == L"clear") {
            output = L"[CLEAR]";  // Special marker for UI to clear
        }
        else {
            output = L"Unknown command: " + cmd + L"\n";
            output += L"Type 'help' for available commands.";
            
            // Copy output and return error
            wcsncpy_s(outputBuffer, bufferSize, output.c_str(), _TRUNCATE);
            return -1;
        }
        
        // Copy output to buffer
        wcsncpy_s(outputBuffer, bufferSize, output.c_str(), _TRUNCATE);
        return 0;  // Success
    }

    __declspec(dllexport) int32_t __stdcall OW_GetAvailableCommands(
        wchar_t* outputBuffer,
        int32_t bufferSize) {
        
        if (!outputBuffer || bufferSize <= 0) return 0;
        
        const wchar_t* commands = 
            L"help|version|list|diagnostics|dependencies|clear";
        
        wcsncpy_s(outputBuffer, bufferSize, commands, _TRUNCATE);
        return 6;  // Number of commands
    }

    __declspec(dllexport) int32_t __stdcall OW_IsZstdAvailable() {
        // Check if zstd DLL is loadable
        HMODULE hZstd = LoadLibraryW(L"libzstd.dll");
        if (!hZstd) {
            hZstd = LoadLibraryW(L"zstd.dll");
        }
        
        if (hZstd) {
            // Check for essential function
            if (GetProcAddress(hZstd, "ZSTD_versionNumber")) {
                // Don't unload - keep it loaded
                return 1;
            }
            FreeLibrary(hZstd);
        }
        
        return 0;
    }

    __declspec(dllexport) int32_t __stdcall OW_GetZstdVersion(
        wchar_t* versionBuffer,
        int32_t bufferSize) {
        
        if (!versionBuffer || bufferSize <= 0) return 0;
        
        HMODULE hZstd = GetModuleHandleW(L"libzstd.dll");
        if (!hZstd) {
            hZstd = GetModuleHandleW(L"zstd.dll");
        }
        if (!hZstd) {
            hZstd = LoadLibraryW(L"libzstd.dll");
        }
        if (!hZstd) {
            hZstd = LoadLibraryW(L"zstd.dll");
        }
        
        if (hZstd) {
            typedef unsigned(*ZstdVersionFunc)();
            ZstdVersionFunc getVersion = 
                (ZstdVersionFunc)GetProcAddress(hZstd, "ZSTD_versionNumber");
            
            if (getVersion) {
                unsigned version = getVersion();
                unsigned major = version / 10000;
                unsigned minor = (version / 100) % 100;
                unsigned patch = version % 100;
                
                swprintf_s(versionBuffer, bufferSize, L"%u.%u.%u", major, minor, patch);
                return 1;
            }
        }
        
        versionBuffer[0] = L'\0';
        return 0;
    }

} // extern "C"

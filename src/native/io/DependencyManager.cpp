// ============================================================================
// DependencyManager.cpp
// Automatic dependency installation and update system for OpenWizz
// 
// Copyright (c) 2025 - OpenWizz
// ============================================================================

#include "../include/DependencyManager.hpp"
#include "../include/Logging.hpp"
#include <windows.h>
#include <wininet.h>
#include <shlwapi.h>
#include <iostream>
#include <sstream>
#include <filesystem>
#include <regex>

#pragma comment(lib, "wininet.lib")
#pragma comment(lib, "shlwapi.lib")

namespace MigrationTool {

    // =========================================================================
    // Known Dependencies Configuration
    // =========================================================================

    const DependencyInfo DEPENDENCY_7ZIP = {
        L"7-Zip",                                    // name
        L"7z.exe",                                   // executable
        L"7zip.7zip",                                // wingetId
        L"7zip",                                     // chocoId
        L"https://www.7-zip.org/a/7z2408-x64.exe",  // downloadUrl
        L"/S",                                       // installerArgs (silent)
        L"",                                         // version (detected)
        DependencyStatus::NotInstalled,              // status
        true,                                        // required
        true                                         // internetRequired
    };

    const DependencyInfo DEPENDENCY_TAR = {
        L"Windows Tar",
        L"tar.exe",
        L"",                    // Built into Windows 10+
        L"",
        L"",
        L"",
        L"",
        DependencyStatus::NotInstalled,
        true,
        false                   // Built-in, no internet needed
    };

    // =========================================================================
    // DependencyManager Implementation
    // =========================================================================

    DependencyManager::DependencyManager()
        : m_progressCallback(nullptr) {
    }

    DependencyManager::~DependencyManager() {
    }

    // =========================================================================
    // Public Methods
    // =========================================================================

    DependencyCheckResult DependencyManager::CheckDependencies() {
        DependencyCheckResult result;
        result.success = true;
        result.internetAvailable = IsInternetAvailable();
        result.availableManager = GetAvailablePackageManager();

        try {
            // Check 7-Zip
            auto sevenZipInfo = CheckSevenZip();
            result.dependencies.push_back(sevenZipInfo);

            // Check tar (built into Windows 10+)
            auto tarInfo = CheckTar();
            result.dependencies.push_back(tarInfo);

            // Determine overall status
            int missing = 0;
            int outdated = 0;

            for (const auto& dep : result.dependencies) {
                if (dep.required) {
                    if (dep.status == DependencyStatus::NotInstalled) {
                        missing++;
                    } else if (dep.status == DependencyStatus::UpdateAvailable) {
                        outdated++;
                    }
                }
            }

            if (missing > 0) {
                result.message = L"Missing " + std::to_wstring(missing) + L" required dependencies";
            } else if (outdated > 0) {
                result.message = L"Updates available for " + std::to_wstring(outdated) + L" dependencies";
            } else {
                result.message = L"All dependencies satisfied";
            }

        } catch (const std::exception& e) {
            result.success = false;
            result.message = L"Dependency check failed: " + 
                            std::wstring(e.what(), e.what() + strlen(e.what()));
        }

        return result;
    }

    DependencyInstallResult DependencyManager::InstallDependencies(
        bool interactive,
        bool updateExisting) {

        DependencyInstallResult result;
        result.success = false;
        result.installed = 0;
        result.updated = 0;
        result.failed = 0;

        try {
            // Check current status
            auto checkResult = CheckDependencies();

            if (!checkResult.success) {
                result.message = L"Failed to check dependencies";
                return result;
            }

            // Filter dependencies that need action
            std::vector<DependencyInfo> toInstall;
            std::vector<DependencyInfo> toUpdate;

            for (const auto& dep : checkResult.dependencies) {
                if (dep.status == DependencyStatus::NotInstalled && dep.required) {
                    toInstall.push_back(dep);
                } else if (dep.status == DependencyStatus::UpdateAvailable && updateExisting) {
                    toUpdate.push_back(dep);
                }
            }

            // Nothing to do?
            if (toInstall.empty() && toUpdate.empty()) {
                result.success = true;
                result.message = L"All dependencies are up to date";
                return result;
            }

            // Check internet if needed
            bool internetNeeded = false;
            for (const auto& dep : toInstall) {
                if (dep.internetRequired) {
                    internetNeeded = true;
                    break;
                }
            }
            for (const auto& dep : toUpdate) {
                if (dep.internetRequired) {
                    internetNeeded = true;
                    break;
                }
            }

            if (internetNeeded && !checkResult.internetAvailable) {
                result.message = L"Internet connection required for installation but not available";
                result.errors.push_back(L"No internet connection detected");
                return result;
            }

            // Interactive mode - ask user
            if (interactive) {
                std::vector<DependencyInfo> allDeps = toInstall;
                allDeps.insert(allDeps.end(), toUpdate.begin(), toUpdate.end());

                // Show internet requirement warning BEFORE prompting
                if (internetNeeded) {
                    std::wcout << L"\n";
                    std::wcout << L"??????????????????????????????????????????????????????????????\n";
                    std::wcout << L"?  INTERNET CONNECTION REQUIRED                              ?\n";
                    std::wcout << L"??????????????????????????????????????????????????????????????\n";
                    std::wcout << L"?  The following operations require internet access:         ?\n";
                    std::wcout << L"?  - Download and install 7-Zip                              ?\n";
                    std::wcout << L"?  - Check for updates                                       ?\n";
                    std::wcout << L"?                                                            ?\n";
                    std::wcout << L"?  Estimated download size: ~1-2 MB                          ?\n";
                    std::wcout << L"??????????????????????????????????????????????????????????????\n";
                    std::wcout << std::endl;
                }

                if (!PromptUserForInstallation(allDeps, updateExisting)) {
                    result.message = L"Installation cancelled by user";
                    return result;
                }
            }

            // Install missing dependencies
            int current = 0;
            int total = static_cast<int>(toInstall.size() + toUpdate.size());

            for (const auto& dep : toInstall) {
                current++;
                ReportProgress(L"Installing " + dep.name, current, total, 
                             (current * 100) / total);

                auto installResult = InstallDependency(dep.name, false);

                if (installResult.success) {
                    result.installed++;
                    OwLog::Success(L"Installed: " + dep.name, L"Dependencies");
                } else {
                    result.failed++;
                    result.errors.push_back(L"Failed to install " + dep.name + 
                                          L": " + installResult.error.message);
                    OwLog::Error(L"Failed to install: " + dep.name + 
                               L" - " + installResult.error.message, L"Dependencies");
                }
            }

            // Update existing dependencies
            for (const auto& dep : toUpdate) {
                current++;
                ReportProgress(L"Updating " + dep.name, current, total,
                             (current * 100) / total);

                auto updateResult = InstallDependency(dep.name, true);

                if (updateResult.success) {
                    result.updated++;
                    OwLog::Success(L"Updated: " + dep.name, L"Dependencies");
                } else {
                    result.failed++;
                    result.errors.push_back(L"Failed to update " + dep.name + 
                                          L": " + updateResult.error.message);
                    OwLog::Error(L"Failed to update: " + dep.name + 
                               L" - " + updateResult.error.message, L"Dependencies");
                }
            }

            // Generate result message
            result.success = (result.failed == 0);

            if (result.success) {
                std::wstringstream msg;
                if (result.installed > 0 && result.updated > 0) {
                    msg << L"Installed " << result.installed 
                        << L" and updated " << result.updated 
                        << L" dependencies successfully";
                } else if (result.installed > 0) {
                    msg << L"Installed " << result.installed 
                        << L" dependencies successfully";
                } else if (result.updated > 0) {
                    msg << L"Updated " << result.updated 
                        << L" dependencies successfully";
                }
                result.message = msg.str();
            } else {
                std::wstringstream msg;
                msg << L"Completed with " << result.failed << L" failures";
                result.message = msg.str();
            }

        } catch (const std::exception& e) {
            result.success = false;
            result.message = L"Installation failed: " + 
                            std::wstring(e.what(), e.what() + strlen(e.what()));
            result.errors.push_back(result.message);
        }

        return result;
    }

    OwResult DependencyManager::InstallDependency(
        const std::wstring& dependencyName,
        bool forceUpdate) {

        OwResult result;
        result.success = false;

        try {
            // Get dependency info
            DependencyInfo dep;

            if (dependencyName == L"7-Zip" || dependencyName == L"7zip") {
                dep = DEPENDENCY_7ZIP;
            } else if (dependencyName == L"tar" || dependencyName == L"Windows Tar") {
                dep = DEPENDENCY_TAR;
            } else {
                result.error.code = OwErrorCode::INVALID_PARAMETER;
                result.error.message = L"Unknown dependency: " + dependencyName;
                return result;
            }

            // Check if already installed
            if (!forceUpdate) {
                auto currentInfo = (dep.name == L"7-Zip") ? CheckSevenZip() : CheckTar();
                if (currentInfo.status == DependencyStatus::UpToDate ||
                    currentInfo.status == DependencyStatus::Installed) {
                    result.success = true;
                    result.error.message = dep.name + L" is already installed";
                    return result;
                }
            }

            // Try package managers in order
            auto manager = GetAvailablePackageManager();

            switch (manager) {
            case PackageManager::Winget:
                result = InstallViaWinget(dep, forceUpdate);
                break;

            case PackageManager::Chocolatey:
                result = InstallViaChocolatey(dep, forceUpdate);
                break;

            case PackageManager::DirectDownload:
                result = InstallViaDirect(dep);
                break;

            default:
                result.error.code = OwErrorCode::OPERATION_NOT_SUPPORTED;
                result.error.message = L"No package manager available";
                break;
            }

        } catch (const std::exception& e) {
            result.success = false;
            result.error.code = OwErrorCode::INTERNAL_EXCEPTION;
            result.error.message = L"Exception: " + 
                                  std::wstring(e.what(), e.what() + strlen(e.what()));
        }

        return result;
    }

    bool DependencyManager::IsInternetAvailable() {
        // Quick check using InternetCheckConnection
        if (InternetCheckConnectionW(L"https://www.microsoft.com", 
                                     FLAG_ICC_FORCE_CONNECTION, 0)) {
            return true;
        }

        // Fallback: check network connectivity
        DWORD flags = 0;
        if (InternetGetConnectedState(&flags, 0)) {
            return (flags & INTERNET_CONNECTION_LAN) || 
                   (flags & INTERNET_CONNECTION_MODEM) ||
                   (flags & INTERNET_CONNECTION_PROXY);
        }

        return false;
    }

    PackageManager DependencyManager::GetAvailablePackageManager() {
        if (IsWingetAvailable()) {
            return PackageManager::Winget;
        }

        if (IsChocolateyAvailable()) {
            return PackageManager::Chocolatey;
        }

        return PackageManager::DirectDownload;
    }

    void DependencyManager::SetProgressCallback(DependencyProgressCallback callback) {
        m_progressCallback = callback;
    }

    std::vector<DependencyInfo> DependencyManager::GetKnownDependencies() const {
        return {
            DEPENDENCY_7ZIP,
            DEPENDENCY_TAR
        };
    }

    // =========================================================================
    // Private Methods - Package Manager Detection
    // =========================================================================

    bool DependencyManager::IsWingetAvailable() {
        std::wstring output;
        auto result = ExecuteCommand(L"winget --version", output, 5000);
        return result.success;
    }

    bool DependencyManager::IsChocolateyAvailable() {
        std::wstring output;
        auto result = ExecuteCommand(L"choco --version", output, 5000);
        return result.success;
    }

    // =========================================================================
    // Private Methods - Dependency Checks
    // =========================================================================

    DependencyInfo DependencyManager::CheckSevenZip() {
        DependencyInfo info = DEPENDENCY_7ZIP;

        // Check if executable exists in PATH
        if (IsExecutableInPath(L"7z.exe")) {
            info.status = DependencyStatus::Installed;
            info.version = Get7ZipVersion();

            // Could add version comparison here to detect updates
            // For now, just mark as up-to-date if installed
            info.status = DependencyStatus::UpToDate;
        } else {
            info.status = DependencyStatus::NotInstalled;
        }

        return info;
    }

    DependencyInfo DependencyManager::CheckTar() {
        DependencyInfo info = DEPENDENCY_TAR;

        // tar.exe is built into Windows 10 1809+
        if (IsExecutableInPath(L"tar.exe")) {
            info.status = DependencyStatus::UpToDate;
            info.version = GetTarVersion();
        } else {
            // On older Windows, tar is not available
            info.status = DependencyStatus::NotInstalled;
            info.required = false;  // Not strictly required if 7z is available
        }

        return info;
    }

    // =========================================================================
    // Private Methods - Installation
    // =========================================================================

    OwResult DependencyManager::InstallViaWinget(
        const DependencyInfo& dep,
        bool update) {

        OwResult result;

        if (dep.wingetId.empty()) {
            result.error.code = OwErrorCode::OPERATION_NOT_SUPPORTED;
            result.error.message = L"No winget ID configured for " + dep.name;
            return result;
        }

        std::wstring command;
        if (update) {
            command = L"winget upgrade --id " + dep.wingetId + 
                     L" --silent --accept-package-agreements --accept-source-agreements";
        } else {
            command = L"winget install --id " + dep.wingetId + 
                     L" --silent --accept-package-agreements --accept-source-agreements";
        }

        std::wstring output;
        result = ExecuteCommand(command, output, 600000);  // 10 minute timeout

        if (!result.success) {
            result.error.message = L"Winget installation failed: " + output;
        }

        return result;
    }

    OwResult DependencyManager::InstallViaChocolatey(
        const DependencyInfo& dep,
        bool update) {

        OwResult result;

        if (dep.chocoId.empty()) {
            result.error.code = OwErrorCode::OPERATION_NOT_SUPPORTED;
            result.error.message = L"No chocolatey ID configured for " + dep.name;
            return result;
        }

        std::wstring command;
        if (update) {
            command = L"choco upgrade " + dep.chocoId + L" -y";
        } else {
            command = L"choco install " + dep.chocoId + L" -y";
        }

        std::wstring output;
        result = ExecuteCommand(command, output, 600000);

        if (!result.success) {
            result.error.message = L"Chocolatey installation failed: " + output;
        }

        return result;
    }

    OwResult DependencyManager::InstallViaDirect(const DependencyInfo& dep) {
        OwResult result;
        result.error.code = OwErrorCode::OPERATION_NOT_SUPPORTED;
        result.error.message = L"Direct download not yet implemented. "
                              L"Please install " + dep.name + L" manually from: " + 
                              dep.downloadUrl;
        return result;
    }

    // =========================================================================
    // Private Methods - Version Detection
    // =========================================================================

    std::wstring DependencyManager::Get7ZipVersion() {
        std::wstring output;
        auto result = ExecuteCommand(L"7z", output, 5000);

        if (result.success && !output.empty()) {
            // Extract version from output (e.g., "7-Zip 24.08")
            std::wregex versionRegex(L"7-Zip\\s+([0-9.]+)");
            std::wsmatch match;

            if (std::regex_search(output, match, versionRegex) && match.size() > 1) {
                return match[1].str();
            }
        }

        return L"Unknown";
    }

    std::wstring DependencyManager::GetTarVersion() {
        std::wstring output;
        auto result = ExecuteCommand(L"tar --version", output, 5000);

        if (result.success && !output.empty()) {
            // Extract version from output
            std::wregex versionRegex(L"bsdtar\\s+([0-9.]+)");
            std::wsmatch match;

            if (std::regex_search(output, match, versionRegex) && match.size() > 1) {
                return match[1].str();
            }
        }

        return L"Unknown";
    }

    bool DependencyManager::IsExecutableInPath(const std::wstring& executable) {
        wchar_t path[MAX_PATH];
        return SearchPathW(NULL, executable.c_str(), NULL, MAX_PATH, path, NULL) != 0;
    }

    std::wstring DependencyManager::FindExecutablePath(const std::wstring& executable) {
        wchar_t path[MAX_PATH];
        if (SearchPathW(NULL, executable.c_str(), NULL, MAX_PATH, path, NULL) != 0) {
            return std::wstring(path);
        }
        return L"";
    }

    // =========================================================================
    // Private Methods - User Interaction
    // =========================================================================

    bool DependencyManager::PromptUserForInstallation(
        const std::vector<DependencyInfo>& deps,
        bool updateMode) {

        std::wcout << L"\n";
        std::wcout << L"??????????????????????????????????????????????????????????????\n";
        
        if (updateMode) {
            std::wcout << L"?  DEPENDENCY UPDATES AVAILABLE                              ?\n";
        } else {
            std::wcout << L"?  MISSING DEPENDENCIES DETECTED                             ?\n";
        }
        
        std::wcout << L"??????????????????????????????????????????????????????????????\n";

        for (const auto& dep : deps) {
            std::wcout << L"?  � " << std::left << std::setw(54) << dep.name << L"?\n";
            
            if (!dep.version.empty() && dep.version != L"Unknown") {
                std::wcout << L"?    Current: " << std::left << std::setw(45) 
                          << dep.version << L"?\n";
            }
        }

        std::wcout << L"??????????????????????????????????????????????????????????????\n";
        std::wcout << L"?  These components are required for full functionality.     ?\n";
        std::wcout << L"?  Install now? (Y/N):                                       ?\n";
        std::wcout << L"??????????????????????????????????????????????????????????????\n";
        std::wcout << L"> ";

        std::wstring input;
        std::getline(std::wcin, input);

        return !input.empty() && (input[0] == L'Y' || input[0] == L'y');
    }

    void DependencyManager::ReportProgress(
        const std::wstring& operation,
        int current,
        int total,
        int percent) {

        if (m_progressCallback) {
            m_progressCallback(operation, current, total, percent);
        } else {
            // Console output
            std::wcout << L"\r[" << percent << L"%] " << operation 
                      << L" (" << current << L"/" << total << L")    ";
            std::wcout.flush();
        }
    }

    // =========================================================================
    // Private Methods - Command Execution
    // =========================================================================

    OwResult DependencyManager::ExecuteCommand(
        const std::wstring& command,
        std::wstring& output,
        DWORD timeoutMs) {

        OwResult result;
        result.success = false;

        SECURITY_ATTRIBUTES sa;
        sa.nLength = sizeof(SECURITY_ATTRIBUTES);
        sa.bInheritHandle = TRUE;
        sa.lpSecurityDescriptor = NULL;

        HANDLE hStdOutRead = NULL, hStdOutWrite = NULL;

        if (!CreatePipe(&hStdOutRead, &hStdOutWrite, &sa, 0)) {
            result.error.code = OwErrorCode::SYSTEM_ERROR;
            result.error.message = L"Failed to create pipe";
            return result;
        }

        SetHandleInformation(hStdOutRead, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOW si;
        PROCESS_INFORMATION pi;
        ZeroMemory(&si, sizeof(si));
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdOutput = hStdOutWrite;
        si.hStdError = hStdOutWrite;
        si.hStdInput = NULL;

        ZeroMemory(&pi, sizeof(pi));

        std::vector<wchar_t> cmdBuf(command.begin(), command.end());
        cmdBuf.push_back(0);

        if (!CreateProcessW(NULL, cmdBuf.data(), NULL, NULL, TRUE,
                           CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
            CloseHandle(hStdOutRead);
            CloseHandle(hStdOutWrite);
            result.error.code = OwErrorCode::SYSTEM_ERROR;
            result.error.message = L"Failed to create process";
            return result;
        }

        CloseHandle(hStdOutWrite);

        // Read output
        char buffer[4096];
        DWORD bytesRead;
        std::string stdoutData;

        while (ReadFile(hStdOutRead, buffer, sizeof(buffer) - 1, &bytesRead, NULL) && bytesRead > 0) {
            buffer[bytesRead] = '\0';
            stdoutData.append(buffer, bytesRead);
        }

        CloseHandle(hStdOutRead);

        // Wait for process
        DWORD waitResult = WaitForSingleObject(pi.hProcess, timeoutMs);

        if (waitResult == WAIT_TIMEOUT) {
            TerminateProcess(pi.hProcess, ERROR_TIMEOUT);
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
            result.error.code = OwErrorCode::OPERATION_TIMEOUT;
            result.error.message = L"Command execution timeout";
            return result;
        }

        DWORD exitCode = 0;
        GetExitCodeProcess(pi.hProcess, &exitCode);

        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);

        // Convert output to wstring
        int sizeNeeded = MultiByteToWideChar(CP_UTF8, 0, stdoutData.c_str(),
                                             static_cast<int>(stdoutData.size()), NULL, 0);
        if (sizeNeeded > 0) {
            output.resize(sizeNeeded);
            MultiByteToWideChar(CP_UTF8, 0, stdoutData.c_str(),
                               static_cast<int>(stdoutData.size()), &output[0], sizeNeeded);
        }

        result.success = (exitCode == 0);
        if (!result.success) {
            result.error.code = OwErrorCode::EXTERNAL_TOOL_ERROR;
            result.error.message = L"Command failed with exit code: " + std::to_wstring(exitCode);
        }

        return result;
    }

    // =========================================================================
    // Helper Functions
    // =========================================================================

    DependencyInstallResult PerformFirstLaunchSetup(bool silent) {
        DependencyManager manager;

        // Check dependencies
        auto checkResult = manager.CheckDependencies();

        // If all satisfied, nothing to do
        bool allSatisfied = true;
        for (const auto& dep : checkResult.dependencies) {
            if (dep.required && dep.status == DependencyStatus::NotInstalled) {
                allSatisfied = false;
                break;
            }
        }

        if (allSatisfied) {
            DependencyInstallResult result;
            result.success = true;
            result.message = L"All dependencies satisfied";
            return result;
        }

        // If silent mode, don't prompt - just fail
        if (silent) {
            DependencyInstallResult result;
            result.success = false;
            result.message = L"Dependencies required but running in silent mode";
            return result;
        }

        // Interactive mode - show what's needed and ask user
        std::wcout << L"\n";
        std::wcout << L"??????????????????????????????????????????????????????????????\n";
        std::wcout << L"?  DEPENDENCY UPDATES AVAILABLE                              ?\n";
        std::wcout << L"??????????????????????????????????????????????????????????????\n";
        
        for (const auto& dep : checkResult.dependencies) {
            if (dep.required && dep.status == DependencyStatus::NotInstalled) {
                std::wcout << L"?  � " << std::left << std::setw(54) << dep.name << L"?\n";
            }
        }
        
        std::wcout << L"??????????????????????????????????????????????????????????????\n";
        std::wcout << L"?  These components are required for full functionality.     ?\n";
        
        // Show internet warning if needed
        bool internetNeeded = false;
        for (const auto& dep : checkResult.dependencies) {
            if (dep.required && dep.status == DependencyStatus::NotInstalled && dep.internetRequired) {
                internetNeeded = true;
                break;
            }
        }
        
        if (internetNeeded) {
            if (!checkResult.internetAvailable) {
                std::wcout << L"?                                                            ?\n";
                std::wcout << L"?  WARNING: Internet connection required but not available!  ?\n";
            } else {
                std::wcout << L"?  Internet connection required (~1-2 MB download)           ?\n";
            }
        }
        
        std::wcout << L"?                                                            ?\n";
        std::wcout << L"?  Install now? (Y/N):                                       ?\n";
        std::wcout << L"??????????????????????????????????????????????????????????????\n";
        std::wcout << L"> ";

        std::wstring input;
        std::getline(std::wcin, input);
        
        if (input.empty() || (input[0] != L'Y' && input[0] != L'y')) {
            DependencyInstallResult result;
            result.success = false;
            result.message = L"Installation cancelled by user";
            return result;
        }

        // User confirmed - perform installation in NON-interactive mode (no more prompts)
        return manager.InstallDependencies(false, true);
    }

    bool AreAllDependenciesSatisfied() {
        DependencyManager manager;
        auto result = manager.CheckDependencies();

        for (const auto& dep : result.dependencies) {
            if (dep.required && dep.status == DependencyStatus::NotInstalled) {
                return false;
            }
        }

        return true;
    }

    std::wstring GetDependencyStatusMessage(const DependencyInfo& dep) {
        std::wstringstream msg;
        msg << dep.name << L": ";

        switch (dep.status) {
        case DependencyStatus::NotInstalled:
            msg << L"Not installed";
            break;
        case DependencyStatus::Installed:
            msg << L"Installed";
            if (!dep.version.empty() && dep.version != L"Unknown") {
                msg << L" (version " << dep.version << L")";
            }
            break;
        case DependencyStatus::UpToDate:
            msg << L"Up to date";
            if (!dep.version.empty() && dep.version != L"Unknown") {
                msg << L" (version " << dep.version << L")";
            }
            break;
        case DependencyStatus::UpdateAvailable:
            msg << L"Update available";
            break;
        case DependencyStatus::CheckFailed:
            msg << L"Check failed";
            break;
        }

        return msg.str();
    }

} // namespace MigrationTool

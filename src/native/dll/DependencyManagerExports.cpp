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
#include "../include/DependencyManager.hpp"
#include "../include/ErrorHandling.hpp"
#include <memory>
#include <cstring>

using namespace MigrationTool;

extern "C" {

    // =========================================================================
    // Dependency Status Structures for P/Invoke
    // MUST MATCH C# structs exactly!
    // =========================================================================

    #pragma pack(push, 4)

    enum ExportedDependencyStatus : int32_t {
        NotInstalled = 0,
        Installed = 1,
        UpToDate = 2,
        UpdateAvailable = 3,
        CheckFailed = 4
    };

    enum ExportedPackageManager : int32_t {
        Winget = 0,
        Chocolatey = 1,
        DirectDownload = 2,
        None = 3
    };

    struct ExportedDependencyInfo {
        wchar_t name[128];                      // Dependency name (e.g., "7-Zip")
        wchar_t executable[64];                 // Executable name (e.g., "7z.exe")
        wchar_t version[32];                    // Installed version
        ExportedDependencyStatus status;        // Current status
        int32_t required;                       // Is this required?
        int32_t internetRequired;               // Needs internet to install?
    };

    struct ExportedDependencyCheckResult {
        int32_t success;                        // Check succeeded?
        int32_t dependencyCount;                // Number of dependencies
        ExportedPackageManager availableManager; // Available package manager
        int32_t internetAvailable;              // Internet connection available?
        wchar_t message[512];                   // Status message
        // Actual dependencies returned via separate array
    };

    struct ExportedDependencyInstallResult {
        int32_t success;                        // Installation succeeded?
        int32_t installed;                      // Number installed
        int32_t updated;                        // Number updated
        int32_t failed;                         // Number failed
        wchar_t message[512];                   // Result message
        int32_t errorCount;                     // Number of errors
        // Actual errors returned via separate array
    };

    #pragma pack(pop)

    // =========================================================================
    // Progress Callback for Dependency Operations
    // =========================================================================

    typedef void(__stdcall *ExportedDependencyProgressCallback)(
        const wchar_t* operation,       // Current operation description
        int32_t current,                // Current item number
        int32_t total,                  // Total items
        int32_t progressPercent         // Progress percentage (0-100)
    );

    // =========================================================================
    // Global state for dependency manager (S5421 - fixed with getter)
    // =========================================================================

    namespace {
        struct DependencyState {
            std::unique_ptr<DependencyManager> manager;
            ExportedDependencyProgressCallback progressCallback = nullptr;
        };
        
        DependencyState& GetState() {
            static DependencyState state;
            return state;
        }
    }

    // =========================================================================
    // Lifecycle Management
    // =========================================================================

    /// <summary>
    /// Initialize the Dependency Manager
    /// </summary>
    /// <returns>1 on success, 0 on failure</returns>
    __declspec(dllexport) int32_t __stdcall DependencyManager_Initialize() {
        try {
            if (GetState().manager == nullptr) {
                GetState().manager = std::make_unique<DependencyManager>();
            }
            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    /// <summary>
    /// Shutdown and cleanup the Dependency Manager
    /// </summary>
    __declspec(dllexport) void __stdcall DependencyManager_Shutdown() {
        try {
            GetState().manager.reset();
            GetState().progressCallback = nullptr;
        }
        catch (...) {
            // Empty catch for shutdown safety (S2486)
        }
    }

    /// <summary>
    /// Set progress callback for dependency operations
    /// </summary>
    /// <param name="callback">Progress callback function pointer</param>
    __declspec(dllexport) void __stdcall DependencyManager_SetProgressCallback(
        ExportedDependencyProgressCallback callback)
    {
        GetState().progressCallback = callback;
        
        if (GetState().manager && callback) {
            GetState().manager->SetProgressCallback(
                [](const std::wstring& operation, int current, int total, int percent) {
                    if (GetState().progressCallback) {
                        GetState().progressCallback(operation.c_str(), current, total, percent);
                    }
                }
            );
        }
    }

    // =========================================================================
    // Dependency Checking
    // =========================================================================

    /// <summary>
    /// Check all dependencies and return their status
    /// </summary>
    /// <param name="result">Check result structure</param>
    /// <param name="dependencies">Array to fill with dependency info</param>
    /// <param name="maxDependencies">Maximum dependencies to return</param>
    /// <returns>1 on success, 0 on failure</returns>
    __declspec(dllexport) int32_t __stdcall DependencyManager_CheckDependencies(
        ExportedDependencyCheckResult* result,
        ExportedDependencyInfo* dependencies,
        int32_t maxDependencies)
    {
        if (!result || !dependencies || maxDependencies < 1) return 0;

        memset(result, 0, sizeof(ExportedDependencyCheckResult));
        memset(dependencies, 0, sizeof(ExportedDependencyInfo) * maxDependencies);

        try {
            if (!GetState().manager) {
                if (!DependencyManager_Initialize()) {
                    return 0;
                }
            }

            auto checkResult = GetState().manager->CheckDependencies();

            result->success = checkResult.success ? 1 : 0;
            result->internetAvailable = checkResult.internetAvailable ? 1 : 0;
            result->availableManager = static_cast<ExportedPackageManager>(checkResult.availableManager);
            
            wcsncpy_s(result->message, _countof(result->message),
                     checkResult.message.c_str(), _TRUNCATE);

            // Copy dependency information
            int32_t count = 0;
            for (const auto& dep : checkResult.dependencies) {
                // Explicit bounds check for static analyzer
                if (count >= maxDependencies || dependencies == nullptr) break;

                wcsncpy_s(dependencies[count].name, _countof(dependencies[count].name),
                         dep.name.c_str(), _TRUNCATE);
                wcsncpy_s(dependencies[count].executable, _countof(dependencies[count].executable),
                         dep.executable.c_str(), _TRUNCATE);
                wcsncpy_s(dependencies[count].version, _countof(dependencies[count].version),
                         dep.version.c_str(), _TRUNCATE);

                dependencies[count].status = static_cast<ExportedDependencyStatus>(dep.status);
                dependencies[count].required = dep.required ? 1 : 0;
                dependencies[count].internetRequired = dep.internetRequired ? 1 : 0;

                count++;
            }

            result->dependencyCount = count;
            return 1;
        }
        catch (...) {
            result->success = 0;
            wcscpy_s(result->message, L"Exception during dependency check");
            return 0;
        }
    }

    // =========================================================================
    // Dependency Installation
    // =========================================================================

    /// <summary>
    /// Install all missing dependencies
    /// </summary>
    /// <param name="interactive">Show user prompts (0 for silent)</param>
    /// <param name="updateExisting">Also update existing packages</param>
    /// <param name="result">Installation result</param>
    /// <param name="errors">Array to fill with error messages</param>
    /// <param name="maxErrors">Maximum errors to return</param>
    /// <returns>1 on success, 0 on failure</returns>
    __declspec(dllexport) int32_t __stdcall DependencyManager_InstallDependencies(
        int32_t interactive,
        int32_t updateExisting,
        ExportedDependencyInstallResult* result,
        wchar_t* errors,
        int32_t maxErrors,
        int32_t errorBufferSize)
    {
        if (!result) return 0;

        memset(result, 0, sizeof(ExportedDependencyInstallResult));
        if (errors && maxErrors > 0) {
            memset(errors, 0, maxErrors * errorBufferSize * sizeof(wchar_t));
        }

        try {
            if (!GetState().manager && !DependencyManager_Initialize()) {
                wcscpy_s(result->message, L"Failed to initialize dependency manager");
                return 0;
            }

            auto installResult = GetState().manager->InstallDependencies(
                interactive != 0,
                updateExisting != 0
            );

            result->success = installResult.success ? 1 : 0;
            result->installed = installResult.installed;
            result->updated = installResult.updated;
            result->failed = installResult.failed;

            wcsncpy_s(result->message, _countof(result->message),
                     installResult.message.c_str(), _TRUNCATE);

            // Copy error messages
            if (errors && maxErrors > 0) {
                int32_t count = 0;
                for (const auto& error : installResult.errors) {
                    if (count >= maxErrors) break;

                    wchar_t* errorPtr = errors + (count * errorBufferSize);
                    wcsncpy_s(errorPtr, errorBufferSize, error.c_str(), _TRUNCATE);
                    count++;
                }
                result->errorCount = count;
            }

            return 1;
        }
        catch (...) {
            result->success = 0;
            wcscpy_s(result->message, L"Exception during dependency installation");
            return 0;
        }
    }

    /// <summary>
    /// Install a specific dependency by name
    /// </summary>
    /// <param name="dependencyName">Name of dependency to install (e.g., "7-Zip")</param>
    /// <param name="forceUpdate">Force update even if installed</param>
    /// <param name="result">Installation result</param>
    /// <returns>1 on success, 0 on failure</returns>
    __declspec(dllexport) int32_t __stdcall DependencyManager_InstallSingle(
        const wchar_t* dependencyName,
        int32_t forceUpdate,
        ExportedDependencyInstallResult* result)
    {
        if (!dependencyName || !result) return 0;

        memset(result, 0, sizeof(ExportedDependencyInstallResult));

        try {
            if (!GetState().manager && !DependencyManager_Initialize()) {
                wcscpy_s(result->message, L"Failed to initialize dependency manager");
                return 0;
            }

            auto owResult = GetState().manager->InstallDependency(
                dependencyName,
                forceUpdate != 0
            );

            result->success = owResult.success ? 1 : 0;
            
            if (owResult.success) {
                result->installed = 1;
                swprintf_s(result->message, L"Successfully installed %s", dependencyName);
            } else {
                result->failed = 1;
                wcsncpy_s(result->message, _countof(result->message),
                         owResult.error.message.c_str(), _TRUNCATE);
            }

            return 1;
        }
        catch (...) {
            result->success = 0;
            wcscpy_s(result->message, L"Exception during dependency installation");
            return 0;
        }
    }

    // =========================================================================
    // Utility Functions
    // =========================================================================

    /// <summary>
    /// Check if internet connection is available
    /// </summary>
    /// <returns>1 if available, 0 if not</returns>
    __declspec(dllexport) int32_t __stdcall DependencyManager_IsInternetAvailable() {
        try {
            if (!GetState().manager && !DependencyManager_Initialize()) {
                return 0;
            }
            return GetState().manager->IsInternetAvailable() ? 1 : 0;
        }
        catch (...) {
            return 0;
        }
    }

    /// <summary>
    /// Get the best available package manager
    /// </summary>
    /// <returns>Package manager enum value</returns>
    __declspec(dllexport) ExportedPackageManager __stdcall DependencyManager_GetPackageManager() {
        try {
            if (!GetState().manager && !DependencyManager_Initialize()) {
                return ExportedPackageManager::None;
            }
            return static_cast<ExportedPackageManager>(
                GetState().manager->GetAvailablePackageManager()
            );
        }
        catch (...) {
            return ExportedPackageManager::None;
        }
    }

    /// <summary>
    /// Quick check if all required dependencies are satisfied
    /// </summary>
    /// <returns>1 if all satisfied, 0 if missing dependencies</returns>
    __declspec(dllexport) int32_t __stdcall DependencyManager_AreAllSatisfied() {
        try {
            return AreAllDependenciesSatisfied() ? 1 : 0;
        }
        catch (...) {
            return 0;
        }
    }

    /// <summary>
    /// Perform first-launch dependency setup with user interaction
    /// </summary>
    /// <param name="silent">Run in silent mode (no prompts)</param>
    /// <param name="result">Installation result</param>
    /// <returns>1 on success, 0 on failure</returns>
    __declspec(dllexport) int32_t __stdcall DependencyManager_FirstLaunchSetup(
        int32_t silent,
        ExportedDependencyInstallResult* result)
    {
        if (!result) return 0;

        memset(result, 0, sizeof(ExportedDependencyInstallResult));

        try {
            auto setupResult = PerformFirstLaunchSetup(silent != 0);

            result->success = setupResult.success ? 1 : 0;
            result->installed = setupResult.installed;
            result->updated = setupResult.updated;
            result->failed = setupResult.failed;

            wcsncpy_s(result->message, _countof(result->message),
                     setupResult.message.c_str(), _TRUNCATE);

            result->errorCount = static_cast<int32_t>(setupResult.errors.size());

            return 1;
        }
        catch (...) {
            result->success = 0;
            wcscpy_s(result->message, L"Exception during first launch setup");
            return 0;
        }
    }

    /// <summary>
    /// Get status message for a specific dependency
    /// </summary>
    /// <param name="dependencyName">Name of the dependency</param>
    /// <param name="message">Buffer to receive status message</param>
    /// <param name="bufferSize">Size of message buffer</param>
    /// <returns>1 on success, 0 on failure</returns>
    __declspec(dllexport) int32_t __stdcall DependencyManager_GetStatusMessage(
        const wchar_t* dependencyName,
        wchar_t* message,
        int32_t bufferSize)
    {
        if (!dependencyName || !message || bufferSize < 1) return 0;

        memset(message, 0, bufferSize * sizeof(wchar_t));

        try {
            if (!GetState().manager && !DependencyManager_Initialize()) {
                return 0;
            }

            auto checkResult = GetState().manager->CheckDependencies();
            
            for (const auto& dep : checkResult.dependencies) {
                if (_wcsicmp(dep.name.c_str(), dependencyName) == 0) {
                    auto statusMsg = GetDependencyStatusMessage(dep);
                    wcsncpy_s(message, bufferSize, statusMsg.c_str(), _TRUNCATE);
                    return 1;
                }
            }

            wcscpy_s(message, bufferSize, L"Dependency not found");
            return 0;
        }
        catch (...) {
            wcscpy_s(message, bufferSize, L"Exception occurred");
            return 0;
        }
    }

} // extern "C"


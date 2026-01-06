// ============================================================================
// CoreApiExports.cpp
// C-style export functions for DLL interop with C#
//
// Purpose:
// - Provide simple C ABI functions for P/Invoke
// - Handle C++/C marshaling safely
// - Manage object lifecycles properly
//
// Copyright (c) 2025 - OpenWizz
// ============================================================================

#include "pch.h"
#include "../main/header/CoreApi.hpp"
#include "../main/header/ErrorHandling.hpp"
#include "../main/header/ProfileManager.hpp"
#include <memory>
#include <cstring>

using namespace MigrationTool;

// External "C" linkage to prevent name mangling
extern "C" {

    // =========================================================================
    // Error Handling Structures for Marshaling
    // =========================================================================

    struct ExportedError {
        int32_t code;
        wchar_t message[512];
        wchar_t context[128];
    };

    struct ExportedResult {
        bool success;
        ExportedError error;
    };

    struct ExportedProfile {
        wchar_t username[256];
        wchar_t path[MAX_PATH];
    };

    struct ExportedProgressInfo {
        int32_t percentComplete;
        wchar_t currentOperation[512];
        uint64_t bytesProcessed;
        uint64_t totalBytes;
        uint64_t filesProcessed;
        uint64_t totalFiles;
    };

    // =========================================================================
    // Export/Import Options Structures for Marshaling
    // =========================================================================

    struct ExportedExportOptions {
        bool includeDocuments;
        bool includeDesktop;
        bool includeDownloads;
        bool includePictures;
        bool includeVideos;
        bool includeMusic;
        bool includeAppDataRoaming;
        bool includeAppDataLocal;
        bool includeAppDataLocalLow;
        bool includeContacts;
        bool includeSavedGames;
        bool includeLinks;
        bool includeSearches;
        bool includeRegistry;
        bool compressOutput;
        wchar_t password[256];  // Password for archive encryption
    };

    struct ExportedImportOptions {
        bool restoreDocuments;
        bool restoreDesktop;
        bool restoreDownloads;
        bool restoreAppData;
        bool restoreRegistry;
        bool overwriteExisting;
        wchar_t password[256];  // Password for decryption
    };

    // =========================================================================
    // Progress Callback Type
    // =========================================================================

    /// <summary>
    /// Progress callback function pointer type for C# delegates
    /// Return non-zero to continue, zero to cancel
    /// </summary>
    typedef int32_t(__stdcall *ProgressCallbackFunc)(const ExportedProgressInfo* info);

    // =========================================================================
    // Core API Lifecycle Management
    // =========================================================================

    /// <summary>
    /// Creates a new CoreApi instance
    /// </summary>
    /// <returns>Opaque pointer to CoreApi instance, or nullptr on failure</returns>
    __declspec(dllexport) void* __stdcall CoreApi_Create() {
        try {
            auto* api = new CoreApi();
            return api;
        }
        catch (...) {
            return nullptr;
        }
    }

    /// <summary>
    /// Initializes the CoreApi instance
    /// </summary>
    /// <param name="handle">Handle returned from CoreApi_Create</param>
    /// <returns>true if successful, false otherwise</returns>
    __declspec(dllexport) bool __stdcall CoreApi_Initialize(void* handle) {
        if (!handle) return false;
        
        try {
            auto* api = static_cast<CoreApi*>(handle);
            return api->Initialize();
        }
        catch (...) {
            return false;
        }
    }

    /// <summary>
    /// Shuts down and destroys the CoreApi instance
    /// </summary>
    /// <param name="handle">Handle to destroy</param>
    __declspec(dllexport) void __stdcall CoreApi_Destroy(void* handle) {
        if (!handle) return;
        
        try {
            auto* api = static_cast<CoreApi*>(handle);
            api->Shutdown();
            delete api;
        }
        catch (...) {
            // Ignore exceptions during cleanup
        }
    }

    // =========================================================================
    // Profile Discovery
    // =========================================================================

    /// <summary>
    /// Gets the count of available user profiles
    /// </summary>
    /// <param name="handle">CoreApi handle</param>
    /// <returns>Number of profiles, or 0 on error</returns>
    __declspec(dllexport) int32_t __stdcall CoreApi_GetProfileCount(void* handle) {
        if (!handle) return 0;
        
        try {
            auto* api = static_cast<CoreApi*>(handle);
            auto profiles = api->ScanProfiles();
            return static_cast<int32_t>(profiles.size());
        }
        catch (...) {
            return 0;
        }
    }

    /// <summary>
    /// Gets profile information at specified index
    /// </summary>
    /// <param name="handle">CoreApi handle</param>
    /// <param name="index">Profile index (0-based)</param>
    /// <param name="profile">Output profile structure</param>
    /// <returns>true if successful, false if index out of range or error</returns>
    __declspec(dllexport) bool __stdcall CoreApi_GetProfile(
        void* handle, 
        int32_t index, 
        ExportedProfile* profile) 
    {
        if (!handle || !profile || index < 0) return false;
        
        try {
            auto* api = static_cast<CoreApi*>(handle);
            auto profiles = api->ScanProfiles();
            
            if (index >= static_cast<int32_t>(profiles.size())) {
                return false;
            }

            const auto& p = profiles[index];
            
            // Safe string copy with truncation
            wcsncpy_s(profile->username, _countof(profile->username), 
                     p.username.c_str(), _TRUNCATE);
            wcsncpy_s(profile->path, _countof(profile->path), 
                     p.path.c_str(), _TRUNCATE);

            return true;
        }
        catch (...) {
            return false;
        }
    }

    // =========================================================================
    // Export/Import Operations
    // =========================================================================

    /// <summary>
    /// Helper to convert OwResult to ExportedResult
    /// </summary>
    static void ConvertResult(const OwResult& src, ExportedResult* dst) {
        if (!dst) return;

        dst->success = src.success;
        dst->error.code = static_cast<int32_t>(src.error.code);
        
        wcsncpy_s(dst->error.message, _countof(dst->error.message),
                 src.error.message.c_str(), _TRUNCATE);
        wcsncpy_s(dst->error.context, _countof(dst->error.context),
                 src.error.context.c_str(), _TRUNCATE);
    }

    /// <summary>
    /// Helper to convert ExportedExportOptions to ExportOptions
    /// </summary>
    static ExportOptions ConvertExportOptions(const ExportedExportOptions* exported) {
        ExportOptions opts;
        if (!exported) return opts;  // Return defaults

        opts.includeDocuments = exported->includeDocuments;
        opts.includeDesktop = exported->includeDesktop;
        opts.includeDownloads = exported->includeDownloads;
        opts.includePictures = exported->includePictures;
        opts.includeVideos = exported->includeVideos;
        opts.includeMusic = exported->includeMusic;
        opts.includeAppDataRoaming = exported->includeAppDataRoaming;
        opts.includeAppDataLocal = exported->includeAppDataLocal;
        opts.includeAppDataLocalLow = exported->includeAppDataLocalLow;
        opts.includeContacts = exported->includeContacts;
        opts.includeSavedGames = exported->includeSavedGames;
        opts.includeLinks = exported->includeLinks;
        opts.includeSearches = exported->includeSearches;
        opts.includeRegistry = exported->includeRegistry;
        opts.compressOutput = exported->compressOutput;
        opts.password = exported->password;

        return opts;
    }

    /// <summary>
    /// Helper to convert ExportedImportOptions to ImportOptions
    /// </summary>
    static ImportOptions ConvertImportOptions(const ExportedImportOptions* exported) {
        ImportOptions opts;
        if (!exported) return opts;  // Return defaults

        opts.restoreDocuments = exported->restoreDocuments;
        opts.restoreDesktop = exported->restoreDesktop;
        opts.restoreDownloads = exported->restoreDownloads;
        opts.restoreAppData = exported->restoreAppData;
        opts.restoreRegistry = exported->restoreRegistry;
        opts.overwriteExisting = exported->overwriteExisting;
        opts.password = exported->password;

        return opts;
    }

    /// <summary>
    /// Exports a user profile to archive (simple version)
    /// </summary>
    /// <param name="handle">CoreApi handle</param>
    /// <param name="username">Username to export</param>
    /// <param name="destinationPath">Destination folder for archive</param>
    /// <param name="result">Output result structure</param>
    /// <returns>true if operation started (check result.success for outcome)</returns>
    __declspec(dllexport) bool __stdcall CoreApi_ExportProfile(
        void* handle,
        const wchar_t* username,
        const wchar_t* destinationPath,
        ExportedResult* result)
    {
        if (!handle || !username || !destinationPath || !result) {
            return false;
        }

        try {
            auto* api = static_cast<CoreApi*>(handle);
            auto owResult = api->StartExport(username, destinationPath);
            ConvertResult(owResult, result);
            return true;
        }
        catch (...) {
            if (result) {
                result->success = false;
                result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
                wcscpy_s(result->error.message, L"Unhandled exception");
                wcscpy_s(result->error.context, L"CoreApi_ExportProfile");
            }
            return false;
        }
    }

    /// <summary>
    /// Exports a user profile to archive with options
    /// </summary>
    /// <param name="handle">CoreApi handle</param>
    /// <param name="username">Username to export</param>
    /// <param name="destinationPath">Destination folder for archive</param>
    /// <param name="options">Export options structure</param>
    /// <param name="result">Output result structure</param>
    /// <returns>true if operation started (check result.success for outcome)</returns>
    __declspec(dllexport) bool __stdcall CoreApi_ExportProfileEx(
        void* handle,
        const wchar_t* username,
        const wchar_t* destinationPath,
        const ExportedExportOptions* options,
        ExportedResult* result)
    {
        if (!handle || !username || !destinationPath || !result) {
            return false;
        }

        try {
            auto* api = static_cast<CoreApi*>(handle);
            auto exportOpts = ConvertExportOptions(options);
            auto owResult = api->StartExport(username, destinationPath, exportOpts);
            ConvertResult(owResult, result);
            return true;
        }
        catch (...) {
            if (result) {
                result->success = false;
                result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
                wcscpy_s(result->error.message, L"Unhandled exception");
                wcscpy_s(result->error.context, L"CoreApi_ExportProfileEx");
            }
            return false;
        }
    }

    /// <summary>
    /// Exports a user profile with progress callback
    /// </summary>
    /// <param name="handle">CoreApi handle</param>
    /// <param name="username">Username to export</param>
    /// <param name="destinationPath">Destination folder for archive</param>
    /// <param name="progressCallback">Progress callback function</param>
    /// <param name="result">Output result structure</param>
    /// <returns>true if operation started</returns>
    __declspec(dllexport) bool __stdcall CoreApi_ExportProfileWithProgress(
        void* handle,
        const wchar_t* username,
        const wchar_t* destinationPath,
        ProgressCallbackFunc progressCallback,
        ExportedResult* result)
    {
        if (!handle || !username || !destinationPath || !result) {
            return false;
        }

        try {
            // TODO: Implement progress reporting in CoreApi
            // For now, call the regular export
            auto* api = static_cast<CoreApi*>(handle);
            auto owResult = api->StartExport(username, destinationPath);
            ConvertResult(owResult, result);
            return true;
        }
        catch (...) {
            if (result) {
                result->success = false;
                result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
                wcscpy_s(result->error.message, L"Unhandled exception");
                wcscpy_s(result->error.context, L"CoreApi_ExportProfileWithProgress");
            }
            return false;
        }
    }

    /// <summary>
    /// Imports a user profile from archive (simple version)
    /// </summary>
    /// <param name="handle">CoreApi handle</param>
    /// <param name="archivePath">Path to archive file</param>
    /// <param name="destinationUser">Target username</param>
    /// <param name="result">Output result structure</param>
    /// <returns>true if operation started (check result.success for outcome)</returns>
    __declspec(dllexport) bool __stdcall CoreApi_ImportProfile(
        void* handle,
        const wchar_t* archivePath,
        const wchar_t* destinationUser,
        ExportedResult* result)
    {
        if (!handle || !archivePath || !destinationUser || !result) {
            return false;
        }

        try {
            auto* api = static_cast<CoreApi*>(handle);
            auto owResult = api->StartImport(archivePath, destinationUser);
            ConvertResult(owResult, result);
            return true;
        }
        catch (...) {
            if (result) {
                result->success = false;
                result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
                wcscpy_s(result->error.message, L"Unhandled exception");
                wcscpy_s(result->error.context, L"CoreApi_ImportProfile");
            }
            return false;
        }
    }

    /// <summary>
    /// Imports a user profile from archive with options
    /// </summary>
    /// <param name="handle">CoreApi handle</param>
    /// <param name="archivePath">Path to archive file</param>
    /// <param name="destinationUser">Target username</param>
    /// <param name="options">Import options structure</param>
    /// <param name="result">Output result structure</param>
    /// <returns>true if operation started (check result.success for outcome)</returns>
    __declspec(dllexport) bool __stdcall CoreApi_ImportProfileEx(
        void* handle,
        const wchar_t* archivePath,
        const wchar_t* destinationUser,
        const ExportedImportOptions* options,
        ExportedResult* result)
    {
        if (!handle || !archivePath || !destinationUser || !result) {
            return false;
        }

        try {
            auto* api = static_cast<CoreApi*>(handle);
            auto importOpts = ConvertImportOptions(options);
            auto owResult = api->StartImport(archivePath, destinationUser, importOpts);
            ConvertResult(owResult, result);
            return true;
        }
        catch (...) {
            if (result) {
                result->success = false;
                result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
                wcscpy_s(result->error.message, L"Unhandled exception");
                wcscpy_s(result->error.context, L"CoreApi_ImportProfileEx");
            }
            return false;
        }
    }

    // =========================================================================
    // Utility Functions
    // =========================================================================

    /// <summary>
    /// Gets the version string of the library
    /// </summary>
    /// <param name="buffer">Output buffer</param>
    /// <param name="bufferSize">Size of buffer in characters</param>
    /// <returns>true if successful</returns>
    __declspec(dllexport) bool __stdcall CoreApi_GetVersion(wchar_t* buffer, int32_t bufferSize) {
        if (!buffer || bufferSize < 1) return false;
        
        try {
            const wchar_t* version = L"1.0.0-enhanced";
            wcsncpy_s(buffer, bufferSize, version, _TRUNCATE);
            return true;
        }
        catch (...) {
            return false;
        }
    }

    /// <summary>
    /// Initializes ExportedExportOptions with default values
    /// </summary>
    /// <param name="options">Options structure to initialize</param>
    __declspec(dllexport) void __stdcall CoreApi_InitExportOptions(ExportedExportOptions* options) {
        if (!options) return;
        
        options->includeDocuments = true;
        options->includeDesktop = true;
        options->includeDownloads = true;
        options->includePictures = true;
        options->includeVideos = true;
        options->includeMusic = true;
        options->includeAppDataRoaming = true;
        options->includeAppDataLocal = true;
        options->includeAppDataLocalLow = true;
        options->includeContacts = true;
        options->includeSavedGames = true;
        options->includeLinks = true;
        options->includeSearches = true;
        options->includeRegistry = true;
        options->compressOutput = true;
        options->password[0] = L'\0';
    }

    /// <summary>
    /// Initializes ExportedImportOptions with default values
    /// </summary>
    /// <param name="options">Options structure to initialize</param>
    __declspec(dllexport) void __stdcall CoreApi_InitImportOptions(ExportedImportOptions* options) {
        if (!options) return;
        
        options->restoreDocuments = true;
        options->restoreDesktop = true;
        options->restoreDownloads = true;
        options->restoreAppData = true;
        options->restoreRegistry = false;  // Dangerous, off by default
        options->overwriteExisting = false;
        options->password[0] = L'\0';
    }

} // extern "C"

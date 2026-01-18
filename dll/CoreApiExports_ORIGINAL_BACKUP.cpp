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
#include "../main/header/ProgressTracking.hpp"
#include "../main/header/UserAccountManager.hpp"
#include <memory>
#include <cstring>
#include <vector>
#include <array>
#include <format>
#include <lm.h>

#pragma comment(lib, "netapi32.lib")

using namespace MigrationTool;

// =========================================================================
// Type-safe handle wrapper to replace void* (S5025, S5008)
// =========================================================================
namespace {
    struct CoreApiHandle {
        std::unique_ptr<CoreApi> api;
        
        explicit CoreApiHandle(std::unique_ptr<CoreApi> api_) noexcept 
            : api(std::move(api_)) {}
        
        // Disable copy, enable move
        CoreApiHandle(const CoreApiHandle&) = delete;
        CoreApiHandle& operator=(const CoreApiHandle&) = delete;
        CoreApiHandle(CoreApiHandle&&) noexcept = default;
        CoreApiHandle& operator=(CoreApiHandle&&) noexcept = default;
        
        [[nodiscard]] CoreApi* get() const noexcept { return api.get(); }
    };
    
    // Helper to safely convert void* to CoreApiHandle*
    [[nodiscard]] CoreApiHandle* ToHandle(void* rawHandle) noexcept {
        return static_cast<CoreApiHandle*>(rawHandle);
    }
    
    [[nodiscard]] const CoreApiHandle* ToHandle(const void* rawHandle) noexcept {
        return static_cast<const CoreApiHandle*>(rawHandle);
    }
    
    // Secure string conversion helper (S5945)
    [[nodiscard]] std::wstring SecureCharToWString(const char* str, size_t maxLen = 500) noexcept {
        if (!str) return L"";
        
        try {
            std::wstring result;
            result.reserve(maxLen);
            
            for (size_t i = 0; str[i] != '\0' && i < maxLen; ++i) {
                result.push_back(static_cast<wchar_t>(static_cast<unsigned char>(str[i])));
            }
            
            return result;
        }
        catch (...) {
            return L"Conversion error";
        }
    }
}

// =========================================================================
// Internal C++ helper functions (outside extern "C" to avoid C4190 warning)
// These convert between C-compatible structs and C++ objects
// =========================================================================

// Helper struct definition matching ExportedExportOptions layout
struct ExportOptionsData {
    int32_t includeDocuments;
    int32_t includeDesktop;
    int32_t includeDownloads;
    int32_t includePictures;
    int32_t includeVideos;
    int32_t includeMusic;
    int32_t includeAppDataRoaming;
    int32_t includeAppDataLocal;
    int32_t includeAppDataLocalLow;
    int32_t includeContacts;
    int32_t includeSavedGames;
    int32_t includeLinks;
    int32_t includeSearches;
    int32_t includeRegistry;
    int32_t compressOutput;
    int32_t fullCopy;  // v3.1: Full copy mode - no exclusions
    int32_t copyJunctions;  // v3.1: Copy junction point targets
    std::array<wchar_t, 256> password;
};

// Helper struct definition matching ExportedImportOptions layout
struct ImportOptionsData {
    int32_t restoreDocuments;
    int32_t restoreDesktop;
    int32_t restoreDownloads;
    int32_t restoreAppData;
    int32_t restoreRegistry;
    int32_t overwriteExisting;
    int32_t fullImport;  // v3.1: Full import mode - no exclusions
    int32_t copyJunctions;  // v3.1: Copy junction point targets
    std::array<wchar_t, 256> password;
};

// Convert from C-compatible export options to C++ ExportOptions
static ExportOptions ConvertToExportOptions(const ExportOptionsData* exported) {
    ExportOptions opts;
    if (!exported) return opts;

    opts.includeDocuments = exported->includeDocuments != 0;
    opts.includeDesktop = exported->includeDesktop != 0;
    opts.includeDownloads = exported->includeDownloads != 0;
    opts.includePictures = exported->includePictures != 0;
    opts.includeVideos = exported->includeVideos != 0;
    opts.includeMusic = exported->includeMusic != 0;
    opts.includeAppDataRoaming = exported->includeAppDataRoaming != 0;
    opts.includeAppDataLocal = exported->includeAppDataLocal != 0;
    opts.includeAppDataLocalLow = exported->includeAppDataLocalLow != 0;
    opts.includeContacts = exported->includeContacts != 0;
    opts.includeSavedGames = exported->includeSavedGames != 0;
    opts.includeLinks = exported->includeLinks != 0;
    opts.includeSearches = exported->includeSearches != 0;
    opts.includeRegistry = exported->includeRegistry != 0;
    opts.compressOutput = exported->compressOutput != 0;
    opts.fullCopy = exported->fullCopy != 0;
    opts.copyJunctions = exported->copyJunctions != 0;
    opts.password = exported->password.data();

    return opts;
}

// Convert from C-compatible import options to C++ ImportOptions
static ImportOptions ConvertToImportOptions(const ImportOptionsData* exported) {
    ImportOptions opts;
    if (!exported) return opts;

    opts.restoreDocuments = exported->restoreDocuments != 0;
    opts.restoreDesktop = exported->restoreDesktop != 0;
    opts.restoreDownloads = exported->restoreDownloads != 0;
    opts.restoreAppData = exported->restoreAppData != 0;
    opts.restoreRegistry = exported->restoreRegistry != 0;
    opts.overwriteExisting = exported->overwriteExisting != 0;
    opts.fullImport = exported->fullImport != 0;
    opts.copyJunctions = exported->copyJunctions != 0;
    opts.password = exported->password.data();

    return opts;
}

// External "C" linkage to prevent name mangling
extern "C" {

    // =========================================================================
    // CRITICAL: All structs MUST match C# exactly for P/Invoke!
    // C# bool with MarshalAs(UnmanagedType.Bool) = 4 bytes (BOOL/int32)
    // C++ bool = 1 byte - DO NOT USE! Use int32_t instead.
    // =========================================================================

    // =========================================================================
    // Error Handling Structures for Marshaling
    // MUST MATCH C# NativeError struct!
    // =========================================================================

    #pragma pack(push, 4)  // 4-byte alignment for C# interop
    
    struct ExportedError {
        int32_t code;                   // 4 bytes
        wchar_t message[512];           // 1024 bytes (512 * 2)
        wchar_t context[128];           // 256 bytes (128 * 2)
    };
    // Total: 1284 bytes

    struct ExportedResult {
        int32_t success;                // Use int32_t instead of bool! (4 bytes)
        ExportedError error;            // Nested struct
    };
    // Total: 4 + 1284 = 1288 bytes

    #pragma pack(pop)

    // =========================================================================
    // Profile Structure - MUST MATCH C# NativeProfile exactly!
    // =========================================================================
    
    enum ExportedProfileStatus : int32_t {
        Active = 0,
        Inactive = 1,
        Domain = 2,
        DomainCached = 3,
        NeverOpened = 4,
        Orphaned = 5,
        Special = 6
    };

    #pragma pack(push, 8)  // 8-byte alignment for C# struct with Pack=8
    struct ExportedProfile {
        wchar_t username[256];          // SizeConst = 256
        wchar_t path[260];              // SizeConst = 260 (MAX_PATH)
        wchar_t sid[128];               // SizeConst = 128
        ExportedProfileStatus status;   // enum (4 bytes)
        int32_t isDomain;               // bool as int (4 bytes for alignment)
        int32_t hasLocalProfile;        // bool as int
        int32_t isLoaded;               // bool as int
        int64_t profileSize;            // long (8 bytes)
        wchar_t domainName[128];        // SizeConst = 128
        int64_t lastUseTime;            // long (8 bytes)
    };
    #pragma pack(pop)

    // =========================================================================
    // Progress Information Structure - MUST MATCH C# NativeProgressInfo
    // =========================================================================

    #pragma pack(push, 4)
    struct ExportedProgressInfo {
        int32_t percentComplete;        // 0-100
        wchar_t currentOperation[512];  // Current operation description
        wchar_t currentFile[512];       // Currently processing file
        uint64_t bytesProcessed;        // Bytes completed so far
        uint64_t totalBytes;            // Total bytes to process
        uint64_t filesProcessed;        // Files completed
        uint64_t totalFiles;            // Total files to process
        double speedMBps;               // Current speed in MB/s
        int32_t estimatedSecondsRemaining; // -1 if unknown
        wchar_t currentStage[256];      // e.g., "Analyzing", "Copying"
        int32_t currentStageNumber;     // 1-based
        int32_t totalStages;            // Total number of stages
    };
    #pragma pack(pop)

    // =========================================================================
    // Profile Conflict Information - MUST MATCH C# NativeProfileConflictInfo
    // =========================================================================

    #pragma pack(push, 4)
    struct ExportedProfileConflictInfo {
        int32_t profileExists;          // Target profile already exists
        wchar_t existingProfilePath[260]; // Path to existing profile
        uint64_t existingProfileSize;   // Size of existing profile
        int64_t existingProfileLastModified; // Last modified time
        int32_t isProfileLoaded;        // Is profile currently in use
        wchar_t username[256];          // Username of existing profile
    };
    #pragma pack(pop)

    // =========================================================================
    // Export/Import Options Structures for Marshaling
    // =========================================================================

    struct ExportedExportOptions {
        int32_t includeDocuments;       // Use int32_t for all bools
        int32_t includeDesktop;
        int32_t includeDownloads;
        int32_t includePictures;
        int32_t includeVideos;
        int32_t includeMusic;
        int32_t includeAppDataRoaming;
        int32_t includeAppDataLocal;
        int32_t includeAppDataLocalLow;
        int32_t includeContacts;
        int32_t includeSavedGames;
        int32_t includeLinks;
        int32_t includeSearches;
        int32_t includeRegistry;
        int32_t compressOutput;
        wchar_t password[256];
    };

    struct ExportedImportOptions {
        int32_t restoreDocuments;
        int32_t restoreDesktop;
        int32_t restoreDownloads;
        int32_t restoreAppData;
        int32_t restoreRegistry;
        int32_t overwriteExisting;
        wchar_t password[256];
    };

    // =========================================================================
    // Progress Callback Types
    // =========================================================================

    // Simple progress callback (status + percent) - matches C# ProgressCallback delegate
    typedef void(__stdcall *SimpleProgressCallback)(
        const wchar_t* status, 
        int32_t percent);

    // Detailed progress callback (full progress info)
    typedef int32_t(__stdcall *DetailedProgressCallback)(
        const ExportedProgressInfo* info);

    // =========================================================================
    // Helper: Safe callback wrapper (S1141 - extract nested try)
    // =========================================================================
    namespace {
        // Wrapper that catches all exceptions from C# callback
        inline void SafeInvokeProgressCallback(SimpleProgressCallback callback, 
                                              const wchar_t* status, 
                                              int32_t percent) noexcept {
            if (!callback) return;
            try {
                callback(status, percent);
            }
            catch (...) {
                // Swallow all exceptions from managed code
            }
        }
    }

    // =========================================================================
    // Static storage for profiles to avoid re-scanning (S5421 - fixed)
    // Using static function for thread-safe access
    // =========================================================================
    namespace {
        struct ProfileCache {
            std::vector<UserProfile> profiles;
            bool cached = false;
        };
        
        ProfileCache& GetProfileCache() {
            static ProfileCache cache;
            return cache;
        }
    }

    // =========================================================================
    // Core API Lifecycle Management
    // =========================================================================

    __declspec(dllexport) void* __stdcall CoreApi_Create() {
        try {
            // Modern C++20: use make_unique instead of new (S5025)
            auto api = std::make_unique<CoreApi>();
            GetProfileCache().cached = false;
            
            // Wrap in type-safe handle
            auto* handle = new CoreApiHandle(std::move(api));
            return handle;
        }
        catch (...) {
            return nullptr;
        }
    }

    __declspec(dllexport) int32_t __stdcall CoreApi_Initialize(void* handle) {
        if (!handle) return 0;
        
        try {
            // Type-safe conversion (S5008)
            const auto* apiHandle = ToHandle(handle);
            if (!apiHandle || !apiHandle->get()) return 0;
            
            CoreApi* api = apiHandle->get();
            const bool result = api->Initialize();
            
            if (result) {
                GetProfileCache().profiles = api->ScanProfiles();
                GetProfileCache().cached = true;
            }
            
            return result ? 1 : 0;
        }
        catch (...) {
            return 0;
        }
    }

    __declspec(dllexport) void __stdcall CoreApi_Destroy(void* handle) {
        if (!handle) return;
        
        try {
            // Type-safe destruction with unique_ptr (S5025)
            auto* apiHandle = ToHandle(handle);
            if (!apiHandle) return;
            
            if (apiHandle->get()) {
                apiHandle->get()->Shutdown();
            }
            
            // unique_ptr handles deletion automatically
            delete apiHandle;
            
            GetProfileCache().profiles.clear();
            GetProfileCache().cached = false;
        }
        catch (...) {
            // Ensure no exceptions escape destructor path
        }
    }

    // =========================================================================
    // Profile Discovery
    // =========================================================================

    __declspec(dllexport) int32_t __stdcall CoreApi_GetProfileCount(void* handle) {
        if (!handle) return 0;
        
        try {
            if (GetProfileCache().cached) {
                return static_cast<int32_t>(GetProfileCache().profiles.size());
            }
            
            // Type-safe handle access (S5008)
            const auto* apiHandle = ToHandle(handle);
            if (!apiHandle || !apiHandle->get()) return 0;
            
            GetProfileCache().profiles = apiHandle->get()->ScanProfiles();
            GetProfileCache().cached = true;
            return static_cast<int32_t>(GetProfileCache().profiles.size());
        }
        catch (...) {
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall CoreApi_GetProfile(
        void* handle, 
        const int32_t index, 
        ExportedProfile* profile) 
    {
        if (!handle || !profile || index < 0) return 0;
        
        try {
            if (!GetProfileCache().cached) {
                // Type-safe handle access (S5008)
                const auto* apiHandle = ToHandle(handle);
                if (!apiHandle || !apiHandle->get()) return 0;
                
                GetProfileCache().profiles = apiHandle->get()->ScanProfiles();
                GetProfileCache().cached = true;
            }
            
            if (index >= static_cast<int32_t>(GetProfileCache().profiles.size())) {
                return 0;
            }

            const auto& p = GetProfileCache().profiles[static_cast<size_t>(index)];
            
            // Zero out the entire structure first
            memset(profile, 0, sizeof(ExportedProfile));
            
            // Safe string copy with truncation
            wcsncpy_s(profile->username, _countof(profile->username), 
                     p.username.c_str(), _TRUNCATE);
            wcsncpy_s(profile->path, _countof(profile->path), 
                     p.path.c_str(), _TRUNCATE);
            wcsncpy_s(profile->sid, _countof(profile->sid), 
                     p.sid.c_str(), _TRUNCATE);
            wcsncpy_s(profile->domainName, _countof(profile->domainName), 
                     p.domainName.c_str(), _TRUNCATE);
            
            profile->status = static_cast<ExportedProfileStatus>(p.status);
            profile->isDomain = p.isDomain ? 1 : 0;
            profile->hasLocalProfile = p.hasLocalProfile ? 1 : 0;
            profile->isLoaded = p.isLoaded ? 1 : 0;
            profile->profileSize = static_cast<int64_t>(p.profileSize);
            profile->lastUseTime = p.lastUseTime;

            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    // =========================================================================
    // Bulk Profile Fetch (Optimized)
    // =========================================================================
    
    __declspec(dllexport) int32_t __stdcall CoreApi_GetProfiles(
        void* handle,
        ExportedProfile* profiles,
        const int32_t maxCount,
        int32_t* actualCount)
    {
        if (!handle || !profiles || maxCount <= 0 || !actualCount) return 0;
        
        *actualCount = 0;
        
        try {
            if (!GetProfileCache().cached) {
                // Type-safe handle access (S5008)
                const auto* apiHandle = ToHandle(handle);
                if (!apiHandle || !apiHandle->get()) return 0;
                
                GetProfileCache().profiles = apiHandle->get()->ScanProfiles();
                GetProfileCache().cached = true;
            }
            
            const auto count = static_cast<int32_t>(GetProfileCache().profiles.size());  // S5827
            int32_t toCopy = (count < maxCount) ? count : maxCount;
            
            for (int32_t i = 0; i < toCopy; i++) {
                const auto& p = GetProfileCache().profiles[i];
                
                // Zero out the profile
                memset(&profiles[i], 0, sizeof(ExportedProfile));
                
                // Copy data
                wcsncpy_s(profiles[i].username, _countof(profiles[i].username), 
                         p.username.c_str(), _TRUNCATE);
                wcsncpy_s(profiles[i].path, _countof(profiles[i].path), 
                         p.path.c_str(), _TRUNCATE);
                wcsncpy_s(profiles[i].sid, _countof(profiles[i].sid), 
                         p.sid.c_str(), _TRUNCATE);
                wcsncpy_s(profiles[i].domainName, _countof(profiles[i].domainName), 
                         p.domainName.c_str(), _TRUNCATE);
                
                profiles[i].status = static_cast<ExportedProfileStatus>(p.status);
                profiles[i].isDomain = p.isDomain ? 1 : 0;
                profiles[i].hasLocalProfile = p.hasLocalProfile ? 1 : 0;
                profiles[i].isLoaded = p.isLoaded ? 1 : 0;
                profiles[i].profileSize = static_cast<int64_t>(p.profileSize);
                profiles[i].lastUseTime = p.lastUseTime;
            }
            
            *actualCount = toCopy;
            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    // =========================================================================
    // Profile Existence Check (for merge detection)
    // =========================================================================

    __declspec(dllexport) int32_t __stdcall CoreApi_CheckProfileExists(
        void* handle,
        const wchar_t* username,
        ExportedProfileConflictInfo* conflictInfo)
    {
        if (!handle || !username || !conflictInfo) return 0;

        memset(conflictInfo, 0, sizeof(ExportedProfileConflictInfo));

        try {
            // Ensure profiles are scanned
            if (!GetProfileCache().cached) {
                auto* api = static_cast<CoreApi*>(handle);
                GetProfileCache().profiles = api->ScanProfiles();
                GetProfileCache().cached = true;
            }

            // Search for matching profile
            for (const auto& profile : GetProfileCache().profiles) {
                if (_wcsicmp(profile.username.c_str(), username) == 0) {
                    conflictInfo->profileExists = 1;
                    wcsncpy_s(conflictInfo->existingProfilePath, 
                             _countof(conflictInfo->existingProfilePath),
                             profile.path.c_str(), _TRUNCATE);
                    conflictInfo->existingProfileSize = profile.profileSize;
                    conflictInfo->existingProfileLastModified = profile.lastUseTime;
                    conflictInfo->isProfileLoaded = profile.isLoaded ? 1 : 0;
                    wcsncpy_s(conflictInfo->username, 
                             _countof(conflictInfo->username),
                             profile.username.c_str(), _TRUNCATE);
                    return 1;
                }
            }

            // Profile not found
            conflictInfo->profileExists = 0;
            wcsncpy_s(conflictInfo->username, 
                     _countof(conflictInfo->username),
                     username, _TRUNCATE);
            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    // =========================================================================
    // Export/Import Operations
    // =========================================================================

    static void ConvertResult(const OwResult& src, ExportedResult* dst) {
        if (!dst) return;

        // CRITICAL: Use int32_t, not bool!
        dst->success = src.success ? 1 : 0;
        dst->error.code = static_cast<int32_t>(src.error.code);
        
        // Zero out strings first
        memset(dst->error.message, 0, sizeof(dst->error.message));
        memset(dst->error.context, 0, sizeof(dst->error.context));
        
        wcsncpy_s(dst->error.message, _countof(dst->error.message),
                 src.error.message.c_str(), _TRUNCATE);
        wcsncpy_s(dst->error.context, _countof(dst->error.context),
                 src.error.context.c_str(), _TRUNCATE);
    }

    __declspec(dllexport) int32_t __stdcall CoreApi_ExportProfile(
        void* handle,
        const wchar_t* username,
        const wchar_t* destinationPath,
        ExportedResult* result)
    {
        if (!handle || !username || !destinationPath || !result) {
            return 0;
        }

        // Zero out result first
        memset(result, 0, sizeof(ExportedResult));

        try {
            // Type-safe handle access (S5008)
            const auto* apiHandle = ToHandle(handle);
            if (!apiHandle || !apiHandle->get()) return 0;
            
            auto owResult = apiHandle->get()->StartExport(username, destinationPath);
            ConvertResult(owResult, result);
            return 1;
        }
        catch (const std::exception& ex) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            
            // Secure conversion using helper (S5945)
            std::wstring msg = L"Exception: " + SecureCharToWString(ex.what());
            wcsncpy_s(result->error.message, _countof(result->error.message), msg.c_str(), _TRUNCATE);
            wcscpy_s(result->error.context, L"CoreApi_ExportProfile");
            return 0;
        }
        catch (...) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            wcscpy_s(result->error.message, L"Unhandled exception");
            wcscpy_s(result->error.context, L"CoreApi_ExportProfile");
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall CoreApi_ExportProfileEx(
        void* handle,
        const wchar_t* username,
        const wchar_t* destinationPath,
        const ExportedExportOptions* options,
        ExportedResult* result)
    {
        if (!handle || !username || !destinationPath || !result) {
            return 0;
        }

        memset(result, 0, sizeof(ExportedResult));

        try {
            // Type-safe handle access (S5008)
            const auto* apiHandle = ToHandle(handle);
            if (!apiHandle || !apiHandle->get()) return 0;
            
            auto exportOpts = ConvertToExportOptions(reinterpret_cast<const ExportOptionsData*>(options));
            auto owResult = apiHandle->get()->StartExport(username, destinationPath, exportOpts);
            ConvertResult(owResult, result);
            return 1;
        }
        catch (...) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            wcscpy_s(result->error.message, L"Unhandled exception");
            wcscpy_s(result->error.context, L"CoreApi_ExportProfileEx");
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall CoreApi_ExportProfileWithProgress(
        void* handle,
        const wchar_t* username,
        const wchar_t* destinationPath,
        SimpleProgressCallback progressCallback,
        ExportedResult* result)
    {
        if (!handle || !username || !destinationPath || !result) {
            return 0;
        }

        memset(result, 0, sizeof(ExportedResult));

        try {
            // Type-safe handle access (S5008)
            const auto* apiHandle = ToHandle(handle);
            if (!apiHandle || !apiHandle->get()) return 0;
            
            CoreApi* api = apiHandle->get();
            
            // Set up progress callback if provided (S1141 - extracted)
            if (progressCallback != nullptr) {
                api->SetProgressCallback([progressCallback](const std::wstring& status, const int percent) {
                    SafeInvokeProgressCallback(progressCallback, status.c_str(), percent);
                });
            }
            
            auto owResult = api->StartExport(username, destinationPath);
            
            // Clear callback after operation
            api->SetProgressCallback(nullptr);
            
            ConvertResult(owResult, result);
            return 1;
        }
        catch (const std::exception& ex) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            
            // Secure conversion (S5945)
            std::wstring msg = L"Exception: " + SecureCharToWString(ex.what());
            wcsncpy_s(result->error.message, _countof(result->error.message), msg.c_str(), _TRUNCATE);
            wcscpy_s(result->error.context, L"CoreApi_ExportProfileWithProgress");
            return 0;
        }
        catch (...) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            wcscpy_s(result->error.message, L"Unhandled exception");
            wcscpy_s(result->error.context, L"CoreApi_ExportProfileWithProgress");
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall CoreApi_ExportProfileWithPassword(
        void* handle,
        const wchar_t* username,
        const wchar_t* destinationPath,
        const wchar_t* password,
        ExportedResult* result)
    {
        if (!handle || !username || !destinationPath || !result) {
            return 0;
        }

        memset(result, 0, sizeof(ExportedResult));

        try {
            // Type-safe handle access (S5008)
            const auto* apiHandle = ToHandle(handle);
            if (!apiHandle || !apiHandle->get()) return 0;
            
            ExportOptions opts;
            opts.password = password ? password : L"";
            auto owResult = apiHandle->get()->StartExport(username, destinationPath, opts);
            ConvertResult(owResult, result);
            return 1;
        }
        catch (const std::exception& ex) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            
            // Secure conversion (S5945)
            std::wstring msg = L"Exception: " + SecureCharToWString(ex.what());
            wcsncpy_s(result->error.message, _countof(result->error.message), msg.c_str(), _TRUNCATE);
            wcscpy_s(result->error.context, L"CoreApi_ExportProfileWithPassword");
            return 0;
        }
        catch (...) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            wcscpy_s(result->error.message, L"Unhandled exception");
            wcscpy_s(result->error.context, L"CoreApi_ExportProfileWithPassword");
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall CoreApi_ExportProfileWithPasswordAndProgress(
        void* handle,
        const wchar_t* username,
        const wchar_t* destinationPath,
        const wchar_t* password,
        SimpleProgressCallback progressCallback,
        ExportedResult* result)
    {
        if (!handle || !username || !destinationPath || !result) {
            return 0;
        }

        memset(result, 0, sizeof(ExportedResult));

        try {
            // Type-safe handle access (S5008)
            const auto* apiHandle = ToHandle(handle);
            if (!apiHandle || !apiHandle->get()) return 0;
            
            CoreApi* api = apiHandle->get();
            
            // Set up progress callback if provided (S1141 - extracted)
            if (progressCallback != nullptr) {
                api->SetProgressCallback([progressCallback](const std::wstring& status, const int percent) {
                    SafeInvokeProgressCallback(progressCallback, status.c_str(), percent);
                });
            }
            
            ExportOptions opts;
            opts.password = password ? password : L"";
            auto owResult = api->StartExport(username, destinationPath, opts);
            
            // Clear callback after operation
            api->SetProgressCallback(nullptr);
            
            ConvertResult(owResult, result);
            return 1;
        }
        catch (const std::exception& ex) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            
            // Secure conversion (S5945)
            std::wstring msg = L"Exception: " + SecureCharToWString(ex.what());
            wcsncpy_s(result->error.message, _countof(result->error.message), msg.c_str(), _TRUNCATE);
            wcscpy_s(result->error.context, L"CoreApi_ExportProfileWithPasswordAndProgress");
            return 0;
        }
        catch (...) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            wcscpy_s(result->error.message, L"Unhandled exception");
            wcscpy_s(result->error.context, L"CoreApi_ExportProfileWithPasswordAndProgress");
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall CoreApi_ImportProfile(
        void* handle,
        const wchar_t* archivePath,
        const wchar_t* destinationUser,
        ExportedResult* result)
    {
        if (!handle || !archivePath || !destinationUser || !result) {
            return 0;
        }

        memset(result, 0, sizeof(ExportedResult));

        try {
            // Type-safe handle access (S5008)
            const auto* apiHandle = ToHandle(handle);
            if (!apiHandle || !apiHandle->get()) return 0;
            
            auto owResult = apiHandle->get()->StartImport(archivePath, destinationUser);
            ConvertResult(owResult, result);
            return 1;
        }
        catch (...) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            wcscpy_s(result->error.message, L"Unhandled exception");
            wcscpy_s(result->error.context, L"CoreApi_ImportProfile");
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall CoreApi_ImportProfileEx(
        void* handle,
        const wchar_t* archivePath,
        const wchar_t* destinationUser,
        const ExportedImportOptions* options,
        ExportedResult* result)
    {
        if (!handle || !archivePath || !destinationUser || !result) {
            return 0;
        }

        memset(result, 0, sizeof(ExportedResult));

        try {
            // Type-safe handle access (S5008)
            const auto* apiHandle = ToHandle(handle);
            if (!apiHandle || !apiHandle->get()) return 0;
            
            auto importOpts = ConvertToImportOptions(reinterpret_cast<const ImportOptionsData*>(options));
            auto owResult = apiHandle->get()->StartImport(archivePath, destinationUser, importOpts);
            ConvertResult(owResult, result);
            return 1;
        }
        catch (...) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            wcscpy_s(result->error.message, L"Unhandled exception");
            wcscpy_s(result->error.context, L"CoreApi_ImportProfileEx");
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall CoreApi_ImportProfileWithProgress(
        void* handle,
        const wchar_t* archivePath,
        const wchar_t* destinationUser,
        SimpleProgressCallback progressCallback,
        ExportedResult* result)
    {
        if (!handle || !archivePath || !destinationUser || !result) {
            return 0;
        }

        memset(result, 0, sizeof(ExportedResult));

        try {
            // Type-safe handle access (S5008)
            const auto* apiHandle = ToHandle(handle);
            if (!apiHandle || !apiHandle->get()) return 0;
            
            CoreApi* api = apiHandle->get();
            
            // Set up progress callback if provided (S1141 - extracted)
            if (progressCallback != nullptr) {
                api->SetProgressCallback([progressCallback](const std::wstring& status, const int percent) {
                    SafeInvokeProgressCallback(progressCallback, status.c_str(), percent);
                });
            }
            
            auto owResult = api->StartImport(archivePath, destinationUser);
            
            // Clear callback after operation
            api->SetProgressCallback(nullptr);
            
            ConvertResult(owResult, result);
            return 1;
        }
        catch (const std::exception& ex) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            
            // Secure conversion (S5945)
            std::wstring msg = L"Exception: " + SecureCharToWString(ex.what());
            wcsncpy_s(result->error.message, _countof(result->error.message), msg.c_str(), _TRUNCATE);
            wcscpy_s(result->error.context, L"CoreApi_ImportProfileWithProgress");
            return 0;
        }
        catch (...) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            wcscpy_s(result->error.message, L"Unhandled exception");
            wcscpy_s(result->error.context, L"CoreApi_ImportProfileWithProgress");
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall CoreApi_ImportProfileWithPassword(
        void* handle,
        const wchar_t* archivePath,
        const wchar_t* destinationUser,
        const wchar_t* password,
        ExportedResult* result)
    {
        if (!handle || !archivePath || !destinationUser || !result) {
            return 0;
        }

        memset(result, 0, sizeof(ExportedResult));

        try {
            // Type-safe handle access (S5008)
            const auto* apiHandle = ToHandle(handle);
            if (!apiHandle || !apiHandle->get()) return 0;
            
            ImportOptions opts;
            opts.password = password ? password : L"";
            auto owResult = apiHandle->get()->StartImport(archivePath, destinationUser, opts);
            ConvertResult(owResult, result);
            return 1;
        }
        catch (...) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            wcscpy_s(result->error.message, L"Unhandled exception");
            wcscpy_s(result->error.context, L"CoreApi_ImportProfileWithPassword");
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall CoreApi_ImportProfileWithPasswordAndProgress(
        void* handle,
        const wchar_t* archivePath,
        const wchar_t* destinationUser,
        const wchar_t* password,
        SimpleProgressCallback progressCallback,
        ExportedResult* result)
    {
        if (!handle || !archivePath || !destinationUser || !result) {
            return 0;
        }

        memset(result, 0, sizeof(ExportedResult));

        try {
            // Type-safe handle access (S5008)
            const auto* apiHandle = ToHandle(handle);
            if (!apiHandle || !apiHandle->get()) return 0;
            
            
            CoreApi* api = apiHandle->get();
            
            // Set up progress callback if provided (S1141 - extracted)
            if (progressCallback != nullptr) {
                api->SetProgressCallback([progressCallback](const std::wstring& status, const int percent) {
                    SafeInvokeProgressCallback(progressCallback, status.c_str(), percent);
                });
            }
            
            ImportOptions opts;
            opts.password = password ? password : L"";
            auto owResult = api->StartImport(archivePath, destinationUser, opts);
            
            // Clear callback after operation
            api->SetProgressCallback(nullptr);
            
            ConvertResult(owResult, result);
            return 1;
        }
        catch (const std::exception& ex) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            
            // Secure conversion (S5945)
            std::wstring msg = L"Exception: " + SecureCharToWString(ex.what());
            wcsncpy_s(result->error.message, _countof(result->error.message), msg.c_str(), _TRUNCATE);
            wcscpy_s(result->error.context, L"CoreApi_ImportProfileWithPasswordAndProgress");
            return 0;
        }
        catch (...) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            wcscpy_s(result->error.message, L"Unhandled exception");
            wcscpy_s(result->error.context, L"CoreApi_ImportProfileWithPasswordAndProgress");
            return 0;
        }
    }

    // =========================================================================
    // User Account Management Structures
    // =========================================================================

    #pragma pack(push, 4)
    struct ExportedUserInfo {
        wchar_t username[256];          // Username
        wchar_t fullName[256];          // Full name / display name
        wchar_t description[512];       // Account description
        int32_t isAdmin;                // Is member of Administrators group
        int32_t isDisabled;             // Is account disabled
    };

    struct ExportedCreateUserOptions {
        wchar_t username[256];          // Required: username
        wchar_t password[256];          // Optional: password (empty for no password)
        wchar_t fullName[256];          // Optional: full name
        wchar_t description[512];       // Optional: description
        int32_t makeAdministrator;      // Add to Administrators group
    };
    #pragma pack(pop)

    // =========================================================================
    // Helper functions to reduce cognitive complexity (S3776)
    // =========================================================================
    namespace {
        // Check if user is administrator
        bool IsUserAdministrator(const wchar_t* username) noexcept {
            if (!username || username[0] == L'\0') return false;
            
            LPLOCALGROUP_USERS_INFO_0 pGroupBuf = nullptr;
            DWORD dwGroupEntriesRead = 0;
            DWORD dwGroupTotalEntries = 0;
            
            const NET_API_STATUS status = NetUserGetLocalGroups(
                nullptr, username, 0, LG_INCLUDE_INDIRECT,
                (LPBYTE*)&pGroupBuf, MAX_PREFERRED_LENGTH,
                &dwGroupEntriesRead, &dwGroupTotalEntries);
            
            if (status != NERR_Success) return false;
            
            bool isAdmin = false;
            const auto* pGroupTmp = pGroupBuf;
            for (DWORD j = 0; j < dwGroupEntriesRead; j++) {
                // S1066: Merged if statements
                if (pGroupTmp && pGroupTmp->lgrui0_name &&
                    _wcsicmp(pGroupTmp->lgrui0_name, L"Administrators") == 0) {
                    isAdmin = true;
                    break;
                }
                pGroupTmp++;
            }
            
            if (pGroupBuf) NetApiBufferFree(pGroupBuf);
            return isAdmin;
        }
        
        // Fill user info from USER_INFO_1
        void FillUserInfo(ExportedUserInfo& userInfo, const USER_INFO_1* pUserInfo) noexcept {
            if (!pUserInfo) return;
            
            // Copy username
            if (pUserInfo->usri1_name) {
                wcsncpy_s(userInfo.username, _countof(userInfo.username),
                         pUserInfo->usri1_name, _TRUNCATE);
            }
            
            // Copy comment as description
            if (pUserInfo->usri1_comment) {
                wcsncpy_s(userInfo.description, _countof(userInfo.description),
                         pUserInfo->usri1_comment, _TRUNCATE);
            }
            
            // Check disabled flag
            userInfo.isDisabled = (pUserInfo->usri1_flags & UF_ACCOUNTDISABLE) ? 1 : 0;
            
            // Check admin membership
            userInfo.isAdmin = IsUserAdministrator(pUserInfo->usri1_name) ? 1 : 0;
        }
    }

    // =========================================================================
    // User Account Management Exports
    // =========================================================================

    /// <summary>
    /// Check if a local user account exists
    /// </summary>
    /// <param name="username">Username to check</param>
    /// <returns>1 if user exists, 0 if not</returns>
    __declspec(dllexport) int32_t __stdcall UserAccount_Exists(const wchar_t* username) {
        if (!username || wcslen(username) == 0) return 0;
        
        try {
            return UserAccountManager::UserExists(username) ? 1 : 0;
        }
        catch (...) {
            return 0;
        }
    }

    /// <summary>
    /// Create a new local user account
    /// </summary>
    /// <param name="options">Account creation options</param>
    /// <param name="result">Operation result</param>
    /// <returns>1 on success, 0 on failure</returns>
    __declspec(dllexport) int32_t __stdcall UserAccount_Create(
        const ExportedCreateUserOptions* options,
        ExportedResult* result)
    {
        if (!options || !result) return 0;
        
        memset(result, 0, sizeof(ExportedResult));
        
        try {
            std::wstring username = options->username;
            std::wstring password = options->password;
            std::wstring fullName = options->fullName;
            std::wstring description = options->description;
            
            if (username.empty()) {
                result->success = 0;
                result->error.code = static_cast<int32_t>(OwErrorCode::INVALID_PARAMETER);
                wcscpy_s(result->error.message, L"Username cannot be empty");
                wcscpy_s(result->error.context, L"UserAccount_Create");
                return 0;
            }
            
            // Create the user account
            auto createResult = UserAccountManager::CreateLocalUser(
                username,
                password,
                fullName,
                description.empty() ? L"Account created by OpenWizz" : description
            );
            
            if (!createResult.success) {
                result->success = 0;
                result->error.code = static_cast<int32_t>(createResult.error.code);
                wcsncpy_s(result->error.message, _countof(result->error.message),
                         createResult.error.message.c_str(), _TRUNCATE);
                wcscpy_s(result->error.context, L"UserAccount_Create");
                return 0;
            }
            
            // Add to Administrators if requested
            if (options->makeAdministrator != 0) {
                auto adminResult = UserAccountManager::AddToAdministrators(username);
                if (!adminResult.success) {
                    // Account created but admin add failed - still return success
                    // but note in message
                    result->success = 1;
                    wcsncpy_s(result->error.message, _countof(result->error.message),
                             L"Account created but failed to add to Administrators", _TRUNCATE);
                    return 1;
                }
            }
            
            result->success = 1;
            return 1;
        }
        catch (const std::exception& ex) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            
            // Secure conversion (S5945)
            std::wstring msg = L"Exception: " + SecureCharToWString(ex.what());
            wcsncpy_s(result->error.message, _countof(result->error.message), msg.c_str(), _TRUNCATE);
            wcscpy_s(result->error.context, L"UserAccount_Create");
            return 0;
        }
        catch (...) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            wcscpy_s(result->error.message, L"Unhandled exception");
            wcscpy_s(result->error.context, L"UserAccount_Create");
            return 0;
        }
    }

    /// <summary>
    /// Get count of local user accounts
    /// </summary>
    /// <returns>Number of local user accounts</returns>
    __declspec(dllexport) int32_t __stdcall UserAccount_GetCount() {
        try {
            LPUSER_INFO_0 pBuf = nullptr;
            DWORD dwEntriesRead = 0;
            DWORD dwTotalEntries = 0;
            
            NET_API_STATUS nStatus = NetUserEnum(
                nullptr,                    // local computer
                0,                          // level 0
                FILTER_NORMAL_ACCOUNT,      // only normal accounts
                (LPBYTE*)&pBuf,
                MAX_PREFERRED_LENGTH,
                &dwEntriesRead,
                &dwTotalEntries,
                nullptr
            );
            
            if (pBuf != nullptr) {
                NetApiBufferFree(pBuf);
            }
            
            if (nStatus == NERR_Success || nStatus == ERROR_MORE_DATA) {
                return static_cast<int32_t>(dwTotalEntries);
            }
            
            return 0;
        }
        catch (...) {
            return 0;
        }
    }

    /// <summary>
    /// Get list of local user accounts
    /// </summary>
    /// <param name="users">Array to fill with user info</param>
    /// <param name="maxCount">Maximum number of users to return</param>
    /// <param name="actualCount">Actual number of users returned</param>
    /// <returns>1 on success, 0 on failure</returns>
    __declspec(dllexport) int32_t __stdcall UserAccount_GetList(
        ExportedUserInfo* users,
        const int32_t maxCount,
        int32_t* actualCount)
    {
        if (!users || maxCount <= 0 || !actualCount) return 0;
        
        *actualCount = 0;
        memset(users, 0, sizeof(ExportedUserInfo) * maxCount);
        
        try {
            LPUSER_INFO_1 pBuf = nullptr;
            DWORD dwEntriesRead = 0;
            DWORD dwTotalEntries = 0;
            
            const NET_API_STATUS nStatus = NetUserEnum(
                nullptr, 1, FILTER_NORMAL_ACCOUNT,
                (LPBYTE*)&pBuf, MAX_PREFERRED_LENGTH,
                &dwEntriesRead, &dwTotalEntries, nullptr);
            
            if (nStatus != NERR_Success && nStatus != ERROR_MORE_DATA) {
                if (pBuf) NetApiBufferFree(pBuf);
                return 0;
            }
            
            // Process users (S3776 - extracted to helper)
            int32_t count = 0;
            auto* pTmpBuf = pBuf;
            for (DWORD i = 0; i < dwEntriesRead && count < maxCount; i++) {
                if (pTmpBuf && count < maxCount) {  // Extra bounds check for static analyzer
                    FillUserInfo(users[count], pTmpBuf);
                    count++;
                    pTmpBuf++;
                }
            }
            
            *actualCount = count;
            if (pBuf) NetApiBufferFree(pBuf);
            
            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    /// <summary>
    /// Add a user to the Administrators group
    /// </summary>
    /// <param name="username">Username to add</param>
    /// <param name="result">Operation result</param>
    /// <returns>1 on success, 0 on failure</returns>
    __declspec(dllexport) int32_t __stdcall UserAccount_AddToAdministrators(
        const wchar_t* username,
        ExportedResult* result)
    {
        if (!username || !result) return 0;
        
        memset(result, 0, sizeof(ExportedResult));
        
        try {
            auto adminResult = UserAccountManager::AddToAdministrators(username);
            
            result->success = adminResult.success ? 1 : 0;
            if (!adminResult.success) {
                result->error.code = static_cast<int32_t>(adminResult.error.code);
                wcsncpy_s(result->error.message, _countof(result->error.message),
                         adminResult.error.message.c_str(), _TRUNCATE);
            }
            wcscpy_s(result->error.context, L"UserAccount_AddToAdministrators");
            
            return adminResult.success ? 1 : 0;
        }
        catch (...) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            wcscpy_s(result->error.message, L"Unhandled exception");
            wcscpy_s(result->error.context, L"UserAccount_AddToAdministrators");
            return 0;
        }
    }

    /// <summary>
    /// Initialize profile directory for a user account
    /// Creates essential folder structure for a new user
    /// </summary>
    /// <param name="username">Username to initialize profile for</param>
    /// <param name="result">Operation result</param>
    /// <returns>1 on success, 0 on failure</returns>
    __declspec(dllexport) int32_t __stdcall UserAccount_InitializeProfile(
        const wchar_t* username,
        ExportedResult* result)
    {
        if (!username || !result) return 0;
        
        memset(result, 0, sizeof(ExportedResult));
        
        try {
            // Get Users folder path
            wchar_t usersPath[MAX_PATH] = {0};
            DWORD len = GetEnvironmentVariableW(L"SYSTEMDRIVE", usersPath, MAX_PATH);
            if (len == 0 || len >= MAX_PATH) {
                wcscpy_s(usersPath, L"C:");
            }
            wcscat_s(usersPath, L"\\Users\\");
            wcscat_s(usersPath, username);
            
            // Create main profile directory
            if (!CreateDirectoryW(usersPath, nullptr)) {
                DWORD err = GetLastError();
                if (err != ERROR_ALREADY_EXISTS) {
                    result->success = 0;
                    result->error.code = static_cast<int32_t>(OwErrorCode::DIRECTORY_CREATE_FAILED);
                    swprintf_s(result->error.message, L"Failed to create profile directory: %lu", err);
                    wcscpy_s(result->error.context, L"UserAccount_InitializeProfile");
                    return 0;
                }
            }
            
            // Create essential subdirectories
            const wchar_t* subDirs[] = {
                L"\\AppData",
                L"\\AppData\\Local",
                L"\\AppData\\LocalLow",
                L"\\AppData\\Roaming",
                L"\\Desktop",
                L"\\Documents",
                L"\\Downloads",
                L"\\Pictures",
                L"\\Music",
                L"\\Videos"
            };
            
            wchar_t subPath[MAX_PATH] = {0};  // Initialize to ensure null-termination
            for (const auto& subDir : subDirs) {
                wcscpy_s(subPath, usersPath);
                wcscat_s(subPath, subDir);
                subPath[MAX_PATH - 1] = L'\0';  // Ensure null-termination
                
                if (!CreateDirectoryW(subPath, nullptr)) {
                    DWORD err = GetLastError();
                    if (err != ERROR_ALREADY_EXISTS) {
                        // Non-fatal, continue with other directories
                    }
                }
            }
            
            result->success = 1;
            return 1;
        }
        catch (...) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            wcscpy_s(result->error.message, L"Unhandled exception");
            wcscpy_s(result->error.context, L"UserAccount_InitializeProfile");
            return 0;
        }
    }

    /// <summary>
    /// Delete a local user account from SAM (Security Account Manager)
    /// Removes the account identity completely - CRITICAL for complete profile deletion
    /// Uses native C++ for maximum performance (no P/Invoke overhead)
    /// </summary>
    /// <param name="username">Username to delete</param>
    /// <param name="result">Operation result</param>
    /// <returns>1 on success, 0 on failure</returns>
    __declspec(dllexport) int32_t __stdcall UserAccount_DeleteLocalUser(
        const wchar_t* username,
        ExportedResult* result)
    {
        if (!username || !result) return 0;
        
        memset(result, 0, sizeof(ExportedResult));
        
        try {
            // Use native UserAccountManager for maximum performance
            auto deleteResult = UserAccountManager::DeleteLocalUser(username);
            
            result->success = deleteResult.success ? 1 : 0;
            if (!deleteResult.success) {
                result->error.code = static_cast<int32_t>(deleteResult.error.code);
                wcsncpy_s(result->error.message, _countof(result->error.message),
                         deleteResult.error.message.c_str(), _TRUNCATE);
                wcsncpy_s(result->error.context, _countof(result->error.context),
                         deleteResult.error.context.c_str(), _TRUNCATE);
            }
            else {
                wcscpy_s(result->error.context, L"UserAccount_DeleteLocalUser");
            }
            
            return deleteResult.success ? 1 : 0;
        }
        catch (const std::exception& ex) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            
            // Secure conversion (S5945)
            std::wstring msg = L"Exception: " + SecureCharToWString(ex.what());
            wcsncpy_s(result->error.message, _countof(result->error.message), msg.c_str(), _TRUNCATE);
            wcscpy_s(result->error.context, L"UserAccount_DeleteLocalUser");
            return 0;
        }
        catch (...) {
            result->success = 0;
            result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
            wcscpy_s(result->error.message, L"Unhandled exception");
            wcscpy_s(result->error.context, L"UserAccount_DeleteLocalUser");
            return 0;
        }
    }

    // =========================================================================
    // Utility Functions
    // =========================================================================

    __declspec(dllexport) int32_t __stdcall CoreApi_GetVersion(wchar_t* buffer, int32_t bufferSize) {
        if (!buffer || bufferSize < 1) return 0;
        
        try {
            const wchar_t* version = L"2.0.0-net10";
            wcsncpy_s(buffer, bufferSize, version, _TRUNCATE);
            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    __declspec(dllexport) void __stdcall CoreApi_InitExportOptions(ExportedExportOptions* options) {
        if (!options) return;
        
        memset(options, 0, sizeof(ExportedExportOptions));
        options->includeDocuments = 1;
        options->includeDesktop = 1;
        options->includeDownloads = 1;
        options->includePictures = 1;
        options->includeVideos = 1;
        options->includeMusic = 1;
        options->includeAppDataRoaming = 1;
        options->includeAppDataLocal = 1;
        options->includeAppDataLocalLow = 1;
        options->includeContacts = 1;
        options->includeSavedGames = 1;
        options->includeLinks = 1;
        options->includeSearches = 1;
        options->includeRegistry = 1;
        options->compressOutput = 1;
    }

    __declspec(dllexport) void __stdcall CoreApi_InitImportOptions(ExportedImportOptions* options) {
        if (!options) return;
        
        memset(options, 0, sizeof(ExportedImportOptions));
        options->restoreDocuments = 1;
        options->restoreDesktop = 1;
        options->restoreDownloads = 1;
        options->restoreAppData = 1;
        options->restoreRegistry = 0;
        options->overwriteExisting = 0;
    }
    
    __declspec(dllexport) void __stdcall CoreApi_RefreshProfiles(void* handle) {
        if (!handle) return;
        
        try {
            // Type-safe handle access (S5008)
            const auto* apiHandle = ToHandle(handle);
            if (!apiHandle || !apiHandle->get()) return;
            
            GetProfileCache().profiles = apiHandle->get()->ScanProfiles();
            GetProfileCache().cached = true;
        }
        catch (...) {
            GetProfileCache().cached = false;
        }
    }

    // =========================================================================
    // ITERATION 6: PERFORMANCE CAPABILITY EXPORTS
    // =========================================================================

    // Forward declarations for Performance module functions (S824 fix)
    extern "C" {
        int32_t __stdcall Performance_GetCapabilities(int32_t*, int32_t*);
        void __stdcall Performance_InitProgress(int32_t);
        void __stdcall Performance_ClearCaches();
        int32_t __stdcall Performance_GetInternStats(int32_t*, int32_t*);
    }

    #pragma pack(push, 4)
    struct PerformanceInfo {
        int32_t version;                // Performance module version (e.g., 300 = v3.0.0)
        int32_t capabilities;           // Capability flags
        int32_t threadCount;            // Available CPU threads
        int32_t recommendedCopyThreads; // Recommended threads for file copy
        int32_t diskType;               // Primary disk type
    };
    #pragma pack(pop)

    /// <summary>
    /// Get performance capabilities and system info
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Performance_GetSystemInfo(
        PerformanceInfo* info)
    {
        if (!info) return 0;
        
        memset(info, 0, sizeof(PerformanceInfo));
        
        try {
            // Call the Performance_GetCapabilities from CoreApiPerformance.cpp
            Performance_GetCapabilities(&info->version, &info->capabilities);
            
            // Get system info
            SYSTEM_INFO sysInfo;
            GetSystemInfo(&sysInfo);
            info->threadCount = static_cast<int32_t>(sysInfo.dwNumberOfProcessors);
            
            // Recommended copy threads based on processor count
            info->recommendedCopyThreads = std::min(
                std::max(info->threadCount / 2, 2),
                8
            );
            
            // Default disk type (can be queried per-path with Performance_GetDiskTypeForPath)
            info->diskType = 2;  // Assume SSD by default
            
            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    /// <summary>
    /// Pre-warm the performance caches (call on startup)
    /// </summary>
    __declspec(dllexport) void __stdcall Performance_WarmUp()
    {
        try {
            // Initialize thread pool by accessing it
            Performance_InitProgress(5);
            
            // Pre-allocate some buffers
            // Don't clear - just ensure they're initialized
        }
        catch (...) {
            // Ignore errors during warmup
        }
    }

    /// <summary>
    /// Get memory usage statistics from performance module
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Performance_GetMemoryStats(
        int32_t* internedStrings,
        int32_t* internedBytes,
        int32_t* cachedDirs)
    {
        try {
            Performance_GetInternStats(internedStrings, internedBytes);
            
            // Cached dirs count not directly available, estimate
            if (cachedDirs) *cachedDirs = 0;
            
            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    /// <summary>
    /// Flush all performance caches (call before shutdown or to free memory)
    /// </summary>
    __declspec(dllexport) void __stdcall Performance_FlushCaches()
    {
        try {
            Performance_ClearCaches();
        }
        catch (...) {
            // Ignore errors
        }
    }

} // extern "C"

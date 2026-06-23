// ============================================================================
// CoreApiExports_Internal.hpp
// Internal shared structures and helpers for CoreApiExports modules
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include "pch.h"
#include "../include/CoreApi.hpp"
#include "../include/ProfileManager.hpp"
#include <memory>
#include <vector>
#include <mutex>
#include <cwchar>

// Using MigrationTool namespace in this internal header is acceptable
// because this header is only included by CoreApiExports*.cpp files
// S1003 suppressed for internal implementation header
using namespace MigrationTool;

// =========================================================================
// Type-safe handle wrapper
// =========================================================================

struct CoreApiHandle {
    std::unique_ptr<MigrationTool::CoreApi> api;
    
    explicit CoreApiHandle(std::unique_ptr<MigrationTool::CoreApi> api_) noexcept 
        : api(std::move(api_)) {}
    
    CoreApiHandle(const CoreApiHandle&) = delete;
    CoreApiHandle& operator=(const CoreApiHandle&) = delete;
    CoreApiHandle(CoreApiHandle&&) noexcept = default;
    CoreApiHandle& operator=(CoreApiHandle&&) noexcept = default;
    
    [[nodiscard]] MigrationTool::CoreApi* get() const noexcept { return api.get(); }
};

// Helper to safely convert void* to CoreApiHandle*
[[nodiscard]] inline CoreApiHandle* ToHandle(void* rawHandle) noexcept {
    return static_cast<CoreApiHandle*>(rawHandle);
}

[[nodiscard]] inline const CoreApiHandle* ToHandle(const void* rawHandle) noexcept {
    return static_cast<const CoreApiHandle*>(rawHandle);
}

// =========================================================================
// Profile Cache (shared across modules)
// =========================================================================

struct ProfileCache {
    std::vector<MigrationTool::UserProfile> profiles;
    bool cached = false;
    std::mutex mutex;
};

inline ProfileCache& GetProfileCache() {
    static ProfileCache cache;
    return cache;
}

// =========================================================================
// Safe callback wrapper
// Note: void* and reinterpret_cast are required for C interop callbacks
// NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
// =========================================================================

inline void SafeInvokeProgressCallback(
    void* callback,  // NOLINT(misc-misplaced-const): C interop requires void*
    const wchar_t* status, 
    int32_t percent) noexcept 
{
    if (!callback) return;
    try {
        using CallbackType = void(__stdcall *)(const wchar_t*, int32_t);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
        auto func = reinterpret_cast<CallbackType>(callback);
        func(status, percent);
    }
    catch (...) {
        // Swallow all exceptions from managed code (S2486 acknowledged)
    }
}

// =========================================================================
// Exported Structures (must match C# exactly!)
// Note: C-style arrays are REQUIRED for P/Invoke interop (S5945 suppressed)
// These structures must be ABI-compatible with the C# definitions
// =========================================================================

#pragma pack(push, 4)

struct ExportedError {
    int32_t code;
    wchar_t message[512];   // NOLINT(modernize-avoid-c-arrays): P/Invoke requires fixed-size array
    wchar_t context[128];   // NOLINT(modernize-avoid-c-arrays): P/Invoke requires fixed-size array
};

struct ExportedResult {
    int32_t success;
    ExportedError error;
};

#pragma pack(pop)

// Using enum class would break ABI compatibility with C# (S3642 acknowledged)
// Must match C# enum exactly for P/Invoke
enum ExportedProfileStatus : int32_t {
    Active = 0,
    Inactive = 1,
    Domain = 2,
    DomainCached = 3,
    NeverOpened = 4,
    Orphaned = 5,
    Special = 6
};

#pragma pack(push, 8)

// Note: All C-arrays are required for P/Invoke ABI compatibility
struct ExportedProfile {
    wchar_t username[256];      // NOLINT(modernize-avoid-c-arrays)
    wchar_t path[260];          // NOLINT(modernize-avoid-c-arrays)
    wchar_t sid[128];           // NOLINT(modernize-avoid-c-arrays)
    ExportedProfileStatus status;
    int32_t isDomain;
    int32_t hasLocalProfile;
    int32_t isLoaded;
    int64_t profileSize;
    wchar_t domainName[128];    // NOLINT(modernize-avoid-c-arrays)
    int64_t lastUseTime;
};

#pragma pack(pop)

#pragma pack(push, 4)

// Note: All C-arrays are required for P/Invoke ABI compatibility
struct ExportedProgressInfo {
    int32_t percentComplete;
    wchar_t currentOperation[512];  // NOLINT(modernize-avoid-c-arrays)
    wchar_t currentFile[512];       // NOLINT(modernize-avoid-c-arrays)
    uint64_t bytesProcessed;
    uint64_t totalBytes;
    uint64_t filesProcessed;
    uint64_t totalFiles;
    double speedMBps;
    int32_t estimatedSecondsRemaining;
    wchar_t currentStage[256];      // NOLINT(modernize-avoid-c-arrays)
    int32_t currentStageNumber;
    int32_t totalStages;
};

struct ExportedProfileConflictInfo {
    int32_t profileExists;
    wchar_t existingProfilePath[260];  // NOLINT(modernize-avoid-c-arrays)
    uint64_t existingProfileSize;
    int64_t existingProfileLastModified;
    int32_t isProfileLoaded;
    wchar_t username[256];             // NOLINT(modernize-avoid-c-arrays)
};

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
    int32_t fullCopy;              // v3.1: Full copy mode - no exclusions
    int32_t copyJunctions;         // v3.1: Copy junction point targets
    wchar_t password[256];         // NOLINT(modernize-avoid-c-arrays)
};

struct ExportedImportOptions {
int32_t restoreDocuments;
int32_t restoreDesktop;
int32_t restoreDownloads;
int32_t restoreAppData;
int32_t restoreRegistry;
int32_t overwriteExisting;
int32_t fullImport;            // v3.1: Full import mode - no exclusions
int32_t copyJunctions;         // v3.1: Copy junction point targets
wchar_t password[256];         // NOLINT(modernize-avoid-c-arrays) - Archive decryption password
wchar_t accountPassword[256];  // NOLINT(modernize-avoid-c-arrays) - Windows account password
};

// =========================================================================
// Deep Registry Repair Result Structure
// =========================================================================

struct DeepRepairResult {
    int32_t success;                // 1 = success, 0 = failure
    int32_t profilePathResolved;    // 1 = ProfileImagePath was found in registry
    int32_t attributesCleared;      // 1 = HIDDEN/SYSTEM attributes were cleared
    int32_t hiveLoaded;             // 1 = Registry hive was successfully loaded
    int32_t keysProcessed;          // Number of registry keys processed
    int32_t keysSucceeded;          // Number of keys with ACLs successfully repaired
    int32_t hiveUnloaded;           // 1 = Hive was successfully unloaded
    uint32_t lastWin32Error;        // Last Win32 error code (0 if no error)
    wchar_t actualProfilePath[260]; // NOLINT(modernize-avoid-c-arrays) - Actual path from registry
    wchar_t errorDetails[512];      // NOLINT(modernize-avoid-c-arrays) - Detailed error message
};

#pragma pack(pop)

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
// Secure String Conversion Helper
// =========================================================================

[[nodiscard]] inline std::wstring SecureCharToWString(const char* str, size_t maxLen = 500) noexcept {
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

// =========================================================================
// Helper struct definitions for internal use
// =========================================================================

// Helper struct definition matching ExportedExportOptions layout for conversion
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
    int32_t fullCopy;
    int32_t copyJunctions;
    wchar_t password[256];         // NOLINT(modernize-avoid-c-arrays)
};

// Helper struct definition matching ExportedImportOptions layout for conversion
struct ImportOptionsData {
    int32_t restoreDocuments;
    int32_t restoreDesktop;
    int32_t restoreDownloads;
    int32_t restoreAppData;
    int32_t restoreRegistry;
    int32_t overwriteExisting;
    int32_t fullImport;
    int32_t copyJunctions;
    wchar_t password[256];         // NOLINT(modernize-avoid-c-arrays) - Archive decryption password
    wchar_t accountPassword[256];  // NOLINT(modernize-avoid-c-arrays) - Windows account password
};

// =========================================================================
// Options Conversion Helpers
// =========================================================================

// Convert from C-compatible export options to C++ ExportOptions
inline MigrationTool::ExportOptions ConvertToExportOptions(const ExportOptionsData* exported) {
    MigrationTool::ExportOptions opts;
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
    opts.password = exported->password;

    return opts;
}

// Convert from C-compatible import options to C++ ImportOptions
inline MigrationTool::ImportOptions ConvertToImportOptions(const ImportOptionsData* exported) {
    MigrationTool::ImportOptions opts;
    if (!exported) return opts;

    opts.restoreDocuments = exported->restoreDocuments != 0;
    opts.restoreDesktop = exported->restoreDesktop != 0;
    opts.restoreDownloads = exported->restoreDownloads != 0;
    opts.restoreAppData = exported->restoreAppData != 0;
    opts.restoreRegistry = exported->restoreRegistry != 0;
    opts.overwriteExisting = exported->overwriteExisting != 0;
    opts.fullImport = exported->fullImport != 0;
    opts.copyJunctions = exported->copyJunctions != 0;
    opts.password = exported->password;           // Archive decryption password
    opts.accountPassword = exported->accountPassword;  // Windows account password

    return opts;
}

// =========================================================================
// Result Conversion Helpers
// =========================================================================

inline void ConvertResult(const MigrationTool::OwResult& src, ExportedResult* dst) {
    if (!dst) return;
    
    dst->success = src.success ? 1 : 0;
    dst->error.code = static_cast<int32_t>(src.error.code);
    
    memset(dst->error.message, 0, sizeof(dst->error.message));
    memset(dst->error.context, 0, sizeof(dst->error.context));
    
    wcsncpy_s(dst->error.message, _countof(dst->error.message), 
             src.error.message.c_str(), _TRUNCATE);
    wcsncpy_s(dst->error.context, _countof(dst->error.context), 
             src.error.context.c_str(), _TRUNCATE);
}

// =========================================================================
// Shared Thread-Local Error Helpers
// =========================================================================

inline constexpr int32_t CoreApiInteropErrorMessageCapacity = 512;

inline thread_local int32_t g_coreApiInteropLastErrorCode = ERROR_SUCCESS;
inline thread_local wchar_t g_coreApiInteropLastErrorMessage[CoreApiInteropErrorMessageCapacity] = L"";

inline void ClearCoreApiInteropLastError() noexcept {
    g_coreApiInteropLastErrorCode = ERROR_SUCCESS;
    g_coreApiInteropLastErrorMessage[0] = L'\0';
    ::SetLastError(ERROR_SUCCESS);
}

inline void SetCoreApiInteropLastError(
    const int32_t errorCode,
    const wchar_t* const message) noexcept
{
    g_coreApiInteropLastErrorCode = errorCode;
    ::SetLastError(static_cast<DWORD>(errorCode));

    if (message && message[0] != L'\0') {
        wcsncpy_s(
            g_coreApiInteropLastErrorMessage,
            CoreApiInteropErrorMessageCapacity,
            message,
            _TRUNCATE);
    }
    else {
        swprintf_s(
            g_coreApiInteropLastErrorMessage,
            CoreApiInteropErrorMessageCapacity,
            L"Error code: %d",
            errorCode);
    }
}

inline int32_t GetCoreApiInteropLastErrorCode() noexcept {
    return g_coreApiInteropLastErrorCode;
}

inline const wchar_t* GetCoreApiInteropLastErrorMessage() noexcept {
    return g_coreApiInteropLastErrorMessage;
}

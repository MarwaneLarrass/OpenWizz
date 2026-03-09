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
#include "../include/SmartFilter.hpp"
#include "../include/ForensicMode.hpp"
#include "../include/Logging.hpp"
#include <memory>
#include <vector>
#include <string>
#include <mutex>
#include <unordered_map>

using namespace MigrationTool;

// ============================================================================
// Thread-safe instance management
// ============================================================================

namespace {
    std::mutex g_smartFilterMutex;
    std::mutex g_deadDiskMutex;
    
    // SmartFilter state
    struct SmartFilterState {
        std::unique_ptr<SmartFilter> filter;
        FolderInfo scannedRoot;
        bool hasScannedData = false;
    };
    std::unordered_map<void*, std::unique_ptr<SmartFilterState>> g_smartFilters;
    
    // DeadDiskRecovery state
    struct DeadDiskState {
        std::unique_ptr<DeadDiskRecoveryScanner> scanner;
        std::vector<DiskInfo> cachedDisks;
        std::unordered_map<std::wstring, std::vector<OfflineProfile>> cachedProfiles;
    };
    std::unordered_map<void*, std::unique_ptr<DeadDiskState>> g_deadDiskScanners;
    
    // Progress callback storage (thread-safe)
    using NativeProgressCallback = void(__stdcall*)(const wchar_t* status, int percent);
    std::atomic<NativeProgressCallback> g_currentProgressCallback{nullptr};
    std::mutex g_progressCallbackMutex;
}

extern "C" {

    // =========================================================================
    // Marshaling Structures for Interop
    // MUST MATCH C# struct definitions exactly!
    // =========================================================================

    #pragma pack(push, 4)

    struct ExportedFolderInfo {
        wchar_t name[256];
        wchar_t fullPath[MAX_PATH];
        wchar_t relativePath[MAX_PATH];
        uint64_t sizeBytes;
        uint64_t fileCount;
        int32_t isSelected;      // bool as int32
        int32_t isAccessible;    // bool as int32
        int32_t isJunction;      // bool as int32
        int32_t childCount;      // Number of child folders
    };

    struct ExportedScanResult {
        uint64_t totalSizeBytes;
        uint64_t selectedSizeBytes;
        uint64_t fileCount;
        uint64_t selectedFileCount;
        uint64_t folderCount;
        uint64_t excludedCount;
    };

    struct ExportedFilterProfile {
        wchar_t name[64];
        wchar_t description[256];
        int32_t excludedFolderCount;
        int32_t excludedExtensionCount;
        uint64_t maxFileSizeBytes;
    };

    struct ExportedDiskInfo {
        wchar_t driveLetter[8];
        wchar_t volumeLabel[128];
        wchar_t fileSystem[32];
        uint64_t totalSizeBytes;
        uint64_t freeSpaceBytes;
        int32_t isRemovable;
        int32_t hasWindowsInstall;
        wchar_t windowsVersion[64];
    };

    struct ExportedOfflineProfile {
        wchar_t username[256];
        wchar_t sid[128];
        wchar_t profilePath[MAX_PATH];
        wchar_t originalPath[MAX_PATH];
        uint64_t sizeBytes;
        int32_t isAccessible;
        int32_t hasNtuserDat;
        int32_t hasAppData;
    };

    struct ExportedOfflineExportResult {
        int32_t success;
        wchar_t message[512];
        wchar_t archivePath[MAX_PATH];
        uint64_t totalBytesExported;
        int32_t filesExported;
        int32_t profilesExported;
    };

    #pragma pack(pop)

    // =========================================================================
    // Progress Callback
    // =========================================================================

    typedef void(__stdcall *AdvancedProgressCallback)(const wchar_t* status, int32_t percent);

    __declspec(dllexport) void __stdcall Advanced_SetProgressCallback(AdvancedProgressCallback callback) {
        std::lock_guard<std::mutex> lock(g_progressCallbackMutex);
        g_currentProgressCallback.store(callback);
    }

    // =========================================================================
    // SmartFilter Exports - REAL IMPLEMENTATIONS
    // =========================================================================

    __declspec(dllexport) void* __stdcall SmartFilter_Create() {
        try {
            std::lock_guard<std::mutex> lock(g_smartFilterMutex);
            
            auto state = std::make_unique<SmartFilterState>();
            state->filter = std::make_unique<SmartFilter>();
            state->hasScannedData = false;
            
            void* handle = state.get();
            g_smartFilters[handle] = std::move(state);
            
            OwLog::Debug(L"SmartFilter created", L"DllExport");
            return handle;
        }
        catch (...) {
            return nullptr;
        }
    }

    __declspec(dllexport) void __stdcall SmartFilter_Destroy(void* handle) {
        if (!handle) return;
        
        try {
            std::lock_guard<std::mutex> lock(g_smartFilterMutex);
            g_smartFilters.erase(handle);
            OwLog::Debug(L"SmartFilter destroyed", L"DllExport");
        }
        catch (...) {}
    }

    __declspec(dllexport) int32_t __stdcall SmartFilter_ScanProfile(
        void* handle,
        const wchar_t* profilePath,
        AdvancedProgressCallback progressCallback)
    {
        if (!handle || !profilePath) return -1;
        
        try {
            std::lock_guard<std::mutex> lock(g_smartFilterMutex);
            
            auto it = g_smartFilters.find(handle);
            if (it == g_smartFilters.end()) return -1;
            
            auto& state = it->second;
            
            // Set progress callback with null-check protection
            // Store callback in a thread-safe manner and validate before each invocation
            if (progressCallback) {
                state->filter->SetScanProgressCallback(
                    [cb = progressCallback](const std::wstring& path, int percent) {
                        // The callback is captured by value, so it's safe to use
                        // But we still wrap in try-catch in case the managed delegate was collected
                        try {
                            if (cb) {
                                cb(path.c_str(), percent);
                            }
                        } catch (...) {
                            // Callback invocation failed - managed code may have been unloaded
                            // Silently ignore to prevent crash
                        }
                    });
            } else {
                // Clear any existing callback
                state->filter->SetScanProgressCallback(nullptr);
            }
            
            // Perform scan
            state->scannedRoot = state->filter->ScanProfile(profilePath);
            state->hasScannedData = true;
            
            // Count top-level folders
            return static_cast<int32_t>(state->scannedRoot.children.size());
        }
        catch (const std::exception& /* e */) {
            OwLog::Error(L"SmartFilter_ScanProfile failed", L"DllExport");
            return -1;
        }
    }

    __declspec(dllexport) int32_t __stdcall SmartFilter_GetFolderCount(void* handle) {
        if (!handle) return 0;
        
        try {
            std::lock_guard<std::mutex> lock(g_smartFilterMutex);
            
            auto it = g_smartFilters.find(handle);
            if (it == g_smartFilters.end() || !it->second->hasScannedData) return 0;
            
            return static_cast<int32_t>(it->second->scannedRoot.children.size());
        }
        catch (...) {
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall SmartFilter_GetFolder(
        void* handle,
        int32_t index,
        ExportedFolderInfo* folderInfo)
    {
        if (!handle || !folderInfo || index < 0) return 0;
        
        try {
            std::lock_guard<std::mutex> lock(g_smartFilterMutex);
            
            auto it = g_smartFilters.find(handle);
            if (it == g_smartFilters.end() || !it->second->hasScannedData) return 0;
            
            const auto& children = it->second->scannedRoot.children;
            if (index >= static_cast<int32_t>(children.size())) return 0;
            
            const auto& folder = children[index];
            
            memset(folderInfo, 0, sizeof(ExportedFolderInfo));
            wcsncpy_s(folderInfo->name, folder.name.c_str(), _TRUNCATE);
            wcsncpy_s(folderInfo->fullPath, folder.fullPath.c_str(), _TRUNCATE);
            wcsncpy_s(folderInfo->relativePath, folder.relativePath.c_str(), _TRUNCATE);
            folderInfo->sizeBytes = folder.sizeBytes;
            folderInfo->fileCount = folder.fileCount;
            folderInfo->isSelected = folder.isSelected ? 1 : 0;
            folderInfo->isAccessible = folder.isAccessible ? 1 : 0;
            folderInfo->isJunction = folder.isJunction ? 1 : 0;
            folderInfo->childCount = static_cast<int32_t>(folder.children.size());
            
            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall SmartFilter_GetRootInfo(
        void* handle,
        ExportedFolderInfo* folderInfo)
    {
        if (!handle || !folderInfo) return 0;
        
        try {
            std::lock_guard<std::mutex> lock(g_smartFilterMutex);
            
            auto it = g_smartFilters.find(handle);
            if (it == g_smartFilters.end() || !it->second->hasScannedData) return 0;
            
            const auto& root = it->second->scannedRoot;
            
            memset(folderInfo, 0, sizeof(ExportedFolderInfo));
            wcsncpy_s(folderInfo->name, root.name.c_str(), _TRUNCATE);
            wcsncpy_s(folderInfo->fullPath, root.fullPath.c_str(), _TRUNCATE);
            wcsncpy_s(folderInfo->relativePath, root.relativePath.c_str(), _TRUNCATE);
            folderInfo->sizeBytes = root.sizeBytes;
            folderInfo->fileCount = root.fileCount;
            folderInfo->isSelected = root.isSelected ? 1 : 0;
            folderInfo->isAccessible = root.isAccessible ? 1 : 0;
            folderInfo->isJunction = root.isJunction ? 1 : 0;
            folderInfo->childCount = static_cast<int32_t>(root.children.size());
            
            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall SmartFilter_CalculateSize(
        void* handle,
        ExportedScanResult* result)
    {
        if (!handle || !result) return 0;
        
        try {
            std::lock_guard<std::mutex> lock(g_smartFilterMutex);
            
            auto it = g_smartFilters.find(handle);
            if (it == g_smartFilters.end() || !it->second->hasScannedData) return 0;
            
            auto scanResult = it->second->filter->CalculateSelectedSize(it->second->scannedRoot);
            
            result->totalSizeBytes = scanResult.totalSizeBytes;
            result->selectedSizeBytes = scanResult.selectedSizeBytes;
            result->fileCount = scanResult.fileCount;
            result->selectedFileCount = scanResult.selectedFileCount;
            result->folderCount = scanResult.folderCount;
            result->excludedCount = scanResult.excludedCount;
            
            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall SmartFilter_ApplyProfile(
        void* handle,
        const wchar_t* profileName)
    {
        if (!handle || !profileName) return 0;
        
        try {
            std::lock_guard<std::mutex> lock(g_smartFilterMutex);
            
            auto it = g_smartFilters.find(handle);
            if (it == g_smartFilters.end() || !it->second->hasScannedData) return 0;
            
            FilterProfile filterProfile;
            std::wstring name = profileName;
            
            if (name == L"Minimal") {
                filterProfile = SmartFilter::GetMinimalProfile();
            } else if (name == L"Standard") {
                filterProfile = SmartFilter::GetStandardProfile();
            } else if (name == L"Complete") {
                filterProfile = SmartFilter::GetCompleteProfile();
            } else if (name == L"NoCache") {
                filterProfile = SmartFilter::GetNoCacheProfile();
            } else {
                return 0;  // Unknown profile
            }
            
            it->second->filter->ApplyFilter(it->second->scannedRoot, filterProfile);
            
            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall SmartFilter_ExcludeFolder(
        void* handle,
        const wchar_t* relativePath)
    {
        if (!handle || !relativePath) return 0;
        
        try {
            std::lock_guard<std::mutex> lock(g_smartFilterMutex);
            
            auto it = g_smartFilters.find(handle);
            if (it == g_smartFilters.end() || !it->second->hasScannedData) return 0;
            
            it->second->filter->ExcludeFolder(it->second->scannedRoot, relativePath);
            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall SmartFilter_SelectAll(
        void* handle,
        int32_t selected)
    {
        if (!handle) return 0;
        
        try {
            std::lock_guard<std::mutex> lock(g_smartFilterMutex);
            
            auto it = g_smartFilters.find(handle);
            if (it == g_smartFilters.end() || !it->second->hasScannedData) return 0;
            
            it->second->filter->SelectAll(it->second->scannedRoot, selected != 0);
            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall SmartFilter_GetFilterProfile(
        const wchar_t* profileName,
        ExportedFilterProfile* profile)
    {
        if (!profileName || !profile) return 0;
        
        try {
            memset(profile, 0, sizeof(ExportedFilterProfile));
            
            FilterProfile fp;
            std::wstring name = profileName;
            
            if (name == L"Minimal") {
                fp = SmartFilter::GetMinimalProfile();
            } else if (name == L"Standard") {
                fp = SmartFilter::GetStandardProfile();
            } else if (name == L"Complete") {
                fp = SmartFilter::GetCompleteProfile();
            } else if (name == L"NoCache") {
                fp = SmartFilter::GetNoCacheProfile();
            } else {
                return 0;
            }
            
            wcsncpy_s(profile->name, fp.name.c_str(), _TRUNCATE);
            wcsncpy_s(profile->description, fp.description.c_str(), _TRUNCATE);
            profile->excludedFolderCount = static_cast<int32_t>(fp.excludedFolders.size());
            profile->excludedExtensionCount = static_cast<int32_t>(fp.excludedExtensions.size());
            profile->maxFileSizeBytes = fp.maxFileSizeBytes;
            
            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    // =========================================================================
    // Dead Disk Recovery Exports - REAL IMPLEMENTATIONS
    // =========================================================================

    __declspec(dllexport) void* __stdcall DeadDiskRecovery_Create() {
        try {
            std::lock_guard<std::mutex> lock(g_deadDiskMutex);
            
            auto state = std::make_unique<DeadDiskState>();
            state->scanner = std::make_unique<DeadDiskRecoveryScanner>();
            
            void* handle = state.get();
            g_deadDiskScanners[handle] = std::move(state);
            
            OwLog::Debug(L"DeadDiskRecoveryScanner created", L"DllExport");
            return handle;
        }
        catch (...) {
            return nullptr;
        }
    }

    __declspec(dllexport) void __stdcall DeadDiskRecovery_Destroy(void* handle) {
        if (!handle) return;
        
        try {
            std::lock_guard<std::mutex> lock(g_deadDiskMutex);
            g_deadDiskScanners.erase(handle);
            OwLog::Debug(L"DeadDiskRecoveryScanner destroyed", L"DllExport");
        }
        catch (...) {}
    }

    __declspec(dllexport) int32_t __stdcall DeadDiskRecovery_ListDisks(
        void* handle,
        AdvancedProgressCallback progressCallback)
    {
        if (!handle) return 0;
        
        try {
            std::lock_guard<std::mutex> lock(g_deadDiskMutex);
            
            auto it = g_deadDiskScanners.find(handle);
            if (it == g_deadDiskScanners.end()) return 0;
            
            auto& state = it->second;
            
            // Set progress callback
            if (progressCallback) {
                state->scanner->SetProgressCallback(
                    [progressCallback](const std::wstring& status, int percent) {
                        progressCallback(status.c_str(), percent);
                    });
            }
            
            // List disks
            state->cachedDisks = state->scanner->ListAvailableDisks();
            
            return static_cast<int32_t>(state->cachedDisks.size());
        }
        catch (...) {
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall DeadDiskRecovery_GetDisk(
        void* handle,
        int32_t index,
        ExportedDiskInfo* disk)
    {
        if (!handle || !disk || index < 0) return 0;
        
        try {
            std::lock_guard<std::mutex> lock(g_deadDiskMutex);
            
            auto it = g_deadDiskScanners.find(handle);
            if (it == g_deadDiskScanners.end()) return 0;
            
            const auto& disks = it->second->cachedDisks;
            if (index >= static_cast<int32_t>(disks.size())) return 0;
            
            const auto& d = disks[index];
            
            memset(disk, 0, sizeof(ExportedDiskInfo));
            wcsncpy_s(disk->driveLetter, d.driveLetter.c_str(), _TRUNCATE);
            wcsncpy_s(disk->volumeLabel, d.volumeLabel.c_str(), _TRUNCATE);
            wcsncpy_s(disk->fileSystem, d.fileSystem.c_str(), _TRUNCATE);
            disk->totalSizeBytes = d.totalSizeBytes;
            disk->freeSpaceBytes = d.freeSpaceBytes;
            disk->isRemovable = d.isRemovable ? 1 : 0;
            disk->hasWindowsInstall = d.hasWindowsInstall ? 1 : 0;
            wcsncpy_s(disk->windowsVersion, d.windowsVersion.c_str(), _TRUNCATE);
            
            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall DeadDiskRecovery_ScanProfiles(
        void* handle,
        const wchar_t* diskRoot,
        AdvancedProgressCallback progressCallback)
    {
        if (!handle || !diskRoot) return 0;
        
        try {
            std::lock_guard<std::mutex> lock(g_deadDiskMutex);
            
            auto it = g_deadDiskScanners.find(handle);
            if (it == g_deadDiskScanners.end()) return 0;
            
            auto& state = it->second;
            
            // Set progress callback
            if (progressCallback) {
                state->scanner->SetProgressCallback(
                    [progressCallback](const std::wstring& status, int percent) {
                        progressCallback(status.c_str(), percent);
                    });
            }
            
            // Scan profiles
            auto profiles = state->scanner->ScanOfflineProfiles(diskRoot);
            
            // Cache results keyed by disk root
            state->cachedProfiles[diskRoot] = profiles;
            
            return static_cast<int32_t>(profiles.size());
        }
        catch (...) {
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall DeadDiskRecovery_GetProfile(
        void* handle,
        const wchar_t* diskRoot,
        int32_t index,
        ExportedOfflineProfile* profile)
    {
        if (!handle || !diskRoot || !profile || index < 0) return 0;
        
        try {
            std::lock_guard<std::mutex> lock(g_deadDiskMutex);
            
            auto it = g_deadDiskScanners.find(handle);
            if (it == g_deadDiskScanners.end()) return 0;
            
            auto profilesIt = it->second->cachedProfiles.find(diskRoot);
            if (profilesIt == it->second->cachedProfiles.end()) return 0;
            
            const auto& profiles = profilesIt->second;
            if (index >= static_cast<int32_t>(profiles.size())) return 0;
            
            const auto& p = profiles[index];
            
            memset(profile, 0, sizeof(ExportedOfflineProfile));
            wcsncpy_s(profile->username, p.username.c_str(), _TRUNCATE);
            wcsncpy_s(profile->sid, p.sid.c_str(), _TRUNCATE);
            wcsncpy_s(profile->profilePath, p.profilePath.c_str(), _TRUNCATE);
            wcsncpy_s(profile->originalPath, p.originalPath.c_str(), _TRUNCATE);
            profile->sizeBytes = p.sizeBytes;
            profile->isAccessible = p.isAccessible ? 1 : 0;
            profile->hasNtuserDat = p.hasNtuserDat ? 1 : 0;
            profile->hasAppData = p.hasAppData ? 1 : 0;
            
            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall DeadDiskRecovery_ExportProfile(
        void* handle,
        const wchar_t* profilePath,
        const wchar_t* destinationPath,
        int32_t includeRegistry,
        int32_t includeWiFi,
        ExportedOfflineExportResult* result,
        AdvancedProgressCallback progressCallback)
    {
        if (!handle || !profilePath || !destinationPath || !result) return 0;
        
        try {
            std::lock_guard<std::mutex> lock(g_deadDiskMutex);
            
            auto it = g_deadDiskScanners.find(handle);
            if (it == g_deadDiskScanners.end()) return 0;
            
            auto& state = it->second;
            
            // Set progress callback
            if (progressCallback) {
                state->scanner->SetProgressCallback(
                    [progressCallback](const std::wstring& status, int percent) {
                        progressCallback(status.c_str(), percent);
                    });
            }
            
            // Find the profile in cache
            OfflineProfile targetProfile;
            bool found = false;
            
            for (const auto& pair : state->cachedProfiles) {
                for (const auto& p : pair.second) {
                    if (p.profilePath == profilePath) {
                        targetProfile = p;
                        found = true;
                        break;
                    }
                }
                if (found) break;
            }
            
            if (!found) {
                // Create profile from path
                targetProfile.profilePath = profilePath;
                targetProfile.username = profilePath;
                size_t lastSlash = targetProfile.username.find_last_of(L"\\/", std::wstring::npos);
                if (lastSlash != std::wstring::npos) {
                    targetProfile.username = targetProfile.username.substr(lastSlash + 1);
                }
            }
            
            // Export
            auto exportResult = state->scanner->ExportOfflineProfile(
                targetProfile,
                destinationPath,
                includeRegistry != 0,
                includeWiFi != 0);
            
            memset(result, 0, sizeof(ExportedOfflineExportResult));
            result->success = exportResult.success ? 1 : 0;
            wcsncpy_s(result->message, exportResult.message.c_str(), _TRUNCATE);
            wcsncpy_s(result->archivePath, exportResult.archivePath.c_str(), _TRUNCATE);
            result->totalBytesExported = exportResult.totalBytesExported;
            result->filesExported = exportResult.filesExported;
            result->profilesExported = exportResult.profilesExported;
            
            return 1;
        }
        catch (...) {
            return 0;
        }
    }

    __declspec(dllexport) int32_t __stdcall DeadDiskRecovery_ValidateWindowsInstall(
        void* handle,
        const wchar_t* diskRoot)
    {
        if (!handle || !diskRoot) return 0;
        
        try {
            std::lock_guard<std::mutex> lock(g_deadDiskMutex);
            
            auto it = g_deadDiskScanners.find(handle);
            if (it == g_deadDiskScanners.end()) return 0;
            
            return it->second->scanner->ValidateWindowsInstallation(diskRoot) ? 1 : 0;
        }
        catch (...) {
            return 0;
        }
    }

    // =========================================================================
    // Legacy Aliases (ForensicMode_ names for backward compatibility)
    // =========================================================================

    __declspec(dllexport) void* __stdcall ForensicMode_Create() {
        return DeadDiskRecovery_Create();
    }

    __declspec(dllexport) void __stdcall ForensicMode_Destroy(void* handle) {
        DeadDiskRecovery_Destroy(handle);
    }

    __declspec(dllexport) int32_t __stdcall ForensicMode_ListDisks(void* handle, AdvancedProgressCallback callback) {
        return DeadDiskRecovery_ListDisks(handle, callback);
    }

    __declspec(dllexport) int32_t __stdcall ForensicMode_GetDisk(void* handle, int32_t index, ExportedDiskInfo* disk) {
        return DeadDiskRecovery_GetDisk(handle, index, disk);
    }

    __declspec(dllexport) int32_t __stdcall ForensicMode_ScanProfiles(void* handle, const wchar_t* diskRoot, AdvancedProgressCallback callback) {
        return DeadDiskRecovery_ScanProfiles(handle, diskRoot, callback);
    }

    __declspec(dllexport) int32_t __stdcall ForensicMode_GetProfile(void* handle, const wchar_t* diskRoot, int32_t index, ExportedOfflineProfile* profile) {
        return DeadDiskRecovery_GetProfile(handle, diskRoot, index, profile);
    }

} // extern "C"

// ============================================================================
// END OF STUB IMPLEMENTATIONS
// 
// To enable full functionality, add these files to dll.vcxproj:
// - ..\main\util\SmartFilter.cpp
// - ..\main\util\SystemEssentials.cpp (if exists)
// - ..\main\util\ForensicMode.cpp
// ============================================================================

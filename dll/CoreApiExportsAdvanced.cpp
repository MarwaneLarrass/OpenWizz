// ============================================================================
// CoreApiExportsAdvanced.cpp
// Advanced C-style export functions for OpenWizz v2.3.0 features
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
//
// This file provides C ABI exports for:
// - Smart Filtering - Intelligent profile size optimization
// - System Essentials - Product keys, drivers, and app repair
// - Dead Disk Recovery - Profile recovery from non-bootable disks
// ============================================================================

#include "pch.h"
#include <memory>
#include <vector>

#include "../main/header/SmartFilter.hpp"
#include "../main/header/SystemEssentials.hpp"
#include "../main/header/ForensicMode.hpp"

using namespace MigrationTool;

extern "C" {

    // =========================================================================
    // Marshaling Structures for Interop
    // =========================================================================

    // Smart Filter structures
    struct ExportedFolderInfo {
        wchar_t name[256];
        wchar_t fullPath[MAX_PATH];
        wchar_t relativePath[MAX_PATH];
        uint64_t sizeBytes;
        uint64_t fileCount;
        bool isSelected;
        bool isAccessible;
        bool isJunction;
    };

    struct ExportedScanResult {
        uint64_t totalSizeBytes;
        uint64_t selectedSizeBytes;
        uint64_t fileCount;
        uint64_t selectedFileCount;
        uint64_t folderCount;
        uint64_t excludedCount;
    };

    // System Essentials structures
    struct ExportedProductKey {
        wchar_t product[128];
        wchar_t key[64];
        wchar_t source[64];
        wchar_t edition[64];
        bool isValid;
    };

    struct ExportedDriverInfo {
        wchar_t providerName[128];
        wchar_t driverDescription[256];
        wchar_t className[64];
        wchar_t version[64];
        bool isInbox;
    };

    struct ExportedAppXInfo {
        wchar_t packageName[256];
        wchar_t version[64];
        wchar_t installLocation[MAX_PATH];
        bool isFramework;
        bool isRegistered;
    };

    // Dead Disk Recovery structures
    struct ExportedDiskInfo {
        wchar_t driveLetter[4];
        wchar_t volumeLabel[128];
        wchar_t fileSystem[16];
        uint64_t totalSizeBytes;
        uint64_t freeSpaceBytes;
        bool isRemovable;
        bool hasWindowsInstall;
        wchar_t windowsVersion[64];
    };

    struct ExportedOfflineProfile {
        wchar_t username[256];
        wchar_t sid[128];
        wchar_t profilePath[MAX_PATH];
        wchar_t originalPath[MAX_PATH];
        uint64_t sizeBytes;
        bool isAccessible;
        bool hasNtuserDat;
        bool hasAppData;
    };

    // =========================================================================
    // Smart Filter Exports
    // =========================================================================

    /// <summary>
    /// Creates a new SmartFilter instance for profile analysis
    /// </summary>
    /// <returns>Handle to SmartFilter instance, or nullptr on failure</returns>
    __declspec(dllexport) void* __stdcall SmartFilter_Create() {
        try {
            return new SmartFilter();
        } catch (...) {
            return nullptr;
        }
    }

    /// <summary>
    /// Destroys a SmartFilter instance and frees resources
    /// </summary>
    /// <param name="handle">Handle returned by SmartFilter_Create</param>
    __declspec(dllexport) void __stdcall SmartFilter_Destroy(void* handle) {
        if (!handle) return;
        try {
            delete static_cast<SmartFilter*>(handle);
        } catch (...) {}
    }

    /// <summary>
    /// Scans a profile path for filtering analysis
    /// </summary>
    /// <param name="handle">SmartFilter handle</param>
    /// <param name="profilePath">Path to user profile</param>
    /// <returns>Number of root-level folders found</returns>
    __declspec(dllexport) int32_t __stdcall SmartFilter_ScanProfile(
        void* handle,
        const wchar_t* profilePath)
    {
        if (!handle || !profilePath) return 0;
        
        try {
            auto* filter = static_cast<SmartFilter*>(handle);
            auto tree = filter->ScanProfile(profilePath);
            return static_cast<int32_t>(tree.children.size());
        } catch (...) {
            return 0;
        }
    }

    /// <summary>
    /// Calculates size statistics for current filter state
    /// </summary>
    /// <param name="handle">SmartFilter handle</param>
    /// <param name="profilePath">Path to user profile</param>
    /// <param name="result">Output structure for size statistics</param>
    /// <returns>True on success</returns>
    __declspec(dllexport) bool __stdcall SmartFilter_CalculateSize(
        void* handle,
        const wchar_t* profilePath,
        ExportedScanResult* result)
    {
        if (!handle || !profilePath || !result) return false;
        
        try {
            auto* filter = static_cast<SmartFilter*>(handle);
            auto tree = filter->ScanProfile(profilePath);
            auto scanResult = filter->CalculateSelectedSize(tree);
            
            result->totalSizeBytes = scanResult.totalSizeBytes;
            result->selectedSizeBytes = scanResult.selectedSizeBytes;
            result->fileCount = scanResult.fileCount;
            result->selectedFileCount = scanResult.selectedFileCount;
            result->folderCount = scanResult.folderCount;
            result->excludedCount = scanResult.excludedCount;
            
            return true;
        } catch (...) {
            return false;
        }
    }

    /// <summary>
    /// Gets predefined filter profile by name
    /// </summary>
    /// <param name="profileName">Filter name: Minimal, Standard, Complete, or NoCache</param>
    /// <param name="description">Output buffer for description</param>
    /// <param name="descriptionSize">Size of description buffer</param>
    /// <returns>True if profile found</returns>
    __declspec(dllexport) bool __stdcall SmartFilter_GetFilterProfile(
        const wchar_t* profileName,
        wchar_t* description,
        int32_t descriptionSize)
    {
        if (!profileName || !description || descriptionSize < 1) return false;
        
        try {
            std::wstring name = profileName;
            FilterProfile profile;
            
            if (name == L"Minimal") {
                profile = SmartFilter::GetMinimalProfile();
            } else if (name == L"Standard") {
                profile = SmartFilter::GetStandardProfile();
            } else if (name == L"Complete") {
                profile = SmartFilter::GetCompleteProfile();
            } else if (name == L"NoCache") {
                profile = SmartFilter::GetNoCacheProfile();
            } else {
                return false;
            }
            
            wcsncpy_s(description, descriptionSize, profile.description.c_str(), _TRUNCATE);
            return true;
        } catch (...) {
            return false;
        }
    }

    // =========================================================================
    // System Essentials - Product Key Exports
    // =========================================================================

    /// <summary>
    /// Creates a ProductKeyExtractor instance
    /// </summary>
    __declspec(dllexport) void* __stdcall ProductKeyExtractor_Create() {
        try {
            return new ProductKeyExtractor();
        } catch (...) {
            return nullptr;
        }
    }

    /// <summary>
    /// Destroys a ProductKeyExtractor instance
    /// </summary>
    __declspec(dllexport) void __stdcall ProductKeyExtractor_Destroy(void* handle) {
        if (!handle) return;
        try {
            delete static_cast<ProductKeyExtractor*>(handle);
        } catch (...) {}
    }

    /// <summary>
    /// Extracts all product keys from the system
    /// </summary>
    /// <returns>Number of keys found</returns>
    __declspec(dllexport) int32_t __stdcall ProductKeyExtractor_ExtractAll(void* handle) {
        if (!handle) return 0;
        
        try {
            auto* extractor = static_cast<ProductKeyExtractor*>(handle);
            auto result = extractor->ExtractAllKeys();
            return static_cast<int32_t>(result.keys.size());
        } catch (...) {
            return 0;
        }
    }

    /// <summary>
    /// Gets a specific product key by index
    /// </summary>
    __declspec(dllexport) bool __stdcall ProductKeyExtractor_GetKey(
        void* handle,
        int32_t index,
        ExportedProductKey* key)
    {
        if (!handle || !key || index < 0) return false;
        
        try {
            auto* extractor = static_cast<ProductKeyExtractor*>(handle);
            auto result = extractor->ExtractAllKeys();
            
            if (index >= static_cast<int32_t>(result.keys.size())) {
                return false;
            }
            
            const auto& k = result.keys[index];
            wcsncpy_s(key->product, _countof(key->product), k.product.c_str(), _TRUNCATE);
            wcsncpy_s(key->key, _countof(key->key), k.key.c_str(), _TRUNCATE);
            wcsncpy_s(key->source, _countof(key->source), k.source.c_str(), _TRUNCATE);
            wcsncpy_s(key->edition, _countof(key->edition), k.edition.c_str(), _TRUNCATE);
            key->isValid = k.isValid;
            
            return true;
        } catch (...) {
            return false;
        }
    }

    /// <summary>
    /// Exports product keys to XML file
    /// </summary>
    __declspec(dllexport) bool __stdcall ProductKeyExtractor_ExportToXml(
        void* handle,
        const wchar_t* outputFile)
    {
        if (!handle || !outputFile) return false;
        
        try {
            auto* extractor = static_cast<ProductKeyExtractor*>(handle);
            auto result = extractor->ExtractAllKeys();
            return extractor->ExportToXml(result.keys, outputFile);
        } catch (...) {
            return false;
        }
    }

    // =========================================================================
    // System Essentials - Driver Exports
    // =========================================================================

    /// <summary>
    /// Creates a DriverExporter instance
    /// </summary>
    __declspec(dllexport) void* __stdcall DriverExporter_Create() {
        try {
            return new DriverExporter();
        } catch (...) {
            return nullptr;
        }
    }

    /// <summary>
    /// Destroys a DriverExporter instance
    /// </summary>
    __declspec(dllexport) void __stdcall DriverExporter_Destroy(void* handle) {
        if (!handle) return;
        try {
            delete static_cast<DriverExporter*>(handle);
        } catch (...) {}
    }

    /// <summary>
    /// Gets count of third-party drivers
    /// </summary>
    __declspec(dllexport) int32_t __stdcall DriverExporter_GetDriverCount(void* handle) {
        if (!handle) return 0;
        
        try {
            auto* exporter = static_cast<DriverExporter*>(handle);
            auto drivers = exporter->ListThirdPartyDrivers();
            return static_cast<int32_t>(drivers.size());
        } catch (...) {
            return 0;
        }
    }

    /// <summary>
    /// Gets driver information by index
    /// </summary>
    __declspec(dllexport) bool __stdcall DriverExporter_GetDriver(
        void* handle,
        int32_t index,
        ExportedDriverInfo* driver)
    {
        if (!handle || !driver || index < 0) return false;
        
        try {
            auto* exporter = static_cast<DriverExporter*>(handle);
            auto drivers = exporter->ListThirdPartyDrivers();
            
            if (index >= static_cast<int32_t>(drivers.size())) {
                return false;
            }
            
            const auto& d = drivers[index];
            wcsncpy_s(driver->providerName, _countof(driver->providerName), d.providerName.c_str(), _TRUNCATE);
            wcsncpy_s(driver->driverDescription, _countof(driver->driverDescription), d.driverDescription.c_str(), _TRUNCATE);
            wcsncpy_s(driver->className, _countof(driver->className), d.className.c_str(), _TRUNCATE);
            wcsncpy_s(driver->version, _countof(driver->version), d.version.c_str(), _TRUNCATE);
            driver->isInbox = d.isInbox;
            
            return true;
        } catch (...) {
            return false;
        }
    }

    /// <summary>
    /// Exports all third-party drivers using DISM
    /// </summary>
    __declspec(dllexport) bool __stdcall DriverExporter_ExportDrivers(
        void* handle,
        const wchar_t* outputFolder)
    {
        if (!handle || !outputFolder) return false;
        
        try {
            auto* exporter = static_cast<DriverExporter*>(handle);
            auto result = exporter->ExportDrivers(outputFolder);
            return result.success;
        } catch (...) {
            return false;
        }
    }

    // =========================================================================
    // System Essentials - AppX Repair Exports
    // =========================================================================

    /// <summary>
    /// Creates an AppXManager instance
    /// </summary>
    __declspec(dllexport) void* __stdcall AppXManager_Create() {
        try {
            return new AppXManager();
        } catch (...) {
            return nullptr;
        }
    }

    /// <summary>
    /// Destroys an AppXManager instance
    /// </summary>
    __declspec(dllexport) void __stdcall AppXManager_Destroy(void* handle) {
        if (!handle) return;
        try {
            delete static_cast<AppXManager*>(handle);
        } catch (...) {}
    }

    /// <summary>
    /// Gets count of user apps
    /// </summary>
    __declspec(dllexport) int32_t __stdcall AppXManager_GetAppCount(void* handle) {
        if (!handle) return 0;
        
        try {
            auto* manager = static_cast<AppXManager*>(handle);
            auto apps = manager->ListUserApps();
            return static_cast<int32_t>(apps.size());
        } catch (...) {
            return 0;
        }
    }

    /// <summary>
    /// Gets app information by index
    /// </summary>
    __declspec(dllexport) bool __stdcall AppXManager_GetApp(
        void* handle,
        int32_t index,
        ExportedAppXInfo* app)
    {
        if (!handle || !app || index < 0) return false;
        
        try {
            auto* manager = static_cast<AppXManager*>(handle);
            auto apps = manager->ListUserApps();
            
            if (index >= static_cast<int32_t>(apps.size())) {
                return false;
            }
            
            const auto& a = apps[index];
            wcsncpy_s(app->packageName, _countof(app->packageName), a.packageName.c_str(), _TRUNCATE);
            wcsncpy_s(app->version, _countof(app->version), a.version.c_str(), _TRUNCATE);
            wcsncpy_s(app->installLocation, _countof(app->installLocation), a.installLocation.c_str(), _TRUNCATE);
            app->isFramework = a.isFramework;
            app->isRegistered = a.isRegistered;
            
            return true;
        } catch (...) {
            return false;
        }
    }

    /// <summary>
    /// Repairs all Windows Store apps by re-registering them
    /// </summary>
    __declspec(dllexport) bool __stdcall AppXManager_RepairAll(void* handle) {
        if (!handle) return false;
        
        try {
            auto* manager = static_cast<AppXManager*>(handle);
            auto result = manager->RepairAllApps();
            return result.success;
        } catch (...) {
            return false;
        }
    }

    // =========================================================================
    // Dead Disk Recovery Exports
    // =========================================================================

    /// <summary>
    /// Creates a DeadDiskRecoveryScanner instance
    /// </summary>
    __declspec(dllexport) void* __stdcall DeadDiskRecovery_Create() {
        try {
            return new DeadDiskRecoveryScanner();
        } catch (...) {
            return nullptr;
        }
    }

    /// <summary>
    /// Destroys a DeadDiskRecoveryScanner instance
    /// </summary>
    __declspec(dllexport) void __stdcall DeadDiskRecovery_Destroy(void* handle) {
        if (!handle) return;
        try {
            delete static_cast<DeadDiskRecoveryScanner*>(handle);
        } catch (...) {}
    }

    /// <summary>
    /// Lists all available disks on the system
    /// </summary>
    /// <returns>Number of disks found</returns>
    __declspec(dllexport) int32_t __stdcall DeadDiskRecovery_ListDisks(void* handle) {
        if (!handle) return 0;
        
        try {
            auto* scanner = static_cast<DeadDiskRecoveryScanner*>(handle);
            auto disks = scanner->ListAvailableDisks();
            return static_cast<int32_t>(disks.size());
        } catch (...) {
            return 0;
        }
    }

    /// <summary>
    /// Gets disk information by index
    /// </summary>
    __declspec(dllexport) bool __stdcall DeadDiskRecovery_GetDisk(
        void* handle,
        int32_t index,
        ExportedDiskInfo* disk)
    {
        if (!handle || !disk || index < 0) return false;
        
        try {
            auto* scanner = static_cast<DeadDiskRecoveryScanner*>(handle);
            auto disks = scanner->ListAvailableDisks();
            
            if (index >= static_cast<int32_t>(disks.size())) {
                return false;
            }
            
            const auto& d = disks[index];
            wcsncpy_s(disk->driveLetter, _countof(disk->driveLetter), d.driveLetter.c_str(), _TRUNCATE);
            wcsncpy_s(disk->volumeLabel, _countof(disk->volumeLabel), d.volumeLabel.c_str(), _TRUNCATE);
            wcsncpy_s(disk->fileSystem, _countof(disk->fileSystem), d.fileSystem.c_str(), _TRUNCATE);
            wcsncpy_s(disk->windowsVersion, _countof(disk->windowsVersion), d.windowsVersion.c_str(), _TRUNCATE);
            disk->totalSizeBytes = d.totalSizeBytes;
            disk->freeSpaceBytes = d.freeSpaceBytes;
            disk->isRemovable = d.isRemovable;
            disk->hasWindowsInstall = d.hasWindowsInstall;
            
            return true;
        } catch (...) {
            return false;
        }
    }

    /// <summary>
    /// Scans an offline disk for user profiles
    /// </summary>
    /// <returns>Number of profiles found</returns>
    __declspec(dllexport) int32_t __stdcall DeadDiskRecovery_ScanProfiles(
        void* handle,
        const wchar_t* diskRoot)
    {
        if (!handle || !diskRoot) return 0;
        
        try {
            auto* scanner = static_cast<DeadDiskRecoveryScanner*>(handle);
            auto profiles = scanner->ScanOfflineProfiles(diskRoot);
            return static_cast<int32_t>(profiles.size());
        } catch (...) {
            return 0;
        }
    }

    /// <summary>
    /// Gets offline profile information by index
    /// </summary>
    __declspec(dllexport) bool __stdcall DeadDiskRecovery_GetProfile(
        void* handle,
        const wchar_t* diskRoot,
        int32_t index,
        ExportedOfflineProfile* profile)
    {
        if (!handle || !diskRoot || !profile || index < 0) return false;
        
        try {
            auto* scanner = static_cast<DeadDiskRecoveryScanner*>(handle);
            auto profiles = scanner->ScanOfflineProfiles(diskRoot);
            
            if (index >= static_cast<int32_t>(profiles.size())) {
                return false;
            }
            
            const auto& p = profiles[index];
            wcsncpy_s(profile->username, _countof(profile->username), p.username.c_str(), _TRUNCATE);
            wcsncpy_s(profile->sid, _countof(profile->sid), p.sid.c_str(), _TRUNCATE);
            wcsncpy_s(profile->profilePath, _countof(profile->profilePath), p.profilePath.c_str(), _TRUNCATE);
            wcsncpy_s(profile->originalPath, _countof(profile->originalPath), p.originalPath.c_str(), _TRUNCATE);
            profile->sizeBytes = p.sizeBytes;
            profile->isAccessible = p.isAccessible;
            profile->hasNtuserDat = p.hasNtuserDat;
            profile->hasAppData = p.hasAppData;
            
            return true;
        } catch (...) {
            return false;
        }
    }

    /// <summary>
    /// Exports an offline profile to a destination folder
    /// </summary>
    __declspec(dllexport) bool __stdcall DeadDiskRecovery_ExportProfile(
        void* handle,
        const wchar_t* profilePath,
        const wchar_t* destinationPath)
    {
        if (!handle || !profilePath || !destinationPath) return false;
        
        try {
            auto* scanner = static_cast<DeadDiskRecoveryScanner*>(handle);
            
            // Find profile by path
            std::wstring diskRoot = std::wstring(profilePath).substr(0, 3);
            auto profiles = scanner->ScanOfflineProfiles(diskRoot);
            
            for (const auto& p : profiles) {
                if (p.profilePath == profilePath) {
                    auto result = scanner->ExportOfflineProfile(p, destinationPath, true, true);
                    return result.success;
                }
            }
            
            return false;
        } catch (...) {
            return false;
        }
    }

    // Legacy aliases for backward compatibility
    __declspec(dllexport) void* __stdcall ForensicMode_Create() {
        return DeadDiskRecovery_Create();
    }

    __declspec(dllexport) void __stdcall ForensicMode_Destroy(void* handle) {
        DeadDiskRecovery_Destroy(handle);
    }

    __declspec(dllexport) int32_t __stdcall ForensicMode_ListDisks(void* handle) {
        return DeadDiskRecovery_ListDisks(handle);
    }

    __declspec(dllexport) bool __stdcall ForensicMode_GetDisk(void* handle, int32_t index, ExportedDiskInfo* disk) {
        return DeadDiskRecovery_GetDisk(handle, index, disk);
    }

    __declspec(dllexport) int32_t __stdcall ForensicMode_ScanProfiles(void* handle, const wchar_t* diskRoot) {
        return DeadDiskRecovery_ScanProfiles(handle, diskRoot);
    }

    __declspec(dllexport) bool __stdcall ForensicMode_GetProfile(void* handle, const wchar_t* diskRoot, int32_t index, ExportedOfflineProfile* profile) {
        return DeadDiskRecovery_GetProfile(handle, diskRoot, index, profile);
    }

    __declspec(dllexport) bool __stdcall ForensicMode_ExportProfile(void* handle, const wchar_t* profilePath, const wchar_t* destinationPath) {
        return DeadDiskRecovery_ExportProfile(handle, profilePath, destinationPath);
    }

    // =========================================================================
    // Unified System Essentials Export
    // =========================================================================

    /// <summary>
    /// Exports all system essentials (keys, drivers, WiFi) to a folder
    /// </summary>
    __declspec(dllexport) bool __stdcall SystemEssentials_ExportAll(
        const wchar_t* outputFolder,
        bool exportProductKeys,
        bool exportDrivers)
    {
        if (!outputFolder) return false;
        
        try {
            SystemEssentials essentials;
            SystemEssentialsOptions opts;
            opts.exportProductKeys = exportProductKeys;
            opts.exportDrivers = exportDrivers;
            opts.exportWiFiProfiles = true;
            
            auto result = essentials.ExportAll(outputFolder, opts);
            return result.success;
        } catch (...) {
            return false;
        }
    }

} // extern "C"

// ============================================================================
// END OF STUB IMPLEMENTATIONS
//
// To enable full functionality:
// 1. Compile SmartFilter.cpp
// 2. Compile SystemEssentials.cpp
// 3. Compile ForensicMode.cpp
// 4. Uncomment includes at top of this file
// 5. Replace stub implementations with real code from original version
// ============================================================================

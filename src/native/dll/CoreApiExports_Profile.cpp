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
#include "../include/ProfileSizeCalculator.hpp"
#include "CoreApiExports_Internal.hpp"
#include <algorithm>

using namespace MigrationTool;

extern "C" {

// =========================================================================
// Profile Discovery
// =========================================================================

__declspec(dllexport) int32_t __stdcall CoreApi_GetProfileCount(void* handle) {
    if (!handle) return 0;
    
    try {
    std::scoped_lock lock(GetProfileCache().mutex);
        
    if (GetProfileCache().cached) {
            return static_cast<int32_t>(GetProfileCache().profiles.size());
        }
        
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
        std::scoped_lock lock(GetProfileCache().mutex);
        
        if (!GetProfileCache().cached) {
            const auto* apiHandle = ToHandle(handle);
            if (!apiHandle || !apiHandle->get()) return 0;
            
            GetProfileCache().profiles = apiHandle->get()->ScanProfiles();
            GetProfileCache().cached = true;
        }
        
        if (index >= static_cast<int32_t>(GetProfileCache().profiles.size())) {
            return 0;
        }

        const auto& p = GetProfileCache().profiles[static_cast<size_t>(index)];
        
        memset(profile, 0, sizeof(ExportedProfile));
        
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

__declspec(dllexport) int32_t __stdcall CoreApi_GetProfiles(
    void* handle,
    ExportedProfile* profiles,
    const int32_t maxCount,
    int32_t* actualCount)
{
    if (!handle || !profiles || maxCount <= 0 || !actualCount) return 0;
    
    *actualCount = 0;
    
    try {
        std::scoped_lock lock(GetProfileCache().mutex);
        
        if (!GetProfileCache().cached) {
            const auto* apiHandle = ToHandle(handle);
            if (!apiHandle || !apiHandle->get()) return 0;
            
            GetProfileCache().profiles = apiHandle->get()->ScanProfiles();
            GetProfileCache().cached = true;
        }
        
        const auto count = static_cast<int32_t>(GetProfileCache().profiles.size());
        int32_t toCopy = std::min(count, maxCount);
        
        for (int32_t i = 0; i < toCopy; i++) {
            const auto& p = GetProfileCache().profiles[i];
            
            memset(&profiles[i], 0, sizeof(ExportedProfile));
            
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

__declspec(dllexport) int32_t __stdcall CoreApi_CheckProfileExists(
    void* handle,
    const wchar_t* username,
    ExportedProfileConflictInfo* conflictInfo)
{
    if (!handle || !username || !conflictInfo) return 0;

    memset(conflictInfo, 0, sizeof(ExportedProfileConflictInfo));

    try {
        std::scoped_lock lock(GetProfileCache().mutex);
        
        if (!GetProfileCache().cached) {
            const auto* apiHandle = ToHandle(handle);
            if (!apiHandle || !apiHandle->get()) return 0;
            
            GetProfileCache().profiles = apiHandle->get()->ScanProfiles();
            GetProfileCache().cached = true;
        }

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
// Profile Size Calculation (Native C++ Implementation)
// =========================================================================

__declspec(dllexport) uint64_t __stdcall CoreApi_CalculateProfileSize(
    const wchar_t* profilePath,
    int32_t useParallel)
{
    if (!profilePath) return 0;
    
    try {
        SizeCalculationOptions options;
        options.useParallelScanning = (useParallel != 0);
        options.followJunctions = false;
        options.followSymlinks = false;
        
        auto result = ProfileSizeCalculator::CalculateDirectorySize(profilePath, options);
        return result.success ? result.totalSize : 0;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_CalculateMultipleProfileSizes(
    const wchar_t** profilePaths,
    int32_t pathCount,
    uint64_t* sizes,
    int32_t useParallel)
{
    if (!profilePaths || !sizes || pathCount <= 0) return 0;
    
    try {
        std::vector<std::wstring> paths;
        paths.reserve(pathCount);
        
        for (int32_t i = 0; i < pathCount; ++i) {
            if (profilePaths[i]) {
                paths.emplace_back(profilePaths[i]);
            }
        }
        
        SizeCalculationOptions options;
        options.useParallelScanning = (useParallel != 0);
        options.followJunctions = false;
        
        auto results = ProfileSizeCalculator::CalculateMultipleSizes(paths, options);
        
        for (int32_t i = 0; i < pathCount; ++i) {
            if (profilePaths[i]) {
                auto it = results.find(profilePaths[i]);
                sizes[i] = (it != results.end()) ? it->second : 0;
            }
            else {
                sizes[i] = 0;
            }
        }
        
        return 1;
    }
    catch (...) {
        return 0;
    }
}

} // extern "C"

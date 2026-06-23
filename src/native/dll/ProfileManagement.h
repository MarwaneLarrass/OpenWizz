// ============================================================================
// ProfileManagement.h
// Native profile management operations for high-performance profile handling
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

#pragma once

#ifndef PROFILE_MANAGEMENT_H
#define PROFILE_MANAGEMENT_H

#include <windows.h>
#include <cstdint>

// ============================================================================
// Exported Structures - Must match C# interop structs exactly
// ============================================================================

#pragma pack(push, 4)

/// <summary>
/// Native profile information structure
/// Optimized for marshalling to C#
/// </summary>
struct NativeProfileInfo {
    wchar_t Username[256];
    wchar_t Path[520];          // MAX_PATH * 2 for long paths
    wchar_t Sid[128];
    wchar_t DomainName[128];
    int32_t Status;             // ProfileStatus enum
    int32_t IsDomain;
    int32_t HasLocalProfile;
    int32_t IsLoaded;
    int64_t ProfileSize;
    int64_t LastUseTime;
};

/// <summary>
/// Result structure for profile operations
/// </summary>
struct NativeProfileResult {
    int32_t Success;
    int32_t ErrorCode;
    wchar_t ErrorMessage[512];
    int32_t ItemsProcessed;
    int32_t ItemsFailed;
};

/// <summary>
/// Local user account information
/// </summary>
struct NativeLocalUserInfo {
    wchar_t Username[256];
    wchar_t Sid[128];
    wchar_t Description[512];
    int32_t IsDisabled;
    int32_t IsAdmin;
    int32_t HasProfile;
};

/// <summary>
/// Directory deletion options
/// </summary>
struct DeleteDirectoryOptions {
    int32_t HandleJunctionPoints;   // Don't recurse into junction points
    int32_t SkipInUseFiles;         // Skip files that are locked
    int32_t MarkForRebootDelete;    // Mark remaining files for reboot deletion
    int32_t RemoveReadOnly;         // Remove read-only attributes
};

#pragma pack(pop)

// ============================================================================
// Exported Functions - Profile Enumeration
// ============================================================================

extern "C" {

/// <summary>
/// Enumerate all user profiles from registry (fast native implementation)
/// Replaces GetProfilesFallback() in C#
/// </summary>
/// <param name="profiles">Output array of profiles</param>
/// <param name="maxProfiles">Maximum profiles to return</param>
/// <param name="actualCount">Actual number of profiles found</param>
/// <param name="includeUnconstructed">Include accounts without profiles</param>
/// <returns>1 on success, 0 on failure</returns>
__declspec(dllexport) int32_t __stdcall ProfileMgmt_EnumerateProfiles(
    NativeProfileInfo* profiles,
    int32_t maxProfiles,
    int32_t* actualCount,
    int32_t includeUnconstructed);

/// <summary>
/// Enumerate local user accounts (fast native NetUserEnum)
/// Replaces EnumerateLocalUsers() in C#
/// </summary>
__declspec(dllexport) int32_t __stdcall ProfileMgmt_EnumerateLocalUsers(
    NativeLocalUserInfo* users,
    int32_t maxUsers,
    int32_t* actualCount);

/// <summary>
/// Get SID for a username (fast native LookupAccountName)
/// Replaces GetUserSidByUsername() in C#
/// </summary>
__declspec(dllexport) int32_t __stdcall ProfileMgmt_GetUserSid(
    const wchar_t* username,
    const wchar_t* domain,
    wchar_t* sidBuffer,
    int32_t bufferSize);

/// <summary>
/// Check if profile is loaded (NTUSER.DAT locked)
/// </summary>
__declspec(dllexport) int32_t __stdcall ProfileMgmt_IsProfileLoaded(
    const wchar_t* profilePath);

// ============================================================================
// Exported Functions - Directory Operations
// ============================================================================

/// <summary>
/// Delete directory recursively with junction point handling
/// Replaces DeleteDirectoryRecursive() in C#
/// ~3-5x faster than managed implementation
/// </summary>
__declspec(dllexport) int32_t __stdcall ProfileMgmt_DeleteDirectoryRecursive(
    const wchar_t* path,
    const DeleteDirectoryOptions* options,
    NativeProfileResult* result);

/// <summary>
/// Mark path for deletion on next reboot
/// </summary>
__declspec(dllexport) int32_t __stdcall ProfileMgmt_MarkForRebootDelete(
    const wchar_t* path);

/// <summary>
/// Check if path is a reparse point (junction/symlink)
/// </summary>
__declspec(dllexport) int32_t __stdcall ProfileMgmt_IsReparsePoint(
    const wchar_t* path);

// ============================================================================
// Exported Functions - Registry Operations
// ============================================================================

/// <summary>
/// Remove profile from ProfileList registry
/// Replaces RemoveProfileFromRegistry() in C#
/// </summary>
__declspec(dllexport) int32_t __stdcall ProfileMgmt_RemoveFromRegistry(
    const wchar_t* sid,
    NativeProfileResult* result);

/// <summary>
/// Get profile path from registry by SID
/// </summary>
__declspec(dllexport) int32_t __stdcall ProfileMgmt_GetProfilePath(
    const wchar_t* sid,
    wchar_t* pathBuffer,
    int32_t bufferSize);

// ============================================================================
// Exported Functions - Complete Profile Deletion
// ============================================================================

/// <summary>
/// Complete profile deletion (directory + registry + account)
/// Single native call for maximum performance
/// Replaces DeleteProfile() in C#
/// </summary>
__declspec(dllexport) int32_t __stdcall ProfileMgmt_DeleteProfile(
    const wchar_t* username,
    int32_t deleteUserAccount,
    int32_t forceDelete,
    NativeProfileResult* result);

// ============================================================================
// Exported Functions - Availability Check
// ============================================================================

/// <summary>
/// Check if ProfileManagement API is available
/// </summary>
__declspec(dllexport) int32_t __stdcall ProfileMgmt_IsAvailable(void);

/// <summary>
/// Get API version
/// </summary>
__declspec(dllexport) int32_t __stdcall ProfileMgmt_GetVersion(void);

} // extern "C"

#endif // PROFILE_MANAGEMENT_H

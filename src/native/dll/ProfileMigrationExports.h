// ============================================================================
// ProfileMigrationExports.h
// Full AD profile migration pipeline — native C++ backend
//
// Implements all 4 phases in C++ to eliminate managed overhead:
//   Phase 1  SID resolution   via LookupAccountNameW
//   Phase 2  Registry cleanup  .bak removal, ProfileList entry, flag reset
//   Phase 3  Filesystem ACLs  ownership transfer + GENERIC_ALL DACL
//   Phase 4  Hive validation  RegLoadKeyW test-load with log-repair fallback
//
// Copyright (C) 2026 Sartome / OpenWizz Contributors
// SPDX-License-Identifier: GPL-3.0-or-later
// ============================================================================

#pragma once

#ifndef PROFILE_MIGRATION_EXPORTS_H
#define PROFILE_MIGRATION_EXPORTS_H

#include <windows.h>
#include <cstdint>

// ============================================================================
// Structures — must match C# interop structs exactly (Pack=4)
// ============================================================================

#pragma pack(push, 4)

/// <summary>
/// Options for the full profile migration pipeline.
/// Passed by the C# layer; all strings are null-terminated UTF-16.
/// </summary>
struct NativeProfileMigOptions {
    /// Account in DOMAIN\username format (e.g. CONTOSO\marwane.elarrass)
    wchar_t TargetAccountName[256];

    /// Full path to the existing profile folder (e.g. C:\Users\marwane.temp)
    wchar_t SourceProfilePath[520];

    /// Optional DC name for SID lookup — empty means default DC
    wchar_t DomainController[256];

    /// Non-zero = validate only, no registry or ACL writes
    int32_t DryRun;

    /// Non-zero = apply ACL changes recursively to all children
    int32_t ApplyAclRecursively;

    /// Non-zero = run hive test-load as final validation step
    int32_t ValidateHive;
};

/// <summary>
/// Detailed result returned after execution.
/// </summary>
struct NativeProfileMigResult {
    int32_t  Success;
    int32_t  FinalPhase;          ///< ProfileMigrationPhase enum value
    wchar_t  Message[512];
    wchar_t  ResolvedSid[128];
    int32_t  BakKeyRemoved;
    int32_t  ProfileListUpdated;
    int32_t  AclItemsProcessed;
    int32_t  HiveValidationPassed;
    wchar_t  Warnings[2048];      ///< LF-separated warning strings
    int32_t  LastWin32Error;
};

/// <summary>
/// Identity resolution result — returned by ProfileMig_ResolveSid.
/// </summary>
struct NativeIdentityResult {
    int32_t Success;
    wchar_t SidString[128];
    wchar_t ResolvedDomain[256];
    wchar_t ResolvedUsername[256];
    wchar_t ErrorMessage[512];
};

#pragma pack(pop)

// ============================================================================
// Progress Callback
// ============================================================================

/// <summary>
/// Called from the pipeline on each phase transition.
/// percentComplete: 0..100
/// phase:           ProfileMigrationPhase value
/// message:         UTF-16 status string (valid only during the callback)
/// </summary>
typedef void (__stdcall *ProfileMigProgressCallback)(
    int32_t         percentComplete,
    int32_t         phase,
    const wchar_t*  message);

// ============================================================================
// Exported Functions
// ============================================================================

extern "C" {

/// <summary>
/// Phase 1 — Resolve an AD account to its SID string.
/// Tries the native DC path first; falls back to LookupAccountNameW.
/// </summary>
/// <param name="accountName">DOMAIN\username or plain username</param>
/// <param name="domainController">Optional DC hostname — may be nullptr</param>
/// <param name="result">Filled on return</param>
/// <returns>1 on success, 0 on failure</returns>
__declspec(dllexport) int32_t __stdcall ProfileMig_ResolveSid(
    const wchar_t*        accountName,
    const wchar_t*        domainController,
    NativeIdentityResult* result);

/// <summary>
/// Phase 2 — Registry cleanup for a profile remapping.
/// Removes [SID].bak if present, creates/updates the ProfileList entry
/// with profilePath, and zeros out RefCount, State, and Flags.
/// </summary>
/// <returns>1 on success, 0 on failure (LastWin32Error set in result)</returns>
__declspec(dllexport) int32_t __stdcall ProfileMig_CleanupProfileList(
    const wchar_t*      sidString,
    const wchar_t*      profilePath,
    NativeProfileMigResult* result);

/// <summary>
/// Phase 4 — Validate NTUSER.DAT integrity via RegLoadKeyW test-load.
/// If the first load fails, repairs hive-log permissions and retries once.
/// </summary>
/// <returns>1 if hive loaded successfully, 0 otherwise</returns>
__declspec(dllexport) int32_t __stdcall ProfileMig_ValidateHive(
    const wchar_t* profilePath);

/// <summary>
/// Full 4-phase pipeline: identity → registry → ACL → hive validation.
/// All heavy work runs inside the DLL; the C# layer is a thin P/Invoke call.
/// </summary>
/// <param name="options">Migration configuration</param>
/// <param name="progressCallback">Optional progress callback (may be nullptr)</param>
/// <param name="result">Detailed result filled on return</param>
/// <returns>1 on success, 0 on failure</returns>
__declspec(dllexport) int32_t __stdcall ProfileMig_Execute(
    const NativeProfileMigOptions* options,
    ProfileMigProgressCallback     progressCallback,
    NativeProfileMigResult*        result);

} // extern "C"

#endif // PROFILE_MIGRATION_EXPORTS_H

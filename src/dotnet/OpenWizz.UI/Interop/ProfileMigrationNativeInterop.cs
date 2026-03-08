/*
    Copyright (C) 2026 Sartome

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

using System;
using System.Runtime.InteropServices;

// SYSLIB1054: Cannot migrate to LibraryImport — structs use ByValTStr (fixed-size UTF-16 buffers)
// which is not supported by the LibraryImportAttribute source generator.
#pragma warning disable SYSLIB1054

namespace OpenWizz.UI.Interop;

/// <summary>
/// Options passed to <see cref="ProfileMigrationNative.ProfileMig_Execute"/>.
/// Must match <c>NativeProfileMigOptions</c> in <c>ProfileMigrationExports.h</c>.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public struct NativeProfileMigOptions
{
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
    public string TargetAccountName;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 520)]
    public string SourceProfilePath;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
    public string DomainController;

    public int DryRun;
    public int ApplyAclRecursively;
    public int ValidateHive;
}

/// <summary>
/// Result returned by <see cref="ProfileMigrationNative.ProfileMig_Execute"/>.
/// Must match <c>NativeProfileMigResult</c> in <c>ProfileMigrationExports.h</c>.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public struct NativeProfileMigResult
{
    public int Success;
    public int FinalPhase;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
    public string Message;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
    public string ResolvedSid;

    public int BakKeyRemoved;
    public int ProfileListUpdated;
    public int AclItemsProcessed;
    public int HiveValidationPassed;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 2048)]
    public string Warnings;

    public int LastWin32Error;
}

/// <summary>
/// Identity resolution result from <see cref="ProfileMigrationNative.ProfileMig_ResolveSid"/>.
/// Must match <c>NativeIdentityResult</c> in <c>ProfileMigrationExports.h</c>.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public struct NativeIdentityResult
{
    public int Success;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
    public string SidString;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
    public string ResolvedDomain;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
    public string ResolvedUsername;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
    public string ErrorMessage;
}

// ============================================================================
// Progress Callback Delegate
// ============================================================================

/// <summary>
/// Callback from the C++ migration pipeline on each phase transition.
/// Must match <c>ProfileMigProgressCallback</c> in <c>ProfileMigrationExports.h</c>.
/// </summary>
[UnmanagedFunctionPointer(CallingConvention.StdCall, CharSet = CharSet.Unicode)]
public delegate void ProfileMigProgressCallback(
    int percentComplete,
    int phase,
    [MarshalAs(UnmanagedType.LPWStr)] string message);

// ============================================================================
// P/Invoke Declarations — thin wrappers over OpenWizz.dll C++ exports
// ============================================================================

/// <summary>
/// Native profile migration functions — all heavy logic runs in C++.
/// Internal: consumed by <see cref="OpenWizz.Core.Impl.ProfileMigrationService"/>
/// and exposed to the test assembly via <c>InternalsVisibleTo</c>.
/// </summary>
internal static class ProfileMigrationNative
{
    private const string DllName = "OpenWizz.dll";

    /// <summary>
    /// Phase 1 — Resolve AD account name to SID string.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall,
               CharSet = CharSet.Unicode)]
    public static extern int ProfileMig_ResolveSid(
        [MarshalAs(UnmanagedType.LPWStr)] string accountName,
        [MarshalAs(UnmanagedType.LPWStr)] string? domainController,
        out NativeIdentityResult result);

    /// <summary>
    /// Phase 2 — Clean ProfileList registry: remove .bak, upsert entry, zero flags.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall,
               CharSet = CharSet.Unicode)]
    public static extern int ProfileMig_CleanupProfileList(
        [MarshalAs(UnmanagedType.LPWStr)] string sidString,
        [MarshalAs(UnmanagedType.LPWStr)] string profilePath,
        out NativeProfileMigResult result);

    /// <summary>
    /// Phase 4 — Validate NTUSER.DAT via RegLoadKeyW test-load.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall,
               CharSet = CharSet.Unicode)]
    public static extern int ProfileMig_ValidateHive(
        [MarshalAs(UnmanagedType.LPWStr)] string profilePath);

    /// <summary>
    /// Full 4-phase pipeline: identity → registry → ACL → hive.
    /// This is the primary entry point — all work happens inside the DLL.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall,
               CharSet = CharSet.Unicode)]
    public static extern int ProfileMig_Execute(
        ref NativeProfileMigOptions options,
        ProfileMigProgressCallback? progressCallback,
        out NativeProfileMigResult result);
}

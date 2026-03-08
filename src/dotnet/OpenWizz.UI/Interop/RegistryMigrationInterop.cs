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

namespace OpenWizz.UI.Interop;

#region Native Structures - MUST MATCH C++ EXACTLY

/// <summary>
/// Native Transwiz migration stats - matches C++ TranswizStats.
/// </summary>
[StructLayout(LayoutKind.Sequential, Pack = 4)]
internal struct NativeTranswizStats
{
    public ulong KeysProcessed;
    public ulong ValuesScanned;
    public ulong ValuesReplaced;
    public ulong BinaryValuesScanned;
    public ulong BinaryValuesReplaced;
    public ulong AclsUpdated;
    public ulong Errors;
}

/// <summary>
/// Native KnownFolder check result.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
internal struct NativeKnownFolderCheck
{
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)]
    public string FolderName;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 520)]
    public string ExpectedPath;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 520)]
    public string ActualPath;

    public int IsAligned;
}

/// <summary>
/// Native Transwiz archive info.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
internal struct NativeTranswizArchiveInfo
{
    public int IsValid;
    public int Format;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
    public string SourceUsername;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
    public string SourceSid;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)]
    public string SourceOsVersion;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 520)]
    public string SourceProfilePath;

    public long CompressedSize;
    public long UncompressedSize;
    public int FileCount;
    public int IsEncrypted;
    public int HasRegistryHive;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
    public string ValidationMessage;
}

#endregion

#region Callback Delegates

/// <summary>
/// Progress callback for Transwiz migration - called from native worker thread.
/// </summary>
[UnmanagedFunctionPointer(CallingConvention.StdCall, CharSet = CharSet.Unicode)]
internal delegate void TranswizProgressCallback(
    int percentComplete,
    ulong keysProcessed,
    [MarshalAs(UnmanagedType.LPWStr)] string currentKey);

#endregion

#region Native Methods

/// <summary>
/// P/Invoke declarations for the registry migration and Transwiz import native layer.
/// </summary>
internal static partial class RegistryMigrationNativeMethods
{
    private const string DllName = "OpenWizz.dll";

    #region TranswizEngine

    /// <summary>
    /// Create a TranswizEngine instance.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern IntPtr TranswizEngine_Create();

    /// <summary>
    /// Destroy a TranswizEngine instance.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern void TranswizEngine_Destroy(IntPtr engine);

    /// <summary>
    /// Mount an NTUSER.DAT hive.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int TranswizEngine_MountHive(
        IntPtr engine,
        [MarshalAs(UnmanagedType.LPWStr)] string hivePath);

    /// <summary>
    /// Unmount the currently mounted hive.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int TranswizEngine_UnmountHive(IntPtr engine);

    /// <summary>
    /// Check if a hive is currently mounted.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int TranswizEngine_IsMounted(IntPtr engine);

    /// <summary>
    /// Perform recursive SID replacement.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int TranswizEngine_ReplaceSid(
        IntPtr engine,
        [MarshalAs(UnmanagedType.LPWStr)] string sourceSid,
        [MarshalAs(UnmanagedType.LPWStr)] string targetSid,
        TranswizProgressCallback? progressCallback,
        out NativeTranswizStats stats);

    /// <summary>
    /// Apply hive permissions for the target SID.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int TranswizEngine_ApplyPermissions(
        IntPtr engine,
        [MarshalAs(UnmanagedType.LPWStr)] string targetSid);

    /// <summary>
    /// Full migration: mount → replace SIDs → permissions → unmount.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int TranswizEngine_MigrateHive(
        IntPtr engine,
        [MarshalAs(UnmanagedType.LPWStr)] string hivePath,
        [MarshalAs(UnmanagedType.LPWStr)] string sourceSid,
        [MarshalAs(UnmanagedType.LPWStr)] string targetSid,
        TranswizProgressCallback? progressCallback,
        out NativeTranswizStats stats);

    #endregion

    #region ProfSvcManager

    /// <summary>
    /// Ensure a ProfileList entry exists for the given SID.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int ProfSvc_EnsureProfileListEntry(
        [MarshalAs(UnmanagedType.LPWStr)] string sid,
        [MarshalAs(UnmanagedType.LPWStr)] string profileImagePath);

    /// <summary>
    /// Reset session state (RefCount and State) for clean first-login.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int ProfSvc_ResetSessionState(
        [MarshalAs(UnmanagedType.LPWStr)] string sid);

    /// <summary>
    /// Verify KnownFolders alignment.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int ProfSvc_VerifyKnownFolders(
        [MarshalAs(UnmanagedType.LPWStr)] string profilePath,
        [MarshalAs(UnmanagedType.LPWStr)] string hivePath,
        [Out] NativeKnownFolderCheck[] buffer,
        int bufferCount);

    /// <summary>
    /// Align KnownFolder paths in the mounted hive.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int ProfSvc_AlignKnownFolders(
        [MarshalAs(UnmanagedType.LPWStr)] string oldProfilePath,
        [MarshalAs(UnmanagedType.LPWStr)] string newProfilePath,
        [MarshalAs(UnmanagedType.LPWStr)] string hivePath);

    /// <summary>
    /// Attempt to clean up an orphaned hive mount.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int TranswizEngine_CleanupOrphanedMount();

    #endregion

    #region Transwiz Archive Import

    /// <summary>
    /// Validate a .transwiz archive and return metadata.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int TranswizImport_Validate(
        [MarshalAs(UnmanagedType.LPWStr)] string archivePath,
        [MarshalAs(UnmanagedType.LPWStr)] string? password,
        out NativeTranswizArchiveInfo info);

    /// <summary>
    /// Extract a .transwiz archive to a staging directory.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int TranswizImport_ExtractToStaging(
        [MarshalAs(UnmanagedType.LPWStr)] string archivePath,
        [MarshalAs(UnmanagedType.LPWStr)] string? password,
        [MarshalAs(UnmanagedType.LPWStr)] string stagingPath,
        TranswizProgressCallback? progressCallback);

    #endregion
}

#endregion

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

/// <summary>
/// Native file system operations using high-performance C++ implementations.
/// Note: S4200 suppressed - P/Invoke methods are intentionally public
/// for direct access from multiple services in the application.
/// </summary>
public static class CoreApiNativeFileSystem
{
    private const string DllName = "OpenWizz.dll";

    // =====================================================================
    // File Copy Operations (Native CopyFileEx)
    // =====================================================================

    /// <summary>
    /// Copy file using native CopyFileEx for maximum performance.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool CoreApi_CopyFile(
        [MarshalAs(UnmanagedType.LPWStr)] string sourcePath,
        [MarshalAs(UnmanagedType.LPWStr)] string destPath,
        [MarshalAs(UnmanagedType.Bool)] bool failIfExists,
        IntPtr progressCallback);

    /// <summary>
    /// Copy directory tree using parallel C++ implementation.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool CoreApi_CopyDirectory(
        [MarshalAs(UnmanagedType.LPWStr)] string sourcePath,
        [MarshalAs(UnmanagedType.LPWStr)] string destPath,
        [MarshalAs(UnmanagedType.Bool)] bool copyJunctions,
        IntPtr progressCallback);

    /// <summary>
    /// Delete directory recursively with junction point handling.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool CoreApi_DeleteDirectory(
        [MarshalAs(UnmanagedType.LPWStr)] string dirPath,
        [MarshalAs(UnmanagedType.Bool)] bool deleteJunctions);

    /// <summary>
    /// Move file with native MoveFileEx.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool CoreApi_MoveFile(
        [MarshalAs(UnmanagedType.LPWStr)] string sourcePath,
        [MarshalAs(UnmanagedType.LPWStr)] string destPath,
        [MarshalAs(UnmanagedType.Bool)] bool replaceExisting);

    /// <summary>
    /// Check if path is a junction point.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool CoreApi_IsJunctionPoint(
        [MarshalAs(UnmanagedType.LPWStr)] string path);

    /// <summary>
    /// Check if path exists (optimized).
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool CoreApi_PathExists(
        [MarshalAs(UnmanagedType.LPWStr)] string path);

    // =====================================================================
    // Profile Size Calculation (Parallel C++)
    // =====================================================================

    /// <summary>
    /// Calculate profile size using parallel C++ scanning.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern ulong CoreApi_CalculateProfileSize(
        [MarshalAs(UnmanagedType.LPWStr)] string profilePath,
        [MarshalAs(UnmanagedType.Bool)] bool useParallel);

    /// <summary>
    /// Calculate multiple profile sizes in parallel.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool CoreApi_CalculateMultipleProfileSizes(
        [MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.LPWStr)] string[] profilePaths,
        int pathCount,
        [Out] ulong[] sizes,
        [MarshalAs(UnmanagedType.Bool)] bool useParallel);

    // =====================================================================
    // Registry Operations (Native RegXxx APIs)
    // =====================================================================

    /// <summary>
    /// Export user registry hive to file.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool CoreApi_ExportUserRegistry(
        [MarshalAs(UnmanagedType.LPWStr)] string userSid,
        [MarshalAs(UnmanagedType.LPWStr)] string outputPath);

    /// <summary>
    /// Import user registry hive from file.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool CoreApi_ImportUserRegistry(
        [MarshalAs(UnmanagedType.LPWStr)] string inputPath,
        [MarshalAs(UnmanagedType.LPWStr)] string targetSid);

    /// <summary>
    /// Get profile path from registry for a given SID.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool CoreApi_GetProfilePathFromRegistry(
        [MarshalAs(UnmanagedType.LPWStr)] string sid,
        [MarshalAs(UnmanagedType.LPWStr)] System.Text.StringBuilder pathBuffer,
        int bufferSize);

    /// <summary>
    /// Set profile path in registry for a given SID.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool CoreApi_SetProfilePathInRegistry(
        [MarshalAs(UnmanagedType.LPWStr)] string sid,
        [MarshalAs(UnmanagedType.LPWStr)] string path);

    /// <summary>
    /// Remove profile entry from registry.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool CoreApi_RemoveProfileFromRegistry(
        [MarshalAs(UnmanagedType.LPWStr)] string sid);

    /// <summary>
    /// Remap SID in registry tree (for profile migration).
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool CoreApi_RemapSidInRegistry(
        [MarshalAs(UnmanagedType.LPWStr)] string oldSid,
        [MarshalAs(UnmanagedType.LPWStr)] string newSid);

    /// <summary>
    /// Check if registry key exists.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool CoreApi_RegistryKeyExists(
        [MarshalAs(UnmanagedType.LPWStr)] string keyPath);

    /// <summary>
    /// Get last file system error message.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern void CoreApi_GetLastFileSystemError(
        [MarshalAs(UnmanagedType.LPWStr)] System.Text.StringBuilder buffer,
        int bufferSize);
}

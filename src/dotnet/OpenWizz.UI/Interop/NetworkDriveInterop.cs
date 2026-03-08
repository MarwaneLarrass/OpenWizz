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
/// Native network drive info - matches C++ ExportedNetworkDriveInfo.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
internal struct NativeNetworkDriveInfo
{
    public char DriveLetter;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 520)]
    public string RemotePath;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
    public string ProviderName;

    public int IsPersistent;
}

/// <summary>
/// Native export result for network drives.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
internal struct NativeNetworkDriveExportResult
{
    public int Success;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
    public string Message;

    public int DriveCount;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 520)]
    public string ExportFilePath;
}

/// <summary>
/// Native import result for network drives.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
internal struct NativeNetworkDriveImportResult
{
    public int Success;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
    public string Message;

    public int RestoredCount;
    public int FailedCount;
}

#endregion

#region Native Methods

/// <summary>
/// P/Invoke declarations for the network drive export/import native layer.
/// </summary>
internal static partial class NetworkDriveNativeMethods
{
    private const string DllName = "OpenWizz.dll";

    /// <summary>
    /// Enumerate mapped network drives for the current session.
    /// </summary>
    /// <param name="buffer">Output buffer for NativeNetworkDriveInfo structs.</param>
    /// <param name="bufferCount">Max items in buffer.</param>
    /// <returns>Number of drives found, or negative on error.</returns>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int NetworkDrive_EnumerateSession(
        [Out] NativeNetworkDriveInfo[] buffer,
        int bufferCount);

    /// <summary>
    /// Enumerate persistent network drives from a user's registry hive.
    /// </summary>
    /// <param name="userSid">User SID string, or null for current user.</param>
    /// <param name="buffer">Output buffer.</param>
    /// <param name="bufferCount">Max items in buffer.</param>
    /// <returns>Number of drives found, or negative on error.</returns>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int NetworkDrive_EnumeratePersistent(
        [MarshalAs(UnmanagedType.LPWStr)] string? userSid,
        [Out] NativeNetworkDriveInfo[] buffer,
        int bufferCount);

    /// <summary>
    /// Export network drives to a JSON file.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int NetworkDrive_Export(
        [MarshalAs(UnmanagedType.LPWStr)] string destinationFolder,
        [MarshalAs(UnmanagedType.LPWStr)] string? userSid,
        int dryRun,
        out NativeNetworkDriveExportResult result);

    /// <summary>
    /// Import network drives from a JSON file.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int NetworkDrive_Import(
        [MarshalAs(UnmanagedType.LPWStr)] string sourceFolder,
        int dryRun,
        int skipExisting,
        out NativeNetworkDriveImportResult result);
}

#endregion

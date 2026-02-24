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
/// Native P2P configuration - matches C++ P2PConfig.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
internal struct NativeP2PConfig
{
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)]
    public string BindIP;

    public ushort Port;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
    public string Password;

    public int UseTLS;
    public int BufferSize;
    public int ConnectionTimeout;
}

/// <summary>
/// Native P2P progress - matches C++ P2PProgress.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
internal struct NativeP2PProgress
{
    public ulong BytesSent;
    public ulong BytesReceived;
    public ulong BytesTotal;
    public int FilesTransferred;
    public int FilesTotal;
    public double SpeedMBps;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 520)]
    public string CurrentFile;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
    public string Status;

    public int PercentComplete;
    public int IsRunning;
}

/// <summary>
/// Native P2P result - matches C++ P2PResult.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
internal struct NativeP2PResult
{
    public int Success;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
    public string Message;

    public ulong BytesTransferred;
    public int FilesTransferred;
    public double ElapsedSeconds;
    public double AverageSpeedMBps;
}

/// <summary>
/// Native P2P session info.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
internal struct NativeP2PSessionInfo
{
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)]
    public string ServerIP;

    public ushort Port;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
    public string ConnectionString;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)]
    public string Password;
}

#endregion

#region Callback Delegates

/// <summary>
/// Progress callback for P2P transfer - called from native worker thread.
/// </summary>
[UnmanagedFunctionPointer(CallingConvention.StdCall)]
internal delegate void P2PProgressCallback(ref NativeP2PProgress progress);

#endregion

#region Native Methods

/// <summary>
/// P/Invoke declarations for the P2P transfer native layer.
/// </summary>
internal static partial class P2PTransferNativeMethods
{
    private const string DllName = "OpenWizz.dll";

    /// <summary>
    /// Create a P2P server instance.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern IntPtr P2PServer_Create();

    /// <summary>
    /// Destroy a P2P server instance.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern void P2PServer_Destroy(IntPtr server);

    /// <summary>
    /// Start the P2P server.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int P2PServer_Start(
        IntPtr server,
        ref NativeP2PConfig config,
        out NativeP2PSessionInfo sessionInfo);

    /// <summary>
    /// Stop the P2P server.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern void P2PServer_Stop(IntPtr server);

    /// <summary>
    /// Check if server is running.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int P2PServer_IsRunning(IntPtr server);

    /// <summary>
    /// Send a profile from the server to the connected client.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int P2PServer_SendProfile(
        IntPtr server,
        [MarshalAs(UnmanagedType.LPWStr)] string username,
        [MarshalAs(UnmanagedType.LPWStr)] string profilePath,
        P2PProgressCallback? progressCallback,
        out NativeP2PResult result);

    /// <summary>
    /// Create a P2P client instance.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern IntPtr P2PClient_Create();

    /// <summary>
    /// Destroy a P2P client instance.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern void P2PClient_Destroy(IntPtr client);

    /// <summary>
    /// Connect to a remote P2P server.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int P2PClient_Connect(
        IntPtr client,
        [MarshalAs(UnmanagedType.LPWStr)] string serverIP,
        ushort port,
        [MarshalAs(UnmanagedType.LPWStr)] string password);

    /// <summary>
    /// Disconnect from the remote server.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern void P2PClient_Disconnect(IntPtr client);

    /// <summary>
    /// Check if client is connected.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int P2PClient_IsConnected(IntPtr client);

    /// <summary>
    /// Receive a profile from the connected server.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int P2PClient_ReceiveProfile(
        IntPtr client,
        [MarshalAs(UnmanagedType.LPWStr)] string targetPath,
        P2PProgressCallback? progressCallback,
        out NativeP2PResult result);

    /// <summary>
    /// Generate a random password.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int P2P_GeneratePassword(
        [MarshalAs(UnmanagedType.LPWStr)] System.Text.StringBuilder buffer,
        int bufferSize,
        int length);

    /// <summary>
    /// Get local IP address for display.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int P2P_GetLocalIP(
        [MarshalAs(UnmanagedType.LPWStr)] System.Text.StringBuilder buffer,
        int bufferSize);
}

#endregion

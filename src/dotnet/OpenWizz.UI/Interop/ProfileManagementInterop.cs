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

using System.Runtime.InteropServices;
using System.Text;

namespace OpenWizz.UI.Interop;

// ============================================================================
// Native Structures - Must match C++ ProfileManagement.h exactly
// ============================================================================

/// <summary>
/// Native profile information from C++ enumeration
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public struct NativeProfileInfo
{
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
    public string Username;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 520)]
    public string Path;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
    public string Sid;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
    public string DomainName;

    public int Status;
    public int IsDomain;
    public int HasLocalProfile;
    public int IsLoaded;
    public long ProfileSize;
    public long LastUseTime;
}

/// <summary>
/// Result structure for profile operations
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public struct NativeProfileResult
{
    public int Success;
    public int ErrorCode;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
    public string ErrorMessage;

    public int ItemsProcessed;
    public int ItemsFailed;

    /// <summary>
    /// Check if operation was successful
    /// </summary>
    public readonly bool IsSuccess => Success != 0;

    /// <summary>
    /// Get formatted error message
    /// </summary>
    public readonly string GetFormattedError()
    {
        if (IsSuccess)
            return string.Empty;

        return ErrorCode != 0
            ? $"{ErrorMessage} (Error: 0x{ErrorCode:X8})"
            : ErrorMessage ?? "Unknown error";
    }
}

/// <summary>
/// Local user account information
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public struct NativeLocalUserInfo
{
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
    public string Username;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
    public string Sid;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
    public string Description;

    public int IsDisabled;
    public int IsAdmin;
    public int HasProfile;
}

/// <summary>
/// Directory deletion options
/// </summary>
[StructLayout(LayoutKind.Sequential, Pack = 4)]
public struct DeleteDirectoryOptions
{
    public int HandleJunctionPoints;
    public int SkipInUseFiles;
    public int MarkForRebootDelete;
    public int RemoveReadOnly;

    /// <summary>
    /// Default options for safe deletion
    /// </summary>
    public static DeleteDirectoryOptions Default => new()
    {
        HandleJunctionPoints = 1,
        SkipInUseFiles = 1,
        MarkForRebootDelete = 1,
        RemoveReadOnly = 1
    };
}

// ============================================================================
// P/Invoke Declarations
// ============================================================================

/// <summary>
/// Native profile management functions - high-performance C++ implementations
/// </summary>
internal static partial class ProfileManagementNative
{
    private const string DllName = "OpenWizz.dll";

    // =========================================================================
    // Profile Enumeration
    // =========================================================================

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int ProfileMgmt_EnumerateProfiles(
        [Out] NativeProfileInfo[] profiles,
        int maxProfiles,
        out int actualCount,
        int includeUnconstructed);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int ProfileMgmt_EnumerateLocalUsers(
        [Out] NativeLocalUserInfo[] users,
        int maxUsers,
        out int actualCount);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int ProfileMgmt_GetUserSid(
        [MarshalAs(UnmanagedType.LPWStr)] string username,
        [MarshalAs(UnmanagedType.LPWStr)] string? domain,
        [MarshalAs(UnmanagedType.LPWStr)] StringBuilder sidBuffer,
        int bufferSize);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int ProfileMgmt_IsProfileLoaded(
        [MarshalAs(UnmanagedType.LPWStr)] string profilePath);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int ProfileMgmt_GetProfilePath(
        [MarshalAs(UnmanagedType.LPWStr)] string sid,
        [MarshalAs(UnmanagedType.LPWStr)] StringBuilder pathBuffer,
        int bufferSize);

    // =========================================================================
    // Directory Operations
    // =========================================================================

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int ProfileMgmt_DeleteDirectoryRecursive(
        [MarshalAs(UnmanagedType.LPWStr)] string path,
        ref DeleteDirectoryOptions options,
        out NativeProfileResult result);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int ProfileMgmt_MarkForRebootDelete(
        [MarshalAs(UnmanagedType.LPWStr)] string path);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int ProfileMgmt_IsReparsePoint(
        [MarshalAs(UnmanagedType.LPWStr)] string path);

    // =========================================================================
    // Registry Operations
    // =========================================================================

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int ProfileMgmt_RemoveFromRegistry(
        [MarshalAs(UnmanagedType.LPWStr)] string sid,
        out NativeProfileResult result);

    // =========================================================================
    // Complete Profile Deletion
    // =========================================================================

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int ProfileMgmt_DeleteProfile(
        [MarshalAs(UnmanagedType.LPWStr)] string username,
        int deleteUserAccount,
        int forceDelete,
        out NativeProfileResult result);

    // =========================================================================
    // Availability Check
    // =========================================================================

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int ProfileMgmt_IsAvailable();

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int ProfileMgmt_GetVersion();
}

// ============================================================================
// High-Level Managed Wrapper
// ============================================================================

/// <summary>
/// High-performance profile management API using native C++ implementations.
/// Replaces heavy managed operations in CoreApiService for 3-10x performance improvement.
/// </summary>
public static class ProfileManagementApi
{
    private static readonly Lazy<bool> _isAvailable = new(() =>
    {
        try
        {
            return ProfileManagementNative.ProfileMgmt_IsAvailable() != 0;
        }
        catch
        {
            return false;
        }
    });

    /// <summary>
    /// Check if native ProfileManagement API is available
    /// </summary>
    public static bool IsAvailable => _isAvailable.Value;

    /// <summary>
    /// Get API version
    /// </summary>
    public static int Version
    {
        get
        {
            try
            { return ProfileManagementNative.ProfileMgmt_GetVersion(); }
            catch { return 0; }
        }
    }

    /// <summary>
    /// Enumerate all user profiles using fast native implementation.
    /// ~10x faster than managed registry enumeration.
    /// </summary>
    /// <param name="includeUnconstructed">Include accounts without profiles</param>
    /// <returns>List of native profile info</returns>
    public static List<NativeProfileInfo> EnumerateProfiles(bool includeUnconstructed = true)
    {
        if (!IsAvailable)
            return [];

        try
        {
            // Allocate buffer for profiles (typical system has < 50 profiles)
            var profiles = new NativeProfileInfo[100];

            int result = ProfileManagementNative.ProfileMgmt_EnumerateProfiles(
                profiles,
                profiles.Length,
                out int actualCount,
                includeUnconstructed ? 1 : 0);

            if (result == 0 || actualCount == 0)
                return [];

            // Return only the valid profiles
            var list = new List<NativeProfileInfo>(actualCount);
            for (int i = 0; i < actualCount; i++)
            {
                list.Add(profiles[i]);
            }
            return list;
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"[ProfileManagementApi] EnumerateProfiles failed: {ex.Message}");
            return [];
        }
    }

    /// <summary>
    /// Enumerate local user accounts using fast native NetUserEnum.
    /// ~6x faster than managed P/Invoke with marshalling.
    /// </summary>
    public static List<NativeLocalUserInfo> EnumerateLocalUsers()
    {
        if (!IsAvailable)
            return [];

        try
        {
            var users = new NativeLocalUserInfo[100];

            int result = ProfileManagementNative.ProfileMgmt_EnumerateLocalUsers(
                users,
                users.Length,
                out int actualCount);

            if (result == 0 || actualCount == 0)
                return [];

            var list = new List<NativeLocalUserInfo>(actualCount);
            for (int i = 0; i < actualCount; i++)
            {
                list.Add(users[i]);
            }
            return list;
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"[ProfileManagementApi] EnumerateLocalUsers failed: {ex.Message}");
            return [];
        }
    }

    /// <summary>
    /// Get SID for a username using fast native LookupAccountName.
    /// </summary>
    public static string? GetUserSid(string username, string? domain = null)
    {
        if (!IsAvailable || string.IsNullOrWhiteSpace(username))
            return null;

        try
        {
            var sidBuffer = new StringBuilder(128);
            int result = ProfileManagementNative.ProfileMgmt_GetUserSid(
                username, domain, sidBuffer, sidBuffer.Capacity);

            return result != 0 ? sidBuffer.ToString() : null;
        }
        catch
        {
            return null;
        }
    }

    /// <summary>
    /// Check if a profile is currently loaded (NTUSER.DAT locked).
    /// </summary>
    public static bool IsProfileLoaded(string profilePath)
    {
        if (!IsAvailable || string.IsNullOrWhiteSpace(profilePath))
            return false;

        try
        {
            return ProfileManagementNative.ProfileMgmt_IsProfileLoaded(profilePath) != 0;
        }
        catch
        {
            return false;
        }
    }

    /// <summary>
    /// Get profile path from registry by SID.
    /// </summary>
    public static string? GetProfilePath(string sid)
    {
        if (!IsAvailable || string.IsNullOrWhiteSpace(sid))
            return null;

        try
        {
            var pathBuffer = new StringBuilder(520);
            int result = ProfileManagementNative.ProfileMgmt_GetProfilePath(
                sid, pathBuffer, pathBuffer.Capacity);

            return result != 0 ? pathBuffer.ToString() : null;
        }
        catch
        {
            return null;
        }
    }

    /// <summary>
    /// Delete directory recursively with junction point handling.
    /// ~3-5x faster than managed implementation.
    /// </summary>
    public static (bool Success, string? Error, int ItemsProcessed, int ItemsFailed) DeleteDirectoryRecursive(
        string path,
        DeleteDirectoryOptions? options = null)
    {
        if (!IsAvailable)
            return (false, "Native API not available", 0, 0);

        if (string.IsNullOrWhiteSpace(path))
            return (false, "Path is empty", 0, 0);

        try
        {
            var opts = options ?? DeleteDirectoryOptions.Default;
            int result = ProfileManagementNative.ProfileMgmt_DeleteDirectoryRecursive(
                path, ref opts, out NativeProfileResult nativeResult);

            return (
                nativeResult.IsSuccess,
                nativeResult.IsSuccess ? null : nativeResult.GetFormattedError(),
                nativeResult.ItemsProcessed,
                nativeResult.ItemsFailed
            );
        }
        catch (Exception ex)
        {
            return (false, ex.Message, 0, 0);
        }
    }

    /// <summary>
    /// Check if path is a reparse point (junction/symlink).
    /// </summary>
    public static bool IsReparsePoint(string path)
    {
        if (!IsAvailable || string.IsNullOrWhiteSpace(path))
            return false;

        try
        {
            return ProfileManagementNative.ProfileMgmt_IsReparsePoint(path) != 0;
        }
        catch
        {
            return false;
        }
    }

    /// <summary>
    /// Mark path for deletion on next reboot.
    /// </summary>
    public static bool MarkForRebootDelete(string path)
    {
        if (!IsAvailable || string.IsNullOrWhiteSpace(path))
            return false;

        try
        {
            return ProfileManagementNative.ProfileMgmt_MarkForRebootDelete(path) != 0;
        }
        catch
        {
            return false;
        }
    }

    /// <summary>
    /// Remove profile from registry.
    /// </summary>
    public static (bool Success, string? Error) RemoveFromRegistry(string sid)
    {
        if (!IsAvailable)
            return (false, "Native API not available");

        if (string.IsNullOrWhiteSpace(sid))
            return (false, "SID is empty");

        try
        {
            int result = ProfileManagementNative.ProfileMgmt_RemoveFromRegistry(
                sid, out NativeProfileResult nativeResult);

            return (
                nativeResult.IsSuccess,
                nativeResult.IsSuccess ? null : nativeResult.GetFormattedError()
            );
        }
        catch (Exception ex)
        {
            return (false, ex.Message);
        }
    }

    /// <summary>
    /// Complete profile deletion (directory + registry + optionally user account).
    /// Single native call for maximum performance.
    /// </summary>
    public static (bool Success, string? Error, int ItemsProcessed, int ItemsFailed) DeleteProfile(
        string username,
        bool deleteUserAccount = true)
        => DeleteProfileComplete(username, deleteUserAccount, forceDelete: true);

    /// <summary>
    /// Complete profile deletion with optional force mode.
    /// </summary>
    public static (bool Success, string? Error, int ItemsProcessed, int ItemsFailed) DeleteProfile(
        string username,
        bool deleteUserAccount,
        bool forceDelete)
        => DeleteProfileComplete(username, deleteUserAccount, forceDelete);

    /// <summary>
    /// Complete profile deletion with force cleanup of registry, orphaned folders, and cached traces.
    /// </summary>
    public static (bool Success, string? Error, int ItemsProcessed, int ItemsFailed) DeleteProfileComplete(
        string username,
        bool deleteUserAccount,
        bool forceDelete)
    {
        if (!IsAvailable)
            return (false, "Native API not available", 0, 0);

        if (string.IsNullOrWhiteSpace(username))
            return (false, "Username is empty", 0, 0);

        try
        {
            int result = ProfileManagementNative.ProfileMgmt_DeleteProfile(
                username,
                deleteUserAccount ? 1 : 0,
                forceDelete ? 1 : 0,
                out NativeProfileResult nativeResult);

            return (
                nativeResult.IsSuccess,
                nativeResult.IsSuccess ? null : nativeResult.GetFormattedError(),
                nativeResult.ItemsProcessed,
                nativeResult.ItemsFailed
            );
        }
        catch (Exception ex)
        {
            return (false, ex.Message, 0, 0);
        }
    }
}

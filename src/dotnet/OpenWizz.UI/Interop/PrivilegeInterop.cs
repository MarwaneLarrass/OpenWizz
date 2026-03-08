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
using System.Text;

namespace OpenWizz.UI.Interop;

#region Privilege Structures

/// <summary>
/// State of a single privilege - MUST MATCH C++ ExportedPrivilegeState struct!
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public struct NativePrivilegeState
{
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)]
    public string Name;
    
    public int PresentInt;
    public int EnabledInt;
    
    /// <summary>
    /// Is the privilege present in the token?
    /// </summary>
    public readonly bool IsPresent => PresentInt != 0;
    
    /// <summary>
    /// Is the privilege enabled?
    /// </summary>
    public readonly bool IsEnabled => EnabledInt != 0;
    
    public override readonly string ToString()
    {
        if (!IsPresent) return $"{Name}: NOT PRESENT";
        return IsEnabled ? $"{Name}: ENABLED" : $"{Name}: DISABLED";
    }
}

/// <summary>
/// Result of privilege operations - MUST MATCH C++ ExportedPrivilegeResult struct!
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public struct NativePrivilegeResult
{
    public int SuccessInt;
    public int IsAdminInt;
    public int BackupPrivilegeEnabledInt;
    public int RestorePrivilegeEnabledInt;
    public int DebugPrivilegeEnabledInt;
    public int TakeOwnershipEnabledInt;
    
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
    public string ErrorMessage;
    
    public int LastWin32Error;
    
    // Helper properties
    public readonly bool Success => SuccessInt != 0;
    public readonly bool IsAdmin => IsAdminInt != 0;
    public readonly bool BackupPrivilegeEnabled => BackupPrivilegeEnabledInt != 0;
    public readonly bool RestorePrivilegeEnabled => RestorePrivilegeEnabledInt != 0;
    public readonly bool DebugPrivilegeEnabled => DebugPrivilegeEnabledInt != 0;
    public readonly bool TakeOwnershipEnabled => TakeOwnershipEnabledInt != 0;
    
    public readonly string GetFormattedError()
    {
        if (Success) return string.Empty;
        return LastWin32Error != 0
            ? $"{ErrorMessage} (Win32 Error: {LastWin32Error})"
            : ErrorMessage ?? "Unknown error";
    }
}

#endregion

#region Native API Declarations

/// <summary>
/// Low-level P/Invoke declarations for Privilege operations
/// </summary>
internal static partial class PrivilegeNative
{
    private const string DllName = "OpenWizz.dll";

    /// <summary>
    /// Check if the current process is running with administrator rights
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int Privilege_IsRunAsAdmin();

    /// <summary>
    /// Enable a specific Windows privilege by name
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int Privilege_EnableByName(
        [MarshalAs(UnmanagedType.LPWStr)] string privilegeName);

    /// <summary>
    /// Enable core migration privileges: SeBackupPrivilege and SeRestorePrivilege
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int Privilege_EnableCorePrivileges();

    /// <summary>
    /// Enable core privileges and return detailed result
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int Privilege_EnableCorePrivilegesEx(
        out NativePrivilegeResult result);

    /// <summary>
    /// Get the current state of all core privileges
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int Privilege_GetCorePrivilegesState(
        [Out] NativePrivilegeState[] states,
        int maxCount);

    /// <summary>
    /// Check if all required privileges for migration are available
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int Privilege_IsReadyForMigration();

    /// <summary>
    /// Get diagnostic information about the current privilege state
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int Privilege_GetDiagnostics(
        [MarshalAs(UnmanagedType.LPWStr)] StringBuilder diagnostics,
        int bufferSize);
}

#endregion

#region Managed Wrapper

/// <summary>
/// High-level managed wrapper for Windows privilege management
/// </summary>
/// <remarks>
/// CRITICAL: The application MUST run as Administrator to enable privileges!
/// 
/// Required privileges for profile migration:
/// - SeBackupPrivilege: Read files regardless of ACLs (NTUSER.DAT, locked files)
/// - SeRestorePrivilege: Write files with full access, registry operations
/// 
/// Optional privileges:
/// - SeDebugPrivilege: Access system processes
/// - SeTakeOwnershipPrivilege: Take ownership of files
/// </remarks>
public static class PrivilegeManager
{
    /// <summary>
    /// Well-known Windows privilege names
    /// </summary>
    public static class PrivilegeNames
    {
        public const string Backup = "SeBackupPrivilege";
        public const string Restore = "SeRestorePrivilege";
        public const string Debug = "SeDebugPrivilege";
        public const string TakeOwnership = "SeTakeOwnershipPrivilege";
        public const string Security = "SeSecurityPrivilege";
    }

    /// <summary>
    /// Check if the current process is running with administrator rights
    /// </summary>
    public static bool IsRunAsAdmin => PrivilegeNative.Privilege_IsRunAsAdmin() != 0;

    /// <summary>
    /// Check if the process is ready for migration (admin + required privileges enabled)
    /// </summary>
    public static bool IsReadyForMigration => PrivilegeNative.Privilege_IsReadyForMigration() != 0;

    /// <summary>
    /// Enable a specific Windows privilege by name
    /// </summary>
    /// <param name="privilegeName">Privilege name (e.g., "SeBackupPrivilege")</param>
    /// <returns>True if successful</returns>
    public static bool EnablePrivilege(string privilegeName)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(privilegeName);
        return PrivilegeNative.Privilege_EnableByName(privilegeName) != 0;
    }

    /// <summary>
    /// Enable core migration privileges: SeBackupPrivilege and SeRestorePrivilege
    /// </summary>
    /// <returns>True if all critical privileges were enabled</returns>
    public static bool EnableCorePrivileges()
    {
        return PrivilegeNative.Privilege_EnableCorePrivileges() != 0;
    }

    /// <summary>
    /// Enable core privileges with detailed result
    /// </summary>
    /// <returns>Detailed privilege result</returns>
    public static PrivilegeResult EnableCorePrivilegesEx()
    {
        PrivilegeNative.Privilege_EnableCorePrivilegesEx(out NativePrivilegeResult native);
        
        return new PrivilegeResult
        {
            Success = native.Success,
            IsAdmin = native.IsAdmin,
            BackupPrivilegeEnabled = native.BackupPrivilegeEnabled,
            RestorePrivilegeEnabled = native.RestorePrivilegeEnabled,
            DebugPrivilegeEnabled = native.DebugPrivilegeEnabled,
            TakeOwnershipEnabled = native.TakeOwnershipEnabled,
            ErrorMessage = native.ErrorMessage?.TrimEnd('\0'),
            Win32Error = native.LastWin32Error
        };
    }

    /// <summary>
    /// Get the current state of all core privileges
    /// </summary>
    /// <returns>Array of privilege states</returns>
    public static PrivilegeState[] GetCorePrivilegesState()
    {
        var states = new NativePrivilegeState[8]; // Max 8 privileges
        int count = PrivilegeNative.Privilege_GetCorePrivilegesState(states, states.Length);
        
        var result = new PrivilegeState[count];
        for (int i = 0; i < count; i++)
        {
            result[i] = new PrivilegeState
            {
                Name = states[i].Name?.TrimEnd('\0') ?? string.Empty,
                IsPresent = states[i].IsPresent,
                IsEnabled = states[i].IsEnabled
            };
        }
        return result;
    }

    /// <summary>
    /// Get diagnostic information about the current privilege state
    /// </summary>
    /// <returns>Diagnostic text</returns>
    public static string GetDiagnostics()
    {
        var buffer = new StringBuilder(2048);
        if (PrivilegeNative.Privilege_GetDiagnostics(buffer, buffer.Capacity) != 0)
        {
            return buffer.ToString();
        }
        return "Failed to get privilege diagnostics";
    }

    /// <summary>
    /// Ensure the application is running with all required privileges for migration
    /// </summary>
    /// <returns>Result indicating whether migration is possible</returns>
    /// <exception cref="InvalidOperationException">Thrown if not running as admin</exception>
    public static PrivilegeResult EnsureMigrationPrivileges()
    {
        if (!IsRunAsAdmin)
        {
            return new PrivilegeResult
            {
                Success = false,
                IsAdmin = false,
                ErrorMessage = "OpenWizz must run as Administrator to migrate profiles. " +
                              "Right-click the application and select 'Run as administrator'."
            };
        }

        return EnableCorePrivilegesEx();
    }
}

/// <summary>
/// High-level privilege result for managed code
/// </summary>
public sealed class PrivilegeResult
{
    public bool Success { get; init; }
    public bool IsAdmin { get; init; }
    public bool BackupPrivilegeEnabled { get; init; }
    public bool RestorePrivilegeEnabled { get; init; }
    public bool DebugPrivilegeEnabled { get; init; }
    public bool TakeOwnershipEnabled { get; init; }
    public string? ErrorMessage { get; init; }
    public int Win32Error { get; init; }

    /// <summary>
    /// Check if all critical privileges are enabled
    /// </summary>
    public bool HasCriticalPrivileges => BackupPrivilegeEnabled && RestorePrivilegeEnabled;

    public override string ToString()
    {
        if (Success)
        {
            return $"Privileges enabled: Backup={BackupPrivilegeEnabled}, Restore={RestorePrivilegeEnabled}, " +
                   $"Debug={DebugPrivilegeEnabled}, TakeOwnership={TakeOwnershipEnabled}";
        }
        return $"Failed to enable privileges: {ErrorMessage}";
    }
}

/// <summary>
/// High-level privilege state for managed code
/// </summary>
public sealed class PrivilegeState
{
    public required string Name { get; init; }
    public bool IsPresent { get; init; }
    public bool IsEnabled { get; init; }

    public override string ToString()
    {
        if (!IsPresent) return $"{Name}: NOT PRESENT";
        return IsEnabled ? $"{Name}: ENABLED" : $"{Name}: DISABLED";
    }
}

#endregion

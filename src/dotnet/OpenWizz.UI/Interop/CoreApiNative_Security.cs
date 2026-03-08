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
using System.Diagnostics.CodeAnalysis;
using System.Runtime.InteropServices;

namespace OpenWizz.UI.Interop;

/// <summary>
/// Result structure for security repair operations
/// MUST MATCH C++ ExportedSecurityResult struct!
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public struct NativeSecurityResult
{
    public int SuccessInt;
    public int ItemsProcessed;
    public int ErrorsEncountered;
    
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
    public string ErrorMessage;
    
    public int LastWin32Error;
    public int VerificationPassedInt;
    
    /// <summary>
    /// Helper property for cleaner access
    /// </summary>
    public readonly bool Success => SuccessInt != 0;
    
    /// <summary>
    /// Check if SYSTEM access was verified after repair
    /// </summary>
    public readonly bool VerificationPassed => VerificationPassedInt != 0;
    
    /// <summary>
    /// Get formatted error information
    /// </summary>
    public readonly string GetFormattedError()
    {
        if (Success)
        {
            return string.Empty;
        }
        
        return LastWin32Error != 0
            ? $"{ErrorMessage} (Win32 Error: {LastWin32Error})"
            : ErrorMessage ?? "Unknown error";
    }
}

/// <summary>
/// P/Invoke declarations for security operations
/// Using DllImport because LibraryImport doesn't support ByValTStr with out parameters
/// </summary>
[SuppressMessage("Interoperability", "SYSLIB1054:Use LibraryImportAttribute", 
    Justification = "LibraryImport doesn't support ByValTStr in out parameters")]
internal static class CoreApiNativeSecurity
{
    private const string DllName = "OpenWizz.dll";
    
    /// <summary>
    /// Repair NTFS security on a user profile folder
    /// Fixes GPSVC "Access Denied" errors after profile migration
    /// </summary>
    [DllImport(DllName, CharSet = CharSet.Unicode, CallingConvention = CallingConvention.StdCall)]
    public static extern int RepairProfileSecurity(
        string profilePath,
        string targetUsername,
        out NativeSecurityResult result);
    
    /// <summary>
    /// Repair security using SID string instead of username
    /// </summary>
    [DllImport(DllName, CharSet = CharSet.Unicode, CallingConvention = CallingConvention.StdCall)]
    public static extern int RepairProfileSecurityBySid(
        string profilePath,
        string targetSidString,
        out NativeSecurityResult result);
    
    /// <summary>
    /// Quick repair for NTUSER.DAT only (faster for common issues)
    /// </summary>
    [DllImport(DllName, CharSet = CharSet.Unicode, CallingConvention = CallingConvention.StdCall)]
    public static extern int RepairNtuserDatSecurity(
        string profilePath,
        string targetUsername);
    
    /// <summary>
    /// Take ownership of a file or folder
    /// </summary>
    [DllImport(DllName, CharSet = CharSet.Unicode, CallingConvention = CallingConvention.StdCall)]
    public static extern int TakeOwnership(
        string path,
        string newOwnerUsername);
    
    /// <summary>
    /// Grant SYSTEM full access to a path (quick fix for GPSVC issues)
    /// </summary>
    [DllImport(DllName, CharSet = CharSet.Unicode, CallingConvention = CallingConvention.StdCall)]
    public static extern int GrantSystemAccess(string path);
}
    
/// <summary>
/// High-level managed wrapper for security operations
/// </summary>
public static class ProfileSecurityManager
{
    /// <summary>
    /// Result of a security repair operation
    /// </summary>
    public sealed class SecurityRepairResult
    {
        public bool Success { get; init; }
        public int ItemsProcessed { get; init; }
        public int ErrorsEncountered { get; init; }
        public string? ErrorMessage { get; init; }
        public int Win32Error { get; init; }
        public bool VerificationPassed { get; init; }
        
        public override string ToString()
        {
            if (Success)
            {
                string verificationStatus = VerificationPassed 
                    ? " (SYSTEM access verified)" 
                    : " (WARNING: SYSTEM access NOT verified)";
                return $"Security repair successful: {ItemsProcessed} items processed{verificationStatus}";
            }
            
            return $"Security repair failed: {ErrorMessage} ({ErrorsEncountered} errors)";
        }
    }
    
    /// <summary>
    /// Repair all NTFS permissions on a user profile
    /// This fixes the GPSVC "Access Denied" error after profile migration
    /// </summary>
    /// <param name="profilePath">Full path to the user profile folder</param>
    /// <param name="username">Username to grant access to</param>
    /// <returns>Result of the operation</returns>
    public static SecurityRepairResult RepairProfilePermissions(
        string profilePath, 
        string username)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(profilePath);
        ArgumentException.ThrowIfNullOrWhiteSpace(username);
        
        int success = CoreApiNativeSecurity.RepairProfileSecurity(
            profilePath, 
            username, 
            out NativeSecurityResult nativeResult);
        
        return new SecurityRepairResult
        {
            Success = success != 0 || nativeResult.Success,
            ItemsProcessed = nativeResult.ItemsProcessed,
            ErrorsEncountered = nativeResult.ErrorsEncountered,
            ErrorMessage = nativeResult.ErrorMessage?.TrimEnd('\0'),
            Win32Error = nativeResult.LastWin32Error,
            VerificationPassed = nativeResult.VerificationPassed
        };
    }
    
    /// <summary>
    /// Repair permissions using a SID string
    /// </summary>
    public static SecurityRepairResult RepairProfilePermissionsBySid(
        string profilePath, 
        string sidString)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(profilePath);
        ArgumentException.ThrowIfNullOrWhiteSpace(sidString);
        
        int success = CoreApiNativeSecurity.RepairProfileSecurityBySid(
            profilePath, 
            sidString, 
            out NativeSecurityResult nativeResult);
        
        return new SecurityRepairResult
        {
            Success = success != 0 || nativeResult.Success,
            ItemsProcessed = nativeResult.ItemsProcessed,
            ErrorsEncountered = nativeResult.ErrorsEncountered,
            ErrorMessage = nativeResult.ErrorMessage?.TrimEnd('\0'),
            Win32Error = nativeResult.LastWin32Error,
            VerificationPassed = nativeResult.VerificationPassed
        };
    }
    
    /// <summary>
    /// Quick fix for NTUSER.DAT permissions only
    /// Use when the main profile folder has correct permissions but NTUSER.DAT doesn't
    /// </summary>
    public static bool RepairNtuserDatOnly(string profilePath, string username)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(profilePath);
        ArgumentException.ThrowIfNullOrWhiteSpace(username);
        
        return CoreApiNativeSecurity.RepairNtuserDatSecurity(profilePath, username) != 0;
    }
    
    /// <summary>
    /// Take ownership of a file or folder
    /// Requires administrative privileges
    /// </summary>
    public static bool TakeOwnership(string path, string newOwner)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(path);
        ArgumentException.ThrowIfNullOrWhiteSpace(newOwner);
        
        return CoreApiNativeSecurity.TakeOwnership(path, newOwner) != 0;
    }
    
    /// <summary>
    /// Quick fix: Grant SYSTEM account full access to a path
    /// This alone can fix many GPSVC issues
    /// </summary>
    public static bool GrantSystemAccess(string path)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(path);
        
        return CoreApiNativeSecurity.GrantSystemAccess(path) != 0;
    }
    
    /// <summary>
    /// Full repair sequence - tries multiple approaches
    /// </summary>
    public static SecurityRepairResult FullRepairSequence(
        string profilePath, 
        string username,
        string? userSid = null,
        IProgress<string>? progress = null)
    {
        progress?.Report($"Starting security repair for {username}...");
        
        // Step 1: Grant SYSTEM access first (quick fix attempt)
        progress?.Report("Granting SYSTEM access...");
        _ = GrantSystemAccess(profilePath);
        
        // Step 2: Try username-based repair
        progress?.Report("Repairing permissions by username...");
        var result = RepairProfilePermissions(profilePath, username);
        
        if (result.Success)
        {
            progress?.Report($"Success! {result.ItemsProcessed} items processed.");
            return result;
        }
        
        // Step 3: If username failed and we have SID, try SID-based repair
        if (!string.IsNullOrEmpty(userSid))
        {
            progress?.Report("Username repair had issues, trying SID-based repair...");
            result = RepairProfilePermissionsBySid(profilePath, userSid);
            
            if (result.Success)
            {
                progress?.Report($"SID-based repair succeeded! {result.ItemsProcessed} items processed.");
                return result;
            }
        }
        
        // Step 4: Last resort - repair NTUSER.DAT specifically
        progress?.Report("Attempting NTUSER.DAT specific repair...");
        bool ntuserFixed = RepairNtuserDatOnly(profilePath, username);
        
        if (ntuserFixed)
        {
            progress?.Report("NTUSER.DAT repair succeeded.");
            return new SecurityRepairResult
            {
                Success = true,
                ItemsProcessed = result.ItemsProcessed,
                ErrorsEncountered = result.ErrorsEncountered,
                ErrorMessage = "Partial repair - NTUSER.DAT fixed",
                Win32Error = 0
            };
        }
        
        progress?.Report($"Repair completed with {result.ErrorsEncountered} errors.");
        return result;
    }
}

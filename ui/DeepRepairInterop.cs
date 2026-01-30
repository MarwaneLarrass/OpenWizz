// ============================================================================
// DeepRepairInterop.cs - C# Interop for Deep Registry Repair
// OpenWizz Profile Migration Tool
//
// This file provides P/Invoke definitions for the new Deep Registry Repair
// functionality implemented in CoreApiExports_Security.cpp (v3.2)
//
// Usage:
//   using OpenWizz.DeepRepair;
//   
//   // Simple usage
//   int result = DeepRepairInterop.RepairUserProfile("MigratedUser");
//   
//   // Detailed diagnostics
//   var result = DeepRepairInterop.RepairUserProfileDetailed("MigratedUser");
//   Console.WriteLine($"Keys repaired: {result.KeysSucceeded}/{result.KeysProcessed}");
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

using System;
using System.Runtime.InteropServices;

namespace OpenWizz.DeepRepair
{
    /// <summary>
    /// Result structure for Deep Registry Repair operations.
    /// Must match the C++ structure exactly (size, alignment, field order).
    /// </summary>
    [StructLayout(LayoutKind.Sequential, Pack = 4, CharSet = CharSet.Unicode)]
    public struct DeepRepairResult
    {
        /// <summary>Overall success flag (1 = success, 0 = failure)</summary>
        public int Success;

        /// <summary>Profile path was successfully resolved from registry</summary>
        public int ProfilePathResolved;

        /// <summary>HIDDEN/SYSTEM attributes were cleared on NTUSER.DAT</summary>
        public int AttributesCleared;

        /// <summary>Registry hive was successfully loaded</summary>
        public int HiveLoaded;

        /// <summary>Total number of registry keys processed</summary>
        public int KeysProcessed;

        /// <summary>Number of keys with successfully repaired ACLs</summary>
        public int KeysSucceeded;

        /// <summary>Registry hive was successfully unloaded</summary>
        public int HiveUnloaded;

        /// <summary>Last Win32 error code (0 if no error)</summary>
        public uint LastWin32Error;

        /// <summary>Actual profile path from registry (may be .ATOMIQUE)</summary>
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string ActualProfilePath;

        /// <summary>Detailed error message or success details</summary>
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
        public string ErrorDetails;

        /// <summary>Get a human-readable summary of the operation</summary>
        public override string ToString()
        {
            if (Success == 1)
            {
                return $"✓ Success: Repaired {KeysSucceeded}/{KeysProcessed} keys in '{ActualProfilePath}'";
            }
            else
            {
                return $"✗ Failed: {ErrorDetails} (Win32 Error: {LastWin32Error})";
            }
        }

        /// <summary>Calculate success rate as percentage</summary>
        public double SuccessRate => KeysProcessed > 0 
            ? (double)KeysSucceeded / KeysProcessed * 100.0 
            : 0.0;
    }

    /// <summary>
    /// P/Invoke definitions for Deep Registry Repair functions.
    /// Requires: OpenWizz.Core.dll
    /// </summary>
    public static class DeepRepairInterop
    {
        private const string DllName = "OpenWizz.Core.dll";
        private const CallingConvention CallConv = CallingConvention.StdCall;

        /// <summary>
        /// Perform deep registry repair with detailed diagnostics.
        /// 
        /// This function:
        /// - Detects the REAL profile path from registry (handles .ATOMIQUE)
        /// - Clears HIDDEN/SYSTEM attributes on NTUSER.DAT
        /// - Loads the registry hive temporarily
        /// - Recursively repairs ALL internal registry key ACLs
        /// - Safely unloads the hive
        /// 
        /// REQUIREMENTS:
        /// - Must run as Administrator
        /// - Target user must be logged out (profile not loaded)
        /// - Process must have SeRestorePrivilege and SeBackupPrivilege
        /// </summary>
        /// <param name="targetUsername">Username or SID string (e.g., "JohnDoe" or "S-1-5-21-...")</param>
        /// <param name="result">Output structure with detailed results</param>
        /// <returns>1 on success, 0 on failure</returns>
        [DllImport(DllName, CallingConvention = CallConv, CharSet = CharSet.Unicode)]
        private static extern int DeepRepairUserProfile(
            [MarshalAs(UnmanagedType.LPWStr)] string targetUsername,
            ref DeepRepairResult result);

        /// <summary>
        /// Simplified deep repair (all-in-one solution).
        /// 
        /// This function combines:
        /// - Deep registry repair (internal ACLs)
        /// - File-level ACL repair (NTUSER.DAT, profile folder)
        /// - ProfileList registry verification
        /// 
        /// Use this for production code where you just need success/failure.
        /// </summary>
        /// <param name="targetUsername">Username or SID string</param>
        /// <returns>1 on success, 0 on failure</returns>
        [DllImport(DllName, CallingConvention = CallConv, CharSet = CharSet.Unicode)]
        private static extern int DeepRepairUserProfile_Simple(
            [MarshalAs(UnmanagedType.LPWStr)] string targetUsername);

        // ====================================================================
        // Public API (Wrapped for better C# experience)
        // ====================================================================

        /// <summary>
        /// Repair user profile with detailed diagnostics.
        /// </summary>
        /// <param name="username">Username or SID</param>
        /// <returns>Detailed result structure</returns>
        /// <exception cref="ArgumentNullException">If username is null or empty</exception>
        public static DeepRepairResult RepairUserProfileDetailed(string username)
        {
            if (string.IsNullOrWhiteSpace(username))
                throw new ArgumentNullException(nameof(username), "Username cannot be null or empty");

            var result = new DeepRepairResult();
            DeepRepairUserProfile(username, ref result);
            return result;
        }

        /// <summary>
        /// Repair user profile (simplified, returns only success/failure).
        /// </summary>
        /// <param name="username">Username or SID</param>
        /// <returns>True if successful, false otherwise</returns>
        /// <exception cref="ArgumentNullException">If username is null or empty</exception>
        public static bool RepairUserProfile(string username)
        {
            if (string.IsNullOrWhiteSpace(username))
                throw new ArgumentNullException(nameof(username), "Username cannot be null or empty");

            return DeepRepairUserProfile_Simple(username) == 1;
        }

        /// <summary>
        /// Repair user profile with exception on failure.
        /// </summary>
        /// <param name="username">Username or SID</param>
        /// <returns>Detailed result structure</returns>
        /// <exception cref="DeepRepairException">If repair fails</exception>
        public static DeepRepairResult RepairUserProfileOrThrow(string username)
        {
            var result = RepairUserProfileDetailed(username);
            if (result.Success == 0)
            {
                throw new DeepRepairException(
                    $"Failed to repair user profile '{username}': {result.ErrorDetails}",
                    result);
            }
            return result;
        }
    }

    /// <summary>
    /// Exception thrown when Deep Registry Repair fails.
    /// </summary>
    public class DeepRepairException : Exception
    {
        public DeepRepairResult Result { get; }

        public DeepRepairException(string message, DeepRepairResult result)
            : base(message)
        {
            Result = result;
        }
    }

    // ========================================================================
    // Extension Methods for Better Integration
    // ========================================================================

    public static class DeepRepairExtensions
    {
        /// <summary>
        /// Check if the repair was successful.
        /// </summary>
        public static bool IsSuccess(this DeepRepairResult result) => result.Success == 1;

        /// <summary>
        /// Check if the profile path was resolved.
        /// </summary>
        public static bool HasProfilePath(this DeepRepairResult result) 
            => result.ProfilePathResolved == 1 && !string.IsNullOrEmpty(result.ActualProfilePath);

        /// <summary>
        /// Check if this is an ATOMIQUE profile.
        /// </summary>
        public static bool IsAtomicProfile(this DeepRepairResult result)
        {
            if (!result.HasProfilePath())
                return false;

            var path = result.ActualProfilePath.ToUpperInvariant();
            return path.Contains(".ATOMIQUE") 
                || path.Contains(".MACHINE-") 
                || path.EndsWith(".000") 
                || path.EndsWith(".001")
                || path.EndsWith(".V2");
        }

        /// <summary>
        /// Get a detailed status report.
        /// </summary>
        public static string GetDetailedStatus(this DeepRepairResult result)
        {
            var sb = new System.Text.StringBuilder();
            sb.AppendLine("=== Deep Registry Repair Report ===");
            sb.AppendLine($"Overall Success: {(result.IsSuccess() ? "YES ✓" : "NO ✗")}");
            sb.AppendLine($"Profile Path Resolved: {(result.ProfilePathResolved == 1 ? "YES" : "NO")}");
            
            if (result.HasProfilePath())
            {
                sb.AppendLine($"Actual Profile Path: {result.ActualProfilePath}");
                if (result.IsAtomicProfile())
                    sb.AppendLine("  (ATOMIQUE profile detected)");
            }

            sb.AppendLine($"Attributes Cleared: {(result.AttributesCleared == 1 ? "YES" : "NO")}");
            sb.AppendLine($"Hive Loaded: {(result.HiveLoaded == 1 ? "YES" : "NO")}");
            sb.AppendLine($"Registry Keys Processed: {result.KeysProcessed}");
            sb.AppendLine($"Registry Keys Succeeded: {result.KeysSucceeded}");
            
            if (result.KeysProcessed > 0)
                sb.AppendLine($"Success Rate: {result.SuccessRate:F1}%");

            sb.AppendLine($"Hive Unloaded: {(result.HiveUnloaded == 1 ? "YES" : "NO")}");

            if (result.LastWin32Error != 0)
                sb.AppendLine($"Win32 Error Code: {result.LastWin32Error} (0x{result.LastWin32Error:X})");

            if (!string.IsNullOrEmpty(result.ErrorDetails))
                sb.AppendLine($"Details: {result.ErrorDetails}");

            return sb.ToString();
        }
    }

    // ========================================================================
    // Usage Examples (Documentation)
    // ========================================================================

    /*
    
    // EXAMPLE 1: Simple usage (recommended for most cases)
    try 
    {
        bool success = DeepRepairInterop.RepairUserProfile("MigratedUser");
        if (success) 
        {
            Console.WriteLine("✓ User profile repaired successfully!");
        } 
        else 
        {
            Console.WriteLine("✗ Failed to repair user profile");
        }
    }
    catch (ArgumentNullException ex)
    {
        Console.WriteLine($"Invalid username: {ex.Message}");
    }
    
    // EXAMPLE 2: Detailed diagnostics
    var result = DeepRepairInterop.RepairUserProfileDetailed("MigratedUser");
    Console.WriteLine(result.GetDetailedStatus());
    
    if (result.IsSuccess())
    {
        Console.WriteLine($"Repaired {result.KeysSucceeded} of {result.KeysProcessed} keys");
        Console.WriteLine($"Profile path: {result.ActualProfilePath}");
        
        if (result.IsAtomicProfile())
        {
            Console.WriteLine("Note: This is an ATOMIQUE profile");
        }
    }
    else
    {
        Console.WriteLine($"Error: {result.ErrorDetails}");
        Console.WriteLine($"Win32 Error: {result.LastWin32Error}");
    }
    
    // EXAMPLE 3: Exception-based error handling
    try
    {
        var result = DeepRepairInterop.RepairUserProfileOrThrow("MigratedUser");
        Console.WriteLine($"Success! {result.KeysSucceeded} keys repaired.");
    }
    catch (DeepRepairException ex)
    {
        Console.WriteLine($"Repair failed: {ex.Message}");
        Console.WriteLine($"Win32 Error: {ex.Result.LastWin32Error}");
    }
    
    // EXAMPLE 4: Integration in migration workflow
    public void MigrateUserProfile(string username, string archivePath)
    {
        // 1. Import profile files
        ImportProfileArchive(archivePath, username);
        
        // 2. Fix all permissions (ONE LINE!)
        if (!DeepRepairInterop.RepairUserProfile(username))
        {
            throw new Exception("Failed to repair profile permissions");
        }
        
        // 3. User can now login successfully!
        LogSuccess($"Profile migration complete for {username}");
    }
    
    */
}

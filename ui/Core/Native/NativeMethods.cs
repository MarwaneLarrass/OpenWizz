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

namespace OpenWizz.Core.Native;

#region Blittable Structures (Zero-Copy Marshaling)

/// <summary>
/// Native migration configuration - MUST be blittable (no managed references).
/// Passed to C++ to configure the entire operation.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public unsafe struct NativeMigrationConfig
{
    // === Source/Destination Paths (C++ handles all file operations) ===
    public fixed char SourcePath[520];          // Profile path or archive path
    public fixed char DestinationPath[520];     // Archive path or profile path
    public fixed char TempPath[520];            // Temp directory for staging
    public fixed char Password[256];            // Encryption password (empty = none)
    
    // === Operation Type ===
    public int OperationType;                   // 0 = Export, 1 = Import
    
    // === Export Options ===
    public int UseVssSnapshot;                  // 1 = Use VSS for locked files
    public int IncludeRegistry;                 // 1 = Include NTUSER.DAT
    public int CompressArchive;                 // 1 = Compress output
    public int CompressionLevel;                // 0-9
    public int VerifyAfterOperation;            // 1 = Verify integrity
    
    // === Import Options ===
    public int MergeWithExisting;               // 1 = Merge, 0 = Replace
    public int ApplyPermissions;                // 1 = Restore ACLs
    
    // === Thread Control ===
    public int ThreadCount;                     // 0 = Auto
    public int BufferSizeKb;                    // I/O buffer size (C++ internal)
    
    // === Exclusion Patterns (semicolon-separated, handled by C++) ===
    public fixed char ExcludePatterns[2048];    // e.g., "*.tmp;*.log;Temp\\"
}

/// <summary>
/// Native migration status - MUST be blittable for zero-cost progress updates.
/// C++ updates this struct; C# reads it without copying.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public unsafe struct NativeMigrationStatus
{
    // === Phase Information ===
    public int Phase;                           // MigrationPhase enum value
    public int PercentComplete;                 // 0-100
    
    // === Progress Counters ===
    public long BytesProcessed;
    public long TotalBytes;
    public int FilesProcessed;
    public int TotalFiles;
    
    // === Timing ===
    public long ElapsedMilliseconds;
    public long EstimatedRemainingMilliseconds; // -1 if unknown
    public double SpeedBytesPerSecond;
    
    // === Current Item (for UI display) ===
    public fixed char CurrentItem[520];         // Current file being processed
    
    // === Error State ===
    public int ErrorCode;                       // 0 = OK, else Win32 error
    public fixed char ErrorMessage[512];
    
    // === Flags ===
    public int IsCancelled;
    public int IsCompleted;
    public int HasWarnings;
}

/// <summary>
/// Native migration result - returned after operation completes.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public unsafe struct NativeMigrationResult
{
    public int Success;                         // 1 = success, 0 = failure
    public int FinalPhase;                      // MigrationPhase at completion
    
    public long BytesProcessed;
    public int FilesProcessed;
    public long DurationMilliseconds;
    
    public fixed char ArchivePath[520];         // Output archive path (export)
    public fixed char ErrorMessage[512];
    public int ErrorCode;
    
    public int WarningCount;
    public int FailedFileCount;
}

/// <summary>
/// Validation result from C++
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public unsafe struct NativeValidationResult
{
    public int IsValid;
    public fixed char ErrorMessage[512];
    public fixed char Warnings[2048];
}

#endregion

#region Callback Delegates

/// <summary>
/// Progress callback - called from C++ worker thread.
/// MUST be fast and non-blocking (just copy data, post to UI thread later).
/// </summary>
/// <param name="status">Pointer to status struct (valid only during call)</param>
/// <returns>0 to continue, non-zero to request cancellation</returns>
[UnmanagedFunctionPointer(CallingConvention.StdCall)]
public unsafe delegate int MigrationProgressCallback(NativeMigrationStatus* status);

/// <summary>
/// Warning callback - called when a non-fatal error occurs.
/// </summary>
/// <param name="filePath">File that caused the warning</param>
/// <param name="message">Warning message</param>
/// <param name="errorCode">Win32 error code</param>
[UnmanagedFunctionPointer(CallingConvention.StdCall, CharSet = CharSet.Unicode)]
public delegate void MigrationWarningCallback(
    [MarshalAs(UnmanagedType.LPWStr)] string filePath,
    [MarshalAs(UnmanagedType.LPWStr)] string message,
    int errorCode);

#endregion

#region Native Methods

/// <summary>
/// P/Invoke declarations for the migration DLL.
/// All file operations happen inside C++ - C# only passes configuration.
/// </summary>
internal static unsafe partial class NativeMethods
{
    private const string DllName = "OpenWizz.dll";

    #region Migration Operations

    /// <summary>
    /// Export a user profile to an archive.
    /// C++ handles: VSS snapshot, directory recursion, file copying, compression.
    /// C# provides: paths and configuration only.
    /// </summary>
    /// <param name="config">Migration configuration (paths and options)</param>
    /// <param name="progressCallback">Progress callback (called from worker thread)</param>
    /// <param name="warningCallback">Warning callback for non-fatal errors</param>
    /// <param name="result">Output result structure</param>
    /// <returns>Operation handle (for cancellation), or IntPtr.Zero on immediate failure</returns>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern IntPtr Migration_ExportProfile(
        ref NativeMigrationConfig config,
        MigrationProgressCallback? progressCallback,
        MigrationWarningCallback? warningCallback,
        out NativeMigrationResult result);

    /// <summary>
    /// Import a user profile from an archive.
    /// C++ handles: extraction, directory creation, file copying, ACL restoration.
    /// C# provides: paths and configuration only.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern IntPtr Migration_ImportProfile(
        ref NativeMigrationConfig config,
        MigrationProgressCallback? progressCallback,
        MigrationWarningCallback? warningCallback,
        out NativeMigrationResult result);

    /// <summary>
    /// Request cancellation of an ongoing migration operation.
    /// </summary>
    /// <param name="operationHandle">Handle returned by Export/Import</param>
    /// <returns>1 if cancellation was requested, 0 if handle invalid</returns>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int Migration_RequestCancel(IntPtr operationHandle);

    /// <summary>
    /// Wait for a migration operation to complete.
    /// </summary>
    /// <param name="operationHandle">Handle returned by Export/Import</param>
    /// <param name="timeoutMs">Timeout in milliseconds (-1 = infinite)</param>
    /// <returns>1 if completed, 0 if timeout or error</returns>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int Migration_WaitForCompletion(IntPtr operationHandle, int timeoutMs);

    /// <summary>
    /// Release resources associated with a migration operation.
    /// </summary>
    /// <param name="operationHandle">Handle to release</param>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern void Migration_ReleaseHandle(IntPtr operationHandle);

    #endregion

    #region Validation

    /// <summary>
    /// Validate export options before starting operation.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int Migration_ValidateExportConfig(
        ref NativeMigrationConfig config,
        out NativeValidationResult result);

    /// <summary>
    /// Validate import options before starting operation.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int Migration_ValidateImportConfig(
        ref NativeMigrationConfig config,
        out NativeValidationResult result);

    #endregion

    #region Archive Information (Read-Only, No File Content)

    /// <summary>
    /// Get archive metadata without extracting.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int Migration_GetArchiveInfo(
        [MarshalAs(UnmanagedType.LPWStr)] string archivePath,
        [MarshalAs(UnmanagedType.LPWStr)] string? password,
        out NativeArchiveInfo info);

    /// <summary>
    /// Verify archive integrity without extracting.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int Migration_VerifyArchive(
        [MarshalAs(UnmanagedType.LPWStr)] string archivePath,
        [MarshalAs(UnmanagedType.LPWStr)] string? password);

    #endregion

    #region Profile Operations (Path-Based Only)

    /// <summary>
    /// Calculate profile size. C++ handles directory recursion.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern long Migration_CalculateProfileSize(
        [MarshalAs(UnmanagedType.LPWStr)] string profilePath,
        [MarshalAs(UnmanagedType.LPWStr)] string? excludePatterns);

    /// <summary>
    /// Check if profile has locked files.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int Migration_HasLockedFiles(
        [MarshalAs(UnmanagedType.LPWStr)] string profilePath);

    #endregion

    #region Command Execution (Advanced Mode CLI)

    /// <summary>
    /// Execute a command and return the output.
    /// Used by Advanced Mode for interactive CLI functionality.
    /// </summary>
    /// <param name="command">Command string to execute (e.g., "list profiles")</param>
    /// <param name="outputBuffer">Buffer to receive command output</param>
    /// <param name="bufferSize">Size of the output buffer in characters</param>
    /// <returns>0 on success, error code on failure</returns>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int OW_ExecuteCommand(
        [MarshalAs(UnmanagedType.LPWStr)] string command,
        [MarshalAs(UnmanagedType.LPWStr)] System.Text.StringBuilder outputBuffer,
        int bufferSize);

    /// <summary>
    /// Get the list of available commands.
    /// </summary>
    /// <param name="outputBuffer">Buffer to receive command list</param>
    /// <param name="bufferSize">Size of the output buffer in characters</param>
    /// <returns>Number of commands available</returns>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int OW_GetAvailableCommands(
        [MarshalAs(UnmanagedType.LPWStr)] System.Text.StringBuilder outputBuffer,
        int bufferSize);

    /// <summary>
    /// Check if Zstd compression library is available.
    /// </summary>
    /// <returns>1 if available, 0 if not</returns>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int OW_IsZstdAvailable();

    /// <summary>
    /// Get the Zstd library version if available.
    /// </summary>
    /// <param name="versionBuffer">Buffer to receive version string</param>
    /// <param name="bufferSize">Size of the buffer</param>
    /// <returns>1 if version retrieved, 0 if Zstd not available</returns>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int OW_GetZstdVersion(
        [MarshalAs(UnmanagedType.LPWStr)] System.Text.StringBuilder versionBuffer,
        int bufferSize);

    #endregion
}

/// <summary>
/// Native archive info structure
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public unsafe struct NativeArchiveInfo
{
    public int IsValid;
    public int IsEncrypted;
    public int Format;                          // ArchiveFormat enum
    public long CompressedSize;
    public long UncompressedSize;
    public int FileCount;
    public long CreatedTimestamp;               // FileTime
    public fixed char OriginalUsername[256];
    public fixed char OriginalMachine[256];
}

#endregion

#region Helper Extensions

/// <summary>
/// Extension methods for working with native structures
/// </summary>
public static unsafe class NativeStructExtensions
{
    /// <summary>
    /// Copy a managed string to a fixed char buffer (safe, truncates if needed)
    /// </summary>
    public static void CopyTo(this string? source, char* dest, int destLength)
    {
        if (dest == null || destLength <= 0) return;
        
        if (string.IsNullOrEmpty(source))
        {
            dest[0] = '\0';
            return;
        }
        
        int copyLength = Math.Min(source.Length, destLength - 1);
        for (int i = 0; i < copyLength; i++)
        {
            dest[i] = source[i];
        }
        dest[copyLength] = '\0';
    }

    /// <summary>
    /// Read a null-terminated string from a fixed char buffer
    /// </summary>
    public static string ReadString(char* source, int maxLength)
    {
        if (source == null) return string.Empty;
        
        int length = 0;
        while (length < maxLength && source[length] != '\0')
        {
            length++;
        }
        
        return length > 0 ? new string(source, 0, length) : string.Empty;
    }
}

#endregion

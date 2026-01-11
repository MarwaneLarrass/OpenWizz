// ============================================================================
// CoreApiInterop.cs
// Optimized P/Invoke wrapper for CoreApi DLL - .NET 10 Enhanced
//
// Purpose:
// - Provide safe managed interface to native CoreApi
// - Handle marshaling efficiently
// - Manage native resources with IDisposable pattern
// - Support both x86 (32-bit) and x64 (64-bit) architectures
//
// CRITICAL: All structs MUST match C++ exactly!
// C# MarshalAs(UnmanagedType.Bool) = 4 bytes (BOOL/int32)
// C++ bool = 1 byte - Use int32_t in C++ instead!
//
// Copyright (c) 2025 - OpenWizz
// ============================================================================

using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;

namespace OpenWizz.UI
{
    /// <summary>
    /// Architecture information helper
    /// </summary>
    public static class ArchitectureInfo
    {
        /// <summary>
        /// True if running as 64-bit process
        /// </summary>
        public static bool Is64BitProcess => IntPtr.Size == 8;
        
        /// <summary>
        /// True if running as 32-bit process
        /// </summary>
        public static bool Is32BitProcess => IntPtr.Size == 4;
        
        /// <summary>
        /// Returns "x64" or "x86" based on current process architecture
        /// </summary>
        public static string ProcessArchitecture => Is64BitProcess ? "x64" : "x86";
        
        /// <summary>
        /// Check if running as WOW64 (32-bit app on 64-bit Windows)
        /// </summary>
        public static bool IsWow64Process
        {
            get
            {
                if (Is64BitProcess) return false;
                
                try
                {
                    return Environment.Is64BitOperatingSystem;
                }
                catch
                {
                    return false;
                }
            }
        }
    }

    /// <summary>
    /// Error result from native operations
    /// MUST MATCH C++ ExportedError struct!
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    public struct NativeError
    {
        public int Code;                // 4 bytes
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
        public string Message;          // 1024 bytes
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string Context;          // 256 bytes
    }

    /// <summary>
    /// Operation result from native functions
    /// MUST MATCH C++ ExportedResult struct!
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    public struct NativeResult
    {
        public int SuccessInt;          // 4 bytes (NOT bool - C++ uses int32_t)
        public NativeError Error;       // Nested struct
        
        // Helper property
        public bool Success => SuccessInt != 0;
    }

    public enum NativeProfileStatus
    {
        Active = 0,
        Inactive = 1,
        Domain = 2,
        DomainCached = 3,
        NeverOpened = 4,
        Orphaned = 5,
        Special = 6
    }

    /// <summary>
    /// User profile information
    /// MUST MATCH C++ ExportedProfile struct exactly!
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 8)]
    public struct NativeProfile
    {
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string Username;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string Path;

        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string Sid;

        public NativeProfileStatus Status;  // 4 bytes (enum)

        public int IsDomainInt;             // 4 bytes (bool as int)
        public int HasLocalProfileInt;      // 4 bytes
        public int IsLoadedInt;             // 4 bytes

        public long ProfileSize;            // 8 bytes

        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string DomainName;

        public long LastUseTime;            // 8 bytes
        
        // Helper properties for cleaner access
        public bool IsDomain => IsDomainInt != 0;
        public bool HasLocalProfile => HasLocalProfileInt != 0;
        public bool IsLoaded => IsLoadedInt != 0;
    }

    /// <summary>
    /// Profile conflict information for merge detection
    /// MUST MATCH C++ ExportedProfileConflictInfo struct!
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    public struct NativeProfileConflictInfo
    {
        public int ProfileExistsInt;        // Target profile already exists
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string ExistingProfilePath;  // Path to existing profile
        
        public ulong ExistingProfileSize;   // Size of existing profile
        public long ExistingProfileLastModified; // Last modified time
        public int IsProfileLoadedInt;      // Is profile currently in use
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string Username;             // Username of existing profile
        
        // Helper properties
        public bool ProfileExists => ProfileExistsInt != 0;
        public bool IsProfileLoaded => IsProfileLoadedInt != 0;
        
        /// <summary>
        /// Get formatted profile size
        /// </summary>
        public string FormattedSize
        {
            get
            {
                if (ExistingProfileSize == 0) return "Unknown";
                
                double sizeMB = ExistingProfileSize / (1024.0 * 1024.0);
                return sizeMB < 1024 
                    ? $"{sizeMB:F1} MB" 
                    : $"{sizeMB / 1024:F1} GB";
            }
        }
        
        /// <summary>
        /// Get last modified as DateTime
        /// </summary>
        public DateTime? LastModifiedDate
        {
            get
            {
                if (ExistingProfileLastModified <= 0) return null;
                try
                {
                    return DateTime.FromFileTime(ExistingProfileLastModified);
                }
                catch
                {
                    return null;
                }
            }
        }
    }

    /// <summary>
    /// User account information - MUST MATCH C++ ExportedUserInfo struct!
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    public struct NativeUserInfo
    {
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string Username;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string FullName;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
        public string Description;
        
        public int IsAdminInt;
        public int IsDisabledInt;
        
        public bool IsAdmin => IsAdminInt != 0;
        public bool IsDisabled => IsDisabledInt != 0;
    }

    /// <summary>
    /// Options for creating a user account - MUST MATCH C++ ExportedCreateUserOptions struct!
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    public struct NativeCreateUserOptions
    {
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string Username;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string Password;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string FullName;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
        public string Description;
        
        public int MakeAdministrator;
    }

    /// <summary>
    /// Low-level P/Invoke declarations for CoreApi DLL
    /// Handles are IntPtr for 32/64-bit compatibility
    /// All bool returns changed to int to match C++ int32_t
    /// </summary>
    internal static class CoreApiNative
    {
        private const string DllName = "OpenWizz.dll";
        
        private static bool _dllLoaded = false;
        private static readonly object _loadLock = new();

        static CoreApiNative()
        {
            EnsureDllLoaded();
        }
        
        /// <summary>
        /// Ensures the native DLL is loaded from the correct location
        /// Handles architecture-specific loading (x86 vs x64)
        /// </summary>
        private static void EnsureDllLoaded()
        {
            if (_dllLoaded) return;
            
            lock (_loadLock)
            {
                if (_dllLoaded) return;
                
                string? assemblyDir = System.IO.Path.GetDirectoryName(
                    System.Reflection.Assembly.GetExecutingAssembly().Location);
                string dllPath = System.IO.Path.Combine(assemblyDir ?? string.Empty, DllName);
                
                if (!System.IO.File.Exists(dllPath))
                {
                    // Try architecture-specific subdirectory
                    string archDir = ArchitectureInfo.ProcessArchitecture;
                    string archDllPath = System.IO.Path.Combine(
                        assemblyDir ?? string.Empty, archDir, DllName);
                    
                    if (System.IO.File.Exists(archDllPath))
                    {
                        // Copy to main directory or adjust PATH
                        try
                        {
                            System.IO.File.Copy(archDllPath, dllPath, overwrite: false);
                        }
                        catch (System.IO.IOException)
                        {
                            // File might already exist or be in use - that's OK
                        }
                    }
                    else
                    {
                        throw new System.IO.FileNotFoundException(
                            $"Native library not found: {dllPath}\n\n" +
                            $"Current process architecture: {ArchitectureInfo.ProcessArchitecture}\n" +
                            $"IntPtr.Size: {IntPtr.Size} bytes\n\n" +
                            $"Please ensure OpenWizz.dll ({ArchitectureInfo.ProcessArchitecture}) is in the application directory.\n" +
                            $"Build the native DLL project for {ArchitectureInfo.ProcessArchitecture} Release before running the UI.",
                            DllName);
                    }
                }
                
                _dllLoaded = true;
            }
        }

        // Progress callback delegate - matches C++ signature
        // CallingConvention.StdCall is consistent across x86/x64 for Windows API
        [UnmanagedFunctionPointer(CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public delegate void ProgressCallback(
            [MarshalAs(UnmanagedType.LPWStr)] string status, 
            int percent);

        // =========================================================================
        // Core API Lifecycle - IntPtr handles work on both 32 and 64-bit
        // =========================================================================
        
        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern IntPtr CoreApi_Create();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int CoreApi_Initialize(IntPtr handle);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void CoreApi_Destroy(IntPtr handle);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int CoreApi_GetProfileCount(IntPtr handle);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int CoreApi_GetProfile(
            IntPtr handle, 
            int index, 
            out NativeProfile profile);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int CoreApi_GetProfiles(
            IntPtr handle,
            [Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 2)] NativeProfile[] profiles,
            int maxCount,
            out int actualCount);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int CoreApi_CheckProfileExists(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string username,
            out NativeProfileConflictInfo conflictInfo);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int CoreApi_ExportProfile(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string username,
            [MarshalAs(UnmanagedType.LPWStr)] string destinationPath,
            out NativeResult result);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int CoreApi_ExportProfileWithProgress(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string username,
            [MarshalAs(UnmanagedType.LPWStr)] string destinationPath,
            ProgressCallback progressCallback,
            out NativeResult result);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int CoreApi_ImportProfile(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string archivePath,
            [MarshalAs(UnmanagedType.LPWStr)] string destinationUser,
            out NativeResult result);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int CoreApi_ImportProfileWithProgress(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string archivePath,
            [MarshalAs(UnmanagedType.LPWStr)] string destinationUser,
            ProgressCallback progressCallback,
            out NativeResult result);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int CoreApi_GetVersion(
            [MarshalAs(UnmanagedType.LPWStr)] StringBuilder buffer,
            int bufferSize);
        
        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void CoreApi_RefreshProfiles(IntPtr handle);

        // =========================================================================
        // User Account Management
        // =========================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int UserAccount_Exists(
            [MarshalAs(UnmanagedType.LPWStr)] string username);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int UserAccount_Create(
            ref NativeCreateUserOptions options,
            out NativeResult result);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int UserAccount_GetCount();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int UserAccount_GetList(
            [Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 1)] NativeUserInfo[] users,
            int maxCount,
            out int actualCount);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int UserAccount_AddToAdministrators(
            [MarshalAs(UnmanagedType.LPWStr)] string username,
            out NativeResult result);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int UserAccount_InitializeProfile(
            [MarshalAs(UnmanagedType.LPWStr)] string username,
            out NativeResult result);
    }

    /// <summary>
    /// High-level managed wrapper for CoreApi with proper resource management
    /// Works on both 32-bit and 64-bit systems
    /// </summary>
    public sealed class ManagedCoreApi : IDisposable
    {
        private IntPtr _handle = IntPtr.Zero;
        private bool _disposed = false;

        public ManagedCoreApi()
        {
            try
            {
                _handle = CoreApiNative.CoreApi_Create();
                if (_handle == IntPtr.Zero)
                {
                    throw new InvalidOperationException(
                        $"Failed to create CoreApi instance - native function returned null handle\n" +
                        $"Architecture: {ArchitectureInfo.ProcessArchitecture}");
                }
            }
            catch (DllNotFoundException ex)
            {
                throw new FileNotFoundException(
                    $"OpenWizz.dll not found.\n\n" +
                    $"Current architecture: {ArchitectureInfo.ProcessArchitecture}\n" +
                    $"Running as WOW64: {ArchitectureInfo.IsWow64Process}\n\n" +
                    $"Please ensure the {ArchitectureInfo.ProcessArchitecture} version of OpenWizz.dll " +
                    $"is in the application directory.\n\n" +
                    $"Original error: {ex.Message}",
                    "OpenWizz.dll");
            }
            catch (BadImageFormatException ex)
            {
                string expected = ArchitectureInfo.ProcessArchitecture;
                string actual = expected == "x64" ? "x86" : "x64";
                
                throw new BadImageFormatException(
                    $"OpenWizz.dll architecture mismatch!\n\n" +
                    $"This application is running as: {expected}\n" +
                    $"The DLL appears to be: {actual}\n\n" +
                    $"Please rebuild the native DLL project for {expected} Release.\n\n" +
                    $"Original error: {ex.Message}",
                    "OpenWizz.dll",
                    ex);
            }
        }

        public bool Initialize()
        {
            ThrowIfDisposed();
            return CoreApiNative.CoreApi_Initialize(_handle) != 0;
        }

        /// <summary>
        /// Get profiles using optimized bulk fetch if available, fallback to one-by-one
        /// </summary>
        public NativeProfile[] GetProfiles()
        {
            ThrowIfDisposed();
            try
            {
                int count = CoreApiNative.CoreApi_GetProfileCount(_handle);
                if (count <= 0) return Array.Empty<NativeProfile>();

                var profiles = new NativeProfile[count];
                
                // Try bulk fetch first (if C++ supports it)
                try
                {
                    int actualCount;
                    if (CoreApiNative.CoreApi_GetProfiles(_handle, profiles, count, out actualCount) != 0)
                    {
                        if (actualCount < count) Array.Resize(ref profiles, actualCount);
                        return profiles;
                    }
                }
                catch (EntryPointNotFoundException)
                {
                    // Bulk fetch not available in this DLL version, fallback to one-by-one
                    System.Diagnostics.Debug.WriteLine("Bulk profile fetch not available, using fallback");
                }

                // Fallback: one-by-one fetch
                int successfullyRead = 0;
                for (int i = 0; i < count; i++)
                {
                    if (CoreApiNative.CoreApi_GetProfile(_handle, i, out profiles[i]) != 0)
                        successfullyRead++;
                }

                if (successfullyRead < count) Array.Resize(ref profiles, successfullyRead);
                return profiles;
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Error in GetProfiles: {ex.Message}");
                return Array.Empty<NativeProfile>();
            }
        }

        /// <summary>
        /// Check if a profile exists for merge detection
        /// </summary>
        /// <param name="username">Username to check</param>
        /// <returns>Profile conflict info, or null if check failed</returns>
        public NativeProfileConflictInfo? CheckProfileExists(string username)
        {
            ThrowIfDisposed();
            if (string.IsNullOrWhiteSpace(username)) return null;

            try
            {
                NativeProfileConflictInfo conflictInfo;
                if (CoreApiNative.CoreApi_CheckProfileExists(_handle, username, out conflictInfo) != 0)
                    return conflictInfo;
                return null;
            }
            catch (EntryPointNotFoundException) { return null; }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Error checking profile existence: {ex.Message}");
                return null;
            }
        }

        public NativeResult ExportProfile(string username, string destinationPath)
        {
            ThrowIfDisposed();
            ArgumentException.ThrowIfNullOrWhiteSpace(username);
            ArgumentException.ThrowIfNullOrWhiteSpace(destinationPath);

            NativeResult result = default;
            CoreApiNative.CoreApi_ExportProfile(_handle, username, destinationPath, out result);
            return result;
        }

        /// <summary>
        /// Export profile with progress callback
        /// Note: We keep a strong reference to the callback delegate to prevent GC during native call
        /// </summary>
        public NativeResult ExportProfileWithProgress(string username, string destinationPath, Action<string, int>? progressCallback)
        {
            ThrowIfDisposed();
            ArgumentException.ThrowIfNullOrWhiteSpace(username);
            ArgumentException.ThrowIfNullOrWhiteSpace(destinationPath);

            NativeResult result = default;
            
            if (progressCallback != null)
            {
                try
                {
                    // IMPORTANT: Keep a strong reference to prevent GC during native call
                    CoreApiNative.ProgressCallback nativeCallback = (status, percent) => 
                    {
                        try
                        {
                            progressCallback(status ?? string.Empty, percent);
                        }
                        catch
                        {
                            // Swallow exceptions in callback to prevent native code issues
                        }
                    };
                    
                    // Pin the delegate to prevent GC
                    GCHandle handle = GCHandle.Alloc(nativeCallback);
                    try
                    {
                        CoreApiNative.CoreApi_ExportProfileWithProgress(_handle, username, destinationPath, nativeCallback, out result);
                    }
                    finally
                    {
                        handle.Free();
                    }
                    return result;
                }
                catch (EntryPointNotFoundException) 
                {
                    // Fall through to non-progress version
                }
            }
            
            CoreApiNative.CoreApi_ExportProfile(_handle, username, destinationPath, out result);
            return result;
        }

        public NativeResult ImportProfile(string archivePath, string destinationUser)
        {
            ThrowIfDisposed();
            ArgumentException.ThrowIfNullOrWhiteSpace(archivePath);
            ArgumentException.ThrowIfNullOrWhiteSpace(destinationUser);

            NativeResult result = default;
            CoreApiNative.CoreApi_ImportProfile(_handle, archivePath, destinationUser, out result);
            return result;
        }

        /// <summary>
        /// Import profile with progress callback
        /// Note: We keep a strong reference to the callback delegate to prevent GC during native call
        /// </summary>
        public NativeResult ImportProfileWithProgress(string archivePath, string destinationUser, Action<string, int>? progressCallback)
        {
            ThrowIfDisposed();
            ArgumentException.ThrowIfNullOrWhiteSpace(archivePath);
            ArgumentException.ThrowIfNullOrWhiteSpace(destinationUser);

            NativeResult result = default;
            
            if (progressCallback != null)
            {
                try
                {
                    // IMPORTANT: Keep a strong reference to prevent GC during native call
                    CoreApiNative.ProgressCallback nativeCallback = (status, percent) => 
                    {
                        try
                        {
                            progressCallback(status ?? string.Empty, percent);
                        }
                        catch
                        {
                            // Swallow exceptions in callback to prevent native code issues
                        }
                    };
                    
                    // Pin the delegate to prevent GC
                    GCHandle handle = GCHandle.Alloc(nativeCallback);
                    try
                    {
                        CoreApiNative.CoreApi_ImportProfileWithProgress(_handle, archivePath, destinationUser, nativeCallback, out result);
                    }
                    finally
                    {
                        handle.Free();
                    }
                    return result;
                }
                catch (EntryPointNotFoundException) 
                {
                    // Fall through to non-progress version
                }
            }
            
            CoreApiNative.CoreApi_ImportProfile(_handle, archivePath, destinationUser, out result);
            return result;
        }

        public static string GetVersion()
        {
            var buffer = new StringBuilder(64);
            if (CoreApiNative.CoreApi_GetVersion(buffer, buffer.Capacity) != 0)
                return buffer.ToString();
            return "Unknown";
        }
        
        public void RefreshProfiles()
        {
            ThrowIfDisposed();
            CoreApiNative.CoreApi_RefreshProfiles(_handle);
        }

        // Static user account methods
        public static bool UserAccountExists(string username)
        {
            if (string.IsNullOrWhiteSpace(username)) return false;
            try { return CoreApiNative.UserAccount_Exists(username) != 0; }
            catch { return false; }
        }

        public static bool CreateUserAccount(string username, string password, bool makeAdministrator, out string errorMessage)
        {
            errorMessage = string.Empty;
            if (string.IsNullOrWhiteSpace(username)) { errorMessage = "Username cannot be empty"; return false; }

            try
            {
                var options = new NativeCreateUserOptions
                {
                    Username = username,
                    Password = password ?? string.Empty,
                    FullName = username,
                    Description = $"Account created by OpenWizz on {DateTime.Now:yyyy-MM-dd HH:mm}",
                    MakeAdministrator = makeAdministrator ? 1 : 0
                };

                NativeResult result;
                int success = CoreApiNative.UserAccount_Create(ref options, out result);
                if (success != 0 && result.Success) return true;
                errorMessage = result.Error.Message ?? "Unknown error creating account";
                return false;
            }
            catch (Exception ex) { errorMessage = ex.Message; return false; }
        }

        public static List<string> GetLocalUserAccounts()
        {
            var users = new List<string>();
            try
            {
                int count = CoreApiNative.UserAccount_GetCount();
                if (count <= 0) return users;

                var userInfos = new NativeUserInfo[count];
                int actualCount;
                
                if (CoreApiNative.UserAccount_GetList(userInfos, count, out actualCount) != 0)
                {
                    for (int i = 0; i < actualCount; i++)
                        if (!string.IsNullOrEmpty(userInfos[i].Username) && !userInfos[i].IsDisabled)
                            users.Add(userInfos[i].Username);
                }
            }
            catch { }
            return users;
        }

        public static List<NativeUserInfo> GetLocalUserAccountsDetailed()
        {
            var users = new List<NativeUserInfo>();
            try
            {
                int count = CoreApiNative.UserAccount_GetCount();
                if (count <= 0) return users;

                var userInfos = new NativeUserInfo[count];
                int actualCount;
                
                if (CoreApiNative.UserAccount_GetList(userInfos, count, out actualCount) != 0)
                {
                    for (int i = 0; i < actualCount; i++)
                        if (!string.IsNullOrEmpty(userInfos[i].Username))
                            users.Add(userInfos[i]);
                }
            }
            catch { }
            return users;
        }

        public static bool AddUserToAdministrators(string username, out string errorMessage)
        {
            errorMessage = string.Empty;
            if (string.IsNullOrWhiteSpace(username)) { errorMessage = "Username cannot be empty"; return false; }

            try
            {
                NativeResult result;
                int success = CoreApiNative.UserAccount_AddToAdministrators(username, out result);
                if (success != 0 && result.Success) return true;
                errorMessage = result.Error.Message ?? "Unknown error adding to Administrators";
                return false;
            }
            catch (Exception ex) { errorMessage = ex.Message; return false; }
        }

        public static bool InitializeUserProfile(string username, out string errorMessage)
        {
            errorMessage = string.Empty;
            if (string.IsNullOrWhiteSpace(username)) { errorMessage = "Username cannot be empty"; return false; }

            try
            {
                NativeResult result;
                int success = CoreApiNative.UserAccount_InitializeProfile(username, out result);
                if (success != 0 && result.Success) return true;
                errorMessage = result.Error.Message ?? "Unknown error initializing profile";
                return false;
            }
            catch (Exception ex) { errorMessage = ex.Message; return false; }
        }

        private void ThrowIfDisposed() => ObjectDisposedException.ThrowIf(_disposed, this);

        public void Dispose()
        {
            Dispose(true);
            GC.SuppressFinalize(this);
        }

        private void Dispose(bool disposing)
        {
            if (!_disposed)
            {
                if (_handle != IntPtr.Zero)
                {
                    CoreApiNative.CoreApi_Destroy(_handle);
                    _handle = IntPtr.Zero;
                }
                _disposed = true;
            }
        }

        ~ManagedCoreApi() => Dispose(false);
    }

    /// <summary>
    /// Extension methods for easier result handling
    /// </summary>
    public static class NativeResultExtensions
    {
        public static string GetErrorMessage(this NativeResult result)
        {
            if (result.Success) return string.Empty;
            return $"[{result.Error.Context ?? "Unknown"}] {result.Error.Message ?? "Unknown error"} (Code: {result.Error.Code})";
        }
    }

    /// <summary>
    /// Detailed progress information from C++ async operations
    /// </summary>
    public class DetailedFileProgress
    {
        public string CurrentFile { get; set; } = string.Empty;
        public string CurrentStage { get; set; } = string.Empty;
        public int StageNumber { get; set; }
        public int TotalStages { get; set; }
        
        public long BytesProcessed { get; set; }
        public long TotalBytes { get; set; }
        public int FilesProcessed { get; set; }
        public int TotalFiles { get; set; }
        
        public double SpeedMBps { get; set; }
        public int EstimatedSecondsRemaining { get; set; } = -1;
        
        public int OverallPercent { get; set; }
        
        public bool IsPaused { get; set; }
        public bool IsCancelled { get; set; }
        public string StatusMessage { get; set; } = string.Empty;
        
        // Formatted helpers
        public string SpeedText => SpeedMBps > 0.1 ? $"{SpeedMBps:F1} MB/s" : "Calculating...";
        
        public string TimeRemainingText
        {
            get
            {
                if (EstimatedSecondsRemaining < 0) return "Calculating...";
                if (EstimatedSecondsRemaining < 60) return $"{EstimatedSecondsRemaining}s";
                if (EstimatedSecondsRemaining < 3600)
                {
                    int min = EstimatedSecondsRemaining / 60;
                    int sec = EstimatedSecondsRemaining % 60;
                    return $"{min}m {sec}s";
                }
                int hours = EstimatedSecondsRemaining / 3600;
                int mins = (EstimatedSecondsRemaining % 3600) / 60;
                return $"{hours}h {mins}m";
            }
        }
        
        public string BytesProgressText
        {
            get
            {
                static string Format(long bytes)
                {
                    if (bytes < 1024) return $"{bytes} B";
                    if (bytes < 1024 * 1024) return $"{bytes / 1024.0:F1} KB";
                    if (bytes < 1024 * 1024 * 1024) return $"{bytes / (1024.0 * 1024):F1} MB";
                    return $"{bytes / (1024.0 * 1024 * 1024):F2} GB";
                }
                return $"{Format(BytesProcessed)} / {Format(TotalBytes)}";
            }
        }
        
        public string FilesProgressText => $"{FilesProcessed} / {TotalFiles} files";
        public string StageText => TotalStages > 0 ? $"Stage {StageNumber}/{TotalStages}" : string.Empty;
    }

    /// <summary>
    /// Operation result with detailed statistics
    /// </summary>
    public class DetailedOperationResult
    {
        public bool Success { get; set; }
        public string ErrorMessage { get; set; } = string.Empty;
        
        public long BytesProcessed { get; set; }
        public int FilesProcessed { get; set; }
        public int FilesFailed { get; set; }
        public double TotalTimeSec { get; set; }
        public double AverageSpeedMBps { get; set; }
        
        public int ChecksumMismatches { get; set; }
        public Dictionary<string, string> Checksums { get; set; } = new();
        
        public string SummaryText
        {
            get
            {
                if (!Success)
                    return $"Failed: {ErrorMessage}";
                
                return $"Completed: {FilesProcessed} files ({BytesProcessed / 1024.0 / 1024.0:F1} MB) " +
                       $"in {TotalTimeSec:F1}s ({AverageSpeedMBps:F1} MB/s)";
            }
        }
    }

    /// <summary>
    /// Async copy options for C++ operations
    /// </summary>
    public class AsyncCopyConfiguration
    {
        public int ThreadCount { get; set; } = 0;  // 0 = auto
        public bool OverwriteExisting { get; set; } = true;
        public bool VerifyChecksums { get; set; } = true;
        public bool PreserveTimestamps { get; set; } = true;
        public int MaxRetries { get; set; } = 3;
        public int BufferSizeMB { get; set; } = 4;
        public List<string> ExcludePatterns { get; set; } = new();
        public List<string> ExcludeExtensions { get; set; } = new();
    }
}

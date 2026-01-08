// ============================================================================
// CoreApiInterop.cs
// Optimized P/Invoke wrapper for CoreApi DLL - .NET 10 Enhanced
//
// Purpose:
// - Provide safe managed interface to native CoreApi
// - Handle marshaling efficiently
// - Manage native resources with IDisposable pattern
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
    /// User account information
    /// MUST MATCH C++ ExportedUserInfo struct!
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
    /// Options for creating a user account
    /// MUST MATCH C++ ExportedCreateUserOptions struct!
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
    /// All bool returns changed to int to match C++ int32_t
    /// </summary>
    internal static class CoreApiNative
    {
        private const string DllName = "OpenWizz.dll";

        static CoreApiNative()
        {
            string? assemblyDir = System.IO.Path.GetDirectoryName(System.Reflection.Assembly.GetExecutingAssembly().Location);
            string dllPath = System.IO.Path.Combine(assemblyDir ?? string.Empty, DllName);
            
            if (!System.IO.File.Exists(dllPath))
            {
                throw new System.IO.FileNotFoundException(
                    $"Native library not found: {dllPath}\n\n" +
                    $"Please ensure OpenWizz.dll is in the application directory.\n" +
                    $"Build the native DLL project (x64 Release) before running the UI.",
                    DllName);
            }
        }

        // Progress callback delegate - matches C++ signature
        [UnmanagedFunctionPointer(CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public delegate void ProgressCallback(
            [MarshalAs(UnmanagedType.LPWStr)] string status, 
            int percent);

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

        // Bulk profile fetching - get all profiles in one call
        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int CoreApi_GetProfiles(
            IntPtr handle,
            [Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 2)] NativeProfile[] profiles,
            int maxCount,
            out int actualCount);

        // Profile existence check for merge detection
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

        // Export with progress callback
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

        // Import with progress callback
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
                    throw new InvalidOperationException("Failed to create CoreApi instance - native function returned null handle");
                }
            }
            catch (DllNotFoundException)
            {
                throw new FileNotFoundException(
                    "OpenWizz.dll not found. Please ensure the native library is in the application directory.\n\n" +
                    "Build instructions:\n" +
                    "1. Build the DLL project (x64 Release)\n" +
                    "2. The DLL should be automatically copied to the UI output directory\n" +
                    "3. If not, manually copy OpenWizz.dll to the same folder as OpenWizz.UI.exe",
                    "OpenWizz.dll");
            }
            catch (BadImageFormatException ex)
            {
                throw new BadImageFormatException(
                    "OpenWizz.dll architecture mismatch. This application requires x64 DLL.\n\n" +
                    $"Details: {ex.Message}",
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
                
                if (count <= 0)
                {
                    return Array.Empty<NativeProfile>();
                }

                var profiles = new NativeProfile[count];
                
                // Try bulk fetch first (if C++ supports it)
                try
                {
                    int actualCount;
                    if (CoreApiNative.CoreApi_GetProfiles(_handle, profiles, count, out actualCount) != 0)
                    {
                        if (actualCount < count)
                        {
                            Array.Resize(ref profiles, actualCount);
                        }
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
                    {
                        successfullyRead++;
                    }
                    else
                    {
                        System.Diagnostics.Debug.WriteLine($"Failed to read profile at index {i}");
                    }
                }

                if (successfullyRead < count)
                {
                    Array.Resize(ref profiles, successfullyRead);
                }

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
            
            if (string.IsNullOrWhiteSpace(username))
                return null;

            try
            {
                NativeProfileConflictInfo conflictInfo;
                if (CoreApiNative.CoreApi_CheckProfileExists(_handle, username, out conflictInfo) != 0)
                {
                    return conflictInfo;
                }
                return null;
            }
            catch (EntryPointNotFoundException)
            {
                // Function not available in this DLL version
                System.Diagnostics.Debug.WriteLine("Profile existence check not available in DLL");
                return null;
            }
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
        /// </summary>
        public NativeResult ExportProfileWithProgress(
            string username, 
            string destinationPath, 
            Action<string, int>? progressCallback)
        {
            ThrowIfDisposed();
            ArgumentException.ThrowIfNullOrWhiteSpace(username);
            ArgumentException.ThrowIfNullOrWhiteSpace(destinationPath);

            NativeResult result = default;
            
            if (progressCallback != null)
            {
                try
                {
                    CoreApiNative.ProgressCallback nativeCallback = (status, percent) =>
                    {
                        progressCallback(status, percent);
                    };
                    
                    CoreApiNative.CoreApi_ExportProfileWithProgress(
                        _handle, username, destinationPath, nativeCallback, out result);
                    
                    return result;
                }
                catch (EntryPointNotFoundException)
                {
                    // Progress callback not available, use regular export
                    System.Diagnostics.Debug.WriteLine("Export with progress not available, using regular export");
                }
            }
            
            // Fallback to regular export without progress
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
        /// </summary>
        public NativeResult ImportProfileWithProgress(
            string archivePath, 
            string destinationUser, 
            Action<string, int>? progressCallback)
        {
            ThrowIfDisposed();
            ArgumentException.ThrowIfNullOrWhiteSpace(archivePath);
            ArgumentException.ThrowIfNullOrWhiteSpace(destinationUser);

            NativeResult result = default;
            
            if (progressCallback != null)
            {
                try
                {
                    CoreApiNative.ProgressCallback nativeCallback = (status, percent) =>
                    {
                        progressCallback(status, percent);
                    };
                    
                    CoreApiNative.CoreApi_ImportProfileWithProgress(
                        _handle, archivePath, destinationUser, nativeCallback, out result);
                    
                    return result;
                }
                catch (EntryPointNotFoundException)
                {
                    // Progress callback not available, use regular import
                    System.Diagnostics.Debug.WriteLine("Import with progress not available, using regular import");
                }
            }
            
            // Fallback to regular import without progress
            CoreApiNative.CoreApi_ImportProfile(_handle, archivePath, destinationUser, out result);
            return result;
        }

        public static string GetVersion()
        {
            var buffer = new StringBuilder(64);
            if (CoreApiNative.CoreApi_GetVersion(buffer, buffer.Capacity) != 0)
            {
                return buffer.ToString();
            }
            return "Unknown";
        }
        
        public void RefreshProfiles()
        {
            ThrowIfDisposed();
            CoreApiNative.CoreApi_RefreshProfiles(_handle);
        }

        // =========================================================================
        // User Account Management Methods
        // =========================================================================

        /// <summary>
        /// Check if a local user account exists
        /// </summary>
        /// <param name="username">Username to check</param>
        /// <returns>True if user exists, false otherwise</returns>
        public static bool UserAccountExists(string username)
        {
            if (string.IsNullOrWhiteSpace(username))
                return false;

            try
            {
                return CoreApiNative.UserAccount_Exists(username) != 0;
            }
            catch (EntryPointNotFoundException)
            {
                System.Diagnostics.Debug.WriteLine("UserAccount_Exists not available in DLL");
                return false;
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Error checking user exists: {ex.Message}");
                return false;
            }
        }

        /// <summary>
        /// Create a new local user account
        /// </summary>
        /// <param name="username">Username for the new account</param>
        /// <param name="password">Password (can be empty)</param>
        /// <param name="makeAdministrator">Add to Administrators group</param>
        /// <param name="errorMessage">Output error message on failure</param>
        /// <returns>True on success</returns>
        public static bool CreateUserAccount(
            string username,
            string password,
            bool makeAdministrator,
            out string errorMessage)
        {
            errorMessage = string.Empty;
            
            if (string.IsNullOrWhiteSpace(username))
            {
                errorMessage = "Username cannot be empty";
                return false;
            }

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

                if (success != 0 && result.Success)
                {
                    return true;
                }

                errorMessage = result.Error.Message ?? "Unknown error creating account";
                return false;
            }
            catch (EntryPointNotFoundException)
            {
                errorMessage = "User account creation not available in DLL";
                System.Diagnostics.Debug.WriteLine("UserAccount_Create not available in DLL");
                return false;
            }
            catch (Exception ex)
            {
                errorMessage = ex.Message;
                System.Diagnostics.Debug.WriteLine($"Error creating user: {ex.Message}");
                return false;
            }
        }

        /// <summary>
        /// Get list of local user accounts
        /// </summary>
        /// <returns>List of usernames</returns>
        public static List<string> GetLocalUserAccounts()
        {
            var users = new List<string>();

            try
            {
                int count = CoreApiNative.UserAccount_GetCount();
                if (count <= 0)
                    return users;

                var userInfos = new NativeUserInfo[count];
                int actualCount;
                
                if (CoreApiNative.UserAccount_GetList(userInfos, count, out actualCount) != 0)
                {
                    for (int i = 0; i < actualCount; i++)
                    {
                        if (!string.IsNullOrEmpty(userInfos[i].Username) && !userInfos[i].IsDisabled)
                        {
                            users.Add(userInfos[i].Username);
                        }
                    }
                }
            }
            catch (EntryPointNotFoundException)
            {
                System.Diagnostics.Debug.WriteLine("UserAccount_GetList not available in DLL");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Error getting user list: {ex.Message}");
            }

            return users;
        }

        /// <summary>
        /// Get detailed information about local user accounts
        /// </summary>
        /// <returns>List of user info</returns>
        public static List<NativeUserInfo> GetLocalUserAccountsDetailed()
        {
            var users = new List<NativeUserInfo>();

            try
            {
                int count = CoreApiNative.UserAccount_GetCount();
                if (count <= 0)
                    return users;

                var userInfos = new NativeUserInfo[count];
                int actualCount;
                
                if (CoreApiNative.UserAccount_GetList(userInfos, count, out actualCount) != 0)
                {
                    for (int i = 0; i < actualCount; i++)
                    {
                        if (!string.IsNullOrEmpty(userInfos[i].Username))
                        {
                            users.Add(userInfos[i]);
                        }
                    }
                }
            }
            catch (EntryPointNotFoundException)
            {
                System.Diagnostics.Debug.WriteLine("UserAccount_GetList not available in DLL");
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Error getting user list: {ex.Message}");
            }

            return users;
        }

        /// <summary>
        /// Add a user to the Administrators group
        /// </summary>
        /// <param name="username">Username to add</param>
        /// <param name="errorMessage">Output error message on failure</param>
        /// <returns>True on success</returns>
        public static bool AddUserToAdministrators(string username, out string errorMessage)
        {
            errorMessage = string.Empty;
            
            if (string.IsNullOrWhiteSpace(username))
            {
                errorMessage = "Username cannot be empty";
                return false;
            }

            try
            {
                NativeResult result;
                int success = CoreApiNative.UserAccount_AddToAdministrators(username, out result);

                if (success != 0 && result.Success)
                {
                    return true;
                }

                errorMessage = result.Error.Message ?? "Unknown error adding to Administrators";
                return false;
            }
            catch (EntryPointNotFoundException)
            {
                errorMessage = "Adding to Administrators not available in DLL";
                System.Diagnostics.Debug.WriteLine("UserAccount_AddToAdministrators not available in DLL");
                return false;
            }
            catch (Exception ex)
            {
                errorMessage = ex.Message;
                System.Diagnostics.Debug.WriteLine($"Error adding to Administrators: {ex.Message}");
                return false;
            }
        }

        /// <summary>
        /// Initialize profile directory structure for a user
        /// </summary>
        /// <param name="username">Username to initialize profile for</param>
        /// <param name="errorMessage">Output error message on failure</param>
        /// <returns>True on success</returns>
        public static bool InitializeUserProfile(string username, out string errorMessage)
        {
            errorMessage = string.Empty;
            
            if (string.IsNullOrWhiteSpace(username))
            {
                errorMessage = "Username cannot be empty";
                return false;
            }

            try
            {
                NativeResult result;
                int success = CoreApiNative.UserAccount_InitializeProfile(username, out result);

                if (success != 0 && result.Success)
                {
                    return true;
                }

                errorMessage = result.Error.Message ?? "Unknown error initializing profile";
                return false;
            }
            catch (EntryPointNotFoundException)
            {
                errorMessage = "Profile initialization not available in DLL";
                System.Diagnostics.Debug.WriteLine("UserAccount_InitializeProfile not available in DLL");
                return false;
            }
            catch (Exception ex)
            {
                errorMessage = ex.Message;
                System.Diagnostics.Debug.WriteLine($"Error initializing profile: {ex.Message}");
                return false;
            }
        }

        public bool IsValid => !_disposed && _handle != IntPtr.Zero;

        #region IDisposable Implementation

        private void ThrowIfDisposed()
        {
            ObjectDisposedException.ThrowIf(_disposed, this);
        }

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

        ~ManagedCoreApi()
        {
            Dispose(false);
        }

        #endregion
    }

    /// <summary>
    /// Extension methods for easier result handling
    /// </summary>
    public static class NativeResultExtensions
    {
        public static string GetErrorMessage(this NativeResult result)
        {
            if (result.Success)
                return string.Empty;

            return $"[{result.Error.Context ?? "Unknown"}] {result.Error.Message ?? "Unknown error"} (Code: {result.Error.Code})";
        }
    }
}

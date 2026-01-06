// ============================================================================
// CoreApiInterop.cs
// Optimized P/Invoke wrapper for CoreApi DLL
//
// Purpose:
// - Provide safe managed interface to native CoreApi
// - Handle marshaling efficiently
// - Manage native resources with IDisposable pattern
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
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    public struct NativeError
    {
        public int Code;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
        public string Message;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string Context;
    }

    /// <summary>
    /// Operation result from native functions
    /// </summary>
    [StructLayout(LayoutKind.Sequential)]
    public struct NativeResult
    {
        [MarshalAs(UnmanagedType.Bool)]
        public bool Success;
        
        public NativeError Error;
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
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    public struct NativeProfile
    {
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string Username;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string Path;

        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string Sid;

        public NativeProfileStatus Status;

        [MarshalAs(UnmanagedType.Bool)]
        public bool IsDomain;

        [MarshalAs(UnmanagedType.Bool)]
        public bool HasLocalProfile;

        [MarshalAs(UnmanagedType.Bool)]
        public bool IsLoaded;

        public long ProfileSize;

        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string DomainName;

        public long LastUseTime;
    }

    /// <summary>
    /// Low-level P/Invoke declarations for CoreApi DLL
    /// </summary>
    internal static class CoreApiNative
    {
        private const string DllName = "OpenWizz.dll";

        static CoreApiNative()
        {
            // Try to verify DLL exists before any P/Invoke calls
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

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern IntPtr CoreApi_Create();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        [return: MarshalAs(UnmanagedType.Bool)]
        public static extern bool CoreApi_Initialize(IntPtr handle);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void CoreApi_Destroy(IntPtr handle);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int CoreApi_GetProfileCount(IntPtr handle);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        [return: MarshalAs(UnmanagedType.Bool)]
        public static extern bool CoreApi_GetProfile(
            IntPtr handle, 
            int index, 
            out NativeProfile profile);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        [return: MarshalAs(UnmanagedType.Bool)]
        public static extern bool CoreApi_ExportProfile(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string username,
            [MarshalAs(UnmanagedType.LPWStr)] string destinationPath,
            out NativeResult result);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        [return: MarshalAs(UnmanagedType.Bool)]
        public static extern bool CoreApi_ImportProfile(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string archivePath,
            [MarshalAs(UnmanagedType.LPWStr)] string destinationUser,
            out NativeResult result);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        [return: MarshalAs(UnmanagedType.Bool)]
        public static extern bool CoreApi_GetVersion(
            [MarshalAs(UnmanagedType.LPWStr)] StringBuilder buffer,
            int bufferSize);
    }

    /// <summary>
    /// High-level managed wrapper for CoreApi with proper resource management
    /// </summary>
    public sealed class ManagedCoreApi : IDisposable
    {
        private IntPtr _handle = IntPtr.Zero;
        private bool _disposed = false;

        /// <summary>
        /// Creates and initializes a new CoreApi instance
        /// </summary>
        public ManagedCoreApi()
        {
            // DLL existence check is done in static constructor
            // If we reach here, DLL exists
            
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

        /// <summary>
        /// Initializes the CoreApi backend
        /// </summary>
        /// <returns>true if successful</returns>
        public bool Initialize()
        {
            ThrowIfDisposed();
            return CoreApiNative.CoreApi_Initialize(_handle);
        }

        /// <summary>
        /// Gets all available user profiles
        /// </summary>
        /// <returns>Array of profiles</returns>
        public NativeProfile[] GetProfiles()
        {
            ThrowIfDisposed();

            try
            {
                int count = CoreApiNative.CoreApi_GetProfileCount(_handle);
                
                if (count < 0)
                {
                    // Negative count indicates an error
                    return Array.Empty<NativeProfile>();
                }
                
                if (count == 0)
                {
                    // No profiles found - this is valid
                    return Array.Empty<NativeProfile>();
                }

                var profiles = new NativeProfile[count];
                int successfullyRead = 0;
                
                for (int i = 0; i < count; i++)
                {
                    if (CoreApiNative.CoreApi_GetProfile(_handle, i, out profiles[i]))
                    {
                        successfullyRead++;
                    }
                    else
                    {
                        // Failed to read this profile, but continue with others
                        System.Diagnostics.Debug.WriteLine($"Failed to read profile at index {i}");
                    }
                }

                // Return only successfully read profiles
                if (successfullyRead < count)
                {
                    Array.Resize(ref profiles, successfullyRead);
                }

                return profiles;
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Error in GetProfiles: {ex.Message}");
                // Return empty array on error rather than throwing
                return Array.Empty<NativeProfile>();
            }
        }

        /// <summary>
        /// Exports a user profile to an archive
        /// /// <param name="username">Username to export</param>
        /// <param name="destinationPath">Destination folder</param>
        /// <returns>Result of operation</returns>
        public NativeResult ExportProfile(string username, string destinationPath)
        {
            ThrowIfDisposed();

            if (string.IsNullOrWhiteSpace(username))
                throw new ArgumentException("Username cannot be null or empty", nameof(username));
            
            if (string.IsNullOrWhiteSpace(destinationPath))
                throw new ArgumentException("Destination path cannot be null or empty", nameof(destinationPath));

            NativeResult result;
            CoreApiNative.CoreApi_ExportProfile(_handle, username, destinationPath, out result);
            return result;
        }

        /// <summary>
        /// Imports a user profile from an archive
        /// </summary>
        /// <param name="archivePath">Path to archive</param>
        /// <param name="destinationUser">Target username</param>
        /// <returns>Result of operation</returns>
        public NativeResult ImportProfile(string archivePath, string destinationUser)
        {
            ThrowIfDisposed();

            if (string.IsNullOrWhiteSpace(archivePath))
                throw new ArgumentException("Archive path cannot be null or empty", nameof(archivePath));
            
            if (string.IsNullOrWhiteSpace(destinationUser))
                throw new ArgumentException("Destination user cannot be null or empty", nameof(destinationUser));

            NativeResult result;
            CoreApiNative.CoreApi_ImportProfile(_handle, archivePath, destinationUser, out result);
            return result;
        }

        /// <summary>
        /// Gets the version of the native library
        /// </summary>
        /// <returns>Version string</returns>
        public static string GetVersion()
        {
            var buffer = new StringBuilder(32);
            if (CoreApiNative.CoreApi_GetVersion(buffer, buffer.Capacity))
            {
                return buffer.ToString();
            }
            return "Unknown";
        }

        /// <summary>
        /// Checks if the handle is still valid
        /// </summary>
        public bool IsValid => !_disposed && _handle != IntPtr.Zero;

        #region IDisposable Implementation

        private void ThrowIfDisposed()
        {
            if (_disposed)
            {
                throw new ObjectDisposedException(nameof(ManagedCoreApi));
            }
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
        /// <summary>
        /// Gets a formatted error message
        /// </summary>
        public static string GetErrorMessage(this NativeResult result)
        {
            if (result.Success)
                return string.Empty;

            return $"[{result.Error.Context}] {result.Error.Message} (Code: {result.Error.Code})";
        }
    }
}

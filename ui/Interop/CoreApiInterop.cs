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
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.Marshalling;
using System.Text;

namespace OpenWizz.UI.Interop
{
    // =========================================================================
    // Custom Marshallers for LibraryImport source generation
    // These enable compile-time P/Invoke marshalling for complex structs
    // =========================================================================

    /// <summary>
    /// Marshaller for NativeError struct with fixed-size string fields
    /// </summary>
    [CustomMarshaller(typeof(NativeError), MarshalMode.Default, typeof(NativeErrorMarshaller))]
    internal static class NativeErrorMarshaller
    {
        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
        internal unsafe struct NativeErrorUnmanaged
        {
            public int Code;
            public fixed char Message[512];
            public fixed char Context[128];
        }

        public static NativeErrorUnmanaged ConvertToUnmanaged(NativeError managed)
        {
            var unmanaged = new NativeErrorUnmanaged { Code = managed.Code };
            unsafe
            {
                CopyString(managed.Message, unmanaged.Message, 512);
                CopyString(managed.Context, unmanaged.Context, 128);
            }
            return unmanaged;
        }

        public static NativeError ConvertToManaged(NativeErrorUnmanaged unmanaged)
        {
            unsafe
            {
                return new NativeError
                {
                    Code = unmanaged.Code,
                    Message = new string(unmanaged.Message),
                    Context = new string(unmanaged.Context)
                };
            }
        }

        private static unsafe void CopyString(string? source, char* dest, int maxLength)
        {
            if (string.IsNullOrEmpty(source))
            {
                dest[0] = '\0';
                return;
            }
            int len = Math.Min(source.Length, maxLength - 1);
            for (int i = 0; i < len; i++)
                dest[i] = source[i];
            dest[len] = '\0';
        }
    }

    /// <summary>
    /// Marshaller for NativeResult struct
    /// </summary>
    [CustomMarshaller(typeof(NativeResult), MarshalMode.Default, typeof(NativeResultMarshaller))]
    internal static class NativeResultMarshaller
    {
        [StructLayout(LayoutKind.Sequential, Pack = 4)]
        internal struct NativeResultUnmanaged
        {
            public int SuccessInt;
            public NativeErrorMarshaller.NativeErrorUnmanaged Error;
        }

        public static NativeResultUnmanaged ConvertToUnmanaged(NativeResult managed) => new()
        {
            SuccessInt = managed.SuccessInt,
            Error = NativeErrorMarshaller.ConvertToUnmanaged(managed.Error)
        };

        public static NativeResult ConvertToManaged(NativeResultUnmanaged unmanaged) => new()
        {
            SuccessInt = unmanaged.SuccessInt,
            Error = NativeErrorMarshaller.ConvertToManaged(unmanaged.Error)
        };
    }

    /// <summary>
    /// Marshaller for NativeProfile struct with fixed-size string fields
    /// </summary>
    [CustomMarshaller(typeof(NativeProfile), MarshalMode.Default, typeof(NativeProfileMarshaller))]
    internal static class NativeProfileMarshaller
    {
        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 8)]
        internal unsafe struct NativeProfileUnmanaged
        {
            public fixed char Username[256];
            public fixed char Path[260];
            public fixed char Sid[128];
            public NativeProfileStatus Status;
            public int IsDomainInt;
            public int HasLocalProfileInt;
            public int IsLoadedInt;
            public long ProfileSize;
            public fixed char DomainName[128];
            public long LastUseTime;
        }

        public static NativeProfileUnmanaged ConvertToUnmanaged(NativeProfile managed)
        {
            var unmanaged = new NativeProfileUnmanaged
            {
                Status = managed.Status,
                IsDomainInt = managed.IsDomainInt,
                HasLocalProfileInt = managed.HasLocalProfileInt,
                IsLoadedInt = managed.IsLoadedInt,
                ProfileSize = managed.ProfileSize,
                LastUseTime = managed.LastUseTime
            };
            unsafe
            {
                CopyString(managed.Username, unmanaged.Username, 256);
                CopyString(managed.Path, unmanaged.Path, 260);
                CopyString(managed.Sid, unmanaged.Sid, 128);
                CopyString(managed.DomainName, unmanaged.DomainName, 128);
            }
            return unmanaged;
        }

        public static NativeProfile ConvertToManaged(NativeProfileUnmanaged unmanaged)
        {
            unsafe
            {
                return new NativeProfile
                {
                    Username = new string(unmanaged.Username),
                    Path = new string(unmanaged.Path),
                    Sid = new string(unmanaged.Sid),
                    Status = unmanaged.Status,
                    IsDomainInt = unmanaged.IsDomainInt,
                    HasLocalProfileInt = unmanaged.HasLocalProfileInt,
                    IsLoadedInt = unmanaged.IsLoadedInt,
                    ProfileSize = unmanaged.ProfileSize,
                    DomainName = new string(unmanaged.DomainName),
                    LastUseTime = unmanaged.LastUseTime
                };
            }
        }

        private static unsafe void CopyString(string? source, char* dest, int maxLength)
        {
            if (string.IsNullOrEmpty(source)) { dest[0] = '\0'; return; }
            int len = Math.Min(source.Length, maxLength - 1);
            for (int i = 0; i < len; i++) dest[i] = source[i];
            dest[len] = '\0';
        }
    }

    /// <summary>
    /// Marshaller for NativeProfileConflictInfo struct
    /// </summary>
    [CustomMarshaller(typeof(NativeProfileConflictInfo), MarshalMode.Default, typeof(NativeProfileConflictInfoMarshaller))]
    internal static class NativeProfileConflictInfoMarshaller
    {
        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
        internal unsafe struct NativeProfileConflictInfoUnmanaged
        {
            public int ProfileExistsInt;
            public fixed char ExistingProfilePath[260];
            public ulong ExistingProfileSize;
            public long ExistingProfileLastModified;
            public int IsProfileLoadedInt;
            public fixed char Username[256];
        }

        public static NativeProfileConflictInfoUnmanaged ConvertToUnmanaged(NativeProfileConflictInfo managed)
        {
            var unmanaged = new NativeProfileConflictInfoUnmanaged
            {
                ProfileExistsInt = managed.ProfileExistsInt,
                ExistingProfileSize = managed.ExistingProfileSize,
                ExistingProfileLastModified = managed.ExistingProfileLastModified,
                IsProfileLoadedInt = managed.IsProfileLoadedInt
            };
            unsafe
            {
                CopyString(managed.ExistingProfilePath, unmanaged.ExistingProfilePath, 260);
                CopyString(managed.Username, unmanaged.Username, 256);
            }
            return unmanaged;
        }

        public static NativeProfileConflictInfo ConvertToManaged(NativeProfileConflictInfoUnmanaged unmanaged)
        {
            unsafe
            {
                return new NativeProfileConflictInfo
                {
                    ProfileExistsInt = unmanaged.ProfileExistsInt,
                    ExistingProfilePath = new string(unmanaged.ExistingProfilePath),
                    ExistingProfileSize = unmanaged.ExistingProfileSize,
                    ExistingProfileLastModified = unmanaged.ExistingProfileLastModified,
                    IsProfileLoadedInt = unmanaged.IsProfileLoadedInt,
                    Username = new string(unmanaged.Username)
                };
            }
        }

        private static unsafe void CopyString(string? source, char* dest, int maxLength)
        {
            if (string.IsNullOrEmpty(source)) { dest[0] = '\0'; return; }
            int len = Math.Min(source.Length, maxLength - 1);
            for (int i = 0; i < len; i++) dest[i] = source[i];
            dest[len] = '\0';
        }
    }

    /// <summary>
    /// Marshaller for NativeUserInfo struct
    /// </summary>
    [CustomMarshaller(typeof(NativeUserInfo), MarshalMode.Default, typeof(NativeUserInfoMarshaller))]
    internal static class NativeUserInfoMarshaller
    {
        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
        internal unsafe struct NativeUserInfoUnmanaged
        {
            public fixed char Username[256];
            public fixed char FullName[256];
            public fixed char Description[512];
            public int IsAdminInt;
            public int IsDisabledInt;
        }

        public static NativeUserInfoUnmanaged ConvertToUnmanaged(NativeUserInfo managed)
        {
            var unmanaged = new NativeUserInfoUnmanaged
            {
                IsAdminInt = managed.IsAdminInt,
                IsDisabledInt = managed.IsDisabledInt
            };
            unsafe
            {
                CopyString(managed.Username, unmanaged.Username, 256);
                CopyString(managed.FullName, unmanaged.FullName, 256);
                CopyString(managed.Description, unmanaged.Description, 512);
            }
            return unmanaged;
        }

        public static NativeUserInfo ConvertToManaged(NativeUserInfoUnmanaged unmanaged)
        {
            unsafe
            {
                return new NativeUserInfo
                {
                    Username = new string(unmanaged.Username),
                    FullName = new string(unmanaged.FullName),
                    Description = new string(unmanaged.Description),
                    IsAdminInt = unmanaged.IsAdminInt,
                    IsDisabledInt = unmanaged.IsDisabledInt
                };
            }
        }

        private static unsafe void CopyString(string? source, char* dest, int maxLength)
        {
            if (string.IsNullOrEmpty(source)) { dest[0] = '\0'; return; }
            int len = Math.Min(source.Length, maxLength - 1);
            for (int i = 0; i < len; i++) dest[i] = source[i];
            dest[len] = '\0';
        }
    }

    /// <summary>
    /// Marshaller for NativeCreateUserOptions struct
    /// </summary>
    [CustomMarshaller(typeof(NativeCreateUserOptions), MarshalMode.Default, typeof(NativeCreateUserOptionsMarshaller))]
    internal static class NativeCreateUserOptionsMarshaller
    {
        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
        internal unsafe struct NativeCreateUserOptionsUnmanaged
        {
            public fixed char Username[256];
            public fixed char Password[256];
            public fixed char FullName[256];
            public fixed char Description[512];
            public int MakeAdministrator;
        }

        public static NativeCreateUserOptionsUnmanaged ConvertToUnmanaged(NativeCreateUserOptions managed)
        {
            var unmanaged = new NativeCreateUserOptionsUnmanaged { MakeAdministrator = managed.MakeAdministrator };
            unsafe
            {
                CopyString(managed.Username, unmanaged.Username, 256);
                CopyString(managed.Password, unmanaged.Password, 256);
                CopyString(managed.FullName, unmanaged.FullName, 256);
                CopyString(managed.Description, unmanaged.Description, 512);
            }
            return unmanaged;
        }

        public static NativeCreateUserOptions ConvertToManaged(NativeCreateUserOptionsUnmanaged unmanaged)
        {
            unsafe
            {
                return new NativeCreateUserOptions
                {
                    Username = new string(unmanaged.Username),
                    Password = new string(unmanaged.Password),
                    FullName = new string(unmanaged.FullName),
                    Description = new string(unmanaged.Description),
                    MakeAdministrator = unmanaged.MakeAdministrator
                };
            }
        }


        private static unsafe void CopyString(string? source, char* dest, int maxLength)
        {
            if (string.IsNullOrEmpty(source)) { dest[0] = '\0'; return; }
            int len = Math.Min(source.Length, maxLength - 1);
            for (int i = 0; i < len; i++) dest[i] = source[i];
            dest[len] = '\0';
        }
    }

    /// <summary>
    /// Helper class to wrap managed progress callbacks as unmanaged function pointers
    /// Uses Marshal.GetFunctionPointerForDelegate with proper GC pinning
    /// </summary>
    internal sealed class ProgressCallbackWrapper : IDisposable
    {
        private readonly CoreApiNative.ProgressCallback _managedCallback;
        private readonly GCHandle _handle;
        private bool _disposed;

        public ProgressCallbackWrapper(Action<string, int> callback)
        {
            _managedCallback = (status, percent) =>
            {
                try
                {
                    callback(status ?? string.Empty, percent);
                }
                catch
                {
                    // Swallow exceptions to prevent native code issues
                }
            };
            _handle = GCHandle.Alloc(_managedCallback);
        }

        public unsafe delegate* unmanaged[Stdcall]<char*, int, void> GetFunctionPointer()
        {
            return (delegate* unmanaged[Stdcall]<char*, int, void>)
                Marshal.GetFunctionPointerForDelegate(_managedCallback);
        }

        public void Dispose()
        {
            if (!_disposed)
            {
                _handle.Free();
                _disposed = true;
            }
        }
    }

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
    [NativeMarshalling(typeof(NativeErrorMarshaller))]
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
    [NativeMarshalling(typeof(NativeResultMarshaller))]
    public struct NativeResult
    {
        public int SuccessInt;          // 4 bytes (NOT bool - C++ uses int32_t)
        public NativeError Error;       // Nested struct
        
        // Helper property
        public readonly bool Success => SuccessInt != 0;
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
    [NativeMarshalling(typeof(NativeProfileMarshaller))]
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
        public readonly bool IsDomain => IsDomainInt != 0;
        public readonly bool HasLocalProfile => HasLocalProfileInt != 0;
        public readonly bool IsLoaded => IsLoadedInt != 0;
    }

    /// <summary>
    /// Profile conflict information for merge detection
    /// MUST MATCH C++ ExportedProfileConflictInfo struct!
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    [NativeMarshalling(typeof(NativeProfileConflictInfoMarshaller))]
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
        public readonly bool ProfileExists => ProfileExistsInt != 0;
        public readonly bool IsProfileLoaded => IsProfileLoadedInt != 0;
        
        /// <summary>
        /// Get formatted profile size
        /// </summary>
        public readonly string FormattedSize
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
        public readonly DateTime? LastModifiedDate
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
    [NativeMarshalling(typeof(NativeUserInfoMarshaller))]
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
        
        public readonly bool IsAdmin => IsAdminInt != 0;
        public readonly bool IsDisabled => IsDisabledInt != 0;
    }

    /// <summary>
    /// Options for creating a user account - MUST MATCH C++ ExportedCreateUserOptions struct!
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    [NativeMarshalling(typeof(NativeCreateUserOptionsMarshaller))]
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
    internal static partial class CoreApiNative
    {
        private const string DllName = "OpenWizz.dll";
        
        private static readonly Lock _loadLock = new();
        private static bool _dllLoaded;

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
        // Using LibraryImport for compile-time marshalling where possible
        // =========================================================================
        
        [LibraryImport(DllName)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static partial IntPtr CoreApi_Create();

        [LibraryImport(DllName)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static partial int CoreApi_Initialize(IntPtr handle);

        [LibraryImport(DllName)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static partial void CoreApi_Destroy(IntPtr handle);

        [LibraryImport(DllName)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static partial int CoreApi_GetProfileCount(IntPtr handle);

        // Note: Methods with ByValTStr struct out parameters now use LibraryImport
        // with custom marshallers for compile-time marshalling
        [LibraryImport(DllName)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static partial int CoreApi_GetProfile(
            IntPtr handle, 
            int index, 
            out NativeProfile profile);

        // Bulk profile fetch - uses unsafe pointer for array
        [LibraryImport(DllName)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static unsafe partial int CoreApi_GetProfiles(
            IntPtr handle,
            NativeProfileMarshaller.NativeProfileUnmanaged* profiles,
            int maxCount,
            out int actualCount);

        [LibraryImport(DllName, StringMarshalling = StringMarshalling.Utf16)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static partial int CoreApi_CheckProfileExists(
            IntPtr handle,
            string username,
            out NativeProfileConflictInfo conflictInfo);

        [LibraryImport(DllName, StringMarshalling = StringMarshalling.Utf16)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static partial int CoreApi_ExportProfile(
            IntPtr handle,
            string username,
            string destinationPath,
            out NativeResult result);

        // Callback methods use function pointers for LibraryImport compatibility
        [LibraryImport(DllName, StringMarshalling = StringMarshalling.Utf16)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static unsafe partial int CoreApi_ExportProfileWithProgress(
            IntPtr handle,
            string username,
            string destinationPath,
            delegate* unmanaged[Stdcall]<char*, int, void> progressCallback,
            out NativeResult result);

        // =========================================================================
        // Export/Import with Password Support
        // =========================================================================

        [LibraryImport(DllName, StringMarshalling = StringMarshalling.Utf16)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static partial int CoreApi_ExportProfileWithPassword(
            IntPtr handle,
            string username,
            string destinationPath,
            string? password,
            out NativeResult result);

        [LibraryImport(DllName, StringMarshalling = StringMarshalling.Utf16)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static unsafe partial int CoreApi_ExportProfileWithPasswordAndProgress(
            IntPtr handle,
            string username,
            string destinationPath,
            string? password,
            delegate* unmanaged[Stdcall]<char*, int, void> progressCallback,
            out NativeResult result);

        [LibraryImport(DllName, StringMarshalling = StringMarshalling.Utf16)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static partial int CoreApi_ImportProfileWithPassword(
            IntPtr handle,
            string archivePath,
            string destinationUser,
            string? password,
            out NativeResult result);

        [LibraryImport(DllName, StringMarshalling = StringMarshalling.Utf16)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static unsafe partial int CoreApi_ImportProfileWithPasswordAndProgress(
            IntPtr handle,
            string archivePath,
            string destinationUser,
            string? password,
            delegate* unmanaged[Stdcall]<char*, int, void> progressCallback,
            out NativeResult result);

        [LibraryImport(DllName, StringMarshalling = StringMarshalling.Utf16)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static partial int CoreApi_ImportProfile(
            IntPtr handle,
            string archivePath,
            string destinationUser,
            out NativeResult result);

        [LibraryImport(DllName, StringMarshalling = StringMarshalling.Utf16)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static unsafe partial int CoreApi_ImportProfileWithProgress(
            IntPtr handle,
            string archivePath,
            string destinationUser,
            delegate* unmanaged[Stdcall]<char*, int, void> progressCallback,
            out NativeResult result);

        // StringBuilder version for GetVersion - keep DllImport for simplicity
        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int CoreApi_GetVersion(
            StringBuilder buffer,
            int bufferSize);

        [LibraryImport(DllName)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static partial void CoreApi_RefreshProfiles(IntPtr handle);

        // =========================================================================
        // User Account Management
        // =========================================================================

        [LibraryImport(DllName, StringMarshalling = StringMarshalling.Utf16)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static partial int UserAccount_Exists(string username);

        [LibraryImport(DllName)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static partial int UserAccount_Create(
            ref NativeCreateUserOptions options,
            out NativeResult result);

        [LibraryImport(DllName)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static partial int UserAccount_GetCount();

        // Bulk user list fetch - uses unsafe pointer for array
        [LibraryImport(DllName)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static unsafe partial int UserAccount_GetList(
            NativeUserInfoMarshaller.NativeUserInfoUnmanaged* users,
            int maxCount,
            out int actualCount);

        [LibraryImport(DllName, StringMarshalling = StringMarshalling.Utf16)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static partial int UserAccount_AddToAdministrators(
            string username,
            out NativeResult result);

        [LibraryImport(DllName, StringMarshalling = StringMarshalling.Utf16)]
        [UnmanagedCallConv(CallConvs = [typeof(CallConvStdcall)])]
        public static partial int UserAccount_InitializeProfile(
            string username,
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
                if (count <= 0) return [];

                var profiles = new NativeProfile[count];
                
                // Try bulk fetch first (if C++ supports it)
                try
                {
                    unsafe
                    {
                        var unmanagedProfiles = stackalloc NativeProfileMarshaller.NativeProfileUnmanaged[count];
                        if (CoreApiNative.CoreApi_GetProfiles(_handle, unmanagedProfiles, count, out int actualCount) != 0)
                        {
                            for (int i = 0; i < actualCount; i++)
                                profiles[i] = NativeProfileMarshaller.ConvertToManaged(unmanagedProfiles[i]);
                            if (actualCount < count) Array.Resize(ref profiles, actualCount);
                            return profiles;
                        }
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
                return [];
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
                if (CoreApiNative.CoreApi_CheckProfileExists(_handle, username, out NativeProfileConflictInfo conflictInfo) != 0)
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

        public NativeResult ExportProfile(string username, string destinationPath, string? password = null)
        {
            ThrowIfDisposed();
            ArgumentException.ThrowIfNullOrWhiteSpace(username);
            ArgumentException.ThrowIfNullOrWhiteSpace(destinationPath);

            NativeResult result;
            
            // Use password version if password provided
            if (!string.IsNullOrEmpty(password))
            {
                try
                {
                    _ = CoreApiNative.CoreApi_ExportProfileWithPassword(_handle, username, destinationPath, password, out result);
                    return result;
                }
                catch (EntryPointNotFoundException)
                {
                    // Fall through to legacy version
                }
            }
            
            _ = CoreApiNative.CoreApi_ExportProfile(_handle, username, destinationPath, out result);
            return result;
        }

        /// <summary>
        /// Export profile with progress callback and optional encryption password
        /// Uses function pointers for optimal interop performance
        /// </summary>
        public NativeResult ExportProfileWithProgress(string username, string destinationPath, Action<string, int>? progressCallback, string? password = null)
        {
            ThrowIfDisposed();
            ArgumentException.ThrowIfNullOrWhiteSpace(username);
            ArgumentException.ThrowIfNullOrWhiteSpace(destinationPath);

            NativeResult result;
            
            if (progressCallback != null)
            {
                try
                {
                    unsafe
                    {
                        // Create unmanaged callback wrapper
                        var callbackWrapper = new ProgressCallbackWrapper(progressCallback);
                        var functionPointer = callbackWrapper.GetFunctionPointer();
                        
                        try
                        {
                            // Try password version first
                            if (!string.IsNullOrEmpty(password))
                            {
                                try
                                {
                                    _ = CoreApiNative.CoreApi_ExportProfileWithPasswordAndProgress(_handle, username, destinationPath, password, functionPointer, out result);
                                    return result;
                                }
                                catch (EntryPointNotFoundException)
                                {
                                    // Fall through
                                }
                            }
                            
                            _ = CoreApiNative.CoreApi_ExportProfileWithProgress(_handle, username, destinationPath, functionPointer, out result);
                            return result;
                        }
                        finally
                        {
                            callbackWrapper.Dispose();
                        }
                    }
                }
                catch (EntryPointNotFoundException) 
                {
                    // Fall through to non-progress version
                }
            }
            
            // Fallback
            return ExportProfile(username, destinationPath, password);
        }

        public NativeResult ImportProfile(string archivePath, string destinationUser, string? password = null)
        {
            ThrowIfDisposed();
            ArgumentException.ThrowIfNullOrWhiteSpace(archivePath);
            ArgumentException.ThrowIfNullOrWhiteSpace(destinationUser);

            NativeResult result;
            
            // Use password version if password provided
            if (!string.IsNullOrEmpty(password))
            {
                try
                {
                    _ = CoreApiNative.CoreApi_ImportProfileWithPassword(_handle, archivePath, destinationUser, password, out result);
                    return result;
                }
                catch (EntryPointNotFoundException)
                {
                    // Fall through to legacy version
                }
            }
            
            _ = CoreApiNative.CoreApi_ImportProfile(_handle, archivePath, destinationUser, out result);
            return result;
        }

        /// <summary>
        /// Import profile with progress callback and optional decryption password
        /// Uses function pointers for optimal interop performance
        /// </summary>
        public NativeResult ImportProfileWithProgress(string archivePath, string destinationUser, Action<string, int>? progressCallback, string? password = null)
        {
            ThrowIfDisposed();
            ArgumentException.ThrowIfNullOrWhiteSpace(archivePath);
            ArgumentException.ThrowIfNullOrWhiteSpace(destinationUser);

            NativeResult result;
            
            if (progressCallback != null)
            {
                try
                {
                    unsafe
                    {
                        // Create unmanaged callback wrapper
                        var callbackWrapper = new ProgressCallbackWrapper(progressCallback);
                        var functionPointer = callbackWrapper.GetFunctionPointer();
                        
                        try
                        {
                            // Try password version first
                            if (!string.IsNullOrEmpty(password))
                            {
                                try
                                {
                                    _ = CoreApiNative.CoreApi_ImportProfileWithPasswordAndProgress(_handle, archivePath, destinationUser, password, functionPointer, out result);
                                    return result;
                                }
                                catch (EntryPointNotFoundException)
                                {
                                    // Fall through
                                }
                            }
                            
                            _ = CoreApiNative.CoreApi_ImportProfileWithProgress(_handle, archivePath, destinationUser, functionPointer, out result);
                            return result;
                        }
                        finally
                        {
                            callbackWrapper.Dispose();
                        }
                    }
                }
                catch (EntryPointNotFoundException) 
                {
                    // Fall through to non-progress version
                }
            }
            
            // Fallback
            return ImportProfile(archivePath, destinationUser, password);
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

                int success = CoreApiNative.UserAccount_Create(ref options, out NativeResult result);
                if (success != 0 && result.Success) return true;
                errorMessage = result.Error.Message ?? "Unknown error creating account";
                return false;
            }
            catch (Exception ex) { errorMessage = ex.Message; return false; }
        }

        public static List<string> GetLocalUserAccounts()
        {
            List<string> users = [];
            try
            {
                int count = CoreApiNative.UserAccount_GetCount();
                if (count <= 0) return users;

                unsafe
                {
                    var userInfos = stackalloc NativeUserInfoMarshaller.NativeUserInfoUnmanaged[count];
                    
                    if (CoreApiNative.UserAccount_GetList(userInfos, count, out int actualCount) != 0)
                    {
                        for (int i = 0; i < actualCount; i++)
                        {
                            var user = NativeUserInfoMarshaller.ConvertToManaged(userInfos[i]);
                            if (!string.IsNullOrEmpty(user.Username) && !user.IsDisabled)
                                users.Add(user.Username);
                        }
                    }
                }
            }
            catch { }
            return users;
        }

        public static List<NativeUserInfo> GetLocalUserAccountsDetailed()
        {
            List<NativeUserInfo> users = [];
            try
            {
                int count = CoreApiNative.UserAccount_GetCount();
                if (count <= 0) return users;

                unsafe
                {
                    var userInfos = stackalloc NativeUserInfoMarshaller.NativeUserInfoUnmanaged[count];
                    
                    if (CoreApiNative.UserAccount_GetList(userInfos, count, out int actualCount) != 0)
                    {
                        for (int i = 0; i < actualCount; i++)
                        {
                            var user = NativeUserInfoMarshaller.ConvertToManaged(userInfos[i]);
                            if (!string.IsNullOrEmpty(user.Username))
                                users.Add(user);
                        }
                    }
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
                int success = CoreApiNative.UserAccount_AddToAdministrators(username, out NativeResult result);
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
                int success = CoreApiNative.UserAccount_InitializeProfile(username, out NativeResult result);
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

        private void Dispose(bool _)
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
        public Dictionary<string, string> Checksums { get; set; } = [];
        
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
        public List<string> ExcludePatterns { get; set; } = [];
        public List<string> ExcludeExtensions { get; set; } = [];
    }
}

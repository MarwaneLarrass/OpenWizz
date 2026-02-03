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
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;

namespace OpenWizz.UI
{
    #region Native Structures

    /// <summary>
    /// Migration context for native functions
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 8)]
    public struct NativeMigrationContext
    {
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string SourceUsername;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string TargetUsername;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string SourceDomain;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string TargetDomain;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string SourceSid;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string TargetSid;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string ProfilePath;
        
        public int IsAzureAdSource;
        public int IsAzureAdTarget;
        public int TranslateOwner;
        public int TranslateDacl;
        public int TranslateSacl;
    }

    /// <summary>
    /// Migration result from native functions
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 8)]
    public struct NativeMigrationResult
    {
        public int Success;
        public ulong FilesProcessed;
        public ulong FilesTranslated;
        public ulong FilesFailed;
        public ulong RegistryKeysProcessed;
        public ulong RegistryKeysTranslated;
        public ulong ShellFoldersProcessed;
        public ulong ShellFoldersRedirected;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
        public string ErrorMessage;

        public bool IsSuccess => Success != 0;
    }

    /// <summary>
    /// Domain information from native functions
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 8)]
    public struct NativeDomainInfo
    {
        public int IsJoined;
        public int IsAzureAdJoined;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string DomainName;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string AzureTenantId;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)]
        public string ComputerName;

        public bool IsDomainJoined => IsJoined != 0;
        public bool IsAzureADJoined => IsAzureAdJoined != 0;
    }

    /// <summary>
    /// Shell folder state from native functions
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    public struct NativeShellFolderState
    {
        public int FolderType;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string CurrentPath;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string ExpandedPath;
        
        public int IsRedirected;
        public int IsNetworkPath;
        public int Exists;

        public bool Redirected => IsRedirected != 0;
        public bool Network => IsNetworkPath != 0;
        public bool FolderExists => Exists != 0;
    }

    #endregion

    #region Native Imports

    /// <summary>
    /// P/Invoke declarations for migration functions
    /// </summary>
    internal static class MigrationNative
    {
        private const string DllName = "OpenWizz.dll";

        // Progress callback delegate
        [UnmanagedFunctionPointer(CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public delegate void MigrationProgressCallback(
            int percentComplete,
            ulong itemsProcessed,
            [MarshalAs(UnmanagedType.LPWStr)] string currentItem);

        // =====================================================================
        // SID Translation
        // =====================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern IntPtr SidTranslator_Create();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void SidTranslator_Destroy(IntPtr handle);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int SidTranslator_Initialize(
            IntPtr handle,
            ref NativeMigrationContext context);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int SidTranslator_TranslateFileSystem(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string rootPath,
            out NativeMigrationResult result,
            MigrationProgressCallback? progressCallback);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int SidTranslator_TranslateRegistry(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string hivePath,
            out NativeMigrationResult result,
            MigrationProgressCallback? progressCallback);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void SidTranslator_Cancel(IntPtr handle);

        // =====================================================================
        // Registry Remapping
        // =====================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern IntPtr RegistryRemapper_Create();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void RegistryRemapper_Destroy(IntPtr handle);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int RegistryRemapper_Initialize(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string oldProfilePath,
            [MarshalAs(UnmanagedType.LPWStr)] string newProfilePath,
            [MarshalAs(UnmanagedType.LPWStr)] string oldUsername,
            [MarshalAs(UnmanagedType.LPWStr)] string newUsername,
            [MarshalAs(UnmanagedType.LPWStr)] string? oldSid,
            [MarshalAs(UnmanagedType.LPWStr)] string? newSid);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int RegistryRemapper_RemapHive(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string hivePath,
            out NativeMigrationResult result,
            MigrationProgressCallback? progressCallback);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int RegistryRemapper_PreviewChanges(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string hivePath,
            out NativeMigrationResult result);

        // =====================================================================
        // Shell Folder Redirection
        // =====================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern IntPtr ShellFolderRedirector_Create();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void ShellFolderRedirector_Destroy(IntPtr handle);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int ShellFolderRedirector_Initialize(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string oldProfilePath,
            [MarshalAs(UnmanagedType.LPWStr)] string newProfilePath,
            [MarshalAs(UnmanagedType.LPWStr)] string oldUsername,
            [MarshalAs(UnmanagedType.LPWStr)] string newUsername,
            int preserveNetworkRedirections);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int ShellFolderRedirector_GetFolderStates(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string hivePath,
            [Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 3)] NativeShellFolderState[] states,
            int maxStates,
            out int actualCount);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int ShellFolderRedirector_RedirectFolders(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string hivePath,
            out NativeMigrationResult result,
            MigrationProgressCallback? progressCallback);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int ShellFolderRedirector_CreateFolderStructure(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string profilePath);

        // =====================================================================
        // Domain Detection
        // =====================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int Domain_GetInfo(out NativeDomainInfo info);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Domain_IsAzureAdAccount(
            [MarshalAs(UnmanagedType.LPWStr)] string username);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Domain_IsDomainAccount(
            [MarshalAs(UnmanagedType.LPWStr)] string username);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Domain_GetUserSid(
            [MarshalAs(UnmanagedType.LPWStr)] string username,
            [MarshalAs(UnmanagedType.LPWStr)] string? domain,
            [MarshalAs(UnmanagedType.LPWStr, SizeParamIndex = 3)] System.Text.StringBuilder sidBuffer,
            int bufferSize);

        // =====================================================================
        // Complete Profile Migration
        // =====================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int Profile_Migrate(
            ref NativeMigrationContext context,
            out NativeMigrationResult result,
            MigrationProgressCallback? progressCallback);

        // =====================================================================
        // Capability Check
        // =====================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int Migration_GetCapabilities(
            out int version,
            out int capabilities);
    }

    #endregion

    #region High-Level Managed Wrappers

    /// <summary>
    /// Shell folder types
    /// </summary>
    public enum ShellFolderType
    {
        Desktop = 0,
        Documents = 1,
        Downloads = 2,
        Music = 3,
        Pictures = 4,
        Videos = 5,
        AppDataLocal = 6,
        AppDataRoaming = 7,
        AppDataLocalLow = 8,
        Templates = 9,
        Favorites = 10,
        Links = 11,
        SavedGames = 12,
        Searches = 13,
        Contacts = 14,
        StartMenu = 15,
        Programs = 16,
        Startup = 17,
        SendTo = 18,
        Recent = 19
    }

    /// <summary>
    /// Compression algorithm selection for archive creation.
    /// </summary>
    public enum CompressionAlgo
    {
        /// <summary>
        /// Use built-in Windows tar.exe with ZIP/Deflate (always available).
        /// </summary>
        Native = 0,
        
        /// <summary>
        /// Use Zstandard compression (requires libzstd.dll).
        /// Provides better compression ratio and speed than Deflate.
        /// </summary>
        Zstd = 1,
        
        /// <summary>
        /// No compression - store files uncompressed.
        /// Fastest option, useful for already compressed data.
        /// </summary>
        Store = 2
    }

    /// <summary>
    /// Compression level for archive creation.
    /// Maps to algorithm-specific levels internally.
    /// </summary>
    public enum CompressionLevel
    {
        /// <summary>
        /// Fastest compression, lowest ratio. Zstd level 1.
        /// </summary>
        Low = 0,
        
        /// <summary>
        /// Balanced speed and compression. Zstd level 3.
        /// </summary>
        Normal = 1,
        
        /// <summary>
        /// Maximum compression, slower. Zstd level 19.
        /// </summary>
        High = 2
    }

    /// <summary>
    /// Migration options for profile migration
    /// </summary>
    public class MigrationOptions
    {
        public string SourceUsername { get; set; } = string.Empty;
        public string TargetUsername { get; set; } = string.Empty;
        public string SourceDomain { get; set; } = string.Empty;
        public string TargetDomain { get; set; } = string.Empty;
        public string SourceSid { get; set; } = string.Empty;
        public string TargetSid { get; set; } = string.Empty;
        public string ProfilePath { get; set; } = string.Empty;
        public bool IsAzureAdSource { get; set; }
        public bool IsAzureAdTarget { get; set; }
        public bool TranslateOwner { get; set; } = true;
        public bool TranslateDacl { get; set; } = true;
        public bool TranslateSacl { get; set; } = false;
        public bool PreserveNetworkRedirections { get; set; } = true;
        
        /// <summary>
        /// Compression algorithm to use for archive creation.
        /// Default is Native (built-in Windows compression).
        /// </summary>
        public CompressionAlgo CompressionAlgorithm { get; set; } = CompressionAlgo.Native;
        
        /// <summary>
        /// Compression level. Only applies when CompressionAlgorithm is Zstd.
        /// </summary>
        public CompressionLevel CompressionLevel { get; set; } = CompressionLevel.Normal;
    }

    /// <summary>
    /// Result of a migration operation
    /// </summary>
    public class MigrationResult
    {
        public bool Success { get; set; }
        public ulong FilesProcessed { get; set; }
        public ulong FilesTranslated { get; set; }
        public ulong FilesFailed { get; set; }
        public ulong RegistryKeysProcessed { get; set; }
        public ulong RegistryKeysTranslated { get; set; }
        public ulong ShellFoldersProcessed { get; set; }
        public ulong ShellFoldersRedirected { get; set; }
        public string ErrorMessage { get; set; } = string.Empty;

        public static MigrationResult FromNative(NativeMigrationResult native)
        {
            return new MigrationResult
            {
                Success = native.IsSuccess,
                FilesProcessed = native.FilesProcessed,
                FilesTranslated = native.FilesTranslated,
                FilesFailed = native.FilesFailed,
                RegistryKeysProcessed = native.RegistryKeysProcessed,
                RegistryKeysTranslated = native.RegistryKeysTranslated,
                ShellFoldersProcessed = native.ShellFoldersProcessed,
                ShellFoldersRedirected = native.ShellFoldersRedirected,
                ErrorMessage = native.ErrorMessage ?? string.Empty
            };
        }
    }

    /// <summary>
    /// Domain information
    /// </summary>
    public class DomainInfo
    {
        public bool IsDomainJoined { get; set; }
        public bool IsAzureAdJoined { get; set; }
        public string DomainName { get; set; } = string.Empty;
        public string AzureTenantId { get; set; } = string.Empty;
        public string ComputerName { get; set; } = string.Empty;

        public static DomainInfo FromNative(NativeDomainInfo native)
        {
            return new DomainInfo
            {
                IsDomainJoined = native.IsDomainJoined,
                IsAzureAdJoined = native.IsAzureADJoined,
                DomainName = native.DomainName ?? string.Empty,
                AzureTenantId = native.AzureTenantId ?? string.Empty,
                ComputerName = native.ComputerName ?? string.Empty
            };
        }
    }

    /// <summary>
    /// Shell folder state
    /// </summary>
    public class ShellFolderState
    {
        public ShellFolderType Type { get; set; }
        public string CurrentPath { get; set; } = string.Empty;
        public string ExpandedPath { get; set; } = string.Empty;
        public bool IsRedirected { get; set; }
        public bool IsNetworkPath { get; set; }
        public bool Exists { get; set; }
    }

    /// <summary>
    /// High-level API for profile migration operations
    /// </summary>
    public static class MigrationApi
    {
        private static readonly bool _isAvailable;
        private static readonly int _capabilities;

        static MigrationApi()
        {
            try
            {
                int version, caps;
                _isAvailable = MigrationNative.Migration_GetCapabilities(out version, out caps) != 0;
                _capabilities = caps;
            }
            catch
            {
                _isAvailable = false;
                _capabilities = 0;
            }
        }

        /// <summary>
        /// Check if migration API is available
        /// </summary>
        public static bool IsAvailable => _isAvailable;

        /// <summary>
        /// Check if specific capability is available
        /// </summary>
        public static bool HasCapability(MigrationCapability capability) =>
            (_capabilities & (int)capability) != 0;

        /// <summary>
        /// Get current domain information
        /// </summary>
        public static DomainInfo GetDomainInfo()
        {
            if (!_isAvailable) return new DomainInfo();

            try
            {
                NativeDomainInfo info;
                if (MigrationNative.Domain_GetInfo(out info) != 0)
                {
                    return DomainInfo.FromNative(info);
                }
            }
            catch { }

            return new DomainInfo();
        }

        /// <summary>
        /// Check if a username is an Azure AD account
        /// </summary>
        public static bool IsAzureAdAccount(string username)
        {
            if (!_isAvailable || string.IsNullOrEmpty(username)) return false;

            try
            {
                return MigrationNative.Domain_IsAzureAdAccount(username) != 0;
            }
            catch { return false; }
        }

        /// <summary>
        /// Check if a username is a domain account
        /// </summary>
        public static bool IsDomainAccount(string username)
        {
            if (!_isAvailable || string.IsNullOrEmpty(username)) return false;

            try
            {
                return MigrationNative.Domain_IsDomainAccount(username) != 0;
            }
            catch { return false; }
        }

        /// <summary>
        /// Get SID for a username
        /// </summary>
        public static string? GetUserSid(string username, string? domain = null)
        {
            if (!_isAvailable || string.IsNullOrEmpty(username)) return null;

            try
            {
                var buffer = new System.Text.StringBuilder(128);
                if (MigrationNative.Domain_GetUserSid(username, domain, buffer, 128) != 0)
                {
                    return buffer.ToString();
                }
            }
            catch { }

            return null;
        }

        /// <summary>
        /// Perform complete profile migration
        /// </summary>
        public static async Task<MigrationResult> MigrateProfileAsync(
            MigrationOptions options,
            IProgress<(int Percent, string Status)>? progress = null,
            CancellationToken cancellationToken = default)
        {
            if (!_isAvailable)
            {
                return new MigrationResult
                {
                    Success = false,
                    ErrorMessage = "Migration API not available"
                };
            }

            return await Task.Run(() =>
            {
                var context = new NativeMigrationContext
                {
                    SourceUsername = options.SourceUsername ?? string.Empty,
                    TargetUsername = options.TargetUsername ?? string.Empty,
                    SourceDomain = options.SourceDomain ?? string.Empty,
                    TargetDomain = options.TargetDomain ?? string.Empty,
                    SourceSid = options.SourceSid ?? string.Empty,
                    TargetSid = options.TargetSid ?? string.Empty,
                    ProfilePath = options.ProfilePath ?? string.Empty,
                    IsAzureAdSource = options.IsAzureAdSource ? 1 : 0,
                    IsAzureAdTarget = options.IsAzureAdTarget ? 1 : 0,
                    TranslateOwner = options.TranslateOwner ? 1 : 0,
                    TranslateDacl = options.TranslateDacl ? 1 : 0,
                    TranslateSacl = options.TranslateSacl ? 1 : 0
                };

                MigrationNative.MigrationProgressCallback? callback = null;
                if (progress != null)
                {
                    callback = (percent, items, item) =>
                    {
                        if (!cancellationToken.IsCancellationRequested)
                        {
                            progress.Report((percent, item));
                        }
                    };
                }

                NativeMigrationResult result;
                MigrationNative.Profile_Migrate(ref context, out result, callback);

                return MigrationResult.FromNative(result);
            }, cancellationToken);
        }

        /// <summary>
        /// Translate SIDs in file system
        /// </summary>
        public static async Task<MigrationResult> TranslateSidsAsync(
            MigrationOptions options,
            IProgress<(int Percent, string Status)>? progress = null,
            CancellationToken cancellationToken = default)
        {
            if (!_isAvailable)
            {
                return new MigrationResult
                {
                    Success = false,
                    ErrorMessage = "Migration API not available"
                };
            }

            return await Task.Run(() =>
            {
                IntPtr handle = MigrationNative.SidTranslator_Create();
                if (handle == IntPtr.Zero)
                {
                    return new MigrationResult
                    {
                        Success = false,
                        ErrorMessage = "Failed to create SID translator"
                    };
                }

                try
                {
                    var context = new NativeMigrationContext
                    {
                        SourceUsername = options.SourceUsername ?? string.Empty,
                        TargetUsername = options.TargetUsername ?? string.Empty,
                        SourceSid = options.SourceSid ?? string.Empty,
                        TargetSid = options.TargetSid ?? string.Empty,
                        ProfilePath = options.ProfilePath ?? string.Empty,
                        TranslateOwner = options.TranslateOwner ? 1 : 0,
                        TranslateDacl = options.TranslateDacl ? 1 : 0,
                        TranslateSacl = options.TranslateSacl ? 1 : 0
                    };

                    if (MigrationNative.SidTranslator_Initialize(handle, ref context) == 0)
                    {
                        return new MigrationResult
                        {
                            Success = false,
                            ErrorMessage = "Failed to initialize SID translator"
                        };
                    }

                    using var registration = cancellationToken.Register(() =>
                    {
                        MigrationNative.SidTranslator_Cancel(handle);
                    });

                    MigrationNative.MigrationProgressCallback? callback = null;
                    if (progress != null)
                    {
                        callback = (percent, items, item) =>
                        {
                            progress.Report((percent, item));
                        };
                    }

                    NativeMigrationResult result;
                    MigrationNative.SidTranslator_TranslateFileSystem(
                        handle, options.ProfilePath ?? string.Empty, out result, callback);

                    return MigrationResult.FromNative(result);
                }
                finally
                {
                    MigrationNative.SidTranslator_Destroy(handle);
                }
            }, cancellationToken);
        }

        /// <summary>
        /// Remap registry paths and usernames
        /// </summary>
        public static async Task<MigrationResult> RemapRegistryAsync(
            string hivePath,
            string oldProfilePath,
            string newProfilePath,
            string oldUsername,
            string newUsername,
            string? oldSid = null,
            string? newSid = null,
            IProgress<(int Percent, string Status)>? progress = null,
            CancellationToken cancellationToken = default)
        {
            if (!_isAvailable)
            {
                return new MigrationResult
                {
                    Success = false,
                    ErrorMessage = "Migration API not available"
                };
            }

            return await Task.Run(() =>
            {
                IntPtr handle = MigrationNative.RegistryRemapper_Create();
                if (handle == IntPtr.Zero)
                {
                    return new MigrationResult
                    {
                        Success = false,
                        ErrorMessage = "Failed to create registry remapper"
                    };
                }

                try
                {
                    if (MigrationNative.RegistryRemapper_Initialize(
                        handle, oldProfilePath, newProfilePath,
                        oldUsername, newUsername, oldSid, newSid) == 0)
                    {
                        return new MigrationResult
                        {
                            Success = false,
                            ErrorMessage = "Failed to initialize registry remapper"
                        };
                    }

                    MigrationNative.MigrationProgressCallback? callback = null;
                    if (progress != null)
                    {
                        callback = (percent, items, item) =>
                        {
                            progress.Report((percent, item));
                        };
                    }

                    NativeMigrationResult result;
                    MigrationNative.RegistryRemapper_RemapHive(handle, hivePath, out result, callback);

                    return MigrationResult.FromNative(result);
                }
                finally
                {
                    MigrationNative.RegistryRemapper_Destroy(handle);
                }
            }, cancellationToken);
        }

        /// <summary>
        /// Get shell folder states from a profile
        /// </summary>
        public static List<ShellFolderState> GetShellFolderStates(
            string hivePath,
            string oldProfilePath,
            string newProfilePath)
        {
            var states = new List<ShellFolderState>();

            if (!_isAvailable) return states;

            IntPtr handle = MigrationNative.ShellFolderRedirector_Create();
            if (handle == IntPtr.Zero) return states;

            try
            {
                if (MigrationNative.ShellFolderRedirector_Initialize(
                    handle, oldProfilePath, newProfilePath, "", "", 1) == 0)
                {
                    return states;
                }

                var nativeStates = new NativeShellFolderState[30];
                int actualCount;

                if (MigrationNative.ShellFolderRedirector_GetFolderStates(
                    handle, hivePath, nativeStates, 30, out actualCount) != 0)
                {
                    for (int i = 0; i < actualCount; i++)
                    {
                        states.Add(new ShellFolderState
                        {
                            Type = (ShellFolderType)nativeStates[i].FolderType,
                            CurrentPath = nativeStates[i].CurrentPath ?? string.Empty,
                            ExpandedPath = nativeStates[i].ExpandedPath ?? string.Empty,
                            IsRedirected = nativeStates[i].Redirected,
                            IsNetworkPath = nativeStates[i].Network,
                            Exists = nativeStates[i].FolderExists
                        });
                    }
                }
            }
            finally
            {
                MigrationNative.ShellFolderRedirector_Destroy(handle);
            }

            return states;
        }

        /// <summary>
        /// Redirect shell folders in a profile
        /// </summary>
        public static async Task<MigrationResult> RedirectShellFoldersAsync(
            string hivePath,
            string oldProfilePath,
            string newProfilePath,
            string oldUsername,
            string newUsername,
            bool preserveNetworkRedirections = true,
            IProgress<(int Percent, string Status)>? progress = null,
            CancellationToken cancellationToken = default)
        {
            if (!_isAvailable)
            {
                return new MigrationResult
                {
                    Success = false,
                    ErrorMessage = "Migration API not available"
                };
            }

            return await Task.Run(() =>
            {
                IntPtr handle = MigrationNative.ShellFolderRedirector_Create();
                if (handle == IntPtr.Zero)
                {
                    return new MigrationResult
                    {
                        Success = false,
                        ErrorMessage = "Failed to create shell folder redirector"
                    };
                }

                try
                {
                    if (MigrationNative.ShellFolderRedirector_Initialize(
                        handle, oldProfilePath, newProfilePath,
                        oldUsername, newUsername,
                        preserveNetworkRedirections ? 1 : 0) == 0)
                    {
                        return new MigrationResult
                        {
                            Success = false,
                            ErrorMessage = "Failed to initialize shell folder redirector"
                        };
                    }

                    MigrationNative.MigrationProgressCallback? callback = null;
                    if (progress != null)
                    {
                        callback = (percent, items, item) =>
                        {
                            progress.Report((percent, item));
                        };
                    }

                    NativeMigrationResult result;
                    MigrationNative.ShellFolderRedirector_RedirectFolders(
                        handle, hivePath, out result, callback);

                    return MigrationResult.FromNative(result);
                }
                finally
                {
                    MigrationNative.ShellFolderRedirector_Destroy(handle);
                }
            }, cancellationToken);
        }
    }

    /// <summary>
    /// Migration capability flags
    /// </summary>
    [Flags]
    public enum MigrationCapability
    {
        None = 0,
        SidTranslation = 0x01,
        RegistryRemapping = 0x02,
        ShellFolderRedirection = 0x04,
        DomainMigration = 0x08,
        AzureAdSupport = 0x10,
        CompleteProfileMigration = 0x20,
        All = SidTranslation | RegistryRemapping | ShellFolderRedirection | 
              DomainMigration | AzureAdSupport | CompleteProfileMigration
    }

    #endregion
}

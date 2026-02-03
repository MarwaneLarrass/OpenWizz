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

namespace OpenWizz.UI
{
    #region Security Enums

    /// <summary>
    /// Privacy filter categories - MUST MATCH C++ FilterCategory enum!
    /// </summary>
    [Flags]
    public enum FilterCategory : uint
    {
        None = 0,
        TempFiles = 1 << 0,
        BrowserCache = 1 << 1,
        Cookies = 1 << 2,
        Thumbnails = 1 << 3,
        WindowsTemp = 1 << 4,
        SystemCache = 1 << 5,
        Downloads = 1 << 6,
        SecurityRisks = 1 << 7,
        LargeMedia = 1 << 8,
        GameData = 1 << 9,
        DevelopmentCache = 1 << 10,
        
        AllTemp = TempFiles | WindowsTemp | SystemCache,
        AllBrowser = BrowserCache | Cookies,
        AllPrivacy = AllTemp | AllBrowser | SecurityRisks,
        Recommended = AllTemp | Thumbnails | DevelopmentCache
    }

    /// <summary>
    /// Hash algorithm - MUST MATCH C++ HashAlgorithm enum!
    /// </summary>
    public enum HashAlgorithm
    {
        SHA256 = 0,
        SHA512 = 1,
        BLAKE3 = 2
    }

    /// <summary>
    /// VSS provider type - MUST MATCH C++ VssProviderType enum!
    /// </summary>
    public enum VssProviderType
    {
        System = 0,
        Software = 1,
        Hardware = 2
    }

    #endregion

    #region Security Structures

    /// <summary>
    /// Security options for migration - MUST MATCH C++ SecurityOptions struct!
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    public struct NativeSecurityOptions
    {
        // Encryption settings
        public int EnableEncryptionInt;
        public int GenerateRecoveryKeyInt;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string Password;
        
        // Integrity settings
        public int EnableIntegrityInt;
        public int VerifyAfterWriteInt;
        
        // Sanitization settings
        public int EnableSanitizationInt;
        public int ExcludeTempFilesInt;
        public int ExcludeBrowserCacheInt;
        public int ExcludeSensitiveDataInt;
        
        // Helper properties
        public bool EnableEncryption
        {
            get => EnableEncryptionInt != 0;
            set => EnableEncryptionInt = value ? 1 : 0;
        }
        
        public bool GenerateRecoveryKey
        {
            get => GenerateRecoveryKeyInt != 0;
            set => GenerateRecoveryKeyInt = value ? 1 : 0;
        }
        
        public bool EnableIntegrity
        {
            get => EnableIntegrityInt != 0;
            set => EnableIntegrityInt = value ? 1 : 0;
        }
        
        public bool VerifyAfterWrite
        {
            get => VerifyAfterWriteInt != 0;
            set => VerifyAfterWriteInt = value ? 1 : 0;
        }
        
        public bool EnableSanitization
        {
            get => EnableSanitizationInt != 0;
            set => EnableSanitizationInt = value ? 1 : 0;
        }
        
        public bool ExcludeTempFiles
        {
            get => ExcludeTempFilesInt != 0;
            set => ExcludeTempFilesInt = value ? 1 : 0;
        }
        
        public bool ExcludeBrowserCache
        {
            get => ExcludeBrowserCacheInt != 0;
            set => ExcludeBrowserCacheInt = value ? 1 : 0;
        }
        
        public bool ExcludeSensitiveData
        {
            get => ExcludeSensitiveDataInt != 0;
            set => ExcludeSensitiveDataInt = value ? 1 : 0;
        }
        
        /// <summary>
        /// Create default security options
        /// </summary>
        public static NativeSecurityOptions CreateDefault()
        {
            return new NativeSecurityOptions
            {
                EnableEncryptionInt = 0,
                GenerateRecoveryKeyInt = 0,
                Password = string.Empty,
                EnableIntegrityInt = 1,
                VerifyAfterWriteInt = 1,
                EnableSanitizationInt = 0,
                ExcludeTempFilesInt = 1,
                ExcludeBrowserCacheInt = 1,
                ExcludeSensitiveDataInt = 0
            };
        }
    }

    /// <summary>
    /// Secure archive result - MUST MATCH C++ SecureArchiveResult struct!
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    public struct NativeSecureArchiveResult
    {
        public int SuccessInt;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
        public string Message;
        
        public ulong InputBytes;
        public ulong OutputBytes;
        
        public int EncryptedInt;
        public int IntegrityVerifiedInt;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string RecoveryKey;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string ManifestPath;
        
        // Helper properties
        public bool Success => SuccessInt != 0;
        public bool Encrypted => EncryptedInt != 0;
        public bool IntegrityVerified => IntegrityVerifiedInt != 0;
        public bool HasRecoveryKey => !string.IsNullOrEmpty(RecoveryKey);
    }

    /// <summary>
    /// Integrity verification result - MUST MATCH C++ VerificationResult struct!
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    public struct NativeVerificationResult
    {
        public int SuccessInt;
        
        public ulong FilesVerified;
        public ulong FilesModified;
        public ulong FilesMissing;
        public ulong FilesAdded;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
        public string SummaryMessage;
        
        public bool Success => SuccessInt != 0;
        public bool HasChanges => FilesModified > 0 || FilesMissing > 0 || FilesAdded > 0;
    }

    /// <summary>
    /// VSS snapshot information - MUST MATCH C++ VssSnapshotInfo struct!
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    public struct NativeVssSnapshotInfo
    {
        public Guid SnapshotId;
        public Guid SnapshotSetId;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string OriginalVolumeName;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string SnapshotDeviceObject;
        
        public long CreationTimestamp;
        public VssProviderType ProviderType;
        
        public DateTime CreationTime => DateTime.FromFileTime(CreationTimestamp);
    }

    /// <summary>
    /// SDDL manifest entry - MUST MATCH C++ SddlEntry struct!
    /// </summary>
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    public struct NativeSddlEntry
    {
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string RelativePath;
        
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 2048)]
        public string Sddl;
        
        public int IsDirectoryInt;
        public uint Attributes;
        
        public bool IsDirectory => IsDirectoryInt != 0;
    }

    #endregion

    #region Native API Declarations

    /// <summary>
    /// Low-level P/Invoke declarations for Security modules
    /// </summary>
    internal static class SecurityNative
    {
        private const string DllName = "OpenWizz.dll";

        // =========================================================================
        // CryptoEngine Functions
        // =========================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern IntPtr Crypto_Create();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void Crypto_Destroy(IntPtr handle);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Crypto_Initialize(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string password,
            int generateRecoveryKey,
            [MarshalAs(UnmanagedType.LPWStr)] StringBuilder recoveryKeyOut,
            int recoveryKeyBufferSize);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Crypto_EncryptFile(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string inputPath,
            [MarshalAs(UnmanagedType.LPWStr)] string outputPath);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Crypto_DecryptFile(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string inputPath,
            [MarshalAs(UnmanagedType.LPWStr)] string outputPath);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Crypto_InitializeWithRecoveryKey(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string recoveryKey,
            [MarshalAs(UnmanagedType.LPWStr)] string headerPath);

        // =========================================================================
        // IntegrityVerifier Functions
        // =========================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern IntPtr Integrity_Create();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void Integrity_Destroy(IntPtr handle);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Integrity_GenerateManifest(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string rootPath,
            [MarshalAs(UnmanagedType.LPWStr)] string manifestPath);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Integrity_VerifyManifest(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string rootPath,
            [MarshalAs(UnmanagedType.LPWStr)] string manifestPath,
            out NativeVerificationResult result);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Integrity_ComputeFileHash(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string filePath,
            HashAlgorithm algorithm,
            [MarshalAs(UnmanagedType.LPWStr)] StringBuilder hashOut,
            int hashBufferSize);

        // =========================================================================
        // SanitizationFilter Functions
        // =========================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern IntPtr Sanitize_Create();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void Sanitize_Destroy(IntPtr handle);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void Sanitize_EnableCategories(IntPtr handle, FilterCategory categories);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Sanitize_ShouldExclude(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string path,
            int isDirectory);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Sanitize_AddCustomPattern(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string pattern);

        // =========================================================================
        // VssEnforcer Functions
        // =========================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern IntPtr Vss_Create();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern void Vss_Destroy(IntPtr handle);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int Vss_IsAvailable();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Vss_CreateSnapshot(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string volumePath,
            out NativeVssSnapshotInfo snapshotInfo);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        public static extern int Vss_DeleteSnapshot(IntPtr handle, ref Guid snapshotId);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Vss_GetSnapshotPath(
            IntPtr handle,
            [MarshalAs(UnmanagedType.LPWStr)] string originalPath,
            [MarshalAs(UnmanagedType.LPWStr)] StringBuilder snapshotPath,
            int bufferSize);

        // =========================================================================
        // SidTranslation Functions
        // =========================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Sid_TranslateAcl(
            [MarshalAs(UnmanagedType.LPWStr)] string path,
            [MarshalAs(UnmanagedType.LPWStr)] string sourceSid,
            [MarshalAs(UnmanagedType.LPWStr)] string targetSid);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Sid_GetFileSddl(
            [MarshalAs(UnmanagedType.LPWStr)] string path,
            [MarshalAs(UnmanagedType.LPWStr)] StringBuilder sddlOut,
            int bufferSize);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Sid_SetFileSddl(
            [MarshalAs(UnmanagedType.LPWStr)] string path,
            [MarshalAs(UnmanagedType.LPWStr)] string sddl);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Sid_ExportSddlManifest(
            [MarshalAs(UnmanagedType.LPWStr)] string rootPath,
            [MarshalAs(UnmanagedType.LPWStr)] string manifestPath);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Sid_RestoreSddlManifest(
            [MarshalAs(UnmanagedType.LPWStr)] string rootPath,
            [MarshalAs(UnmanagedType.LPWStr)] string manifestPath,
            [MarshalAs(UnmanagedType.LPWStr)] string sourceSid,
            [MarshalAs(UnmanagedType.LPWStr)] string targetSid);

        // =========================================================================
        // Secure Archive Functions (Compression + Security)
        // =========================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Archive_CreateSecure(
            [MarshalAs(UnmanagedType.LPWStr)] string sourcePath,
            [MarshalAs(UnmanagedType.LPWStr)] string archivePath,
            ref NativeSecurityOptions options,
            out NativeSecureArchiveResult result);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Archive_ExtractSecure(
            [MarshalAs(UnmanagedType.LPWStr)] string archivePath,
            [MarshalAs(UnmanagedType.LPWStr)] string destinationPath,
            [MarshalAs(UnmanagedType.LPWStr)] string passwordOrRecoveryKey,
            int isRecoveryKey,
            out NativeSecureArchiveResult result);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Archive_VerifyIntegrity(
            [MarshalAs(UnmanagedType.LPWStr)] string archivePath,
            out NativeSecureArchiveResult result);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Archive_IsEncrypted(
            [MarshalAs(UnmanagedType.LPWStr)] string archivePath);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        public static extern int Archive_HasRecoveryKey(
            [MarshalAs(UnmanagedType.LPWStr)] string archivePath);
    }

    #endregion

    #region Managed Wrappers

    /// <summary>
    /// Managed wrapper for CryptoEngine
    /// </summary>
    public sealed class ManagedCryptoEngine : IDisposable
    {
        private IntPtr _handle;
        private bool _disposed;

        public ManagedCryptoEngine()
        {
            _handle = SecurityNative.Crypto_Create();
            if (_handle == IntPtr.Zero)
                throw new InvalidOperationException("Failed to create CryptoEngine instance");
        }

        /// <summary>
        /// Initialize encryption with password
        /// </summary>
        /// <param name="password">User password</param>
        /// <param name="generateRecoveryKey">Whether to generate recovery key</param>
        /// <returns>Recovery key if generated, otherwise empty string</returns>
        public string Initialize(string password, bool generateRecoveryKey = false)
        {
            ThrowIfDisposed();
            var recoveryKey = new StringBuilder(128);
            
            if (SecurityNative.Crypto_Initialize(_handle, password, 
                generateRecoveryKey ? 1 : 0, recoveryKey, recoveryKey.Capacity) != 0)
            {
                return recoveryKey.ToString();
            }
            
            throw new InvalidOperationException("Failed to initialize encryption");
        }

        /// <summary>
        /// Initialize with recovery key (for decryption)
        /// </summary>
        public bool InitializeWithRecoveryKey(string recoveryKey, string headerPath)
        {
            ThrowIfDisposed();
            return SecurityNative.Crypto_InitializeWithRecoveryKey(_handle, recoveryKey, headerPath) != 0;
        }

        /// <summary>
        /// Encrypt a file
        /// </summary>
        public bool EncryptFile(string inputPath, string outputPath)
        {
            ThrowIfDisposed();
            return SecurityNative.Crypto_EncryptFile(_handle, inputPath, outputPath) != 0;
        }

        /// <summary>
        /// Decrypt a file
        /// </summary>
        public bool DecryptFile(string inputPath, string outputPath)
        {
            ThrowIfDisposed();
            return SecurityNative.Crypto_DecryptFile(_handle, inputPath, outputPath) != 0;
        }

        private void ThrowIfDisposed() => ObjectDisposedException.ThrowIf(_disposed, this);

        public void Dispose()
        {
            if (!_disposed)
            {
                if (_handle != IntPtr.Zero)
                {
                    SecurityNative.Crypto_Destroy(_handle);
                    _handle = IntPtr.Zero;
                }
                _disposed = true;
            }
            GC.SuppressFinalize(this);
        }

        ~ManagedCryptoEngine() => Dispose();
    }

    /// <summary>
    /// Managed wrapper for IntegrityVerifier
    /// </summary>
    public sealed class ManagedIntegrityVerifier : IDisposable
    {
        private IntPtr _handle;
        private bool _disposed;

        public ManagedIntegrityVerifier()
        {
            _handle = SecurityNative.Integrity_Create();
            if (_handle == IntPtr.Zero)
                throw new InvalidOperationException("Failed to create IntegrityVerifier instance");
        }

        /// <summary>
        /// Generate integrity manifest for a directory
        /// </summary>
        public bool GenerateManifest(string rootPath, string manifestPath)
        {
            ThrowIfDisposed();
            return SecurityNative.Integrity_GenerateManifest(_handle, rootPath, manifestPath) != 0;
        }

        /// <summary>
        /// Verify files against manifest
        /// </summary>
        public NativeVerificationResult VerifyManifest(string rootPath, string manifestPath)
        {
            ThrowIfDisposed();
            SecurityNative.Integrity_VerifyManifest(_handle, rootPath, manifestPath, out var result);
            return result;
        }

        /// <summary>
        /// Compute hash of a single file
        /// </summary>
        public string ComputeFileHash(string filePath, HashAlgorithm algorithm = HashAlgorithm.SHA256)
        {
            ThrowIfDisposed();
            var hash = new StringBuilder(128);
            if (SecurityNative.Integrity_ComputeFileHash(_handle, filePath, algorithm, hash, hash.Capacity) != 0)
                return hash.ToString();
            return string.Empty;
        }

        private void ThrowIfDisposed() => ObjectDisposedException.ThrowIf(_disposed, this);

        public void Dispose()
        {
            if (!_disposed)
            {
                if (_handle != IntPtr.Zero)
                {
                    SecurityNative.Integrity_Destroy(_handle);
                    _handle = IntPtr.Zero;
                }
                _disposed = true;
            }
            GC.SuppressFinalize(this);
        }

        ~ManagedIntegrityVerifier() => Dispose();
    }

    /// <summary>
    /// Managed wrapper for SanitizationFilter
    /// </summary>
    public sealed class ManagedSanitizationFilter : IDisposable
    {
        private IntPtr _handle;
        private bool _disposed;

        public ManagedSanitizationFilter()
        {
            _handle = SecurityNative.Sanitize_Create();
            if (_handle == IntPtr.Zero)
                throw new InvalidOperationException("Failed to create SanitizationFilter instance");
        }

        /// <summary>
        /// Enable filter categories
        /// </summary>
        public void EnableCategories(FilterCategory categories)
        {
            ThrowIfDisposed();
            SecurityNative.Sanitize_EnableCategories(_handle, categories);
        }

        /// <summary>
        /// Check if path should be excluded
        /// </summary>
        public bool ShouldExclude(string path, bool isDirectory = false)
        {
            ThrowIfDisposed();
            return SecurityNative.Sanitize_ShouldExclude(_handle, path, isDirectory ? 1 : 0) != 0;
        }

        /// <summary>
        /// Add custom exclusion pattern
        /// </summary>
        public bool AddCustomPattern(string pattern)
        {
            ThrowIfDisposed();
            return SecurityNative.Sanitize_AddCustomPattern(_handle, pattern) != 0;
        }

        private void ThrowIfDisposed() => ObjectDisposedException.ThrowIf(_disposed, this);

        public void Dispose()
        {
            if (!_disposed)
            {
                if (_handle != IntPtr.Zero)
                {
                    SecurityNative.Sanitize_Destroy(_handle);
                    _handle = IntPtr.Zero;
                }
                _disposed = true;
            }
            GC.SuppressFinalize(this);
        }

        ~ManagedSanitizationFilter() => Dispose();
    }

    /// <summary>
    /// Managed wrapper for VssEnforcer
    /// </summary>
    public sealed class ManagedVssEnforcer : IDisposable
    {
        private IntPtr _handle;
        private bool _disposed;
        private Guid _currentSnapshotId;

        public ManagedVssEnforcer()
        {
            _handle = SecurityNative.Vss_Create();
            if (_handle == IntPtr.Zero)
                throw new InvalidOperationException("Failed to create VssEnforcer instance");
        }

        /// <summary>
        /// Check if VSS is available on this system
        /// </summary>
        public static bool IsAvailable => SecurityNative.Vss_IsAvailable() != 0;

        /// <summary>
        /// Create a VSS snapshot for a volume
        /// </summary>
        public NativeVssSnapshotInfo CreateSnapshot(string volumePath)
        {
            ThrowIfDisposed();
            if (SecurityNative.Vss_CreateSnapshot(_handle, volumePath, out var info) != 0)
            {
                _currentSnapshotId = info.SnapshotId;
                return info;
            }
            throw new InvalidOperationException($"Failed to create VSS snapshot for {volumePath}");
        }

        /// <summary>
        /// Delete a VSS snapshot
        /// </summary>
        public bool DeleteSnapshot(Guid snapshotId)
        {
            ThrowIfDisposed();
            return SecurityNative.Vss_DeleteSnapshot(_handle, ref snapshotId) != 0;
        }

        /// <summary>
        /// Delete current snapshot
        /// </summary>
        public bool DeleteCurrentSnapshot()
        {
            if (_currentSnapshotId == Guid.Empty) return true;
            return DeleteSnapshot(_currentSnapshotId);
        }

        /// <summary>
        /// Get snapshot path for an original path
        /// </summary>
        public string GetSnapshotPath(string originalPath)
        {
            ThrowIfDisposed();
            var snapshotPath = new StringBuilder(260);
            if (SecurityNative.Vss_GetSnapshotPath(_handle, originalPath, snapshotPath, snapshotPath.Capacity) != 0)
                return snapshotPath.ToString();
            return string.Empty;
        }

        private void ThrowIfDisposed() => ObjectDisposedException.ThrowIf(_disposed, this);

        public void Dispose()
        {
            if (!_disposed)
            {
                // Clean up any active snapshot
                if (_currentSnapshotId != Guid.Empty)
                {
                    try { DeleteSnapshot(_currentSnapshotId); } catch { }
                    _currentSnapshotId = Guid.Empty;
                }

                if (_handle != IntPtr.Zero)
                {
                    SecurityNative.Vss_Destroy(_handle);
                    _handle = IntPtr.Zero;
                }
                _disposed = true;
            }
            GC.SuppressFinalize(this);
        }

        ~ManagedVssEnforcer() => Dispose();
    }

    /// <summary>
    /// Static helper for SID translation operations
    /// </summary>
    public static class SidTranslationHelper
    {
        /// <summary>
        /// Get SDDL for a file or directory
        /// </summary>
        public static string GetFileSddl(string path)
        {
            var sddl = new StringBuilder(2048);
            if (SecurityNative.Sid_GetFileSddl(path, sddl, sddl.Capacity) != 0)
                return sddl.ToString();
            return string.Empty;
        }

        /// <summary>
        /// Set SDDL for a file or directory
        /// </summary>
        public static bool SetFileSddl(string path, string sddl)
        {
            return SecurityNative.Sid_SetFileSddl(path, sddl) != 0;
        }

        /// <summary>
        /// Translate ACL from source SID to target SID
        /// </summary>
        public static bool TranslateAcl(string path, string sourceSid, string targetSid)
        {
            return SecurityNative.Sid_TranslateAcl(path, sourceSid, targetSid) != 0;
        }

        /// <summary>
        /// Export SDDL manifest for a directory tree
        /// </summary>
        public static bool ExportSddlManifest(string rootPath, string manifestPath)
        {
            return SecurityNative.Sid_ExportSddlManifest(rootPath, manifestPath) != 0;
        }

        /// <summary>
        /// Restore SDDL from manifest with SID translation
        /// </summary>
        public static bool RestoreSddlManifest(string rootPath, string manifestPath, 
            string sourceSid, string targetSid)
        {
            return SecurityNative.Sid_RestoreSddlManifest(rootPath, manifestPath, sourceSid, targetSid) != 0;
        }
    }

    /// <summary>
    /// Static helper for secure archive operations
    /// </summary>
    public static class SecureArchiveHelper
    {
        /// <summary>
        /// Create a secure archive with encryption and integrity
        /// </summary>
        public static NativeSecureArchiveResult CreateSecureArchive(
            string sourcePath, 
            string archivePath,
            NativeSecurityOptions options)
        {
            SecurityNative.Archive_CreateSecure(sourcePath, archivePath, ref options, out var result);
            return result;
        }

        /// <summary>
        /// Extract a secure archive
        /// </summary>
        public static NativeSecureArchiveResult ExtractSecureArchive(
            string archivePath,
            string destinationPath,
            string passwordOrRecoveryKey,
            bool isRecoveryKey = false)
        {
            SecurityNative.Archive_ExtractSecure(archivePath, destinationPath, 
                passwordOrRecoveryKey, isRecoveryKey ? 1 : 0, out var result);
            return result;
        }

        /// <summary>
        /// Verify archive integrity
        /// </summary>
        public static NativeSecureArchiveResult VerifyArchiveIntegrity(string archivePath)
        {
            SecurityNative.Archive_VerifyIntegrity(archivePath, out var result);
            return result;
        }

        /// <summary>
        /// Check if archive is encrypted
        /// </summary>
        public static bool IsArchiveEncrypted(string archivePath)
        {
            return SecurityNative.Archive_IsEncrypted(archivePath) != 0;
        }

        /// <summary>
        /// Check if archive has recovery key
        /// </summary>
        public static bool HasRecoveryKey(string archivePath)
        {
            return SecurityNative.Archive_HasRecoveryKey(archivePath) != 0;
        }
    }

    #endregion
}

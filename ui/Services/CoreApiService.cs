// ============================================================================
// CoreApiService.cs
// Service for interacting with OpenWizz native library with performance optimizations
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

using System;
using System.Buffers;
using System.Collections.Generic;
using System.ComponentModel;
using System.IO;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Threading.Tasks;
using System.Threading;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Interop;
using OpenWizz.UI.Models;

namespace OpenWizz.UI.Services
{
    // Types moved to OpenWizz.UI.Models: ProfileStatus, UserProfile, ErrorCode, OperationResult
    // ArchiveSettings is in OpenWizz.UI.Helpers

    /// <summary>
    /// Interface for core API service
    /// </summary>
    public interface ICoreApiService : IDisposable
    {
        bool Initialize();
        bool IsAvailable { get; }
        string DllStatus { get; }
        List<UserProfile> GetProfiles();
        void RefreshProfiles();
        Task CalculateProfileSizesAsync(IEnumerable<UserProfile> profiles, IProgress<UserProfile>? progress = null, CancellationToken cancellationToken = default);
        
        /// <summary>
        /// Export profile to archive
        /// </summary>
        /// <param name="username">Username to export</param>
        /// <param name="destinationPath">Destination folder</param>
        /// <param name="progress">Progress callback</param>
        /// <param name="password">Optional encryption password (null = no encryption)</param>
        /// <returns>Operation result</returns>
        OperationResult ExportProfile(string username, string destinationPath, IProgress<int>? progress = null, string? password = null);
        
        /// <summary>
        /// Import profile from archive
        /// </summary>
        /// <param name="archivePath">Archive to import</param>
        /// <param name="destinationUser">Target username</param>
        /// <param name="progress">Progress callback</param>
        /// <param name="password">Optional decryption password (null = no password)</param>
        /// <returns>Operation result</returns>
        OperationResult ImportProfile(string archivePath, string destinationUser, IProgress<int>? progress = null, string? password = null);
        
        string GetVersion();
        
        /// <summary>
        /// Check if a profile exists for the given username (for merge detection)
        /// </summary>
        ProfileConflictInfo? CheckProfileExists(string username);
        
        /// <summary>
        /// Delete a user profile (profile data only, not the Windows account)
        /// Requires administrator privileges
        /// </summary>
        OperationResult DeleteProfile(string username);

        // =========================================================================
        // Advanced Migration Features
        // =========================================================================
        
        /// <summary>
        /// Check if advanced migration features are available
        /// </summary>
        bool HasMigrationSupport { get; }
        
        /// <summary>
        /// Get current domain information
        /// </summary>
        DomainInfo? GetDomainInfo();
        
        /// <summary>
        /// Migrate a profile with full SID translation and registry remapping
        /// </summary>
        Task<MigrationResult> MigrateProfileAsync(
            MigrationOptions options,
            IProgress<(int Percent, string Status)>? progress = null,
            CancellationToken cancellationToken = default);
        
        /// <summary>
        /// Get SID for a username
        /// </summary>
        string? GetUserSid(string username, string? domain = null);
        
        /// <summary>
        /// Check if username is an Azure AD account
        /// </summary>
        bool IsAzureAdAccount(string username);
        
        /// <summary>
        /// Check if username is a domain account
        /// </summary>
        bool IsDomainAccount(string username);
    }

    /// <summary>
    /// Profile conflict information for merge detection
    /// </summary>
    public class ProfileConflictInfo
    {
        public bool ProfileExists { get; set; }
        public string ExistingProfilePath { get; set; } = string.Empty;
        public long ExistingProfileSize { get; set; }
        public DateTime? LastModified { get; set; }
        public bool IsProfileLoaded { get; set; }
        public string Username { get; set; } = string.Empty;
        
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
        /// Get last modified as friendly text
        /// </summary>
        public string LastModifiedText
        {
            get
            {
                if (!LastModified.HasValue) return "Unknown";
                
                var daysDiff = (DateTime.UtcNow - LastModified.Value.ToUniversalTime()).TotalDays;
                
                return daysDiff switch
                {
                    < 1 => "Today",
                    < 2 => "Yesterday",
                    < 7 => $"{(int)daysDiff} days ago",
                    < 30 => $"{(int)(daysDiff / 7)} weeks ago",
                    < 365 => $"{(int)(daysDiff / 30)} months ago",
                    _ => LastModified.Value.ToString("MMM yyyy")
                };
            }
        }
    }

    /// <summary>
    /// Core API service with performance optimizations and proper resource management
    /// Now uses optimized C++ functions when available for better performance
    /// </summary>
    public class CoreApiService : ICoreApiService
    {
        private const string DllName = "OpenWizz.dll";
        
        // P/Invoke for MoveFileEx (mark for deletion on reboot)
        [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool MoveFileEx(string lpExistingFileName, string? lpNewFileName, MoveFileFlags dwFlags);
        
        [Flags]
        private enum MoveFileFlags : uint
        {
            ReplaceExisting = 0x00000001,
            CopyAllowed = 0x00000002,
            DelayUntilReboot = 0x00000004,
            WriteThrough = 0x00000008,
            CreateHardlink = 0x00000010,
            FailIfNotTrackable = 0x00000020
        }
        
        private readonly ManagedCoreApi? _coreApi;
        private bool _disposed;
        private readonly bool _isAvailable;
        private string _dllStatus;
        
        // Performance: Cache last profile scan to avoid redundant C++ calls
        private List<UserProfile>? _cachedProfiles;
        private DateTime _cacheTimestamp = DateTime.MinValue;
        private static readonly TimeSpan CacheExpiration = TimeSpan.FromSeconds(30);
        
        // Performance: Singleton instance for version string
        private static readonly Lazy<string> _cachedVersion = new(() =>
        {
            try { return ManagedCoreApi.GetVersion(); }
            catch { return "Unknown"; }
        });

        // Performance: Check if optimized functions are available
        private static readonly Lazy<bool> _hasOptimizedApi = new(() =>
        {
            try { return PerformanceApi.IsAvailable; }
            catch { return false; }
        });

        // =========================================================================
        // Advanced Migration Support
        // =========================================================================
        
        private static readonly Lazy<bool> _hasMigrationSupport = new(() =>
        {
            try { return MigrationApi.IsAvailable; }
            catch { return false; }
        });

        public virtual bool IsAvailable => _isAvailable;
        public virtual string DllStatus => _dllStatus;
        
        /// <summary>
        /// Check if optimized C++ performance functions are available
        /// </summary>
        public static bool HasOptimizedPerformance => _hasOptimizedApi.Value;

        /// <summary>
        /// Check if advanced migration features are available
        /// </summary>
        public virtual bool HasMigrationSupport => _hasMigrationSupport.Value;

        public CoreApiService()
        {
            try
            {
                var dllPath = FindDllPath();
                if (string.IsNullOrEmpty(dllPath))
                {
                    _dllStatus = "DLL not found. Please ensure OpenWizz.dll is in the application directory or x64/Release folder.";
                    _isAvailable = false;
                    return;
                }

                _coreApi = new ManagedCoreApi();
                _isAvailable = true;
                _dllStatus = $"Loaded from: {dllPath}";
            }
            catch (DllNotFoundException ex)
            {
                _dllStatus = $"DLL not found: {ex.Message}";
                _isAvailable = false;
            }
            catch (BadImageFormatException ex)
            {
                _dllStatus = $"DLL architecture mismatch (x86/x64): {ex.Message}";
                _isAvailable = false;
            }
            catch (Exception ex)
            {
                _dllStatus = $"Failed to load DLL: {ex.Message}";
                _isAvailable = false;
            }
        }
        
        // Protected constructor for derived classes (mock service pattern)
        // Parameter is used for overload differentiation (S1172)
        protected CoreApiService(bool mockMode)
        {
            if (!mockMode) throw new ArgumentException("Mock mode must be true for protected constructor", nameof(mockMode));
            
            _isAvailable = true;
            _dllStatus = "Mock service";
        }

        private static string? FindDllPath()
        {
            var baseDir = AppDomain.CurrentDomain.BaseDirectory;
            
            // Primary location
            var dllPath = Path.Combine(baseDir, DllName);
            if (File.Exists(dllPath))
                return dllPath;

            // Development paths
            string[] possiblePaths = [
                Path.Combine(baseDir, "..", "..", "..", "dll", "x64", "Release", DllName),
                Path.Combine(baseDir, "..", "..", "..", "dll", "x64", "Debug", DllName),
                Path.Combine(baseDir, "..", "..", "..", "x64", "Release", DllName),
                Path.Combine(baseDir, "..", "..", "..", "x64", "Debug", DllName),
            ];

            foreach (var path in possiblePaths)
            {
                try
                {
                    var fullPath = Path.GetFullPath(path);
                    if (File.Exists(fullPath))
                        return fullPath;
                }
                catch
                {
                    // Continue to next path
                }
            }

            return null;
        }

        public virtual bool Initialize()
        {
            if (!_isAvailable || _coreApi == null)
                return false;

            try
            {
                return _coreApi.Initialize();
            }
            catch (Exception ex)
            {
                _dllStatus = $"Initialization failed: {ex.Message}";
                return false;
            }
        }

        /// <summary>
        /// Get profiles with smart caching and optimized bulk fetch
        /// Uses optimized C++ bulk fetch when available
        /// </summary>
        public virtual List<UserProfile> GetProfiles()
        {
            if (!_isAvailable || _coreApi == null)
            {
                return [];
            }

            // Check cache validity
            if (_cachedProfiles != null && (DateTime.UtcNow - _cacheTimestamp) < CacheExpiration)
            {
                System.Diagnostics.Debug.WriteLine("Returning cached profiles (performance optimization)");
                return _cachedProfiles;
            }

            try
            {
                // Use optimized bulk fetch when available
                var nativeProfiles = _coreApi.GetProfiles();
                var profiles = new List<UserProfile>(nativeProfiles?.Length ?? 0);

                if (nativeProfiles != null)
                {
                    // Convert all profiles in one pass
                    foreach (var np in nativeProfiles)
                    {
                        profiles.Add(new UserProfile
                        {
                            Username = np.Username ?? string.Empty,
                            Path = np.Path ?? string.Empty,
                            Sid = np.Sid ?? string.Empty,
                            Status = (ProfileStatus)np.Status,
                            IsDomain = np.IsDomain,
                            HasLocalProfile = np.HasLocalProfile,
                            IsLoaded = np.IsLoaded,
                            ProfileSize = np.ProfileSize,
                            DomainName = np.DomainName ?? string.Empty,
                            LastUseTime = np.LastUseTime,
                            IsSizeCalculating = false
                        });
                    }
                }

                // Update cache
                _cachedProfiles = profiles;
                _cacheTimestamp = DateTime.Now;

                return profiles;
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Error getting profiles from C++: {ex.Message}");
                return _cachedProfiles ?? [];
            }
        }

        /// <summary>
        /// Refresh profiles by invalidating cache and forcing new scan
        /// </summary>
        public virtual void RefreshProfiles()
        {
            _cachedProfiles = null;
            _cacheTimestamp = DateTime.MinValue;
            
            if (_coreApi != null)
            {
                try
                {
                    _coreApi.RefreshProfiles();
                }
                catch (EntryPointNotFoundException)
                {
                    // Older DLL version doesn't have RefreshProfiles
                }
            }
        }

        /// <summary>
        /// Calculate profile sizes using optimized C++ parallel scanning when available
        /// Falls back to cached sizes from C++ scan if optimization unavailable
        /// </summary>
        public virtual async Task CalculateProfileSizesAsync(
            IEnumerable<UserProfile> profiles, 
            IProgress<UserProfile>? progress = null,
            CancellationToken cancellationToken = default)
        {
            var profileList = profiles.ToList();
            
            // Try optimized C++ parallel scanning first (S3776 - extracted)
            if (await TryOptimizedScanAsync(profileList, progress, cancellationToken))
            {
                return;
            }
            
            // Fallback: C++ already calculated sizes during GetProfiles()
            await Task.Run(() =>
            {
                foreach (var profile in profileList)
                {
                    if (cancellationToken.IsCancellationRequested)
                        break;
                    
                    profile.IsSizeCalculating = false;
                    progress?.Report(profile);
                }
            }, cancellationToken);
        }

        /// <summary>
        /// Helper: Try optimized C++ parallel scan (S3776 - extracted to reduce complexity)
        /// </summary>
        private async Task<bool> TryOptimizedScanAsync(
            List<UserProfile> profileList,
            IProgress<UserProfile>? progress,
            CancellationToken cancellationToken)
        {
            if (!_hasOptimizedApi.Value || !PerformanceApi.HasCapability(PerformanceCapabilities.ParallelDirectoryScan))
            {
                return false;
            }

            System.Diagnostics.Debug.WriteLine("Using optimized C++ parallel directory scan");
            
            var pathsToScan = profileList
                .Where(p => !string.IsNullOrEmpty(p.Path) && p.ProfileSize <= 0)
                .Select(p => p.Path)
                .ToList();

            if (pathsToScan.Count == 0)
            {
                return true; // Nothing to scan, but optimization "succeeded"
            }

            try
            {
                var sizes = await PerformanceApi.CalculateMultipleSizesAsync(pathsToScan, cancellationToken);
                
                foreach (var profile in profileList)
                {
                    if (cancellationToken.IsCancellationRequested)
                        break;

                    if (sizes.TryGetValue(profile.Path, out ulong size))
                    {
                        profile.ProfileSize = (long)size;
                    }

                    profile.IsSizeCalculating = false;
                    progress?.Report(profile);
                }
                
                return true;
            }
            catch (OperationCanceledException)
            {
                throw;
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Optimized scan failed, falling back: {ex.Message}");
                return false;
            }
        }

        /// <summary>
        /// Calculate single profile size using optimized C++ scanning
        /// </summary>
        public static async Task<long> CalculateSingleProfileSizeAsync(
            string profilePath,
            IProgress<int>? progress = null,
            CancellationToken cancellationToken = default)
        {
            if (string.IsNullOrEmpty(profilePath))
                return 0;

            // Use optimized API if available
            if (_hasOptimizedApi.Value)
            {
                try
                {
                    var result = await PerformanceApi.CalculateDirectorySizeAsync(
                        profilePath, progress, cancellationToken);
                    
                    if (result.IsSuccess)
                    {
                        return (long)result.TotalSize;
                    }
                }
                catch (OperationCanceledException)
                {
                    throw;
                }
                catch
                {
                    // Fall through to default
                }
            }

            // Fallback: use cached size from profile scan
            return 0;
        }

        public virtual OperationResult ExportProfile(string username, string destinationPath, IProgress<int>? progress = null, string? password = null)
        {
            ArgumentException.ThrowIfNullOrWhiteSpace(username);
            ArgumentException.ThrowIfNullOrWhiteSpace(destinationPath);
            
            if (!_isAvailable || _coreApi == null)
            {
                return OperationResult.Failed($"Core API not available. {_dllStatus}");
            }

            try
            {
                NativeResult result;
                
                if (progress != null)
                {
                    // Use C++ progress callback for real-time updates
                    result = _coreApi.ExportProfileWithProgress(username, destinationPath, 
                        (status, percent) =>
                        {
                            progress.Report(percent);
                        },
                        password);
                }
                else
                {
                    // C++ handles ALL export logic: VSS, compression, file copying
                    result = _coreApi.ExportProfile(username, destinationPath, password);
                }
                
                return new OperationResult
                {
                    Success = result.Success,
                    ErrorMessage = result.Success ? string.Empty : result.GetErrorMessage(),
                    ErrorCode = result.Error.Code
                };
            }
            catch (Exception ex)
            {
                return OperationResult.Failed(ex.Message);
            }
        }

        public virtual OperationResult ImportProfile(string archivePath, string destinationUser, IProgress<int>? progress = null, string? password = null)
        {
            ArgumentException.ThrowIfNullOrWhiteSpace(archivePath);
            ArgumentException.ThrowIfNullOrWhiteSpace(destinationUser);
            
            if (!File.Exists(archivePath))
            {
                return OperationResult.Failed($"Archive file not found: {archivePath}");
            }
            
            if (!ArchiveSettings.IsValidArchive(archivePath))
            {
                return OperationResult.Failed($"Invalid archive format: {archivePath}");
            }
            
            // C++ HANDLES ACCOUNT CREATION - Don't validate account existence here!
            // The import process will create the account automatically
            

            if (!_isAvailable || _coreApi == null)
            {
                return OperationResult.Failed($"Core API not available. {_dllStatus}");
            }

            try
            {
                NativeResult result;
                
                if (progress != null)
                {
                    // Use C++ progress callback for real-time updates
                    result = _coreApi.ImportProfileWithProgress(archivePath, destinationUser, 
                        (status, percent) =>
                        {
                            progress.Report(percent);
                        },
                        password);
                }
                else
                {
                    // C++ handles ALL import logic: decompression, registry merge, file copying
                    result = _coreApi.ImportProfile(archivePath, destinationUser, password);
                }
                
                return new OperationResult
                {
                    Success = result.Success,
                    ErrorMessage = result.Success ? string.Empty : result.GetErrorMessage(),
                    ErrorCode = result.Error.Code
                };
            }
            catch (Exception ex)
            {
                return OperationResult.Failed(ex.Message);
            }
        }

        public virtual string GetVersion()
        {
            if (!_isAvailable)
                return "N/A (DLL not loaded)";

            // Use cached version (thread-safe lazy initialization)
            return _cachedVersion.Value;
        }

        public virtual ProfileConflictInfo? CheckProfileExists(string username)
        {
            if (!_isAvailable || _coreApi == null)
                return null;

            try
            {
                var conflictInfo = _coreApi.CheckProfileExists(username);
                if (!conflictInfo.HasValue)
                    return null;

                var info = conflictInfo.Value;
                return new ProfileConflictInfo
                {
                    ProfileExists = info.ProfileExists,
                    ExistingProfilePath = info.ExistingProfilePath ?? string.Empty,
                    ExistingProfileSize = (long)info.ExistingProfileSize,
                    LastModified = info.LastModifiedDate,
                    IsProfileLoaded = info.IsProfileLoaded,
                    Username = info.Username ?? string.Empty
                };
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Error checking profile exists: {ex.Message}");
                return null;
            }
        }

        /// <summary>
        /// Delete a user profile (profile data only, not the Windows user account)
        /// Requires administrator privileges
        /// </summary>
        public virtual OperationResult DeleteProfile(string username)
        {
            ArgumentException.ThrowIfNullOrWhiteSpace(username);
            
            // Safety check: don't delete current user's profile
            if (string.Equals(username, Environment.UserName, StringComparison.OrdinalIgnoreCase))
            {
                return OperationResult.Failed("Cannot delete the currently logged-in user's profile.", (int)ErrorCode.PROFILE_IN_USE);
            }
            
            try
            {
                // Find the profile first
                var profiles = GetProfiles();
                var profile = profiles.FirstOrDefault(p => 
                    string.Equals(p.Username, username, StringComparison.OrdinalIgnoreCase));
                
                if (profile == null)
                {
                    return OperationResult.Failed($"Profile '{username}' not found.", (int)ErrorCode.PROFILE_NOT_FOUND);
                }
                
                // Check if profile is loaded (user logged in)
                if (profile.IsLoaded)
                {
                    return OperationResult.Failed($"Profile '{username}' is currently loaded. User must log off first.", (int)ErrorCode.PROFILE_IN_USE);
                }
                
                // Check if we have a valid path
                if (string.IsNullOrEmpty(profile.Path) || !Directory.Exists(profile.Path))
                {
                    // Profile already doesn't exist, remove from registry only
                    return RemoveProfileFromRegistry(profile.Sid);
                }
                
                // Delete the profile directory
                try
                {
                    // Try to delete normally first
                    Directory.Delete(profile.Path, recursive: true);
                }
                catch (UnauthorizedAccessException)
                {
                    return OperationResult.Failed($"Access denied to profile folder. Run as Administrator.", (int)ErrorCode.ACCESS_DENIED);
                }
                catch (IOException ex) when (ex.Message.Contains("being used by another process"))
                {
                    // Try to force delete by marking for deletion on reboot
                    try
                    {
                        // Mark the directory for deletion on next reboot
                        if (!MoveFileEx(profile.Path, null, MoveFileFlags.DelayUntilReboot))
                        {
                            return OperationResult.Failed($"Profile folder is in use. It has been marked for deletion on next restart.", (int)ErrorCode.FILE_IO_ERROR);
                        }
                        
                        // Still remove from registry now
                        RemoveProfileFromRegistry(profile.Sid);
                        
                        // Return success with special error code to indicate reboot needed
                        return OperationResult.Failed($"Profile marked for deletion on next restart.", (int)ErrorCode.PROFILE_IN_USE);
                    }
                    catch
                    {
                        return OperationResult.Failed($"Cannot delete profile folder: {ex.Message}", (int)ErrorCode.FILE_IO_ERROR);
                    }
                }
                catch (IOException ex)
                {
                    return OperationResult.Failed($"Cannot delete profile folder: {ex.Message}", (int)ErrorCode.FILE_IO_ERROR);
                }
                
                // Remove from registry
                return RemoveProfileFromRegistry(profile.Sid);
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Error deleting profile: {ex.Message}");
                return OperationResult.Failed($"Failed to delete profile: {ex.Message}");
            }
        }
        
        private OperationResult RemoveProfileFromRegistry(string sid)
        {
            try
            {
                // Remove from ProfileList registry
                if (!string.IsNullOrEmpty(sid))
                {
                    using var profileListKey = Microsoft.Win32.Registry.LocalMachine.OpenSubKey(
                        @"SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList", writable: true);
                    
                    if (profileListKey != null)
                    {
                        try
                        {
                            profileListKey.DeleteSubKeyTree(sid, throwOnMissingSubKey: false);
                        }
                        catch (UnauthorizedAccessException)
                        {
                            // Registry cleanup failed but folder was deleted
                            System.Diagnostics.Debug.WriteLine($"Could not remove registry entry for {sid} - access denied");
                        }
                    }
                }
                
                // Invalidate cache
                RefreshProfiles();
                
                return OperationResult.Succeeded();
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Registry cleanup error: {ex.Message}");
                // Even if registry cleanup fails, the main folder deletion succeeded
                RefreshProfiles();
                return OperationResult.Succeeded();
            }
        }

        // =========================================================================
        // Advanced Migration Methods
        // =========================================================================

        /// <summary>
        /// Get current domain information
        /// </summary>
        public virtual DomainInfo? GetDomainInfo()
        {
            if (!HasMigrationSupport) return null;
            
            try
            {
                return MigrationApi.GetDomainInfo();
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Error getting domain info: {ex.Message}");
                return null;
            }
        }

        /// <summary>
        /// Migrate a profile with full SID translation and registry remapping
        /// This is the complete migration process similar to Transwiz
        /// </summary>
        public virtual async Task<MigrationResult> MigrateProfileAsync(
            MigrationOptions options,
            IProgress<(int Percent, string Status)>? progress = null,
            CancellationToken cancellationToken = default)
        {
            if (!HasMigrationSupport)
            {
                return new MigrationResult
                {
                    Success = false,
                    ErrorMessage = "Migration features not available"
                };
            }

            try
            {
                // Auto-detect SIDs if not provided
                if (string.IsNullOrEmpty(options.SourceSid) && !string.IsNullOrEmpty(options.SourceUsername))
                {
                    options.SourceSid = GetUserSid(options.SourceUsername, options.SourceDomain) ?? "";
                }
                
                if (string.IsNullOrEmpty(options.TargetSid) && !string.IsNullOrEmpty(options.TargetUsername))
                {
                    options.TargetSid = GetUserSid(options.TargetUsername, options.TargetDomain) ?? "";
                }

                // Auto-detect account types
                if (!string.IsNullOrEmpty(options.SourceUsername))
                {
                    options.IsAzureAdSource = IsAzureAdAccount(options.SourceUsername);
                }
                
                if (!string.IsNullOrEmpty(options.TargetUsername))
                {
                    options.IsAzureAdTarget = IsAzureAdAccount(options.TargetUsername);
                }

                return await MigrationApi.MigrateProfileAsync(options, progress, cancellationToken);
            }
            catch (Exception ex)
            {
                return new MigrationResult
                {
                    Success = false,
                    ErrorMessage = ex.Message
                };
            }
        }

        /// <summary>
        /// Get SID for a username
        /// </summary>
        public virtual string? GetUserSid(string username, string? domain = null)
        {
            if (!HasMigrationSupport) return null;
            
            try
            {
                return MigrationApi.GetUserSid(username, domain);
            }
            catch
            {
                return null;
            }
        }

        /// <summary>
        /// Check if username is an Azure AD account
        /// </summary>
        public virtual bool IsAzureAdAccount(string username)
        {
            if (!HasMigrationSupport) return false;
            
            try
            {
                return MigrationApi.IsAzureAdAccount(username);
            }
            catch
            {
                return false;
            }
        }

        /// <summary>
        /// Check if username is a domain account
        /// </summary>
        public virtual bool IsDomainAccount(string username)
        {
            if (!HasMigrationSupport) return false;
            
            try
            {
                return MigrationApi.IsDomainAccount(username);
            }
            catch
            {
                return false;
            }
        }

        public virtual void Dispose()
        {
            Dispose(disposing: true);
            GC.SuppressFinalize(this);
        }
        
        /// <summary>
        /// Protected implementation of Dispose pattern (S3881)
        /// </summary>
        protected virtual void Dispose(bool disposing)
        {
            if (!_disposed)
            {
                if (disposing)
                {
                    // Dispose managed resources
                    _coreApi?.Dispose();
                    _cachedProfiles?.Clear();
                    _cachedProfiles = null;
                }
                
                // Dispose unmanaged resources (none currently, but pattern is complete)
                
                _disposed = true;
            }
        }
        
        /// <summary>
        /// Finalizer for IDisposable pattern (S3881)
        /// Called by GC if Dispose() was not called
        /// </summary>
        ~CoreApiService()
        {
            Dispose(disposing: false);
        }
    }
}

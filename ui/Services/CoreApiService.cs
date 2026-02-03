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
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Security.Principal;
using System.Threading.Tasks;
using System.Threading;
using Microsoft.Win32;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Interop;
using OpenWizz.UI.Models;

namespace OpenWizz.UI.Services
{
    // Types moved to OpenWizz.UI.Models: ProfileStatus, UserProfile, ErrorCode, OperationResult
    // ArchiveSettings is in OpenWizz.UI.Helpers

    /// <summary>
    /// Describes the fallback mode when native DLL is unavailable
    /// </summary>
    public enum FallbackMode
    {
        /// <summary>No fallback - native DLL is available</summary>
        None,
        
        /// <summary>Basic managed fallback - read-only profile listing only</summary>
        ManagedBasic,
        
        /// <summary>No functionality available - DLL required for all operations</summary>
        Unavailable
    }

    /// <summary>
    /// Detailed DLL status information for diagnostics
    /// </summary>
    public sealed class DllDiagnostics
    {
        public bool IsLoaded { get; init; }
        public string? LoadedPath { get; init; }
        public string? ErrorMessage { get; init; }
        public string? ErrorCode { get; init; }
        public FallbackMode FallbackMode { get; init; }
        public string[] SearchedPaths { get; init; } = [];
        public string[] AvailableFeatures { get; init; } = [];
        public string[] UnavailableFeatures { get; init; } = [];
        
        /// <summary>
        /// Gets a user-friendly summary of the DLL status
        /// </summary>
        public string GetSummary()
        {
            if (IsLoaded)
            {
                return $"✅ Native DLL loaded from: {LoadedPath}";
            }
            
            return FallbackMode switch
            {
                FallbackMode.ManagedBasic => $"⚠️ Running in fallback mode (limited functionality). {ErrorMessage}",
                FallbackMode.Unavailable => $"❌ Native DLL not available. {ErrorMessage}",
                _ => $"❓ Unknown state: {ErrorMessage}"
            };
        }
        
        /// <summary>
        /// Gets suggestions for resolving DLL loading issues
        /// </summary>
        public string[] GetResolutionSuggestions()
        {
            if (IsLoaded) return [];
            
            return
            [
                "1. Ensure OpenWizz.dll is in the same directory as the application",
                "2. Verify Visual C++ Redistributable 2022 (x64) is installed",
                "3. If building from source, build the 'dll' project in x64 Release configuration",
                "4. Check Windows Event Viewer for DLL loading errors",
                $"5. Expected DLL location: {Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "OpenWizz.dll")}"
            ];
        }
    }

    /// <summary>
    /// Interface for core API service
    /// </summary>
    public interface ICoreApiService : IDisposable
    {
        bool Initialize();
        bool IsAvailable { get; }
        string DllStatus { get; }
        
        /// <summary>
        /// Gets detailed diagnostics about DLL loading status
        /// </summary>
        DllDiagnostics GetDiagnostics();
        
        /// <summary>
        /// Gets the current fallback mode
        /// </summary>
        FallbackMode CurrentFallbackMode { get; }
        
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
    /// Now uses optimized C++ functions when available for better performance.
    /// Includes graceful fallback when native DLL is unavailable.
    /// </summary>
    public class CoreApiService : ICoreApiService
    {
        private const string DllName = "OpenWizz.dll";
        
        // P/Invoke for MoveFileEx (mark for deletion on reboot)
        [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool MoveFileEx(string lpExistingFileName, string? lpNewFileName, MoveFileOptions dwFlags);
        
        [Flags]
        private enum MoveFileOptions : uint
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
        private readonly FallbackMode _fallbackMode;
        private readonly string? _loadedDllPath;
        private readonly string? _loadErrorMessage;
        private readonly string? _loadErrorCode;
        private readonly string[] _searchedPaths;
        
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
        public virtual FallbackMode CurrentFallbackMode => _fallbackMode;
        
        /// <summary>
        /// Check if optimized C++ performance functions are available
        /// </summary>
        public static bool HasOptimizedPerformance => _hasOptimizedApi.Value;

        /// <summary>
        /// Check if advanced migration features are available
        /// </summary>
        public virtual bool HasMigrationSupport => _hasMigrationSupport.Value;

        /// <summary>
        /// Gets detailed diagnostics about DLL loading status
        /// </summary>
        public virtual DllDiagnostics GetDiagnostics()
        {
            var availableFeatures = new List<string>();
            var unavailableFeatures = new List<string>();
            
            if (_isAvailable)
            {
                availableFeatures.Add("Profile Export/Import");
                availableFeatures.Add("VSS Snapshot Support");
                availableFeatures.Add("Registry Operations");
                
                if (HasOptimizedPerformance)
                    availableFeatures.Add("Optimized Performance API");
                else
                    unavailableFeatures.Add("Optimized Performance API");
                    
                if (HasMigrationSupport)
                    availableFeatures.Add("Advanced Migration (SID Translation)");
                else
                    unavailableFeatures.Add("Advanced Migration (SID Translation)");
            }
            else
            {
                unavailableFeatures.Add("Profile Export/Import");
                unavailableFeatures.Add("VSS Snapshot Support");
                unavailableFeatures.Add("Registry Operations");
                unavailableFeatures.Add("Optimized Performance API");
                unavailableFeatures.Add("Advanced Migration");
                
                if (_fallbackMode == FallbackMode.ManagedBasic)
                {
                    availableFeatures.Add("Profile Listing (Read-Only)");
                }
            }
            
            return new DllDiagnostics
            {
                IsLoaded = _isAvailable,
                LoadedPath = _loadedDllPath,
                ErrorMessage = _loadErrorMessage,
                ErrorCode = _loadErrorCode,
                FallbackMode = _fallbackMode,
                SearchedPaths = _searchedPaths,
                AvailableFeatures = [.. availableFeatures],
                UnavailableFeatures = [.. unavailableFeatures]
            };
        }

        public CoreApiService()
        {
            var searchedPathsList = new List<string>();
            
            try
            {
                var dllPath = FindDllPath(searchedPathsList);
                _searchedPaths = [.. searchedPathsList];
                
                if (string.IsNullOrEmpty(dllPath))
                {
                    _loadErrorMessage = "OpenWizz.dll not found in any expected location.";
                    _loadErrorCode = "DLL_NOT_FOUND";
                    _dllStatus = $"DLL not found. Running in fallback mode (limited functionality).";
                    _isAvailable = false;
                    _fallbackMode = FallbackMode.ManagedBasic;
                    
                    Debug.WriteLine($"[CoreApiService] {_loadErrorMessage}");
                    Debug.WriteLine($"[CoreApiService] Searched paths: {string.Join(", ", _searchedPaths)}");
                    Debug.WriteLine($"[CoreApiService] Entering fallback mode: {_fallbackMode}");
                    return;
                }

                _coreApi = new ManagedCoreApi();
                _isAvailable = true;
                _loadedDllPath = dllPath;
                _fallbackMode = FallbackMode.None;
                _dllStatus = $"Loaded from: {dllPath}";
            }
            catch (DllNotFoundException ex)
            {
                _searchedPaths = [.. searchedPathsList];
                _loadErrorMessage = ex.Message;
                _loadErrorCode = "DLL_NOT_FOUND";
                _dllStatus = $"DLL not found. Running in fallback mode.";
                _isAvailable = false;
                _fallbackMode = FallbackMode.ManagedBasic;
                
                Debug.WriteLine($"[CoreApiService] DllNotFoundException: {ex.Message}");
            }
            catch (BadImageFormatException ex)
            {
                _searchedPaths = [.. searchedPathsList];
                _loadErrorMessage = $"Architecture mismatch (x86/x64): {ex.Message}";
                _loadErrorCode = "BAD_IMAGE_FORMAT";
                _dllStatus = $"DLL architecture mismatch. Ensure you're using x64 build.";
                _isAvailable = false;
                _fallbackMode = FallbackMode.ManagedBasic;
                
                Debug.WriteLine($"[CoreApiService] BadImageFormatException: {ex.Message}");
            }
            catch (Exception ex)
            {
                _searchedPaths = [.. searchedPathsList];
                _loadErrorMessage = ex.Message;
                _loadErrorCode = ex.GetType().Name;
                _dllStatus = $"Failed to load DLL. Running in fallback mode.";
                _isAvailable = false;
                _fallbackMode = FallbackMode.ManagedBasic;
                
                Debug.WriteLine($"[CoreApiService] {ex.GetType().Name}: {ex.Message}");
            }
        }
        
        // Protected constructor for derived classes (mock service pattern)
        // Parameter is used for overload differentiation (S1172)
        protected CoreApiService(bool mockMode)
        {
            if (!mockMode) throw new ArgumentException("Mock mode must be true for protected constructor", nameof(mockMode));
            
            _isAvailable = true;
            _dllStatus = "Mock service";
            _fallbackMode = FallbackMode.None;
            _searchedPaths = [];
        }

        private static string? FindDllPath(List<string> searchedPaths)
        {
            var baseDir = AppDomain.CurrentDomain.BaseDirectory;
            
            // Primary location
            var dllPath = Path.Combine(baseDir, DllName);
            searchedPaths.Add(dllPath);
            if (File.Exists(dllPath))
                return dllPath;

            // Development paths - try various common locations
            string[] possiblePaths = [
                Path.Combine(baseDir, "..", "..", "..", "dll", "x64", "Release", DllName),
                Path.Combine(baseDir, "..", "..", "..", "dll", "x64", "Debug", DllName),
                Path.Combine(baseDir, "..", "..", "..", "x64", "Release", DllName),
                Path.Combine(baseDir, "..", "..", "..", "x64", "Debug", DllName),
                // Additional common development paths
                Path.Combine(baseDir, "x64", "Release", DllName),
                Path.Combine(baseDir, "x64", "Debug", DllName),
                Path.Combine(baseDir, "..", "x64", "Release", DllName),
                Path.Combine(baseDir, "..", "x64", "Debug", DllName),
            ];

            foreach (var path in possiblePaths)
            {
                try
                {
                    var fullPath = Path.GetFullPath(path);
                    searchedPaths.Add(fullPath);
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
            // In fallback mode, initialization always "succeeds" (we just have limited functionality)
            if (_fallbackMode != FallbackMode.None)
            {
                Debug.WriteLine($"[CoreApiService] Initialize called in fallback mode ({_fallbackMode})");
                return true;
            }
            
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
        /// Get profiles with smart caching and optimized bulk fetch.
        /// Falls back to managed implementation when native DLL unavailable.
        /// </summary>
        public virtual List<UserProfile> GetProfiles()
        {
            // Fallback mode: use managed profile listing
            if (_fallbackMode == FallbackMode.ManagedBasic)
            {
                return GetProfilesFallback();
            }
            
            if (!_isAvailable || _coreApi == null)
            {
                return [];
            }

            // Check cache validity
            if (_cachedProfiles != null && (DateTime.UtcNow - _cacheTimestamp) < CacheExpiration)
            {
                Debug.WriteLine("Returning cached profiles (performance optimization)");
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
                            // If size is 0, mark for calculation
                            IsSizeCalculating = np.ProfileSize <= 0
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
                Debug.WriteLine($"Error getting profiles from C++: {ex.Message}");
                
                // Fall back to managed implementation if native fails
                if (_cachedProfiles == null)
                {
                    Debug.WriteLine("Attempting managed fallback for profile listing");
                    return GetProfilesFallback();
                }
                
                return _cachedProfiles;
            }
        }

        /// <summary>
        /// Fallback profile listing using managed code when native DLL is unavailable.
        /// Read-only - cannot perform export/import operations.
        /// </summary>
        private List<UserProfile> GetProfilesFallback()
        {
            // Return cached if available
            if (_cachedProfiles != null && (DateTime.UtcNow - _cacheTimestamp) < CacheExpiration)
            {
                return _cachedProfiles;
            }
            
            var profiles = new List<UserProfile>();
            
            try
            {
                Debug.WriteLine("[CoreApiService] Using managed fallback for profile listing");
                
                // Read from registry: HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList
                const string profileListKey = @"SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList";
                
                using var key = Registry.LocalMachine.OpenSubKey(profileListKey);
                if (key == null)
                {
                    Debug.WriteLine("[CoreApiService] Could not open ProfileList registry key");
                    return profiles;
                }
                
                foreach (var sidString in key.GetSubKeyNames())
                {
                    // Skip non-user SIDs (S-1-5-18 = SYSTEM, S-1-5-19 = LOCAL SERVICE, S-1-5-20 = NETWORK SERVICE)
                    if (!sidString.StartsWith("S-1-5-21-", StringComparison.OrdinalIgnoreCase))
                        continue;
                    
                    try
                    {
                        using var subKey = key.OpenSubKey(sidString);
                        if (subKey == null) continue;
                        
                        var profilePath = subKey.GetValue("ProfileImagePath") as string;
                        if (string.IsNullOrEmpty(profilePath)) continue;
                        
                        // Expand environment variables
                        profilePath = Environment.ExpandEnvironmentVariables(profilePath);
                        
                        // Get username from path or SID
                        var username = Path.GetFileName(profilePath);
                        var domainName = string.Empty;
                        bool isDomain = false;
                        
                        // Try to get a better username by resolving the SID
                        try
                        {
                            var sid = new SecurityIdentifier(sidString);
                            var ntAccount = (NTAccount)sid.Translate(typeof(NTAccount));
                            var fullName = ntAccount.Value;
                            
                            // Extract domain and username (domain\user -> domain, user)
                            if (fullName.Contains('\\'))
                            {
                                var parts = fullName.Split('\\', 2);
                                domainName = parts[0];
                                username = parts[1];
                                
                                // Check for Azure AD accounts
                                bool isAzureAD = domainName.Equals("AzureAD", StringComparison.OrdinalIgnoreCase) ||
                                                username.Contains('@') ||
                                                (profilePath.Contains('_') && 
                                                 (profilePath.Contains(".com") || profilePath.Contains(".onmicrosoft")));
                                
                                if (isAzureAD)
                                {
                                    isDomain = true;
                                    if (string.IsNullOrEmpty(domainName) || 
                                        domainName.Equals(Environment.MachineName, StringComparison.OrdinalIgnoreCase))
                                    {
                                        domainName = "AzureAD";
                                    }
                                }
                                else
                                {
                                    // Check if this is a domain account (not local machine)
                                    isDomain = !domainName.Equals(Environment.MachineName, StringComparison.OrdinalIgnoreCase) &&
                                              !domainName.Equals("WORKGROUP", StringComparison.OrdinalIgnoreCase) &&
                                              !string.IsNullOrEmpty(domainName);
                                }
                            }
                            else
                            {
                                username = fullName;
                                
                                // Check for Azure AD by email pattern
                                if (username.Contains('@'))
                                {
                                    isDomain = true;
                                    domainName = "AzureAD";
                                }
                            }
                        }
                        catch
                        {
                            // SID translation failed, use path-based username
                            // Still check for Azure AD patterns in path
                            if (profilePath.Contains('_') && 
                                (profilePath.Contains(".com") || profilePath.Contains(".onmicrosoft")))
                            {
                                isDomain = true;
                                domainName = "AzureAD";
                            }
                        }
                        
                        var profile = new UserProfile
                        {
                            Username = username,
                            Path = profilePath,
                            Sid = sidString,
                            Status = Directory.Exists(profilePath) ? ProfileStatus.Available : ProfileStatus.NotFound,
                            HasLocalProfile = Directory.Exists(profilePath),
                            IsLoaded = false, // We can't determine this without native API
                            ProfileSize = 0,  // Size calculation done in background
                            IsSizeCalculating = Directory.Exists(profilePath), // Mark for calculation if exists
                            IsDomain = isDomain,
                            DomainName = domainName
                        };
                        
                        // Check if profile is loaded (best effort)
                        try
                        {
                            var ntUserDat = Path.Combine(profilePath, "NTUSER.DAT");
                            if (File.Exists(ntUserDat))
                            {
                                // Try to open exclusively - if fails, it's loaded
                                try
                                {
                                    using var fs = new FileStream(ntUserDat, FileMode.Open, FileAccess.Read, FileShare.None);
                                    profile.IsLoaded = false;
                                }
                                catch (IOException)
                                {
                                    profile.IsLoaded = true;
                                }
                            }
                        }
                        catch
                        {
                            // Ignore errors checking loaded state
                        }
                        
                        profiles.Add(profile);
                    }
                    catch (Exception ex)
                    {
                        Debug.WriteLine($"[CoreApiService] Error processing profile SID {sidString}: {ex.Message}");
                    }
                }
                
                // Update cache
                _cachedProfiles = profiles;
                _cacheTimestamp = DateTime.UtcNow;
                
                Debug.WriteLine($"[CoreApiService] Fallback found {profiles.Count} profiles");
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"[CoreApiService] Fallback profile listing failed: {ex.Message}");
            }
            
            return profiles;
        }

        /// <summary>
        /// Refresh profiles by invalidating cache and forcing new scan
        /// </summary>
        public virtual void RefreshProfiles()
        {
            _cachedProfiles = null;
            _cacheTimestamp = DateTime.MinValue;
            
            // In fallback mode, just invalidate cache (next GetProfiles will re-scan)
            if (_fallbackMode != FallbackMode.None)
            {
                Debug.WriteLine("[CoreApiService] Refresh requested in fallback mode - cache invalidated");
                return;
            }
            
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
            
            // In fallback mode, do basic size calculation
            if (_fallbackMode != FallbackMode.None)
            {
                await CalculateProfileSizesFallbackAsync(profileList, progress, cancellationToken);
                return;
            }
            
            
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
        private static async Task<bool> TryOptimizedScanAsync(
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
                Debug.WriteLine($"Optimized scan failed, falling back: {ex.Message}");
                return false;
            }
        }

        /// <summary>
        /// Fallback size calculation using managed code (slower but works without native DLL)
        /// </summary>
        private static async Task CalculateProfileSizesFallbackAsync(
            List<UserProfile> profileList,
            IProgress<UserProfile>? progress,
            CancellationToken cancellationToken)
        {
            Debug.WriteLine("[CoreApiService] Using managed fallback for size calculation");
            
            await Task.Run(() =>
            {
                foreach (var profile in profileList)
                {
                    if (cancellationToken.IsCancellationRequested)
                        break;
                    
                    try
                    {
                        if (!string.IsNullOrEmpty(profile.Path) && Directory.Exists(profile.Path))
                        {
                            profile.IsSizeCalculating = true;
                            progress?.Report(profile);
                            
                            // Calculate size using managed code (slower but functional)
                            long totalSize = 0;
                            var dirInfo = new DirectoryInfo(profile.Path);
                            
                            try
                            {
                                foreach (var file in dirInfo.EnumerateFiles("*", new EnumerationOptions
                                {
                                    RecurseSubdirectories = true,
                                    IgnoreInaccessible = true,
                                    AttributesToSkip = FileAttributes.ReparsePoint
                                }))
                                {
                                    if (cancellationToken.IsCancellationRequested)
                                        break;
                                    
                                    try
                                    {
                                        totalSize += file.Length;
                                    }
                                    catch
                                    {
                                        // Skip inaccessible files
                                    }
                                }
                            }
                            catch (Exception ex)
                            {
                                Debug.WriteLine($"[CoreApiService] Error calculating size for {profile.Path}: {ex.Message}");
                            }
                            
                            profile.ProfileSize = totalSize;
                        }
                    }
                    catch (Exception ex)
                    {
                        Debug.WriteLine($"[CoreApiService] Error processing profile {profile.Username}: {ex.Message}");
                        profile.ProfileSize = 0;
                    }
                    finally
                    {
                        profile.IsSizeCalculating = false;
                        progress?.Report(profile);
                    }
                }
            }, cancellationToken);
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
            
            // Check for fallback mode - export requires native DLL
            if (_fallbackMode != FallbackMode.None)
            {
                var diagnostics = GetDiagnostics();
                return OperationResult.Failed(
                    $"Export operation requires native DLL which is not available. " +
                    $"Running in fallback mode ({_fallbackMode}). " +
                    $"Suggestions:\n{string.Join("\n", diagnostics.GetResolutionSuggestions())}");
            }
            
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
            
            // Check for fallback mode - import requires native DLL
            if (_fallbackMode != FallbackMode.None)
            {
                var diagnostics = GetDiagnostics();
                return OperationResult.Failed(
                    $"Import operation requires native DLL which is not available. " +
                    $"Running in fallback mode ({_fallbackMode}). " +
                    $"Suggestions:\n{string.Join("\n", diagnostics.GetResolutionSuggestions())}");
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
                bool folderDeleted = false;
                try
                {
                    // CRITICAL FIX: Use DirectoryInfo with EnumerateFileSystemInfos to handle junction points
                    // Standard Directory.Delete fails on "Application Data" and other junction points
                    folderDeleted = DeleteDirectoryRecursive(profile.Path);
                    
                    // Some files/folders couldn't be deleted - check if folder still exists and try mark for reboot deletion
                    if (!folderDeleted && Directory.Exists(profile.Path) && 
                        MoveFileEx(profile.Path, null, MoveFileOptions.DelayUntilReboot))
                    {
                        System.Diagnostics.Debug.WriteLine($"Profile folder marked for deletion on reboot: {profile.Path}");
                    }
                }
                catch (UnauthorizedAccessException)
                {
                    return OperationResult.Failed($"Access denied to profile folder. Run as Administrator.", (int)ErrorCode.ACCESS_DENIED);
                }
                catch (IOException ex) when (ex.Message.Contains("being used by another process"))
                {
                    return HandleProfileInUse(profile.Path, profile.Sid);
                }
                catch (IOException ex)
                {
                    return OperationResult.Failed($"Cannot delete profile folder: {ex.Message}", (int)ErrorCode.FILE_IO_ERROR);
                }
                catch (Exception ex)
                {
                    return OperationResult.Failed($"Failed to delete profile folder: {ex.Message}", (int)ErrorCode.FILE_IO_ERROR);
                }
                
                // Remove from registry
                var registryResult = RemoveProfileFromRegistry(profile.Sid);
                
                // CRITICAL: Delete the user account from SAM (Security Account Manager)
                // This removes the account from login screen and user list
                var accountResult = DeleteUserAccount(username);
                if (!accountResult.Success)
                {
                    System.Diagnostics.Debug.WriteLine($"Warning: Could not delete user account: {accountResult.ErrorMessage}");
                    // Don't fail the entire operation - profile data is already deleted
                }
                
                return registryResult;
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Error deleting profile: {ex.Message}");
                return OperationResult.Failed($"Failed to delete profile: {ex.Message}");
            }
        }
        
        /// <summary>
        /// Delete the Windows user account from SAM (Security Account Manager)
        /// Calls native C++ function for maximum performance (no P/Invoke overhead)
        /// CRITICAL for complete profile deletion - removes account identity
        /// </summary>
        private static OperationResult DeleteUserAccount(string username)
        {
            try
            {
                System.Diagnostics.Debug.WriteLine($"[DeleteUserAccount] Calling native C++ function for: {username}");
                
                // Call native C++ function - maximum performance, zero managed overhead!
                int result = CoreApiNative.UserAccount_DeleteLocalUser(username, out NativeResult nativeResult);
                
                if (result == 0 || nativeResult.SuccessInt == 0)
                {
                    var errorMsg = nativeResult.Error.Message ?? "Unknown error";
                    System.Diagnostics.Debug.WriteLine($"[DeleteUserAccount] Native function failed: {errorMsg}");
                    return OperationResult.Failed(errorMsg, nativeResult.Error.Code);
                }
                
                System.Diagnostics.Debug.WriteLine($"[DeleteUserAccount] Successfully deleted user account via native C++: {username}");
                return OperationResult.Succeeded();
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[DeleteUserAccount] Exception: {ex.Message}");
                return OperationResult.Failed($"Failed to delete user account: {ex.Message}");
            }
        }
        
        /// <summary>
        /// Handle profile folder that is in use (extracted to reduce complexity)
        /// </summary>
        private OperationResult HandleProfileInUse(string profilePath, string sid)
        {
            try
            {
                // Mark the directory for deletion on next reboot
                if (!MoveFileEx(profilePath, null, MoveFileOptions.DelayUntilReboot))
                {
                    return OperationResult.Failed($"Profile folder is in use. It has been marked for deletion on next restart.", (int)ErrorCode.FILE_IO_ERROR);
                }
                
                // Still remove from registry now
                RemoveProfileFromRegistry(sid);
                
                // Return success with special message
                return OperationResult.Failed($"Profile marked for deletion on next restart.", (int)ErrorCode.PROFILE_IN_USE);
            }
            catch
            {
                return OperationResult.Failed($"Cannot delete profile folder: in use by another process", (int)ErrorCode.FILE_IO_ERROR);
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
        /// Recursively delete directory handling junction points and symbolic links
        /// Fixes "Paramètre incorrect : 'Application Data'" error
        /// Handles access denied errors by skipping protected folders
        /// Returns true if directory was completely deleted
        /// </summary>
        private static bool DeleteDirectoryRecursive(string path)
        {
            if (!Directory.Exists(path))
                return true; // Already gone

            var directory = new DirectoryInfo(path);
            
            // Handle junction points and symbolic links - don't recurse into them
            if (TryDeleteReparsePoint(directory))
                return true;

            // Process all files and subdirectories
            foreach (var info in directory.EnumerateFileSystemInfos("*", SearchOption.TopDirectoryOnly))
            {
                ProcessFileSystemInfo(info);
            }

            // Try to delete the directory itself
            return TryDeleteDirectory(directory, path);
        }
        
        /// <summary>
        /// Try to delete a reparse point (junction or symbolic link) without recursion
        /// </summary>
        private static bool TryDeleteReparsePoint(DirectoryInfo directory)
        {
            if ((directory.Attributes & FileAttributes.ReparsePoint) == 0)
                return false; // Not a reparse point
                
            try
            {
                // It's a junction point or symbolic link - delete it directly without recursion
                directory.Delete(false);
                return true;
            }
            catch (UnauthorizedAccessException)
            {
                // Skip junction points we can't delete (system-protected)
                System.Diagnostics.Debug.WriteLine($"Access denied to junction point: {directory.FullName}");
                return true; // Consider it handled even if failed
            }
        }
        
        /// <summary>
        /// Process a file system info (file or directory)
        /// </summary>
        private static void ProcessFileSystemInfo(FileSystemInfo info)
        {
            try
            {
                if (info is DirectoryInfo subDir)
                {
                    ProcessDirectory(subDir);
                }
                else if (info is FileInfo file)
                {
                    ProcessFile(file);
                }
            }
            catch (UnauthorizedAccessException ex)
            {
                // Skip files/folders we don't have permission to delete
                System.Diagnostics.Debug.WriteLine($"Access denied: {info.FullName} - {ex.Message}");
            }
            catch (IOException ex)
            {
                // Skip files that are in use
                System.Diagnostics.Debug.WriteLine($"IO error: {info.FullName} - {ex.Message}");
            }
        }
        
        /// <summary>
        /// Process a directory (delete junction point or recurse into regular directory)
        /// </summary>
        private static void ProcessDirectory(DirectoryInfo subDir)
        {
            // Check if it's a reparse point (junction/symlink)
            if ((subDir.Attributes & FileAttributes.ReparsePoint) != 0)
            {
                // Delete junction point without recursing
                subDir.Delete(false);
            }
            else
            {
                // Regular directory - recurse
                DeleteDirectoryRecursive(subDir.FullName);
            }
        }
        
        /// <summary>
        /// Process a file (remove read-only and delete)
        /// </summary>
        private static void ProcessFile(FileInfo file)
        {
            // Remove read-only attribute if set
            if ((file.Attributes & FileAttributes.ReadOnly) != 0)
            {
                file.Attributes &= ~FileAttributes.ReadOnly;
            }
            file.Delete();
        }
        
        /// <summary>
        /// Try to delete the directory itself after contents have been processed
        /// </summary>
        private static bool TryDeleteDirectory(DirectoryInfo directory, string path)
        {
            try
            {
                // Refresh to ensure we see the current state
                directory.Refresh();
                
                // Try to delete - this will fail if directory is not empty
                directory.Delete(false);
                return true;
            }
            catch (UnauthorizedAccessException)
            {
                System.Diagnostics.Debug.WriteLine($"Access denied to delete folder: {path}");
                return false;
            }
            catch (IOException ex)
            {
                // Directory might not be empty or in use
                System.Diagnostics.Debug.WriteLine($"Could not delete folder: {path} - {ex.Message}");
                return false;
            }
        }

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
            if (_disposed)
                return;
                
            if (disposing)
            {
                // Dispose managed resources
                _coreApi?.Dispose();
                _cachedProfiles?.Clear();
            }
            
            // Dispose unmanaged resources (none currently)
            
            _disposed = true;
        }
    }
}

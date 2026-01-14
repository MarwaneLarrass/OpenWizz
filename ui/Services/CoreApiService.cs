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
using OpenWizz.UI.Interop;

namespace OpenWizz.UI.Services
{
    /// <summary>
    /// Profile status enumeration
    /// </summary>
    public enum ProfileStatus
    {
        Active,
        Inactive,
        Domain,
        DomainCached,
        NeverOpened,
        Orphaned,
        Special,
        Disabled
    }

    /// <summary>
    /// Represents a user profile with optimized property change notifications
    /// </summary>
    public sealed class UserProfile : INotifyPropertyChanged
    {
        // Well-known system account names that should be treated as system profiles
        private static readonly HashSet<string> SystemAccountNames =
        [
            "LocalService", "NetworkService", "systemprofile", "DefaultAppPool",
            "SYSTEM", "LOCAL SERVICE", "NETWORK SERVICE", "DefaultAccount",
            "WDAGUtilityAccount", "Guest"
        ];
        
        // Well-known system profile paths
        private static readonly string[] SystemProfilePaths =
        [
            @"C:\WINDOWS\ServiceProfiles",
            @"C:\WINDOWS\system32\config\systemprofile",
            @"C:\Windows\ServiceProfiles",
            @"C:\Windows\system32\config\systemprofile"
        ];
        
        private long _profileSize;
        private bool _isSizeCalculating;

        public string Username { get; set; } = string.Empty;
        public string Path { get; set; } = string.Empty;
        public string Sid { get; set; } = string.Empty;
        public ProfileStatus Status { get; set; }
        public bool IsDomain { get; set; }
        public bool HasLocalProfile { get; set; }
        public bool IsLoaded { get; set; }
        public bool IsDisabled { get; set; }
        public string DomainName { get; set; } = string.Empty;
        public long LastUseTime { get; set; }

        public long ProfileSize
        {
            get => _profileSize;
            set
            {
                if (_profileSize != value)
                {
                    _profileSize = value;
                    OnPropertyChanged();
                    OnPropertyChanged(nameof(FormattedSize));
                }
            }
        }

        public bool IsSizeCalculating
        {
            get => _isSizeCalculating;
            set
            {
                if (_isSizeCalculating != value)
                {
                    _isSizeCalculating = value;
                    OnPropertyChanged();
                    OnPropertyChanged(nameof(FormattedSize));
                }
            }
        }

        /// <summary>
        /// Formatted size with proper units (KB, MB, GB) using efficient formatting
        /// </summary>
        public string FormattedSize
        {
            get
            {
                try
                {
                    if (IsSizeCalculating) return LocalizationService.Instance?.GetString("Status.Calculating") ?? "Calculating...";
                    if (ProfileSize <= 0) return LocalizationService.Instance?.GetString("Status.Unknown") ?? "Unknown";
                }
                catch
                {
                    if (IsSizeCalculating) return "Calculating...";
                    if (ProfileSize <= 0) return "Unknown";
                }
                
                return FormatFileSize(ProfileSize);
            }
        }

        /// <summary>
        /// Efficient file size formatting using stack allocation
        /// </summary>
        [MethodImpl(MethodImplOptions.AggressiveInlining)]
        private static string FormatFileSize(long bytes)
        {
            const long KB = 1024;
            const long MB = KB * 1024;
            const long GB = MB * 1024;
            const long TB = GB * 1024;

            return bytes switch
            {
                >= TB => $"{bytes / (double)TB:F1} TB",
                >= GB => $"{bytes / (double)GB:F1} GB",
                >= MB => $"{bytes / (double)MB:F0} MB",
                >= KB => $"{bytes / (double)KB:F0} KB",
                _ => $"{bytes} B"
            };
        }

        /// <summary>
        /// Whether this is a system/service account profile
        /// </summary>
        public bool IsSystemProfile
        {
            get
            {
                // Check by status first
                if (Status == ProfileStatus.Special)
                    return true;
                
                // Check by username
                if (SystemAccountNames.Contains(Username))
                    return true;
                
                // Check by path - service profiles are in Windows\ServiceProfiles
                if (!string.IsNullOrEmpty(Path))
                {
                    foreach (var systemPath in SystemProfilePaths)
                    {
                        if (Path.StartsWith(systemPath, StringComparison.OrdinalIgnoreCase))
                            return true;
                    }
                }
                
                // Check by well-known SID prefixes
                // S-1-5-18 = Local System
                // S-1-5-19 = Local Service  
                // S-1-5-20 = Network Service
                if (!string.IsNullOrEmpty(Sid))
                {
                    if (Sid.StartsWith("S-1-5-18") || 
                        Sid.StartsWith("S-1-5-19") || 
                        Sid.StartsWith("S-1-5-20"))
                        return true;
                }
                
                return false;
            }
        }

        /// <summary>
        /// Display text for profile status - uses localization
        /// Status meanings:
        /// - Active: Profile is currently logged in or recently used
        /// - Inactive: Profile exists but not recently used
        /// - Not Built: Profile directory doesn't exist (NeverOpened)
        /// - Open: Profile is currently loaded/logged in (IsLoaded = true)
        /// - System: Service account profiles
        /// </summary>
        public string StatusText
        {
            get
            {
                try
                {
                    var loc = LocalizationService.Instance;
                    if (loc == null) return GetFallbackStatusText();
                    
                    // System profiles should always show "System" status
                    if (IsSystemProfile)
                        return loc.GetString("ProfileStatus.System");
                    
                    // If profile is currently loaded (user logged in), show "Open"
                    if (IsLoaded)
                        return loc.GetString("ProfileStatus.Open");
                    
                    // If profile is disabled
                    if (IsDisabled)
                        return loc.GetString("ProfileStatus.Disabled");
                    
                    return Status switch
                    {
                        ProfileStatus.Active => loc.GetString("ProfileStatus.Active"),
                        ProfileStatus.Inactive => loc.GetString("ProfileStatus.Inactive"),
                        ProfileStatus.Domain => loc.GetString("ProfileStatus.Domain"),
                        ProfileStatus.DomainCached => loc.GetString("ProfileStatus.DomainCached"),
                        ProfileStatus.NeverOpened => loc.GetString("ProfileStatus.NotBuilt"),
                        ProfileStatus.Orphaned => loc.GetString("ProfileStatus.Orphaned"),
                        ProfileStatus.Special => loc.GetString("ProfileStatus.System"),
                        ProfileStatus.Disabled => loc.GetString("ProfileStatus.Disabled"),
                        _ => loc.GetString("ProfileStatus.Unknown")
                    };
                }
                catch
                {
                    return GetFallbackStatusText();
                }
            }
        }
        
        private string GetFallbackStatusText()
        {
            if (IsSystemProfile) return "System";
            if (IsLoaded) return "Open";
            if (IsDisabled) return "Disabled";
            return Status switch
            {
                ProfileStatus.Active => "Active",
                ProfileStatus.Inactive => "Inactive",
                ProfileStatus.Domain => "Domain",
                ProfileStatus.DomainCached => "Domain (Cached)",
                ProfileStatus.NeverOpened => "Not Built",
                ProfileStatus.Orphaned => "Orphaned",
                ProfileStatus.Special => "System",
                ProfileStatus.Disabled => "Disabled",
                _ => "Unknown"
            };
        }

        /// <summary>
        /// Status icon using simple text symbols
        /// </summary>
        public string StatusIcon => Status switch
        {
            ProfileStatus.Active => "?",
            ProfileStatus.Inactive => "?",
            ProfileStatus.Domain => "?",
            ProfileStatus.DomainCached => "?",
            ProfileStatus.NeverOpened => "?",
            ProfileStatus.Orphaned => "?",
            ProfileStatus.Special => "?",
            ProfileStatus.Disabled => "?",
            _ => "?"
        };

        /// <summary>
        /// Combined status display - shows actual profile status
        /// </summary>
        public string StatusDisplay => StatusText;

        /// <summary>
        /// Type text with domain name - shows account type using localization
        /// For domain users: shows "Domain \ DOMAINNAME" (e.g., "Domaine \ SARTOME")
        /// For local users (WORKGROUP): shows just "Local"
        /// </summary>
        public string TypeText
        {
            get
            {
                try
                {
                    var loc = LocalizationService.Instance;
                    
                    // Check if it's a domain account with a real domain name
                    if (IsDomain && !string.IsNullOrEmpty(DomainName) && 
                        !DomainName.Equals("WORKGROUP", StringComparison.OrdinalIgnoreCase) &&
                        !DomainName.Equals("Local", StringComparison.OrdinalIgnoreCase) &&
                        !DomainName.Equals(Environment.MachineName, StringComparison.OrdinalIgnoreCase))
                    {
                        // Domain user - show domain name
                        return $"{loc?.GetString("ProfileType.Domain") ?? "Domain"} \\ {DomainName}";
                    }
                    
                    // Local user (WORKGROUP or local machine)
                    return loc?.GetString("ProfileType.Local") ?? "Local";
                }
                catch
                {
                    if (IsDomain && !string.IsNullOrEmpty(DomainName))
                        return $"Domain \\ {DomainName}";
                    return "Local";
                }
            }
        }

        /// <summary>
        /// Last login formatted text with localization
        /// </summary>
        public string LastLoginText
        {
            get
            {
                try
                {
                    var loc = LocalizationService.Instance;
                    
                    if (LastUseTime <= 0) return loc?.GetString("Time.Never") ?? "Never";
                    
                    var dateTime = DateTime.FromFileTime(LastUseTime);
                    
                    if (dateTime < new DateTime(2000, 1, 1) || dateTime > DateTime.Now.AddDays(1))
                        return loc?.GetString("Time.Unknown") ?? "Unknown";
                    
                    var daysDiff = (DateTime.Now - dateTime).TotalDays;
                    
                    if (loc != null)
                    {
                        return daysDiff switch
                        {
                            < 0 => loc.GetString("Time.Unknown"),
                            < 1 => loc.GetString("Time.Today"),
                            < 2 => loc.GetString("Time.Yesterday"),
                            < 7 => loc.GetString("Time.DaysAgo", (int)daysDiff),
                            < 30 => loc.GetString("Time.WeeksAgo", (int)(daysDiff / 7)),
                            < 365 => loc.GetString("Time.MonthsAgo", (int)(daysDiff / 30)),
                            _ => dateTime.ToString("MMM yyyy")
                        };
                    }
                    
                    // Fallback without localization
                    return daysDiff switch
                    {
                        < 0 => "Unknown",
                        < 1 => "Today",
                        < 2 => "Yesterday",
                        < 7 => $"{(int)daysDiff} days ago",
                        < 30 => $"{(int)(daysDiff / 7)} weeks ago",
                        < 365 => $"{(int)(daysDiff / 30)} months ago",
                        _ => dateTime.ToString("MMM yyyy")
                    };
                }
                catch
                {
                    return "Unknown";
                }
            }
        }

        public bool IsActive => Status == ProfileStatus.Active || Status == ProfileStatus.DomainCached;
        public bool CanExport => !IsDisabled && !IsSystemProfile && Status != ProfileStatus.Special;
        
        /// <summary>
        /// Whether this profile belongs to the currently logged-in user
        /// </summary>
        public bool IsCurrentUser
        {
            get
            {
                var currentUser = Environment.UserName;
                return string.Equals(Username, currentUser, StringComparison.OrdinalIgnoreCase);
            }
        }

        public event PropertyChangedEventHandler? PropertyChanged;

        private void OnPropertyChanged([CallerMemberName] string? propertyName = null)
        {
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
        }
    }

    /// <summary>
    /// Error codes matching C++ ErrorHandling.hpp OwErrorCode enum
    /// Provides detailed error classification for better error handling
    /// </summary>
    public enum ErrorCode
    {
        SUCCESS = 0,
        
        // Profile errors (1-10)
        PROFILE_NOT_FOUND = 1,
        PROFILE_IN_USE = 2,
        PROFILE_CORRUPTED = 3,
        PROFILE_ACCESS_DENIED = 4,
        
        // File system errors (11-20)
        FILE_NOT_FOUND = 11,
        FILE_ACCESS_DENIED = 12,
        FILE_IO_ERROR = 13,
        DIRECTORY_NOT_FOUND = 14,
        DIRECTORY_CREATE_FAILED = 15,
        INSUFFICIENT_DISK_SPACE = 16,
        
        // Archive errors (21-30)
        ARCHIVE_CREATE_FAILED = 21,
        ARCHIVE_EXTRACT_FAILED = 22,
        ARCHIVE_CORRUPTED = 23,
        ARCHIVE_FORMAT_UNSUPPORTED = 24,
        ARCHIVE_PASSWORD_REQUIRED = 25,
        
        // Registry errors (31-40)
        REGISTRY_ACCESS_DENIED = 31,
        REGISTRY_KEY_NOT_FOUND = 32,
        REGISTRY_VALUE_NOT_FOUND = 33,
        REGISTRY_OPERATION_FAILED = 34,
        REGISTRY_HIVE_LOAD_FAILED = 35,
        
        // Permission errors (41-50)
        INSUFFICIENT_PRIVILEGES = 41,
        PRIVILEGE_NOT_HELD = 42,
        ACCESS_DENIED = 43,
        
        // VSS errors (51-60)
        VSS_NOT_AVAILABLE = 51,
        VSS_SNAPSHOT_FAILED = 52,
        VSS_NOT_SUPPORTED = 53,
        
        // Generic errors (90-99)
        GENERIC_FAILURE = 90,
        NOT_IMPLEMENTED = 91,
        INVALID_PARAMETER = 92,
        OUT_OF_MEMORY = 93,
        OPERATION_CANCELLED = 94,
        TIMEOUT = 95
    }

    /// <summary>
    /// Operation result with detailed error information
    /// </summary>
    public class OperationResult
    {
        public bool Success { get; init; }
        public string ErrorMessage { get; init; } = string.Empty;
        public int ErrorCode { get; init; }
        
        /// <summary>
        /// Typed error code for easier error handling
        /// </summary>
        public ErrorCode ErrorCodeTyped => (ErrorCode)ErrorCode;
        
        /// <summary>
        /// Check if error is related to file system
        /// </summary>
        public bool IsFileSystemError => ErrorCode >= 11 && ErrorCode <= 20;
        
        /// <summary>
        /// Check if error is related to permissions
        /// </summary>
        public bool IsPermissionError => ErrorCode >= 41 && ErrorCode <= 50 || ErrorCode == 4 || ErrorCode == 12 || ErrorCode == 31;
        
        /// <summary>
        /// Check if error is related to archive operations
        /// </summary>
        public bool IsArchiveError => ErrorCode >= 21 && ErrorCode <= 30;
        
        /// <summary>
        /// Check if error is related to registry operations
        /// </summary>
        public bool IsRegistryError => ErrorCode >= 31 && ErrorCode <= 40;
        
        /// <summary>
        /// Get user-friendly error message with context
        /// </summary>
        public string GetUserFriendlyMessage()
        {
            if (Success)
                return "Operation completed successfully";
            
            return ErrorCodeTyped switch
            {
                Services.ErrorCode.PROFILE_NOT_FOUND => "Profile not found. Please verify the username is correct.",
                Services.ErrorCode.PROFILE_IN_USE => "Profile is currently in use. Please log out the user and try again.",
                Services.ErrorCode.PROFILE_ACCESS_DENIED => "Access denied to profile. Please run as Administrator.",
                Services.ErrorCode.FILE_NOT_FOUND => "File not found: " + ErrorMessage,
                Services.ErrorCode.FILE_ACCESS_DENIED => "Access denied to file. Please check permissions.",
                Services.ErrorCode.INSUFFICIENT_DISK_SPACE => "Insufficient disk space. Please free up space and try again.",
                Services.ErrorCode.ARCHIVE_CORRUPTED => "Archive file is corrupted. Please try a different backup.",
                Services.ErrorCode.REGISTRY_ACCESS_DENIED => "Access denied to registry. Please run as Administrator.",
                Services.ErrorCode.INSUFFICIENT_PRIVILEGES => "Insufficient privileges. Please run as Administrator.",
                Services.ErrorCode.VSS_NOT_AVAILABLE => "Volume Shadow Copy Service is not available.",
                _ => ErrorMessage
            };
        }
        
        public static OperationResult Succeeded() => new() { Success = true };
        public static OperationResult Failed(string message, int code = -1) => 
            new() { Success = false, ErrorMessage = message, ErrorCode = code };
    }

    /// <summary>
    /// Archive settings and utilities
    /// </summary>
    public static class ArchiveSettings
    {
        public const string Extension = ".wizz.zip";
        public const string FileFilter = "OpenWizz Archives (*.wizz.zip;*.wizz)|*.wizz.zip;*.wizz|ZIP Archives (*.zip)|*.zip|7-Zip Archives (*.wizz.7z;*.7z)|*.wizz.7z;*.7z|All Files (*.*)|*.*";
        
        private static readonly HashSet<string> ValidExtensions = new(StringComparer.OrdinalIgnoreCase) 
        { 
            ".wizz.zip", ".wizz", ".zip", ".7z", ".wizz.7z" 
        };

        public static string GetExportFileName(string username) => $"{username}.wizz.zip";
        
        public static bool IsValidArchive(string filePath)
        {
            if (string.IsNullOrEmpty(filePath) || !File.Exists(filePath))
                return false;
            
            var fileName = System.IO.Path.GetFileName(filePath);
            
            return fileName.EndsWith(".wizz.zip", StringComparison.OrdinalIgnoreCase) ||
                   fileName.EndsWith(".wizz.7z", StringComparison.OrdinalIgnoreCase) ||
                   ValidExtensions.Contains(System.IO.Path.GetExtension(filePath));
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
                
                var daysDiff = (DateTime.Now - LastModified.Value).TotalDays;
                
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
        private readonly ManagedCoreApi? _coreApi;
        private bool _disposed;
        private readonly bool _isAvailable;
        private string _dllStatus = "Not initialized";
        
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
        protected CoreApiService(bool _)
        {
            _isAvailable = true;
            _dllStatus = "Mock service";
        }

        private static string? FindDllPath()
        {
            var baseDir = AppDomain.CurrentDomain.BaseDirectory;
            
            // Primary location
            var dllPath = Path.Combine(baseDir, "OpenWizz.dll");
            if (File.Exists(dllPath))
                return dllPath;

            // Development paths
            string[] possiblePaths = [
                Path.Combine(baseDir, "..", "..", "..", "dll", "x64", "Release", "OpenWizz.dll"),
                Path.Combine(baseDir, "..", "..", "..", "dll", "x64", "Debug", "OpenWizz.dll"),
                Path.Combine(baseDir, "..", "..", "..", "x64", "Release", "OpenWizz.dll"),
                Path.Combine(baseDir, "..", "..", "..", "x64", "Debug", "OpenWizz.dll"),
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
            if (_cachedProfiles != null && (DateTime.Now - _cacheTimestamp) < CacheExpiration)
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
            
            // If we have optimized API, use parallel C++ scanning
            if (_hasOptimizedApi.Value && PerformanceApi.HasCapability(PerformanceCapability.ParallelDirectoryScan))
            {
                System.Diagnostics.Debug.WriteLine("Using optimized C++ parallel directory scan");
                
                // Get paths for profiles that need size calculation
                var pathsToScan = profileList
                    .Where(p => !string.IsNullOrEmpty(p.Path) && p.ProfileSize <= 0)
                    .Select(p => p.Path)
                    .ToList();

                if (pathsToScan.Count > 0)
                {
                    try
                    {
                        // Use C++ parallel scan for all directories at once
                        var sizes = await PerformanceApi.CalculateMultipleSizesAsync(pathsToScan, cancellationToken);
                        
                        // Update profiles with calculated sizes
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
                        
                        return;
                    }
                    catch (OperationCanceledException)
                    {
                        throw;
                    }
                    catch (Exception ex)
                    {
                        System.Diagnostics.Debug.WriteLine($"Optimized scan failed, falling back: {ex.Message}");
                        // Fall through to default behavior
                    }
                }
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
            ArgumentException.ThrowIfNullOrWhiteSpace(username, nameof(username));
            ArgumentException.ThrowIfNullOrWhiteSpace(destinationPath, nameof(destinationPath));
            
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
            ArgumentException.ThrowIfNullOrWhiteSpace(archivePath, nameof(archivePath));
            ArgumentException.ThrowIfNullOrWhiteSpace(destinationUser, nameof(destinationUser));
            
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
            ArgumentException.ThrowIfNullOrWhiteSpace(username, nameof(username));
            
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
                
                // Check if profile is active (recent use)
                if (profile.IsActive)
                {
                    return OperationResult.Failed($"Profile '{username}' appears to be active. Please verify the user is logged out.", (int)ErrorCode.PROFILE_IN_USE);
                }
                
                // Check if we have a valid path
                if (string.IsNullOrEmpty(profile.Path) || !Directory.Exists(profile.Path))
                {
                    // Profile already doesn't exist, remove from registry only
                    return RemoveProfileFromRegistry(username, profile.Sid);
                }
                
                // Delete the profile directory
                try
                {
                    Directory.Delete(profile.Path, recursive: true);
                }
                catch (UnauthorizedAccessException)
                {
                    return OperationResult.Failed($"Access denied to profile folder. Run as Administrator.", (int)ErrorCode.ACCESS_DENIED);
                }
                catch (IOException ex)
                {
                    return OperationResult.Failed($"Cannot delete profile folder: {ex.Message}", (int)ErrorCode.FILE_IO_ERROR);
                }
                
                // Remove from registry
                return RemoveProfileFromRegistry(username, profile.Sid);
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Error deleting profile: {ex.Message}");
                return OperationResult.Failed($"Failed to delete profile: {ex.Message}");
            }
        }
        
        private OperationResult RemoveProfileFromRegistry(string _, string sid)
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
            if (!_disposed)
            {
                _coreApi?.Dispose();
                _cachedProfiles?.Clear();
                _cachedProfiles = null;
                _disposed = true;
            }
            GC.SuppressFinalize(this);
        }
    }
}

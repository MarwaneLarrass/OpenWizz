// ============================================================================
// CoreApiService.cs
// Service for interacting with OpenWizz native library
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
using System.Collections.Generic;
using System.ComponentModel;
using System.IO;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Threading.Tasks;

namespace OpenWizz.UI.Services
{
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

    public class UserProfile : INotifyPropertyChanged
    {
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
        /// Formatted size with proper units (KB, MB, GB)
        /// </summary>
        public string FormattedSize
        {
            get
            {
                if (IsSizeCalculating) return "Calculating...";
                if (ProfileSize <= 0) return "Unknown";
                
                const long KB = 1024;
                const long MB = KB * 1024;
                const long GB = MB * 1024;
                
                if (ProfileSize >= GB)
                    return $"{ProfileSize / (double)GB:F1} GB";
                if (ProfileSize >= MB)
                    return $"{ProfileSize / (double)MB:F0} MB";
                if (ProfileSize >= KB)
                    return $"{ProfileSize / (double)KB:F0} KB";
                return $"{ProfileSize} B";
            }
        }

        /// <summary>
        /// Display text for profile status (no '?' prefix)
        /// </summary>
        public string StatusText => Status switch
        {
            ProfileStatus.Active => "Active",
            ProfileStatus.Inactive => "Inactive",
            ProfileStatus.Domain => "Domain",
            ProfileStatus.DomainCached => "Domain (Cached)",
            ProfileStatus.NeverOpened => "Never Opened",
            ProfileStatus.Orphaned => "Orphaned",
            ProfileStatus.Special => "System",
            ProfileStatus.Disabled => "Disabled",
            _ => "Unknown"
        };

        /// <summary>
        /// Status icon for display - using simple text symbols that work in all fonts
        /// </summary>
        public string StatusIcon => Status switch
        {
            ProfileStatus.Active => "[+]",      // Active
            ProfileStatus.Inactive => "[-]",     // Inactive
            ProfileStatus.Domain => "[D]",       // Domain
            ProfileStatus.DomainCached => "[D]", // Domain cached
            ProfileStatus.NeverOpened => "[N]",  // Never opened
            ProfileStatus.Orphaned => "[!]",     // Warning
            ProfileStatus.Special => "[S]",      // System
            ProfileStatus.Disabled => "[X]",     // Disabled
            _ => "[?]"                           // Unknown
        };

        /// <summary>
        /// Combined status display with icon
        /// </summary>
        public string StatusDisplay => $"{StatusIcon} {StatusText}";

        /// <summary>
        /// Type text with domain name if applicable
        /// </summary>
        public string TypeText
        {
            get
            {
                if (IsDomain)
                {
                    return string.IsNullOrEmpty(DomainName) || DomainName == "Local" 
                        ? "Domain" 
                        : $"Domain \\ {DomainName}";
                }
                return "Local";
            }
        }

        /// <summary>
        /// Last login date formatted (separate from size)
        /// </summary>
        public string LastLoginText
        {
            get
            {
                if (LastUseTime <= 0) return "Never";
                try
                {
                    var dateTime = DateTime.FromFileTime(LastUseTime);
                    
                    // Sanity check for valid dates
                    if (dateTime < new DateTime(2000, 1, 1) || dateTime > DateTime.Now.AddDays(1))
                        return "Unknown";
                    
                    var daysDiff = (DateTime.Now - dateTime).TotalDays;
                    
                    if (daysDiff < 0) return "Unknown";
                    if (daysDiff < 1) return "Today";
                    if (daysDiff < 2) return "Yesterday";
                    if (daysDiff < 7) return $"{(int)daysDiff} days ago";
                    if (daysDiff < 30) return $"{(int)(daysDiff / 7)} weeks ago";
                    if (daysDiff < 365) return $"{(int)(daysDiff / 30)} months ago";
                    return dateTime.ToString("MMM yyyy");
                }
                catch
                {
                    return "Unknown";
                }
            }
        }

        /// <summary>
        /// Determines if profile is considered active based on status and last use
        /// </summary>
        public bool IsActive => Status == ProfileStatus.Active || Status == ProfileStatus.DomainCached;

        /// <summary>
        /// Determines if profile can be exported
        /// </summary>
        public bool CanExport => !IsDisabled && (Status != ProfileStatus.Special);

        public event PropertyChangedEventHandler? PropertyChanged;

        protected virtual void OnPropertyChanged([CallerMemberName] string? propertyName = null)
        {
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
        }
    }

    public class OperationResult
    {
        public bool Success { get; set; }
        public string ErrorMessage { get; set; } = string.Empty;
        public int ErrorCode { get; set; }
    }

    /// <summary>
    /// Archive extension used for profile exports
    /// </summary>
    public static class ArchiveSettings
    {
        /// <summary>
        /// Default extension for OpenWizz profile archives
        /// </summary>
        public const string Extension = ".wizz";
        
        /// <summary>
        /// File filter for open/save dialogs
        /// </summary>
        public const string FileFilter = "OpenWizz Archives (*.wizz)|*.wizz|ZIP Archives (*.zip)|*.zip|All Files (*.*)|*.*";
        
        /// <summary>
        /// Gets the full filename for an export
        /// </summary>
        public static string GetExportFileName(string username)
        {
            return $"{username}_backup_{DateTime.Now:yyyyMMdd}{Extension}";
        }
    }

    public interface ICoreApiService : IDisposable
    {
        bool Initialize();
        bool IsAvailable { get; }
        string DllStatus { get; }
        List<UserProfile> GetProfiles();
        Task CalculateProfileSizesAsync(IEnumerable<UserProfile> profiles, IProgress<UserProfile>? progress = null);
        OperationResult ExportProfile(string username, string destinationPath, IProgress<int>? progress = null);
        OperationResult ImportProfile(string archivePath, string destinationUser, IProgress<int>? progress = null);
        string GetVersion();
    }

    public class CoreApiService : ICoreApiService
    {
        private ManagedCoreApi? _coreApi;
        private bool _disposed;
        private bool _isAvailable;
        private string _dllStatus = "Not initialized";

        public bool IsAvailable => _isAvailable;
        public string DllStatus => _dllStatus;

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

        private string? FindDllPath()
        {
            var possiblePaths = new[]
            {
                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "OpenWizz.dll"),
                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "..", "x64", "Release", "OpenWizz.dll"),
                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "..", "x64", "Debug", "OpenWizz.dll"),
                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "..", "..", "x64", "Release", "OpenWizz.dll"),
                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "..", "..", "x64", "Debug", "OpenWizz.dll"),
                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "..", "..", "..", "x64", "Release", "OpenWizz.dll"),
                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "..", "..", "..", "x64", "Debug", "OpenWizz.dll"),
            };

            foreach (var path in possiblePaths)
            {
                var fullPath = Path.GetFullPath(path);
                if (File.Exists(fullPath))
                {
                    return fullPath;
                }
            }

            return null;
        }

        public bool Initialize()
        {
            if (!_isAvailable || _coreApi == null)
            {
                return false;
            }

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

        public List<UserProfile> GetProfiles()
        {
            var profiles = new List<UserProfile>();

            if (!_isAvailable || _coreApi == null)
            {
                return GetMockProfiles();
            }

            try
            {
                var nativeProfiles = _coreApi.GetProfiles();

                foreach (var np in nativeProfiles)
                {
                    var profile = new UserProfile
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
                        IsSizeCalculating = np.ProfileSize <= 0
                    };

                    profiles.Add(profile);
                }
            }
            catch (Exception)
            {
                return GetMockProfiles();
            }

            return profiles;
        }

        /// <summary>
        /// Asynchronously calculate profile sizes in background
        /// </summary>
        public async Task CalculateProfileSizesAsync(IEnumerable<UserProfile> profiles, IProgress<UserProfile>? progress = null)
        {
            var profilesToCalculate = profiles.Where(p => p.ProfileSize <= 0 || p.IsSizeCalculating).ToList();
            
            foreach (var profile in profilesToCalculate)
            {
                profile.IsSizeCalculating = true;
            }

            await Task.Run(() =>
            {
                foreach (var profile in profilesToCalculate)
                {
                    try
                    {
                        if (!string.IsNullOrEmpty(profile.Path) && Directory.Exists(profile.Path))
                        {
                            var size = CalculateDirectorySizeFull(profile.Path);
                            profile.ProfileSize = size;
                        }
                    }
                    catch
                    {
                        // Ignore errors, keep size at 0
                    }
                    finally
                    {
                        profile.IsSizeCalculating = false;
                        progress?.Report(profile);
                    }
                }
            });
        }

        private List<UserProfile> GetMockProfiles()
        {
            var currentUser = Environment.UserName;
            var usersPath = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
            var userDir = Path.GetDirectoryName(usersPath) ?? @"C:\Users";
            
            // Get the actual folder name for current user (not Environment.UserName which may be different)
            var currentUserFolderName = Path.GetFileName(usersPath);
            
            // Detect if this machine is domain-joined
            bool isDomainJoined = !string.IsNullOrEmpty(Environment.UserDomainName) && 
                                  !Environment.UserDomainName.Equals(Environment.MachineName, StringComparison.OrdinalIgnoreCase);
            string domainName = isDomainJoined ? Environment.UserDomainName.ToUpper() : string.Empty;

            var profiles = new List<UserProfile>();

            // Add current user as active - use the folder name as username
            profiles.Add(new UserProfile
            {
                Username = currentUserFolderName, // Use folder name, not Environment.UserName
                Path = usersPath,
                Status = ProfileStatus.Active,
                IsDomain = isDomainJoined,
                IsLoaded = true,
                ProfileSize = 0, // Will be calculated async
                IsSizeCalculating = true,
                DomainName = domainName,
                LastUseTime = DateTime.Now.ToFileTime()
            });

            // Add other profiles from Users directory
            try
            {
                foreach (var dir in Directory.GetDirectories(userDir))
                {
                    var folderName = Path.GetFileName(dir);
                    
                    // Skip system folders
                    if (IsSystemProfile(folderName))
                        continue;

                    // Skip current user's folder (already added above)
                    if (folderName.Equals(currentUserFolderName, StringComparison.OrdinalIgnoreCase))
                        continue;

                    // Determine if profile is domain-based
                    var (isProfileDomain, profileDomain) = DetectDomainProfile(folderName, domainName, isDomainJoined);
                    
                    // Determine status based on profile characteristics
                    ProfileStatus status = DetermineProfileStatus(dir, isProfileDomain);
                    
                    profiles.Add(new UserProfile
                    {
                        Username = folderName, // Always use the actual folder name
                        Path = dir,
                        Status = status,
                        IsDomain = isProfileDomain,
                        HasLocalProfile = File.Exists(Path.Combine(dir, "NTUSER.DAT")) || 
                                         Directory.Exists(Path.Combine(dir, "AppData")),
                        ProfileSize = 0, // Will be calculated async
                        IsSizeCalculating = true,
                        DomainName = profileDomain,
                        LastUseTime = GetProfileLastUseTime(dir)
                    });
                }
            }
            catch
            {
                // Ignore errors reading directories
            }

            return profiles;
        }

        private bool IsSystemProfile(string username)
        {
            var systemProfiles = new[] 
            { 
                "Default", "Default User", "Public", "All Users", 
                "DefaultAppPool", "SYSTEM", "LocalService", "NetworkService"
            };
            return Array.Exists(systemProfiles, p => p.Equals(username, StringComparison.OrdinalIgnoreCase));
        }

        /// <summary>
        /// Detect if a profile folder represents a domain account
        /// </summary>
        private (bool IsDomain, string DomainName) DetectDomainProfile(string folderName, string defaultDomain, bool machineDomainJoined)
        {
            // Format 1: username.DOMAIN (e.g., "john.CONTOSO")
            if (folderName.Contains('.'))
            {
                var lastDot = folderName.LastIndexOf('.');
                if (lastDot > 0 && lastDot < folderName.Length - 1)
                {
                    var potentialDomain = folderName.Substring(lastDot + 1);
                    
                    // Check if suffix looks like a domain (uppercase, no spaces, reasonable length)
                    if (potentialDomain.Length >= 2 && 
                        potentialDomain.Length <= 15 && 
                        !potentialDomain.Contains(' ') &&
                        potentialDomain.All(c => char.IsLetterOrDigit(c) || c == '-'))
                    {
                        return (true, potentialDomain.ToUpper());
                    }
                }
            }

            // Format 2: username.DOMAIN.000 (conflict resolution)
            var conflictMatch = System.Text.RegularExpressions.Regex.Match(folderName, @"^.+?\.([A-Z0-9-]+)\.\d{3}$");
            if (conflictMatch.Success)
            {
                return (true, conflictMatch.Groups[1].Value.ToUpper());
            }

            // If machine is domain-joined and folder has typical domain username patterns
            if (machineDomainJoined && !string.IsNullOrEmpty(defaultDomain))
            {
                // Usernames with dashes often indicate domain accounts (e.g., "T2-adm-melarrass")
                if (folderName.Count(c => c == '-') >= 1)
                {
                    return (true, defaultDomain);
                }
            }

            return (false, string.Empty);
        }

        private ProfileStatus DetermineProfileStatus(string profilePath, bool isDomain)
        {
            try
            {
                // Check if profile has NTUSER.DAT (indicates it's been used)
                var ntuserPath = Path.Combine(profilePath, "NTUSER.DAT");
                if (!File.Exists(ntuserPath))
                {
                    return ProfileStatus.NeverOpened;
                }

                // Check last access time
                var lastWrite = Directory.GetLastWriteTime(profilePath);
                var daysSinceUse = (DateTime.Now - lastWrite).TotalDays;

                if (daysSinceUse > 365)
                    return ProfileStatus.Inactive;
                
                if (daysSinceUse > 90)
                    return isDomain ? ProfileStatus.DomainCached : ProfileStatus.Inactive;

                return isDomain ? ProfileStatus.DomainCached : ProfileStatus.Active;
            }
            catch
            {
                return ProfileStatus.Inactive;
            }
        }

        private long GetProfileLastUseTime(string profilePath)
        {
            try
            {
                // Try multiple methods to get the most recent access time
                long ntuserTime = 0;
                long dirTime = 0;
                
                // Try NTUSER.DAT first as it's most accurate
                var ntuserPath = Path.Combine(profilePath, "NTUSER.DAT");
                if (File.Exists(ntuserPath))
                {
                    var ntuserFile = new FileInfo(ntuserPath);
                    // Use the latest of LastWrite or LastAccess
                    var lastWrite = ntuserFile.LastWriteTime;
                    var lastAccess = ntuserFile.LastAccessTime;
                    var latest = lastWrite > lastAccess ? lastWrite : lastAccess;
                    ntuserTime = latest.ToFileTime();
                }
                
                // Also check directory time
                var dirInfo = new DirectoryInfo(profilePath);
                var dirLastWrite = dirInfo.LastWriteTime;
                var dirLastAccess = dirInfo.LastAccessTime;
                var dirLatest = dirLastWrite > dirLastAccess ? dirLastWrite : dirLastAccess;
                dirTime = dirLatest.ToFileTime();
                
                // Return the most recent time
                return Math.Max(ntuserTime, dirTime);
            }
            catch
            {
                // If all fails, try just the directory
                try
                {
                    return Directory.GetLastWriteTime(profilePath).ToFileTime();
                }
                catch
                {
                    return 0;
                }
            }
        }

        /// <summary>
        /// Full directory size calculation (recursive)
        /// </summary>
        private long CalculateDirectorySizeFull(string path)
        {
            try
            {
                if (!Directory.Exists(path))
                    return 0;

                long size = 0;
                var dirInfo = new DirectoryInfo(path);

                // Get files in current directory
                try
                {
                    foreach (var file in dirInfo.EnumerateFiles())
                    {
                        try { size += file.Length; } catch { }
                    }
                }
                catch { }

                // Recursively process subdirectories
                try
                {
                    foreach (var subDir in dirInfo.EnumerateDirectories())
                    {
                        try
                        {
                            // Skip junctions, reparse points, and system-protected folders
                            if ((subDir.Attributes & FileAttributes.ReparsePoint) != 0)
                                continue;
                            
                            // Skip certain system folders to avoid access issues
                            if (subDir.Name.Equals("AppData", StringComparison.OrdinalIgnoreCase))
                            {
                                // Only count AppData\Roaming and AppData\Local (not LocalLow)
                                var roamingPath = Path.Combine(subDir.FullName, "Roaming");
                                var localPath = Path.Combine(subDir.FullName, "Local");
                                
                                if (Directory.Exists(roamingPath))
                                    size += CalculateDirectorySizeWithDepthLimit(roamingPath, 3);
                                if (Directory.Exists(localPath))
                                    size += CalculateDirectorySizeWithDepthLimit(localPath, 3);
                            }
                            else
                            {
                                size += CalculateDirectorySizeFull(subDir.FullName);
                            }
                        }
                        catch { }
                    }
                }
                catch { }

                return size;
            }
            catch
            {
                return 0;
            }
        }

        private long CalculateDirectorySizeWithDepthLimit(string path, int maxDepth)
        {
            if (maxDepth <= 0 || !Directory.Exists(path)) return 0;
            
            try
            {
                long size = 0;
                var dirInfo = new DirectoryInfo(path);

                foreach (var file in dirInfo.EnumerateFiles())
                {
                    try { size += file.Length; } catch { }
                }

                foreach (var subDir in dirInfo.EnumerateDirectories())
                {
                    try
                    {
                        if ((subDir.Attributes & FileAttributes.ReparsePoint) != 0)
                            continue;
                        size += CalculateDirectorySizeWithDepthLimit(subDir.FullName, maxDepth - 1);
                    }
                    catch { }
                }

                return size;
            }
            catch
            {
                return 0;
            }
        }

        public OperationResult ExportProfile(string username, string destinationPath, IProgress<int>? progress = null)
        {
            if (!_isAvailable || _coreApi == null)
            {
                return new OperationResult
                {
                    Success = false,
                    ErrorMessage = "Core API not available. " + _dllStatus,
                    ErrorCode = -1
                };
            }

            try
            {
                var result = _coreApi.ExportProfile(username, destinationPath);
                
                return new OperationResult
                {
                    Success = result.Success,
                    ErrorMessage = result.Success ? string.Empty : result.GetErrorMessage(),
                    ErrorCode = result.Error.Code
                };
            }
            catch (Exception ex)
            {
                return new OperationResult
                {
                    Success = false,
                    ErrorMessage = ex.Message,
                    ErrorCode = -1
                };
            }
        }

        public OperationResult ImportProfile(string archivePath, string destinationUser, IProgress<int>? progress = null)
        {
            if (!_isAvailable || _coreApi == null)
            {
                return new OperationResult
                {
                    Success = false,
                    ErrorMessage = "Core API not available. " + _dllStatus,
                    ErrorCode = -1
                };
            }

            try
            {
                var result = _coreApi.ImportProfile(archivePath, destinationUser);
                
                return new OperationResult
                {
                    Success = result.Success,
                    ErrorMessage = result.Success ? string.Empty : result.GetErrorMessage(),
                    ErrorCode = result.Error.Code
                };
            }
            catch (Exception ex)
            {
                return new OperationResult
                {
                    Success = false,
                    ErrorMessage = ex.Message,
                    ErrorCode = -1
                };
            }
        }

        public string GetVersion()
        {
            if (!_isAvailable)
            {
                return "N/A (DLL not loaded)";
            }

            try
            {
                return ManagedCoreApi.GetVersion();
            }
            catch
            {
                return "Unknown";
            }
        }

        public void Dispose()
        {
            if (!_disposed)
            {
                _coreApi?.Dispose();
                _disposed = true;
            }
        }
    }
}

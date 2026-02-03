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
using System.ComponentModel;
using System.Linq;
using System.Runtime.CompilerServices;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.Models;

/// <summary>
/// Represents a user profile with optimized property change notifications
/// </summary>
public sealed class UserProfile : INotifyPropertyChanged
{
    // Well-known system account names that should be treated as system profiles
    private static readonly HashSet<string> _systemAccountNames =
    [
        "LocalService", "NetworkService", "systemprofile", "DefaultAppPool",
        "SYSTEM", "LOCAL SERVICE", "NETWORK SERVICE", "DefaultAccount",
        "WDAGUtilityAccount", "Guest"
    ];
    
    // Well-known system profile path patterns (relative to Windows folder)
    private static readonly string[] _systemProfilePathPatterns =
    [
        "ServiceProfiles",
        @"system32\config\systemprofile"
    ];
    
    // Constant for unknown status
    private const string UnknownStatus = "Unknown";
    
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
                    if (ProfileSize <= 0) return LocalizationService.Instance?.GetString("Status.Unknown") ?? UnknownStatus;
                }
                catch
                {
                    if (IsSizeCalculating) return "Calculating...";
                    if (ProfileSize <= 0) return UnknownStatus;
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
                if (_systemAccountNames.Contains(Username))
                    return true;
                
                // Check by path - service profiles are in Windows\ServiceProfiles
                if (!string.IsNullOrEmpty(Path))
                {
                    var windowsPath = Environment.GetFolderPath(Environment.SpecialFolder.Windows);
                    if (_systemProfilePathPatterns.Any(pattern => 
                        Path.StartsWith(System.IO.Path.Combine(windowsPath, pattern), StringComparison.OrdinalIgnoreCase)))
                    {
                        return true;
                    }
                }
                
                // Check by well-known SID prefixes
                // S-1-5-18 = Local System
                // S-1-5-19 = Local Service  
                // S-1-5-20 = Network Service
                if (!string.IsNullOrEmpty(Sid) &&
                    (Sid.StartsWith("S-1-5-18") || 
                     Sid.StartsWith("S-1-5-19") || 
                     Sid.StartsWith("S-1-5-20")))
                {
                    return true;
                }
                
                return false;
            }
        }

        /// <summary>
        /// Display text for profile status - uses localization
        /// </summary>
        public string StatusText
        {
            get
            {
                try
                {
                    var loc = LocalizationService.Instance;
                    if (loc == null) return GetFallbackStatusText();
                    
                    if (IsSystemProfile)
                        return loc.GetString("ProfileStatus.System");
                    
                    if (IsLoaded)
                        return loc.GetString("ProfileStatus.Open");
                    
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
                _ => UnknownStatus
            };
        }

        /// <summary>
        /// Status icon using simple text symbols
        /// </summary>
        public string StatusIcon => Status switch
        {
            ProfileStatus.Active => "?",
            ProfileStatus.Inactive or ProfileStatus.NeverOpened => "?",
            ProfileStatus.Domain or ProfileStatus.DomainCached => "?",
            ProfileStatus.Orphaned => "?",
            ProfileStatus.Special or ProfileStatus.Disabled => "?",
            _ => "?"
        };

        /// <summary>
        /// Combined status display - shows actual profile status
        /// </summary>
        public string StatusDisplay => StatusText;

        /// <summary>
        /// Type text with domain name - shows account type using localization
        /// </summary>
        public string TypeText
        {
            get
            {
                try
                {
                    var loc = LocalizationService.Instance;
                    
                    // Check for Azure AD
                    if (DomainName?.Equals("AzureAD", StringComparison.OrdinalIgnoreCase) == true ||
                        Username?.Contains('@') == true)
                    {
                        return loc?.GetString("ProfileType.AzureAD") ?? "Azure AD";
                    }
                    
                    if (IsDomain && !string.IsNullOrEmpty(DomainName) && 
                        !DomainName.Equals("WORKGROUP", StringComparison.OrdinalIgnoreCase) &&
                        !DomainName.Equals("Local", StringComparison.OrdinalIgnoreCase) &&
                        !DomainName.Equals(Environment.MachineName, StringComparison.OrdinalIgnoreCase))
                    {
                        return $"{loc?.GetString("ProfileType.Domain") ?? "Domain"} \\ {DomainName}";
                    }
                    
                    return loc?.GetString("ProfileType.Local") ?? "Local";
                }
                catch
                {
                    // Check for Azure AD in fallback
                    if (DomainName?.Equals("AzureAD", StringComparison.OrdinalIgnoreCase) == true ||
                        Username?.Contains('@') == true)
                    {
                        return "Azure AD";
                    }
                    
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
                    
                    if (dateTime < new DateTime(2000, 1, 1, 0, 0, 0, DateTimeKind.Local) || dateTime > DateTime.UtcNow.AddDays(1))
                        return loc?.GetString("Time.Unknown") ?? UnknownStatus;
                    
                    var daysDiff = (DateTime.UtcNow - dateTime.ToUniversalTime()).TotalDays;
                    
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
                    
                    return daysDiff switch
                    {
                        < 0 => UnknownStatus,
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
                    return UnknownStatus;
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

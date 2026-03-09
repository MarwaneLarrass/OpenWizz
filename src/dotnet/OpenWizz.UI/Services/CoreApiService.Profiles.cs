// ============================================================================
// CoreApiService.Profiles.cs
// Profile enumeration, caching, and refresh logic
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

using Microsoft.Win32;
using OpenWizz.UI.Interop;
using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using System.Security.Principal;
using System.Text;

namespace OpenWizz.UI.Services;

[SupportedOSPlatform("windows")]
public partial class CoreApiService
{
    /// <summary>
    /// Get profiles with smart caching and optimized bulk fetch.
    /// Falls back to managed implementation when native DLL unavailable.
    /// </summary>
    public virtual List<UserProfile> GetProfiles()
    {
        if (_fallbackMode == FallbackMode.ManagedBasic)
        {
            return GetProfilesFallback();
        }

        if (!_isAvailable || _coreApi == null)
        {
            return [];
        }

        if (_cachedProfiles != null && (DateTime.UtcNow - _cacheTimestamp) < CacheExpiration)
        {
            Debug.WriteLine("Returning cached profiles (performance optimization)");
            return _cachedProfiles;
        }

        try
        {
            var nativeProfiles = _coreApi.GetProfiles();
            var profiles = new List<UserProfile>(nativeProfiles?.Length ?? 0);

            if (nativeProfiles != null)
            {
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
                        IsSizeCalculating = np.ProfileSize <= 0
                    });
                }
            }

            AppendOrphanedProfiles(profiles);
            RemoveNonStandardProfiles(profiles);

            _cachedProfiles = profiles;
            _cacheTimestamp = DateTime.UtcNow;

            return profiles;
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Error getting profiles from C++: {ex.Message}");

            if (_cachedProfiles == null)
            {
                Debug.WriteLine("Attempting managed fallback for profile listing");
                return GetProfilesFallback();
            }

            return _cachedProfiles;
        }
    }

    private void AppendOrphanedProfiles(List<UserProfile> profiles)
    {
        try
        {
            var profilesRoot = GetProfilesRootDirectory();
            if (string.IsNullOrEmpty(profilesRoot) || !Directory.Exists(profilesRoot))
                return;

            var existingPaths = new HashSet<string>(
                profiles.Select(p => p.Path.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar)),
                StringComparer.OrdinalIgnoreCase);
            var directories = Directory.GetDirectories(profilesRoot);

            foreach (var dir in directories)
            {
                var dirName = Path.GetFileName(dir);
                // Skip Windows-managed special folders and hidden dot-folders
                // (dot-folders are tool artefacts, not Windows user profiles)
                if (string.IsNullOrEmpty(dirName) ||
                    dirName.StartsWith('.') ||
                    dirName.Equals("Public", StringComparison.OrdinalIgnoreCase) ||
                    dirName.Equals("Default", StringComparison.OrdinalIgnoreCase) ||
                    dirName.Equals("Default User", StringComparison.OrdinalIgnoreCase) ||
                    dirName.Equals("All Users", StringComparison.OrdinalIgnoreCase))
                {
                    continue;
                }

                if (!existingPaths.Contains(dir))
                {
                    profiles.Add(new UserProfile
                    {
                        Username = dirName,
                        Path = dir,
                        Sid = string.Empty,
                        Status = ProfileStatus.NotFound, // Or a new status like Orphaned
                        HasLocalProfile = true,
                        IsLoaded = false,
                        ProfileSize = 0,
                        IsSizeCalculating = true,
                        IsDomain = false,
                        DomainName = string.Empty,
                        LastUseTime = 0
                    });
                }
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[CoreApiService] Error appending orphaned profiles: {ex.Message}");
        }
    }

    /// <summary>
    /// Gets the official Windows profiles root directory (typically C:\Users)
    /// from the registry ProfilesDirectory value. Never derives it from the
    /// current user's profile path, which may be polluted by test artifacts.
    /// Result is cached for the process lifetime — the profiles root never changes.
    /// </summary>
    private static readonly Lazy<string> _profilesRoot = new(static () =>
    {
        try
        {
            const string profileListKey = @"SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList";
            using var regKey = Registry.LocalMachine.OpenSubKey(profileListKey);
            var profilesDir = regKey?.GetValue("ProfilesDirectory") as string;
            if (!string.IsNullOrEmpty(profilesDir))
            {
                return Environment.ExpandEnvironmentVariables(profilesDir);
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[CoreApiService] Error reading ProfilesDirectory: {ex.Message}");
        }

        // Hardcoded fallback — standard on all Windows versions
        return @"C:\Users";
    });

    private static string GetProfilesRootDirectory() => _profilesRoot.Value;

    /// <summary>
    /// Filters out profiles whose path is not a direct child of the
    /// standard profiles root directory.  This prevents temp directories,
    /// AppData sub-folders and other non-profile paths from polluting the
    /// profile list (e.g. after a migration test that modified the registry).
    /// </summary>
    private static void RemoveNonStandardProfiles(List<UserProfile> profiles)
    {
        var profilesRoot = GetProfilesRootDirectory()
            .TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar);

        profiles.RemoveAll(p =>
        {
            if (string.IsNullOrEmpty(p.Path))
                return false; // keep entries without a path (unconstructed accounts)

            var normalized = p.Path.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar);

            // Must be a direct child of profilesRoot  (e.g. C:\Users\Jean)
            var parent = Path.GetDirectoryName(normalized);
            if (parent == null)
                return true; // malformed path

            return !parent.Equals(profilesRoot, StringComparison.OrdinalIgnoreCase);
        });
    }

    /// <summary>
    /// Fallback profile listing when main native API is unavailable.
    /// Uses ProfileManagementApi for fast native enumeration (~10x faster).
    /// Falls back to managed registry enumeration only if native enum also unavailable.
    /// </summary>
    private List<UserProfile> GetProfilesFallback()
    {
        if (_cachedProfiles != null && (DateTime.UtcNow - _cacheTimestamp) < CacheExpiration)
        {
            Debug.WriteLine("[CoreApiService] Returning cached profiles");
            return _cachedProfiles;
        }

        if (ProfileManagementApi.IsAvailable)
        {
            Debug.WriteLine("[CoreApiService] Using native ProfileManagementApi for fast enumeration");
            var nativeProfiles = ProfileManagementApi.EnumerateProfiles(includeUnconstructed: true);

            if (nativeProfiles.Count > 0)
            {
                var profiles = nativeProfiles.Select(np => new UserProfile
                {
                    Username = np.Username ?? string.Empty,
                    Path = np.Path ?? string.Empty,
                    Sid = np.Sid ?? string.Empty,
                    DomainName = np.DomainName ?? string.Empty,
                    Status = (ProfileStatus)np.Status,
                    IsDomain = np.IsDomain != 0,
                    HasLocalProfile = np.HasLocalProfile != 0,
                    IsLoaded = np.IsLoaded != 0,
                    ProfileSize = np.ProfileSize,
                    LastUseTime = np.LastUseTime,
                    IsSizeCalculating = np.ProfileSize <= 0 && np.HasLocalProfile != 0
                }).ToList();

                AppendOrphanedProfiles(profiles);
                RemoveNonStandardProfiles(profiles);

                _cachedProfiles = profiles;
                _cacheTimestamp = DateTime.UtcNow;

                Debug.WriteLine($"[CoreApiService] Native enumeration found {profiles.Count} profiles");
                return profiles;
            }
        }

        Debug.WriteLine("[CoreApiService] Using managed registry enumeration (slow fallback)");
        return GetProfilesManagedFallback();
    }

    /// <summary>
    /// Slowest fallback: Pure managed registry enumeration.
    /// Only used when both main API and ProfileManagementApi are unavailable.
    /// </summary>
    private List<UserProfile> GetProfilesManagedFallback()
    {
        var profiles = new List<UserProfile>();

        try
        {
            Debug.WriteLine("[CoreApiService] Process is 64-bit: {0}", Environment.Is64BitProcess);

            const string profileListKey = @"SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList";

            using var baseKey = RegistryKey.OpenBaseKey(RegistryHive.LocalMachine, RegistryView.Registry64);
            using var key = baseKey.OpenSubKey(profileListKey);

            if (key == null)
            {
                Debug.WriteLine("[CoreApiService] ERROR: Could not open ProfileList registry key");
                return profiles;
            }

            var subKeyNames = key.GetSubKeyNames();
            Debug.WriteLine($"[CoreApiService] Found {subKeyNames.Length} registry entries in ProfileList");

            foreach (var sidString in subKeyNames)
            {
                if (!sidString.StartsWith("S-1-5-21-", StringComparison.OrdinalIgnoreCase))
                {
                    continue;
                }

                try
                {
                    using var subKey = key.OpenSubKey(sidString);
                    if (subKey == null)
                        continue;

                    var profilePath = subKey.GetValue("ProfileImagePath") as string;
                    if (string.IsNullOrEmpty(profilePath))
                        continue;

                    profilePath = Environment.ExpandEnvironmentVariables(profilePath);

                    var username = Path.GetFileName(profilePath);
                    var domainName = string.Empty;
                    bool isDomain = false;

                    try
                    {
                        var sid = new SecurityIdentifier(sidString);
                        var ntAccount = (NTAccount)sid.Translate(typeof(NTAccount));
                        var fullName = ntAccount.Value;

                        if (fullName.Contains('\\'))
                        {
                            var parts = fullName.Split('\\', 2);
                            domainName = parts[0];
                            username = parts[1];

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
                                isDomain = !domainName.Equals(Environment.MachineName, StringComparison.OrdinalIgnoreCase) &&
                                          !domainName.Equals("WORKGROUP", StringComparison.OrdinalIgnoreCase) &&
                                          !string.IsNullOrEmpty(domainName);
                            }
                        }
                        else
                        {
                            username = fullName;

                            if (username.Contains('@'))
                            {
                                isDomain = true;
                                domainName = "AzureAD";
                            }
                        }
                    }
                    catch
                    {
                        if (profilePath.Contains('_') &&
                            (profilePath.Contains(".com") || profilePath.Contains(".onmicrosoft")))
                        {
                            isDomain = true;
                            domainName = "AzureAD";
                        }
                    }

                    var profileExists = Directory.Exists(profilePath);

                    var profile = new UserProfile
                    {
                        Username = username,
                        Path = profilePath,
                        Sid = sidString,
                        Status = profileExists ? ProfileStatus.Available : ProfileStatus.NotFound,
                        HasLocalProfile = profileExists,
                        IsLoaded = false,
                        ProfileSize = 0,
                        IsSizeCalculating = profileExists,
                        IsDomain = isDomain,
                        DomainName = domainName
                    };

                    try
                    {
                        var ntUserDat = Path.Combine(profilePath, "NTUSER.DAT");
                        if (File.Exists(ntUserDat))
                        {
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
                    Debug.WriteLine($"[CoreApiService] ERROR processing profile SID {sidString}: {ex.Message}");
                }
            }

            try
            {
                var unconstructedAccounts = GetUnconstructedLocalAccounts(profiles);
                if (unconstructedAccounts.Count > 0)
                {
                    profiles.AddRange(unconstructedAccounts);
                }
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"[CoreApiService] Error detecting unconstructed accounts: {ex.Message}");
            }

            AppendOrphanedProfiles(profiles);
            RemoveNonStandardProfiles(profiles);

            _cachedProfiles = profiles;
            _cacheTimestamp = DateTime.UtcNow;
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[CoreApiService] Fallback profile listing failed: {ex.Message}");
        }

        return profiles;
    }

    /// <summary>
    /// Get local Windows user accounts that don't have profiles yet (unconstructed accounts)
    /// </summary>
    private static List<UserProfile> GetUnconstructedLocalAccounts(List<UserProfile> existingProfiles)
    {
        var unconstructedAccounts = new List<UserProfile>();

        try
        {
            var localUsers = EnumerateLocalUsers();

            var existingUsernames = new HashSet<string>(
                existingProfiles.Select(p => p.Username),
                StringComparer.OrdinalIgnoreCase);

            foreach (var username in localUsers)
            {
                if (existingUsernames.Contains(username))
                    continue;

                if (username.Equals("Guest", StringComparison.OrdinalIgnoreCase) ||
                    username.Equals("DefaultAccount", StringComparison.OrdinalIgnoreCase) ||
                    username.Equals("WDAGUtilityAccount", StringComparison.OrdinalIgnoreCase))
                    continue;

                try
                {
                    var sid = GetUserSidByUsername(username) ?? string.Empty;

                    var profilesRoot = Path.GetDirectoryName(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile))
                                      ?? @"C:\Users";
                    var expectedProfilePath = Path.Combine(profilesRoot, username);

                    unconstructedAccounts.Add(new UserProfile
                    {
                        Username = username,
                        Path = expectedProfilePath,
                        Sid = sid,
                        Status = ProfileStatus.NeverOpened,
                        HasLocalProfile = false,
                        IsLoaded = false,
                        ProfileSize = 0,
                        IsSizeCalculating = false,
                        IsDomain = false,
                        DomainName = Environment.MachineName,
                        LastUseTime = 0
                    });
                }
                catch (Exception ex)
                {
                    Debug.WriteLine($"[CoreApiService] Error processing unconstructed account {username}: {ex.Message}");
                }
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[CoreApiService] Error enumerating local accounts: {ex.Message}");
        }

        return unconstructedAccounts;
    }

    /// <summary>
    /// Enumerate local user accounts using NetUserEnum
    /// </summary>
    private static List<string> EnumerateLocalUsers()
    {
        var users = new List<string>();

        try
        {
            IntPtr buffer = IntPtr.Zero;
            int entriesRead = 0;
            int totalEntries = 0;
            int resumeHandle = 0;

            const int FILTER_NORMAL_ACCOUNT = 0x0002;

            int result = NetUserEnum(
                null,
                0,
                FILTER_NORMAL_ACCOUNT,
                out buffer,
                -1,
                out entriesRead,
                out totalEntries,
                ref resumeHandle);

            if (result == 0 && buffer != IntPtr.Zero)
            {
                IntPtr current = buffer;

                for (int i = 0; i < entriesRead; i++)
                {
                    var namePtr = Marshal.ReadIntPtr(current);
                    if (namePtr != IntPtr.Zero)
                    {
                        var username = Marshal.PtrToStringUni(namePtr);
                        if (!string.IsNullOrEmpty(username))
                        {
                            users.Add(username);
                        }
                    }
                    current = IntPtr.Add(current, IntPtr.Size);
                }

                NetApiBufferFree(buffer);
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[CoreApiService] NetUserEnum exception: {ex.Message}");
        }

        return users;
    }

    /// <summary>
    /// Get SID for a local username using LookupAccountName
    /// </summary>
    private static string? GetUserSidByUsername(string username)
    {
        try
        {
            byte[] sid = new byte[256];
            uint sidSize = (uint)sid.Length;
            StringBuilder domainName = new StringBuilder(256);
            uint domainNameSize = (uint)domainName.Capacity;

            if (LookupAccountName(
                Environment.MachineName,
                username,
                sid,
                ref sidSize,
                domainName,
                ref domainNameSize,
                out _))
            {
                return new SecurityIdentifier(sid, 0).ToString();
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[CoreApiService] Error getting SID for {username}: {ex.Message}");
        }

        return null;
    }

    // P/Invoke declarations for NetUserEnum
    [DllImport("netapi32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern int NetUserEnum(
        string? servername,
        int level,
        int filter,
        out IntPtr bufptr,
        int prefmaxlen,
        out int entriesread,
        out int totalentries,
        ref int resumeHandle);

    [DllImport("netapi32.dll", SetLastError = true)]
    private static extern int NetApiBufferFree(IntPtr buffer);

    [DllImport("advapi32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern bool LookupAccountName(
        string? lpSystemName,
        string lpAccountName,
        byte[] sid,
        ref uint cbSid,
        StringBuilder referencedDomainName,
        ref uint cchReferencedDomainName,
        out int peUse);

    /// <summary>
    /// Refresh profiles by invalidating cache and forcing new scan
    /// </summary>
    public virtual void RefreshProfiles()
    {
        _cachedProfiles = null;
        _cacheTimestamp = DateTime.MinValue;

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
}

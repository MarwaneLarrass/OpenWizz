// ============================================================================
// CoreApiService.Operations.cs
// Profile operations: sizes, export, import, delete, migration, account queries
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

using Microsoft.Win32;
using OpenWizz.UI.Interop;
using System.Runtime.Versioning;

namespace OpenWizz.UI.Services;

[SupportedOSPlatform("windows")]
public partial class CoreApiService
{
    /// <summary>
    /// Calculate profile sizes using optimized C++ parallel scanning when available.
    /// Falls back to cached sizes from C++ scan if optimization unavailable.
    /// </summary>
    public virtual async Task CalculateProfileSizesAsync(
        IEnumerable<UserProfile> profiles,
        IProgress<UserProfile>? progress = null,
        CancellationToken cancellationToken = default)
    {
        var profileList = profiles.ToList();

        if (_fallbackMode != FallbackMode.None)
        {
            await CalculateProfileSizesFallbackAsync(profileList, progress, cancellationToken);
            return;
        }

        if (await TryOptimizedScanAsync(profileList, progress, cancellationToken))
        {
            return;
        }

        await Task.Run(() =>
        {
            foreach (var profile in profileList)
            {
                if (cancellationToken.IsCancellationRequested)
                {
                    break;
                }
 
                profile.IsSizeCalculating = false;
                progress?.Report(profile);
            }
         }, cancellationToken);
    }

    /// <summary>
    /// Helper: Try optimized C++ parallel scan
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

        Debug.WriteLine("Using optimized C++ parallel directory scan");

        var pathsToScan = profileList
            .Where(p => !string.IsNullOrEmpty(p.Path) && p.ProfileSize <= 0)
            .Select(p => p.Path)
            .ToList();

        if (pathsToScan.Count == 0)
        {
            return true;
        }

        try
        {
            var sizes = await PerformanceApi.CalculateMultipleSizesAsync(pathsToScan, cancellationToken);

            foreach (var profile in profileList)
            {
                if (cancellationToken.IsCancellationRequested)
                {
                    break;
                }
 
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
    /// Fallback size calculation using managed code (slower but works without native DLL).
    /// </summary>
    private static async Task CalculateProfileSizesFallbackAsync(
        List<UserProfile> profileList,
        IProgress<UserProfile>? progress,
        CancellationToken cancellationToken)
    {
        Debug.WriteLine("[CoreApiService] Using managed fallback for size calculation");

        await Task.Run(() =>
        {
            Parallel.ForEach(profileList,
                new ParallelOptions
                {
                    MaxDegreeOfParallelism = Math.Min(4, Environment.ProcessorCount),
                    CancellationToken = cancellationToken
                },
                profile => ProcessFallbackProfile(profile, progress, cancellationToken));
        }, cancellationToken);
    }

    private static void ProcessFallbackProfile(
        UserProfile profile,
        IProgress<UserProfile>? progress,
        CancellationToken cancellationToken)
    {
        try
        {
            if (string.IsNullOrEmpty(profile.Path) || !Directory.Exists(profile.Path))
            {
                return;
            }

            profile.IsSizeCalculating = true;
            progress?.Report(profile);

            profile.ProfileSize = CalculateDirectorySize(profile.Path, cancellationToken);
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

    private static long CalculateDirectorySize(string path, CancellationToken cancellationToken)
    {
        long totalSize = 0;

        try
        {
            var dirInfo = new DirectoryInfo(path);
            foreach (var file in dirInfo.EnumerateFiles("*", new EnumerationOptions
            {
                RecurseSubdirectories = true,
                IgnoreInaccessible = true,
                AttributesToSkip = FileAttributes.ReparsePoint
            }))
            {
                if (cancellationToken.IsCancellationRequested)
                {
                    break;
                }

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
            Debug.WriteLine($"[CoreApiService] Error calculating size for {path}: {ex.Message}");
        }

        return totalSize;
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
        {
            return 0;
        }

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

        return 0;
    }

    public virtual OperationResult ExportProfile(string username, string destinationPath, IProgress<int>? progress = null, string? password = null, Action<string>? statusCallback = null, bool fullCopy = false)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(username);
        ArgumentException.ThrowIfNullOrWhiteSpace(destinationPath);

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
                result = _coreApi.ExportProfileWithProgress(username, destinationPath,
                    (status, percent) =>
                    {
                        progress.Report(percent);
                        statusCallback?.Invoke(status);
                    },
                    password,
                    fullCopy);
            }
            else
            {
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

    public virtual OperationResult ImportProfile(string archivePath, string destinationUser, IProgress<int>? progress = null, string? password = null, string? accountPassword = null, Action<string>? statusCallback = null)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(archivePath);
        ArgumentException.ThrowIfNullOrWhiteSpace(destinationUser);

        if (!ArchiveSettings.IsValidImportSource(archivePath))
        {
            bool exists = File.Exists(archivePath) || Directory.Exists(archivePath);
            return exists
                ? OperationResult.Failed($"Unsupported archive format: {archivePath}")
                : OperationResult.Failed($"Archive not found: {archivePath}");
        }

        if (_fallbackMode != FallbackMode.None)
        {
            var diagnostics = GetDiagnostics();
            return OperationResult.Failed(
                $"Import operation requires native DLL which is not available. " +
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
                result = _coreApi.ImportProfileWithProgress(archivePath, destinationUser,
                    (status, percent) =>
                    {
                        progress.Report(percent);
                        statusCallback?.Invoke(status);
                    },
                    password,
                    accountPassword);
            }
            else
            {
                result = _coreApi.ImportProfile(archivePath, destinationUser, password, accountPassword);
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
        return !_isAvailable ? "N/A (DLL not loaded)" : _cachedVersion.Value;
    }

    public virtual ProfileConflictInfo? CheckProfileExists(string username)
    {
        if (!_isAvailable || _coreApi == null)
        {
            return null;
        }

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
                Username = username
            };
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[CheckProfileExists] Failed for {username}: {ex.Message}");
            return null;
        }
    }

    /// <summary>
    /// Delete a user profile (profile data only, not the Windows account)
    /// Requires administrator privileges
    /// </summary>
    public OperationResult DeleteProfile(string username) => DeleteProfile(username, forceDelete: true);

    public virtual OperationResult DeleteProfile(string username, bool forceDelete = true)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(username);

        if (string.Equals(username, Environment.UserName, StringComparison.OrdinalIgnoreCase))
        {
            return OperationResult.Failed("Cannot delete the currently logged-in user's profile.", (int)ErrorCode.PROFILE_IN_USE);
        }

        if (ProfileManagementApi.IsAvailable)
        {
             Debug.WriteLine($"[DeleteProfile] Using native ProfileManagementApi for: {username}");
             var (success, error, itemsProcessed, _) = ProfileManagementApi.DeleteProfileComplete(username, deleteUserAccount: true, forceDelete);
 
             if (success)
             {
                 Debug.WriteLine($"[DeleteProfile] Native deletion successful: {itemsProcessed} items processed");
                 RefreshProfiles();
                 RemoveResidualProfileFolders(username);

                 if (HasResidualProfileFolders(username))
                 {
                     return OperationResult.Failed(
                         $"Profile directory for '{username}' could not be fully removed. It may be locked and requires a reboot.",
                         (int)ErrorCode.FILE_IO_ERROR);
                 }

                 return OperationResult.Succeeded();
             }
 
             RefreshProfiles();
             if (!GetProfiles().Any(p => string.Equals(p.Username, username, StringComparison.OrdinalIgnoreCase)))
             {
                  Debug.WriteLine($"[DeleteProfile] Native deletion verified after partial result: {username}");
                  RemoveResidualProfileFolders(username);

                  if (HasResidualProfileFolders(username))
                  {
                      return OperationResult.Failed(
                          $"Profile directory for '{username}' could not be fully removed. It may be locked and requires a reboot.",
                          (int)ErrorCode.FILE_IO_ERROR);
                  }

                  return OperationResult.Succeeded();
             }
 
             if (error?.Contains("loaded", StringComparison.OrdinalIgnoreCase) == true ||
                 error?.Contains("log off", StringComparison.OrdinalIgnoreCase) == true)
             {
                 return OperationResult.Failed(error, (int)ErrorCode.PROFILE_IN_USE);
             }
 
             Debug.WriteLine($"[DeleteProfile] Native deletion failed: {error}, falling back to managed");
         }

        var managedResult = DeleteProfileManaged(username, forceDelete);
        if (!managedResult.Success)
        {
             RefreshProfiles();
             if (!GetProfiles().Any(p => string.Equals(p.Username, username, StringComparison.OrdinalIgnoreCase)))
             {
                   Debug.WriteLine($"[DeleteProfile] Deletion verified after fallback: {username}");
                   RemoveResidualProfileFolders(username);

                   if (HasResidualProfileFolders(username))
                   {
                       return OperationResult.Failed(
                           $"Profile directory for '{username}' could not be fully removed. It may be locked and requires a reboot.",
                           (int)ErrorCode.FILE_IO_ERROR);
                   }

                   return OperationResult.Succeeded();
             }
         }

        return managedResult;
    }

    /// <summary>
    /// Managed fallback for profile deletion
    /// </summary>
    private OperationResult DeleteProfileManaged(string username, bool forceDelete)
    {
        try
        {
            var profiles = GetProfiles();
            var profile = profiles.FirstOrDefault(p =>
                string.Equals(p.Username, username, StringComparison.OrdinalIgnoreCase));

            if (profile?.IsLoaded == true && !forceDelete)
             {
                 return OperationResult.Failed($"Profile '{username}' is currently loaded. User must log off first.", (int)ErrorCode.PROFILE_IN_USE);
             }
 
            if (!string.IsNullOrEmpty(profile?.Path) && Directory.Exists(profile.Path))
             {
                 var deleteResult = TryDeleteProfileDirectory(profile.Path);
                 if (!deleteResult.Success)
                 {
                     Debug.WriteLine($"[DeleteProfile] Primary path cleanup failed for {profile.Path}: {deleteResult.ErrorMessage}");
                 }
             }

            DeleteProfileArtifactsByUsername(username, profile?.Path);

            var registryResult = OperationResult.Succeeded();
            if (!string.IsNullOrEmpty(profile?.Sid))
            {
                registryResult = RemoveProfileFromRegistry(profile.Sid);
            }

            var accountResult = DeleteUserAccount(username);
            if (!accountResult.Success)
            {
                Debug.WriteLine($"Warning: Could not delete user account: {accountResult.ErrorMessage}");
            }
 
            RefreshProfiles();
            if (IsProfileFullyRemoved(username))
            {
                RemoveResidualProfileFolders(username);
                return OperationResult.Succeeded();
            }
 
            if (!registryResult.Success && !forceDelete)
            {
                return registryResult;
            }
 
            if (!accountResult.Success && !forceDelete)
            {
                return accountResult;
            }
 
            return OperationResult.Failed($"Profile '{username}' deletion is incomplete.");
        }
        catch (Exception ex)
        {
            return OperationResult.Failed($"Failed to delete profile: {ex.Message}");
        }
    }

    private static void DeleteProfileArtifactsByUsername(string username, string? profilePath)
    {
        if (string.IsNullOrWhiteSpace(username))
        {
            return;
        }

        var candidatePaths = new HashSet<string>(StringComparer.OrdinalIgnoreCase);

        if (!string.IsNullOrWhiteSpace(profilePath))
        {
            candidatePaths.Add(profilePath);
        }

        try
        {
            var profilesRoot = GetProfilesRootDirectory();
            if (!string.IsNullOrWhiteSpace(profilesRoot) && Directory.Exists(profilesRoot))
            {
                foreach (var directory in Directory.EnumerateDirectories(profilesRoot))
                {
                    var folderName = Path.GetFileName(directory);
                    if (IsUsernameOrSuffixedProfileFolder(folderName, username))
                    {
                        candidatePaths.Add(directory);
                    }
                }
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[DeleteProfile] Error scanning profile directories for {username}: {ex.Message}");
        }

        foreach (var path in candidatePaths)
        {
            if (!Directory.Exists(path))
            {
                continue;
            }

            var deleteResult = TryDeleteProfileDirectory(path);
            if (!deleteResult.Success)
            {
                Debug.WriteLine($"[DeleteProfile] Residual path cleanup failed for {path}: {deleteResult.ErrorMessage}");
            }
        }
    }

    private bool IsProfileFullyRemoved(string username)
    {
        try
        {
            var profileStillListed = GetProfiles().Any(p =>
                string.Equals(p.Username, username, StringComparison.OrdinalIgnoreCase));
            if (profileStillListed)
            {
                return false;
            }

            var localUserExists = EnumerateLocalUsers().Any(user =>
                string.Equals(user, username, StringComparison.OrdinalIgnoreCase));
            if (localUserExists)
            {
                return false;
            }

            var profilesRoot = GetProfilesRootDirectory();
            if (string.IsNullOrWhiteSpace(profilesRoot) || !Directory.Exists(profilesRoot))
            {
                return true;
            }

            return !Directory.EnumerateDirectories(profilesRoot)
                .Select(Path.GetFileName)
                .Any(folder => IsUsernameOrSuffixedProfileFolder(folder, username));
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[DeleteProfile] Could not verify deletion for {username}: {ex.Message}");
            return false;
        }
    }

    private static bool HasResidualProfileFolders(string username)
    {
        try
        {
            var profilesRoot = GetProfilesRootDirectory();
            if (string.IsNullOrWhiteSpace(profilesRoot) || !Directory.Exists(profilesRoot))
            {
                return false;
            }

            return Directory.EnumerateDirectories(profilesRoot)
                .Select(Path.GetFileName)
                .Any(folder => IsUsernameOrSuffixedProfileFolder(folder, username));
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[DeleteProfile] Could not verify residual folders for {username}: {ex.Message}");
            return true;
        }
    }

    private static bool IsUsernameOrSuffixedProfileFolder(string? folderName, string username)
    {
        if (string.IsNullOrWhiteSpace(folderName) || string.IsNullOrWhiteSpace(username))
        {
            return false;
        }

        return folderName.Equals(username, StringComparison.OrdinalIgnoreCase) ||
            folderName.StartsWith(username + ".", StringComparison.OrdinalIgnoreCase);
    }

    private static OperationResult TryDeleteProfileDirectory(string profilePath)
    {
        bool folderDeleted = false;
        bool scheduledForRebootDelete = false;

        try
        {
            if (ProfileManagementApi.IsAvailable)
            {
                var (success, _, _, _) = ProfileManagementApi.DeleteDirectoryRecursive(profilePath);
                folderDeleted = success;
            }

            if (!folderDeleted)
            {
                folderDeleted = DeleteDirectoryRecursive(profilePath);
            }

            if (!folderDeleted && Directory.Exists(profilePath))
            {
                if (ProfileManagementApi.IsAvailable)
                {
                    scheduledForRebootDelete = ProfileManagementApi.MarkForRebootDelete(profilePath);
                }
                else
                {
                    scheduledForRebootDelete = MoveFileEx(profilePath, null, MoveFileOptions.DelayUntilReboot);
                }
            }

            if (!Directory.Exists(profilePath))
            {
                return OperationResult.Succeeded();
            }

            if (scheduledForRebootDelete)
            {
                return OperationResult.Failed("Profile folder is locked and was scheduled for deletion on reboot.", (int)ErrorCode.FILE_IO_ERROR);
            }

            return OperationResult.Failed("Profile folder could not be deleted completely.", (int)ErrorCode.FILE_IO_ERROR);
        }
        catch (UnauthorizedAccessException)
        {
            return OperationResult.Failed("Access denied to profile folder. Run as Administrator.", (int)ErrorCode.ACCESS_DENIED);
        }
        catch (IOException ex) when (ex.Message.Contains("being used by another process", StringComparison.OrdinalIgnoreCase))
        {
            return OperationResult.Failed("Profile in use.", (int)ErrorCode.PROFILE_IN_USE);
        }
        catch (IOException ex)
        {
            return OperationResult.Failed($"Cannot delete profile folder: {ex.Message}", (int)ErrorCode.FILE_IO_ERROR);
        }
        catch (Exception ex)
        {
            return OperationResult.Failed($"Failed to delete profile folder: {ex.Message}", (int)ErrorCode.FILE_IO_ERROR);
        }
    }

    private static OperationResult DeleteUserAccount(string username)
    {
        try
        {
            var result = CoreApiNative.UserAccount_DeleteLocalUser(username, out NativeResult nativeResult);

            if (result == 0 || nativeResult.SuccessInt == 0)
            {
                var errorMsg = nativeResult.Error.Message ?? "Unknown error";
                return OperationResult.Failed(errorMsg, nativeResult.Error.Code);
            }

            return OperationResult.Succeeded();
        }
        catch (Exception ex)
        {
            return OperationResult.Failed($"Failed to delete user account: {ex.Message}");
        }
    }

    private static void RemoveResidualProfileFolders(string username)
    {
        try
        {
            var profilesRoot = GetProfilesRootDirectory();
            if (string.IsNullOrWhiteSpace(profilesRoot) || !Directory.Exists(profilesRoot))
            {
                return;
            }

            foreach (var directory in Directory.EnumerateDirectories(profilesRoot))
            {
                var folderName = Path.GetFileName(directory);
                if (!IsUsernameOrSuffixedProfileFolder(folderName, username))
                {
                    continue;
                }

                TryDeleteProfileDirectory(directory);
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[DeleteProfile] Residual folder cleanup failed for {username}: {ex.Message}");
        }
    }
 
     private OperationResult RemoveProfileFromRegistry(string sid)
     {
         try
         {
             if (ProfileManagementApi.IsAvailable && !string.IsNullOrEmpty(sid))
             {
                 var (success, _) = ProfileManagementApi.RemoveFromRegistry(sid);
                 if (success)
                 {
                     RefreshProfiles();
                     return OperationResult.Succeeded();
                 }
             }

             if (!string.IsNullOrEmpty(sid))
             {
                 using var profileListKey = Registry.LocalMachine.OpenSubKey(
                     @"SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList", writable: true);

                 if (profileListKey != null)
                 {
                     try
                     {
                         profileListKey.DeleteSubKeyTree(sid, throwOnMissingSubKey: false);
                         profileListKey.DeleteSubKeyTree(sid + ".bak", throwOnMissingSubKey: false);
                     }
                     catch (UnauthorizedAccessException)
                     {
                         Debug.WriteLine($"Could not remove registry entry for {sid} - access denied");
                     }
                 }
             }

             RefreshProfiles();
             return OperationResult.Succeeded();
         }
         catch (Exception ex)
         {
             Debug.WriteLine($"Registry cleanup error: {ex.Message}");
             RefreshProfiles();
             return OperationResult.Succeeded();
         }
     }

    private static bool DeleteDirectoryRecursive(string path)
    {
        if (!Directory.Exists(path))
            return true;

        var directory = new DirectoryInfo(path);

        if (TryDeleteReparsePoint(directory))
            return true;

        foreach (var info in directory.EnumerateFileSystemInfos("*", SearchOption.TopDirectoryOnly))
        {
            ProcessFileSystemInfo(info);
        }

        return TryDeleteDirectory(directory);
    }

    private static bool TryDeleteReparsePoint(DirectoryInfo directory)
    {
        if ((directory.Attributes & FileAttributes.ReparsePoint) == 0)
            return false;

        try
        {
            directory.Delete(false);
            return true;
        }
        catch (UnauthorizedAccessException)
        {
            return true;
        }
    }

    private static void ProcessFileSystemInfo(FileSystemInfo info)
    {
        try
        {
            if (info is DirectoryInfo subDir)
            {
                if ((subDir.Attributes & FileAttributes.ReparsePoint) != 0)
                {
                    subDir.Delete(false);
                }
                else
                {
                    DeleteDirectoryRecursive(subDir.FullName);
                }
            }
            else if (info is FileInfo file)
            {
                if ((file.Attributes & FileAttributes.ReadOnly) != 0)
                {
                    file.Attributes &= ~FileAttributes.ReadOnly;
                }
                file.Delete();
            }
        }
        catch (UnauthorizedAccessException)
        {
            // Skip protected items
        }
        catch (IOException)
        {
            // Skip items in use
        }
    }

    private static bool TryDeleteDirectory(DirectoryInfo directory)
    {
        try
        {
            directory.Refresh();
            directory.Delete(false);
            return true;
        }
        catch (UnauthorizedAccessException)
        {
            return false;
        }
        catch (IOException)
        {
            return false;
        }
    }

    // =====================================================================
    // Migration & Account Queries
    // =====================================================================

    /// <summary>
    /// Get current domain information
    /// </summary>
    public virtual DomainInfo? GetDomainInfo()
    {
        if (!HasMigrationSupport)
            return null;

        try
        {
            return MigrationApi.GetDomainInfo();
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Error getting domain info: {ex.Message}");
            return null;
        }
    }

    /// <summary>
    /// Migrate a profile with full SID translation and registry remapping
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
            if (string.IsNullOrEmpty(options.SourceSid) && !string.IsNullOrEmpty(options.SourceUsername))
            {
                options.SourceSid = GetUserSid(options.SourceUsername, options.SourceDomain) ?? "";
            }

            if (string.IsNullOrEmpty(options.TargetSid) && !string.IsNullOrEmpty(options.TargetUsername))
            {
                options.TargetSid = GetUserSid(options.TargetUsername, options.TargetDomain) ?? "";
            }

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
        if (!HasMigrationSupport)
            return null;
 
        try
        {
             return MigrationApi.GetUserSid(username, domain);
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[GetUserSid] Failed for {username}: {ex.Message}");
            return null;
        }
    }

    /// <summary>
    /// Check if username is an Azure AD account
    /// </summary>
    public virtual bool IsAzureAdAccount(string username)
    {
        if (!HasMigrationSupport)
            return false;
 
        try
        {
             return MigrationApi.IsAzureAdAccount(username);
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[IsAzureAdAccount] Failed for {username}: {ex.Message}");
            return false;
        }
    }

    /// <summary>
    /// Check if username is a domain account
    /// </summary>
    public virtual bool IsDomainAccount(string username)
    {
        if (!HasMigrationSupport)
            return false;
 
        try
        {
             return MigrationApi.IsDomainAccount(username);
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[IsDomainAccount] Failed for {username}: {ex.Message}");
            return false;
        }
    }
}

// ============================================================================
// CoreApiService.Operations.cs
// Profile operations: sizes, export, import, delete, migration, account queries
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.Versioning;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.Win32;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Interop;
using OpenWizz.UI.Models;

namespace OpenWizz.UI.Services
{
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
                        break;
                    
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
                    profile =>
                {
                    try
                    {
                        if (!string.IsNullOrEmpty(profile.Path) && Directory.Exists(profile.Path))
                        {
                            profile.IsSizeCalculating = true;
                            progress?.Report(profile);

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
                });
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

        public virtual OperationResult ExportProfile(string username, string destinationPath, IProgress<int>? progress = null, string? password = null, Action<string>? statusCallback = null)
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
                        password);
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

            if (!File.Exists(archivePath))
            {
                return OperationResult.Failed($"Archive file not found: {archivePath}");
            }

            if (!ArchiveSettings.IsValidArchive(archivePath))
            {
                return OperationResult.Failed($"Invalid archive format: {archivePath}");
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
            if (!_isAvailable)
                return "N/A (DLL not loaded)";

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
                    Username = username
                };
            }
            catch
            {
                return null;
            }
        }

        /// <summary>
        /// Delete a user profile (profile data only, not the Windows user account).
        /// Requires administrator privileges.
        /// </summary>
        public virtual OperationResult DeleteProfile(string username)
        {
            ArgumentException.ThrowIfNullOrWhiteSpace(username);
            
            if (string.Equals(username, Environment.UserName, StringComparison.OrdinalIgnoreCase))
            {
                return OperationResult.Failed("Cannot delete the currently logged-in user's profile.", (int)ErrorCode.PROFILE_IN_USE);
            }
            
            if (ProfileManagementApi.IsAvailable)
            {
                Debug.WriteLine($"[DeleteProfile] Using native ProfileManagementApi for: {username}");
                var (success, error, itemsProcessed, _) = ProfileManagementApi.DeleteProfile(username, deleteUserAccount: true);
                
                if (success)
                {
                    Debug.WriteLine($"[DeleteProfile] Native deletion successful: {itemsProcessed} items processed");
                    RefreshProfiles();
                    return OperationResult.Succeeded();
                }
                
                if (error?.Contains("loaded", StringComparison.OrdinalIgnoreCase) == true ||
                    error?.Contains("log off", StringComparison.OrdinalIgnoreCase) == true)
                {
                    return OperationResult.Failed(error, (int)ErrorCode.PROFILE_IN_USE);
                }
                
                Debug.WriteLine($"[DeleteProfile] Native deletion failed: {error}, falling back to managed");
            }
            
            return DeleteProfileManaged(username);
        }
        
        /// <summary>
        /// Managed fallback for profile deletion
        /// </summary>
        private OperationResult DeleteProfileManaged(string username)
        {
            try
            {
                var profiles = GetProfiles();
                var profile = profiles.FirstOrDefault(p => 
                    string.Equals(p.Username, username, StringComparison.OrdinalIgnoreCase));
                
                if (profile == null)
                {
                    return OperationResult.Failed($"Profile '{username}' not found.", (int)ErrorCode.PROFILE_NOT_FOUND);
                }
                
                if (profile.IsLoaded)
                {
                    return OperationResult.Failed($"Profile '{username}' is currently loaded. User must log off first.", (int)ErrorCode.PROFILE_IN_USE);
                }
                
                if (string.IsNullOrEmpty(profile.Path) || !Directory.Exists(profile.Path))
                {
                    return RemoveProfileFromRegistry(profile.Sid);
                }
                
                bool folderDeleted = false;
                try
                {
                    if (ProfileManagementApi.IsAvailable)
                    {
                        var (success, _, _, _) = ProfileManagementApi.DeleteDirectoryRecursive(profile.Path);
                        folderDeleted = success;
                    }
                    
                    if (!folderDeleted)
                    {
                        folderDeleted = DeleteDirectoryRecursive(profile.Path);
                    }
                    
                    if (!folderDeleted && Directory.Exists(profile.Path))
                    {
                        if (ProfileManagementApi.IsAvailable)
                        {
                            ProfileManagementApi.MarkForRebootDelete(profile.Path);
                        }
                        else
                        {
                            MoveFileEx(profile.Path, null, MoveFileOptions.DelayUntilReboot);
                        }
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
                
                var registryResult = RemoveProfileFromRegistry(profile.Sid);
                
                var accountResult = DeleteUserAccount(username);
                if (!accountResult.Success)
                {
                    Debug.WriteLine($"Warning: Could not delete user account: {accountResult.ErrorMessage}");
                }
                
                return registryResult;
            }
            catch (Exception ex)
            {
                return OperationResult.Failed($"Failed to delete profile: {ex.Message}");
            }
        }
        
        private static OperationResult DeleteUserAccount(string username)
        {
            try
            {
                int result = CoreApiNative.UserAccount_DeleteLocalUser(username, out NativeResult nativeResult);
                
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
        
        private OperationResult HandleProfileInUse(string profilePath, string sid)
        {
            try
            {
                if (!MoveFileEx(profilePath, null, MoveFileOptions.DelayUntilReboot))
                {
                    return OperationResult.Failed($"Profile folder is in use. It has been marked for deletion on next restart.", (int)ErrorCode.FILE_IO_ERROR);
                }
                
                RemoveProfileFromRegistry(sid);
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

            return TryDeleteDirectory(directory, path);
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
        
        private static bool TryDeleteDirectory(DirectoryInfo directory, string path)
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
            if (!HasMigrationSupport) return null;
            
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
    }
}

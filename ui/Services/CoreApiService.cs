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
using System.Text;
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
            
            var baseDir = AppDomain.CurrentDomain.BaseDirectory;
            var expectedLocation = Path.Combine(baseDir, "OpenWizz.dll");
            
            // Try to find the solution root for better guidance
            var solutionRoot = TryFindSolutionRoot(baseDir);
            var sourceDllPath = solutionRoot != null 
                ? Path.Combine(solutionRoot, "x64", "Debug", "OpenWizz.dll")
                : "(Solution Root)\\x64\\Debug\\OpenWizz.dll";
            
            return
            [
                "1. Copy OpenWizz.dll to the application directory:",
                $"   Target: {expectedLocation}",
                $"   Source: {sourceDllPath}",
                "",
                "2. Or build the C++ project and copy automatically:",
                "   - In Visual Studio, right-click the 'dll' project",
                "   - Select Build Events -> Post-Build Event",
                $"   - Add: xcopy /Y \"$(TargetPath)\" \"{baseDir}\"",
                "",
                "3. Verify Visual C++ Redistributable 2022 (x64) is installed",
                "4. Ensure the 'dll' project is built in x64 (not x86) configuration",
                "5. Check Windows Event Viewer (Application logs) for detailed DLL loading errors"
            ];
        }
        
        /// <summary>
        /// Try to find the solution root directory by looking for .sln files
        /// </summary>
        private static string? TryFindSolutionRoot(string startPath)
        {
            try
            {
                var current = new DirectoryInfo(startPath);
                
                // Go up max 10 levels to find .sln file
                for (int i = 0; i < 10 && current != null; i++)
                {
                    if (current.GetFiles("*.sln").Length > 0)
                        return current.FullName;
                    
                    current = current.Parent;
                }
            }
            catch
            {
                // Ignore errors
            }
            
            return null;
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
        OperationResult ExportProfile(string username, string destinationPath, IProgress<int>? progress = null, string? password = null, Action<string>? statusCallback = null);
        
        /// <summary>
        /// Import profile from archive
        /// </summary>
        /// <param name="archivePath">Archive to import</param>
        /// <param name="destinationUser">Target username</param>
        /// <param name="progress">Progress callback</param>
        /// <param name="password">Optional decryption password (null = no password)</param>
        /// <param name="accountPassword">Optional Windows session password for the new account</param>
        /// <returns>Operation result</returns>
        OperationResult ImportProfile(string archivePath, string destinationUser, IProgress<int>? progress = null, string? password = null, string? accountPassword = null, Action<string>? statusCallback = null);
        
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
    public partial class CoreApiService : ICoreApiService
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
            
            // Primary location - same directory as the executable
            var dllPath = Path.Combine(baseDir, DllName);
            searchedPaths.Add(dllPath);
            if (File.Exists(dllPath))
                return dllPath;

            // Development paths - handle both classic and .NET 10 RID-specific output structures
            // .NET 10 with RID creates deep paths like: bin/x64/Debug/net10.0-windows.../win-x64/
            // We need to go up more levels to reach the solution root
            string[] possiblePaths = [
                // .NET 10 RID-specific paths (go up from win-x64/net10.0-.../Debug/x64/bin/)
                Path.Combine(baseDir, "..", "..", "..", "..", "..", "x64", "Debug", DllName),      // 5 levels up
                Path.Combine(baseDir, "..", "..", "..", "..", "..", "x64", "Release", DllName),
                Path.Combine(baseDir, "..", "..", "..", "..", "..", "dll", "x64", "Debug", DllName),
                Path.Combine(baseDir, "..", "..", "..", "..", "..", "dll", "x64", "Release", DllName),
                
                // .NET 10 RID-specific with 6 levels (some build configs)
                Path.Combine(baseDir, "..", "..", "..", "..", "..", "..", "x64", "Debug", DllName),
                Path.Combine(baseDir, "..", "..", "..", "..", "..", "..", "x64", "Release", DllName),
                
                // Classic .NET paths (3 levels up from bin/Debug/net10.0/)
                Path.Combine(baseDir, "..", "..", "..", "dll", "x64", "Release", DllName),
                Path.Combine(baseDir, "..", "..", "..", "dll", "x64", "Debug", DllName),
                Path.Combine(baseDir, "..", "..", "..", "x64", "Release", DllName),
                Path.Combine(baseDir, "..", "..", "..", "x64", "Debug", DllName),
                
                // Additional common development paths
                Path.Combine(baseDir, "x64", "Release", DllName),
                Path.Combine(baseDir, "x64", "Debug", DllName),
                Path.Combine(baseDir, "..", "x64", "Release", DllName),
                Path.Combine(baseDir, "..", "x64", "Debug", DllName),
                Path.Combine(baseDir, "..", "..", "x64", "Release", DllName),
                Path.Combine(baseDir, "..", "..", "x64", "Debug", DllName),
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
                _coreApi?.Dispose();
                _cachedProfiles?.Clear();
            }

            _disposed = true;
        }
    }
}

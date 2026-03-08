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
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net.Http;
using System.Threading.Tasks;
using System.Windows;
using OpenWizz.UI.Views;

namespace OpenWizz.UI.Services
{
    public enum DependencyStatus
    {
        Available,
        Missing,
        Outdated,
        InstallPending
    }

    public enum DependencyType
    {
        Required,       // Critical - app won't work without it
        Optional,       // Nice to have - features will be disabled
        Recommended     // Should have - warnings shown but app works
    }

    public class DependencyInfo
    {
        public string Name { get; set; } = string.Empty;
        public string Description { get; set; } = string.Empty;
        public string Version { get; set; } = string.Empty;
        public string LatestVersion { get; set; } = string.Empty;
        public DependencyStatus Status { get; set; }
        public DependencyType Type { get; set; }
        public string InstallInstructions { get; set; } = string.Empty;
        public bool CanAutoInstall { get; set; }
        public string FeatureAffected { get; set; } = string.Empty;
        public string DownloadUrl { get; set; } = string.Empty;
        public DateTime? LastChecked { get; set; }
        
        /// <summary>
        /// Returns true if an update is available (installed version is older than latest)
        /// </summary>
        public bool HasUpdate => 
            Status == DependencyStatus.Available && 
            !string.IsNullOrEmpty(LatestVersion) && 
            !string.IsNullOrEmpty(Version) &&
            CompareVersions(Version, LatestVersion) < 0;
        
        /// <summary>
        /// Compare two version strings (e.g., "1.5.5" vs "1.5.6")
        /// Returns: -1 if v1 &lt; v2, 0 if equal, 1 if v1 &gt; v2
        /// </summary>
        private static int CompareVersions(string v1, string v2)
        {
            // Remove 'v' prefix if present
            v1 = v1.TrimStart('v', 'V');
            v2 = v2.TrimStart('v', 'V');
            
            var parts1 = v1.Split('.', '-');
            var parts2 = v2.Split('.', '-');
            
            int maxParts = Math.Max(parts1.Length, parts2.Length);
            
            for (int i = 0; i < maxParts; i++)
            {
                int num1 = i < parts1.Length && int.TryParse(parts1[i], out int p1) ? p1 : 0;
                int num2 = i < parts2.Length && int.TryParse(parts2[i], out int p2) ? p2 : 0;
                
                if (num1 < num2) return -1;
                if (num1 > num2) return 1;
            }
            
            return 0;
        }
    }

    public class DependencyManagerService
    {
        private static readonly Dictionary<string, DependencyInfo> _dependencyCache = new();
        private static bool _initialized = false;
        
        // GitHub API URLs for checking latest versions
        private const string ZstdReleasesApiUrl = "https://api.github.com/repos/facebook/zstd/releases/latest";
        
        // Current bundled/expected versions
        private const string CurrentZstdVersion = "1.5.6";

        /// <summary>
        /// Check all dependencies at startup
        /// </summary>
        public static async Task<List<DependencyInfo>> CheckAllDependenciesAsync()
        {
            if (!_initialized)
            {
                await InitializeCacheAsync();
                _initialized = true;
            }

            return _dependencyCache.Values.ToList();
        }
        
        /// <summary>
        /// Check for updates for all dependencies (calls GitHub API)
        /// </summary>
        public static async Task CheckForUpdatesAsync()
        {
            try
            {
                // Check Zstd updates
                var latestZstdVersion = await GetLatestZstdVersionAsync();
                if (!string.IsNullOrEmpty(latestZstdVersion) && _dependencyCache.TryGetValue("zstd", out var zstdInfo))
                {
                    zstdInfo.LatestVersion = latestZstdVersion;
                    zstdInfo.LastChecked = DateTime.UtcNow;
                    
                    // If installed but outdated, mark as such
                    if (zstdInfo.Status == DependencyStatus.Available && zstdInfo.HasUpdate)
                    {
                        zstdInfo.Status = DependencyStatus.Outdated;
                    }
                }
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"[DependencyManager] Failed to check for updates: {ex.Message}");
            }
        }
        
        /// <summary>
        /// Get the latest Zstandard version from GitHub
        /// </summary>
        private static async Task<string?> GetLatestZstdVersionAsync()
        {
            try
            {
                using var httpClient = new HttpClient { Timeout = TimeSpan.FromSeconds(10) };
                httpClient.DefaultRequestHeaders.UserAgent.ParseAdd("OpenWizz/1.0");
                httpClient.DefaultRequestHeaders.Accept.ParseAdd("application/vnd.github.v3+json");
                
                var response = await httpClient.GetStringAsync(ZstdReleasesApiUrl);
                
                // Parse JSON manually to avoid System.Text.Json dependency issues
                // Looking for "tag_name": "v1.5.6" pattern
                var tagMatch = System.Text.RegularExpressions.Regex.Match(response, @"""tag_name"":\s*""([^""]+)""");
                if (tagMatch.Success)
                {
                    return tagMatch.Groups[1].Value.TrimStart('v', 'V');
                }
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"[DependencyManager] Failed to get latest Zstd version: {ex.Message}");
            }
            
            return null;
        }

        /// <summary>
        /// Check if Zstd compression library is available.
        /// Zstd is bundled with the installer by default.
        /// If missing (corrupted install), it can be downloaded.
        /// If outdated, it can be updated when online.
        /// </summary>
        public static DependencyInfo CheckZstdLibrary()
        {
            // Check if zstd.dll exists in the application directory
            string appDir = AppDomain.CurrentDomain.BaseDirectory;
            string zstdPath = Path.Combine(appDir, "zstd.dll");
            string libZstdPath = Path.Combine(appDir, "libzstd.dll");
            
            // Check both possible DLL names
            bool isAvailable = File.Exists(zstdPath) || File.Exists(libZstdPath);
            string? installedVersion = null;
            
            // Try to get installed version from file version info
            if (isAvailable)
            {
                try
                {
                    string dllPath = File.Exists(zstdPath) ? zstdPath : libZstdPath;
                    var versionInfo = FileVersionInfo.GetVersionInfo(dllPath);
                    if (!string.IsNullOrEmpty(versionInfo.ProductVersion))
                    {
                        installedVersion = versionInfo.ProductVersion.Split(' ', '+')[0];
                    }
                    else if (!string.IsNullOrEmpty(versionInfo.FileVersion))
                    {
                        installedVersion = versionInfo.FileVersion;
                    }
                }
                catch
                {
                    // Ignore version detection errors
                }
            }

            var info = new DependencyInfo
            {
                Name = "Zstandard Compression",
                Description = "Required compression library for .wizz.zst archive format (bundled with installer)",
                Version = installedVersion ?? CurrentZstdVersion,
                LatestVersion = CurrentZstdVersion,
                Type = DependencyType.Required,
                FeatureAffected = "Export/Import Operations",
                CanAutoInstall = true, // Can download from GitHub if missing or outdated
                DownloadUrl = $"https://github.com/facebook/zstd/releases/download/v{CurrentZstdVersion}/zstd-v{CurrentZstdVersion}-win64.zip",
                InstallInstructions = "Zstandard is bundled with the installer. Updates can be downloaded automatically.",
                LastChecked = DateTime.UtcNow
            };

            if (isAvailable)
            {
                info.Status = DependencyStatus.Available;
                info.InstallInstructions = "Zstandard is installed. Updates will be checked automatically.";
            }
            else
            {
                // Missing (corrupted install or manual extraction) - offer to download
                info.Status = DependencyStatus.Missing;
                info.InstallInstructions = "Zstandard is missing. Click Install to download automatically, or reinstall the application.";
            }

            return info;
        }
        
        /// <summary>
        /// Check if Zstd needs an update and optionally auto-update if online
        /// </summary>
        public static async Task<bool> CheckAndUpdateZstdAsync(bool autoUpdate = true, Window? ownerWindow = null)
        {
            try
            {
                // Check if we have internet connectivity
                if (!await IsOnlineAsync())
                {
                    Debug.WriteLine("[DependencyManager] Offline - skipping Zstd update check");
                    return false;
                }
                
                // Get latest version from GitHub
                var latestVersion = await GetLatestZstdVersionAsync();
                if (string.IsNullOrEmpty(latestVersion))
                {
                    Debug.WriteLine("[DependencyManager] Could not determine latest Zstd version");
                    return false;
                }
                
                // Check installed version
                var zstdInfo = CheckZstdLibrary();
                
                if (zstdInfo.Status == DependencyStatus.Missing)
                {
                    // Not installed - download it
                    if (autoUpdate)
                    {
                        Debug.WriteLine("[DependencyManager] Zstd missing - downloading...");
                        return await DownloadAndInstallZstdSilentAsync(latestVersion);
                    }
                    return false;
                }
                
                // Compare versions
                if (CompareVersionStrings(zstdInfo.Version, latestVersion) < 0)
                {
                    Debug.WriteLine($"[DependencyManager] Zstd update available: {zstdInfo.Version} -> {latestVersion}");
                    
                    if (autoUpdate)
                    {
                        // Update cache info
                        zstdInfo.LatestVersion = latestVersion;
                        zstdInfo.Status = DependencyStatus.Outdated;
                        _dependencyCache["zstd"] = zstdInfo;
                        
                        // Auto-update silently
                        return await DownloadAndInstallZstdSilentAsync(latestVersion);
                    }
                    
                    return true; // Update available but not applied
                }
                
                Debug.WriteLine($"[DependencyManager] Zstd is up to date: {zstdInfo.Version}");
                return false;
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"[DependencyManager] Zstd update check failed: {ex.Message}");
                return false;
            }
        }
        
        /// <summary>
        /// Download and install Zstd silently (no UI dialogs)
        /// </summary>
        private static async Task<bool> DownloadAndInstallZstdSilentAsync(string version)
        {
            try
            {
                Debug.WriteLine($"[DependencyManager] Downloading Zstd v{version} silently...");
                
                using var httpClient = new HttpClient { Timeout = TimeSpan.FromMinutes(2) };
                httpClient.DefaultRequestHeaders.UserAgent.ParseAdd("OpenWizz/1.0");
                
                string downloadUrl = $"https://github.com/facebook/zstd/releases/download/v{version}/zstd-v{version}-win64.zip";
                string tempZipPath = Path.Combine(Path.GetTempPath(), $"zstd-v{version}-win64.zip");
                string extractPath = Path.Combine(Path.GetTempPath(), $"zstd-extract-{Guid.NewGuid():N}");
                string appDir = AppDomain.CurrentDomain.BaseDirectory;

                // Download the ZIP file
                var response = await httpClient.GetAsync(downloadUrl);
                response.EnsureSuccessStatusCode();
                
                using (var contentStream = await response.Content.ReadAsStreamAsync())
                using (var fileStream = new FileStream(tempZipPath, FileMode.Create, FileAccess.Write, FileShare.None))
                {
                    await contentStream.CopyToAsync(fileStream);
                }

                // Clean up any previous extraction
                if (Directory.Exists(extractPath))
                {
                    Directory.Delete(extractPath, true);
                }

                // Extract the ZIP file
                ZipFile.ExtractToDirectory(tempZipPath, extractPath);

                // Find the DLL in the extracted folder
                string? dllPath = Directory.GetFiles(extractPath, "zstd.dll", SearchOption.AllDirectories)
                    .FirstOrDefault();
                
                if (string.IsNullOrEmpty(dllPath))
                {
                    dllPath = Directory.GetFiles(extractPath, "libzstd.dll", SearchOption.AllDirectories)
                        .FirstOrDefault();
                }

                if (string.IsNullOrEmpty(dllPath))
                {
                    Debug.WriteLine("[DependencyManager] Could not find zstd.dll in downloaded package");
                    return false;
                }

                // Copy to application directory
                string targetPath = Path.Combine(appDir, Path.GetFileName(dllPath));
                
                // Try to copy (may fail if DLL is in use)
                try
                {
                    File.Copy(dllPath, targetPath, overwrite: true);
                }
                catch (IOException)
                {
                    // DLL in use - schedule for next restart
                    string pendingPath = targetPath + ".pending";
                    File.Copy(dllPath, pendingPath, overwrite: true);
                    Debug.WriteLine("[DependencyManager] Zstd update pending - will apply on next restart");
                    return true;
                }

                // Cleanup temp files
                try 
                { 
                    File.Delete(tempZipPath); 
                    Directory.Delete(extractPath, true);
                } 
                catch { /* Ignore cleanup errors */ }

                Debug.WriteLine($"[DependencyManager] Zstd v{version} installed successfully");
                
                // Refresh cache
                _dependencyCache["zstd"] = CheckZstdLibrary();
                
                return true;
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"[DependencyManager] Silent Zstd install failed: {ex.Message}");
                return false;
            }
        }
        
        /// <summary>
        /// Check if we have internet connectivity
        /// </summary>
        private static async Task<bool> IsOnlineAsync()
        {
            try
            {
                using var httpClient = new HttpClient { Timeout = TimeSpan.FromSeconds(5) };
                httpClient.DefaultRequestHeaders.UserAgent.ParseAdd("OpenWizz/1.0");
                
                // Try to reach GitHub (our download source)
                var response = await httpClient.GetAsync("https://api.github.com", HttpCompletionOption.ResponseHeadersRead);
                return response.IsSuccessStatusCode;
            }
            catch
            {
                return false;
            }
        }
        
        /// <summary>
        /// Compare two version strings
        /// </summary>
        private static int CompareVersionStrings(string v1, string v2)
        {
            v1 = v1.TrimStart('v', 'V');
            v2 = v2.TrimStart('v', 'V');
            
            var parts1 = v1.Split('.', '-');
            var parts2 = v2.Split('.', '-');
            
            int maxParts = Math.Max(parts1.Length, parts2.Length);
            
            for (int i = 0; i < maxParts; i++)
            {
                int num1 = i < parts1.Length && int.TryParse(parts1[i], out int p1) ? p1 : 0;
                int num2 = i < parts2.Length && int.TryParse(parts2[i], out int p2) ? p2 : 0;
                
                if (num1 < num2) return -1;
                if (num1 > num2) return 1;
            }
            
            return 0;
        }

        /// <summary>
        /// Check if a specific feature is available
        /// </summary>
        public static bool IsFeatureAvailable(string featureName)
        {
            if (!_initialized)
            {
                // Synchronously check only the required dependency
                InitializeCacheAsync().GetAwaiter().GetResult();
                _initialized = true;
            }

            var dependency = _dependencyCache.Values
                .FirstOrDefault(d => d.FeatureAffected.Equals(featureName, StringComparison.OrdinalIgnoreCase));

            return dependency == null || dependency.Status == DependencyStatus.Available;
        }
        
        /// <summary>
        /// Force refresh of all dependency checks
        /// </summary>
        public static async Task RefreshAllDependenciesAsync()
        {
            _initialized = false;
            _dependencyCache.Clear();
            await CheckAllDependenciesAsync();
            await CheckForUpdatesAsync();
        }
        
        /// <summary>
        /// Get summary of dependencies that have updates available
        /// </summary>
        public static List<DependencyInfo> GetDependenciesWithUpdates()
        {
            return _dependencyCache.Values
                .Where(d => d.HasUpdate || d.Status == DependencyStatus.Outdated)
                .ToList();
        }
        
        /// <summary>
        /// Check if any required dependencies are missing
        /// </summary>
        public static bool HasMissingRequiredDependencies()
        {
            return _dependencyCache.Values
                .Any(d => d.Type == DependencyType.Required && d.Status == DependencyStatus.Missing);
        }
        
        /// <summary>
        /// Get the Zstd dependency info (for UI display)
        /// </summary>
        public static DependencyInfo? GetZstdDependency()
        {
            _dependencyCache.TryGetValue("zstd", out var info);
            return info;
        }

        /// <summary>
        /// Show dependency notification to user
        /// </summary>
        public static async Task<bool> NotifyUserAboutMissingDependencyAsync(
            DependencyInfo dependency, 
            Window? ownerWindow = null)
        {
            if (dependency.Status == DependencyStatus.Available)
            {
                return true; // Already available, no action needed
            }

            string message = $"{dependency.Name} is not installed.\n\n" +
                           $"Description: {dependency.Description}\n\n" +
                           $"This affects: {dependency.FeatureAffected}\n\n";

            if (dependency.CanAutoInstall)
            {
                message += "Would you like OpenWizz to download and install it automatically?\n\n" +
                          "(You can also install it manually later)";

                var result = ModernMessageBox.Show(
                    message,
                    "Missing Dependency",
                    ModernMessageBoxType.Question,
                    ModernMessageBoxButtons.YesNo,
                    ownerWindow);

                if (result == ModernMessageBoxResult.Yes)
                {
                    // Attempt auto-install
                    return await AttemptAutoInstallAsync(dependency, ownerWindow);
                }
            }
            else
            {
                message += $"Installation instructions:\n{dependency.InstallInstructions}";

                ModernMessageBox.Show(
                    message,
                    "Manual Installation Required",
                    ModernMessageBoxType.Information,
                    ModernMessageBoxButtons.OK,
                    ownerWindow);
            }

            return false; // User declined or manual install required
        }

        /// <summary>
        /// Get all missing optional dependencies
        /// </summary>
        public static async Task<List<DependencyInfo>> GetMissingOptionalDependenciesAsync()
        {
            var allDeps = await CheckAllDependenciesAsync();
            return allDeps
                .Where(d => d.Status == DependencyStatus.Missing && d.Type == DependencyType.Optional)
                .ToList();
        }

        /// <summary>
        /// Get all missing required dependencies
        /// </summary>
        public static async Task<List<DependencyInfo>> GetMissingRequiredDependenciesAsync()
        {
            var allDeps = await CheckAllDependenciesAsync();
            return allDeps
                .Where(d => d.Status == DependencyStatus.Missing && d.Type == DependencyType.Required)
                .ToList();
        }

        #region Private Methods

        private static async Task InitializeCacheAsync()
        {
            await Task.Run(() =>
            {
                // Check Zstd
                var zstdInfo = CheckZstdLibrary();
                _dependencyCache["zstd"] = zstdInfo;

                // Check VC++ Runtime
                var vcRuntimeInfo = CheckVCRuntime();
                _dependencyCache["vcruntime"] = vcRuntimeInfo;

                // Check Admin Rights
                var adminInfo = CheckAdminRights();
                _dependencyCache["admin"] = adminInfo;
            });
            
            // Trigger update checking in background (don't await - fire and forget)
            _ = Task.Run(async () =>
            {
                try
                {
                    await CheckForUpdatesAsync();
                }
                catch (Exception ex)
                {
                    Debug.WriteLine($"[DependencyManager] Background update check failed: {ex.Message}");
                }
            });
        }

        private static DependencyInfo CheckVCRuntime()
        {
            // Check if VC++ Redistributable is installed
            // Check for vcruntime140.dll in System32
            string systemDir = Environment.GetFolderPath(Environment.SpecialFolder.System);
            string vcRuntimePath = Path.Combine(systemDir, "vcruntime140.dll");
            
            bool isAvailable = File.Exists(vcRuntimePath);
            string? installedVersion = null;
            
            if (isAvailable)
            {
                try
                {
                    var versionInfo = FileVersionInfo.GetVersionInfo(vcRuntimePath);
                    installedVersion = versionInfo.ProductVersion?.Split(' ', '+')[0] ?? versionInfo.FileVersion;
                }
                catch
                {
                    // Ignore version detection errors
                }
            }

            return new DependencyInfo
            {
                Name = "Visual C++ Runtime",
                Description = "Microsoft Visual C++ Redistributable required for native components",
                Version = installedVersion ?? "Unknown",
                Type = DependencyType.Required,
                Status = isAvailable ? DependencyStatus.Available : DependencyStatus.Missing,
                FeatureAffected = "Core Functionality",
                CanAutoInstall = true,
                DownloadUrl = "https://aka.ms/vs/17/release/vc_redist.x64.exe",
                InstallInstructions = "Download and install Visual C++ Redistributable 2022",
                LastChecked = DateTime.UtcNow
            };
        }

        private static DependencyInfo CheckAdminRights()
        {
            bool isAdmin = new System.Security.Principal.WindowsPrincipal(
                System.Security.Principal.WindowsIdentity.GetCurrent())
                .IsInRole(System.Security.Principal.WindowsBuiltInRole.Administrator);

            return new DependencyInfo
            {
                Name = "Administrator Privileges",
                Description = "Required for user account management and profile operations",
                Version = isAdmin ? "Elevated" : "Standard",
                Type = DependencyType.Recommended,
                Status = isAdmin ? DependencyStatus.Available : DependencyStatus.Missing,
                FeatureAffected = "Account Creation, Profile Import/Export",
                CanAutoInstall = false,
                InstallInstructions = "Right-click OpenWizz.exe and select 'Run as Administrator'",
                LastChecked = DateTime.UtcNow
            };
        }

        private static async Task<bool> AttemptAutoInstallAsync(
            DependencyInfo dependency, 
            Window? ownerWindow)
        {
            Views.ProgressDialog? progressWindow = null;

            try
            {
                // Show progress dialog
                progressWindow = new Views.ProgressDialog
                {
                    Owner = ownerWindow,
                    Title = "Installing Dependency",
                    Subtitle = dependency.Name,
                    Message = $"Preparing to download {dependency.Name}...",
                    IsIndeterminate = true
                };

                progressWindow.Show();

                // Download and install based on dependency type
                bool success = false;

                if (dependency.Name.Contains("Zstandard", StringComparison.OrdinalIgnoreCase))
                {
                    success = await DownloadAndInstallZstdAsync(progressWindow);
                }
                else if (dependency.Name.Contains("Visual C++", StringComparison.OrdinalIgnoreCase))
                {
                    success = await DownloadAndInstallVCRuntimeAsync(progressWindow);
                }

                if (success)
                {
                    dependency.Status = DependencyStatus.Available;
                    _dependencyCache[dependency.Name.ToLower()] = dependency;

                    progressWindow.MarkComplete(true, $"{dependency.Name} installed successfully!");
                    await Task.Delay(1500); // Show success message briefly
                    progressWindow.Close();

                    return true;
                }
                else
                {
                    progressWindow.MarkComplete(false, $"Failed to install {dependency.Name}.");
                    
                    ModernMessageBox.Show(
                        $"Failed to install {dependency.Name}.\n\n" +
                        $"You can install it manually:\n{dependency.InstallInstructions}",
                        "Installation Failed",
                        ModernMessageBoxType.Warning,
                        ModernMessageBoxButtons.OK,
                        ownerWindow);

                    progressWindow.Close();
                    return false;
                }
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"Auto-install failed: {ex.Message}");

                progressWindow?.MarkComplete(false, $"Error: {ex.Message}");
                await Task.Delay(1000);
                progressWindow?.Close();

                ModernMessageBox.Show(
                    $"An error occurred during installation:\n{ex.Message}\n\n" +
                    $"Please install manually:\n{dependency.InstallInstructions}",
                    "Installation Error",
                    ModernMessageBoxType.Error,
                    ModernMessageBoxButtons.OK,
                    ownerWindow);

                return false;
            }
        }


        private static async Task<bool> DownloadAndInstallVCRuntimeAsync(Views.ProgressDialog progressDialog)
        {
            try
            {
                progressDialog.UpdateStatus("Downloading Visual C++ Runtime...");
                progressDialog.IsIndeterminate = false;

                using var httpClient = new HttpClient { Timeout = TimeSpan.FromMinutes(10) };
                
                // VC++ Redistributable download URL
                const string vcRuntimeUrl = "https://aka.ms/vs/17/release/vc_redist.x64.exe";
                
                string tempInstallerPath = Path.Combine(Path.GetTempPath(), "vc_redist.x64.exe");

                // Download the installer
                var response = await httpClient.GetAsync(vcRuntimeUrl, HttpCompletionOption.ResponseHeadersRead);
                response.EnsureSuccessStatusCode();

                var totalBytes = response.Content.Headers.ContentLength ?? 0;
                using var contentStream = await response.Content.ReadAsStreamAsync();
                using var fileStream = new FileStream(tempInstallerPath, FileMode.Create, FileAccess.Write, FileShare.None, 8192, true);

                var buffer = new byte[8192];
                long totalRead = 0;
                int bytesRead;

                while ((bytesRead = await contentStream.ReadAsync(buffer, 0, buffer.Length)) > 0)
                {
                    await fileStream.WriteAsync(buffer, 0, bytesRead);
                    totalRead += bytesRead;

                    if (totalBytes > 0)
                    {
                        progressDialog.UpdateProgress(totalRead, totalBytes);
                    }
                }

                fileStream.Close();

                progressDialog.UpdateStatus("Installing Visual C++ Runtime (this may take a few minutes)...");
                progressDialog.IsIndeterminate = true;

                // Run the installer silently
                var startInfo = new ProcessStartInfo
                {
                    FileName = tempInstallerPath,
                    Arguments = "/install /quiet /norestart",
                    UseShellExecute = false,
                    CreateNoWindow = true
                };

                using var process = Process.Start(startInfo);
                if (process != null)
                {
                    await process.WaitForExitAsync();
                    
                    // Check exit code
                    if (process.ExitCode == 0 || process.ExitCode == 3010) // 3010 = success, reboot required
                    {
                        // Cleanup temp file
                        try { File.Delete(tempInstallerPath); } catch { /* Ignore cleanup errors */ }

                        progressDialog.UpdateStatus("Installation complete!");
                        return true;
                    }
                    else
                    {
                        progressDialog.UpdateStatus($"Installer exited with code: {process.ExitCode}");
                        return false;
                    }
                }

                return false;
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"Failed to install VC++ Runtime: {ex.Message}");
                progressDialog.UpdateStatus($"Installation failed: {ex.Message}");
                return false;
            }
        }

        private static async Task<bool> DownloadAndInstallZstdAsync(Views.ProgressDialog progressDialog)
        {
            try
            {
                progressDialog.UpdateStatus("Downloading Zstandard library...");
                progressDialog.IsIndeterminate = false;

                using var httpClient = new HttpClient { Timeout = TimeSpan.FromMinutes(5) };
                httpClient.DefaultRequestHeaders.UserAgent.ParseAdd("OpenWizz/1.0");
                
                // Download the zstd release from GitHub
                const string zstdUrl = "https://github.com/facebook/zstd/releases/download/v1.5.6/zstd-v1.5.6-win64.zip";
                
                string tempZipPath = Path.Combine(Path.GetTempPath(), "zstd-win64.zip");
                string extractPath = Path.Combine(Path.GetTempPath(), "zstd-extract");
                string appDir = AppDomain.CurrentDomain.BaseDirectory;

                // Download the ZIP file
                var response = await httpClient.GetAsync(zstdUrl, HttpCompletionOption.ResponseHeadersRead);
                response.EnsureSuccessStatusCode();

                var totalBytes = response.Content.Headers.ContentLength ?? 0;
                using var contentStream = await response.Content.ReadAsStreamAsync();
                using var fileStream = new FileStream(tempZipPath, FileMode.Create, FileAccess.Write, FileShare.None, 8192, true);

                var buffer = new byte[8192];
                long totalRead = 0;
                int bytesRead;

                while ((bytesRead = await contentStream.ReadAsync(buffer, 0, buffer.Length)) > 0)
                {
                    await fileStream.WriteAsync(buffer, 0, bytesRead);
                    totalRead += bytesRead;

                    if (totalBytes > 0)
                    {
                        progressDialog.UpdateProgress(totalRead, totalBytes);
                    }
                }

                fileStream.Close();

                progressDialog.UpdateStatus("Extracting Zstandard library...");
                progressDialog.IsIndeterminate = true;

                // Clean up any previous extraction
                if (Directory.Exists(extractPath))
                {
                    Directory.Delete(extractPath, true);
                }

                // Extract the ZIP file
                ZipFile.ExtractToDirectory(tempZipPath, extractPath);

                // Find the DLL in the extracted folder
                string? dllPath = Directory.GetFiles(extractPath, "zstd.dll", SearchOption.AllDirectories)
                    .FirstOrDefault();
                
                if (string.IsNullOrEmpty(dllPath))
                {
                    // Try libzstd.dll
                    dllPath = Directory.GetFiles(extractPath, "libzstd.dll", SearchOption.AllDirectories)
                        .FirstOrDefault();
                }

                if (string.IsNullOrEmpty(dllPath))
                {
                    progressDialog.UpdateStatus("Error: Could not find zstd.dll in downloaded package.");
                    return false;
                }

                progressDialog.UpdateStatus("Installing Zstandard library...");

                // Copy to application directory
                string targetPath = Path.Combine(appDir, Path.GetFileName(dllPath));
                File.Copy(dllPath, targetPath, overwrite: true);

                // Cleanup temp files
                try 
                { 
                    File.Delete(tempZipPath); 
                    Directory.Delete(extractPath, true);
                } 
                catch { /* Ignore cleanup errors */ }

                progressDialog.UpdateStatus("Zstandard installed successfully!");
                return true;
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"Failed to install Zstandard: {ex.Message}");
                progressDialog.UpdateStatus($"Installation failed: {ex.Message}");
                return false;
            }
        }

        #endregion
    }
}

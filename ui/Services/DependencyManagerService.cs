// ============================================================================
// DependencyManagerService.cs
// Manages external dependencies and feature availability
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net.Http;
using System.Threading.Tasks;
using System.Windows;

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
        public DependencyStatus Status { get; set; }
        public DependencyType Type { get; set; }
        public string InstallInstructions { get; set; } = string.Empty;
        public bool CanAutoInstall { get; set; }
        public string FeatureAffected { get; set; } = string.Empty;
        public string DownloadUrl { get; set; } = string.Empty;
    }

    public class DependencyManagerService
    {
        private static readonly Dictionary<string, DependencyInfo> _dependencyCache = new();
        private static bool _initialized = false;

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
        /// Check if Zstd compression library is available
        /// </summary>
        public static DependencyInfo CheckZstdLibrary()
        {
            // Check if zstd.dll exists in the application directory
            string appDir = AppDomain.CurrentDomain.BaseDirectory;
            string zstdPath = Path.Combine(appDir, "zstd.dll");

            var info = new DependencyInfo
            {
                Name = "Zstandard Compression Library",
                Description = "High-performance compression library for faster archive creation",
                Version = "1.5.5",
                Type = DependencyType.Optional,
                FeatureAffected = "Advanced Compression",
                CanAutoInstall = true,
                DownloadUrl = "https://github.com/facebook/zstd/releases",
                InstallInstructions = "The application will download and install zstd automatically."
            };

            if (File.Exists(zstdPath))
            {
                info.Status = DependencyStatus.Available;
            }
            else
            {
                info.Status = DependencyStatus.Missing;
            }

            return info;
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

                var result = MessageBox.Show(
                    message,
                    "Missing Dependency",
                    MessageBoxButton.YesNo,
                    MessageBoxImage.Question);

                if (result == MessageBoxResult.Yes)
                {
                    // Attempt auto-install
                    return await AttemptAutoInstallAsync(dependency, ownerWindow);
                }
            }
            else
            {
                message += $"Installation instructions:\n{dependency.InstallInstructions}";

                MessageBox.Show(
                    message,
                    "Manual Installation Required",
                    MessageBoxButton.OK,
                    MessageBoxImage.Information);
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
        }

        private static DependencyInfo CheckVCRuntime()
        {
            // Check if VC++ Redistributable is installed
            // Simple check: Look for vcruntime140.dll
            string systemDir = Environment.GetFolderPath(Environment.SpecialFolder.System);
            string vcRuntimePath = Path.Combine(systemDir, "vcruntime140.dll");

            return new DependencyInfo
            {
                Name = "Visual C++ Runtime",
                Description = "Microsoft Visual C++ Redistributable required for native components",
                Version = "2022",
                Type = DependencyType.Required,
                Status = File.Exists(vcRuntimePath) ? DependencyStatus.Available : DependencyStatus.Missing,
                FeatureAffected = "Core Functionality",
                CanAutoInstall = true,
                DownloadUrl = "https://aka.ms/vs/17/release/vc_redist.x64.exe",
                InstallInstructions = "Download and install Visual C++ Redistributable 2022"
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
                Version = "N/A",
                Type = DependencyType.Recommended,
                Status = isAdmin ? DependencyStatus.Available : DependencyStatus.Missing,
                FeatureAffected = "Account Creation, Profile Import/Export",
                CanAutoInstall = false,
                InstallInstructions = "Right-click OpenWizz.exe and select 'Run as Administrator'"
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
                    success = await DownloadZstdLibraryAsync(progressWindow);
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
                    
                    MessageBox.Show(
                        $"Failed to install {dependency.Name}.\n\n" +
                        $"You can install it manually:\n{dependency.InstallInstructions}",
                        "Installation Failed",
                        MessageBoxButton.OK,
                        MessageBoxImage.Warning);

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

                MessageBox.Show(
                    $"An error occurred during installation:\n{ex.Message}\n\n" +
                    $"Please install manually:\n{dependency.InstallInstructions}",
                    "Installation Error",
                    MessageBoxButton.OK,
                    MessageBoxImage.Error);

                return false;
            }
        }

        private static async Task<bool> DownloadZstdLibraryAsync(Views.ProgressDialog progressDialog)
        {
            try
            {
                progressDialog.UpdateStatus("Downloading Zstandard library...");
                progressDialog.IsIndeterminate = false;

                using var httpClient = new HttpClient { Timeout = TimeSpan.FromMinutes(5) };
                
                // Zstd DLL download URL (Windows x64)
                const string zstdUrl = "https://github.com/facebook/zstd/releases/download/v1.5.5/zstd-v1.5.5-win64.zip";
                
                string appDir = AppDomain.CurrentDomain.BaseDirectory;
                string tempZipPath = Path.Combine(Path.GetTempPath(), "zstd.zip");
                string zstdDllPath = Path.Combine(appDir, "zstd.dll");

                // Download the zip file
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

                progressDialog.UpdateStatus("Extracting files...");
                progressDialog.IsIndeterminate = true;

                // Extract zstd.dll from the zip
                // For simplicity, we'll use System.IO.Compression
                using var archive = System.IO.Compression.ZipFile.OpenRead(tempZipPath);
                var dllEntry = archive.Entries.FirstOrDefault(e => 
                    e.FullName.EndsWith("zstd.dll", StringComparison.OrdinalIgnoreCase) ||
                    e.FullName.EndsWith("libzstd.dll", StringComparison.OrdinalIgnoreCase));

                if (dllEntry != null)
                {
                    dllEntry.ExtractToFile(zstdDllPath, true);
                }
                else
                {
                    // If extraction fails, provide manual instructions
                    progressDialog.UpdateStatus("DLL not found in archive. Manual installation required.");
                    return false;
                }

                // Cleanup temp file
                try { File.Delete(tempZipPath); } catch { /* Ignore cleanup errors */ }

                progressDialog.UpdateStatus("Installation complete!");
                return true;
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"Failed to download Zstd: {ex.Message}");
                progressDialog.UpdateStatus($"Download failed: {ex.Message}");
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

        #endregion
    }
}

// ============================================================================
// DependencyCheckerService.cs
// Service for checking and downloading required dependencies like 7-Zip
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
using System.IO;
using System.Net.Http;
using System.Threading;
using System.Threading.Tasks;

namespace OpenWizz.UI.Services
{
    /// <summary>
    /// Represents a dependency that the application may require
    /// </summary>
    public enum DependencyType
    {
        SevenZip,
        Tar
    }

    /// <summary>
    /// Result of a dependency check
    /// </summary>
    public class DependencyCheckResult
    {
        public DependencyType Type { get; init; }
        public bool IsAvailable { get; init; }
        public string? FoundPath { get; init; }
        public string? Version { get; init; }
        public bool IsPortable { get; init; }
        public string? ErrorMessage { get; init; }
    }

    /// <summary>
    /// Download progress information
    /// </summary>
    public class DownloadProgress
    {
        public long BytesDownloaded { get; set; }
        public long TotalBytes { get; set; }
        public int PercentComplete => TotalBytes > 0 ? (int)((BytesDownloaded * 100) / TotalBytes) : 0;
        public string Status { get; set; } = string.Empty;
    }

    /// <summary>
    /// Service for checking and managing application dependencies
    /// </summary>
    public class DependencyCheckerService
    {
        // 7-Zip download URLs (7zr.exe is standalone console version, ~600KB)
        private const string SevenZipDownloadUrl64 = "https://www.7-zip.org/a/7zr.exe";
        private const string SevenZipAlternateUrl64 = "https://github.com/ip7z/7zip/releases/download/24.09/7zr.exe";
        
        // Expected file sizes for validation (approximate)
        private const long MinSevenZipSize = 500_000;  // ~500KB minimum
        private const long MaxSevenZipSize = 2_000_000; // ~2MB maximum
        
        private static readonly Lazy<DependencyCheckerService> _instance = new(() => new DependencyCheckerService());
        
        /// <summary>
        /// Singleton instance
        /// </summary>
        public static DependencyCheckerService Instance => _instance.Value;
        
        /// <summary>
        /// Get the application's bin directory for portable dependencies
        /// </summary>
        public string PortableBinDirectory
        {
            get
            {
                var baseDir = AppDomain.CurrentDomain.BaseDirectory;
                return Path.Combine(baseDir, "bin");
            }
        }

        /// <summary>
        /// Check if 7-Zip is available (portable or system)
        /// </summary>
        public DependencyCheckResult Check7Zip()
        {
            // Check portable locations first
            var portablePaths = new[]
            {
                Path.Combine(PortableBinDirectory, "7z.exe"),
                Path.Combine(PortableBinDirectory, "7zr.exe"),
                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "7z.exe"),
                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "7zr.exe"),
                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "tools", "7z.exe"),
                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "tools", "7zr.exe"),
            };

            foreach (var path in portablePaths)
            {
                if (File.Exists(path))
                {
                    return new DependencyCheckResult
                    {
                        Type = DependencyType.SevenZip,
                        IsAvailable = true,
                        FoundPath = path,
                        IsPortable = true,
                        Version = GetFileVersion(path)
                    };
                }
            }

            // Check system PATH
            var systemPath = SearchInPath("7z.exe") ?? SearchInPath("7zr.exe");
            if (!string.IsNullOrEmpty(systemPath))
            {
                return new DependencyCheckResult
                {
                    Type = DependencyType.SevenZip,
                    IsAvailable = true,
                    FoundPath = systemPath,
                    IsPortable = false,
                    Version = GetFileVersion(systemPath)
                };
            }

            // Check common installation paths
            var installPaths = new[]
            {
                @"C:\Program Files\7-Zip\7z.exe",
                @"C:\Program Files (x86)\7-Zip\7z.exe",
                Environment.ExpandEnvironmentVariables(@"%PROGRAMFILES%\7-Zip\7z.exe"),
            };

            foreach (var path in installPaths)
            {
                if (File.Exists(path))
                {
                    return new DependencyCheckResult
                    {
                        Type = DependencyType.SevenZip,
                        IsAvailable = true,
                        FoundPath = path,
                        IsPortable = false,
                        Version = GetFileVersion(path)
                    };
                }
            }

            return new DependencyCheckResult
            {
                Type = DependencyType.SevenZip,
                IsAvailable = false,
                ErrorMessage = "7-Zip not found. Install 7-Zip or place 7z.exe/7zr.exe in the application's bin folder."
            };
        }

        /// <summary>
        /// Check if Windows tar.exe is available
        /// </summary>
        public DependencyCheckResult CheckTar()
        {
            var tarPath = SearchInPath("tar.exe");
            
            if (!string.IsNullOrEmpty(tarPath))
            {
                return new DependencyCheckResult
                {
                    Type = DependencyType.Tar,
                    IsAvailable = true,
                    FoundPath = tarPath,
                    IsPortable = false
                };
            }

            // Check System32 explicitly
            var system32Tar = Path.Combine(Environment.SystemDirectory, "tar.exe");
            if (File.Exists(system32Tar))
            {
                return new DependencyCheckResult
                {
                    Type = DependencyType.Tar,
                    IsAvailable = true,
                    FoundPath = system32Tar,
                    IsPortable = false
                };
            }

            return new DependencyCheckResult
            {
                Type = DependencyType.Tar,
                IsAvailable = false,
                ErrorMessage = "tar.exe not found. This is included in Windows 10 1803 and later."
            };
        }

        /// <summary>
        /// Check all dependencies and return results
        /// </summary>
        public Dictionary<DependencyType, DependencyCheckResult> CheckAllDependencies()
        {
            return new Dictionary<DependencyType, DependencyCheckResult>
            {
                { DependencyType.SevenZip, Check7Zip() },
                { DependencyType.Tar, CheckTar() }
            };
        }

        /// <summary>
        /// Download 7-Zip portable (7zr.exe) to the application's bin directory
        /// </summary>
        public async Task<(bool Success, string? FilePath, string? ErrorMessage)> Download7ZipAsync(
            IProgress<DownloadProgress>? progress = null,
            CancellationToken cancellationToken = default)
        {
            var binDir = PortableBinDirectory;
            var targetPath = Path.Combine(binDir, "7zr.exe");

            try
            {
                // Create bin directory if it doesn't exist
                if (!Directory.Exists(binDir))
                {
                    Directory.CreateDirectory(binDir);
                }

                // Try primary URL first, then alternate
                var urls = new[] { SevenZipDownloadUrl64, SevenZipAlternateUrl64 };
                Exception? lastException = null;

                foreach (var url in urls)
                {
                    try
                    {
                        progress?.Report(new DownloadProgress { Status = $"Connecting to {new Uri(url).Host}..." });

                        using var httpClient = new HttpClient();
                        httpClient.Timeout = TimeSpan.FromMinutes(5);
                        httpClient.DefaultRequestHeaders.UserAgent.ParseAdd("OpenWizz/1.0");

                        using var response = await httpClient.GetAsync(url, HttpCompletionOption.ResponseHeadersRead, cancellationToken);
                        response.EnsureSuccessStatusCode();

                        var totalBytes = response.Content.Headers.ContentLength ?? -1;
                        
                        progress?.Report(new DownloadProgress 
                        { 
                            Status = "Downloading 7zr.exe...",
                            TotalBytes = totalBytes
                        });

                        // Download to temp file first
                        var tempPath = targetPath + ".tmp";
                        
                        await using (var contentStream = await response.Content.ReadAsStreamAsync(cancellationToken))
                        await using (var fileStream = new FileStream(tempPath, FileMode.Create, FileAccess.Write, FileShare.None, 8192, true))
                        {
                            var buffer = new byte[8192];
                            long bytesDownloaded = 0;
                            int bytesRead;

                            while ((bytesRead = await contentStream.ReadAsync(buffer, cancellationToken)) > 0)
                            {
                                await fileStream.WriteAsync(buffer.AsMemory(0, bytesRead), cancellationToken);
                                bytesDownloaded += bytesRead;
                                
                                progress?.Report(new DownloadProgress
                                {
                                    BytesDownloaded = bytesDownloaded,
                                    TotalBytes = totalBytes,
                                    Status = $"Downloading... {bytesDownloaded / 1024:N0} KB"
                                });
                            }
                        }

                        // Validate downloaded file
                        var fileInfo = new FileInfo(tempPath);
                        if (fileInfo.Length < MinSevenZipSize || fileInfo.Length > MaxSevenZipSize)
                        {
                            File.Delete(tempPath);
                            throw new InvalidOperationException($"Downloaded file size ({fileInfo.Length}) is outside expected range");
                        }

                        // Move to final location
                        if (File.Exists(targetPath))
                        {
                            File.Delete(targetPath);
                        }
                        File.Move(tempPath, targetPath);

                        progress?.Report(new DownloadProgress
                        {
                            BytesDownloaded = fileInfo.Length,
                            TotalBytes = fileInfo.Length,
                            Status = "Download complete!"
                        });

                        return (true, targetPath, null);
                    }
                    catch (Exception ex) when (ex is not OperationCanceledException)
                    {
                        lastException = ex;
                        System.Diagnostics.Debug.WriteLine($"Download from {url} failed: {ex.Message}");
                        // Try next URL
                    }
                }

                // All URLs failed
                return (false, null, $"Failed to download 7-Zip: {lastException?.Message}");
            }
            catch (OperationCanceledException)
            {
                // Clean up partial download
                var tempPath = targetPath + ".tmp";
                if (File.Exists(tempPath))
                {
                    try { File.Delete(tempPath); } catch { }
                }
                return (false, null, "Download cancelled");
            }
            catch (Exception ex)
            {
                return (false, null, $"Failed to download 7-Zip: {ex.Message}");
            }
        }

        /// <summary>
        /// Check if an archive requires 7-Zip (based on extension)
        /// </summary>
        public bool ArchiveRequires7Zip(string archivePath)
        {
            if (string.IsNullOrEmpty(archivePath))
                return false;

            var fileName = Path.GetFileName(archivePath).ToLowerInvariant();
            return fileName.EndsWith(".7z") || 
                   fileName.EndsWith(".wizz.7z");
        }

        /// <summary>
        /// Search for an executable in the system PATH
        /// </summary>
        private static string? SearchInPath(string fileName)
        {
            var pathEnv = Environment.GetEnvironmentVariable("PATH");
            if (string.IsNullOrEmpty(pathEnv))
                return null;

            var paths = pathEnv.Split(Path.PathSeparator, StringSplitOptions.RemoveEmptyEntries);
            
            foreach (var path in paths)
            {
                try
                {
                    var fullPath = Path.Combine(path.Trim(), fileName);
                    if (File.Exists(fullPath))
                        return fullPath;
                }
                catch
                {
                    // Invalid path, continue
                }
            }

            return null;
        }

        /// <summary>
        /// Get file version information
        /// </summary>
        private static string? GetFileVersion(string filePath)
        {
            try
            {
                var versionInfo = System.Diagnostics.FileVersionInfo.GetVersionInfo(filePath);
                return versionInfo.FileVersion;
            }
            catch
            {
                return null;
            }
        }
    }
}

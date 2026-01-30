// ============================================================================
// ZstdLibraryManager.cs
// Manages optional zstd library download and installation
//
// Purpose:
// - Check if zstd library is installed
// - Download zstd library from official sources
// - Trigger application restart after installation
//
// Copyright (c) 2025 - OpenWizz
// ============================================================================

using System;
using System.Diagnostics;
using System.IO;
using System.Net.Http;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;

namespace OpenWizz.UI.Services;

/// <summary>
/// Manages optional zstd library for compression
/// </summary>
public static class ZstdLibraryManager
{
    private const string ZstdLibraryFileName = "libzstd.dll";
    
    // Using a specific version URL instead of "latest" for stability and reproducibility
    // Version 1.5.6 is stable and well-tested as of 2025
    // Update this URL when intentionally upgrading zstd version
    private const string ZstdDownloadUrl = "https://github.com/facebook/zstd/releases/download/v1.5.6/zstd-v1.5.6-win64.zip";
    
    /// <summary>
    /// Check if zstd library is available
    /// </summary>
    public static bool IsZstdAvailable()
    {
        string appDir = AppDomain.CurrentDomain.BaseDirectory;
        string zstdPath = Path.Combine(appDir, ZstdLibraryFileName);
        
        return File.Exists(zstdPath);
    }
    
    /// <summary>
    /// Check if compression features should be enabled in UI
    /// This is the main method to call from UI code
    /// </summary>
    public static bool IsCompressionAvailable() => IsZstdAvailable();
    
    /// <summary>
    /// Get user-friendly status message
    /// </summary>
    public static string GetStatusMessage()
    {
        if (IsZstdAvailable())
        {
            return "Zstd compression library is installed and ready";
        }
        return "Zstd compression library is not installed. Click to download.";
    }
    
    /// <summary>
    /// Get the path where zstd library should be installed
    /// </summary>
    public static string GetZstdInstallPath()
    {
        string appDir = AppDomain.CurrentDomain.BaseDirectory;
        return Path.Combine(appDir, ZstdLibraryFileName);
    }
    
    /// <summary>
    /// Download and install zstd library
    /// </summary>
    /// <param name="progress">Progress reporter for download status</param>
    /// <param name="cancellationToken">Cancellation token</param>
    /// <returns>True if installation succeeded</returns>
    public static async Task<bool> DownloadAndInstallAsync(
        IProgress<string>? progress = null,
        CancellationToken cancellationToken = default)
    {
        try
        {
            progress?.Report("Starting zstd library download...");
            
            string tempZipPath = Path.Combine(Path.GetTempPath(), "zstd_download.zip");
            string extractPath = Path.Combine(Path.GetTempPath(), "zstd_extract");
            
            
            // Download zstd library
            progress?.Report("Downloading zstd library...");
            using var httpClient = new HttpClient();
            httpClient.Timeout = TimeSpan.FromMinutes(5);
            
            using var response = await httpClient.GetAsync(ZstdDownloadUrl, 
                HttpCompletionOption.ResponseHeadersRead, 
                cancellationToken).ConfigureAwait(false);
            response.EnsureSuccessStatusCode();
            
            await using var fileStream = File.Create(tempZipPath);
            await response.Content.CopyToAsync(fileStream, cancellationToken).ConfigureAwait(false);
            
            progress?.Report("Extracting zstd library...");
            
            // Extract the zip file
            if (Directory.Exists(extractPath))
            {
                Directory.Delete(extractPath, true);
            }
            Directory.CreateDirectory(extractPath);
            
            System.IO.Compression.ZipFile.ExtractToDirectory(tempZipPath, extractPath);
            
            // Find libzstd.dll in extracted files
            string? zstdDllPath = FindZstdDll(extractPath);
            
            if (zstdDllPath == null)
            {
                progress?.Report("Error: Could not find libzstd.dll in downloaded package");
                return false;
            }
            
            // Copy to application directory
            string installPath = GetZstdInstallPath();
            progress?.Report($"Installing to {installPath}...");
            
            File.Copy(zstdDllPath, installPath, overwrite: true);
            
            // Cleanup
            try
            {
                File.Delete(tempZipPath);
                Directory.Delete(extractPath, true);
            }
            catch
            {
                // Ignore cleanup errors
            }
            
            progress?.Report("Zstd library installed successfully!");
            return true;
        }
        catch (Exception ex)
        {
            progress?.Report($"Error installing zstd library: {ex.Message}");
            return false;
        }
    }
    
    /// <summary>
    /// Recursively search for libzstd.dll in directory
    /// </summary>
    private static string? FindZstdDll(string directory)
    {
        foreach (var file in Directory.GetFiles(directory, ZstdLibraryFileName, SearchOption.AllDirectories))
        {
            return file;
        }
        
        return null;
    }
    
    /// <summary>
    /// Restart the application after installation
    /// </summary>
    public static void RestartApplication()
    {
        try
        {
            string? exePath = Process.GetCurrentProcess().MainModule?.FileName;
            
            if (string.IsNullOrEmpty(exePath))
            {
                MessageBox.Show(
                    "Please restart the application manually to use zstd compression.",
                    "Restart Required",
                    MessageBoxButton.OK,
                    MessageBoxImage.Information);
                return;
            }
            
            // Start new instance
            Process.Start(exePath);
            
            // Close current instance
            Application.Current.Shutdown();
        }
        catch (Exception ex)
        {
            MessageBox.Show(
                $"Could not restart automatically: {ex.Message}\n\nPlease restart the application manually.",
                "Restart Required",
                MessageBoxButton.OK,
                MessageBoxImage.Warning);
        }
    }
    
    /// <summary>
    /// Show download prompt to user
    /// </summary>
    public static async Task<bool> PromptAndInstallAsync()
    {
        var result = MessageBox.Show(
            "Zstd compression library is not installed.\n\n" +
            "Would you like to download and install it now?\n" +
            "The application will restart after installation.\n\n" +
            "Size: ~2MB | Source: Official GitHub Release",
            "Install Zstd Library?",
            MessageBoxButton.YesNo,
            MessageBoxImage.Question);
            
        if (result != MessageBoxResult.Yes)
        {
            return false;
        }
        
        // Show progress window
        var progressWindow = new Window
        {
            Title = "Installing Zstd Library",
            Width = 400,
            Height = 150,
            WindowStartupLocation = WindowStartupLocation.CenterOwner,
            Owner = Application.Current.MainWindow,
            ResizeMode = ResizeMode.NoResize
        };
        
        var progressText = new System.Windows.Controls.TextBlock
        {
            Text = "Starting download...",
            Margin = new Thickness(20),
            TextWrapping = TextWrapping.Wrap
        };
        
        progressWindow.Content = progressText;
        progressWindow.Show();
        
        var progress = new Progress<string>(message => progressText.Text = message);
        
        bool success = await DownloadAndInstallAsync(progress).ConfigureAwait(true);  // true = UI context needed
        
        progressWindow.Close();
        
        if (success)
        {
            var restartResult = MessageBox.Show(
                "Zstd library has been installed successfully!\n\n" +
                "The application needs to restart to use the new library.\n\n" +
                "Restart now?",
                "Installation Complete",
                MessageBoxButton.YesNo,
                MessageBoxImage.Information);
                
            if (restartResult == MessageBoxResult.Yes)
            {
                RestartApplication();
            }
            
            return true;
        }
        else
        {
            MessageBox.Show(
                "Failed to install zstd library.\n" +
                "Please check your internet connection and try again.",
                "Installation Failed",
                MessageBoxButton.OK,
                MessageBoxImage.Error);
            return false;
        }
    }
}

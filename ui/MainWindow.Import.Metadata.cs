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
using System.Diagnostics;
using System.IO;
using System.Windows;
using System.Windows.Controls;
using OpenWizz.UI.Resources;

namespace OpenWizz.UI;

public partial class MainWindow
{
    #region Archive Preview and Metadata

    private async void ShowArchivePreview_Click(object sender, RoutedEventArgs e)
    {
        if (string.IsNullOrWhiteSpace(ImportArchiveBox?.Text))
        {
            ShowWarning("Please select an archive file first.");
            return;
        }

        if (!File.Exists(ImportArchiveBox.Text))
        {
            ShowError("Archive file not found.");
            return;
        }

        try
        {
            var fileInfo = new FileInfo(ImportArchiveBox.Text);
            
            // Show preview panel
            (FindName("ArchivePreviewPanel") as Border)?.SetValue(VisibilityProperty, Visibility.Visible);

            // Display basic info
            if (FindName("PreviewSizeText") is TextBlock sizeText)
            {
                sizeText.Text = FormatSize(fileInfo.Length);
            }

            if (FindName("PreviewTypeText") is TextBlock typeText)
            {
                string ext = fileInfo.Extension.ToLower();
                typeText.Text = ext switch
                {
                    ".zip" => "ZIP Archive",
                    StringConstants.WizzExtension => "OpenWizz",
                    ".7z" => "7-Zip",
                    _ => "Archive"
                };
            }

            if (FindName("PreviewFilesText") is TextBlock filesText)
            {
                filesText.Text = "~";
            }

            if (FindName("PreviewContentText") is TextBlock contentText)
            {
                contentText.Text = "Archive ready for import. Select import options to customize.";
            }

            SetStatus("Archive preview loaded", false);
        }
        catch (Exception ex)
        {
            ShowError($"Could not preview archive: {ex.Message}");
        }
    }

    private void CloseArchivePreview_Click(object sender, RoutedEventArgs e)
    {
        if (FindName("ArchivePreviewPanel") is Border previewPanel)
        {
            previewPanel.Visibility = Visibility.Collapsed;
        }
    }

    private void ExtractArchiveMetadata(string archivePath)
    {
        try
        {
            _archiveMetadata.Clear();
            
            // Basic file information
            var fileInfo = new FileInfo(archivePath);
            _archiveMetadata["Size"] = FormatSize(fileInfo.Length);
            _archiveMetadata["Created"] = fileInfo.CreationTime.ToString("yyyy-MM-dd HH:mm");
            _archiveMetadata["Modified"] = fileInfo.LastWriteTime.ToString("yyyy-MM-dd HH:mm");
            
            // Detect archive format and estimate processing time
            var fileName = Path.GetFileName(archivePath).ToLowerInvariant();
            if (fileName.EndsWith(".7z") || fileName.EndsWith(".wizz.7z"))
            {
                _archiveMetadata[StringConstants.Format] = "7-Zip (password-protected)";
                _archiveMetadata["Password"] = "Required";
                _archiveMetadata["Time Estimation"] = EstimateProcessingTime(fileInfo.Length, "7z");
            }
            else if (fileName.EndsWith(".zip") || fileName.EndsWith(".wizz.zip"))
            {
                _archiveMetadata[StringConstants.Format] = "ZIP (standard)";
                _archiveMetadata["Password"] = "Not required";
                _archiveMetadata["Time Estimation"] = EstimateProcessingTime(fileInfo.Length, "zip");
            }
            else if (fileName.EndsWith(StringConstants.WizzExtension) || fileName.EndsWith(".zst"))
            {
                _archiveMetadata[StringConstants.Format] = "Zstandard (fast)";
                _archiveMetadata["Password"] = "Not required";
                _archiveMetadata["Time Estimation"] = EstimateProcessingTime(fileInfo.Length, "zst");
            }
            else
            {
                _archiveMetadata[StringConstants.Format] = "Unknown";
                _archiveMetadata["Time Estimation"] = EstimateProcessingTime(fileInfo.Length, "unknown");
            }
            
            // Try to extract username from filename (e.g., "JohnDoe.wizz.zip")
            var fileNameWithoutExt = Path.GetFileNameWithoutExtension(archivePath);
            if (fileNameWithoutExt.Contains(StringConstants.WizzExtension))
            {
                var parts = fileNameWithoutExt.Split(_wizzSeparator, StringSplitOptions.None);
                if (parts.Length > 0 && !string.IsNullOrEmpty(parts[0]))
                {
                    _archiveMetadata["Source User"] = parts[0];
                }
            }
            
            UpdateArchiveMetadataDisplay();
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Error extracting archive metadata: {ex.Message}");
            ClearArchiveMetadata();
        }
    }

    private void UpdateArchiveMetadataDisplay()
    {
        // Update UI with metadata if controls exist
        try
        {
            // Update Archive Size
            if (ArchiveSizeText is not null && _archiveMetadata.TryGetValue("Size", out var size))
            {
                ArchiveSizeText.Text = size;
            }
            
            // Update Archive Format - show time estimation instead of just format
            if (ArchiveFormatText is not null)
            {
                if (_archiveMetadata.TryGetValue("Time Estimation", out var timeEst))
                {
                    ArchiveFormatText.Text = timeEst;
                }
                else if (_archiveMetadata.TryGetValue(StringConstants.Format, out var format))
                {
                    ArchiveFormatText.Text = format;
                }
            }
            
            // Update Source Account (detected from filename)
            if (DetectedAccountText is not null && _archiveMetadata.TryGetValue("Source User", out var sourceUser))
            {
                DetectedAccountText.Text = sourceUser;
            }
            
            // Show/hide password indicator
            if (_archiveMetadata.TryGetValue("Password", out var passwordStatus))
            {
                bool requiresPassword = passwordStatus == "Required";
                PasswordIndicatorPanel?.SetValue(VisibilityProperty, 
                    requiresPassword ? Visibility.Visible : Visibility.Collapsed);
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Error updating archive metadata display: {ex.Message}");
        }
    }

    private void ClearArchiveMetadata()
    {
        _archiveMetadata.Clear();
        
        // Clear UI displays
        if (ArchiveSizeText is not null)
        {
            ArchiveSizeText.Text = "-";
        }
        
        if (ArchiveFormatText is not null)
        {
            ArchiveFormatText.Text = "-";
        }
        
        if (DetectedAccountText is not null)
        {
            DetectedAccountText.Text = "-";
        }
        
        PasswordIndicatorPanel?.SetValue(VisibilityProperty, Visibility.Collapsed);
        
        // Clear domain and username fields
        ClearDomainField();
        
        if (NewAccountNameBox is not null)
        {
            NewAccountNameBox.Text = string.Empty;
        }
    }
    
    /// <summary>
    /// Clears the domain name field and resets its state
    /// </summary>
    private void ClearDomainField()
    {
        if (FindName("DomainNameBox") is TextBox domainBox)
        {
            domainBox.Text = string.Empty;
            domainBox.IsReadOnly = false; // Ensure it's editable
        }
    }

    /// <summary>
    /// Estimates processing time based on archive size and format
    /// </summary>
    private static string EstimateProcessingTime(long sizeBytes, string format)
    {
        // Estimation based on typical compression/decompression speeds
        // Zstandard: ~500 MB/s decompression
        // ZIP: ~100 MB/s decompression
        // 7-Zip: ~50 MB/s decompression (with password checking)
        double sizeMB = sizeBytes / (1024.0 * 1024.0);
        
        double speedMBps = format.ToLower() switch
        {
            "zst" => 500.0,  // Zstandard is very fast
            "zip" => 100.0,  // ZIP is moderate
            "7z" => 50.0,    // 7-Zip with encryption is slower
            _ => 100.0       // Default estimate
        };
        
        double estimatedSeconds = sizeMB / speedMBps;
        
        if (estimatedSeconds < 1)
            return LocalizationManager.Instance["Import.Import_EstimateLessThanSecond"];
        else if (estimatedSeconds < 60)
            return string.Format(LocalizationManager.Instance["Import.Import_EstimateSeconds"], (int)estimatedSeconds);
        else if (estimatedSeconds < 3600)
            return string.Format(LocalizationManager.Instance["Import.Import_EstimateMinutes"], (int)(estimatedSeconds / 60));
        else
            return string.Format(LocalizationManager.Instance["Import.Import_EstimateHours"], (int)(estimatedSeconds / 3600));
    }

    #endregion
}

// ============================================================================
// MainWindow.Import.Metadata.cs
// Archive metadata and preview functionality for MainWindow (partial class)
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

using System;
using System.Diagnostics;
using System.IO;
using System.Windows;
using System.Windows.Controls;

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
            
            // Detect archive format
            var fileName = Path.GetFileName(archivePath).ToLowerInvariant();
            if (fileName.EndsWith(".7z") || fileName.EndsWith(".wizz.7z"))
            {
                _archiveMetadata[StringConstants.Format] = "7-Zip (password-protected)";
                _archiveMetadata["Password"] = "Required";
            }
            else if (fileName.EndsWith(".zip") || fileName.EndsWith(".wizz.zip") || fileName.EndsWith(StringConstants.WizzExtension))
            {
                _archiveMetadata[StringConstants.Format] = "ZIP (standard)";
                _archiveMetadata["Password"] = "Not required";
            }
            else
            {
                _archiveMetadata[StringConstants.Format] = "Unknown";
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
            
            // Update Archive Format
            if (ArchiveFormatText is not null && _archiveMetadata.TryGetValue(StringConstants.Format, out var format))
            {
                ArchiveFormatText.Text = format;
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

    #endregion
}

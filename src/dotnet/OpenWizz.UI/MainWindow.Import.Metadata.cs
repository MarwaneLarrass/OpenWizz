// ============================================================================
// Copyright (C) 2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY, without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

using OpenWizz.UI.Resources;

namespace OpenWizz.UI;

public partial class MainWindow
{
    #region Archive Metadata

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
            bool isEncrypted = ArchiveValidationHelper.IsArchiveEncrypted(archivePath);

            if (fileName.EndsWith(".7z") || fileName.EndsWith(".wizz.7z"))
            {
                _archiveMetadata[StringConstants.Format] = "7-Zip";
                _archiveMetadata["Password"] = isEncrypted ? "Required" : "Not required";
                _archiveMetadata["Time Estimation"] = EstimateProcessingTime(fileInfo.Length, "7z", isEncrypted);
            }
            else if (fileName.EndsWith(".zip") || fileName.EndsWith(".wizz.zip"))
            {
                _archiveMetadata[StringConstants.Format] = "ZIP";
                _archiveMetadata["Password"] = isEncrypted ? "Required" : "Not required";
                _archiveMetadata["Time Estimation"] = EstimateProcessingTime(fileInfo.Length, "zip", isEncrypted);
            }
            else if (fileName.EndsWith(StringConstants.WizzExtension) || fileName.EndsWith(".zst"))
            {
                _archiveMetadata[StringConstants.Format] = "Zstandard";
                _archiveMetadata["Password"] = isEncrypted ? "Required" : "Not required";
                _archiveMetadata["Time Estimation"] = EstimateProcessingTime(fileInfo.Length, "zst", isEncrypted);
            }
            else
            {
                _archiveMetadata[StringConstants.Format] = "Unknown";
                _archiveMetadata["Password"] = isEncrypted ? "Required" : "Not required";
                _archiveMetadata["Time Estimation"] = EstimateProcessingTime(fileInfo.Length, "unknown", isEncrypted);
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
            domainBox.Text = _detectedMachineDomain ?? string.Empty;
            domainBox.IsReadOnly = false; // Ensure it's editable
        }
    }

    /// <summary>
    /// Estimates processing time based on archive size, format and encryption state
    /// </summary>
    private static string EstimateProcessingTime(long sizeBytes, string format, bool isEncrypted)
    {
        double archiveSizeMB = sizeBytes / (1024.0 * 1024.0);

        // Import includes decompression + extraction + profile copy operations.
        // Estimate the expanded payload size to avoid overly optimistic timings.
        double expansionFactor = format.ToLowerInvariant() switch
        {
            "zst" => 2.8,
            "zip" => 2.2,
            "7z" => 3.2,
            _ => 2.5
        };

        double effectiveDataMB = archiveSizeMB * expansionFactor;

        double throughputMBps = format.ToLowerInvariant() switch
        {
            "zst" => 220.0,
            "zip" => 85.0,
            "7z" => 45.0,
            _ => 70.0
        };

        if (isEncrypted)
        {
            throughputMBps *= 0.65;
        }

        // Add fixed orchestration overhead (account creation, ACLs, registry operations).
        double estimatedSeconds = (effectiveDataMB / Math.Max(throughputMBps, 1.0)) + 8.0;

        if (estimatedSeconds < 1)
            return LocalizationManager.Instance["Import.Import_EstimateLessThanSecond"];
        else if (estimatedSeconds < 60)
            return string.Format(LocalizationManager.Instance["Import.Import_EstimateSeconds"], (int)Math.Ceiling(estimatedSeconds));
        else if (estimatedSeconds < 3600)
            return string.Format(LocalizationManager.Instance["Import.Import_EstimateMinutes"], (int)Math.Ceiling(estimatedSeconds / 60));
        else
            return string.Format(LocalizationManager.Instance["Import.Import_EstimateHours"], (int)Math.Ceiling(estimatedSeconds / 3600));
    }

    #endregion
}

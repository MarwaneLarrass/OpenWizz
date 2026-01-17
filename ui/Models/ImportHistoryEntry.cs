// ============================================================================
// ImportHistoryEntry.cs - Data model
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

namespace OpenWizz.UI.Models
{
    /// <summary>
    /// Represents a historical import operation
    /// </summary>
    public class ImportHistoryEntry
    {
        public string ArchiveName { get; set; } = string.Empty;
        public string ArchivePath { get; set; } = string.Empty;
        public string TargetUser { get; set; } = string.Empty;
        public DateTime ImportDate { get; set; }
        public bool Success { get; set; }
        public string? ErrorMessage { get; set; }
        public long ArchiveSize { get; set; }

        public string StatusIcon => Success ? "?" : "?";
        public string StatusText => Success ? "Success" : "Failed";
        public string FormattedDate => ImportDate.ToString("MMM dd, yyyy HH:mm");
        public string FormattedSize
        {
            get
            {
                if (ArchiveSize == 0) return "Unknown";
                
                double sizeMB = ArchiveSize / (1024.0 * 1024.0);
                if (sizeMB < 1024)
                    return $"{sizeMB:F1} MB";
                return $"{(sizeMB / 1024):F1} GB";
            }
        }
    }
}

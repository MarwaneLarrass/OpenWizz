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


using System.Collections.Generic;

namespace OpenWizz.UI.Interop;

/// <summary>
/// Detailed progress information from C++ async operations
/// </summary>
public class DetailedFileProgress
{
        public string CurrentFile { get; set; } = string.Empty;
        public string CurrentStage { get; set; } = string.Empty;
        public int StageNumber { get; set; }
        public int TotalStages { get; set; }
        
        public long BytesProcessed { get; set; }
        public long TotalBytes { get; set; }
        public int FilesProcessed { get; set; }
        public int TotalFiles { get; set; }
        
        public double SpeedMBps { get; set; }
        public int EstimatedSecondsRemaining { get; set; } = -1;
        
        public int OverallPercent { get; set; }
        
        public bool IsPaused { get; set; }
        public bool IsCancelled { get; set; }
        public string StatusMessage { get; set; } = string.Empty;
        
        // Formatted helpers
        public string SpeedText => SpeedMBps > 0.1 ? $"{SpeedMBps:F1} MB/s" : "Calculating...";
        
        public string TimeRemainingText
        {
            get
            {
                if (EstimatedSecondsRemaining < 0) return "Calculating...";
                if (EstimatedSecondsRemaining < 60) return $"{EstimatedSecondsRemaining}s";
                if (EstimatedSecondsRemaining < 3600)
                {
                    int min = EstimatedSecondsRemaining / 60;
                    int sec = EstimatedSecondsRemaining % 60;
                    return $"{min}m {sec}s";
                }
                int hours = EstimatedSecondsRemaining / 3600;
                int mins = (EstimatedSecondsRemaining % 3600) / 60;
                return $"{hours}h {mins}m";
            }
        }
        
        public string BytesProgressText
        {
            get
            {
                static string Format(long bytes)
                {
                    if (bytes < 1024) return $"{bytes} B";
                    if (bytes < 1024 * 1024) return $"{bytes / 1024.0:F1} KB";
                    if (bytes < 1024 * 1024 * 1024) return $"{bytes / (1024.0 * 1024):F1} MB";
                    return $"{bytes / (1024.0 * 1024 * 1024):F2} GB";
                }
                return $"{Format(BytesProcessed)} / {Format(TotalBytes)}";
            }
        }
        
        public string FilesProgressText => $"{FilesProcessed} / {TotalFiles} files";
        public string StageText => TotalStages > 0 ? $"Stage {StageNumber}/{TotalStages}" : string.Empty;
    }

    /// <summary>
    /// Operation result with detailed statistics
    /// </summary>
    public class DetailedOperationResult
    {
        public bool Success { get; set; }
        public string ErrorMessage { get; set; } = string.Empty;
        
        public long BytesProcessed { get; set; }
        public int FilesProcessed { get; set; }
        public int FilesFailed { get; set; }
        public double TotalTimeSec { get; set; }
        public double AverageSpeedMBps { get; set; }
        
        public int ChecksumMismatches { get; set; }
        public Dictionary<string, string> Checksums { get; set; } = [];
        
        public string SummaryText
        {
            get
            {
                if (!Success)
                    return $"Failed: {ErrorMessage}";
                
                return $"Completed: {FilesProcessed} files ({BytesProcessed / 1024.0 / 1024.0:F1} MB) " +
                       $"in {TotalTimeSec:F1}s ({AverageSpeedMBps:F1} MB/s)";
            }
        }
    }

    /// <summary>
    /// Async copy options for C++ operations
    /// </summary>
    public class AsyncCopyConfiguration
    {
        public int ThreadCount { get; set; } = 0;  // 0 = auto
        public bool OverwriteExisting { get; set; } = true;
        public bool VerifyChecksums { get; set; } = true;
        public bool PreserveTimestamps { get; set; } = true;
        public int MaxRetries { get; set; } = 3;
    public int BufferSizeMB { get; set; } = 4;
    public List<string> ExcludePatterns { get; set; } = [];
    public List<string> ExcludeExtensions { get; set; } = [];
}

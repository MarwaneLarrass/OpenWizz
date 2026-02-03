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


namespace OpenWizz.UI.Services;

/// <summary>
/// Detailed progress information for operations
/// </summary>
public class DetailedProgress : INotifyPropertyChanged
{
        private string _currentOperation = string.Empty;
        private string _currentFile = string.Empty;
        private long _bytesProcessed;
        private long _totalBytes;
        private int _filesProcessed;
        private int _totalFiles;
        private double _speedMBps;
        private int _estimatedSecondsRemaining = -1;
        private string _currentStage = string.Empty;
        private int _currentStageNumber;
        private int _totalStages;
        
        public string CurrentOperation
        {
            get => _currentOperation;
            set { _currentOperation = value; OnPropertyChanged(nameof(CurrentOperation)); }
        }
        
        public string CurrentFile
        {
            get => _currentFile;
            set { _currentFile = value; OnPropertyChanged(nameof(CurrentFile)); OnPropertyChanged(nameof(CurrentFileName)); }
        }
        
        public string CurrentFileName => string.IsNullOrEmpty(CurrentFile) 
            ? string.Empty 
            : System.IO.Path.GetFileName(CurrentFile);
        
        public long BytesProcessed
        {
            get => _bytesProcessed;
            set { _bytesProcessed = value; OnPropertyChanged(nameof(BytesProcessed)); OnPropertyChanged(nameof(BytesProgressText)); }
        }
        
        public long TotalBytes
        {
            get => _totalBytes;
            set { _totalBytes = value; OnPropertyChanged(nameof(TotalBytes)); OnPropertyChanged(nameof(BytesProgressText)); }
        }
        
        public string BytesProgressText
        {
            get
            {
                if (TotalBytes <= 0) return "Calculating...";
                return $"{FormatSize(BytesProcessed)} / {FormatSize(TotalBytes)}";
            }
        }
        
        public int FilesProcessed
        {
            get => _filesProcessed;
            set { _filesProcessed = value; OnPropertyChanged(nameof(FilesProcessed)); OnPropertyChanged(nameof(FilesProgressText)); }
        }
        
        public int TotalFiles
        {
            get => _totalFiles;
            set { _totalFiles = value; OnPropertyChanged(nameof(TotalFiles)); OnPropertyChanged(nameof(FilesProgressText)); }
        }
        
        public string FilesProgressText => TotalFiles > 0 
            ? $"{FilesProcessed:N0} / {TotalFiles:N0} files" 
            : "Processing...";
        
        public double SpeedMBps
        {
            get => _speedMBps;
            set { _speedMBps = value; OnPropertyChanged(nameof(SpeedMBps)); OnPropertyChanged(nameof(SpeedText)); }
        }
        
        public string SpeedText => SpeedMBps > 0 ? $"{SpeedMBps:F1} MB/s" : string.Empty;
        
        public int EstimatedSecondsRemaining
        {
            get => _estimatedSecondsRemaining;
            set { _estimatedSecondsRemaining = value; OnPropertyChanged(nameof(EstimatedSecondsRemaining)); OnPropertyChanged(nameof(TimeRemainingText)); }
        }
        
        public string TimeRemainingText
        {
            get
            {
                if (EstimatedSecondsRemaining < 0) return string.Empty;
                if (EstimatedSecondsRemaining < 60) return $"{EstimatedSecondsRemaining}s remaining";
                if (EstimatedSecondsRemaining < 3600) return $"{EstimatedSecondsRemaining / 60}m remaining";
                return $"{EstimatedSecondsRemaining / 3600}h {(EstimatedSecondsRemaining % 3600) / 60}m remaining";
            }
        }
        
        public string CurrentStage
        {
            get => _currentStage;
            set { _currentStage = value; OnPropertyChanged(nameof(CurrentStage)); OnPropertyChanged(nameof(StageText)); }
        }
        
        public int CurrentStageNumber
        {
            get => _currentStageNumber;
            set { _currentStageNumber = value; OnPropertyChanged(nameof(CurrentStageNumber)); OnPropertyChanged(nameof(StageText)); }
        }
        
        public int TotalStages
        {
            get => _totalStages;
            set { _totalStages = value; OnPropertyChanged(nameof(TotalStages)); OnPropertyChanged(nameof(StageText)); }
        }
        
        public string StageText => TotalStages > 0 
            ? $"Stage {CurrentStageNumber}/{TotalStages}: {CurrentStage}" 
            : CurrentStage;
        
        private static string FormatSize(long bytes)
        {
            const long KB = 1024;
            const long MB = KB * 1024;
            const long GB = MB * 1024;
            
            return bytes switch
            {
                >= GB => $"{bytes / (double)GB:F1} GB",
                >= MB => $"{bytes / (double)MB:F1} MB",
                >= KB => $"{bytes / (double)KB:F0} KB",
                _ => $"{bytes} B"
            };
        }
        
        public void Reset()
        {
            CurrentOperation = string.Empty;
            CurrentFile = string.Empty;
            BytesProcessed = 0;
            TotalBytes = 0;
            FilesProcessed = 0;
            TotalFiles = 0;
            SpeedMBps = 0;
            EstimatedSecondsRemaining = -1;
            CurrentStage = string.Empty;
            CurrentStageNumber = 0;
            TotalStages = 0;
    }
    
    public event PropertyChangedEventHandler? PropertyChanged;
    
    // Pre-allocated PropertyChangedEventArgs for frequently updated properties
    private static readonly PropertyChangedEventArgs _bytesProcessedArgs = new(nameof(BytesProcessed));
    private static readonly PropertyChangedEventArgs _bytesProgressTextArgs = new(nameof(BytesProgressText));
    private static readonly PropertyChangedEventArgs _speedMBpsArgs = new(nameof(SpeedMBps));
    private static readonly PropertyChangedEventArgs _speedTextArgs = new(nameof(SpeedText));
    private static readonly PropertyChangedEventArgs _estimatedSecondsRemainingArgs = new(nameof(EstimatedSecondsRemaining));
    private static readonly PropertyChangedEventArgs _timeRemainingTextArgs = new(nameof(TimeRemainingText));
    
    protected void OnPropertyChanged(string propertyName)
    {
        var handler = PropertyChanged;
        if (handler == null) return;
        
        // Use pre-allocated args for high-frequency properties
        var args = propertyName switch
        {
            nameof(BytesProcessed) => _bytesProcessedArgs,
            nameof(BytesProgressText) => _bytesProgressTextArgs,
            nameof(SpeedMBps) => _speedMBpsArgs,
            nameof(SpeedText) => _speedTextArgs,
            nameof(EstimatedSecondsRemaining) => _estimatedSecondsRemainingArgs,
            nameof(TimeRemainingText) => _timeRemainingTextArgs,
            _ => new PropertyChangedEventArgs(propertyName)
        };
            
            var dispatcher = System.Windows.Application.Current?.Dispatcher;
            if (dispatcher == null || dispatcher.CheckAccess())
            {
                handler(this, args);
            }
            else
            {
                // Use BeginInvoke (async) instead of Invoke (sync) to avoid blocking worker threads
                dispatcher.BeginInvoke(() => handler(this, args), System.Windows.Threading.DispatcherPriority.DataBind);
            }
        }
    }

    /// <summary>
    /// Result of a queue operation execution
    /// </summary>
    public class QueueOperationResult
    {
    public bool Success { get; set; }
    public string? ErrorMessage { get; set; }
    public QueuedOperation? Operation { get; set; }
}

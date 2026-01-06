// ============================================================================
// QueuedOperation.cs
// Models for queued export/import operations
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
using System.ComponentModel;
using System.Windows.Media;

namespace OpenWizz.UI.Models
{
    /// <summary>
    /// Type of queued operation
    /// </summary>
    public enum OperationType
    {
        Export,
        Import
    }

    /// <summary>
    /// Status of a queued operation
    /// </summary>
    public enum OperationStatus
    {
        Pending,
        InProgress,
        Completed,
        Failed,
        Cancelled
    }

    /// <summary>
    /// Base class for queued operations
    /// </summary>
    public abstract class QueuedOperation : INotifyPropertyChanged
    {
        private OperationStatus _status = OperationStatus.Pending;
        private int _progress;
        private string? _errorMessage;
        private DateTime _queuedAt = DateTime.Now;
        private DateTime? _startedAt;
        private DateTime? _completedAt;

        public Guid Id { get; } = Guid.NewGuid();
        
        public abstract OperationType Type { get; }
        
        public abstract string Description { get; }
        
        public OperationStatus Status
        {
            get => _status;
            set
            {
                if (_status != value)
                {
                    _status = value;
                    OnPropertyChanged(nameof(Status));
                    OnPropertyChanged(nameof(StatusText));
                    OnPropertyChanged(nameof(StatusIcon));
                    OnPropertyChanged(nameof(StatusIconMdl2));
                    OnPropertyChanged(nameof(StatusColor));
                    OnPropertyChanged(nameof(CanCancel));
                    OnPropertyChanged(nameof(IsCompleted));
                    OnPropertyChanged(nameof(IsFailed));
                    OnPropertyChanged(nameof(IsInProgress));
                }
            }
        }

        public int Progress
        {
            get => _progress;
            set
            {
                if (_progress != value)
                {
                    _progress = value;
                    OnPropertyChanged(nameof(Progress));
                }
            }
        }

        public string? ErrorMessage
        {
            get => _errorMessage;
            set
            {
                if (_errorMessage != value)
                {
                    _errorMessage = value;
                    OnPropertyChanged(nameof(ErrorMessage));
                }
            }
        }

        public DateTime QueuedAt
        {
            get => _queuedAt;
            set
            {
                _queuedAt = value;
                OnPropertyChanged(nameof(QueuedAt));
            }
        }

        public DateTime? StartedAt
        {
            get => _startedAt;
            set
            {
                _startedAt = value;
                OnPropertyChanged(nameof(StartedAt));
                OnPropertyChanged(nameof(Duration));
            }
        }

        public DateTime? CompletedAt
        {
            get => _completedAt;
            set
            {
                _completedAt = value;
                OnPropertyChanged(nameof(CompletedAt));
                OnPropertyChanged(nameof(Duration));
            }
        }

        /// <summary>
        /// Status icon character - using emoji (fallback)
        /// </summary>
        public string StatusIcon => Status switch
        {
            OperationStatus.Pending => "?",
            OperationStatus.InProgress => "??",
            OperationStatus.Completed => "?",
            OperationStatus.Failed => "?",
            OperationStatus.Cancelled => "??",
            _ => "?"
        };

        /// <summary>
        /// Status icon using Segoe MDL2 Assets font
        /// </summary>
        public string StatusIconMdl2 => Status switch
        {
            OperationStatus.Pending => "\uE823",     // Clock
            OperationStatus.InProgress => "\uE895", // Sync
            OperationStatus.Completed => "\uE73E",  // CheckMark
            OperationStatus.Failed => "\uE711",     // Cancel
            OperationStatus.Cancelled => "\uE8BB", // Blocked
            _ => "\uE9CE"                           // Unknown
        };

        /// <summary>
        /// Status color brush
        /// </summary>
        public Brush StatusColor => Status switch
        {
            OperationStatus.Pending => new SolidColorBrush(Color.FromRgb(100, 116, 139)),    // Gray
            OperationStatus.InProgress => new SolidColorBrush(Color.FromRgb(59, 130, 246)), // Blue
            OperationStatus.Completed => new SolidColorBrush(Color.FromRgb(34, 197, 94)),   // Green
            OperationStatus.Failed => new SolidColorBrush(Color.FromRgb(239, 68, 68)),      // Red
            OperationStatus.Cancelled => new SolidColorBrush(Color.FromRgb(251, 191, 36)),  // Yellow
            _ => new SolidColorBrush(Color.FromRgb(100, 116, 139))
        };

        /// <summary>
        /// Status text without icon
        /// </summary>
        public string StatusText => Status switch
        {
            OperationStatus.Pending => "Pending",
            OperationStatus.InProgress => "In Progress",
            OperationStatus.Completed => "Completed",
            OperationStatus.Failed => "Failed",
            OperationStatus.Cancelled => "Cancelled",
            _ => "Unknown"
        };

        public bool CanCancel => Status == OperationStatus.Pending || Status == OperationStatus.InProgress;
        
        public bool IsCompleted => Status == OperationStatus.Completed;
        
        public bool IsFailed => Status == OperationStatus.Failed;
        
        public bool IsInProgress => Status == OperationStatus.InProgress;

        /// <summary>
        /// Type icon - Export or Import using emoji (fallback)
        /// </summary>
        public string TypeIcon => Type == OperationType.Export ? "??" : "??";

        /// <summary>
        /// Type icon using Segoe MDL2 Assets font
        /// </summary>
        public string TypeIconMdl2 => Type == OperationType.Export ? "\uE898" : "\uE896";
        
        public bool CanMove => Status == OperationStatus.Pending;

        public TimeSpan? Duration
        {
            get
            {
                if (StartedAt == null) return null;
                var endTime = CompletedAt ?? DateTime.Now;
                return endTime - StartedAt.Value;
            }
        }

        public string DurationText
        {
            get
            {
                var duration = Duration;
                if (duration == null) return "-";
                
                if (duration.Value.TotalSeconds < 60)
                    return $"{duration.Value.TotalSeconds:F1}s";
                
                if (duration.Value.TotalMinutes < 60)
                    return $"{duration.Value.TotalMinutes:F1}m";
                
                return $"{duration.Value.TotalHours:F1}h";
            }
        }

        public event PropertyChangedEventHandler? PropertyChanged;

        protected void OnPropertyChanged(string propertyName)
        {
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
        }
    }

    /// <summary>
    /// Export operation
    /// </summary>
    public class ExportOperation : QueuedOperation
    {
        public string Username { get; set; } = string.Empty;
        
        // Allow null destination - will be set when queue starts
        public string? DestinationPath { get; set; }
        
        public long ProfileSize { get; set; }

        public override OperationType Type => OperationType.Export;

        public override string Description => 
            string.IsNullOrEmpty(DestinationPath) 
                ? $"Export '{Username}' (destination not set)" 
                : $"Export '{Username}' to {System.IO.Path.GetFileName(DestinationPath)}";

        public bool HasDestination => !string.IsNullOrEmpty(DestinationPath);

        public string ProfileSizeText
        {
            get
            {
                if (ProfileSize == 0) return "Unknown";
                
                double sizeMB = ProfileSize / (1024.0 * 1024.0);
                if (sizeMB < 1024)
                    return $"{sizeMB:F1} MB";
                return $"{(sizeMB / 1024):F1} GB";
            }
        }
    }

    /// <summary>
    /// Import operation
    /// </summary>
    public class ImportOperation : QueuedOperation
    {
        public string ArchivePath { get; set; } = string.Empty;
        
        public string TargetUsername { get; set; } = string.Empty;
        
        public long ArchiveSize { get; set; }

        public override OperationType Type => OperationType.Import;

        public override string Description => 
            $"Import '{System.IO.Path.GetFileName(ArchivePath)}' to '{TargetUsername}'";

        public string ArchiveSizeText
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

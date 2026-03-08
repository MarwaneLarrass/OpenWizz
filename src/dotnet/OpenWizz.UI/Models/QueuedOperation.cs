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

namespace OpenWizz.UI.Models;

    /// <summary>
    /// Type of queued operation
    /// </summary>
    public enum OperationType
    {
        /// <summary>Export operation</summary>
        Export,
        /// <summary>Import operation</summary>
        Import
    }

    /// <summary>
    /// Status of a queued operation
    /// </summary>
    public enum OperationStatus
    {
        /// <summary>Waiting to be processed</summary>
        Pending,
        /// <summary>Currently being processed</summary>
        InProgress,
        /// <summary>Successfully completed</summary>
        Completed,
        /// <summary>Failed with error</summary>
        Failed,
        /// <summary>Cancelled by user</summary>
        Cancelled
    }

    /// <summary>
    /// Base class for queued operations with property change notification support
    /// </summary>
    public abstract class QueuedOperation : INotifyPropertyChanged
    {
        // Pre-frozen brushes for thread safety - created once and reused
        private static readonly SolidColorBrush _pendingBrush = CreateFrozenBrush(Color.FromRgb(100, 116, 139));
        private static readonly SolidColorBrush _inProgressBrush = CreateFrozenBrush(Color.FromRgb(59, 130, 246));
        private static readonly SolidColorBrush _completedBrush = CreateFrozenBrush(Color.FromRgb(34, 197, 94));
        private static readonly SolidColorBrush _failedBrush = CreateFrozenBrush(Color.FromRgb(239, 68, 68));
        private static readonly SolidColorBrush _cancelledBrush = CreateFrozenBrush(Color.FromRgb(251, 191, 36));

        private static SolidColorBrush CreateFrozenBrush(Color color)
        {
            var brush = new SolidColorBrush(color);
            brush.Freeze();
            return brush;
        }

        private OperationStatus _status = OperationStatus.Pending;
        private int _progress;
        private string? _errorMessage;
        private DateTime _queuedAt = DateTime.Now;
        private DateTime? _startedAt;
        private DateTime? _completedAt;

        /// <summary>
        /// Unique identifier for this operation
        /// </summary>
        public Guid Id { get; } = Guid.NewGuid();
        
        /// <summary>
        /// Type of operation (Export or Import)
        /// </summary>
        public abstract OperationType Type { get; }
        
        /// <summary>
        /// Human-readable description of the operation
        /// </summary>
        public abstract string Description { get; }
        
        /// <summary>
        /// Current status of the operation
        /// </summary>
        public OperationStatus Status
        {
            get => _status;
            set
            {
                if (_status != value)
                {
                    _status = value;
                    // Batch all status-related property changes in a single UI dispatch
                    OnStatusPropertiesChanged();
                }
            }
        }

        /// <summary>
        /// Progress percentage (0-100)
        /// </summary>
        public int Progress
        {
            get => _progress;
            set
            {
                if (_progress != value)
                {
                    _progress = Math.Clamp(value, 0, 100);
                    OnPropertyChanged();
                }
            }
        }

        /// <summary>
        /// Error message if operation failed
        /// </summary>
        public string? ErrorMessage
        {
            get => _errorMessage;
            set
            {
                if (_errorMessage != value)
                {
                    _errorMessage = value;
                    OnPropertyChanged();
                }
            }
        }

        /// <summary>
        /// When the operation was added to the queue
        /// </summary>
        public DateTime QueuedAt
        {
            get => _queuedAt;
            set { _queuedAt = value; OnPropertyChanged(); }
        }

        /// <summary>
        /// When the operation started processing
        /// </summary>
        public DateTime? StartedAt
        {
            get => _startedAt;
            set
            {
                _startedAt = value;
                OnPropertyChanged();
                OnPropertyChanged(nameof(Duration));
            }
        }

        /// <summary>
        /// When the operation finished (completed, failed, or cancelled)
        /// </summary>
        public DateTime? CompletedAt
        {
            get => _completedAt;
            set
            {
                _completedAt = value;
                OnPropertyChanged();
                OnPropertyChanged(nameof(Duration));
                OnPropertyChanged(nameof(DurationText));
            }
        }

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
        /// Status icon as emoji for fallback display
        /// </summary>
        public string StatusIcon => Status switch
        {
            OperationStatus.Pending => "\u23F3",      // Hourglass
            OperationStatus.InProgress => "\u231B",   // Hourglass with flowing sand
            OperationStatus.Completed => "\u2705",    // Check mark
            OperationStatus.Failed => "\u274C",       // Cross mark
            OperationStatus.Cancelled => "\u26D4",    // No entry
            _ => "\u2753"                             // Question mark
        };

        /// <summary>
        /// Status color brush - pre-frozen for thread safety
        /// </summary>
        public Brush StatusColor => Status switch
        {
            OperationStatus.Pending => _pendingBrush,
            OperationStatus.InProgress => _inProgressBrush,
            OperationStatus.Completed => _completedBrush,
            OperationStatus.Failed => _failedBrush,
            OperationStatus.Cancelled => _cancelledBrush,
            _ => _pendingBrush
        };

        /// <summary>
        /// Human-readable status text (localized)
        /// </summary>
        public string StatusText
        {
            get
            {
                var loc = OpenWizz.UI.Resources.LocalizationManager.Instance;
                return Status switch
                {
                    OperationStatus.Pending => loc["Queue.Queue_StatusPending"],
                    OperationStatus.InProgress => loc["Queue.Queue_StatusInProgress"],
                    OperationStatus.Completed => loc["Queue.Queue_StatusCompleted"],
                    OperationStatus.Failed => loc["Queue.Queue_StatusFailed"],
                    OperationStatus.Cancelled => loc["Queue.Queue_StatusCancelled"],
                    _ => loc["Queue.Queue_StatusUnknown"]
                };
            }
        }

        /// <summary>
        /// Whether the operation can be cancelled
        /// </summary>
        public bool CanCancel => Status is OperationStatus.Pending or OperationStatus.InProgress;
        
        /// <summary>
        /// Whether the operation completed successfully
        /// </summary>
        public bool IsCompleted => Status == OperationStatus.Completed;
        
        /// <summary>
        /// Whether the operation failed
        /// </summary>
        public bool IsFailed => Status == OperationStatus.Failed;
        
        /// <summary>
        /// Whether the operation is currently running
        /// </summary>
        public bool IsInProgress => Status == OperationStatus.InProgress;

        /// <summary>
        /// Type icon using Segoe MDL2 Assets font
        /// </summary>
        public string TypeIconMdl2 => Type == OperationType.Export ? "\uE898" : "\uE896";

        /// <summary>
        /// Type icon as emoji for fallback
        /// </summary>
        public string TypeIcon => Type == OperationType.Export ? "\uD83D\uDCE4" : "\uD83D\uDCE5"; // Outbox/Inbox trays
        
        /// <summary>
        /// Whether the operation can be moved in the queue
        /// </summary>
        public bool CanMove => Status == OperationStatus.Pending;

        /// <summary>
        /// Duration of the operation
        /// </summary>
        public TimeSpan? Duration
        {
            get
            {
                if (StartedAt == null) return null;
                var endTime = CompletedAt ?? DateTime.Now;
                return endTime - StartedAt.Value;
            }
        }

        /// <summary>
        /// Human-readable duration text
        /// </summary>
        public string DurationText
        {
            get
            {
                var duration = Duration;
                if (duration == null) return "-";
                
                return duration.Value.TotalSeconds switch
                {
                    < 60 => $"{duration.Value.TotalSeconds:F1}s",
                    < 3600 => $"{duration.Value.TotalMinutes:F1}m",
                    _ => $"{duration.Value.TotalHours:F1}h"
                };
            }
        }

        /// <summary>
        /// Occurs when a property value changes
        /// </summary>
        public event PropertyChangedEventHandler? PropertyChanged;

        // Pre-allocated PropertyChangedEventArgs for high-frequency properties to reduce allocations
        private static readonly PropertyChangedEventArgs _statusArgs = new(nameof(Status));
        private static readonly PropertyChangedEventArgs _statusTextArgs = new(nameof(StatusText));
        private static readonly PropertyChangedEventArgs _statusIconArgs = new(nameof(StatusIcon));
        private static readonly PropertyChangedEventArgs _statusIconMdl2Args = new(nameof(StatusIconMdl2));
        private static readonly PropertyChangedEventArgs _statusColorArgs = new(nameof(StatusColor));
        private static readonly PropertyChangedEventArgs _canCancelArgs = new(nameof(CanCancel));
        private static readonly PropertyChangedEventArgs _isCompletedArgs = new(nameof(IsCompleted));
        private static readonly PropertyChangedEventArgs _isFailedArgs = new(nameof(IsFailed));
        private static readonly PropertyChangedEventArgs _isInProgressArgs = new(nameof(IsInProgress));
        private static readonly PropertyChangedEventArgs _progressArgs = new(nameof(Progress));

        /// <summary>
        /// Batch notify all status-related property changes in a single UI dispatch.
        /// This reduces context switching overhead when status changes.
        /// </summary>
        private void OnStatusPropertiesChanged()
        {
            var handler = PropertyChanged;
            if (handler == null) return;

            void RaiseAll()
            {
                handler(this, _statusArgs);
                handler(this, _statusTextArgs);
                handler(this, _statusIconArgs);
                handler(this, _statusIconMdl2Args);
                handler(this, _statusColorArgs);
                handler(this, _canCancelArgs);
                handler(this, _isCompletedArgs);
                handler(this, _isFailedArgs);
                handler(this, _isInProgressArgs);
            }

            var dispatcher = System.Windows.Application.Current?.Dispatcher;
            if (dispatcher == null || dispatcher.CheckAccess())
            {
                RaiseAll();
            }
            else
            {
                // Use BeginInvoke (async) instead of Invoke (sync) to avoid blocking worker threads
                dispatcher.BeginInvoke(RaiseAll, System.Windows.Threading.DispatcherPriority.DataBind);
            }
        }

        /// <summary>
        /// Raises the PropertyChanged event (optimized for single property)
        /// </summary>
        protected void OnPropertyChanged([CallerMemberName] string? propertyName = null)
        {
            var handler = PropertyChanged;
            if (handler == null) return;

            // Use pre-allocated args for Progress to avoid allocation in hot path
            var args = propertyName == nameof(Progress) ? _progressArgs : new PropertyChangedEventArgs(propertyName);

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
    /// Export operation - exports a user profile to an archive
    /// </summary>
    public sealed class ExportOperation : QueuedOperation
    {
        /// <summary>
        /// Username of the profile to export
        /// </summary>
        public string Username { get; set; } = string.Empty;

        /// <summary>
        /// Destination path for the export (can be null until queue starts)
        /// </summary>
        public string? DestinationPath { get; set; }

        /// <summary>
        /// Size of the profile in bytes
        /// </summary>
        public long ProfileSize { get; set; }

        /// <summary>
        /// Optional archive encryption password (null = no encryption)
        /// </summary>
        public string? ArchivePassword { get; set; }

        /// <inheritdoc/>
        public override OperationType Type => OperationType.Export;

        /// <inheritdoc/>
        public override string Description
        {
            get
            {
                var loc = OpenWizz.UI.Resources.LocalizationManager.Instance;
                if (string.IsNullOrEmpty(DestinationPath))
                    return string.Format(loc["Queue.Queue_ExportDescNoDestination"], Username);

                // Show the folder name for readability
                var folderName = System.IO.Path.GetFileName(DestinationPath.TrimEnd('\\', '/'));
                if (string.IsNullOrEmpty(folderName))
                {
                    // It's a root path like "C:\" - show the drive
                    folderName = DestinationPath;
                }

                return string.Format(loc["Queue.Queue_ExportDesc"], Username, folderName);
            }
        }

        /// <summary>
        /// Full destination path for display in tooltips
        /// </summary>
        public string DestinationDisplayPath => DestinationPath ?? OpenWizz.UI.Resources.LocalizationManager.Instance["Queue.Queue_DestinationNotSet"];

        /// <summary>
        /// Whether a destination path has been set
        /// </summary>
        public bool HasDestination => !string.IsNullOrEmpty(DestinationPath);

        /// <summary>
        /// Detailed description for display in queue - matches ImportOperation property
        /// </summary>
        public string DetailedDescription
        {
            get
            {
                var loc = OpenWizz.UI.Resources.LocalizationManager.Instance;
                var parts = new List<string>(3);

                if (HasDestination)
                {
                    parts.Add(DestinationPath!);
                }
                else
                {
                    parts.Add(loc["Queue.Queue_DestinationNotSet"]);
                }

                return string.Join(" • ", parts);
            }
        }

        /// <summary>
        /// Human-readable profile size text - matches ImportOperation's ArchiveSizeText
        /// </summary>
        public string ArchiveSizeText => ProfileSizeText;

        /// <summary>
        /// Human-readable profile size text
        /// </summary>
        public string ProfileSizeText
        {
            get
            {
                if (ProfileSize == 0) return "Unknown";
                
                double sizeMB = ProfileSize / (1024.0 * 1024.0);
                return sizeMB < 1024 
                    ? $"{sizeMB:F1} MB" 
                    : $"{sizeMB / 1024:F1} GB";
            }
        }
    }

    /// <summary>
    /// Import operation - imports a profile archive to a user account
    /// </summary>
    public sealed class ImportOperation : QueuedOperation
    {
        /// <summary>
        /// Path to the archive file to import
        /// </summary>
        public string ArchivePath { get; set; } = string.Empty;
        
        /// <summary>
        /// Target username to import to
        /// </summary>
        public string TargetUsername { get; set; } = string.Empty;
        
        /// <summary>
        /// Size of the archive in bytes
        /// </summary>
        public long ArchiveSize { get; set; }
        
        /// <summary>
        /// Password for the Windows account (session password).
        /// This is the password the user will use to log into Windows.
        /// NOT the archive encryption password.
        /// </summary>
        public string? AccountPassword { get; set; }

        /// <summary>
        /// Password to decrypt the archive (encryption password set at export time).
        /// Null means the archive is not password-protected.
        /// </summary>
        public string? ArchivePassword { get; set; }

        // Import options with default values
        /// <summary>Restore Documents folder</summary>
        public bool RestoreDocuments { get; set; } = true;
        /// <summary>Restore Desktop folder</summary>
        public bool RestoreDesktop { get; set; } = true;
        /// <summary>Restore Downloads folder</summary>
        public bool RestoreDownloads { get; set; } = true;
        /// <summary>Restore Pictures folder</summary>
        public bool RestorePictures { get; set; } = true;
        /// <summary>Restore Videos folder</summary>
        public bool RestoreVideos { get; set; } = true;
        /// <summary>Restore Music folder</summary>
        public bool RestoreMusic { get; set; } = true;
        /// <summary>Restore AppData folders</summary>
        public bool RestoreAppData { get; set; } = true;
        /// <summary>Restore user registry hive</summary>
        public bool RestoreRegistry { get; set; } = false;
        /// <summary>Restore WiFi network profiles</summary>
        public bool RestoreWiFiProfiles { get; set; } = true;
        /// <summary>Overwrite existing files without prompting</summary>
        public bool OverwriteExisting { get; set; } = false;
        /// <summary>Create backup before importing</summary>
        public bool CreateBackup { get; set; } = true;
        /// <summary>Full import mode - no exclusions for 1:1 copy (temp, cache, logs included)</summary>
        public bool FullImport { get; set; } = false;

        /// <inheritdoc/>
        public override OperationType Type => OperationType.Import;

        /// <inheritdoc/>
        public override string Description
        {
            get
            {
                var loc = OpenWizz.UI.Resources.LocalizationManager.Instance;
                return string.Format(loc["Queue.Queue_ImportDesc"], System.IO.Path.GetFileName(ArchivePath), TargetUsername);
            }
        }

        /// <summary>
        /// Detailed description of what will be restored (text-based, no emojis)
        /// </summary>
        public string DetailedDescription
        {
            get
            {
                var items = new List<string>(12);
                
                if (FullImport)
                {
                    items.Add("Full 1:1 Copy");
                }
                else
                {
                    if (RestoreDocuments) items.Add("Documents");
                    if (RestoreDesktop) items.Add("Desktop");
                    if (RestoreDownloads) items.Add("Downloads");
                    if (RestorePictures) items.Add("Pictures");
                    if (RestoreVideos) items.Add("Videos");
                    if (RestoreMusic) items.Add("Music");
                    if (RestoreAppData) items.Add("Settings");
                    if (RestoreRegistry) items.Add("Registry");
                    if (RestoreWiFiProfiles) items.Add("WiFi");
                }
                
                if (items.Count == 0) return "Nothing to restore";
                
                var result = string.Join(" • ", items);
                if (OverwriteExisting) result += " • Overwrite";
                if (CreateBackup) result += " • Backup";
                
                return result;
            }
        }

        /// <summary>
        /// Human-readable archive size text
        /// </summary>
        public string ArchiveSizeText
        {
            get
            {
                if (ArchiveSize == 0) return "Unknown";
                
                double sizeMB = ArchiveSize / (1024.0 * 1024.0);
                return sizeMB < 1024 
                    ? $"{sizeMB:F1} MB" 
                    : $"{sizeMB / 1024:F1} GB";
            }
        }

        /// <summary>
        /// Number of items selected for restore
        /// </summary>
        public int RestoreItemCount
        {
            get
            {
                int count = 0;
                if (RestoreDocuments) count++;
                if (RestoreDesktop) count++;
                if (RestoreDownloads) count++;
                if (RestorePictures) count++;
                if (RestoreVideos) count++;
                if (RestoreMusic) count++;
                if (RestoreAppData) count++;
                if (RestoreRegistry) count++;
                if (RestoreWiFiProfiles) count++;
                return count;
                    }
                }
            }

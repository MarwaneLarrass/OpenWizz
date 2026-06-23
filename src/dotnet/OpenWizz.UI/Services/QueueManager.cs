// ============================================================================
// QueueManager.cs
// Service for managing operation queues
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

using OpenWizz.UI.Resources;

namespace OpenWizz.UI.Services;

// DetailedProgress and QueueOperationResult have been moved to QueueTypes.cs

/// <summary>
/// Manages queues for export and import operations
/// </summary>
public partial class QueueManager(ICoreApiService coreApi) : INotifyPropertyChanged
{
    // Status constants
    private const string StatusFailed = "Failed";
    private const string StatusComplete = "Complete";
    private const string StatusCompleteExclamation = "Complete!";
    private const string StatusCancelled = "Cancelled";

    // Error messages
    private const string ErrorDestinationNotSet = "Destination path not set. Please configure export destination before starting queue.";
    private const string ErrorUserCancelledSelection = "User cancelled destination selection";
    private const string ErrorCannotCreateDirectory = "Cannot create destination directory: {0}";
    private const string ErrorUnknown = "Unknown error";

    // Stage descriptions (localized at runtime)
    private const int TotalStagesCount = 5;
    private static string StagePreparing => Loc["Queue.Queue_StagePreparing"];
    private static string StagePreparingExport => Loc["Queue.Queue_StagePreparingExport"];
    private static string StagePreparingImport => Loc["Queue.Queue_StagePreparingImport"];
    private static string StageScanningFolders => Loc["Queue.Queue_StageScanningFolders"];
    private static string StageCopyingFiles => Loc["Queue.Queue_StageCopyingFiles"];
    private static string StageCopyingToProfile => Loc["Queue.Queue_StageCopyingToProfile"];
    private static string StageCompressing => Loc["Queue.Queue_StageCompressing"];
    private static string StageCompressingEncrypting => Loc["Queue.Queue_StageCompressingEncrypting"];
    private static string StageExtracting => Loc["Queue.Queue_StageExtracting"];
    private static string StageDecryptingExtracting => Loc["Queue.Queue_StageDecryptingExtracting"];
    private static string StageApplyingSettings => Loc["Queue.Queue_StageApplyingSettings"];
    private static string StageFinalizingExport => Loc["Queue.Queue_StageFinalizingExport"];
    private static string StageFinalizingImport => Loc["Queue.Queue_StageFinalizingImport"];

    private static LocalizationManager Loc => LocalizationManager.Instance;

    private readonly ICoreApiService _coreApi = coreApi ?? throw new ArgumentNullException(nameof(coreApi));
    private readonly ObservableCollection<QueuedOperation> _queue = [];
    private bool _isProcessing;
    private CancellationTokenSource? _cancellationTokenSource;
    private int _totalOperations;
    private int _completedOperations;
    private int _failedOperations;
    private readonly DetailedProgress _detailedProgress = new();

    public ObservableCollection<QueuedOperation> Queue => _queue;

    /// <summary>
    /// Detailed progress information for the current operation
    /// </summary>
    public DetailedProgress DetailedProgress => _detailedProgress;

    public bool IsProcessing
    {
        get => _isProcessing;
        private set
        {
            if (_isProcessing != value)
            {
                _isProcessing = value;
                OnPropertyChanged(nameof(IsProcessing));
                OnPropertyChanged(nameof(CanAddOperation));
                OnPropertyChanged(nameof(CanStartQueue));
                OnPropertyChanged(nameof(CanCancelQueue));
            }
        }
    }

    public int TotalOperations
    {
        get => _totalOperations;
        private set
        {
            _totalOperations = value;
            OnPropertyChanged(nameof(TotalOperations));
        }
    }

    public int CompletedOperations
    {
        get => _completedOperations;
        private set
        {
            _completedOperations = value;
            OnPropertyChanged(nameof(CompletedOperations));
            OnPropertyChanged(nameof(OverallProgress));
        }
    }

    public int FailedOperations
    {
        get => _failedOperations;
        private set
        {
            _failedOperations = value;
            OnPropertyChanged(nameof(FailedOperations));
            OnPropertyChanged(nameof(OverallProgress)); // Also update progress when failures change
        }
    }

    public int OverallProgress
    {
        get
        {
            if (TotalOperations == 0)
            {
                return 0;
            }
            // Include both completed and failed operations in progress calculation
            int processedCount = CompletedOperations + FailedOperations;
            return (int)((processedCount / (double)TotalOperations) * 100);
        }
    }

    public bool CanAddOperation => !IsProcessing;

    public bool CanStartQueue => !IsProcessing && Queue.Any(op => op.Status == OperationStatus.Pending);

    public bool CanCancelQueue => IsProcessing;

    public event PropertyChangedEventHandler? PropertyChanged;
    public event EventHandler<QueuedOperation>? OperationCompleted;
    public event EventHandler<QueuedOperation>? OperationFailed;
    public event EventHandler? QueueCompleted;

    /// <summary>
    /// Check if a profile is already in the export queue
    /// </summary>
    public bool IsProfileInQueue(string username)
    {
        return _queue.OfType<ExportOperation>()
            .Any(op => op.Username.Equals(username, StringComparison.OrdinalIgnoreCase)
                && (op.Status == OperationStatus.Pending || op.Status == OperationStatus.InProgress));
    }

    /// <summary>
    /// Add an export operation to the queue
    /// </summary>
    public void AddExportOperation(string username, string? destinationPath, long profileSize, string? archivePassword = null, bool fullCopy = false)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(username);

        if (!CanAddOperation)
        {
            throw new InvalidOperationException("Cannot add operations while queue is processing");
        }

        // Check for duplicate
        if (IsProfileInQueue(username))
        {
            throw new InvalidOperationException($"Profile '{username}' is already in the queue");
        }

        var operation = new ExportOperation
        {
            Username = username,
            DestinationPath = destinationPath, // Can be null - will be set before execution
            ProfileSize = profileSize,
            ArchivePassword = archivePassword,
            FullCopy = fullCopy
        };

        _queue.Add(operation);
        OnPropertyChanged(nameof(CanStartQueue));
    }

    /// <summary>
    /// Add an import operation to the queue with validation
    /// </summary>
    public void AddImportOperation(string archivePath, string targetUsername, long archiveSize, ImportOperation? existingOperation = null)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(archivePath);
        ArgumentException.ThrowIfNullOrWhiteSpace(targetUsername);

        if (!CanAddOperation)
        {
            throw new InvalidOperationException("Cannot add operations while queue is processing");
        }

        // Validate archive file exists
        if (!System.IO.File.Exists(archivePath))
        {
            throw new FileNotFoundException($"Archive file not found: {archivePath}", archivePath);
        }

        // NOTE: User validation removed - accounts will be created automatically if needed
        // The UI handles account creation before adding to queue

        ImportOperation operation = existingOperation ?? new ImportOperation
        {
            ArchivePath = archivePath,
            TargetUsername = targetUsername,
            ArchiveSize = archiveSize
        };

        _queue.Add(operation);
        OnPropertyChanged(nameof(CanStartQueue));
    }

    /// <summary>
    /// Remove an operation from the queue
    /// </summary>
    public void RemoveOperation(QueuedOperation operation)
    {
        if (!CanAddOperation)
        {
            throw new InvalidOperationException("Cannot remove operations while queue is processing");
        }

        if (operation.Status == OperationStatus.InProgress)
        {
            throw new InvalidOperationException("Cannot remove operation that is currently in progress");
        }

        _ = _queue.Remove(operation);
        OnPropertyChanged(nameof(CanStartQueue));
    }

    /// <summary>
    /// Clear all pending operations
    /// </summary>
    public void ClearPending()
    {
        if (!CanAddOperation)
        {
            throw new InvalidOperationException("Cannot clear queue while processing");
        }

        var pending = _queue.Where(op => op.Status == OperationStatus.Pending).ToList();
        foreach (var op in pending)
        {
            _ = _queue.Remove(op);
        }
        OnPropertyChanged(nameof(CanStartQueue));
    }

    /// <summary>
    /// Clear completed and failed operations
    /// </summary>
    public void ClearCompleted()
    {
        var completed = _queue.Where(op =>
            op.Status is OperationStatus.Completed or OperationStatus.Failed or OperationStatus.Cancelled).ToList();

        foreach (var op in completed)
        {
            _ = _queue.Remove(op);
        }
    }

    /// <summary>
    /// Move operation up in the queue
    /// </summary>
    public void MoveUp(QueuedOperation operation)
    {
        if (!CanAddOperation || operation.Status != OperationStatus.Pending)
        {
            return;
        }

        int index = _queue.IndexOf(operation);
        if (index > 0)
        {
            _queue.Move(index, index - 1);
        }
    }

    /// <summary>
    /// Move operation down in the queue
    /// </summary>
    public void MoveDown(QueuedOperation operation)
    {
        if (!CanAddOperation || operation.Status != OperationStatus.Pending)
        {
            return;
        }

        int index = _queue.IndexOf(operation);
        if (index < _queue.Count - 1)
        {
            _queue.Move(index, index + 1);
        }
    }

    /// <summary>
    /// Verify SYSTEM access to imported profile (critical for GPSVC)
    /// </summary>
    private void VerifyImportSecurity(ImportOperation importOp)
    {
        try
        {
            // Construct profile path properly (avoid ".." in path for clean display)
            // User profiles are typically at C:\Users\<username>
            string usersFolder = System.IO.Path.GetDirectoryName(
                Environment.GetFolderPath(Environment.SpecialFolder.UserProfile))
                ?? @"C:\Users";
            string profilePath = System.IO.Path.Combine(usersFolder, importOp.TargetUsername);

            // Normalize the path to remove any ".." artifacts
            profilePath = System.IO.Path.GetFullPath(profilePath);

            if (!System.IO.Directory.Exists(profilePath))
            {
                Debug.WriteLine($"Cannot verify security: profile path not found: {profilePath}");
                return;
            }

            Debug.WriteLine($"Verifying SYSTEM access for imported profile: {profilePath}");

            // Call the native security verification/repair
            var verifyResult = OpenWizz.UI.Interop.ProfileSecurityManager.RepairProfilePermissions(
                profilePath,
                importOp.TargetUsername);

            // Only show warning if both Success is false AND VerificationPassed is false
            // If Success is true but VerificationPassed is false, permissions were set but
            // verification couldn't confirm (e.g., due to timing or registry hive being loaded)
            if (!verifyResult.Success && !verifyResult.VerificationPassed)
            {
                string ntuserPath = System.IO.Path.Combine(profilePath, "NTUSER.DAT");
                var secLoc = LocalizationManager.Instance;
                string warningMessage = string.Format(
                    secLoc["Shared.Message_SecurityWarning_Body"],
                    importOp.TargetUsername,
                    ntuserPath);

                Debug.WriteLine($"SECURITY VERIFICATION FAILED: {warningMessage}");

                Application.Current.Dispatcher.Invoke(() =>
                {
                    Views.ThemedMessageBoxWindow.Show(
                        warningMessage,
                        secLoc["Shared.Message_SecurityWarning_Title"],
                        System.Windows.MessageBoxButton.OK,
                        System.Windows.MessageBoxImage.Warning);
                });
            }
            else if (!verifyResult.VerificationPassed && verifyResult.Success)
            {
                // Permissions were set but verification couldn't confirm - log but don't warn user
                Debug.WriteLine($"SECURITY: Permissions applied but verification could not confirm SYSTEM access. " +
                    $"This may happen if the user is currently logged in or registry hive is loaded. " +
                    $"Items processed: {verifyResult.ItemsProcessed}");
            }
            else
            {
                Debug.WriteLine($"SECURITY VERIFICATION PASSED: SYSTEM has proper access to profile ({verifyResult.ItemsProcessed} items processed)");
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Error during security verification: {ex.Message}");
            // Don't show popup for exceptions - just log them
        }
    }

    /// <summary>
    /// Cleans up migration report files and desktop.ini from the imported profile.
    /// </summary>
    private static void CleanupPostImportFiles(string targetUsername)
    {
        try
        {
            string usersFolder = System.IO.Path.GetDirectoryName(
                Environment.GetFolderPath(Environment.SpecialFolder.UserProfile)) ?? @"C:\Users";
            string profilePath = System.IO.Path.GetFullPath(System.IO.Path.Combine(usersFolder, targetUsername));

            if (!System.IO.Directory.Exists(profilePath)) return;

            int cleanedCount = CleanupMigrationReports(profilePath);
            cleanedCount += CleanupDesktopIni(profilePath);

            if (cleanedCount > 0)
            {
                Debug.WriteLine($"Post-import cleanup: removed {cleanedCount} artifact(s) from {targetUsername}'s profile");
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Error during post-import file cleanup: {ex.Message}");
        }
    }

    private static int CleanupMigrationReports(string profilePath)
    {
        int cleanedCount = 0;
        string[] unwantedPatterns = [
            "MigrationReport*.html", "MigrationReport*.txt",
            "MigrationReport*.log", "migration_report*.*"
        ];

        foreach (var pattern in unwantedPatterns)
        {
            try
            {
                var files = System.IO.Directory.GetFiles(profilePath, pattern, System.IO.SearchOption.TopDirectoryOnly);
                foreach (var file in files)
                {
                    try
                    {
                        System.IO.File.SetAttributes(file, System.IO.FileAttributes.Normal);
                        System.IO.File.Delete(file);
                        cleanedCount++;
                    }
                    catch (Exception ex) { Debug.WriteLine($"Failed to delete {file}: {ex.Message}"); }
                }
            }
            catch (Exception ex) { Debug.WriteLine($"Error enumerating {pattern}: {ex.Message}"); }
        }
        return cleanedCount;
    }

    private static int CleanupDesktopIni(string profilePath)
    {
        int cleanedCount = 0;
        try
        {
            var enumOptions = new System.IO.EnumerationOptions
            {
                IgnoreInaccessible = true,
                RecurseSubdirectories = true
            };

            var desktopIniFiles = System.IO.Directory.EnumerateFiles(profilePath, "desktop.ini", enumOptions);
            foreach (var desktopIni in desktopIniFiles)
            {
                try
                {
                    var fi = new System.IO.FileInfo(desktopIni);
                    if (fi.LastWriteTime > DateTime.Now.AddHours(-1))
                    {
                        System.IO.File.SetAttributes(desktopIni, System.IO.FileAttributes.Normal);
                        System.IO.File.Delete(desktopIni);
                        cleanedCount++;
                    }
                }
                catch (Exception ex) { Debug.WriteLine($"Failed to delete desktop.ini at {desktopIni}: {ex.Message}"); }
            }
        }
        catch (Exception ex) { Debug.WriteLine($"Error enumerating desktop.ini files: {ex.Message}"); }
        return cleanedCount;
    }

    protected void OnPropertyChanged(string propertyName) => PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
}

// QueueOperationResult has been moved to QueueTypes.cs

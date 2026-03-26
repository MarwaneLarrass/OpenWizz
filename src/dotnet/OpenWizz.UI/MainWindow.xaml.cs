// ============================================================================
// MainWindow.xaml.cs
// Main window logic for OpenWizz Profile Migration Tool
// This is the core partial class - additional functionality in:
//   - MainWindow.Profiles.cs  (Profile management)
//   - MainWindow.Import.cs    (Import tab functionality)
//   - MainWindow.Events.cs    (Event handlers)
//   - MainWindow.Helpers.cs   (Utility methods)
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

namespace OpenWizz.UI;
/// <summary>
/// Main application window for OpenWizz Profile Migration Tool.
/// This partial class contains core initialization and fields.
/// </summary>
public partial class MainWindow : Window
{
    #region Fields

    private ICoreApiService? _coreApi;
    private QueueManager? _queueManager;
    private readonly LocalizationManager _loc = LocalizationManager.Instance;
    private readonly DialogService? _dialogService;
    private ObservableCollection<UserProfile> _allProfiles = [];
    private UserProfile? _selectedProfile;
    private List<UserProfile> _selectedProfiles = []; // Multi-selection support
    private bool _isInitialized = false;
    private readonly ObservableCollection<Models.BatchImportEntry> _batchEntries = [];
    private Models.BatchImportEntry? _selectedBatchEntry;
    private bool _newAccountMode = false;
    private readonly List<string> _availableDomains = [];
    private bool _showSystemProfiles = false;
    private string _lastQueueStageLog = string.Empty;
    private string _lastQueueStatusLog = string.Empty;

    // Password for encrypted archive imports (used by import operations)
    private string _importArchivePassword = string.Empty;
    private readonly Dictionary<string, string> _archiveMetadata = [];
    private string? _detectedMachineDomain;
    private string? _lastLoadedImportArchivePath;

    #endregion

    #region Localization Helpers

    // Localization shortcut helper for RESX resources
    private string L(string key) => _loc[key];
    private string L(string key, params object[] args)
    {
        var format = _loc[key];
        try
        { return string.Format(format, args); }
        catch { return format; }
    }

    #endregion

    #region Constructor

    public MainWindow()
    {
        System.Diagnostics.Debug.WriteLine("[MainWindow] Constructor started");

        // Initialize services first - these were causing issues as field initializers
        try
        {
            System.Diagnostics.Debug.WriteLine("[MainWindow] Creating DialogService...");
            _dialogService = new DialogService();
            System.Diagnostics.Debug.WriteLine("[MainWindow] DialogService created");
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"[MainWindow] Service initialization failed: {ex.Message}");
            System.Diagnostics.Debug.WriteLine($"[MainWindow] Inner: {ex.InnerException?.Message}");
            // Continue with null services - will use fallback in L() method
        }

        try
        {
            System.Diagnostics.Debug.WriteLine("[MainWindow] Calling InitializeComponent...");
            InitializeComponent();
            System.Diagnostics.Debug.WriteLine("[MainWindow] InitializeComponent completed successfully");
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"[MainWindow] InitializeComponent failed: {ex.Message}");
            System.Diagnostics.Debug.WriteLine($"[MainWindow] Exception type: {ex.GetType().FullName}");
            System.Diagnostics.Debug.WriteLine($"[MainWindow] Inner exception: {ex.InnerException?.Message}");
            System.Diagnostics.Debug.WriteLine($"[MainWindow] Inner exception type: {ex.InnerException?.GetType().FullName}");
            System.Diagnostics.Debug.WriteLine($"[MainWindow] Stack trace: {ex.StackTrace}");
            System.Diagnostics.Debug.WriteLine($"[MainWindow] Inner stack trace: {ex.InnerException?.StackTrace}");

            // Build detailed error message with full stack
            var errorMsg = new System.Text.StringBuilder();
            errorMsg.AppendLine("MainWindow XAML initialization failed!");
            errorMsg.AppendLine();
            errorMsg.AppendLine($"Error: {ex.Message}");
            errorMsg.AppendLine();
            errorMsg.AppendLine($"Inner: {ex.InnerException?.Message}");
            errorMsg.AppendLine();
            errorMsg.AppendLine($"Type: {ex.InnerException?.GetType().FullName}");
            errorMsg.AppendLine();
            errorMsg.AppendLine("--- Inner Stack Trace ---");
            errorMsg.AppendLine(ex.InnerException?.StackTrace ?? "No inner stack trace");

            // Try to show error in message box before re-throwing
            try
            {
                System.Windows.MessageBox.Show(
                    errorMsg.ToString(),
                    "OpenWizz Debug Error",
                    System.Windows.MessageBoxButton.OK,
                    System.Windows.MessageBoxImage.Error);
            }
            catch
            {
                // Swallow exception - we're already in error handling mode and about to re-throw
            }

            throw; // Re-throw to be caught by App.xaml.cs
        }

        try
        {
            ResolveCoreServices();
            WireMainWindowLoadedHandler();
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"[MainWindow] Post-init setup failed: {ex.Message}");
            ShowWarning($"{L("Shared.Message_Error")}: {ex.Message}");
        }

        System.Diagnostics.Debug.WriteLine("[MainWindow] Constructor completed");
    }

    private void ResolveCoreServices()
    {
        System.Diagnostics.Debug.WriteLine("[MainWindow] Resolving CoreApiService/QueueManager...");

        if (Application.Current is App app && app.ServiceProvider is IServiceProvider serviceProvider)
        {
            _coreApi = serviceProvider.GetService(typeof(ICoreApiService)) as ICoreApiService;
            _queueManager = serviceProvider.GetService(typeof(QueueManager)) as QueueManager;
        }

        if (_coreApi is null)
        {
            _coreApi = new CoreApiService();
        }

        if (_queueManager is null)
        {
            _queueManager = new QueueManager(_coreApi);
        }

        System.Diagnostics.Debug.WriteLine("[MainWindow] Services resolved successfully");
    }

    private void WireMainWindowLoadedHandler()
    {
        // Initialize Queue Panel after component initialization
        Loaded += async (s, e) =>
        {
            System.Diagnostics.Debug.WriteLine("[MainWindow] Loaded event fired");

            // Apply dark mode to title bar
            WindowThemeHelper.ApplyTheme(this);

            // Subscribe to theme changes
            ThemeService.Instance.ThemeChanged += (_, theme) => WindowThemeHelper.ApplyTheme(this);

            // Subscribe to localization changes
            _loc.PropertyChanged += (_, args) =>
            {
                if (string.IsNullOrEmpty(args.PropertyName) || args.PropertyName == "CurrentCulture")
                {
                    UpdateLocalizedStrings();
                }
            };

            // Subscribe to ShowSystemProfiles setting changes
            Views.SettingsView.ShowSystemProfilesChanged += OnShowSystemProfilesChanged;

            // Load initial ShowSystemProfiles setting
            var settings = AppSettings.Load();
            _showSystemProfiles = settings.ShowSystemProfiles;

            try
            {
                if (_queueManager is not null)
                {
                    QueuePanelControl.Initialize(_queueManager);

                    _queueManager.Queue.CollectionChanged += Queue_CollectionChangedForLogging;
                    foreach (var queuedOperation in _queueManager.Queue)
                    {
                        queuedOperation.PropertyChanged += QueueOperation_PropertyChanged;
                    }

                    _queueManager.DetailedProgress.PropertyChanged += QueueDetailedProgress_PropertyChanged;

                    // Wire up queue events to the Logs view
                    _queueManager.OperationCompleted += (_, op) =>
                        LogSuccess($"{op.Type} completed: {op.Description}");
                    _queueManager.OperationFailed += (_, op) =>
                        LogError($"{op.Type} failed: {op.Description} — {op.ErrorMessage}");
                    _queueManager.QueueCompleted += async (_, _) =>
                    {
                        LogInfo("Queue processing finished");
                        _lastQueueStageLog = string.Empty;
                        _lastQueueStatusLog = string.Empty;
                        await Dispatcher.InvokeAsync(async () =>
                        {
                            _coreApi?.RefreshProfiles();
                            await RefreshProfilesAsync();
                            LoadImportTargetUsers();
                        });
                    };
                }

                // Initialize AdvancedView with CoreApiService (removed - Advanced tab disabled)

                // Wire ProfileMigrationView ViewModel
                var migrationService = new Core.Impl.ProfileMigrationService();
                ProfileMigrationPanel.DataContext =
                    new ViewModels.ProfileMigrationViewModel(migrationService);
            }
            catch (Exception ex)
            {
                ShowWarning($"{L("Shared.Message_Error")}: {ex.Message}");
            }

            // Initialize preset manager
            InitializePresetManager();

            // Initialize import UI
            InitializeImportTab();

            // Auto-load profiles on startup
            await InitializeAndLoadProfilesAsync();
        };
    }

    /// <summary>
    /// Updates all localized strings in the UI when language changes
    /// </summary>
    private void UpdateLocalizedStrings()
    {
        // Update window title
        Title = L("Shared.App_Title");

        // Refresh data grid to update status text
        ProfilesDataGrid?.Items.Refresh();

        // Update selected profile text
        SelectedProfileText?.SetCurrentValue(System.Windows.Controls.TextBlock.TextProperty,
            _selectedProfile is not null
                ? L("Profiles.Profiles_Selected", _selectedProfile.Username, _selectedProfile.FormattedSize)
                : L("Profiles.Profiles_NoSelection"));
    }

    private void Queue_CollectionChangedForLogging(object? sender, System.Collections.Specialized.NotifyCollectionChangedEventArgs e)
    {
        if (e.NewItems != null)
        {
            foreach (var item in e.NewItems.OfType<QueuedOperation>())
            {
                item.PropertyChanged += QueueOperation_PropertyChanged;
            }
        }

        if (e.OldItems != null)
        {
            foreach (var item in e.OldItems.OfType<QueuedOperation>())
            {
                item.PropertyChanged -= QueueOperation_PropertyChanged;
            }
        }
    }

    private void QueueOperation_PropertyChanged(object? sender, System.ComponentModel.PropertyChangedEventArgs e)
    {
        if (e.PropertyName != nameof(QueuedOperation.Status) || sender is not QueuedOperation operation)
        {
            return;
        }

        if (operation.Status == OperationStatus.InProgress)
        {
            LogInfo($"{operation.Type} started: {operation.Description}");
        }
        else if (operation.Status == OperationStatus.Cancelled)
        {
            LogWarning($"{operation.Type} cancelled: {operation.Description}");
        }
    }

    private void QueueDetailedProgress_PropertyChanged(object? sender, System.ComponentModel.PropertyChangedEventArgs e)
    {
        if (_queueManager?.IsProcessing != true)
        {
            return;
        }

        var detailedProgress = _queueManager.DetailedProgress;

        if (e.PropertyName == nameof(DetailedProgress.CurrentStage))
        {
            var stageText = detailedProgress.StageText;
            if (!string.IsNullOrWhiteSpace(stageText) && !string.Equals(stageText, _lastQueueStageLog, StringComparison.Ordinal))
            {
                _lastQueueStageLog = stageText;
                LogInfo(stageText);
            }
            return;
        }

        if (e.PropertyName == nameof(DetailedProgress.CurrentFile))
        {
            var status = detailedProgress.CurrentFile?.Trim();
            if (string.IsNullOrWhiteSpace(status) || string.Equals(status, _lastQueueStatusLog, StringComparison.Ordinal))
            {
                return;
            }

            _lastQueueStatusLog = status;
            LogDebug(status);
        }
    }

    /// <summary>
    /// Handle ShowSystemProfiles setting change
    /// </summary>
    private void OnShowSystemProfilesChanged(object? sender, bool showSystemProfiles)
    {
        _showSystemProfiles = showSystemProfiles;
        System.Diagnostics.Debug.WriteLine($"[MainWindow] ShowSystemProfiles changed to: {showSystemProfiles}");

        // Refresh the profile display with new filter
        UpdateProfileDisplay();
    }

    private async Task InitializeAndLoadProfilesAsync()
    {
        SetStatus(L("Shared.Status_Working"), true);

        try
        {
            // Ensure CoreApi is initialized
            if (_coreApi is not null)
            {
                bool initialized = await Task.Run(_coreApi.Initialize);
                if (!initialized)
                {
                    // Silently continue with mock data - don't show warning
                    // The UI will still work with mock profile data
                    System.Diagnostics.Debug.WriteLine("Core API initialization failed - using mock data");
                    SetStatus(L("Shared.Status_Ready"), false);
                }
            }
            else
            {
                ShowError(L("Shared.Message_Error"));
                SetStatus(L("Shared.Status_Error"), false, true);
                return;
            }

            await RefreshProfilesAsync();
            _isInitialized = true;
        }
        catch (Exception ex)
        {
            // Log error but continue with mock data
            System.Diagnostics.Debug.WriteLine($"Startup error: {ex.Message}");
            SetStatus(L("Shared.Status_Ready"), false);
            _isInitialized = true; // Allow UI interaction even on error
            await RefreshProfilesAsync(); // Try to load mock profiles
        }
    }

    protected override void OnClosed(EventArgs e)
    {
        // Dispose tool services that hold native handles
        _p2pTransferService?.Dispose();
        _transwizImportService?.Dispose();

        base.OnClosed(e);
    }

    #endregion
}

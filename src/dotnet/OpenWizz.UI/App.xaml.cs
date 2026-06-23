// ============================================================================
// App.xaml.cs
// Application entry point with proper localization initialization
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

using Microsoft.Extensions.DependencyInjection;
using OpenWizz.UI.Resources;
using OpenWizz.UI.Views;
using System.Globalization;
using System.Text;

namespace OpenWizz.UI;

/// <summary>
/// Application entry point with proper initialization sequence.
/// </summary>
public partial class App : System.Windows.Application
{
    private enum LogSeverity
    {
        Info,
        Warn,
        Error
    }

    private IServiceProvider? _serviceProvider;
    private SplashScreenWindow? _splashScreen;

    internal IServiceProvider? ServiceProvider => _serviceProvider;

    /// <summary>
    /// Static constructor - ensures localization is initialized before ANY XAML is parsed.
    /// This is critical for proper localization using the new RESX-based system.
    /// </summary>
    static App()
    {
        InitializeLocalizationBeforeXaml();
    }

    public App()
    {
        // Constructor runs after static constructor and XAML initialization
        Debug("App constructor called");
    }

    /// <summary>
    /// Initialize localization BEFORE any XAML parsing occurs using the new RESX-based system.
    /// This ensures all resource bindings have translations available.
    /// </summary>
    private static void InitializeLocalizationBeforeXaml()
    {
        try
        {
            Debug("=== Initializing RESX-based Localization (Before XAML) ===");
            Debug($"AppContext.BaseDirectory: {AppContext.BaseDirectory}");
            Debug($"Settings file path: {AppSettings.SettingsPath}");

            // Get LocalizationManager instance
            var localizationManager = LocalizationManager.Instance;

            // Load saved language preference from settings
            var settings = AppSettings.Load();
            var savedLanguage = settings.Language?.ToLowerInvariant()?.Trim() ?? "auto";
            Debug($"Saved language setting: '{savedLanguage}'");

            // Determine and apply language
            string languageToApply;
            if (string.IsNullOrEmpty(savedLanguage) || savedLanguage == "auto")
            {
                // Use system's current UI culture
                var systemCulture = CultureInfo.CurrentUICulture;
                languageToApply = systemCulture.TwoLetterISOLanguageName.ToLowerInvariant();
                Debug($"Auto-detect selected, system language: {languageToApply}");
            }
            else
            {
                // Use saved specific language
                languageToApply = savedLanguage;
                Debug($"Using saved specific language: {languageToApply}");
            }

            // Apply the culture
            try
            {
                localizationManager.SetCulture(languageToApply);
                Debug($"Culture applied: {localizationManager.CurrentCulture.Name}");
            }
            catch (Exception ex)
            {
                Debug($"Failed to set culture '{languageToApply}': {ex.Message}. Using default.");
            }

            Debug($"Final culture: {localizationManager.CurrentCulture.Name}");
            Debug("=== RESX Localization Initialization Complete ===");
        }
        catch (Exception ex)
        {
            Debug($"ERROR initializing localization: {ex.Message}");
            Debug(ex.StackTrace ?? "");
        }
    }

    /// <summary>
    /// Gets the current theme service instance.
    /// </summary>
    public static IThemeService Theme => ThemeService.Instance;

    /// <summary>
    /// Gets a localized string by key using RESX resources.
    /// Key format: "Module.Key" (e.g., "Shared.App_Title", "Import.Header")
    /// </summary>
    public static string L(string key) =>
        string.IsNullOrWhiteSpace(key)
            ? throw new ArgumentException("Resource key cannot be null or whitespace.", nameof(key))
            : LocalizationManager.Instance[key];

    /// <summary>
    /// Gets a localized string with format parameters using RESX resources.
    /// </summary>
    public static string L(string key, params object[] args)
    {
        if (string.IsNullOrWhiteSpace(key))
        {
            throw new ArgumentException("Resource key cannot be null or whitespace.", nameof(key));
        }

        ArgumentNullException.ThrowIfNull(args);

        var format = LocalizationManager.Instance[key];
        try
        {
            return string.Format(format, args);
        }
        catch (FormatException ex)
        {
            Debug($"WARNING: Failed to format localization key '{key}': {ex.Message}");
            return format;
        }
    }

    protected override void OnStartup(StartupEventArgs e)
    {
        base.OnStartup(e);

        Debug("OnStartup - initializing crash handler");

        // Initialize crash handler (without watchdog by default)
        // Wrap in try-catch to handle missing DLL gracefully
        try
        {
            bool crashHandlerOk = CrashHandler.Initialize(enableWatchdog: false);
            if (!crashHandlerOk)
            {
                Debug("WARNING: Crash handler could not be initialized (native DLL may be missing)");
            }
        }
        catch (DllNotFoundException dllEx)
        {
            Debug($"ERROR: Native DLL not found: {dllEx.Message}");
            Debug("Application will continue but crash handling will be disabled");
            Debug($"DLL search path: {AppContext.BaseDirectory}");

            // Show error dialog
            MessageBox.Show(
                $"Native library OpenWizz.dll could not be loaded.\n\n" +
                $"Error: {dllEx.Message}\n\n" +
                $"Application directory: {AppContext.BaseDirectory}\n\n" +
                $"The application will continue but some features may not work.\n\n" +
                $"To fix this issue:\n" +
                $"1. Rebuild the solution\n" +
                $"2. Ensure the 'dll' C++ project builds successfully\n" +
                $"3. Check build output for any copy errors",
                "Native DLL Loading Error",
                MessageBoxButton.OK,
                MessageBoxImage.Warning);
        }
        catch (BadImageFormatException badImageEx)
        {
            Debug($"ERROR: DLL architecture mismatch: {badImageEx.Message}");
            MessageBox.Show(
                $"OpenWizz.dll has wrong architecture (32/64-bit mismatch).\n\n" +
                $"Error: {badImageEx.Message}\n\n" +
                $"Rebuild the solution for x64 platform.",
                "DLL Architecture Mismatch",
                MessageBoxButton.OK,
                MessageBoxImage.Error);
            Shutdown(1);
            return;
        }
        catch (Exception ex)
        {
            Debug($"ERROR initializing crash handler: {ex.Message}");
        }

        // Check for other instances and kill them if needed (for development convenience)
        try
        {
            if (CrashHandler.IsOtherInstanceRunning())
            {
                Debug("Another instance detected - killing it");
                int killed = CrashHandler.KillOtherInstances();
                Debug($"Killed {killed} other instance(s)");
                System.Threading.Thread.Sleep(500); // Wait for handles to be released
            }
        }
        catch (Exception ex)
        {
            Debug($"WARNING: Could not check for other instances: {ex.Message}");
        }

        Debug("OnStartup - showing splash screen");

        // Show splash screen immediately
        _splashScreen = new SplashScreenWindow();
        _splashScreen.Show();

        // Run initialization asynchronously
        Task.Run(async () =>
        {
            try
            {
                await InitializeApplicationAsync();
            }
            catch (Exception ex)
            {
                Debug($"Startup error: {ex.Message}");

                // Show error on splash screen
                _splashScreen?.SetError(L("Shared.Splash_StartupFailed"), ex.Message);
                await Task.Delay(3000);

                await Dispatcher.InvokeAsync(() =>
                {
                    MessageBox.Show(
                        $"{L("Shared.Common_Error")}: {ex.Message}\n\n{ex.InnerException?.Message}",
                        "OpenWizz Error",
                        MessageBoxButton.OK,
                        MessageBoxImage.Error);
                    Shutdown(1);
                });
            }
        });
    }

    private async Task InitializeApplicationAsync()
    {
        _splashScreen?.UpdateProgress(10, L("Shared.Splash_ConfiguringServices"), L("Shared.Splash_SettingUpDI"));
        ConfigureServices();

        _splashScreen?.UpdateProgress(35, L("Shared.Splash_LoadingTheme"), L("Shared.Splash_DetectingTheme"));
        ApplyThemeFromSettings();

        _splashScreen?.UpdateProgress(50, L("Shared.Splash_LoadingLocalization"), L("Shared.Splash_DetectingLanguage"));

        _splashScreen?.UpdateProgress(65, L("Shared.Splash_InitializingCore"), L("Shared.Splash_ConnectingLibrary"));
        _serviceProvider?.GetRequiredService<ICoreApiService>()?.Initialize();

        _splashScreen?.UpdateProgress(20, L("Shared.Splash_RunningDiagnostics"), L("Shared.Splash_CheckingIssues"));

        // Run I/O and external checks in parallel to optimize launch time
        var diagTask = RunStartupDiagnosticsAsync();
        var depTask = CheckAndHandleDependenciesAsync();
        var privTask = InitializePrivilegesAsync();

        await Task.WhenAll(diagTask, depTask, privTask);

        _splashScreen?.UpdateProgress(85, L("Shared.Splash_LoadingInterface"), L("Shared.Splash_PreparingWindow"));

        var mainWindow = await CreateMainWindowWithFallbackAsync();
        if (mainWindow is null)
        {
            return;
        }

        _splashScreen?.SetSuccess(L("Shared.Splash_Ready"));
        await Task.Delay(200); // Short delay to let user see ready state
        await ShowMainWindowAndCloseSplashAsync(mainWindow);
    }

    private async Task UpdateSplashProgressAsync(int percent, string title, string subtitle, int delayMs)
    {
        _splashScreen?.UpdateProgress(percent, title, subtitle);
        await Task.Delay(Math.Min(delayMs, 10)); // Reduce artificial delay
    }

    private static void ApplyThemeFromSettings()
    {
        try
        {
            var settings = AppSettings.Load();
            var savedTheme = settings.Theme switch
            {
                "Light" => AppTheme.Light,
                "Dark" => AppTheme.Dark,
                _ => AppTheme.System
            };

            ThemeService.Instance.SetTheme(savedTheme);
        }
        catch (Exception ex)
        {
            Debug($"WARNING: Failed to apply saved theme: {ex.Message}");
            ThemeService.Instance.SetTheme(AppTheme.System);
        }
    }

    private async Task InitializePrivilegesAsync()
    {
        var privilegeService = _serviceProvider?.GetService<IMigrationPrivilegeService>();
        if (privilegeService is null)
        {
            return;
        }

        var privilegeResult = await privilegeService.InitializePrivilegesAsync();
        if (!privilegeResult.IsAdmin)
        {
            Debug("WARNING: Not running as Administrator - some features will be limited");
            return;
        }

        if (!privilegeResult.Success)
        {
            Debug($"WARNING: Privilege initialization issues: {privilegeResult.ErrorMessage}");
        }
    }

    private async Task<MainWindow?> CreateMainWindowWithFallbackAsync()
    {
        MainWindow? mainWindow = null;
        Exception? creationException = null;

        await Dispatcher.InvokeAsync(() =>
        {
            try
            {
                Debug("Attempting to create MainWindow via DI...");
                mainWindow = _serviceProvider?.GetRequiredService<MainWindow>();
                Debug("MainWindow created successfully via DI");
            }
            catch (Exception ex)
            {
                Debug($"DI creation failed: {ex.Message}");
                Debug($"Inner exception: {ex.InnerException?.Message}");
                Debug($"Stack trace: {ex.StackTrace}");

                try
                {
                    Debug("Attempting direct MainWindow creation...");
                    mainWindow = new MainWindow();
                    Debug("MainWindow created successfully directly");
                }
                catch (Exception ex2)
                {
                    Debug($"Direct creation also failed: {ex2.Message}");
                    Debug($"Inner exception: {ex2.InnerException?.Message}");
                    Debug($"Stack trace: {ex2.StackTrace}");
                    creationException = ex2;
                }
            }
        });

        if (mainWindow is not null)
        {
            return mainWindow;
        }

        if (creationException is null)
        {
            await Dispatcher.InvokeAsync(() =>
            {
                MessageBox.Show("Failed to create main window.", "OpenWizz Error", MessageBoxButton.OK, MessageBoxImage.Error);
                Shutdown(1);
            });
            return null;
        }

        var innerMsg = creationException.InnerException?.Message ?? "No inner exception";
        var errorDetails = $"Failed to create main window.\n\n" +
                           $"Error: {creationException.Message}\n\n" +
                           $"Inner: {innerMsg}\n\n" +
                           $"Please check that all required resources are available.";

        _splashScreen?.SetError("Startup Failed", errorDetails);
        await Task.Delay(5000);

        await Dispatcher.InvokeAsync(() =>
        {
            MessageBox.Show(errorDetails, "OpenWizz Error", MessageBoxButton.OK, MessageBoxImage.Error);
            Shutdown(1);
        });

        return null;
    }

    private async Task ShowMainWindowAndCloseSplashAsync(MainWindow mainWindow)
    {
        await Dispatcher.InvokeAsync(async () =>
        {
            mainWindow.Show();

            if (_splashScreen is null)
            {
                return;
            }

            await _splashScreen.CloseWithAnimation();
            _splashScreen = null;
        });
    }

    private void ConfigureServices()
    {
        var services = new ServiceCollection();

        // Register Core Services
        services.AddSingleton<ICoreApiService, CoreApiService>();
        services.AddSingleton<IDialogService, DialogService>();
        services.AddSingleton<IMigrationPrivilegeService, MigrationPrivilegeService>();
        services.AddSingleton<QueueManager>();

        // Register Theme service
        services.AddSingleton<IThemeService>(ThemeService.Instance);

        // Register ViewModels
        services.AddTransient<MainViewModel>();
        services.AddTransient<ExportViewModel>(sp =>
            new ExportViewModel(
                sp.GetRequiredService<ICoreApiService>(),
                sp.GetRequiredService<QueueManager>()));
        services.AddTransient<ImportViewModel>(sp =>
            new ImportViewModel(
                sp.GetRequiredService<ICoreApiService>(),
                sp.GetRequiredService<QueueManager>()));
        services.AddTransient<SettingsViewModel>();
        services.AddTransient<ProfilesViewModel>(sp =>
            new ProfilesViewModel(
                sp.GetRequiredService<ICoreApiService>(),
                sp.GetRequiredService<QueueManager>()));
        services.AddTransient<AdvancedViewModel>(sp =>
            new AdvancedViewModel(
                sp.GetRequiredService<ICoreApiService>()));
        services.AddSingleton<QueueViewModel>(sp =>
            new QueueViewModel(
                sp.GetRequiredService<QueueManager>()));

        // Register Views
        services.AddSingleton<MainWindow>();

        _serviceProvider = services.BuildServiceProvider();
    }

    protected override void OnExit(ExitEventArgs e)
    {
        // Shutdown crash handler
        CrashHandler.Shutdown();

        if (_serviceProvider is IDisposable disposable)
        {
            disposable.Dispose();
        }

        if (ThemeService.Instance is IDisposable themeDisposable)
        {
            themeDisposable.Dispose();
        }

        base.OnExit(e);
    }

    /// <summary>
    /// Run comprehensive startup diagnostics
    /// </summary>
    private async Task<DiagnosticReport?> RunStartupDiagnosticsAsync()
    {
        try
        {
            Debug("=== Running Startup Diagnostics ===");

            var diagnosticService = new StartupDiagnosticService();
            var report = await diagnosticService.RunDiagnosticsAsync(status =>
                Debug($"Diagnostic: {status}"));

            Debug(report.GetSummary());
            LogDiagnosticIssues(report);

            if (report.HasCriticalIssues || report.HasErrors)
            {
                var criticalIssues = report.Issues
                    .Where(i => i.Severity is DiagnosticSeverity.Critical or DiagnosticSeverity.Error)
                    .ToList();

                var errorMessage = BuildDiagnosticErrorMessage(criticalIssues);
                await AppendDiagnosticReportPathAsync(report, errorMessage);
                await ShowDiagnosticDialogAsync(report, errorMessage.ToString());
            }
            else if (report.HasWarnings)
            {
                Debug($"Startup diagnostics found {report.Issues.Count(i => i.Severity == DiagnosticSeverity.Warning)} warnings (not showing to user)");
            }
            else
            {
                Debug("✅ All startup diagnostics passed!");
            }

            Debug("=== Diagnostic Scan Complete ===");
            return report;
        }
        catch (Exception ex)
        {
            Debug($"ERROR running startup diagnostics: {ex.Message}");
            Debug(ex.StackTrace ?? "");
            return null;
        }
    }

    private static void LogDiagnosticIssues(DiagnosticReport report)
    {
        foreach (var issue in report.Issues.OrderByDescending(i => i.Severity))
        {
            Debug($"[{issue.Severity}] {issue.Category}: {issue.Title}");
            if (!string.IsNullOrEmpty(issue.Description))
            {
                Debug($"  {issue.Description}");
            }

            if (!string.IsNullOrEmpty(issue.SuggestedFix))
            {
                Debug($"  Fix: {issue.SuggestedFix}");
            }
        }
    }

    private static StringBuilder BuildDiagnosticErrorMessage(IReadOnlyCollection<DiagnosticIssue> criticalIssues)
    {
        var errorMessage = new StringBuilder();
        errorMessage.AppendLine("OpenWizz detected the following issues during startup:");
        errorMessage.AppendLine();

        foreach (var issue in criticalIssues.Take(5))
        {
            errorMessage.AppendLine($"❌ {issue.Title}");
            errorMessage.AppendLine($"   {issue.Description}");
            if (!string.IsNullOrEmpty(issue.SuggestedFix))
            {
                errorMessage.AppendLine($"   💡 {issue.SuggestedFix}");
            }
            errorMessage.AppendLine();
        }

        if (criticalIssues.Count > 5)
        {
            errorMessage.AppendLine($"... and {criticalIssues.Count - 5} more issue(s).");
            errorMessage.AppendLine();
        }

        errorMessage.AppendLine("Check the log file for complete diagnostic report.");
        return errorMessage;
    }

    private static async Task AppendDiagnosticReportPathAsync(DiagnosticReport report, StringBuilder errorMessage)
    {
        try
        {
            var logPath = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                "OpenWizz",
                "Logs",
                $"diagnostic_report_{DateTime.Now:yyyyMMdd_HHmmss}.txt");

            var logDirectory = Path.GetDirectoryName(logPath);
            if (string.IsNullOrWhiteSpace(logDirectory))
            {
                throw new InvalidOperationException("Unable to determine diagnostic report directory.");
            }

            Directory.CreateDirectory(logDirectory);
            await File.WriteAllTextAsync(logPath, report.ToString());
            errorMessage.AppendLine($"Full report: {logPath}");
        }
        catch (Exception logEx)
        {
            Debug($"Could not write diagnostic log: {logEx.Message}");
        }
    }

    private async Task ShowDiagnosticDialogAsync(DiagnosticReport report, string errorMessage)
    {
        if (report.HasCriticalIssues)
        {
            await Dispatcher.InvokeAsync(() =>
            {
                var result = MessageBox.Show(
                    errorMessage + "\n\nDo you want to continue anyway? The application may not work correctly.",
                    "Critical Issues Detected - OpenWizz",
                    MessageBoxButton.YesNo,
                    MessageBoxImage.Warning,
                    MessageBoxResult.No);

                if (result == MessageBoxResult.No)
                {
                    Shutdown(2);
                }
            });
            return;
        }

        await Dispatcher.InvokeAsync(() =>
        {
            MessageBox.Show(
                errorMessage,
                "Issues Detected - OpenWizz",
                MessageBoxButton.OK,
                MessageBoxImage.Information);
        });
    }

    /// <summary>
    /// Check dependencies at startup and notify user about missing components
    /// </summary>
    private async Task CheckAndHandleDependenciesAsync()
    {
        try
        {
            var missingOptional = await DependencyManagerService.GetMissingOptionalDependenciesAsync();
            HandleMissingOptionalDependencies(missingOptional);

            var missingRequired = await DependencyManagerService.GetMissingRequiredDependenciesAsync();
            await HandleRequiredDependenciesAsync(missingRequired);
        }
        catch (Exception ex)
        {
            Debug($"Error checking dependencies: {ex.Message}");
        }
    }

    private void HandleMissingOptionalDependencies(IReadOnlyCollection<DependencyInfo> missingOptional)
    {
        if (missingOptional.Count == 0)
        {
            return;
        }

        Debug($"Found {missingOptional.Count} missing optional dependencies");
        CacheDependencyStatus(missingOptional);

        _ = Task.Run(() =>
        {
            Debug("Attempting silent installation of optional dependencies...");
            foreach (var dep in missingOptional)
            {
                Debug($"Optional dependency '{dep.Name}' noted but not auto-installing (only zstd is handled)");
            }
        });
    }

    private static void CacheDependencyStatus(IEnumerable<DependencyInfo> dependencies)
    {
        foreach (var dep in dependencies)
        {
            Debug($"  - {dep.Name}: {dep.FeatureAffected} will be disabled");
            string key = $"Dependency_{dep.Name}";
            Current.Properties[key] = dep.Status.ToString();
        }
    }

    private async Task HandleRequiredDependenciesAsync(List<DependencyInfo> missingRequired)
    {
        if (missingRequired.Count == 0)
        {
            _ = Task.Run(async () =>
            {
                try
                {
                    Debug("Checking for dependency updates in background...");
                    bool updated = await DependencyManagerService.CheckAndUpdateZstdAsync(autoUpdate: true);
                    if (updated)
                    {
                        Debug("Zstd was updated successfully");
                      }
                }
                catch (Exception updateEx)
                {
                    Debug($"Background update check failed: {updateEx.Message}");
                }
            });
            return;
        }

        Debug($"CRITICAL: {missingRequired.Count} required dependencies missing!");

        var zstdDep = missingRequired.FirstOrDefault(d => d.Name.Contains("Zstandard", StringComparison.OrdinalIgnoreCase));
        if (zstdDep != null)
        {
            Debug("Zstd missing - attempting silent auto-install...");
            bool installed = await DependencyManagerService.CheckAndUpdateZstdAsync(autoUpdate: true);
            if (installed)
            {
                Debug("Zstd installed successfully during startup");
                missingRequired.Remove(zstdDep);
            }
            else
            {
                Debug("Zstd silent install failed - will retry on demand");
            }
        }

        if (missingRequired.Count == 0)
        {
            return;
        }

        await Dispatcher.InvokeAsync(async () =>
        {
            foreach (var dep in missingRequired)
            {
                var notifyOperation = Dispatcher.InvokeAsync(() =>
                    DependencyManagerService.NotifyUserAboutMissingDependencyAsync(dep));
                var notificationTask = await notifyOperation.Task;
                await notificationTask;
            }
        });
    }

    [System.Diagnostics.Conditional("DEBUG")]
    private static void Debug(string message)
    {
        var severity = ParseLogSeverity(message);
        System.Diagnostics.Debug.WriteLine($"[App][{severity.ToString().ToUpperInvariant()}] {message}");
    }

    private static LogSeverity ParseLogSeverity(string message)
    {
        if (message.StartsWith("ERROR", StringComparison.OrdinalIgnoreCase) ||
            message.StartsWith("CRITICAL", StringComparison.OrdinalIgnoreCase))
        {
            return LogSeverity.Error;
        }

        if (message.StartsWith("WARNING", StringComparison.OrdinalIgnoreCase) ||
            message.StartsWith("WARN", StringComparison.OrdinalIgnoreCase))
        {
            return LogSeverity.Warn;
        }

        return LogSeverity.Info;
    }
}

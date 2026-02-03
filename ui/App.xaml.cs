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

using System;
using System.Linq;
using System.Threading.Tasks;
using System.Windows;
using Microsoft.Extensions.DependencyInjection;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Services;
using OpenWizz.UI.ViewModels;
using OpenWizz.UI.Views;

namespace OpenWizz.UI
{
    /// <summary>
    /// Application entry point with proper initialization sequence.
    /// </summary>
    public partial class App : System.Windows.Application
    {
        private IServiceProvider? _serviceProvider;
        private SplashScreenWindow? _splashScreen;

        /// <summary>
        /// Static constructor - ensures localization is initialized before ANY XAML is parsed.
        /// This is critical for proper localization.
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
        /// Initialize localization BEFORE any XAML parsing occurs.
        /// This ensures all {loc:LocalizedString} extensions have translations available.
        /// </summary>
        private static void InitializeLocalizationBeforeXaml()
        {
            try
            {
                Debug("=== Initializing Localization (Before XAML) ===");
                Debug($"AppContext.BaseDirectory: {AppContext.BaseDirectory}");
                Debug($"Settings file path: {AppSettings.SettingsPath}");
                
                // Force initialization of LocalizationService singleton
                var service = LocalizationService.Instance;
                Debug($"Service initialized: {service.IsInitialized}");
                
                // Load saved language preference from settings
                var settings = AppSettings.Load();
                var savedLanguage = settings.Language?.ToLowerInvariant()?.Trim() ?? "auto";
                Debug($"Saved language setting: '{savedLanguage}'");
                
                // Determine and apply language
                string languageToApply;
                if (string.IsNullOrEmpty(savedLanguage) || savedLanguage == "auto")
                {
                    // Detect and apply system language
                    languageToApply = service.DetectSystemLanguage();
                    Debug($"Auto-detect selected, system language detected: {languageToApply}");
                }
                else
                {
                    // Use saved specific language
                    languageToApply = savedLanguage;
                    Debug($"Using saved specific language: {languageToApply}");
                }
                
                // Apply the language
                service.SetLanguage(languageToApply);
                Debug($"Language applied: {service.CurrentLanguage}");
                
                // Verify translations are working with multiple keys
                var testKeys = new[] { "App.Name", "Import.Header", "ProfileStatus.Open", "Time.Today" };
                var failedCount = 0;
                
                foreach (var testKey in testKeys)
                {
                    var testValue = service.GetString(testKey);
                    if (testValue == testKey)
                    {
                        Debug($"WARNING: Translation returned key for '{testKey}' - missing translation!");
                        failedCount++;
                    }
                    else
                    {
                        Debug($"Translation OK: '{testKey}' = '{testValue}'");
                    }
                }
                
                if (failedCount > 0)
                {
                    Debug($"WARNING: {failedCount}/{testKeys.Length} translations failed - JSON files may not be loading!");
                    Debug($"Diagnostics:\n{service.GetDiagnostics()}");
                }
                else
                {
                    Debug("All test translations passed!");
                }
                
                Debug($"Final language: {service.CurrentLanguage}");
                Debug("=== Localization Initialization Complete ===");
            }
            catch (Exception ex)
            {
                Debug($"ERROR initializing localization: {ex.Message}");
                Debug(ex.StackTrace ?? "");
            }
        }

        /// <summary>
        /// Gets the current localization service instance.
        /// </summary>
        public static ILocalizationService Localization => LocalizationService.Instance;

        /// <summary>
        /// Gets the current theme service instance.
        /// </summary>
        public static IThemeService Theme => ThemeService.Instance;

        protected override void OnStartup(StartupEventArgs e)
        {
            base.OnStartup(e);

            Debug("OnStartup - initializing crash handler");
            
            // Initialize crash handler (without watchdog by default)
            CrashHandler.Initialize(enableWatchdog: false);
            
            // Check for other instances and kill them if needed (for development convenience)
            if (CrashHandler.IsOtherInstanceRunning())
            {
                Debug("Another instance detected - killing it");
                int killed = CrashHandler.KillOtherInstances();
                Debug($"Killed {killed} other instance(s)");
                System.Threading.Thread.Sleep(500); // Wait for handles to be released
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
                    _splashScreen?.SetError(L("Splash.StartupFailed"), ex.Message);
                    await Task.Delay(3000);
                    
                    await Dispatcher.InvokeAsync(() =>
                    {
                        MessageBox.Show(
                            $"{L("Common.Error")}: {ex.Message}\n\n{ex.InnerException?.Message}",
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
            // Step 1: Configure Dependency Injection (10%)
            _splashScreen?.UpdateProgress(10, L("Splash.ConfiguringServices"), L("Splash.SettingUpDI"));
            await Task.Delay(200);
            ConfigureServices();

            // Step 2: Check Dependencies (20%)
            _splashScreen?.UpdateProgress(20, "Checking Dependencies", "Verifying required components...");
            await Task.Delay(200);
            await CheckAndHandleDependenciesAsync();

            // Step 3: Initialize Theme Service (35%)
            _splashScreen?.UpdateProgress(35, L("Splash.LoadingTheme"), L("Splash.DetectingTheme"));
            await Task.Delay(200);
            
            // Load and apply theme from settings
            var settings = AppSettings.Load();
            var savedTheme = settings.Theme switch
            {
                "Light" => AppTheme.Light,
                "Dark" => AppTheme.Dark,
                _ => AppTheme.System
            };
            ThemeService.Instance.SetTheme(savedTheme);

            // Step 4: Localization already initialized in static constructor (50%)
            _splashScreen?.UpdateProgress(50, L("Splash.LoadingLocalization"), L("Splash.DetectingLanguage"));
            await Task.Delay(200);
            // Language was already set in InitializeLocalizationBeforeXaml()

            // Step 5: Initialize Core API (65%)
            _splashScreen?.UpdateProgress(65, L("Splash.InitializingCore"), L("Splash.ConnectingLibrary"));
            await Task.Delay(300);
            var coreApi = _serviceProvider?.GetRequiredService<ICoreApiService>();
            coreApi?.Initialize();

            // Step 6: Initialize Privileges and VSS (75%)
            _splashScreen?.UpdateProgress(75, L("Splash.InitializingPrivileges"), L("Splash.EnablingSecurityTokens"));
            await Task.Delay(200);
            var privilegeService = _serviceProvider?.GetService<IMigrationPrivilegeService>();
            PrivilegeInitResult? privilegeResult = null;
            if (privilegeService != null)
            {
                privilegeResult = await privilegeService.InitializePrivilegesAsync();
                if (!privilegeResult.IsAdmin)
                {
                    // Not running as admin - show warning but continue
                    Debug("WARNING: Not running as Administrator - some features will be limited");
                }
                else if (!privilegeResult.Success)
                {
                    Debug($"WARNING: Privilege initialization issues: {privilegeResult.ErrorMessage}");
                }
            }

            // Step 7: Loading UI Resources (85%)
            _splashScreen?.UpdateProgress(85, L("Splash.LoadingInterface"), L("Splash.PreparingWindow"));
            await Task.Delay(200);

            // Step 7: Create Main Window (95%)
            _splashScreen?.UpdateProgress(95, L("Splash.Finalizing"), L("Splash.AlmostReady"));
            await Task.Delay(150);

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
            
            // If both creation attempts failed, show detailed error
            if (mainWindow is null && creationException is not null)
            {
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
                return;
            }

            // Step 7: Complete (100%)
            _splashScreen?.SetSuccess(L("Splash.Ready"));
            await Task.Delay(400);

            // Show main window and close splash screen
            await Dispatcher.InvokeAsync(async () =>
            {
                if (mainWindow is not null)
                {
                    mainWindow.Show();
                    
                    if (_splashScreen is not null)
                    {
                        await _splashScreen.CloseWithAnimation();
                        _splashScreen = null;
                    }
                }
                else
                {
                    MessageBox.Show("Failed to create main window.", "OpenWizz Error", 
                        MessageBoxButton.OK, MessageBoxImage.Error);
                    Shutdown(1);
                }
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
            
            // Register Theme and Localization as singletons
            services.AddSingleton<IThemeService>(ThemeService.Instance);
            services.AddSingleton<ILocalizationService>(LocalizationService.Instance);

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
        /// Gets a localized string by key (shorthand).
        /// </summary>
        public static string L(string key) => Localization.GetString(key);

        /// <summary>
        /// Gets a localized string with format parameters.
        /// </summary>
        public static string L(string key, params object[] args) => Localization.GetString(key, args);

        /// <summary>
        /// Check dependencies at startup and notify user about missing components
        /// </summary>
        private async Task CheckAndHandleDependenciesAsync()
        {
            try
            {
                // Check for optional dependencies
                var missingOptional = await DependencyManagerService.GetMissingOptionalDependenciesAsync();
                
                if (missingOptional.Count > 0)
                {
                    Debug($"Found {missingOptional.Count} missing optional dependencies");
                    
                    foreach (var dep in missingOptional)
                    {
                        Debug($"  - {dep.Name}: {dep.FeatureAffected} will be disabled");
                        
                        // Store in app-level cache for later UI updates
                        string key = $"Dependency_{dep.Name}";
                        if (Current.Properties.Contains(key))
                        {
                            Current.Properties[key] = dep.Status.ToString();
                        }
                        else
                        {
                            Current.Properties.Add(key, dep.Status.ToString());
                        }
                    }
                    
                    // Show notification after main window loads (non-blocking)
                    _ = Dispatcher.InvokeAsync(async () =>
                    {
                        await Task.Delay(2000); // Wait for main window to fully load
                        
                        // Show subtle notification for optional dependencies
                        foreach (var dep in missingOptional)
                        {
                            Debug($"Optional dependency '{dep.Name}' is missing - feature '{dep.FeatureAffected}' will be disabled");
                        }
                        
                        // If user hasn't been notified before, show one-time message
                        var settings = AppSettings.Load();
                        if (!settings.DependencyNotificationShown)
                        {
                            ShowOptionalDependencyNotification(missingOptional);
                            settings.DependencyNotificationShown = true;
                            settings.Save();
                        }
                    });
                }
                
                // Check for required dependencies
                var missingRequired = await DependencyManagerService.GetMissingRequiredDependenciesAsync();
                
                if (missingRequired.Count > 0)
                {
                    Debug($"CRITICAL: {missingRequired.Count} required dependencies missing!");
                    
                    await Dispatcher.InvokeAsync(async () =>
                    {
                        foreach (var dep in missingRequired)
                        {
                            await DependencyManagerService.NotifyUserAboutMissingDependencyAsync(dep);
                        }
                    });
                }
                else
                {
                    // All required dependencies present - check for updates in background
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
                }
            }
            catch (Exception ex)
            {
                Debug($"Error checking dependencies: {ex.Message}");
            }
        }

        private async void ShowOptionalDependencyNotification(List<DependencyInfo> missingDeps)
        {
            if (missingDeps.Count == 0) return;

            // Build list of missing features
            var featuresList = string.Join("\n", missingDeps.Select(d => $"• {d.FeatureAffected} ({d.Name})"));
            
            var message = $"Some optional compression features are currently unavailable:\n\n{featuresList}\n\n" +
                         "Would you like to install them now?\n\n" +
                         "Note: This will download and install the required libraries.\n" +
                         "You can also install them later from Settings.";
            
            var result = ThemedMessageBoxWindow.Show(
                message,
                "Optional Features Setup",
                MessageBoxButton.YesNo,
                MessageBoxImage.Question);
            
            if (result == MessageBoxResult.Yes)
            {
                bool anyInstalled = false;
                
                // Try to install each missing dependency
                foreach (var dep in missingDeps)
                {
                    bool installed = await DependencyManagerService.NotifyUserAboutMissingDependencyAsync(dep, MainWindow);
                    if (installed)
                    {
                        anyInstalled = true;
                    }
                }
                
                if (anyInstalled)
                {
                    // Ask user if they want to restart
                    var restartMessage = "Dependencies have been installed successfully.\n\n" +
                                       "A restart is recommended to apply the changes.\n\n" +
                                       "Would you like to restart OpenWizz now?";
                    
                    var restartResult = ThemedMessageBoxWindow.Show(
                        restartMessage,
                        "Restart Required",
                        MessageBoxButton.YesNo,
                        MessageBoxImage.Question);
                    
                    if (restartResult == MessageBoxResult.Yes)
                    {
                        // Restart application
                        System.Diagnostics.Process.Start(Application.ResourceAssembly.Location);
                        Application.Current.Shutdown();
                    }
                }
            }
            else
            {
                // User declined - show where to install later
                ThemedMessageBoxWindow.Show(
                    "You can install these dependencies later from:\nSettings → Compression → Dependency Status",
                    "Installation Skipped",
                    MessageBoxButton.OK,
                    MessageBoxImage.Information);
            }
        }

        [System.Diagnostics.Conditional("DEBUG")]
        private static void Debug(string message)
        {
            System.Diagnostics.Debug.WriteLine($"[App] {message}");
        }
    }
}

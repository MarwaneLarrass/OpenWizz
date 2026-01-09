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
                
                // Force initialization of LocalizationService singleton
                var service = LocalizationService.Instance;
                Debug($"Service initialized: {service.IsInitialized}");
                
                // Load saved language preference from settings
                var settings = AppSettings.Load();
                Debug($"Saved language setting: '{settings.Language}'");
                
                // Apply language
                if (string.IsNullOrEmpty(settings.Language) || settings.Language == "auto")
                {
                    // Detect and apply system language
                    var systemLang = service.DetectSystemLanguage();
                    Debug($"Detected system language: {systemLang}");
                    service.SetLanguage(systemLang);
                }
                else
                {
                    // Apply saved language
                    Debug($"Applying saved language: {settings.Language}");
                    service.SetLanguage(settings.Language);
                }
                
                // Verify translation is working
                var testKey = "App.Name";
                var testValue = service.GetString(testKey);
                Debug($"Translation test: '{testKey}' = '{testValue}'");
                
                if (testValue == testKey)
                {
                    Debug("WARNING: Translation returned key - translations may not be loading!");
                }
                
                Debug($"Current language: {service.CurrentLanguage}");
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

            // Step 2: Initialize Theme Service (25%)
            _splashScreen?.UpdateProgress(25, L("Splash.LoadingTheme"), L("Splash.DetectingTheme"));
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

            // Step 3: Localization already initialized in static constructor (40%)
            _splashScreen?.UpdateProgress(40, L("Splash.LoadingLocalization"), L("Splash.DetectingLanguage"));
            await Task.Delay(200);
            // Language was already set in InitializeLocalizationBeforeXaml()

            // Step 4: Initialize Core API (60%)
            _splashScreen?.UpdateProgress(60, L("Splash.InitializingCore"), L("Splash.ConnectingLibrary"));
            await Task.Delay(300);
            var coreApi = _serviceProvider?.GetRequiredService<ICoreApiService>();
            coreApi?.Initialize();

            // Step 5: Loading UI Resources (80%)
            _splashScreen?.UpdateProgress(80, L("Splash.LoadingInterface"), L("Splash.PreparingWindow"));
            await Task.Delay(200);

            // Step 6: Create Main Window (95%)
            _splashScreen?.UpdateProgress(95, L("Splash.Finalizing"), L("Splash.AlmostReady"));
            await Task.Delay(150);

            MainWindow? mainWindow = null;
            await Dispatcher.InvokeAsync(() =>
            {
                try
                {
                    mainWindow = _serviceProvider?.GetRequiredService<MainWindow>();
                }
                catch
                {
                    mainWindow = new MainWindow();
                }
            });

            // Step 7: Complete (100%)
            _splashScreen?.SetSuccess(L("Splash.Ready"));
            await Task.Delay(400);

            // Show main window and close splash screen
            await Dispatcher.InvokeAsync(async () =>
            {
                if (mainWindow != null)
                {
                    mainWindow.Show();
                    
                    if (_splashScreen != null)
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

        [System.Diagnostics.Conditional("DEBUG")]
        private static void Debug(string message)
        {
            System.Diagnostics.Debug.WriteLine($"[App] {message}");
        }
    }
}

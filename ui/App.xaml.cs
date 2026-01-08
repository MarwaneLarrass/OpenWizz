// ============================================================================
// App.xaml.cs
// Application entry point and dependency injection configuration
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
using OpenWizz.UI.Services;
using OpenWizz.UI.ViewModels;
using OpenWizz.UI.Views;

namespace OpenWizz.UI
{
    /// <summary>
    /// Application entry point and dependency injection configuration
    /// </summary>
    public partial class App : System.Windows.Application
    {
        private IServiceProvider? _serviceProvider;
        private SplashScreenWindow? _splashScreen;

        public App()
        {
            // Configuration will happen during startup
        }

        /// <summary>
        /// Gets the current localization service instance
        /// </summary>
        public static ILocalizationService Localization => LocalizationService.Instance;

        /// <summary>
        /// Gets the current theme service instance
        /// </summary>
        public static IThemeService Theme => ThemeService.Instance;

        protected override void OnStartup(StartupEventArgs e)
        {
            base.OnStartup(e);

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
                    // Show error on splash screen
                    _splashScreen?.SetError("Startup failed", ex.Message);
                    await Task.Delay(3000); // Show error for 3 seconds
                    
                    Dispatcher.Invoke(() =>
                    {
                        MessageBox.Show(
                            $"Startup error: {ex.Message}\n\nDetails: {ex.InnerException?.Message}",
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
            _splashScreen?.UpdateProgress(10, "Configuring services...", "Setting up dependency injection");
            await Task.Delay(300);
            ConfigureServices();

            // Step 2: Initialize Theme Service (25%)
            _splashScreen?.UpdateProgress(25, "Loading theme...", "Detecting system theme preferences");
            await Task.Delay(300);
            var theme = ThemeService.Instance;
            
            // Step 3: Initialize Localization (40%)
            _splashScreen?.UpdateProgress(40, "Loading localization...", "Detecting system language");
            await Task.Delay(300);
            var localization = LocalizationService.Instance;
            
            // Load saved preferences (theme and language)
            var settings = Helpers.AppSettings.Load();
            
            // Apply saved theme
            var savedTheme = settings.Theme switch
            {
                "Light" => AppTheme.Light,
                "Dark" => AppTheme.Dark,
                _ => AppTheme.System
            };
            theme.SetTheme(savedTheme);
            
            // Apply saved language
            if (settings.Language != "auto")
            {
                localization.SetLanguage(settings.Language);
            }
            else
            {
                localization.DetectAndSetSystemLanguage();
            }

            // Step 4: Initialize Core API (60%)
            _splashScreen?.UpdateProgress(60, "Initializing core engine...", "Connecting to native migration library");
            await Task.Delay(500);
            var coreApi = _serviceProvider?.GetRequiredService<ICoreApiService>();
            if (coreApi != null)
            {
                coreApi.Initialize();
            }

            // Step 5: Loading UI Resources (80%)
            _splashScreen?.UpdateProgress(80, "Loading interface...", "Preparing main window");
            await Task.Delay(300);

            // Step 6: Create Main Window (95%)
            _splashScreen?.UpdateProgress(95, "Finalizing...", "Almost ready!");
            await Task.Delay(200);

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
            _splashScreen?.SetSuccess("Ready!");
            await Task.Delay(500);

            // Show main window and close splash screen
            await Dispatcher.InvokeAsync(async () =>
            {
                if (mainWindow != null)
                {
                    mainWindow.Show();
                    
                    // Fade out splash screen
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

            // Register ViewModels with QueueManager injection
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
            // Dispose services
            if (_serviceProvider is IDisposable disposable)
            {
                disposable.Dispose();
            }

            // Cleanup theme service
            if (ThemeService.Instance is IDisposable themeDisposable)
            {
                themeDisposable.Dispose();
            }

            base.OnExit(e);
        }

        /// <summary>
        /// Gets a localized string by key (shorthand accessor)
        /// </summary>
        public static string L(string key) => Localization.GetString(key);

        /// <summary>
        /// Gets a localized string with format parameters
        /// </summary>
        public static string L(string key, params object[] args) => Localization.GetString(key, args);
    }
}

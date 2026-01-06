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

namespace OpenWizz.UI
{
    /// <summary>
    /// Application entry point and dependency injection configuration
    /// </summary>
    public partial class App : System.Windows.Application
    {
        private IServiceProvider? _serviceProvider;

        public App()
        {
            ConfigureServices();
        }

        /// <summary>
        /// Gets the current localization service instance
        /// </summary>
        public static ILocalizationService Localization => LocalizationService.Instance;

        /// <summary>
        /// Gets the current theme service instance
        /// </summary>
        public static IThemeService Theme => ThemeService.Instance;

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
            services.AddTransient<ExportViewModel>();
            services.AddTransient<ImportViewModel>();
            services.AddTransient<SettingsViewModel>();

            // Register Views
            services.AddSingleton<MainWindow>();

            _serviceProvider = services.BuildServiceProvider();
        }

        protected override void OnStartup(StartupEventArgs e)
        {
            base.OnStartup(e);

            try
            {
                // Initialize theme service - will detect system theme automatically
                var theme = ThemeService.Instance;
                theme.SetTheme(AppTheme.System);
                
                // Initialize localization - will detect system language automatically
                var localization = LocalizationService.Instance;
                localization.DetectAndSetSystemLanguage();

                // Get MainWindow from DI container
                MainWindow? mainWindow = null;
                try
                {
                    mainWindow = _serviceProvider?.GetRequiredService<MainWindow>();
                }
                catch
                {
                    mainWindow = new MainWindow();
                }

                if (mainWindow != null)
                {
                    mainWindow.Show();
                }
                else
                {
                    MessageBox.Show("Failed to create main window.", "OpenWizz Error", 
                        MessageBoxButton.OK, MessageBoxImage.Error);
                    Shutdown(1);
                }
            }
            catch (Exception ex)
            {
                MessageBox.Show(
                    $"Startup error: {ex.Message}\n\nDetails: {ex.InnerException?.Message}",
                    "OpenWizz Error",
                    MessageBoxButton.OK,
                    MessageBoxImage.Error);
                Shutdown(1);
            }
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

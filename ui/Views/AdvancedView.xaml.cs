// ============================================================================
// AdvancedView.xaml.cs
// Advanced Mode - Command Line Execution View Code-Behind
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
using System.Text;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.Views
{
    /// <summary>
    /// Advanced Mode - Command Line Execution View
    /// Provides a terminal-like interface for executing migration commands
    /// </summary>
    public partial class AdvancedView : UserControl
    {
        private readonly LocalizationService? _loc;
        private ICoreApiService? _coreApi;
        private readonly StringBuilder _outputBuffer = new();

        public AdvancedView()
        {
            try
            {
                _loc = LocalizationService.Instance;
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[AdvancedView] LocalizationService init failed: {ex.Message}");
            }

            InitializeComponent();
            Loaded += AdvancedView_Loaded;
        }

        /// <summary>
        /// Initialize the view with a CoreApiService
        /// </summary>
        public void Initialize(ICoreApiService coreApi)
        {
            _coreApi = coreApi;
        }

        private void AdvancedView_Loaded(object sender, RoutedEventArgs e)
        {
            if (_coreApi == null)
            {
                try
                {
                    _coreApi = new CoreApiService();
                }
                catch (Exception ex)
                {
                    System.Diagnostics.Debug.WriteLine($"[AdvancedView] CoreAPI init failed: {ex.Message}");
                }
            }

            ClearOutput();
            AppendOutput("OpenWizz Command Line Interface");
            AppendOutput($"Version: {_coreApi?.GetVersion() ?? "N/A"}");
            AppendOutput("Type 'help' for available commands.\n");
        }

        private void QuickCommand_Click(object sender, RoutedEventArgs e)
        {
            if (sender is Button button && button.Tag is string command)
            {
                CommandBox.Text = command;
                ExecuteCurrentCommand();
            }
        }

        private void CommandBox_KeyDown(object sender, KeyEventArgs e)
        {
            if (e.Key == Key.Enter)
            {
                ExecuteCurrentCommand();
                e.Handled = true;
            }
        }

        private void ExecuteCommand_Click(object sender, RoutedEventArgs e)
        {
            ExecuteCurrentCommand();
        }

        private void ClearOutput_Click(object sender, RoutedEventArgs e)
        {
            ClearOutput();
        }

        private void ExecuteCurrentCommand()
        {
            var command = CommandBox.Text?.Trim();
            if (string.IsNullOrEmpty(command))
                return;

            AppendOutput($"> wizz {command}");
            CommandBox.Clear();

            try
            {
                ExecuteCommand(command);
            }
            catch (Exception ex)
            {
                AppendOutput($"Error: {ex.Message}", isError: true);
            }
        }

        private void ExecuteCommand(string command)
        {
            var parts = command.Split(' ', StringSplitOptions.RemoveEmptyEntries);
            if (parts.Length == 0) return;

            var cmd = parts[0].ToLowerInvariant();

            switch (cmd)
            {
                case "help":
                    ShowHelp();
                    break;

                case "version":
                    AppendOutput($"OpenWizz Version: {_coreApi?.GetVersion() ?? "N/A"}");
                    break;

                case "list":
                    ListProfiles();
                    break;

                case "diagnostics":
                    RunDiagnostics();
                    break;

                case "dependencies":
                    CheckDependencies();
                    break;

                case "export":
                    if (parts.Length < 3)
                        AppendOutput("Usage: export <username> <destination_path>", isError: true);
                    else
                        ExportProfile(parts[1], parts[2]);
                    break;

                case "import":
                    if (parts.Length < 3)
                        AppendOutput("Usage: import <archive_path> <target_username>", isError: true);
                    else
                        ImportProfile(parts[1], parts[2]);
                    break;

                default:
                    AppendOutput($"Unknown command: {cmd}", isError: true);
                    AppendOutput("Type 'help' for available commands.");
                    break;
            }

            AppendOutput(""); // Empty line for readability
        }

        private void ShowHelp()
        {
            AppendOutput("Available Commands:");
            AppendOutput("  help          - Show this help message");
            AppendOutput("  version       - Show OpenWizz version");
            AppendOutput("  list          - List all user profiles");
            AppendOutput("  diagnostics   - Run system diagnostics");
            AppendOutput("  dependencies  - Check dependencies");
            AppendOutput("  export <user> <path> - Export a profile");
            AppendOutput("  import <archive> <user> - Import a profile");
        }

        private void ListProfiles()
        {
            if (_coreApi == null || !_coreApi.IsAvailable)
            {
                AppendOutput("Error: Core API not available", isError: true);
                return;
            }

            var profiles = _coreApi.GetProfiles();
            if (profiles.Count == 0)
            {
                AppendOutput("No profiles found.");
                return;
            }

            AppendOutput($"Found {profiles.Count} profile(s):");
            foreach (var profile in profiles)
            {
                var status = profile.IsLoaded ? "[LOADED]" : "[OFFLINE]";
                var size = profile.FormattedSize;
                AppendOutput($"  {status} {profile.Username} - {size} - {profile.Path}");
            }
        }

        private void RunDiagnostics()
        {
            AppendOutput("Running diagnostics...");
            AppendOutput($"  DLL Status: {_coreApi?.DllStatus ?? "N/A"}");
            AppendOutput($"  Is Available: {_coreApi?.IsAvailable ?? false}");
            AppendOutput($"  Has Migration Support: {_coreApi?.HasMigrationSupport ?? false}");
            AppendOutput($"  Has Optimized Performance: {CoreApiService.HasOptimizedPerformance}");
            AppendOutput($"  OS Version: {Environment.OSVersion}");
            AppendOutput($"  64-bit Process: {Environment.Is64BitProcess}");
            AppendOutput($"  Current User: {Environment.UserName}");
            AppendOutput("Diagnostics complete.");
        }

        private void CheckDependencies()
        {
            AppendOutput("Checking dependencies...");
            AppendOutput($"  .NET Runtime: {Environment.Version}");
            AppendOutput($"  OpenWizz.dll: {(_coreApi?.IsAvailable == true ? "Loaded" : "Not loaded")}");
            AppendOutput("Dependencies check complete.");
        }

        private void ExportProfile(string username, string destinationPath)
        {
            AppendOutput($"Exporting profile '{username}' to '{destinationPath}'...");

            if (_coreApi == null || !_coreApi.IsAvailable)
            {
                AppendOutput("Error: Core API not available", isError: true);
                return;
            }

            var result = _coreApi.ExportProfile(username, destinationPath);
            if (result.Success)
            {
                AppendOutput("Export completed successfully!", isSuccess: true);
            }
            else
            {
                AppendOutput($"Export failed: {result.ErrorMessage}", isError: true);
            }
        }

        private void ImportProfile(string archivePath, string targetUser)
        {
            AppendOutput($"Importing profile from '{archivePath}' to '{targetUser}'...");

            if (_coreApi == null || !_coreApi.IsAvailable)
            {
                AppendOutput("Error: Core API not available", isError: true);
                return;
            }

            var result = _coreApi.ImportProfile(archivePath, targetUser);
            if (result.Success)
            {
                AppendOutput("Import completed successfully!", isSuccess: true);
            }
            else
            {
                AppendOutput($"Import failed: {result.ErrorMessage}", isError: true);
            }
        }

        private void AppendOutput(string text, bool isError = false, bool isSuccess = false)
        {
            if (OutputBox == null) return;

            var timestamp = DateTime.Now.ToString("HH:mm:ss");
            var prefix = isError ? "[ERROR] " : isSuccess ? "[SUCCESS] " : "";
            var line = $"[{timestamp}] {prefix}{text}";

            _outputBuffer.AppendLine(line);
            
            // Update UI on dispatcher thread
            Application.Current?.Dispatcher.Invoke(() =>
            {
                OutputBox.Text = _outputBuffer.ToString();
                OutputBox.ScrollToEnd();
            });
        }

        private void ClearOutput()
        {
            _outputBuffer.Clear();
            if (OutputBox != null)
            {
                OutputBox.Text = string.Empty;
            }
        }
    }
}


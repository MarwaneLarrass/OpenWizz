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
using OpenWizz.UI.Interop;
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
            AppendOutput($"Compression: {CompressionFactory.GetStatusMessage()}");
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
            {
                AppendOutput("No command entered. Type 'help' for available commands.", isError: true);
                return;
            }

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

            // Commands that require C# CoreAPI
            switch (cmd)
            {
                case "list":
                    ListProfiles();
                    return;

                case "export":
                    if (parts.Length < 3)
                        AppendOutput("Usage: export <username> <destination_path>", isError: true);
                    else
                        ExportProfile(parts[1], parts[2]);
                    return;

                case "import":
                    if (parts.Length < 3)
                        AppendOutput("Usage: import <archive_path> <target_username>", isError: true);
                    else
                        ImportProfile(parts[1], parts[2]);
                    return;
            }

            // Try native command execution for other commands
            var result = CommandExecutor.Execute(command);
            
            if (result.ShouldClear)
            {
                ClearOutput();
                return;
            }

            if (!string.IsNullOrEmpty(result.Output))
            {
                AppendOutput(result.Output, isError: !result.Success);
            }
        }

        private void ShowHelp()
        {
            var result = CommandExecutor.Execute("help");
            AppendOutput(result.Output);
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
            
            // Update UI on dispatcher thread using BeginInvoke for non-blocking updates
            Application.Current?.Dispatcher.BeginInvoke(() =>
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


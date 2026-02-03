/*
    Copyright (C) 2026 Sartome

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

using System.Text;
using System.Windows.Input;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using OpenWizz.UI.Interop;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.ViewModels;

/// <summary>
/// ViewModel pour l'interface ligne de commande avancée
/// Utilise CommunityToolkit.Mvvm pour MVVM moderne
/// </summary>
public sealed partial class AdvancedViewModel : ObservableObject
{
    private readonly ICoreApiService? _coreApi;
    private readonly LocalizationService? _localization;
    private readonly StringBuilder _outputBuffer = new();

    [ObservableProperty]
    private string? _commandText;

    [ObservableProperty]
    private string? _outputText;

    [ObservableProperty]
    private bool _isExecuting;

    public AdvancedViewModel() : this(null)
    {
    }

    public AdvancedViewModel(ICoreApiService? coreApi)
    {
        _coreApi = coreApi ?? new CoreApiService();
        _localization = LocalizationService.Instance;
        
        InitializeOutput();
    }

    private void InitializeOutput()
    {
        ClearOutput();
        AppendOutput("OpenWizz Command Line Interface");
        AppendOutput($"Version: {_coreApi?.GetVersion() ?? "N/A"}");
        AppendOutput("Type 'help' for available commands.\n");
    }

    /// <summary>
    /// Exécute la commande courante (Command pattern)
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanExecuteCommand))]
    private async Task ExecuteCommandAsync()
    {
        if (string.IsNullOrWhiteSpace(CommandText))
            return;

        var command = CommandText.Trim();
        AppendOutput($"> wizz {command}");
        CommandText = string.Empty;

        IsExecuting = true;
        try
        {
            await Task.Run(() => ProcessCommand(command));
        }
        catch (Exception ex)
        {
            AppendOutput($"Error: {ex.Message}", isError: true);
        }
        finally
        {
            IsExecuting = false;
        }
    }

    private bool CanExecuteCommand() => 
        !IsExecuting && !string.IsNullOrWhiteSpace(CommandText);

    /// <summary>
    /// Efface la sortie
    /// </summary>
    [RelayCommand]
    private void ClearOutput()
    {
        _outputBuffer.Clear();
        _outputBuffer.AppendLine(GetLocalizedString("Advanced.ReadyMessage"));
        OutputText = _outputBuffer.ToString();
    }

    /// <summary>
    /// Exécute une commande rapide (list, version, help, etc.)
    /// </summary>
    [RelayCommand]
    private async Task ExecuteQuickCommandAsync(string? commandName)
    {
        if (string.IsNullOrWhiteSpace(commandName))
            return;

        CommandText = commandName;
        await ExecuteCommandAsync();
    }

    private void ProcessCommand(string command)
    {
        var parts = command.Split(' ', StringSplitOptions.RemoveEmptyEntries);
        if (parts.Length == 0)
            return;

        var cmd = parts[0].ToLowerInvariant();

        // Commands that require C# CoreAPI
        switch (cmd)
        {
            case "list":
                ListProfiles();
                return;

            case "export":
                if (parts.Length >= 3)
                    ExportProfile(parts[1], parts[2]);
                else
                    AppendOutput("Usage: export <username> <path>", isError: true);
                return;

            case "import":
                if (parts.Length >= 3)
                    ImportProfile(parts[1], parts[2]);
                else
                    AppendOutput("Usage: import <archive> <username>", isError: true);
                return;

            case "clear":
                ClearOutput();
                return;
        }

        // Use native command executor for other commands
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

    private void ListProfiles()
    {
        if (_coreApi is null)
        {
            AppendOutput("Core API not available", isError: true);
            return;
        }

        AppendOutput("\n=== User Profiles ===");
        var profiles = _coreApi.GetProfiles();

        if (profiles.Count == 0)
        {
            AppendOutput("No profiles found.");
            return;
        }

        foreach (var profile in profiles)
        {
            var status = profile.IsLoaded ? "[LOADED]" : "";
            var domain = profile.IsDomain ? $" (Domain: {profile.DomainName})" : "";
            AppendOutput($"  {profile.Username} {status}{domain}");
            AppendOutput($"    Path: {profile.Path}");
            AppendOutput($"    SID: {profile.Sid}");
            
            if (profile.ProfileSize > 0)
            {
                var sizeMB = profile.ProfileSize / (1024.0 * 1024.0);
                AppendOutput($"    Size: {sizeMB:F2} MB");
            }
            
            AppendOutput("");
        }
    }

    private void ExportProfile(string username, string destinationPath)
    {
        if (_coreApi is null)
        {
            AppendOutput("Core API not available", isError: true);
            return;
        }

        AppendOutput($"Exporting profile '{username}' to '{destinationPath}'...");
        
        int lastReported = 0;
        var progress = new Progress<int>(percent =>
        {
            // Throttle updates to every 5% to reduce UI overhead
            if (Math.Abs(percent - lastReported) >= 5 || percent == 100)
            {
                lastReported = percent;
                // Use BeginInvoke (async) to avoid blocking worker threads
                Application.Current?.Dispatcher.BeginInvoke(() => AppendOutput($"Progress: {percent}%"));
            }
        });

        var result = _coreApi.ExportProfile(username, destinationPath, progress);

        if (result.Success)
        {
            AppendOutput("Export completed successfully");
        }
        else
        {
            AppendOutput($"? Export failed: {result.ErrorMessage}", isError: true);
        }
    }

    private void ImportProfile(string archivePath, string username)
    {
        if (_coreApi is null)
        {
            AppendOutput("Core API not available", isError: true);
            return;
        }

        AppendOutput($"Importing profile from '{archivePath}' as '{username}'...");
        
        int lastReported = 0;
        var progress = new Progress<int>(percent =>
        {
            // Throttle updates to every 5% to reduce UI overhead
            if (Math.Abs(percent - lastReported) >= 5 || percent == 100)
            {
                lastReported = percent;
                // Use BeginInvoke (async) to avoid blocking worker threads
                Application.Current?.Dispatcher.BeginInvoke(() => AppendOutput($"Progress: {percent}%"));
            }
        });

        var result = _coreApi.ImportProfile(archivePath, username, progress);

        if (result.Success)
        {
            AppendOutput("? Import completed successfully", isError: false);
        }
        else
        {
            AppendOutput($"✗ Import failed: {result.ErrorMessage}", isError: true);
        }
    }

    private void AppendOutput(string message, bool isError = false)
    {
        var prefix = isError ? "[ERROR] " : "";
        _outputBuffer.AppendLine($"{prefix}{message}");
        OutputText = _outputBuffer.ToString();
    }

    private string GetLocalizedString(string key)
    {
        return _localization?.GetString(key) ?? key;
    }
}

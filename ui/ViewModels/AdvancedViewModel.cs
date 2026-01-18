// ============================================================================
// AdvancedViewModel.cs
// ViewModel pour AdvancedView - MVVM Pattern avec CommunityToolkit.Mvvm
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

using System.Text;
using System.Windows.Input;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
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

        switch (cmd)
        {
            case "help":
                ShowHelp();
                break;

            case "version":
                ShowVersion();
                break;

            case "list":
                ListProfiles();
                break;

            case "export":
                if (parts.Length >= 3)
                    ExportProfile(parts[1], parts[2]);
                else
                    AppendOutput("Usage: export <username> <path>", isError: true);
                break;

            case "import":
                if (parts.Length >= 3)
                    ImportProfile(parts[1], parts[2]);
                else
                    AppendOutput("Usage: import <archive> <username>", isError: true);
                break;

            case "diagnostics":
                ShowDiagnostics();
                break;

            case "dependencies":
                ShowDependencies();
                break;

            case "clear":
                ClearOutput();
                break;

            default:
                AppendOutput($"Unknown command: {cmd}", isError: true);
                AppendOutput("Type 'help' for available commands.");
                break;
        }
    }

    private void ShowHelp()
    {
        AppendOutput("\n=== Available Commands ===");
        AppendOutput("  list                     - List all user profiles");
        AppendOutput("  export <user> <path>     - Export user profile to archive");
        AppendOutput("  import <archive> <user>  - Import profile from archive");
        AppendOutput("  version                  - Show OpenWizz version");
        AppendOutput("  diagnostics              - Show system diagnostics");
        AppendOutput("  dependencies             - Check dependencies status");
        AppendOutput("  clear                    - Clear output");
        AppendOutput("  help                     - Show this help\n");
    }

    private void ShowVersion()
    {
        AppendOutput($"OpenWizz Version: {_coreApi?.GetVersion() ?? "N/A"}");
        AppendOutput($"Core API Available: {_coreApi?.IsAvailable ?? false}");
        AppendOutput($".NET Runtime: {Environment.Version}");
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
        
        var progress = new Progress<int>(percent =>
        {
            // Update UI on UI thread
            Application.Current?.Dispatcher.Invoke(() =>
            {
                AppendOutput($"Progress: {percent}%");
            });
        });

        var result = _coreApi.ExportProfile(username, destinationPath, progress);

        if (result.Success)
        {
            AppendOutput("? Export completed successfully", isError: false);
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
        
        var progress = new Progress<int>(percent =>
        {
            Application.Current?.Dispatcher.Invoke(() =>
            {
                AppendOutput($"Progress: {percent}%");
            });
        });

        var result = _coreApi.ImportProfile(archivePath, username, progress);

        if (result.Success)
        {
            AppendOutput("? Import completed successfully", isError: false);
        }
        else
        {
            AppendOutput($"? Import failed: {result.ErrorMessage}", isError: true);
        }
    }

    private void ShowDiagnostics()
    {
        AppendOutput("\n=== System Diagnostics ===");
        AppendOutput($"OS Version: {Environment.OSVersion}");
        AppendOutput($"64-bit OS: {Environment.Is64BitOperatingSystem}");
        AppendOutput($"64-bit Process: {Environment.Is64BitProcess}");
        AppendOutput($"Processor Count: {Environment.ProcessorCount}");
        AppendOutput($"User: {Environment.UserName}");
        AppendOutput($"Domain: {Environment.UserDomainName}");
        AppendOutput($"Is Admin: {IsAdministrator()}");
        
        if (_coreApi is not null)
        {
            AppendOutput($"\nCore API Status: {_coreApi.DllStatus}");
        }
    }

    private void ShowDependencies()
    {
        AppendOutput("\n=== Dependencies Status ===");
        AppendOutput($"Core API: {(_coreApi?.IsAvailable ?? false ? "? Available" : "? Not Available")}");
        
        if (_coreApi is not null)
        {
            AppendOutput($"Version: {_coreApi.GetVersion()}");
            AppendOutput($"Migration Support: {(_coreApi.HasMigrationSupport ? "?" : "?")}");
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

    private static bool IsAdministrator()
    {
        try
        {
            using var identity = System.Security.Principal.WindowsIdentity.GetCurrent();
            var principal = new System.Security.Principal.WindowsPrincipal(identity);
            return principal.IsInRole(System.Security.Principal.WindowsBuiltInRole.Administrator);
        }
        catch
        {
            return false;
        }
    }
}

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

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace OpenWizz.UI.Services
{
    /// <summary>
    /// Service for executing OpenWizz CLI commands
    /// </summary>
    public class AdvancedCommandService
    {
        private readonly ICoreApiService? _coreApi;
        private readonly string _cliPath;
        
        /// <summary>
        /// Available OpenWizz commands with descriptions
        /// </summary>
        public static readonly Dictionary<string, CommandInfo> AvailableCommands = new()
        {
            ["help"] = new CommandInfo("help", "Show help and available commands", "help"),
            ["version"] = new CommandInfo("version", "Show version information", "--version"),
            ["list"] = new CommandInfo("list", "List all user profiles", "--list"),
            ["export"] = new CommandInfo("export", "Export a user profile", "--export <username> <destination>"),
            ["import"] = new CommandInfo("import", "Import a profile archive", "--import <archive> <username>"),
            ["diagnostics"] = new CommandInfo("diagnostics", "Show system diagnostics", "diagnostics"),
            ["dependencies"] = new CommandInfo("dependencies", "Check/install dependencies", "dependencies"),
        };
        
        public AdvancedCommandService(ICoreApiService? coreApi = null)
        {
            _coreApi = coreApi;
            _cliPath = FindCliPath();
        }
        
        /// <summary>
        /// Finds the OpenWizz CLI executable path
        /// </summary>
        private static string FindCliPath()
        {
            var candidates = new[]
            {
                Path.Combine(AppContext.BaseDirectory, "OpenWizz.CLI.exe"),
                Path.Combine(AppContext.BaseDirectory, "..", "x64", "Release", "OpenWizz.CLI.exe"),
                Path.Combine(AppContext.BaseDirectory, "..", "x64", "Debug", "OpenWizz.CLI.exe"),
                Path.Combine(AppContext.BaseDirectory, "..", "Win32", "Release", "OpenWizz.CLI.exe"),
                Path.Combine(AppContext.BaseDirectory, "..", "Win32", "Debug", "OpenWizz.CLI.exe"),
            };
            
            foreach (var path in candidates)
            {
                var fullPath = Path.GetFullPath(path);
                if (File.Exists(fullPath))
                {
                    return fullPath;
                }
            }
            
            return string.Empty;
        }
        
        /// <summary>
        /// Checks if the CLI is available
        /// </summary>
        public bool IsCliAvailable => !string.IsNullOrEmpty(_cliPath) && File.Exists(_cliPath);
        
        /// <summary>
        /// Executes an OpenWizz command and returns the result
        /// </summary>
        public async Task<CommandResult> ExecuteCommandAsync(string command)
        {
            if (string.IsNullOrWhiteSpace(command))
            {
                return new CommandResult(false, "No command specified", "");
            }
            
            command = command.Trim();
            
            // Parse command
            var parts = ParseCommand(command);
            if (parts.Length == 0)
            {
                return new CommandResult(false, "Invalid command", "");
            }
            
            var cmd = parts[0].ToLowerInvariant();
            var args = parts.Skip(1).ToArray();
            
            // Handle built-in commands that don't need CLI
            switch (cmd)
            {
                case "help":
                case "-h":
                case "--help":
                    return GetHelpOutput();
                    
                case "version":
                case "-v":
                case "--version":
                    return GetVersionOutput();
                    
                case "list":
                case "-l":
                case "--list":
                    return await GetProfileListAsync();
                    
                case "diagnostics":
                    return await GetDiagnosticsAsync();
                    
                case "dependencies":
                    return await CheckDependenciesAsync();
                    
                case "export":
                case "-e":
                case "--export":
                    return await ExecuteExportAsync(args);
                    
                case "import":
                case "-i":
                case "--import":
                    return await ExecuteImportAsync(args);
                    
                default:
                    // Try to execute via CLI if available
                    if (IsCliAvailable)
                    {
                        return await ExecuteCliCommandAsync(command);
                    }
                    return new CommandResult(false, $"Unknown command: {cmd}\nType 'help' for available commands.", "");
            }
        }
        
        /// <summary>
        /// Parses a command string into parts, respecting quotes
        /// </summary>
        private static string[] ParseCommand(string command)
        {
            var parts = new List<string>();
            var current = new StringBuilder();
            var inQuotes = false;
            
            foreach (var c in command)
            {
                if (c == '"')
                {
                    inQuotes = !inQuotes;
                }
                else if (c == ' ' && !inQuotes)
                {
                    if (current.Length > 0)
                    {
                        parts.Add(current.ToString());
                        current.Clear();
                    }
                }
                else
                {
                    current.Append(c);
                }
            }
            
            if (current.Length > 0)
            {
                parts.Add(current.ToString());
            }
            
            return parts.ToArray();
        }
        
        /// <summary>
        /// Returns help output
        /// </summary>
        private CommandResult GetHelpOutput()
        {
            var sb = new StringBuilder();
            sb.AppendLine("OpenWizz - Profile Migration Tool v2.3.0");
            sb.AppendLine("=========================================");
            sb.AppendLine();
            sb.AppendLine("Available Commands:");
            sb.AppendLine();
            
            foreach (var cmd in AvailableCommands.Values)
            {
                sb.AppendLine($"  {cmd.Syntax,-35} {cmd.Description}");
            }
            
            sb.AppendLine();
            sb.AppendLine("Examples:");
            sb.AppendLine("  list                              List all profiles");
            sb.AppendLine("  export JohnDoe C:\\Backup          Export JohnDoe's profile");
            sb.AppendLine("  import C:\\Backup\\JohnDoe.wizz.zip JohnDoe   Import profile");
            sb.AppendLine();
            sb.AppendLine("Note: WiFi profiles are automatically included in exports.");
            
            return new CommandResult(true, sb.ToString(), "");
        }
        
        /// <summary>
        /// Returns version output
        /// </summary>
        private CommandResult GetVersionOutput()
        {
            var version = _coreApi?.GetVersion() ?? "Unknown";
            var sb = new StringBuilder();
            sb.AppendLine($"OpenWizz v2.3.0");
            sb.AppendLine($"Core Library: {version}");
            sb.AppendLine($"Build: Professional-Advanced");
            sb.AppendLine($"Platform: {(Environment.Is64BitProcess ? "x64" : "x86")}");
            sb.AppendLine($".NET Runtime: {Environment.Version}");
            
            if (IsCliAvailable)
            {
                sb.AppendLine($"CLI Path: {_cliPath}");
            }
            else
            {
                sb.AppendLine("CLI: Not available (UI-only mode)");
            }
            
            return new CommandResult(true, sb.ToString(), "");
        }
        
        /// <summary>
        /// Returns profile list
        /// </summary>
        private async Task<CommandResult> GetProfileListAsync()
        {
            return await Task.Run(() =>
            {
                try
                {
                    var profiles = _coreApi?.GetProfiles();
                    if (profiles == null || profiles.Count == 0)
                    {
                        return new CommandResult(true, "No user profiles found.", "");
                    }
                    
                    var sb = new StringBuilder();
                    sb.AppendLine("USER PROFILES");
                    sb.AppendLine(new string('-', 80));
                    sb.AppendLine($"{"Username",-20} {"Status",-15} {"Type",-10} {"Size",-12} Path");
                    sb.AppendLine(new string('-', 80));
                    
                    foreach (var p in profiles)
                    {
                        var status = p.StatusText;
                        var type = p.IsDomain ? "Domain" : "Local";
                        var size = p.FormattedSize;
                        sb.AppendLine($"{p.Username,-20} {status,-15} {type,-10} {size,-12} {p.Path}");
                    }
                    
                    sb.AppendLine(new string('-', 80));
                    sb.AppendLine($"Total: {profiles.Count} profile(s)");
                    
                    return new CommandResult(true, sb.ToString(), "");
                }
                catch (Exception ex)
                {
                    return new CommandResult(false, "", $"Error listing profiles: {ex.Message}");
                }
            });
        }
        
        /// <summary>
        /// Returns system diagnostics
        /// </summary>
        private async Task<CommandResult> GetDiagnosticsAsync()
        {
            return await Task.Run(() =>
            {
                var sb = new StringBuilder();
                sb.AppendLine("SYSTEM DIAGNOSTICS");
                sb.AppendLine(new string('-', 50));
                
                // System Info
                sb.AppendLine();
                sb.AppendLine("[System Information]");
                sb.AppendLine($"  OS: {Environment.OSVersion}");
                sb.AppendLine($"  Machine: {Environment.MachineName}");
                sb.AppendLine($"  Processors: {Environment.ProcessorCount}");
                sb.AppendLine($"  64-bit OS: {Environment.Is64BitOperatingSystem}");
                sb.AppendLine($"  64-bit Process: {Environment.Is64BitProcess}");
                
                // Memory
                try
                {
                    var gcInfo = GC.GetGCMemoryInfo();
                    sb.AppendLine();
                    sb.AppendLine("[Memory]");
                    sb.AppendLine($"  Total Memory: {gcInfo.TotalAvailableMemoryBytes / 1024 / 1024:N0} MB");
                    sb.AppendLine($"  GC Heap Size: {GC.GetTotalMemory(false) / 1024 / 1024:N0} MB");
                }
                catch { }
                
                // Disk Space
                try
                {
                    var drives = DriveInfo.GetDrives().Where(d => d.IsReady && d.DriveType == DriveType.Fixed);
                    sb.AppendLine();
                    sb.AppendLine("[Disk Space]");
                    foreach (var drive in drives)
                    {
                        sb.AppendLine($"  {drive.Name} {drive.AvailableFreeSpace / 1024 / 1024 / 1024:N0} GB free of {drive.TotalSize / 1024 / 1024 / 1024:N0} GB");
                    }
                }
                catch { }
                
                // Core API Status
                sb.AppendLine();
                sb.AppendLine("[OpenWizz Status]");
                sb.AppendLine($"  Core API: {(_coreApi?.IsAvailable == true ? "Available" : "Not Available")}");
                sb.AppendLine($"  CLI: {(IsCliAvailable ? "Available" : "Not Available")}");
                
                if (_coreApi != null)
                {
                    sb.AppendLine($"  DLL Status: {_coreApi.DllStatus}");
                    sb.AppendLine($"  Migration Support: {(_coreApi.HasMigrationSupport ? "Yes" : "No")}");
                }
                
                sb.AppendLine();
                sb.AppendLine("Diagnostics complete.");
                
                return new CommandResult(true, sb.ToString(), "");
            });
        }
        
        /// <summary>
        /// Checks dependencies
        /// </summary>
        private async Task<CommandResult> CheckDependenciesAsync()
        {
            return await Task.Run(() =>
            {
                var sb = new StringBuilder();
                sb.AppendLine("DEPENDENCY CHECK");
                sb.AppendLine(new string('-', 50));
                
                // Check 7-Zip
                var sevenZipPath = FindExecutable("7z.exe");
                sb.AppendLine();
                sb.AppendLine($"[7-Zip]");
                if (!string.IsNullOrEmpty(sevenZipPath))
                {
                    sb.AppendLine($"  Status: INSTALLED");
                    sb.AppendLine($"  Path: {sevenZipPath}");
                }
                else
                {
                    sb.AppendLine($"  Status: NOT INSTALLED");
                    sb.AppendLine($"  Required for: Password-protected archives");
                }
                
                // Check tar.exe (built into Windows 10+)
                var tarPath = FindExecutable("tar.exe");
                sb.AppendLine();
                sb.AppendLine($"[Windows Tar]");
                if (!string.IsNullOrEmpty(tarPath))
                {
                    sb.AppendLine($"  Status: AVAILABLE");
                    sb.AppendLine($"  Path: {tarPath}");
                }
                else
                {
                    sb.AppendLine($"  Status: NOT AVAILABLE");
                    sb.AppendLine($"  Note: Built into Windows 10 1803+");
                }
                
                // Check for VSS
                sb.AppendLine();
                sb.AppendLine($"[Volume Shadow Copy]");
                sb.AppendLine($"  Status: {(Environment.OSVersion.Version.Major >= 6 ? "AVAILABLE" : "NOT AVAILABLE")}");
                sb.AppendLine($"  Required for: Copying locked files");
                
                sb.AppendLine();
                sb.AppendLine("Dependency check complete.");
                
                return new CommandResult(true, sb.ToString(), "");
            });
        }
        
        /// <summary>
        /// Executes export command
        /// </summary>
        private async Task<CommandResult> ExecuteExportAsync(string[] args)
        {
            if (args.Length < 2)
            {
                return new CommandResult(false, "", "Usage: export <username> <destination>\nExample: export JohnDoe C:\\Backup");
            }
            
            var username = args[0];
            var destination = args[1];
            
            return await Task.Run(() =>
            {
                try
                {
                    var sb = new StringBuilder();
                    sb.AppendLine($"Starting export for: {username}");
                    sb.AppendLine($"Destination: {destination}");
                    sb.AppendLine();
                    
                    var result = _coreApi?.ExportProfile(username, destination, null);
                    
                    if (result?.Success == true)
                    {
                        sb.AppendLine("[OK] Export completed successfully!");
                        return new CommandResult(true, sb.ToString(), "");
                    }
                    else
                    {
                        sb.AppendLine($"[ERROR] Export failed: {result?.ErrorMessage ?? "Unknown error"}");
                        return new CommandResult(false, "", sb.ToString());
                    }
                }
                catch (Exception ex)
                {
                    return new CommandResult(false, "", $"Export error: {ex.Message}");
                }
            });
        }
        
        /// <summary>
        /// Executes import command
        /// </summary>
        private async Task<CommandResult> ExecuteImportAsync(string[] args)
        {
            if (args.Length < 2)
            {
                return new CommandResult(false, "", "Usage: import <archive> <username>\nExample: import C:\\Backup\\JohnDoe.wizz.zip JohnDoe");
            }
            
            var archive = args[0];
            var username = args[1];
            
            if (!File.Exists(archive))
            {
                return new CommandResult(false, "", $"Archive not found: {archive}");
            }
            
            return await Task.Run(() =>
            {
                try
                {
                    var sb = new StringBuilder();
                    sb.AppendLine($"Starting import from: {archive}");
                    sb.AppendLine($"Target user: {username}");
                    sb.AppendLine();
                    
                    var result = _coreApi?.ImportProfile(archive, username, null);
                    
                    if (result?.Success == true)
                    {
                        sb.AppendLine("[OK] Import completed successfully!");
                        return new CommandResult(true, sb.ToString(), "");
                    }
                    else
                    {
                        sb.AppendLine($"[ERROR] Import failed: {result?.ErrorMessage ?? "Unknown error"}");
                        return new CommandResult(false, "", sb.ToString());
                    }
                }
                catch (Exception ex)
                {
                    return new CommandResult(false, "", $"Import error: {ex.Message}");
                }
            });
        }
        
        /// <summary>
        /// Executes a command via the CLI executable
        /// </summary>
        private async Task<CommandResult> ExecuteCliCommandAsync(string command)
        {
            return await Task.Run(() =>
            {
                try
                {
                    var psi = new ProcessStartInfo
                    {
                        FileName = _cliPath,
                        Arguments = command,
                        UseShellExecute = false,
                        RedirectStandardOutput = true,
                        RedirectStandardError = true,
                        CreateNoWindow = true,
                        StandardOutputEncoding = Encoding.UTF8,
                        StandardErrorEncoding = Encoding.UTF8
                    };
                    
                    using var process = Process.Start(psi);
                    if (process == null)
                    {
                        return new CommandResult(false, "", "Failed to start CLI process");
                    }
                    
                    var output = process.StandardOutput.ReadToEnd();
                    var error = process.StandardError.ReadToEnd();
                    process.WaitForExit(60000); // 60 second timeout
                    
                    if (process.ExitCode == 0)
                    {
                        return new CommandResult(true, output, error);
                    }
                    else
                    {
                        return new CommandResult(false, output, string.IsNullOrEmpty(error) ? $"Command failed with exit code {process.ExitCode}" : error);
                    }
                }
                catch (Exception ex)
                {
                    return new CommandResult(false, "", $"CLI execution error: {ex.Message}");
                }
            });
        }
        
        /// <summary>
        /// Finds an executable in PATH
        /// </summary>
        private static string FindExecutable(string name)
        {
            var paths = Environment.GetEnvironmentVariable("PATH")?.Split(';') ?? Array.Empty<string>();
            
            foreach (var path in paths)
            {
                var fullPath = Path.Combine(path.Trim(), name);
                if (File.Exists(fullPath))
                {
                    return fullPath;
                }
            }
            
            // Check common locations
            var commonPaths = new[]
            {
                Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles), "7-Zip", name),
                Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86), "7-Zip", name),
                Path.Combine(Environment.SystemDirectory, name),
            };
            
            foreach (var path in commonPaths)
            {
                if (File.Exists(path))
                {
                    return path;
                }
            }
            
            return string.Empty;
        }
    }
    
    /// <summary>
    /// Command execution result
    /// </summary>
    public record CommandResult(bool Success, string Output, string Error)
    {
        public string FullOutput => string.IsNullOrEmpty(Error) ? Output : $"{Output}\n{Error}";
    }
    
    /// <summary>
    /// Command information
    /// </summary>
    public record CommandInfo(string Name, string Description, string Syntax);
}

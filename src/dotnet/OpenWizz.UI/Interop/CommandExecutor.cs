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
using System.Text;
using OpenWizz.Core.Native;

namespace OpenWizz.UI.Interop;

/// <summary>
/// Executes commands through the native layer or provides C# fallbacks.
/// </summary>
public static class CommandExecutor
{
    private const int OutputBufferSize = 8192;

    /// <summary>
    /// Result of a command execution.
    /// </summary>
    public readonly record struct CommandResult(
        bool Success,
        string Output,
        bool ShouldClear = false
    );

    /// <summary>
    /// Executes a command and returns the result.
    /// </summary>
    /// <param name="command">Command to execute</param>
    /// <returns>Command result with output</returns>
    public static CommandResult Execute(string command)
    {
        ArgumentNullException.ThrowIfNull(command);

        // Validate command
        string trimmedCommand = command.Trim();
        if (string.IsNullOrWhiteSpace(trimmedCommand))
        {
            return new CommandResult(false, "No command provided. Type 'help' for available commands.");
        }

        try
        {
            // Try native execution first
            return ExecuteNative(trimmedCommand);
        }
        catch (DllNotFoundException)
        {
            // Fallback to managed implementation
            return ExecuteManaged(trimmedCommand);
        }
        catch (EntryPointNotFoundException)
        {
            // Native DLL exists but doesn't have OW_ExecuteCommand
            return ExecuteManaged(trimmedCommand);
        }
    }

    /// <summary>
    /// Executes command through native C++ layer.
    /// </summary>
    private static CommandResult ExecuteNative(string command)
    {
        StringBuilder outputBuffer = new(OutputBufferSize);
        
        int result = NativeMethods.OW_ExecuteCommand(command, outputBuffer, OutputBufferSize);
        
        string output = outputBuffer.ToString();
        
        // Check for clear signal
        if (output == "[CLEAR]")
        {
            return new CommandResult(true, string.Empty, ShouldClear: true);
        }

        return new CommandResult(result == 0, output);
    }

    /// <summary>
    /// Executes command using managed C# implementation (fallback).
    /// </summary>
    private static CommandResult ExecuteManaged(string command)
    {
        string cmdLower = command.ToLowerInvariant();
        string[] parts = command.Split(' ', StringSplitOptions.RemoveEmptyEntries);
        string cmd = parts.Length > 0 ? parts[0].ToLowerInvariant() : string.Empty;

        return cmd switch
        {
            "help" or "?" => new CommandResult(true, GetHelpText()),
            "version" or "ver" => new CommandResult(true, GetVersionText()),
            "diagnostics" or "diag" => new CommandResult(true, GetDiagnosticsText()),
            "dependencies" or "deps" => new CommandResult(true, GetDependenciesText()),
            "clear" => new CommandResult(true, string.Empty, ShouldClear: true),
            "list" => new CommandResult(true, "Profile listing is handled by the UI layer.\nUse the Profiles tab to view user profiles."),
            _ => new CommandResult(false, $"Unknown command: {cmd}\nType 'help' for available commands.")
        };
    }

    private static string GetHelpText()
    {
        return """
            Available Commands:
              help, ?        - Show this help message
              version, ver   - Show version information
              list           - List user profiles
              diagnostics    - Run system diagnostics
              dependencies   - Check dependency status
              clear          - Clear output
              export <user> <path> - Export a profile (via UI)
              import <archive> <user> - Import a profile (via UI)
            """;
    }

    private static string GetVersionText()
    {
        string compression = CompressionFactory.IsZstdAvailable 
            ? "Zstd (high performance)" 
            : "Native ZIP (built-in)";
        
        return $"""
            OpenWizz v1.0.0
            Runtime: .NET {Environment.Version}
            Architecture: {(Environment.Is64BitProcess ? "x64" : "x86")}
            Compression: {compression}
            """;
    }

    private static string GetDiagnosticsText()
    {
        var sb = new StringBuilder();
        sb.AppendLine("=== System Diagnostics ===");
        sb.AppendLine($"OS: {Environment.OSVersion}");
        sb.AppendLine($"64-bit OS: {Environment.Is64BitOperatingSystem}");
        sb.AppendLine($"64-bit Process: {Environment.Is64BitProcess}");
        sb.AppendLine($"Processor Count: {Environment.ProcessorCount}");
        sb.AppendLine($"User: {Environment.UserName}");
        sb.AppendLine($"Domain: {Environment.UserDomainName}");
        sb.AppendLine($"Zstd Available: {CompressionFactory.IsZstdAvailable}");
        sb.AppendLine($"Recommended Compression: {CompressionFactory.RecommendedAlgorithm}");
        
        return sb.ToString();
    }

    private static string GetDependenciesText()
    {
        var sb = new StringBuilder();
        sb.AppendLine("=== Dependencies Status ===");
        sb.AppendLine($".NET Runtime: {Environment.Version}");
        sb.AppendLine($"Zstd Library: {(CompressionFactory.IsZstdAvailable ? "✓ Available" : "✗ Not found")}");
        
        if (CompressionFactory.IsZstdAvailable)
        {
            try
            {
                StringBuilder versionBuffer = new(64);
                if (NativeMethods.OW_GetZstdVersion(versionBuffer, 64) != 0)
                {
                    sb.AppendLine($"Zstd Version: {versionBuffer}");
                }
            }
            catch
            {
                // Ignore version retrieval errors
            }
        }
        else
        {
            sb.AppendLine("  → Install libzstd.dll for improved compression");
        }
        
        sb.AppendLine($"Compression Status: {CompressionFactory.GetStatusMessage()}");
        
        return sb.ToString();
    }

    /// <summary>
    /// Gets the list of available commands from the native layer.
    /// </summary>
    public static string[] GetAvailableCommands()
    {
        try
        {
            StringBuilder buffer = new(1024);
            int count = NativeMethods.OW_GetAvailableCommands(buffer, 1024);
            
            if (count > 0)
            {
                return buffer.ToString().Split('|', StringSplitOptions.RemoveEmptyEntries);
            }
        }
        catch
        {
            // Fallback to static list
        }
        
        return ["help", "version", "list", "diagnostics", "dependencies", "clear"];
    }
}

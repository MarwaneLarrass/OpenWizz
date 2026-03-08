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
using System.Threading.Tasks;
using OpenWizz.UI.Interop;

namespace OpenWizz.UI.Services;

/// <summary>
/// Result of privilege initialization
/// </summary>
public sealed class PrivilegeInitResult
{
    public bool Success { get; init; }
    public bool IsAdmin { get; init; }
    public bool VssAvailable { get; init; }
    public bool BackupPrivilegeEnabled { get; init; }
    public bool RestorePrivilegeEnabled { get; init; }
    public string? ErrorMessage { get; init; }
    public string? Diagnostics { get; init; }

    /// <summary>
    /// Can perform export operations (read locked files)
    /// </summary>
    public bool CanExport => IsAdmin && BackupPrivilegeEnabled && VssAvailable;

    /// <summary>
    /// Can perform import operations (write with full permissions)
    /// </summary>
    public bool CanImport => IsAdmin && RestorePrivilegeEnabled;

    /// <summary>
    /// Can perform full migration (both export and import)
    /// </summary>
    public bool CanMigrate => CanExport && CanImport;
}

/// <summary>
/// Service interface for migration privilege management
/// </summary>
public interface IMigrationPrivilegeService
{
    /// <summary>
    /// Check and enable all required privileges for migration
    /// </summary>
    Task<PrivilegeInitResult> InitializePrivilegesAsync();
    
    /// <summary>
    /// Check current privilege status without enabling
    /// </summary>
    PrivilegeInitResult CheckPrivilegeStatus();
    
    /// <summary>
    /// Get detailed diagnostics about privilege state
    /// </summary>
    string GetDiagnostics();
}

/// <summary>
/// Implementation of migration privilege service
/// Uses native DLL through P/Invoke for privilege management
/// </summary>
public sealed class MigrationPrivilegeService : IMigrationPrivilegeService
{
    private bool _initialized;
    private PrivilegeResult? _lastResult;

    /// <summary>
    /// Check and enable all required privileges for migration
    /// Should be called at application startup or before migration operations
    /// </summary>
    public async Task<PrivilegeInitResult> InitializePrivilegesAsync()
    {
        // Run privilege initialization on thread pool to avoid blocking UI
        return await Task.Run(() =>
        {
            try
            {
                // First check if we're admin
                if (!PrivilegeManager.IsRunAsAdmin)
                {
                    return new PrivilegeInitResult
                    {
                        Success = false,
                        IsAdmin = false,
                        VssAvailable = false,
                        BackupPrivilegeEnabled = false,
                        RestorePrivilegeEnabled = false,
                        ErrorMessage = "OpenWizz must run as Administrator to migrate user profiles.\n\n" +
                                      "Please right-click the application and select 'Run as administrator'.",
                        Diagnostics = PrivilegeManager.GetDiagnostics()
                    };
                }

                // Enable core privileges
                _lastResult = PrivilegeManager.EnableCorePrivilegesEx();
                _initialized = _lastResult.Success;

                // Check VSS availability
                bool vssAvailable = ManagedVssEnforcer.IsAvailable;

                return new PrivilegeInitResult
                {
                    Success = _lastResult.Success && vssAvailable,
                    IsAdmin = _lastResult.IsAdmin,
                    VssAvailable = vssAvailable,
                    BackupPrivilegeEnabled = _lastResult.BackupPrivilegeEnabled,
                    RestorePrivilegeEnabled = _lastResult.RestorePrivilegeEnabled,
                    ErrorMessage = _lastResult.Success 
                        ? (vssAvailable ? null : "Volume Shadow Copy Service is not available. Some locked files may not be copied.")
                        : _lastResult.ErrorMessage,
                    Diagnostics = PrivilegeManager.GetDiagnostics()
                };
            }
            catch (Exception ex)
            {
                return new PrivilegeInitResult
                {
                    Success = false,
                    IsAdmin = false,
                    VssAvailable = false,
                    BackupPrivilegeEnabled = false,
                    RestorePrivilegeEnabled = false,
                    ErrorMessage = $"Failed to initialize privileges: {ex.Message}",
                    Diagnostics = ex.ToString()
                };
            }
        });
    }

    /// <summary>
    /// Check current privilege status without enabling
    /// </summary>
    public PrivilegeInitResult CheckPrivilegeStatus()
    {
        bool isAdmin = PrivilegeManager.IsRunAsAdmin;
        bool isReady = PrivilegeManager.IsReadyForMigration;
        bool vssAvailable = false;

        try
        {
            vssAvailable = ManagedVssEnforcer.IsAvailable;
        }
        catch
        {
            // VSS check failed - likely not running as admin
        }

        var states = PrivilegeManager.GetCorePrivilegesState();
        bool backupEnabled = false;
        bool restoreEnabled = false;

        foreach (var state in states)
        {
            if (state.Name.Contains("Backup") && state.IsEnabled)
                backupEnabled = true;
            if (state.Name.Contains("Restore") && state.IsEnabled)
                restoreEnabled = true;
        }

        return new PrivilegeInitResult
        {
            Success = isReady && vssAvailable,
            IsAdmin = isAdmin,
            VssAvailable = vssAvailable,
            BackupPrivilegeEnabled = backupEnabled,
            RestorePrivilegeEnabled = restoreEnabled,
            ErrorMessage = !isAdmin ? "Not running as Administrator" :
                          !isReady ? "Required privileges not enabled" :
                          !vssAvailable ? "VSS not available" : null,
            Diagnostics = PrivilegeManager.GetDiagnostics()
        };
    }

    /// <summary>
    /// Get detailed diagnostics about privilege state
    /// </summary>
    public string GetDiagnostics()
    {
        return PrivilegeManager.GetDiagnostics();
    }
}

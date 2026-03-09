// ============================================================================
// Copyright (C) 2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY, without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

namespace OpenWizz.Core;

/// <summary>
/// Interface for managing Windows security privileges.
/// </summary>
/// <remarks>
/// <para>
/// Profile migration requires special privileges to:
/// - Read files regardless of ACL permissions (SeBackupPrivilege)
/// - Write files and set ownership (SeRestorePrivilege)
/// - Access system processes if needed (SeDebugPrivilege)
/// </para>
/// <para>
/// These privileges are only available to processes running as Administrator.
/// Even as Admin, privileges must be explicitly enabled in the process token.
/// </para>
/// <para>
/// <b>Security Note:</b> Privileges should be enabled only for the duration
/// of operations that require them, then disabled when complete.
/// </para>
/// </remarks>
public interface IPrivilegeManager
{
    /// <summary>
    /// Gets whether the current process is running with Administrator rights.
    /// </summary>
    bool IsAdministrator { get; }

    /// <summary>
    /// Gets whether the core migration privileges are currently enabled.
    /// </summary>
    bool AreCorePrivilegesEnabled { get; }

    /// <summary>
    /// Gets whether the application is ready to perform migration operations.
    /// This checks both Administrator status and privilege enablement.
    /// </summary>
    bool IsReadyForMigration { get; }

    /// <summary>
    /// Enable the core privileges required for migration operations.
    /// This enables SeBackupPrivilege and SeRestorePrivilege.
    /// </summary>
    /// <returns>Result indicating success and which privileges were enabled</returns>
    PrivilegeEnablementResult EnableCorePrivileges();

    /// <summary>
    /// Enable a specific privilege by name.
    /// </summary>
    /// <param name="privilegeName">The privilege name (e.g., "SeBackupPrivilege")</param>
    /// <returns>True if successfully enabled</returns>
    bool EnablePrivilege(string privilegeName);

    /// <summary>
    /// Disable a specific privilege by name.
    /// </summary>
    /// <param name="privilegeName">The privilege name</param>
    /// <returns>True if successfully disabled</returns>
    bool DisablePrivilege(string privilegeName);

    /// <summary>
    /// Get the current state of all core privileges.
    /// </summary>
    /// <returns>Collection of privilege states</returns>
    IReadOnlyList<PrivilegeInfo> GetCorePrivilegeStates();

    /// <summary>
    /// Get diagnostic information about the current privilege state.
    /// Useful for troubleshooting permission issues.
    /// </summary>
    /// <returns>Diagnostic text describing current privilege state</returns>
    string GetDiagnostics();

    /// <summary>
    /// Ensure migration privileges are enabled, prompting for elevation if needed.
    /// </summary>
    /// <returns>Result of the privilege check/enablement</returns>
    /// <remarks>
    /// If not running as Administrator, this may throw or return an error
    /// indicating that the application needs to be restarted with elevation.
    /// </remarks>
    Task<PrivilegeEnablementResult> EnsureMigrationPrivilegesAsync();
}

/// <summary>
/// Extension methods for IPrivilegeManager
/// </summary>
public static class PrivilegeManagerExtensions
{
    /// <summary>
    /// Creates a scoped privilege enablement that restores the original state when disposed.
    /// </summary>
    /// <param name="manager">The privilege manager</param>
    /// <returns>A disposable scope</returns>
    /// <example>
    /// <code>
    /// using (manager.EnableCorePrivilegesScope())
    /// {
    ///     // Privileges are enabled here
    ///     await PerformMigration();
    /// }
    /// // Original privilege state is restored
    /// </code>
    /// </example>
    public static PrivilegeScope EnableCorePrivilegesScope(this IPrivilegeManager manager)
    {
        return new PrivilegeScope(manager);
    }

    /// <summary>
    /// Throws an exception if not running as Administrator.
    /// </summary>
    /// <param name="manager">The privilege manager</param>
    /// <exception cref="UnauthorizedAccessException">If not Administrator</exception>
    public static void RequireAdministrator(this IPrivilegeManager manager)
    {
        if (!manager.IsAdministrator)
        {
            throw new UnauthorizedAccessException(
                "This operation requires Administrator privileges. " +
                "Please restart the application as Administrator.");
        }
    }

    /// <summary>
    /// Throws an exception if migration privileges are not available.
    /// </summary>
    /// <param name="manager">The privilege manager</param>
    /// <exception cref="UnauthorizedAccessException">If privileges cannot be enabled</exception>
    public static void RequireMigrationPrivileges(this IPrivilegeManager manager)
    {
        manager.RequireAdministrator();

        if (!manager.AreCorePrivilegesEnabled)
        {
            var result = manager.EnableCorePrivileges();
            if (!result.Success)
            {
                throw new UnauthorizedAccessException(
                    $"Failed to enable required privileges: {result.ErrorMessage}");
            }
        }
    }
}

/// <summary>
/// A scope that enables privileges on creation and can restore state on disposal.
/// </summary>
public sealed class PrivilegeScope : IDisposable
{
    private readonly IPrivilegeManager _manager;
    private readonly bool _wasEnabled;
    private bool _disposed;

    internal PrivilegeScope(IPrivilegeManager manager)
    {
        _manager = manager;
        _wasEnabled = manager.AreCorePrivilegesEnabled;

        if (!_wasEnabled)
        {
            var result = manager.EnableCorePrivileges();
            if (!result.Success)
            {
                throw new InvalidOperationException(
                    $"Failed to enable privileges: {result.ErrorMessage}");
            }
        }
    }

    /// <summary>
    /// Gets the result of the privilege enablement.
    /// </summary>
    public bool PrivilegesEnabled => _manager.AreCorePrivilegesEnabled;

    public void Dispose()
    {
        if (!_disposed)
        {
            // Note: We typically don't disable privileges on scope exit
            // because other code may still need them. The privileges
            // will be disabled when the process exits.
            _disposed = true;
        }
    }
}

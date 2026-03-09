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
/// Orchestrates a full Windows profile migration: maps an existing user folder
/// to an Active Directory account without triggering a temporary profile or
/// suffixed folder on next logon.
/// </summary>
/// <remarks>
/// <para>
/// The migration pipeline executes four sequential phases:
/// </para>
/// <list type="number">
///   <item><description><b>Identity Resolution</b> — Resolve the target AD account SID
///   via <c>LookupAccountNameW</c>.</description></item>
///   <item><description><b>Registry Cleanup</b> — Remove conflicting <c>.bak</c> keys under
///   <c>ProfileList</c>, create/update the SID entry, and reset <c>RefCount</c>,
///   <c>State</c>, and <c>Flags</c> to zero.</description></item>
///   <item><description><b>Filesystem ACL Update</b> — Take ownership of the profile folder
///   for the AD SID and grant <c>GENERIC_ALL</c> with inheritance.</description></item>
///   <item><description><b>Hive Validation</b> — Test-load <c>NTUSER.DAT</c> with
///   <c>RegLoadKeyW</c> to verify registry integrity.</description></item>
/// </list>
/// <para>
/// Requires <c>SeBackupPrivilege</c>, <c>SeRestorePrivilege</c>, and
/// <c>SeTakeOwnershipPrivilege</c>.
/// </para>
/// </remarks>
public interface IProfileMigrationService
{
    /// <summary>
    /// Execute the full four-phase profile migration pipeline.
    /// </summary>
    /// <param name="options">Migration configuration.</param>
    /// <param name="progress">Optional progress reporter.</param>
    /// <param name="cancellationToken">Cancellation token.</param>
    /// <returns>Detailed migration result.</returns>
    Task<ProfileMigrationResult> MigrateProfileAsync(
        ProfileMigrationOptions options,
        IProgress<ProfileMigrationProgress>? progress = null,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Resolve the SID for an AD account without performing any migration.
    /// </summary>
    /// <param name="accountName">Account in DOMAIN\username format.</param>
    /// <param name="domainController">Optional DC name for the lookup.</param>
    /// <param name="cancellationToken">Cancellation token.</param>
    Task<IdentityResolutionResult> ResolveIdentityAsync(
        string accountName,
        string? domainController = null,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Validate that NTUSER.DAT in the given profile path can be loaded.
    /// </summary>
    /// <param name="profilePath">Full path to the user profile folder.</param>
    /// <param name="cancellationToken">Cancellation token.</param>
    /// <returns><c>true</c> if the hive loaded and unloaded successfully.</returns>
    Task<bool> ValidateHiveAsync(
        string profilePath,
        CancellationToken cancellationToken = default);
}

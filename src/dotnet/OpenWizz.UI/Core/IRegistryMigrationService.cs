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
/// Interface for offline registry hive migration and SID translation.
/// </summary>
/// <remarks>
/// <para>
/// Wraps the native TranswizEngine and ProfSvcManager classes.
/// Operations require SeBackupPrivilege and SeRestorePrivilege.
/// </para>
/// <para>
/// The hive is mounted into HKEY_USERS\OW_TEMP_MOUNT, processed recursively
/// for SID replacement in SZ, EXPAND_SZ, and BINARY values, then unmounted.
/// </para>
/// </remarks>
public interface IRegistryMigrationService
{
    /// <summary>
    /// Perform a full SID migration on an NTUSER.DAT hive.
    /// </summary>
    /// <param name="hivePath">Full path to the NTUSER.DAT file.</param>
    /// <param name="oldSid">Source SID string (e.g., S-1-5-21-...).</param>
    /// <param name="newSid">Target SID string.</param>
    /// <param name="options">Migration options (dry-run, ACL update, etc.).</param>
    /// <param name="progress">Progress reporter.</param>
    /// <param name="cancellationToken">Cancellation token.</param>
    Task<RegistryMigrationResult> MigrateSidAsync(
        string hivePath,
        string oldSid,
        string newSid,
        RegistryMigrationOptions? options = null,
        IProgress<RegistryMigrationProgress>? progress = null,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Verify KnownFolder alignment for a given profile path.
    /// </summary>
    Task<IReadOnlyList<KnownFolderCheckResult>> VerifyKnownFoldersAsync(
        string profilePath,
        string hivePath,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Ensure the ProfileList registry entry exists for a given SID.
    /// </summary>
    Task<bool> EnsureProfileListEntryAsync(
        string sid,
        string profileImagePath,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Try to clean up an orphaned hive mount from a previous failed operation.
    /// </summary>
    Task<bool> CleanupOrphanedMountAsync(
        CancellationToken cancellationToken = default);
}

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
/// Interface for scanning and discovering user profiles on the system.
/// </summary>
/// <remarks>
/// <para>
/// Implementations should handle:
/// - Reading from Windows registry (ProfileList)
/// - Detecting domain vs local accounts
/// - Identifying system/service accounts
/// - Detecting currently logged-in profiles
/// </para>
/// <para>
/// This interface follows the Single Responsibility Principle - it only
/// handles profile discovery, not migration operations.
/// </para>
/// </remarks>
public interface IProfileScanner
{
    /// <summary>
    /// Scan for all user profiles on the local machine.
    /// </summary>
    /// <param name="options">Scanning options</param>
    /// <param name="cancellationToken">Cancellation token</param>
    /// <returns>Collection of discovered profiles</returns>
    Task<IReadOnlyList<ProfileInfo>> ScanProfilesAsync(
        ProfileScanOptions? options = null,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Get detailed information about a specific profile by username.
    /// </summary>
    /// <param name="username">The username to look up</param>
    /// <param name="cancellationToken">Cancellation token</param>
    /// <returns>Profile information or null if not found</returns>
    Task<ProfileInfo?> GetProfileAsync(
        string username,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Get detailed information about a specific profile by SID.
    /// </summary>
    /// <param name="sid">The SID string to look up</param>
    /// <param name="cancellationToken">Cancellation token</param>
    /// <returns>Profile information or null if not found</returns>
    Task<ProfileInfo?> GetProfileBySidAsync(
        string sid,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Calculate the size of a profile asynchronously.
    /// </summary>
    /// <param name="profilePath">Path to the profile folder</param>
    /// <param name="progress">Optional progress callback (0-100)</param>
    /// <param name="cancellationToken">Cancellation token</param>
    /// <returns>Size in bytes</returns>
    Task<long> CalculateProfileSizeAsync(
        string profilePath,
        IProgress<int>? progress = null,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Check if a profile is currently in use (logged in or hive loaded).
    /// </summary>
    /// <param name="username">The username to check</param>
    /// <returns>True if the profile is in use</returns>
    bool IsProfileInUse(string username);

    /// <summary>
    /// Check if a profile path contains locked files.
    /// </summary>
    /// <param name="profilePath">Path to the profile folder</param>
    /// <returns>True if locked files are detected</returns>
    bool HasLockedFiles(string profilePath);

    /// <summary>
    /// Get the path to a user's NTUSER.DAT registry hive.
    /// </summary>
    /// <param name="profilePath">Path to the profile folder</param>
    /// <returns>Full path to NTUSER.DAT or null if not found</returns>
    string? GetRegistryHivePath(string profilePath);

    /// <summary>
    /// Refresh the profile cache (if caching is implemented).
    /// </summary>
    void RefreshCache();
}

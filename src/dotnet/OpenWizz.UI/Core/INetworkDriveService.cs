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
/// Interface for managing network drive export and restoration during profile migration.
/// </summary>
/// <remarks>
/// Implementations use Win32 WNet API (WNetEnumResource / WNetAddConnection2) through
/// the native C++ layer. Persistent drives are also read from HKEY_USERS\{SID}\Network.
/// Credential Manager passwords are DPAPI-protected and cannot be transferred.
/// </remarks>
public interface INetworkDriveService
{
    /// <summary>
    /// Enumerate all mapped network drives for the current session.
    /// </summary>
    Task<IReadOnlyList<NetworkDriveEntry>> EnumerateSessionDrivesAsync(
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Enumerate persistent network drives from a user's registry hive.
    /// </summary>
    /// <param name="userSid">User SID; null or empty for current user (HKCU).</param>
    Task<IReadOnlyList<NetworkDriveEntry>> EnumeratePersistentDrivesAsync(
        string? userSid = null,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Export all network drives to a JSON file in the destination folder.
    /// </summary>
    Task<NetworkDriveExportResult> ExportDrivesAsync(
        string destinationFolder,
        NetworkDriveExportOptions? options = null,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Import (restore) network drives from a previously exported JSON file.
    /// </summary>
    Task<NetworkDriveImportResult> ImportDrivesAsync(
        string sourceFolder,
        NetworkDriveImportOptions? options = null,
        CancellationToken cancellationToken = default);
}

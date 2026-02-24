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
using System.Threading;
using System.Threading.Tasks;
using OpenWizz.UI.Interop;

namespace OpenWizz.Core.Impl;

/// <summary>
/// Manages network drive export/import by delegating to the native C++ NetworkDriveExporter.
/// </summary>
public sealed class NetworkDriveService : INetworkDriveService
{
    private const int MaxDrives = 26;

    /// <inheritdoc/>
    public Task<IReadOnlyList<NetworkDriveEntry>> EnumerateSessionDrivesAsync(
        CancellationToken cancellationToken = default)
    {
        return Task.Run(() =>
        {
            cancellationToken.ThrowIfCancellationRequested();

            var buffer = new NativeNetworkDriveInfo[MaxDrives];
            int count = NetworkDriveNativeMethods.NetworkDrive_EnumerateSession(buffer, MaxDrives);

            if (count < 0)
            {
                return (IReadOnlyList<NetworkDriveEntry>)Array.Empty<NetworkDriveEntry>();
            }

            var results = new List<NetworkDriveEntry>(count);
            for (int i = 0; i < count; i++)
            {
                results.Add(MapToManaged(buffer[i]));
            }
            return (IReadOnlyList<NetworkDriveEntry>)results;
        }, cancellationToken);
    }

    /// <inheritdoc/>
    public Task<IReadOnlyList<NetworkDriveEntry>> EnumeratePersistentDrivesAsync(
        string? userSid = null,
        CancellationToken cancellationToken = default)
    {
        return Task.Run(() =>
        {
            cancellationToken.ThrowIfCancellationRequested();

            var buffer = new NativeNetworkDriveInfo[MaxDrives];
            int count = NetworkDriveNativeMethods.NetworkDrive_EnumeratePersistent(
                userSid, buffer, MaxDrives);

            if (count < 0)
            {
                return (IReadOnlyList<NetworkDriveEntry>)Array.Empty<NetworkDriveEntry>();
            }

            var results = new List<NetworkDriveEntry>(count);
            for (int i = 0; i < count; i++)
            {
                results.Add(MapToManaged(buffer[i]));
            }
            return (IReadOnlyList<NetworkDriveEntry>)results;
        }, cancellationToken);
    }

    /// <inheritdoc/>
    public Task<NetworkDriveExportResult> ExportDrivesAsync(
        string destinationFolder,
        NetworkDriveExportOptions? options = null,
        CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(destinationFolder);
        options ??= new NetworkDriveExportOptions();

        return Task.Run(() =>
        {
            cancellationToken.ThrowIfCancellationRequested();

            int rc = NetworkDriveNativeMethods.NetworkDrive_Export(
                destinationFolder,
                options.UserSid,
                options.DryRun ? 1 : 0,
                out var nativeResult);

            return new NetworkDriveExportResult
            {
                Success = rc != 0 && nativeResult.Success != 0,
                Message = nativeResult.Message ?? string.Empty,
                DriveCount = nativeResult.DriveCount,
                ExportFilePath = nativeResult.ExportFilePath ?? string.Empty
            };
        }, cancellationToken);
    }

    /// <inheritdoc/>
    public Task<NetworkDriveImportResult> ImportDrivesAsync(
        string sourceFolder,
        NetworkDriveImportOptions? options = null,
        CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(sourceFolder);
        options ??= new NetworkDriveImportOptions();

        return Task.Run(() =>
        {
            cancellationToken.ThrowIfCancellationRequested();

            int rc = NetworkDriveNativeMethods.NetworkDrive_Import(
                sourceFolder,
                options.DryRun ? 1 : 0,
                options.SkipExisting ? 1 : 0,
                out var nativeResult);

            return new NetworkDriveImportResult
            {
                Success = rc != 0 && nativeResult.Success != 0,
                Message = nativeResult.Message ?? string.Empty,
                RestoredDrives = [],
                FailedDrives = []
            };
        }, cancellationToken);
    }

    private static NetworkDriveEntry MapToManaged(NativeNetworkDriveInfo native)
    {
        return new NetworkDriveEntry
        {
            DriveLetter = native.DriveLetter,
            RemotePath = native.RemotePath ?? string.Empty,
            ProviderName = native.ProviderName ?? string.Empty,
            IsPersistent = native.IsPersistent != 0
        };
    }
}

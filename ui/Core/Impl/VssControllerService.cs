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
using System.Threading;
using System.Threading.Tasks;
using OpenWizz.UI;
using OpenWizz.UI.Interop;

namespace OpenWizz.Core.Impl;

/// <summary>
/// IVssController implementation that delegates to the existing P/Invoke layer.
/// Wraps ManagedVssEnforcer for a testable, injectable interface.
/// </summary>
public sealed class VssControllerService : IVssController
{
    #region Fields

    private ManagedVssEnforcer? _vssEnforcer;
    private VssSnapshot? _activeSnapshot;
    private bool _disposed;

    #endregion

    #region Properties

    public bool IsAvailable => ManagedVssEnforcer.IsAvailable;

    public VssSnapshot? ActiveSnapshot => _activeSnapshot;

    #endregion

    #region Operations

    public VssAvailabilityResult CheckAvailability(string volumePath)
    {
        try
        {
            bool available = ManagedVssEnforcer.IsAvailable;
            
            return new VssAvailabilityResult
            {
                IsAvailable = available,
                Status = available ? VssServiceStatus.Available : VssServiceStatus.ServiceStopped,
                ErrorMessage = available ? null : "VSS service is not available"
            };
        }
        catch (Exception ex)
        {
            return new VssAvailabilityResult
            {
                IsAvailable = false,
                Status = VssServiceStatus.Unknown,
                ErrorMessage = ex.Message
            };
        }
    }

    public async Task<VssSnapshot> CreateSnapshotAsync(
        string volumePath,
        CancellationToken cancellationToken = default)
    {
        ThrowIfDisposed();
        
        if (_activeSnapshot != null)
        {
            throw new InvalidOperationException("A snapshot is already active. Delete it first.");
        }

        return await Task.Run(() =>
        {
            _vssEnforcer = new ManagedVssEnforcer();
            
            var nativeInfo = _vssEnforcer.CreateSnapshot(volumePath);
            
            _activeSnapshot = new VssSnapshot
            {
                SnapshotId = nativeInfo.SnapshotId,
                SnapshotSetId = nativeInfo.SnapshotSetId,
                OriginalVolume = nativeInfo.OriginalVolumeName,
                SnapshotDevicePath = nativeInfo.SnapshotDeviceObject,
                CreatedAt = nativeInfo.CreationTime
            };
            
            // Set dispose callback to clean up
            _activeSnapshot.SetDisposeCallback(() => DeleteSnapshot(_activeSnapshot.SnapshotId));
            
            return _activeSnapshot;
        }, cancellationToken);
    }

    public bool DeleteSnapshot(Guid snapshotId)
    {
        try
        {
            if (_vssEnforcer != null)
            {
                var id = snapshotId;
                _ = _vssEnforcer.DeleteSnapshot(id);
                _vssEnforcer.Dispose();
                _vssEnforcer = null;
            }
            
            _activeSnapshot = null;
            return true;
        }
        catch
        {
            return false;
        }
    }

    public string? GetSnapshotPath(string localPath)
    {
        if (_vssEnforcer == null || _activeSnapshot == null)
        {
            return null;
        }

        return _vssEnforcer.GetSnapshotPath(localPath);
    }

    public bool EnsureServiceRunning() =>
        // The ManagedVssEnforcer handles this internally
        IsAvailable;

    public void ReleaseAllSnapshots()
    {
        if (_activeSnapshot != null)
        {
            _ = DeleteSnapshot(_activeSnapshot.SnapshotId);
        }
    }

    #endregion

    #region Helpers

    private void ThrowIfDisposed() =>
        ObjectDisposedException.ThrowIf(_disposed, this);

    #endregion

    #region IDisposable

    public void Dispose()
    {
        if (!_disposed)
        {
            ReleaseAllSnapshots();
            _disposed = true;
        }
    }

    #endregion
}

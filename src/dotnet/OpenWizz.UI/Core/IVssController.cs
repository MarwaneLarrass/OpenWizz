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
/// Interface for controlling Volume Shadow Copy Service (VSS).
/// </summary>
/// <remarks>
/// <para>
/// VSS is essential for profile migration because:
/// - NTUSER.DAT is locked while a user is logged in
/// - Many application data files are locked by running processes
/// - VSS creates a point-in-time snapshot that allows reading locked files
/// </para>
/// <para>
/// Implementations typically wrap native Windows VSS APIs through P/Invoke
/// or a C++ DLL for better performance and reliability.
/// </para>
/// <para>
/// IMPORTANT: VSS operations require Administrator privileges.
/// </para>
/// </remarks>
public interface IVssController : IDisposable
{
    /// <summary>
    /// Gets whether the VSS service is available on this system.
    /// </summary>
    bool IsAvailable { get; }

    /// <summary>
    /// Gets the currently active snapshot, if any.
    /// </summary>
    VssSnapshot? ActiveSnapshot { get; }

    /// <summary>
    /// Check VSS availability and get detailed status.
    /// </summary>
    /// <param name="volumePath">Volume to check (e.g., "C:" or "C:\Users")</param>
    /// <returns>Detailed availability result</returns>
    VssAvailabilityResult CheckAvailability(string volumePath);

    /// <summary>
    /// Create a VSS snapshot for the specified volume.
    /// </summary>
    /// <param name="volumePath">Volume to snapshot (e.g., "C:" or "C:\")</param>
    /// <param name="cancellationToken">Cancellation token</param>
    /// <returns>The created snapshot</returns>
    /// <exception cref="InvalidOperationException">If VSS is not available</exception>
    /// <exception cref="UnauthorizedAccessException">If not running as Administrator</exception>
    Task<VssSnapshot> CreateSnapshotAsync(
        string volumePath,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Delete a specific VSS snapshot.
    /// </summary>
    /// <param name="snapshotId">The snapshot ID to delete</param>
    /// <returns>True if successfully deleted</returns>
    bool DeleteSnapshot(Guid snapshotId);

    /// <summary>
    /// Convert a local path to its corresponding snapshot path.
    /// </summary>
    /// <param name="localPath">Original local path (e.g., "C:\Users\Bob\NTUSER.DAT")</param>
    /// <returns>
    /// Snapshot path (e.g., "\\?\GLOBALROOT\Device\HarddiskVolumeShadowCopy1\Users\Bob\NTUSER.DAT")
    /// or null if no active snapshot or path not on snapshot volume
    /// </returns>
    /// <example>
    /// <code>
    /// using var snapshot = await vss.CreateSnapshotAsync("C:");
    /// var snapshotPath = vss.GetSnapshotPath(@"C:\Users\Bob\NTUSER.DAT");
    /// // snapshotPath = "\\?\GLOBALROOT\Device\HarddiskVolumeShadowCopy1\Users\Bob\NTUSER.DAT"
    /// File.Copy(snapshotPath, destination); // Can copy even if original is locked!
    /// </code>
    /// </example>
    string? GetSnapshotPath(string localPath);

    /// <summary>
    /// Ensure the VSS service is running.
    /// </summary>
    /// <returns>True if service is running or was successfully started</returns>
    bool EnsureServiceRunning();

    /// <summary>
    /// Release all active snapshots.
    /// </summary>
    void ReleaseAllSnapshots();
}

/// <summary>
/// Extension methods for IVssController
/// </summary>
public static class VssControllerExtensions
{
    /// <summary>
    /// Creates a scoped snapshot that is automatically disposed when the scope ends.
    /// </summary>
    /// <param name="vss">The VSS controller</param>
    /// <param name="volumePath">Volume to snapshot</param>
    /// <param name="cancellationToken">Cancellation token</param>
    /// <returns>A disposable snapshot scope</returns>
    /// <example>
    /// <code>
    /// await using var scope = await vss.CreateScopedSnapshotAsync("C:");
    /// var snapshotPath = vss.GetSnapshotPath(@"C:\Users\Bob\NTUSER.DAT");
    /// File.Copy(snapshotPath, destination);
    /// // Snapshot is automatically deleted when scope is disposed
    /// </code>
    /// </example>
    public static async Task<VssSnapshotScope> CreateScopedSnapshotAsync(
        this IVssController vss,
        string volumePath,
        CancellationToken cancellationToken = default)
    {
        var snapshot = await vss.CreateSnapshotAsync(volumePath, cancellationToken);
        return new VssSnapshotScope(vss, snapshot);
    }
}

/// <summary>
/// A scoped VSS snapshot that is automatically deleted when disposed.
/// </summary>
public sealed class VssSnapshotScope : IAsyncDisposable, IDisposable
{
    private readonly IVssController _controller;
    private readonly VssSnapshot _snapshot;
    private bool _disposed;

    internal VssSnapshotScope(IVssController controller, VssSnapshot snapshot)
    {
        _controller = controller;
        _snapshot = snapshot;
    }

    /// <summary>
    /// Gets the snapshot.
    /// </summary>
    public VssSnapshot Snapshot => _snapshot;

    /// <summary>
    /// Convert a local path to its snapshot path.
    /// </summary>
    public string? GetSnapshotPath(string localPath) => _controller.GetSnapshotPath(localPath);

    public void Dispose()
    {
        if (!_disposed)
        {
            _controller.DeleteSnapshot(_snapshot.SnapshotId);
            _disposed = true;
        }
    }

    public ValueTask DisposeAsync()
    {
        Dispose();
        return ValueTask.CompletedTask;
    }
}

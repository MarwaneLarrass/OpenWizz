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
/// Interface for direct PC-to-PC profile transfer over LAN.
/// </summary>
/// <remarks>
/// <para>
/// The native C++ layer handles all TCP socket operations (Winsock2),
/// chunk-based streaming, and authentication. C# manages lifecycle and progress.
/// </para>
/// <para>
/// Discovery uses UDP broadcast on the LAN. Transfer is limited to the same subnet.
/// </para>
/// </remarks>
public interface IP2PTransferService : IDisposable
{
    /// <summary>
    /// Fires when transfer progress is updated (throttled to ~20 Hz).
    /// </summary>
    event EventHandler<P2PTransferProgress>? ProgressChanged;

    /// <summary>
    /// Gets whether the server is currently running and listening for connections.
    /// </summary>
    bool IsServerRunning { get; }

    /// <summary>
    /// Gets whether the client is currently connected to a remote server.
    /// </summary>
    bool IsClientConnected { get; }

    /// <summary>
    /// Start the P2P server (source PC) and wait for a client connection.
    /// </summary>
    /// <returns>Session information including IP, port, and generated password.</returns>
    Task<P2PSessionInfo> StartServerAsync(
        P2PTransferConfig config,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Send a profile from the server to the connected client.
    /// </summary>
    Task<P2PTransferResult> SendProfileAsync(
        string username,
        string profilePath,
        ExportOptions exportOptions,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Connect to a remote P2P server (target PC).
    /// </summary>
    Task<bool> ConnectAsync(
        string serverIP,
        ushort port,
        string password,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Receive a profile from the connected server.
    /// </summary>
    Task<P2PTransferResult> ReceiveProfileAsync(
        string targetPath,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Stop the server or disconnect the client.
    /// </summary>
    void Stop();
}

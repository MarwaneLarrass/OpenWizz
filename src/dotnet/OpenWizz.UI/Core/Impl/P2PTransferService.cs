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
using System.Diagnostics;
using System.Threading;
using System.Threading.Tasks;
using OpenWizz.UI.Interop;

namespace OpenWizz.Core.Impl;

/// <summary>
/// P2P transfer service managing server/client lifecycle via native C++ Winsock layer.
/// </summary>
/// <remarks>
/// Progress callbacks are marshaled from the native worker thread to the captured
/// SynchronizationContext (UI thread) and throttled to ~20 updates/second.
/// </remarks>
public sealed class P2PTransferService : IP2PTransferService
{
    private const int ProgressThrottleMs = 50;

    private readonly SynchronizationContext? _syncContext;
    private readonly Lock _lock = new();
    private IntPtr _serverHandle;
    private IntPtr _clientHandle;
    private long _lastProgressTicks;
    private bool _disposed;

    // prevent GC collection while native code holds the delegate pointer
    private P2PProgressCallback? _progressCallbackRef;

    /// <inheritdoc/>
    public event EventHandler<P2PTransferProgress>? ProgressChanged;

    /// <inheritdoc/>
    public bool IsServerRunning
    {
        get
        {
            var h = _serverHandle;
            return h != IntPtr.Zero && P2PTransferNativeMethods.P2PServer_IsRunning(h) != 0;
        }
    }

    /// <inheritdoc/>
    public bool IsClientConnected
    {
        get
        {
            var h = _clientHandle;
            return h != IntPtr.Zero && P2PTransferNativeMethods.P2PClient_IsConnected(h) != 0;
        }
    }

    public P2PTransferService()
    {
        _syncContext = SynchronizationContext.Current;
    }

    /// <inheritdoc/>
    public Task<P2PSessionInfo> StartServerAsync(
        P2PTransferConfig config,
        CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(config);
        ThrowIfDisposed();

        return Task.Run(() =>
        {
            cancellationToken.ThrowIfCancellationRequested();

            lock (_lock)
            {
                if (_serverHandle != IntPtr.Zero)
                {
                    throw new InvalidOperationException("Server is already running.");
                }

                _serverHandle = P2PTransferNativeMethods.P2PServer_Create();
                if (_serverHandle == IntPtr.Zero)
                {
                    throw new InvalidOperationException("Failed to create P2P server.");
                }
            }

            var nativeConfig = new NativeP2PConfig
            {
                BindIP = config.BindIP,
                Port = config.Port,
                Password = config.Password,
                UseTLS = 0,
                BufferSize = config.BufferSize,
                ConnectionTimeout = config.ConnectionTimeoutMs
            };

            int rc = P2PTransferNativeMethods.P2PServer_Start(
                _serverHandle, ref nativeConfig, out var sessionInfo);

            if (rc == 0)
            {
                DestroyServer();
                throw new InvalidOperationException("Failed to start P2P server.");
            }

            return new P2PSessionInfo
            {
                ServerIP = sessionInfo.ServerIP ?? string.Empty,
                Port = sessionInfo.Port,
                ConnectionString = sessionInfo.ConnectionString ?? string.Empty,
                Password = sessionInfo.Password ?? string.Empty
            };
        }, cancellationToken);
    }

    /// <inheritdoc/>
    public Task<P2PTransferResult> SendProfileAsync(
        string username,
        string profilePath,
        ExportOptions exportOptions,
        CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(username);
        ArgumentNullException.ThrowIfNull(profilePath);
        ThrowIfDisposed();

        return Task.Run(() =>
        {
            cancellationToken.ThrowIfCancellationRequested();

            if (_serverHandle == IntPtr.Zero)
            {
                throw new InvalidOperationException("Server is not running.");
            }

            _progressCallbackRef = OnNativeProgress;

            int rc = P2PTransferNativeMethods.P2PServer_SendProfile(
                _serverHandle, username, profilePath,
                _progressCallbackRef, out var nativeResult);

            return MapResult(nativeResult, rc);
        }, cancellationToken);
    }

    /// <inheritdoc/>
    public Task<bool> ConnectAsync(
        string serverIP,
        ushort port,
        string password,
        CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(serverIP);
        ThrowIfDisposed();

        return Task.Run(() =>
        {
            cancellationToken.ThrowIfCancellationRequested();

            lock (_lock)
            {
                if (_clientHandle != IntPtr.Zero)
                {
                    throw new InvalidOperationException("Client is already connected.");
                }

                _clientHandle = P2PTransferNativeMethods.P2PClient_Create();
                if (_clientHandle == IntPtr.Zero)
                {
                    throw new InvalidOperationException("Failed to create P2P client.");
                }
            }

            int rc = P2PTransferNativeMethods.P2PClient_Connect(
                _clientHandle, serverIP, port, password);

            if (rc == 0)
            {
                DestroyClient();
                return false;
            }
            return true;
        }, cancellationToken);
    }

    /// <inheritdoc/>
    public Task<P2PTransferResult> ReceiveProfileAsync(
        string targetPath,
        CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(targetPath);
        ThrowIfDisposed();

        return Task.Run(() =>
        {
            cancellationToken.ThrowIfCancellationRequested();

            if (_clientHandle == IntPtr.Zero)
            {
                throw new InvalidOperationException("Client is not connected.");
            }

            _progressCallbackRef = OnNativeProgress;

            int rc = P2PTransferNativeMethods.P2PClient_ReceiveProfile(
                _clientHandle, targetPath,
                _progressCallbackRef, out var nativeResult);

            return MapResult(nativeResult, rc);
        }, cancellationToken);
    }

    /// <inheritdoc/>
    public void Stop()
    {
        DestroyServer();
        DestroyClient();
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        if (_disposed) return;
        _disposed = true;
        Stop();
    }

    private void OnNativeProgress(ref NativeP2PProgress progress)
    {
        long currentTicks = Stopwatch.GetTimestamp();
        long elapsedMs = (currentTicks - _lastProgressTicks) * 1000 / Stopwatch.Frequency;
        if (elapsedMs < ProgressThrottleMs && progress.PercentComplete < 100)
        {
            return;
        }
        _lastProgressTicks = currentTicks;

        var managed = new P2PTransferProgress
        {
            BytesSent = (long)progress.BytesSent,
            BytesReceived = (long)progress.BytesReceived,
            BytesTotal = (long)progress.BytesTotal,
            FilesTransferred = progress.FilesTransferred,
            FilesTotal = progress.FilesTotal,
            SpeedMBps = progress.SpeedMBps,
            CurrentFile = progress.CurrentFile ?? string.Empty,
            Status = progress.Status ?? string.Empty,
            PercentComplete = progress.PercentComplete,
            IsRunning = progress.IsRunning != 0
        };

        if (_syncContext is not null)
        {
            _syncContext.Post(_ => ProgressChanged?.Invoke(this, managed), null);
        }
        else
        {
            ProgressChanged?.Invoke(this, managed);
        }
    }

    private static P2PTransferResult MapResult(NativeP2PResult native, int rc)
    {
        return new P2PTransferResult
        {
            Success = rc != 0 && native.Success != 0,
            Message = native.Message ?? string.Empty,
            BytesTransferred = (long)native.BytesTransferred,
            FilesTransferred = native.FilesTransferred,
            ElapsedSeconds = native.ElapsedSeconds,
            AverageSpeedMBps = native.AverageSpeedMBps
        };
    }

    private void DestroyServer()
    {
        lock (_lock)
        {
            if (_serverHandle != IntPtr.Zero)
            {
                P2PTransferNativeMethods.P2PServer_Stop(_serverHandle);
                P2PTransferNativeMethods.P2PServer_Destroy(_serverHandle);
                _serverHandle = IntPtr.Zero;
            }
        }
    }

    private void DestroyClient()
    {
        lock (_lock)
        {
            if (_clientHandle != IntPtr.Zero)
            {
                P2PTransferNativeMethods.P2PClient_Disconnect(_clientHandle);
                P2PTransferNativeMethods.P2PClient_Destroy(_clientHandle);
                _clientHandle = IntPtr.Zero;
            }
        }
    }

    private void ThrowIfDisposed()
    {
        ObjectDisposedException.ThrowIf(_disposed, this);
    }
}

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
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using OpenWizz.Core;

namespace OpenWizz.UI.ViewModels;

/// <summary>
/// State of the P2P transfer workflow.
/// </summary>
public enum P2PState
{
    Idle,
    Listening,
    Connecting,
    Connected,
    Transferring,
    Complete,
    Error
}

/// <summary>
/// ViewModel for the PC-to-PC Transfer tool panel.
/// </summary>
public sealed partial class P2PTransferViewModel : ObservableObject, IDisposable
{
    private readonly IP2PTransferService _service;
    private CancellationTokenSource? _cts;

    [ObservableProperty]
    private P2PState _state = P2PState.Idle;

    [ObservableProperty]
    private P2PTransferMode _mode = P2PTransferMode.Send;

    [ObservableProperty]
    private bool _isBusy;

    [ObservableProperty]
    private string _statusText = "Ready";

    [ObservableProperty]
    private string _serverIP = string.Empty;

    [ObservableProperty]
    private ushort _port = 58888;

    [ObservableProperty]
    private string _password = string.Empty;

    [ObservableProperty]
    private string _connectionString = string.Empty;

    [ObservableProperty]
    private string _profileUsername = string.Empty;

    [ObservableProperty]
    private string _profilePath = string.Empty;

    [ObservableProperty]
    private string _targetPath = string.Empty;

    [ObservableProperty]
    private int _progressPercent;

    [ObservableProperty]
    private string _progressText = string.Empty;

    [ObservableProperty]
    private double _speedMBps;

    [ObservableProperty]
    private string _currentFile = string.Empty;

    public P2PTransferViewModel(IP2PTransferService service)
    {
        ArgumentNullException.ThrowIfNull(service);
        _service = service;
        _service.ProgressChanged += OnProgressChanged;
    }

    /// <summary>
    /// Start the P2P server (Send mode).
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanStartServer))]
    private async Task StartServerAsync()
    {
        try
        {
            IsBusy = true;
            State = P2PState.Listening;
            StatusText = "Starting server...";
            _cts = new CancellationTokenSource();

            var config = new P2PTransferConfig
            {
                Port = Port,
                Password = Password
            };

            var session = await _service.StartServerAsync(config, _cts.Token);

            ConnectionString = session.ConnectionString;
            ServerIP = session.ServerIP;
            Password = session.Password;
            State = P2PState.Connected;
            StatusText = $"Server ready at {session.ConnectionString}";
        }
        catch (OperationCanceledException)
        {
            State = P2PState.Idle;
            StatusText = "Server start cancelled.";
        }
        catch (Exception ex)
        {
            State = P2PState.Error;
            StatusText = $"Server error: {ex.Message}";
        }
        finally
        {
            IsBusy = false;
        }
    }

    /// <summary>
    /// Send profile from server (Send mode).
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanSend))]
    private async Task SendProfileAsync()
    {
        if (string.IsNullOrWhiteSpace(ProfileUsername) || string.IsNullOrWhiteSpace(ProfilePath)) return;

        try
        {
            IsBusy = true;
            State = P2PState.Transferring;
            StatusText = "Sending profile...";
            _cts = new CancellationTokenSource();

            var exportOptions = new ExportOptions
            {
                SourceUsername = ProfileUsername,
                DestinationPath = ProfilePath
            };

            var result = await _service.SendProfileAsync(
                ProfileUsername, ProfilePath, exportOptions, _cts.Token);

            State = result.Success ? P2PState.Complete : P2PState.Error;
            StatusText = result.Success
                ? $"Transfer complete: {result.FilesTransferred} files, {result.AverageSpeedMBps:F1} MB/s"
                : $"Transfer failed: {result.Message}";
        }
        catch (OperationCanceledException)
        {
            State = P2PState.Idle;
            StatusText = "Transfer cancelled.";
        }
        catch (Exception ex)
        {
            State = P2PState.Error;
            StatusText = $"Transfer error: {ex.Message}";
        }
        finally
        {
            IsBusy = false;
        }
    }

    /// <summary>
    /// Connect to remote server (Receive mode).
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanConnect))]
    private async Task ConnectAsync()
    {
        if (string.IsNullOrWhiteSpace(ServerIP)) return;

        try
        {
            IsBusy = true;
            State = P2PState.Connecting;
            StatusText = $"Connecting to {ServerIP}:{Port}...";
            _cts = new CancellationTokenSource();

            bool connected = await _service.ConnectAsync(ServerIP, Port, Password, _cts.Token);

            if (connected)
            {
                State = P2PState.Connected;
                StatusText = $"Connected to {ServerIP}:{Port}";
            }
            else
            {
                State = P2PState.Error;
                StatusText = "Connection failed. Check IP, port, and password.";
            }
        }
        catch (OperationCanceledException)
        {
            State = P2PState.Idle;
            StatusText = "Connection cancelled.";
        }
        catch (Exception ex)
        {
            State = P2PState.Error;
            StatusText = $"Connection error: {ex.Message}";
        }
        finally
        {
            IsBusy = false;
        }
    }

    /// <summary>
    /// Receive profile from server (Receive mode).
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanReceive))]
    private async Task ReceiveProfileAsync()
    {
        if (string.IsNullOrWhiteSpace(TargetPath)) return;

        try
        {
            IsBusy = true;
            State = P2PState.Transferring;
            StatusText = "Receiving profile...";
            _cts = new CancellationTokenSource();

            var result = await _service.ReceiveProfileAsync(TargetPath, _cts.Token);

            State = result.Success ? P2PState.Complete : P2PState.Error;
            StatusText = result.Success
                ? $"Received: {result.FilesTransferred} files, {result.AverageSpeedMBps:F1} MB/s"
                : $"Receive failed: {result.Message}";
        }
        catch (OperationCanceledException)
        {
            State = P2PState.Idle;
            StatusText = "Receive cancelled.";
        }
        catch (Exception ex)
        {
            State = P2PState.Error;
            StatusText = $"Receive error: {ex.Message}";
        }
        finally
        {
            IsBusy = false;
        }
    }

    /// <summary>
    /// Stop all P2P operations and reset state.
    /// </summary>
    [RelayCommand]
    private void Stop()
    {
        _cts?.Cancel();
        _service.Stop();
        State = P2PState.Idle;
        StatusText = "Stopped.";
        IsBusy = false;
    }

    public void Dispose()
    {
        _service.ProgressChanged -= OnProgressChanged;
        _cts?.Cancel();
        _cts?.Dispose();
    }

    private void OnProgressChanged(object? sender, P2PTransferProgress e)
    {
        ProgressPercent = e.PercentComplete;
        SpeedMBps = e.SpeedMBps;
        CurrentFile = e.CurrentFile;
        ProgressText = $"{e.PercentComplete}% — {e.SpeedMBps:F1} MB/s — {e.FilesTransferred}/{e.FilesTotal} files";
    }

    private bool CanStartServer() => !IsBusy && State == P2PState.Idle;
    private bool CanSend() => !IsBusy && _service.IsServerRunning;
    private bool CanConnect() => !IsBusy && State == P2PState.Idle;
    private bool CanReceive() => !IsBusy && _service.IsClientConnected;
}

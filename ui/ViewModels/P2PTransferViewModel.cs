// ============================================================================
// P2PTransferViewModel.cs - ViewModel implementation
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Services;
using System;
using System.Collections.ObjectModel;
using System.Threading.Tasks;

namespace OpenWizz.UI.ViewModels
{
    public partial class P2PTransferViewModel : ObservableObject
    {
        private readonly IAdvancedCoreApiService _coreApi;

        // Server mode
        [ObservableProperty]
        private bool _isServerMode = true;

        [ObservableProperty]
        private bool _isServerRunning;

        [ObservableProperty]
        private string _serverIP = string.Empty;

        [ObservableProperty]
        private int _serverPort = 58888;

        [ObservableProperty]
        private string _serverPassword = string.Empty;

        [ObservableProperty]
        private string _connectionString = string.Empty;

        // Client mode
        [ObservableProperty]
        private string _targetServerIP = string.Empty;

        [ObservableProperty]
        private int _targetServerPort = 58888;

        [ObservableProperty]
        private string _targetPassword = string.Empty;

        [ObservableProperty]
        private string _targetPath = string.Empty;

        [ObservableProperty]
        private bool _isConnected;

        // Transfer
        [ObservableProperty]
        private string _selectedProfile = string.Empty;

        [ObservableProperty]
        private string _profilePath = string.Empty;

        [ObservableProperty]
        private bool _isTransferring;

        [ObservableProperty]
        private int _progress;

        [ObservableProperty]
        private string _statusText = "Ready";

        [ObservableProperty]
        private string _speedText = string.Empty;

        [ObservableProperty]
        private string _transferredText = string.Empty;

        [ObservableProperty]
        private string _currentFile = string.Empty;

        public bool CanStartServer => !IsServerRunning && !IsTransferring;
        public bool CanStopServer => IsServerRunning;
        public bool CanConnect => !IsConnected && !string.IsNullOrEmpty(TargetServerIP) && !IsTransferring;
        public bool CanSend => IsServerRunning && !IsTransferring && !string.IsNullOrEmpty(ProfilePath);
        public bool CanReceive => IsConnected && !IsTransferring && !string.IsNullOrEmpty(TargetPath);

        public P2PTransferViewModel(IAdvancedCoreApiService coreApi)
        {
            _coreApi = coreApi;
            GeneratePassword();
        }

        [RelayCommand]
        private void GeneratePassword()
        {
            const string chars = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
            var random = new Random();
            ServerPassword = new string([.. Enumerable.Range(0, 6)
                .Select(_ => chars[random.Next(chars.Length)])]);
        }

        [RelayCommand(CanExecute = nameof(CanStartServer))]
        private async Task StartServerAsync()
        {
            try
            {
                StatusText = "Starting server...";
                
                var config = new P2PConfig
                {
                    Port = ServerPort,
                    Password = ServerPassword
                };

                var success = await Task.Run(() => _coreApi.StartP2PServer(config));

                if (success)
                {
                    IsServerRunning = true;
                    ConnectionString = _coreApi.GetServerConnectionString();
                    ServerIP = ConnectionString.Split(':')[0];
                    StatusText = $"Server running on {ConnectionString}";
                }
                else
                {
                    StatusText = "Failed to start server";
                }
            }
            catch (Exception ex)
            {
                StatusText = $"Error: {ex.Message}";
            }

            UpdateCanExecute();
        }

        [RelayCommand(CanExecute = nameof(CanStopServer))]
        private void StopServer()
        {
            _coreApi.StopP2PServer();
            IsServerRunning = false;
            ConnectionString = string.Empty;
            StatusText = "Server stopped";
            UpdateCanExecute();
        }

        [RelayCommand(CanExecute = nameof(CanConnect))]
        private async Task ConnectAsync()
        {
            try
            {
                StatusText = $"Connecting to {TargetServerIP}:{TargetServerPort}...";
                
                var success = await Task.Run(() => 
                    _coreApi.ConnectToP2PServer(TargetServerIP, TargetServerPort, TargetPassword));

                if (success)
                {
                    IsConnected = true;
                    StatusText = "Connected to server";
                }
                else
                {
                    StatusText = "Connection failed - check IP, port, and password";
                }
            }
            catch (Exception ex)
            {
                StatusText = $"Error: {ex.Message}";
            }

            UpdateCanExecute();
        }

        [RelayCommand]
        private void Disconnect()
        {
            _coreApi.DisconnectP2PServer();
            IsConnected = false;
            StatusText = "Disconnected";
            UpdateCanExecute();
        }

        [RelayCommand(CanExecute = nameof(CanSend))]
        private async Task SendProfileAsync()
        {
            try
            {
                IsTransferring = true;
                Progress = 0;
                StatusText = "Sending profile...";

                var progressReporter = new Progress<P2PProgress>(p =>
                {
                    Progress = p.PercentComplete;
                    SpeedText = p.FormattedSpeed;
                    TransferredText = p.FormattedProgress;
                    CurrentFile = p.CurrentFile;
                    StatusText = p.Status;
                });

                var result = await Task.Run(() => 
                    _coreApi.SendProfileP2P(SelectedProfile, ProfilePath, progressReporter));

                if (result.Success)
                {
                    StatusText = $"Transfer complete! {result.ErrorMessage}";
                    Progress = 100;
                }
                else
                {
                    StatusText = $"Transfer failed: {result.ErrorMessage}";
                }
            }
            catch (Exception ex)
            {
                StatusText = $"Error: {ex.Message}";
            }
            finally
            {
                IsTransferring = false;
                UpdateCanExecute();
            }
        }

        [RelayCommand(CanExecute = nameof(CanReceive))]
        private async Task ReceiveProfileAsync()
        {
            try
            {
                IsTransferring = true;
                Progress = 0;
                StatusText = "Receiving profile...";

                var progressReporter = new Progress<P2PProgress>(p =>
                {
                    Progress = p.PercentComplete;
                    SpeedText = p.FormattedSpeed;
                    TransferredText = p.FormattedProgress;
                    CurrentFile = p.CurrentFile;
                    StatusText = p.Status;
                });

                var result = await Task.Run(() => 
                    _coreApi.ReceiveProfileP2P(TargetPath, progressReporter));

                if (result.Success)
                {
                    StatusText = $"Receive complete! {result.ErrorMessage}";
                    Progress = 100;
                }
                else
                {
                    StatusText = $"Receive failed: {result.ErrorMessage}";
                }
            }
            catch (Exception ex)
            {
                StatusText = $"Error: {ex.Message}";
            }
            finally
            {
                IsTransferring = false;
                UpdateCanExecute();
            }
        }

        [RelayCommand]
        private void BrowseTargetPath()
        {
            // Use proper folder selection for P2P transfer destination
            var dialog = new Microsoft.Win32.SaveFileDialog
            {
                Title = "Select destination folder for received profile",
                FileName = "received_profile.wizz",
                Filter = ArchiveSettings.FileFilter,
                AddExtension = true
            };

            if (dialog.ShowDialog() == true)
            {
                var folder = System.IO.Path.GetDirectoryName(dialog.FileName);
                if (!string.IsNullOrEmpty(folder))
                {
                    TargetPath = folder;
                }
            }
        }

        private void UpdateCanExecute()
        {
            OnPropertyChanged(nameof(CanStartServer));
            OnPropertyChanged(nameof(CanStopServer));
            OnPropertyChanged(nameof(CanConnect));
            OnPropertyChanged(nameof(CanSend));
            OnPropertyChanged(nameof(CanReceive));
        }
    }
}

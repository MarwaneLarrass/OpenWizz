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

using Microsoft.Win32;
using OpenWizz.Core;
using OpenWizz.Core.Impl;

namespace OpenWizz.UI;

/// <summary>
/// MainWindow partial — event handlers for the Tools tab (4 modules).
/// </summary>
public partial class MainWindow
{
    // =====================================================================
    // Lazy-initialized service instances for the tool modules
    // =====================================================================

    private NetworkDriveService? _networkDriveService;
    private P2PTransferService? _p2pTransferService;
    private RegistryMigrationService? _registryMigrationService;
    private TranswizImportService? _transwizImportService;

    private NetworkDriveService NetworkDriveSvc =>
        _networkDriveService ??= new NetworkDriveService();

    private P2PTransferService P2PTransferSvc
    {
        get
        {
            if (_p2pTransferService is null)
            {
                _p2pTransferService = new P2PTransferService();
                _p2pTransferService.ProgressChanged += P2PTransfer_ProgressChanged;
            }
            return _p2pTransferService;
        }
    }

    private RegistryMigrationService RegistryMigrationSvc =>
        _registryMigrationService ??= new RegistryMigrationService();

    private TranswizImportService TranswizImportSvc =>
        _transwizImportService ??= new TranswizImportService(new MigrationEngine());

    // =====================================================================
    // Module 1: Network Drives
    // =====================================================================

    private async void NetDriveRefresh_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            NetDriveStatusText.Text = "Enumerating drives...";
            var drives = await NetworkDriveSvc.EnumerateSessionDrivesAsync();
            NetworkDrivesGrid.ItemsSource = drives;
            NetDriveStatusText.Text = $"{drives.Count} network drive(s) found.";
        }
        catch (Exception ex)
        {
            NetDriveStatusText.Text = $"Error: {ex.Message}";
        }
    }

    private async void NetDriveExport_Click(object sender, RoutedEventArgs e)
    {
        string folder = NetDriveFolderBox.Text.Trim();
        if (string.IsNullOrEmpty(folder))
        {
            NetDriveStatusText.Text = "Enter a destination folder.";
            return;
        }

        try
        {
            NetDriveStatusText.Text = "Exporting...";
            var options = new NetworkDriveExportOptions
            {
                DryRun = NetDriveDryRunCheck.IsChecked == true
            };
            var result = await NetworkDriveSvc.ExportDrivesAsync(folder, options);
            NetDriveStatusText.Text = result.Success
                ? $"Exported {result.DriveCount} drive(s) to {result.ExportFilePath}"
                : $"Export failed: {result.Message}";
        }
        catch (Exception ex)
        {
            NetDriveStatusText.Text = $"Export error: {ex.Message}";
        }
    }

    private async void NetDriveImport_Click(object sender, RoutedEventArgs e)
    {
        string folder = NetDriveFolderBox.Text.Trim();
        if (string.IsNullOrEmpty(folder))
        {
            NetDriveStatusText.Text = "Enter a source folder containing network_drives.json.";
            return;
        }

        try
        {
            NetDriveStatusText.Text = "Importing...";
            var options = new NetworkDriveImportOptions
            {
                DryRun = NetDriveDryRunCheck.IsChecked == true,
                SkipExisting = true
            };
            var result = await NetworkDriveSvc.ImportDrivesAsync(folder, options);
            NetDriveStatusText.Text = result.Success
                ? $"Import complete: {result.Message}"
                : $"Import failed: {result.Message}";
        }
        catch (Exception ex)
        {
            NetDriveStatusText.Text = $"Import error: {ex.Message}";
        }
    }

    // =====================================================================
    // Module 2: PC-to-PC Transfer
    // =====================================================================

    private void P2PMode_Changed(object sender, RoutedEventArgs e)
    {
        if (P2PSendPanel is null || P2PReceivePanel is null)
        {
            return;
        }

        bool isSend = P2PSendRadio.IsChecked == true;
        P2PSendPanel.Visibility = isSend ? Visibility.Visible : Visibility.Collapsed;
        P2PReceivePanel.Visibility = isSend ? Visibility.Collapsed : Visibility.Visible;
    }

    private async void P2PStartServer_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            P2PStatusText.Text = "Starting server...";
            P2PStartServerBtn.IsEnabled = false;

            ushort port = ushort.TryParse(P2PPortBox.Text, out var p) ? p : (ushort)58888;

            // Always generate a fresh random password so the client side knows what to enter
            string generatedPassword = GenerateP2PPassword();
            var config = new P2PTransferConfig { Port = port, Password = generatedPassword };

            var session = await P2PTransferSvc.StartServerAsync(config);

            // Prefer the password returned by the native layer; fall back to what we sent
            string displayPassword = string.IsNullOrEmpty(session.Password) ? generatedPassword : session.Password;
            P2PConnectionInfo.Text = $"Connection: {session.ConnectionString}   Password: {displayPassword}";
            P2PStatusText.Text = $"Server ready — waiting for client on {session.ServerIP}:{session.Port}";
            P2PSendProfileBtn.IsEnabled = true;
        }
        catch (Exception ex)
        {
            P2PStatusText.Text = $"Server error: {ex.Message}";
            P2PStartServerBtn.IsEnabled = true;
        }
    }

    /// <summary>
    /// Generates a cryptographically random 8-character uppercase alphanumeric password
    /// suitable for one-time P2P session authentication.
    /// </summary>
    private static string GenerateP2PPassword()
    {
        const string chars = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; // no 0/O/1/I to avoid confusion
        var bytes = System.Security.Cryptography.RandomNumberGenerator.GetBytes(8);
        return new string([.. bytes.Select(b => chars[b % chars.Length])]);
    }

    private async void P2PSendProfile_Click(object sender, RoutedEventArgs e)
    {
        string username = P2PProfileUsernameBox.Text.Trim();
        if (string.IsNullOrEmpty(username))
        {
            P2PStatusText.Text = "Enter a profile username.";
            return;
        }

        try
        {
            P2PStatusText.Text = "Sending profile...";
            P2PProgressPanel.Visibility = Visibility.Visible;

            string profilePath = System.IO.Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.UserProfile).Replace(
                    Environment.UserName, username));

            var exportOptions = new ExportOptions
            {
                SourceUsername = username,
                DestinationPath = profilePath
            };

            var result = await P2PTransferSvc.SendProfileAsync(username, profilePath, exportOptions);

            P2PStatusText.Text = result.Success
                ? $"Transfer complete: {result.FilesTransferred} files, {result.AverageSpeedMBps:F1} MB/s"
                : $"Transfer failed: {result.Message}";
        }
        catch (Exception ex)
        {
            P2PStatusText.Text = $"Send error: {ex.Message}";
        }
    }

    private async void P2PConnect_Click(object sender, RoutedEventArgs e)
    {
        string ip = P2PServerIPBox.Text.Trim();
        if (string.IsNullOrEmpty(ip))
        {
            P2PStatusText.Text = "Enter the server IP address.";
            return;
        }

        try
        {
            P2PStatusText.Text = $"Connecting to {ip}...";
            P2PConnectBtn.IsEnabled = false;

            ushort port = ushort.TryParse(P2PRecvPortBox.Text, out var p) ? p : (ushort)58888;
            string password = P2PPasswordBox.Password;

            bool connected = await P2PTransferSvc.ConnectAsync(ip, port, password);

            if (connected)
            {
                P2PStatusText.Text = $"Connected to {ip}:{port}";
                P2PReceiveBtn.IsEnabled = true;
            }
            else
            {
                P2PStatusText.Text = "Connection failed. Check IP, port, and password.";
                P2PConnectBtn.IsEnabled = true;
            }
        }
        catch (Exception ex)
        {
            P2PStatusText.Text = $"Connection error: {ex.Message}";
            P2PConnectBtn.IsEnabled = true;
        }
    }

    private async void P2PReceive_Click(object sender, RoutedEventArgs e)
    {
        string targetPath = P2PTargetPathBox.Text.Trim();
        if (string.IsNullOrEmpty(targetPath))
        {
            P2PStatusText.Text = "Enter a destination folder.";
            return;
        }

        try
        {
            P2PStatusText.Text = "Receiving profile...";
            P2PProgressPanel.Visibility = Visibility.Visible;

            var result = await P2PTransferSvc.ReceiveProfileAsync(targetPath);

            P2PStatusText.Text = result.Success
                ? $"Received: {result.FilesTransferred} files, {result.AverageSpeedMBps:F1} MB/s"
                : $"Receive failed: {result.Message}";
        }
        catch (Exception ex)
        {
            P2PStatusText.Text = $"Receive error: {ex.Message}";
        }
    }

    private void P2PTransfer_ProgressChanged(object? sender, P2PTransferProgress e)
    {
        Dispatcher.Invoke(() =>
        {
            P2PProgressBar.Value = e.PercentComplete;
            P2PProgressText.Text = $"{e.PercentComplete}% — {e.FilesTransferred}/{e.FilesTotal} files";
            P2PSpeedText.Text = $"{e.SpeedMBps:F1} MB/s";
        });
    }

    // =====================================================================
    // Module 3: Registry Migration & SID Translation
    // =====================================================================

    private async void RegMigrate_Click(object sender, RoutedEventArgs e)
    {
        string hivePath = RegHivePathBox.Text.Trim();
        string sourceSid = RegSourceSidBox.Text.Trim();
        string targetSid = RegTargetSidBox.Text.Trim();

        if (string.IsNullOrEmpty(hivePath) || string.IsNullOrEmpty(sourceSid) || string.IsNullOrEmpty(targetSid))
        {
            RegStatusText.Text = "NTUSER.DAT path, source SID, and target SID are required.";
            return;
        }

        try
        {
            RegMigrateBtn.IsEnabled = false;
            RegStatusText.Text = RegDryRunCheck.IsChecked == true
                ? "Running dry-run..." : "Migrating SIDs...";
            RegProgressBar.Value = 0;

            var options = new RegistryMigrationOptions
            {
                DryRun = RegDryRunCheck.IsChecked == true,
                IncludeAclUpdate = RegAclCheck.IsChecked == true,
                IncludeProfileListRegistration = RegProfileListCheck.IsChecked == true,
                AlignKnownFolders = RegAlignFoldersCheck.IsChecked == true,
                NewProfilePath = string.IsNullOrWhiteSpace(RegNewProfilePathBox.Text)
                    ? null : RegNewProfilePathBox.Text.Trim()
            };

            var progress = new Progress<RegistryMigrationProgress>(p =>
            {
                RegProgressBar.Value = p.PercentComplete;
                RegProgressPercent.Text = $"{p.PercentComplete}%";
                RegProgressText.Text = $"{p.KeysProcessed} keys — {p.CurrentKey}";
            });

            var result = await RegistryMigrationSvc.MigrateSidAsync(
                hivePath, sourceSid, targetSid, options, progress);

            RegProgressBar.Value = result.Success ? 100 : 0;
            RegStatusText.Text = result.Success
                ? $"Complete in {result.Duration.TotalSeconds:F1}s: " +
                  $"{result.Stats.ValuesReplaced} values replaced, " +
                  $"{result.Stats.BinaryValuesReplaced} binary, " +
                  $"{result.Stats.Errors} errors."
                : $"Failed: {result.Message}";
        }
        catch (Exception ex)
        {
            RegStatusText.Text = $"Migration error: {ex.Message}";
        }
        finally
        {
            RegMigrateBtn.IsEnabled = true;
        }
    }

    private async void RegVerify_Click(object sender, RoutedEventArgs e)
    {
        string hivePath = RegHivePathBox.Text.Trim();
        string profilePath = RegNewProfilePathBox.Text.Trim();

        if (string.IsNullOrEmpty(hivePath) || string.IsNullOrEmpty(profilePath))
        {
            RegStatusText.Text = "NTUSER.DAT path and new profile path are required for verification.";
            return;
        }

        try
        {
            RegStatusText.Text = "Verifying KnownFolders...";
            var results = await RegistryMigrationSvc.VerifyKnownFoldersAsync(profilePath, hivePath);
            int misaligned = results.Count(r => !r.IsAligned);

            RegStatusText.Text = misaligned == 0
                ? $"All {results.Count} KnownFolders are correctly aligned."
                : $"{misaligned} of {results.Count} KnownFolders are misaligned.";
        }
        catch (Exception ex)
        {
            RegStatusText.Text = $"Verification error: {ex.Message}";
        }
    }

    private async void RegCleanup_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            RegStatusText.Text = "Cleaning up orphaned mount...";
            bool cleaned = await RegistryMigrationSvc.CleanupOrphanedMountAsync();
            RegStatusText.Text = cleaned
                ? "Orphaned mount cleaned successfully."
                : "No orphaned mount found (or cleanup failed).";
        }
        catch (Exception ex)
        {
            RegStatusText.Text = $"Cleanup error: {ex.Message}";
        }
    }

    // =====================================================================
    // Module 4: Transwiz Compatibility
    // =====================================================================

    private void TranswizBrowse_Click(object sender, RoutedEventArgs e)
    {
        var dialog = new OpenFileDialog
        {
            Filter = "Transwiz archives (*.transwiz)|*.transwiz|All files (*.*)|*.*",
            Title = "Select Transwiz Archive"
        };

        if (dialog.ShowDialog(this) == true)
        {
            TranswizArchiveBox.Text = dialog.FileName;
        }
    }

    private async void TranswizValidate_Click(object sender, RoutedEventArgs e)
    {
        string archivePath = TranswizArchiveBox.Text.Trim();
        if (string.IsNullOrEmpty(archivePath))
        {
            TranswizStatusText.Text = "Select a .transwiz archive first.";
            return;
        }

        try
        {
            TranswizStatusText.Text = "Validating archive...";
            TranswizValidateBtn.IsEnabled = false;

            string? password = string.IsNullOrWhiteSpace(TranswizPasswordBox.Password)
                ? null : TranswizPasswordBox.Password;

            var info = await TranswizImportSvc.ValidateArchiveAsync(archivePath, password);

            if (info.IsValid)
            {
                TranswizInfoPanel.Visibility = Visibility.Visible;
                TranswizSourceUserText.Text = string.IsNullOrEmpty(info.SourceUsername)
                    ? "(unknown)" : info.SourceUsername;
                TranswizFormatText.Text = info.Format.ToString();
                TranswizRegistryText.Text = info.HasRegistryHive ? "Yes" : "No";
                TranswizImportBtn.IsEnabled = true;

                if (string.IsNullOrWhiteSpace(TranswizTargetUserBox.Text) &&
                    !string.IsNullOrEmpty(info.SourceUsername))
                {
                    TranswizTargetUserBox.Text = info.SourceUsername;
                }

                TranswizStatusText.Text = $"Valid archive — {info.Format}, " +
                    $"Files: {info.FileCount}, Size: {info.CompressedSize / 1024.0 / 1024.0:F1} MB";
            }
            else
            {
                TranswizInfoPanel.Visibility = Visibility.Collapsed;
                TranswizImportBtn.IsEnabled = false;
                TranswizStatusText.Text = $"Invalid: {info.ValidationMessage}";
            }
        }
        catch (Exception ex)
        {
            TranswizStatusText.Text = $"Validation error: {ex.Message}";
        }
        finally
        {
            TranswizValidateBtn.IsEnabled = true;
        }
    }

    private async void TranswizImport_Click(object sender, RoutedEventArgs e)
    {
        string archivePath = TranswizArchiveBox.Text.Trim();
        string targetUser = TranswizTargetUserBox.Text.Trim();

        if (string.IsNullOrEmpty(archivePath) || string.IsNullOrEmpty(targetUser))
        {
            TranswizStatusText.Text = "Archive path and target username are required.";
            return;
        }

        try
        {
            TranswizImportBtn.IsEnabled = false;
            TranswizStatusText.Text = "Importing Transwiz archive...";
            TranswizProgressBar.Value = 0;

            var options = new TranswizImportOptions
            {
                ArchivePath = archivePath,
                TargetUsername = targetUser,
                ArchivePassword = string.IsNullOrWhiteSpace(TranswizPasswordBox.Password)
                    ? null : TranswizPasswordBox.Password,
                RestoreRegistry = TranswizRegistryCheck.IsChecked == true,
                TranslateSids = TranswizSidCheck.IsChecked == true,
                MergeWithExisting = TranswizMergeCheck.IsChecked == true
            };

            var progress = new Progress<OperationProgress>(p =>
            {
                TranswizProgressBar.Value = p.PercentComplete;
                TranswizProgressText.Text = $"{p.PercentComplete}% — {p.Phase} — {p.CurrentItem}";
            });

            var result = await TranswizImportSvc.ImportAsync(options, progress);

            TranswizProgressBar.Value = result.Success ? 100 : 0;
            TranswizStatusText.Text = result.Success
                ? $"Import complete in {result.Duration.TotalSeconds:F1}s: {result.FilesExtracted} files."
                : $"Import failed: {result.Message}";
        }
        catch (Exception ex)
        {
            TranswizStatusText.Text = $"Import error: {ex.Message}";
        }
        finally
        {
            TranswizImportBtn.IsEnabled = true;
        }
    }
}

// ============================================================================
// DeadDiskRecovery.hpp - Dead Disk Profile Recovery Module
// OpenWizz Profile Migration Tool v2.3.0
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
// but WITHOUT ANY WARRANTY, without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
//
// This module allows recovery of user profiles from non-bootable Windows disks.
// It scans offline disks for Windows installations and extracts user data.
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <functional>
#include <cstdint>
#include <Windows.h>

namespace MigrationTool {

    // =========================================================================
    // Offline Disk Information Structures
    // =========================================================================

    /// <summary>
    /// Contains information about an available disk drive
    /// </summary>
    struct DiskInfo {
        std::wstring driveLetter;       // Drive letter (e.g., "D:")
        std::wstring volumeLabel;       // Volume label (e.g., "My Disk")
        std::wstring fileSystem;        // File system type (e.g., "NTFS")
        uint64_t totalSizeBytes = 0;    // Total disk size in bytes
        uint64_t freeSpaceBytes = 0;    // Available free space in bytes
        bool isRemovable = false;       // True if drive is removable (USB)
        bool hasWindowsInstall = false; // True if Windows installation detected
        std::wstring windowsVersion;    // Detected Windows version if available
    };

    /// <summary>
    /// Represents a user profile found on an offline disk
    /// </summary>
    struct OfflineProfile {
        std::wstring username;          // Username extracted from profile
        std::wstring sid;               // Security Identifier (SID)
        std::wstring profilePath;       // Full path on offline disk (e.g., "D:\Users\John")
        std::wstring originalPath;      // Original path (e.g., "C:\Users\John")
        uint64_t sizeBytes = 0;         // Profile size in bytes
        FILETIME lastLogon{};           // Last logon timestamp
        FILETIME lastModified{};        // Last modification timestamp
        bool isAccessible = true;       // True if profile can be accessed
        bool hasNtuserDat = false;      // True if NTUSER.DAT exists
        bool hasAppData = false;        // True if AppData folder exists
    };

    /// <summary>
    /// WiFi profile found on offline disk
    /// </summary>
    struct OfflineWiFiProfile {
        std::wstring ssid;              // Network SSID name
        std::wstring xmlPath;           // Path to XML profile file
        bool hasPassword = false;       // True if password is stored
    };

    /// <summary>
    /// Result of offline profile export operation
    /// </summary>
    struct OfflineExportResult {
        bool success = false;           // True if export succeeded
        std::wstring message;           // Status or error message
        std::wstring archivePath;       // Path to created archive
        uint64_t totalBytesExported = 0;// Total bytes exported
        int filesExported = 0;          // Number of files exported
        int profilesExported = 0;       // Number of profiles exported
    };

    // =========================================================================
    // Dead Disk Recovery Scanner Class
    // =========================================================================

    /// <summary>
    /// Main class for scanning and recovering profiles from offline Windows disks
    /// </summary>
    class DeadDiskRecoveryScanner {
    public:
        DeadDiskRecoveryScanner();
        ~DeadDiskRecoveryScanner() = default;

        // Disk detection methods
        std::vector<DiskInfo> ListAvailableDisks();
        bool ValidateWindowsInstallation(const std::wstring& diskRoot);
        DiskInfo GetDiskInfo(const std::wstring& driveLetter);

        // Profile scanning methods
        std::vector<OfflineProfile> ScanOfflineProfiles(const std::wstring& diskRoot);
        std::vector<OfflineProfile> ScanProfilesFromRegistry(const std::wstring& diskRoot);
        std::vector<OfflineProfile> ScanProfilesDirect(const std::wstring& diskRoot);

        // WiFi profile scanning
        std::vector<OfflineWiFiProfile> ScanOfflineWiFiProfiles(const std::wstring& diskRoot);

        // Export offline profile to archive
        OfflineExportResult ExportOfflineProfile(
            const OfflineProfile& profile,
            const std::wstring& destinationPath,
            bool includeRegistry = true,
            bool includeWiFi = true);

        // Batch export multiple profiles
        OfflineExportResult ExportMultipleProfiles(
            const std::vector<OfflineProfile>& profiles,
            const std::wstring& destinationFolder);

        // Progress callback for long operations
        using ProgressCallback = std::function<void(const std::wstring& status, int percent)>;
        void SetProgressCallback(ProgressCallback callback);

    private:
        ProgressCallback m_progressCallback;

        void ReportProgress(const std::wstring& status, int percent);

        // Registry helper methods
        bool LoadOfflineHive(const std::wstring& hivePath, const std::wstring& keyName);
        void UnloadOfflineHive(const std::wstring& keyName);
        std::wstring ConvertToOfflinePath(const std::wstring& originalPath, const std::wstring& diskRoot);
        std::wstring ExtractUsernameFromPath(const std::wstring& path);

        // File operation helpers
        uint64_t CalculateFolderSize(const std::wstring& path);
        bool CopyOfflineFiles(const std::wstring& source, const std::wstring& dest);
        bool CopyOfflineRegistry(const std::wstring& profilePath, const std::wstring& destPath);
        bool CopyOfflineWiFi(const std::wstring& diskRoot, const std::wstring& destPath);
    };

    // Backward compatibility alias
    using ForensicModeScanner = DeadDiskRecoveryScanner;

    // =========================================================================
    // P2P Transfer Components (Reserved for future implementation)
    // =========================================================================

    /// <summary>
    /// Configuration for peer-to-peer profile transfer
    /// </summary>
    struct P2PTransferConfig {
        std::wstring serverIP;          // Server IP address
        uint16_t port = 58888;          // Transfer port
        std::wstring password;          // Connection password
        bool useTLS = true;             // Enable TLS encryption
    };

    /// <summary>
    /// Progress information for P2P transfer
    /// </summary>
    struct P2PTransferProgress {
        uint64_t bytesSent = 0;         // Bytes transferred
        uint64_t bytesTotal = 0;        // Total bytes to transfer
        int filesTransferred = 0;       // Files completed
        int filesTotal = 0;             // Total files
        double speedMBps = 0;           // Transfer speed in MB/s
        std::wstring currentFile;       // Currently transferring file
        int percentComplete = 0;        // Overall percentage
    };

    // Forward declarations for future P2P implementation
    class P2PTransferServer;
    class P2PTransferClient;

} // namespace MigrationTool

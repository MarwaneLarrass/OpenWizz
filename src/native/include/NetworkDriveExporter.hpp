// ============================================================================
// NetworkDriveExporter.hpp - Network Drive Export/Import
// OpenWizz Profile Migration Tool
//
// Exports and restores persistent mapped network drives for user sessions.
// Uses Win32 WNet API (WNetEnumResource / WNetAddConnection2) — no shell-outs.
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
// along with this program.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

#pragma once

#include <string>
#include <vector>

namespace MigrationTool {

    // =========================================================================
    // Data Structures
    // =========================================================================

    /// <summary>
    /// Represents a single mapped network drive
    /// </summary>
    struct NetworkDriveInfo {
        wchar_t driveLetter;               // e.g. 'Z'
        std::wstring remotePath;           // e.g. \\server\share
        std::wstring providerName;         // e.g. Microsoft Windows Network
        bool isPersistent = false;         // Reconnect at logon
    };

    struct NetworkDriveExportResult {
        bool success = false;
        std::wstring message;
        int driveCount = 0;
        std::wstring exportFilePath;       // Path to the saved JSON file
    };

    struct NetworkDriveImportResult {
        bool success = false;
        std::wstring message;
        std::vector<std::wstring> restoredDrives;
        std::vector<std::wstring> failedDrives;
    };

    // =========================================================================
    // Options
    // =========================================================================

    struct NetworkDriveExportOptions {
        bool dryRun = false;
    };

    struct NetworkDriveImportOptions {
        bool dryRun = false;
        bool skipExisting = true;          // Skip drives already mapped
    };

    // =========================================================================
    // NetworkDriveExporter Class
    // =========================================================================

    class NetworkDriveExporter {
    public:
        /// <summary>
        /// Enumerates all mapped network drives for the current session
        /// </summary>
        std::vector<NetworkDriveInfo> EnumerateMappedDrives();

        /// <summary>
        /// Enumerates persistent network drives from a user's registry hive.
        /// Reads from HKEY_USERS\{sid}\Network (or HKCU\Network for current user).
        /// </summary>
        /// <param name="userSid">User SID (empty = current user via HKCU)</param>
        std::vector<NetworkDriveInfo> EnumeratePersistentDrives(
            const std::wstring& userSid = L"");

        /// <summary>
        /// Exports all network drives to a JSON file in the destination folder
        /// </summary>
        NetworkDriveExportResult ExportDrives(
            const std::wstring& destinationFolder,
            const std::wstring& userSid = L"",
            const NetworkDriveExportOptions& options = NetworkDriveExportOptions());

        /// <summary>
        /// Imports (restores) network drives from a JSON file
        /// </summary>
        NetworkDriveImportResult ImportDrives(
            const std::wstring& sourceFolder,
            const NetworkDriveImportOptions& options = NetworkDriveImportOptions());

    private:
        static constexpr const wchar_t* kDrivesFileName = L"network_drives.json";

        bool SaveDrivesToJson(
            const std::vector<NetworkDriveInfo>& drives,
            const std::wstring& filePath);

        bool LoadDrivesFromJson(
            const std::wstring& filePath,
            std::vector<NetworkDriveInfo>& drives);
    };

} // namespace MigrationTool

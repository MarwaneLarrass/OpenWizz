// ============================================================================
// SystemEssentials.hpp - System Essentials Export Module
// OpenWizz Profile Migration Tool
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
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <Windows.h>

namespace MigrationTool {

    // =========================================================================
    // Product Key Structures
    // =========================================================================

    struct ProductKey {
        std::wstring product;       // "Windows 11 Pro", "Microsoft Office 2021"
        std::wstring key;           // "XXXXX-XXXXX-XXXXX-XXXXX-XXXXX"
        std::wstring source;        // "Registry", "BIOS OEM", "WMI"
        std::wstring edition;       // "Pro", "Enterprise", etc.
        bool isValid = false;
    };

    // =========================================================================
    // Driver Info Structures
    // =========================================================================

    struct DriverInfo {
        std::wstring providerName;      // "Intel", "NVIDIA", "Realtek"
        std::wstring driverDescription; // "Intel(R) UHD Graphics 620"
        std::wstring className;         // "Display", "Net", "Audio"
        std::wstring version;           // "27.20.100.8476"
        std::wstring infFile;           // "oem12.inf"
        std::wstring deviceId;          // "PCI\VEN_8086..."
        bool isInbox = false;           // Windows built-in driver
    };

    // =========================================================================
    // Export Results
    // =========================================================================

    struct ProductKeyExportResult {
        bool success = false;
        std::wstring message;
        std::vector<ProductKey> keys;
        int windowsKeysFound = 0;
        int officeKeysFound = 0;
    };

    struct DriverExportResult {
        bool success = false;
        std::wstring message;
        std::wstring exportPath;
        int driversExported = 0;
        int inboxDriversSkipped = 0;
    };

    // =========================================================================
    // Product Key Extractor
    // =========================================================================

    class ProductKeyExtractor {
    public:
        ProductKeyExtractor();
        ~ProductKeyExtractor() = default;

        // Extract all product keys
        ProductKeyExportResult ExtractAllKeys();

        // Individual extractors
        ProductKey ExtractWindowsKey();
        ProductKey ExtractWindowsKeyFromBios();
        ProductKey ExtractWindowsKeyFromRegistry();
        std::vector<ProductKey> ExtractOfficeKeys();

        // Export to file
        bool ExportToXml(const std::vector<ProductKey>& keys, const std::wstring& outputFile);
        bool ExportToText(const std::vector<ProductKey>& keys, const std::wstring& outputFile);

    private:
        std::wstring DecodeProductKey(const BYTE* digitalProductId, size_t length, bool isWin8Plus);
        std::wstring DecodeProductKeyWin7(const BYTE* digitalProductId);
        std::wstring DecodeProductKeyWin8Plus(const BYTE* digitalProductId);
        std::wstring FormatProductKey(const std::wstring& rawKey);
        bool IsValidKey(const std::wstring& key);
    };

    // =========================================================================
    // Driver Exporter
    // =========================================================================

    class DriverExporter {
    public:
        DriverExporter();
        ~DriverExporter() = default;

        // List installed drivers
        std::vector<DriverInfo> ListInstalledDrivers();
        std::vector<DriverInfo> ListThirdPartyDrivers();

        // Export drivers
        DriverExportResult ExportDrivers(const std::wstring& outputFolder);
        DriverExportResult ExportDriversViaDAI(const std::wstring& outputFolder);

        // Driver info export
        bool ExportDriverListToXml(const std::vector<DriverInfo>& drivers, const std::wstring& outputFile);

    private:
        bool ExecuteDismCommand(const std::wstring& command, DWORD timeoutMs = 120000);
        bool IsInboxDriver(const std::wstring& providerName);
    };

    // =========================================================================
    // AppX Repair Manager
    // =========================================================================

    struct AppXInfo {
        std::wstring packageName;       // "Microsoft.WindowsCalculator"
        std::wstring packageFullName;   // Full name with version
        std::wstring installLocation;   // Installation path
        std::wstring version;
        bool isFramework = false;
        bool isRegistered = false;
    };

    struct AppXRepairResult {
        bool success = false;
        std::wstring message;
        int appsRepaired = 0;
        int appsFailed = 0;
        std::vector<std::wstring> repairedApps;
        std::vector<std::wstring> failedApps;
    };

    class AppXManager {
    public:
        AppXManager();
        ~AppXManager() = default;

        // List apps
        std::vector<AppXInfo> ListUserApps();
        std::vector<AppXInfo> ListBrokenApps();

        // Repair apps
        AppXRepairResult RepairAllApps();
        bool RepairApp(const std::wstring& packageName);
        bool ResetWindowsStore();

        // Generate repair script
        bool GenerateRepairScript(const std::wstring& outputFile);

    private:
        std::wstring ExecutePowerShell(const std::wstring& command);
        bool ReRegisterApp(const AppXInfo& app);
    };

    // =========================================================================
    // Unified System Essentials Export
    // =========================================================================

    struct SystemEssentialsOptions {
        bool exportProductKeys = true;
        bool exportDrivers = true;
        bool exportWiFiProfiles = true;  // Already implemented
        bool generateDriverInstallScript = true;
    };

    struct SystemEssentialsResult {
        bool success = false;
        std::wstring message;
        ProductKeyExportResult productKeyResult;
        DriverExportResult driverResult;
        int wifiProfilesExported = 0;
    };

    class SystemEssentials {
    public:
        SystemEssentials();
        ~SystemEssentials() = default;

        // Export all essentials
        SystemEssentialsResult ExportAll(
            const std::wstring& outputFolder,
            const SystemEssentialsOptions& options = SystemEssentialsOptions());

    private:
        ProductKeyExtractor m_keyExtractor;
        DriverExporter m_driverExporter;
    };

} // namespace MigrationTool

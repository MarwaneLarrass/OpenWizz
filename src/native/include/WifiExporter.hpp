// ============================================================================
// WifiExporter.hpp - WiFi Profile Export/Import
// OpenWizz Profile Migration Tool
//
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

#pragma once

#include <string>
#include <vector>
#include "Logging.hpp"

namespace MigrationTool {

    // =========================================================================
    // Result Structures
    // =========================================================================

    struct WifiExportResult {
        bool success = false;
        std::wstring message;
        std::vector<std::wstring> exportedFiles;
    };

    struct WifiImportResult {
        bool success = false;
        std::wstring message;
        std::vector<std::wstring> importedSsids;
    };

    // =========================================================================
    // Options
    // =========================================================================

    struct WifiExportOptions {
        bool includeKeysClear = false;  // Export passwords in clear text
        bool dryRun = false;            // Simulation mode
    };

    struct WifiImportOptions {
        bool dryRun = false;            // Simulation mode
    };

    // =========================================================================
    // WiFi Exporter Class
    // =========================================================================

    class WifiExporter {
    public:
        /// <summary>
        /// Exports all WiFi profiles to the specified folder
        /// </summary>
        WifiExportResult ExportAllProfiles(
            const std::wstring& destinationFolder,
            const WifiExportOptions& options = WifiExportOptions());

        /// <summary>
        /// Imports WiFi profiles from XML files in the specified folder
        /// </summary>
        WifiImportResult ImportProfilesFromFolder(
            const std::wstring& sourceFolder,
            const WifiImportOptions& options = WifiImportOptions());
    };

} // namespace MigrationTool

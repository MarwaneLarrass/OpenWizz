// ============================================================================
// WifiExporter.hpp - WiFi Profile Export/Import
// OpenWizz Profile Migration Tool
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
        static WifiExportResult ExportAllProfiles(
            const std::wstring& destinationFolder,
            const WifiExportOptions& options = WifiExportOptions());

        /// <summary>
        /// Imports WiFi profiles from XML files in the specified folder
        /// </summary>
        static WifiImportResult ImportProfilesFromFolder(
            const std::wstring& sourceFolder,
            const WifiImportOptions& options = WifiImportOptions());
    };

} // namespace MigrationTool
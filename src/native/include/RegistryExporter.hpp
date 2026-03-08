// ============================================================================
// RegistryExporter.hpp - Exporter implementation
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
// but WITHOUT ANY WARRANTY; without even the implied warranty of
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

/// <summary>
/// Advanced registry operations for profile migration
/// </summary>
class RegistryExporter {
public:
    /// <summary>
    /// Exports a registry branch to REG file format
    /// </summary>
    static bool ExportBranch(
        const std::wstring& keyPath,
        const std::wstring& outputFile);

    /// <summary>
    /// Exports entire HKCU hive (all branches)
    /// </summary>
    static bool ExportHKCU(
        const std::wstring& username,
        const std::wstring& outputFolder);

    /// <summary>
    /// Exports UsrClass.dat (local file associations and COM objects)
    /// </summary>
    static bool ExportUsrClassDat(
        const std::wstring& profilePath,
        const std::wstring& outputFolder);

    /// <summary>
    /// Imports REG file to registry
    /// </summary>
    static bool ImportRegFile(
        const std::wstring& regFile);

    /// <summary>
    /// Exports environment variables
    /// </summary>
    static bool ExportEnvironmentVariables(
        const std::wstring& outputFile);

    /// <summary>
    /// Exports file associations
    /// </summary>
    static bool ExportFileAssociations(
        const std::wstring& outputFile);

    /// <summary>
    /// Exports network drive mappings
    /// </summary>
    static bool ExportNetworkDrives(
        const std::wstring& outputFile);

    /// <summary>
    /// Exports printer connections
    /// </summary>
    static bool ExportPrinters(
        const std::wstring& outputFile);

private:
    static bool ExecuteRegCommand(const std::wstring& command);
    static std::vector<std::wstring> EnumerateSubKeys(HKEY hKey, const std::wstring& subKey);
    static std::wstring GetRegistryValue(HKEY hKey, const std::wstring& subKey, const std::wstring& valueName);
};

} // namespace MigrationTool

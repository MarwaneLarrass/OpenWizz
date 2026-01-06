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

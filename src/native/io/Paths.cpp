// ============================================================================
// Paths.cpp - OpenWizz component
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
#include "../include/Paths.hpp"
#include "../include/Common.hpp"
#include <windows.h>
#include <shlobj.h>
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <chrono>

namespace fs = std::filesystem;

// Linker avec Shell32 pour SHGetFolderPath
#pragma comment(lib, "Shell32.lib")

namespace MigrationTool {
    namespace OwPath {

        // =========================================================
        // Normalisation & Transformation
        // =========================================================

        std::wstring ToLongPath(const std::wstring& path) {
            if (path.length() < 2) return path;

            // Déjà long path ?
            if (path.substr(0, 4) == L"\\\\?\\") return path;

            // UNC ? \\Server\Share -> \\?\UNC\Server\Share
            if (path.substr(0, 2) == L"\\\\") {
                return L"\\\\?\\UNC\\" + path.substr(2);
            }

            // Local ? C:\ -> \\?\C:\...
            return L"\\\\?\\" + path;
        }

        std::wstring EnsureTrailingBackslash(const std::wstring& path) {
            if (path.empty()) return L"";
            if (path.back() != L'\\') return path + L"\\";
            return path;
        }

        std::wstring RemoveTrailingBackslash(const std::wstring& path) {
            if (path.empty()) return L"";
            if (path.length() > 3 && path.back() == L'\\') { // Ne pas retirer pour C:\...
                return path.substr(0, path.length() - 1);
            }
            return path;
        }

        // =========================================================
        // Construction de Chemins Métier
        // =========================================================

        std::wstring UserProfileRoot(const std::wstring& username, const std::wstring& drive) {
            std::filesystem::path root(drive);
            return (root / "Users" / username).wstring();
        }

        std::wstring UserBackupRoot(const std::wstring& backupRoot, const std::wstring& username) {
            // Format: BackupRoot\Username_YYYY-MM-DD_HHMMSS
            auto now = std::chrono::system_clock::now();
            auto in_time_t = std::chrono::system_clock::to_time_t(now);

            std::wstringstream ss;
            tm timeInfo;
            localtime_s(&timeInfo, &in_time_t);

            ss << username << L"_" << std::put_time(&timeInfo, L"%Y-%m-%d_%H%M%S");

            return (std::filesystem::path(backupRoot) / ss.str()).wstring();
        }

        std::wstring WifiConfigFolder(const std::wstring& backupRoot) {
            return (std::filesystem::path(backupRoot) / "Wifi_Config").wstring();
        }

        std::wstring FilesFolder(const std::wstring& backupRoot) {
            return (std::filesystem::path(backupRoot) / "Files").wstring();
        }

        std::wstring RegistryFolder(const std::wstring& backupRoot) {
            return (std::filesystem::path(backupRoot) / "Registry").wstring();
        }

        std::wstring MetadataFilePath(const std::wstring& backupRoot) {
            return (std::filesystem::path(backupRoot) / "metadata.json").wstring();
        }

        // =========================================================
        // Chemins Système
        // =========================================================

        std::wstring GetTempDirectory() {
            wchar_t path[MAX_PATH];
            GetTempPathW(MAX_PATH, path);
            return std::wstring(path);
        }

        std::wstring GetProgramDataDirectory() {
            wchar_t path[MAX_PATH];
            // CSIDL_COMMON_APPDATA = C:\ProgramData
            if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_COMMON_APPDATA, NULL, 0, path))) {
                return std::wstring(path);
            }
            return L"C:\\ProgramData"; // Fallback
        }

    } // namespace OwPath
} // namespace MigrationTool
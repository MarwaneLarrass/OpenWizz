// ============================================================================
// Config.hpp - OpenWizz component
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

namespace MigrationTool {

    // =========================================================
    // Configuration Structures
    // =========================================================

    struct OwLoggingConfig {
        std::wstring logFilePath;
        bool enableConsole = false;
        bool enableJson = false;
    };

    struct OwCompressionConfig {
        int level = 5;              // 0-9
        bool solidArchive = false;
        std::wstring defaultFormat; // "zip", "7z"
    };

    struct OwVssConfig {
        bool enabledByDefault = true;
        int snapshotTimeoutSeconds = 120;
    };

    struct OwCopyConfig {
        int maxRetries = 3;
        int retryDelayMs = 500;
        bool followJunctions = false;
        bool preserveAcl = true;
    };

    struct OwSecurityConfig {
        bool requireAdmin = true;
        bool autoEnablePrivileges = true;
    };

    struct OwConfig {
        OwLoggingConfig     logging;
        OwCompressionConfig compression;
        OwVssConfig         vss;
        OwCopyConfig        copy;
        OwSecurityConfig    security;
        std::wstring        backupRootPath;
    };

    // =========================================================
    // Config Manager API
    // =========================================================

    namespace OwConfigManager {

        // Initialize config (load file or default)
        // Returns true if a file was found and loaded, false if default used
        bool Initialize(const std::wstring& configPath);

        // Global read-only access
        const OwConfig& Get();

        // Load default values (Hardcoded fallback)
        OwConfig LoadDefault();

        // Save current config to file (to generate a template)
        bool SaveToFile(const std::wstring& path, const OwConfig& cfg);
    }
}
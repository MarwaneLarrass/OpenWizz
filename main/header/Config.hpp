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
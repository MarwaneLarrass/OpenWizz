#pragma once

#include <string>
#include <vector>

namespace MigrationTool {

    // =========================================================
    // Configuration Structures
    // =========================================================

    struct OwLoggingConfig {
        std::wstring logFilePath;
        bool enableConsole;
        bool enableJson;
    };

    struct OwCompressionConfig {
        int level;                  // 0-9
        bool solidArchive;
        std::wstring defaultFormat; // "zip", "7z"
    };

    struct OwVssConfig {
        bool enabledByDefault;
        int snapshotTimeoutSeconds;
    };

    struct OwCopyConfig {
        int maxRetries;
        int retryDelayMs;
        bool followJunctions;
        bool preserveAcl;
    };

    struct OwSecurityConfig {
        bool requireAdmin;
        bool autoEnablePrivileges;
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
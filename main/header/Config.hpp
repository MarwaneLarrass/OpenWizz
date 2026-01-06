#pragma once

#include <string>
#include <vector>

namespace MigrationTool {

    // =========================================================
    // Structures de Configuration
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

        // Initialise la config (charge fichier ou défaut)
        // Retourne true si un fichier a été trouvé et chargé, false si défaut utilisé
        bool Initialize(const std::wstring& configPath);

        // Accès global en lecture seule
        const OwConfig& Get();

        // Charge les valeurs par défaut (Hardcoded fallback)
        OwConfig LoadDefault();

        // Sauvegarde la config actuelle dans un fichier (pour générer un template)
        bool SaveToFile(const std::wstring& path, const OwConfig& cfg);
    }
}
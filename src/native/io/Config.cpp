// ============================================================================
// Config.cpp - OpenWizz component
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
#include <filesystem>
#include "../include/Config.hpp"
#include "../include/StringUtils.hpp"
#include <fstream>
#include <sstream>
#include <iostream>
#include <algorithm>

namespace fs = std::filesystem;

namespace MigrationTool {
    namespace OwConfigManager {

        // =========================================================
        // État Global
        // =========================================================
        static OwConfig g_globalConfig;
        static bool g_initialized = false;

        // =========================================================
        // Mini Parser JSON (Dependency-Free)
        // =========================================================
        // Note: Ce parser est "naïf". Il cherche "key": value.
        // Il ne gère pas les tableaux complexes ou les échappements avancés,
        // mais suffit pour un fichier de config plat/imbriqué simple.

        std::string CleanJsonString(std::string s) {
            // Enlève espaces, newlines, guillemets, virgules de fin
            s.erase(remove_if(s.begin(), s.end(), isspace), s.end());
            if (!s.empty() && s.back() == ',') s.pop_back();
            if (s.size() >= 2 && s.front() == '"' && s.back() == '"') {
                return s.substr(1, s.size() - 2);
            }
            return s;
        }

        // Trouve une valeur dans un bloc JSON donné
        // content: tout le json
        // section: "logging" (si vide, cherche à la racine)
        // key: "enableConsole"
        std::string ExtractValue(const std::string& content, const std::string& section, const std::string& key) {
            std::string searchScope = content;

            // 1. Si une section est demandée, on isole le bloc entre { } après "section":
            if (!section.empty()) {
                size_t secPos = content.find("\"" + section + "\"");
                if (secPos == std::string::npos) return "";

                size_t braceStart = content.find("{", secPos);
                if (braceStart == std::string::npos) return "";

                // Trouver la brace fermante correspondante (comptage basique)
                size_t braceEnd = std::string::npos;
                int depth = 0;
                for (size_t i = braceStart; i < content.size(); i++) {
                    if (content[i] == '{') depth++;
                    else if (content[i] == '}') {
                        depth--;
                        if (depth == 0) {
                            braceEnd = i;
                            break;
                        }
                    }
                }
                if (braceEnd != std::string::npos) {
                    searchScope = content.substr(braceStart, braceEnd - braceStart + 1);
                }
            }

            // 2. Chercher la clé "key":
            size_t keyPos = searchScope.find("\"" + key + "\"");
            if (keyPos == std::string::npos) return "";

            size_t colonPos = searchScope.find(":", keyPos);
            if (colonPos == std::string::npos) return "";

            // 3. Extraire la valeur jusqu'à la virgule ou fin de ligne/bloc
            size_t valEnd = searchScope.find_first_of(",}", colonPos);
            if (valEnd == std::string::npos) valEnd = searchScope.size();

            return CleanJsonString(searchScope.substr(colonPos + 1, valEnd - colonPos - 1));
        }

        bool ParseBool(const std::string& raw) {
            return (raw == "true");
        }

        int ParseInt(const std::string& raw) {
            try { return std::stoi(raw); }
            catch (...) { return 0; }
        }

        // =========================================================
        // Implémentation API
        // =========================================================

        OwConfig LoadDefault() {
            OwConfig c;

            // Chemins
            // Par défaut: D:\Backups (ou dossier courant si D: n'existe pas)
            c.backupRootPath = L"D:\\OpenWizBackups";

            // Logging
            c.logging.logFilePath = L"C:\\ProgramData\\OpenWiz\\logs\\migration.log";
            c.logging.enableConsole = true;
            c.logging.enableJson = false;

            // Compression
            c.compression.level = 5; // Moyen
            c.compression.solidArchive = false;
            c.compression.defaultFormat = L"zip";

            // VSS
            c.vss.enabledByDefault = true;
            c.vss.snapshotTimeoutSeconds = 60;

            // Copy
            c.copy.maxRetries = 3;
            c.copy.retryDelayMs = 500;
            c.copy.followJunctions = false;
            c.copy.preserveAcl = true;

            // Security
            c.security.requireAdmin = true;
            c.security.autoEnablePrivileges = true;

            return c;
        }

        bool Initialize(const std::wstring& configPath) {
            if (g_initialized) return true;

            // Charger défauts d'abord
            g_globalConfig = LoadDefault();
            bool loadedFromFile = false;

            if (fs::exists(configPath)) {
                try {
                    std::ifstream file(configPath);
                    if (file.is_open()) {
                        std::stringstream buffer;
                        buffer << file.rdbuf();
                        std::string jsonContent = buffer.str();

                        // Parsing manuel section par section

                        // Root
                        std::string rootPath = ExtractValue(jsonContent, "", "backupRootPath");
                        if (!rootPath.empty()) g_globalConfig.backupRootPath = StringUtils::Utf8ToWString(rootPath);

                        // Logging
                        std::string logPath = ExtractValue(jsonContent, "logging", "logFilePath");
                        if (!logPath.empty()) g_globalConfig.logging.logFilePath = StringUtils::Utf8ToWString(logPath);

                        std::string console = ExtractValue(jsonContent, "logging", "enableConsole");
                        if (!console.empty()) g_globalConfig.logging.enableConsole = ParseBool(console);

                        std::string jsonLog = ExtractValue(jsonContent, "logging", "enableJson");
                        if (!jsonLog.empty()) g_globalConfig.logging.enableJson = ParseBool(jsonLog);

                        // Compression
                        std::string level = ExtractValue(jsonContent, "compression", "level");
                        if (!level.empty()) g_globalConfig.compression.level = ParseInt(level);

                        std::string fmt = ExtractValue(jsonContent, "compression", "defaultFormat");
                        if (!fmt.empty()) g_globalConfig.compression.defaultFormat = StringUtils::Utf8ToWString(fmt);

                        // VSS
                        std::string vssEn = ExtractValue(jsonContent, "vss", "enabledByDefault");
                        if (!vssEn.empty()) g_globalConfig.vss.enabledByDefault = ParseBool(vssEn);

                        // Copy
                        std::string retries = ExtractValue(jsonContent, "copy", "maxRetries");
                        if (!retries.empty()) g_globalConfig.copy.maxRetries = ParseInt(retries);

                        loadedFromFile = true;
                    }
                }
                catch (...) {
                    // Echec silencieux, on garde les défauts
                    // On pourrait logger ici si le logger était init... mais c'est l'œuf et la poule
                }
            }
            else {
                // Optionnel : Générer le fichier par défaut s'il n'existe pas
                // SaveToFile(configPath, g_globalConfig);
            }

            g_initialized = true;
            return loadedFromFile;
        }

        const OwConfig& Get() {
            if (!g_initialized) {
                // Fallback d'urgence si Get() appelé avant Initialize
                static OwConfig fallback = LoadDefault();
                return fallback;
            }
            return g_globalConfig;
        }

        bool SaveToFile(const std::wstring& path, const OwConfig& cfg) {
            // Génération d'un JSON propre (Template)
            try {
                std::ofstream file(path);
                if (!file.is_open()) return false;

                file << "{\n";
                file << "  \"logging\": {\n";
                file << "    \"logFilePath\": \"" << StringUtils::WStringToUtf8(cfg.logging.logFilePath) << "\",\n";
                file << "    \"enableConsole\": " << (cfg.logging.enableConsole ? "true" : "false") << ",\n";
                file << "    \"enableJson\": " << (cfg.logging.enableJson ? "true" : "false") << "\n";
                file << "  },\n";
                file << "  \"compression\": {\n";
                file << "    \"level\": " << cfg.compression.level << ",\n";
                file << "    \"defaultFormat\": \"" << StringUtils::WStringToUtf8(cfg.compression.defaultFormat) << "\"\n";
                file << "  },\n";
                file << "  \"vss\": {\n";
                file << "    \"enabledByDefault\": " << (cfg.vss.enabledByDefault ? "true" : "false") << "\n";
                file << "  },\n";
                file << "  \"copy\": {\n";
                file << "    \"maxRetries\": " << cfg.copy.maxRetries << "\n";
                file << "  },\n";
                file << "  \"backupRootPath\": \"" << StringUtils::WStringToUtf8(cfg.backupRootPath) << "\"\n";
                file << "}\n";
                return true;
            }
            catch (...) {
                return false;
            }
        }

    } // namespace OwConfigManager
} // namespace MigrationTool} // namespace MigrationTool
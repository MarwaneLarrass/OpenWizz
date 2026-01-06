// ============================================================================
// WifiExporter.hpp
// Module d'import/export de profils Wi-Fi
//
// Responsabilités:
// - Export des profils Wi-Fi configurés
// - Import de profils Wi-Fi depuis des fichiers XML
// - Gestion des clés de sécurité (optionnel)
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include <string>
#include <vector>

namespace MigrationTool {

    // =========================================================================
    // Structures de Résultats
    // =========================================================================

    /// <summary>
    /// Résultat de l'opération d'export Wi-Fi
    /// </summary>
    struct WifiExportResult {
        bool success;                          // Succès de l'opération
        std::vector<std::wstring> exportedFiles; // Chemins des fichiers exportés
        std::wstring message;                  // Message de retour
    };

    /// <summary>
    /// Résultat de l'opération d'import Wi-Fi
    /// </summary>
    struct WifiImportResult {
        bool success;                          // Succès de l'opération
        std::vector<std::wstring> importedSsids; // Liste des SSID importés
        std::wstring message;                  // Message de retour
    };

    // =========================================================================
    // Options de Configuration
    // =========================================================================

    /// <summary>
    /// Options pour l'export de profils Wi-Fi
    /// </summary>
    struct WifiExportOptions {
        bool includeKeysClear;  // Exporter les clés en clair (sécurité réduite)
        bool dryRun;            // Mode simulation

        // Constructeur par défaut
        WifiExportOptions()
            : includeKeysClear(false),
              dryRun(false) {
        }
    };

    /// <summary>
    /// Options pour l'import de profils Wi-Fi
    /// </summary>
    struct WifiImportOptions {
        bool dryRun;            // Mode simulation

        // Constructeur par défaut
        WifiImportOptions()
            : dryRun(false) {
        }
    };

    // =========================================================================
    // Classe WifiExporter
    // =========================================================================

    class WifiExporter {
    public:
        WifiExporter() = default;
        ~WifiExporter() = default;

        // Non-copiable
        WifiExporter(const WifiExporter&) = delete;
        WifiExporter& operator=(const WifiExporter&) = delete;

        /// <summary>
        /// Exporte tous les profils Wi-Fi configurés
        /// </summary>
        /// <param name="destinationFolder">Dossier de destination pour les fichiers XML</param>
        /// <param name="options">Options d'export</param>
        /// <returns>Résultat de l'opération</returns>
        WifiExportResult ExportAllProfiles(
            const std::wstring& destinationFolder,
            const WifiExportOptions& options);

        /// <summary>
        /// Importe des profils Wi-Fi depuis un dossier contenant des fichiers XML
        /// </summary>
        /// <param name="sourceFolder">Dossier source contenant les profils XML</param>
        /// <param name="options">Options d'import</param>
        /// <returns>Résultat de l'opération</returns>
        WifiImportResult ImportProfilesFromFolder(
            const std::wstring& sourceFolder,
            const WifiImportOptions& options);
    };

} // namespace MigrationTool
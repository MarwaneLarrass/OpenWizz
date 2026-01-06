// ============================================================================
// RegistryEngine.hpp
// Moteur de correction de chemins dans la registre Windows
//
// Responsabilités:
// - Chargement des ruches NTUSER.DAT
// - Correction récursive des chemins utilisateur
// - Support du mode dry-run
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include <string>
#include <windows.h>

namespace MigrationTool {

    // =========================================================================
    // Structures
    // =========================================================================

    /// <summary>
    /// Statistiques de l'opération de correction
    /// </summary>
    struct RegistryFixupStats {
        uint64_t keysVisited = 0;      // Nombre de clés visitées
        uint64_t valuesScanned = 0;    // Nombre de valeurs scannées
        uint64_t valuesModified = 0;   // Nombre de valeurs modifiées
        uint64_t errors = 0;           // Nombre d'erreurs rencontrées
    };

    // =========================================================================
    // Classe RegistryEngine
    // =========================================================================

    /// <summary>
    /// Moteur de correction des chemins dans la registre Windows
    /// </summary>
    class RegistryEngine {
    public:
        RegistryEngine();
        ~RegistryEngine();

        // Non-copiable
        RegistryEngine(const RegistryEngine&) = delete;
        RegistryEngine& operator=(const RegistryEngine&) = delete;

        /// <summary>
        /// Active le mode simulation (dry-run)
        /// </summary>
        /// <param name="enabled">true pour activer, false pour désactiver</param>
        void SetDryRun(bool enabled);

        /// <summary>
        /// Exécute la correction des chemins utilisateur dans NTUSER.DAT
        /// </summary>
        /// <param name="profileDir">Dossier du profil utilisateur (contenant NTUSER.DAT)</param>
        /// <param name="oldUsername">Ancien nom d'utilisateur</param>
        /// <param name="newUsername">Nouveau nom d'utilisateur</param>
        /// <returns>true si succès, false en cas d'erreur</returns>
        bool PerformFixup(
            const std::wstring& profileDir,
            const std::wstring& oldUsername,
            const std::wstring& newUsername);

        /// <summary>
        /// Retourne les statistiques de la dernière opération
        /// </summary>
        /// <returns>Structure de statistiques</returns>
        const RegistryFixupStats& GetStats() const { return m_stats; }

    private:
        bool m_dryRun = false;
        std::wstring m_tempMountName;
        RegistryFixupStats m_stats;

        // Helpers privés
        void EnablePrivileges();
        std::wstring BuildProfilePath(const std::wstring& username);
        std::wstring ToLower(const std::wstring& str);
        std::wstring ReplaceAll(std::wstring str, const std::wstring& from, const std::wstring& to);
        void FixRegistryPathsRecursive(HKEY hKey, const std::wstring& oldPath, const std::wstring& newPath);

        // Logging
        static void LogInfo(const std::wstring& msg);
        static void LogVerbose(const std::wstring& msg);
        static void LogError(const std::wstring& msg);
    };

} // namespace MigrationTool
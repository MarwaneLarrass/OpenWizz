// ============================================================================
// Paths.hpp (OPTIMISÉ)
// Gestion des chemins du projet - Wrappers inutiles supprimés
//
// Changements:
// - Suppression de Exists(), IsDirectory(), IsFile() (utiliser std::filesystem directement)
// - Suppression de Normalize() (utiliser fs::path().make_preferred())
// - Suppression de StripQuotes(), GetCurrentDirectoryW(), UserHivePath(), IsValidPathString()
// - Conservation des APIs de construction de chemins métier
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include <string>

namespace MigrationTool {
    namespace OwPath {

        // Constantes
        constexpr size_t MAX_PATH_LEN = 32767; // Support Long Paths

        // =========================================================
        // Normalisation & Transformation
        // =========================================================

        /// <summary>
        /// Ajoute le préfixe \\?\ si nécessaire pour les chemins longs
        /// Alternative: utiliser OwCommon::EnsureLongPath()
        /// </summary>
        std::wstring ToLongPath(const std::wstring& path);

        /// <summary>
        /// S'assure que le chemin se termine par un backslash (sauf pour C:\)
        /// </summary>
        std::wstring EnsureTrailingBackslash(const std::wstring& path);

        /// <summary>
        /// Supprime le backslash terminal (sauf pour C:\)
        /// </summary>
        std::wstring RemoveTrailingBackslash(const std::wstring& path);

        // =========================================================
        // Construction de Chemins Métier (Factory)
        // =========================================================

        /// <summary>
        /// Construit le chemin racine du profil utilisateur
        /// </summary>
        std::wstring UserProfileRoot(const std::wstring& username, const std::wstring& drive = L"C:");

        /// <summary>
        /// Génère un dossier daté pour backup : D:\Backup\Bob_2025-12-30_140000
        /// </summary>
        std::wstring UserBackupRoot(const std::wstring& backupRoot, const std::wstring& username);

        /// <summary>
        /// Sous-dossiers spécifiques du backup
        /// </summary>
        std::wstring WifiConfigFolder(const std::wstring& backupRoot);
        std::wstring FilesFolder(const std::wstring& backupRoot);
        std::wstring RegistryFolder(const std::wstring& backupRoot);
        std::wstring MetadataFilePath(const std::wstring& backupRoot);

        // =========================================================
        // Chemins Système
        // =========================================================

        std::wstring GetTempDirectory();
        std::wstring GetProgramDataDirectory();

    } // namespace OwPath
} // namespace MigrationTool
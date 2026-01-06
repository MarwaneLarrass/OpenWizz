// ============================================================================
// ValidationUtils.hpp
// Utilities for input validation and path sanitization
//
// Rôle:
// - Validation des chemins Windows
// - Vérification des permissions d'accès
// - Sanitisation des noms de fichiers
// - Validation des profils utilisateur
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <optional>

namespace MigrationTool {
    namespace ValidationUtils {

        // =========================================================================
        // Validation de Chemins
        // =========================================================================

        /// <summary>
        /// Vérifie si un chemin est valide selon les règles Windows
        /// </summary>
        bool IsValidPath(const std::wstring& path);

        /// <summary>
        /// Vérifie si un chemin est accessible (read/write)
        /// </summary>
        bool IsPathAccessible(const std::wstring& path, bool requireWrite = false);

        /// <summary>
        /// Vérifie si un chemin est un dossier existant
        /// </summary>
        bool IsValidDirectory(const std::wstring& path);

        /// <summary>
        /// Vérifie si un chemin est un fichier existant
        /// </summary>
        bool IsValidFile(const std::wstring& path);

        /// <summary>
        /// Normalise un chemin (supprime les guillemets, uniformise les séparateurs)
        /// </summary>
        std::wstring NormalizePath(const std::wstring& path);

        // =========================================================================
        // Validation de Noms
        // =========================================================================

        /// <summary>
        /// Vérifie si un nom de fichier est valide (pas de caractères interdits)
        /// </summary>
        bool IsValidFileName(const std::wstring& name);

        /// <summary>
        /// Vérifie si un nom d'utilisateur existe sur le système
        /// </summary>
        bool IsValidUsername(const std::wstring& username);

        /// <summary>
        /// Obtient une liste des utilisateurs locaux du système
        /// </summary>
        std::vector<std::wstring> GetLocalUsers();

        // =========================================================================
        // Validation de Contenu
        // =========================================================================

        /// <summary>
        /// Vérifie si un fichier ZIP/7z est valide
        /// </summary>
        bool IsValidArchive(const std::wstring& filePath);

        /// <summary>
        /// Vérifie si une archive contient les fichiers requis pour import
        /// </summary>
        bool IsValidBackupArchive(const std::wstring& filePath);

        /// <summary>
        /// Obtient des informations sur un archive
        /// </summary>
        struct ArchiveInfo {
            uint64_t uncompressedSize = 0;
            uint64_t compressedSize = 0;
            int fileCount = 0;
            std::wstring format;  // "zip", "7z", etc
        };

        std::optional<ArchiveInfo> GetArchiveInfo(const std::wstring& filePath);

        // =========================================================================
        // Validation Système
        // =========================================================================

        /// <summary>
        /// Vérifie si l'espace disque disponible est suffisant
        /// </summary>
        bool HasSufficientDiskSpace(const std::wstring& drivePath, uint64_t requiredBytes);

        /// <summary>
        /// Obtient l'espace disque disponible (en bytes)
        /// </summary>
        std::optional<uint64_t> GetAvailableDiskSpace(const std::wstring& drivePath);

    } // namespace ValidationUtils
} // namespace MigrationTool

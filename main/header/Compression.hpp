// ============================================================================
// Compression.hpp
// Module de compression/décompression pour MigrationTool
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <cstdint>

namespace MigrationTool {

    // =========================================================================
    // Énumérations
    // =========================================================================

    /// <summary>
    /// Format d'archive supporté
    /// </summary>
    enum class OwCompressionFormat {
        Zip,        // Format ZIP (via tar.exe)
        SevenZip,   // Format 7-Zip (extensible)
        TarGz       // Format TAR.GZ
    };

    // =========================================================================
    // Structures
    // =========================================================================

    /// <summary>
    /// Résultat d'une opération de compression/décompression
    /// </summary>
    struct CompressionResult {
        bool success;               // Succès de l'opération
        uint64_t inputBytes;        // Bytes d'entrée (avant compression)
        uint64_t outputBytes;       // Bytes de sortie (après compression)
        std::wstring message;       // Message détaillé
    };

    /// <summary>
    /// Options de compression
    /// </summary>
    struct CompressionOptions {
        OwCompressionFormat format;  // Format d'archive
        int level;                   // Niveau de compression (0-9)
        bool solidArchive;           // Archive solide (7-Zip)
        bool verbose;                // Mode verbeux
        bool dryRun;                 // Mode simulation
        std::wstring password;       // Password for archive encryption (empty = no password)

        // Constructeur par défaut
        CompressionOptions()
            : format(OwCompressionFormat::Zip),
              level(6),
              solidArchive(false),
              verbose(false),
              dryRun(false),
              password(L"") {
        }
    };

    // =========================================================================
    // Fonctions publiques
    // =========================================================================

    /// <summary>
    /// Crée une archive à partir d'une liste de chemins sources
    /// </summary>
    /// <param name="sourcePaths">Liste des chemins sources (fichiers/dossiers)</param>
    /// <param name="archivePath">Chemin de destination de l'archive</param>
    /// <param name="options">Options de compression</param>
    /// <returns>Résultat de l'opération</returns>
    CompressionResult CreateArchive(
        const std::vector<std::wstring>& sourcePaths,
        const std::wstring& archivePath,
        const CompressionOptions& options);

    /// <summary>
    /// Extrait une archive vers un dossier de destination
    /// </summary>
    /// <param name="archivePath">Chemin de l'archive à extraire</param>
    /// <param name="destinationFolder">Dossier de destination</param>
    /// <param name="options">Options d'extraction</param>
    /// <returns>Résultat de l'opération</returns>
    CompressionResult ExtractArchive(
        const std::wstring& archivePath,
        const std::wstring& destinationFolder,
        const CompressionOptions& options);

} // namespace MigrationTool
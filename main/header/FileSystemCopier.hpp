// ============================================================================
// FileSystemCopier.hpp
// Module de copie robuste de fichiers/répertoires avec VSS
//
// Responsabilités:
// - Copie d'arborescences complètes
// - Gestion des fichiers verrouillés via VSS
// - Fallback Robocopy en dernier recours
// - Support des chemins longs (> 260 caractères)
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include <string>
#include <cstdint>
#include <functional>
#include <mutex>
#include <windows.h>

namespace MigrationTool {

    // Forward declarations
    class VssHelper;

    // =========================================================================
    // Types et Structures
    // =========================================================================

    /// <summary>
    /// Callback pour suivi de progression de copie
    /// </summary>
    using FsProgressCallback = std::function<void(const std::wstring&, uint64_t, uint64_t)>;

    /// <summary>
    /// Options de copie de fichiers
    /// </summary>
    struct FsCopyOptions {
        bool dryRun = false;
        bool useVss = true;
        bool followJunctions = false;
        int maxRetries = 3;
        int retryDelayMs = 1000;

        FsCopyOptions() = default;
    };

    /// <summary>
    /// Statistiques de copie
    /// </summary>
    struct FsCopyStats {
        uint64_t filesTotal = 0;
        uint64_t filesCopied = 0;
        uint64_t filesFailed = 0;
        uint64_t bytesTotal = 0;
        uint64_t bytesCopied = 0;

        FsCopyStats() = default;
    };

    // =========================================================================
    // Classe FileSystemCopier
    // =========================================================================

    /// <summary>
    /// Moteur de copie de fichiers robuste avec support VSS
    /// </summary>
    class FileSystemCopier {
    public:
        FileSystemCopier();
        ~FileSystemCopier();

        FileSystemCopier(const FileSystemCopier&) = delete;
        FileSystemCopier& operator=(const FileSystemCopier&) = delete;

        bool CopyDirectoryTree(
            const std::wstring& sourceRoot,
            const std::wstring& targetRoot,
            const FsCopyOptions& options,
            VssHelper* vssHelper,
            FsCopyStats& outStats,
            FsProgressCallback progressCb = nullptr);

    private:
        bool CopySingleFile(
            const std::wstring& sourceFile,
            const std::wstring& targetFile,
            const FsCopyOptions& options,
            VssHelper* vssHelper,
            FsCopyStats& currentStats,
            FsProgressCallback progressCb,
            std::mutex& statsMutex);

        bool CopyViaRobocopy(const std::wstring& src, const std::wstring& dest);

        std::wstring EnsureLongPathPrefix(const std::wstring& path);
        void CreateDirRecursive(const std::wstring& path);
        bool IsFileLocked(DWORD errorCode);
        bool IsAccessDenied(DWORD errorCode);
        std::wstring GetErrorMessage(DWORD errorCode);

        void LogError(const std::wstring& msg);
        void LogInfo(const std::wstring& msg);
        void LogVerbose(const std::wstring& msg);
    };

} // namespace MigrationTool
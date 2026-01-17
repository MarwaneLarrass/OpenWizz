// ============================================================================
// FileSystemCopier.hpp
// Robust file/directory copy module with VSS support
//
// Responsibilities:
// - Copy complete directory trees
// - Handle locked files via VSS
// - Robocopy fallback as last resort
// - Support long paths (> 260 characters)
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
    // Types and Structures
    // =========================================================================

    /// <summary>
    /// Callback for copy progress tracking
    /// </summary>
    using FsProgressCallback = std::function<void(const std::wstring&, uint64_t, uint64_t)>;

    /// <summary>
    /// File copy options
    /// </summary>
    struct FsCopyOptions {
        bool dryRun = false;
        bool useVss = true;
        bool followJunctions = false;
        bool skipExclusions = false;  // true = full copy (no exclusions), false = smart filtering
        bool copyJunctions = false;   // true = copy junction targets, false = skip junctions
        int maxRetries = 3;
        int retryDelayMs = 1000;

        FsCopyOptions() = default;
    };

    /// <summary>
    /// Copy statistics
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
    // FileSystemCopier Class
    // =========================================================================

    /// <summary>
    /// Robust file copy engine with VSS support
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

        [[nodiscard]] std::wstring EnsureLongPathPrefix(const std::wstring& path) const noexcept;
        void CreateDirRecursive(const std::wstring& path) const noexcept;
        [[nodiscard]] bool IsFileLocked(DWORD errorCode) const noexcept;
        [[nodiscard]] bool IsAccessDenied(DWORD errorCode) const noexcept;
        [[nodiscard]] std::wstring GetErrorMessage(DWORD errorCode) const noexcept;

        void LogError(const std::wstring& msg) const;
        void LogInfo(const std::wstring& msg) const;
        void LogVerbose(const std::wstring& msg) const;
    };

} // namespace MigrationTool
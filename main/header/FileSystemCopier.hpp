// ============================================================================
// FileSystemCopier.hpp
// Robust file/directory copy module with VSS support
//
// Responsibilities:
// - Copy complete directory trees
// - Handle locked files via VSS
// - High-performance async I/O with IOCP (optional)
// - Support long paths (> 260 characters)
// - Zstd compression support
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include <string>
#include <cstdint>
#include <functional>
#include <mutex>
#include <atomic>
#include <filesystem>
#include <memory>
#include <windows.h>

namespace MigrationTool {

    // Forward declarations
    class VssHelper;
    class AsyncCopyEngine;

    // =========================================================================
    // Types and Structures
    // =========================================================================

    /// <summary>
    /// Callback for copy progress tracking
    /// </summary>
    using FsProgressCallback = std::function<void(const std::wstring&, uint64_t, uint64_t)>;

    /// <summary>
    /// File copy options with adaptive performance settings
    /// </summary>
    struct FsCopyOptions {
        bool dryRun = false;
        bool useVss = true;
        bool followJunctions = false;
        bool skipExclusions = false;  // true = full copy (no exclusions), false = smart filtering
        bool copyJunctions = false;   // true = copy junction targets, false = skip junctions
        int maxRetries = 3;
        int retryDelayMs = 1000;
        
        // Phase 1 Performance Options (Adaptive for backward compatibility)
        bool enableParallelCopy = true;       // Auto-detects hardware capabilities
        int maxParallelThreads = 0;           // 0 = auto-detect based on CPU/disk
        bool enableIntegrityVerification = true; // Can disable for trusted operations
        bool adaptiveBufferSize = true;       // Auto-adjust buffer based on disk type
        int manualBufferSizeMB = 0;           // Override buffer size (0 = auto)
        
        // Phase 2: High-Performance I/O Options
        bool useAsyncEngine = true;           // Use IOCP-based AsyncCopyEngine
        bool useDirectIo = true;              // FILE_FLAG_NO_BUFFERING for large files
        bool useMemoryMapped = true;          // Memory-mapped I/O for very large files
        bool enableCompression = false;       // Enable Zstd compression during copy
        int compressionLevel = 3;             // 1=fastest, 22=maximum compression
        size_t maxInFlightOps = 10;           // Max concurrent I/O operations (10-20 optimal)
        
        // Control flags
        std::atomic<bool>* cancelFlag = nullptr;  // External cancellation
        std::atomic<bool>* pauseFlag = nullptr;   // External pause/resume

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
        
        // Performance metrics
        double averageSpeedMBps = 0.0;
        double peakSpeedMBps = 0.0;
        double totalTimeSeconds = 0.0;

        FsCopyStats() = default;
    };

    // =========================================================================
    // FileSystemCopier Class
    // =========================================================================

    /// <summary>
    /// Robust file copy engine with VSS and async I/O support
    /// </summary>
    class FileSystemCopier {
    public:
        FileSystemCopier();
        ~FileSystemCopier();

        FileSystemCopier(const FileSystemCopier&) = delete;
        FileSystemCopier& operator=(const FileSystemCopier&) = delete;

        /// <summary>
        /// Copy directory tree with automatic strategy selection
        /// Uses AsyncCopyEngine for high-performance I/O when useAsyncEngine=true
        /// </summary>
        bool CopyDirectoryTree(
            const std::filesystem::path& sourceRoot,
            const std::filesystem::path& targetRoot,
            const FsCopyOptions& options,
            VssHelper* vssHelper,
            FsCopyStats& outStats,
            FsProgressCallback progressCb = nullptr);
        
        /// <summary>
        /// High-performance async copy using IOCP and Direct I/O
        /// Bypasses legacy copy path for maximum throughput
        /// </summary>
        bool CopyDirectoryTreeAsync(
            const std::filesystem::path& sourceRoot,
            const std::filesystem::path& targetRoot,
            const FsCopyOptions& options,
            FsCopyStats& outStats,
            FsProgressCallback progressCb = nullptr);
        
        /// <summary>
        /// Copy from VSS snapshot path with async engine
        /// </summary>
        bool CopyFromVssSnapshot(
            const std::wstring& vssPath,
            const std::filesystem::path& targetRoot,
            const FsCopyOptions& options,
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
        
        /// <summary>
        /// Initialize async copy engine with given options
        /// </summary>
        bool InitializeAsyncEngine(const FsCopyOptions& options);

        [[nodiscard]] std::wstring EnsureLongPathPrefix(const std::wstring& path) const noexcept;
        void CreateDirRecursive(const std::wstring& path) const noexcept;
        [[nodiscard]] bool IsFileLocked(DWORD errorCode) const noexcept;
        [[nodiscard]] bool IsAccessDenied(DWORD errorCode) const noexcept;
        [[nodiscard]] std::wstring GetErrorMessage(DWORD errorCode) const noexcept;

        void LogError(const std::wstring& msg) const;
        void LogInfo(const std::wstring& msg) const;
        void LogVerbose(const std::wstring& msg) const;
        
        // Async engine instance
        std::unique_ptr<AsyncCopyEngine> m_asyncEngine;
    };

} // namespace MigrationTool

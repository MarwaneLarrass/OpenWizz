// ============================================================================
// CompressionUtils.hpp
// Utility functions for compression module
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include "Common.hpp"
#include "Compression.hpp"
#include "OperationLogger.hpp"
#include <string>
#include <vector>

namespace MigrationTool {

    // =========================================================================
    // Constants
    // =========================================================================

    constexpr size_t MAX_COMMAND_LINE_LENGTH = 8000;
    extern const wchar_t LOG_PREFIX_INFO[];
    extern const wchar_t LOG_PREFIX_ERROR[];
    extern const wchar_t LOG_PREFIX_WARNING[];

    // =========================================================================
    // String Conversion
    // =========================================================================

    /// <summary>
    /// Converts std::string to std::wstring with automatic encoding detection.
    /// Tries UTF-8 first, then falls back to system ANSI codepage (CP_ACP).
    /// This handles both proper UTF-8 strings and exception messages with accented characters.
    /// </summary>
    [[nodiscard]] std::wstring StringToWString(const std::string& str);

    /// <summary>
    /// Checks if a string ends with a given suffix
    /// </summary>
    [[nodiscard]] bool StringEndsWith(const std::wstring& str, const std::wstring& suffix) noexcept;

    // =========================================================================
    // Logging Functions
    // =========================================================================

    void LogInfoInternal(const std::wstring& msg);
    void LogWarningInternal(const std::wstring& msg);
    void LogErrorInternal(const std::wstring& msg);
    void LogVerbose(const std::wstring& msg, bool verbose);

    /// <summary>
    /// Log captured stderr from ProcessResult
    /// </summary>
    void LogProcessStderr(const struct ProcessResult& result, IOperationLogger* logger);

    // =========================================================================
    // Temporary File Management
    // =========================================================================

    /// <summary>
    /// RAII wrapper for temporary files
    /// </summary>
    class TemporaryFile {
    public:
        explicit TemporaryFile(const std::wstring& path);
        ~TemporaryFile();

        TemporaryFile(const TemporaryFile&) = delete;
        TemporaryFile& operator=(const TemporaryFile&) = delete;

        [[nodiscard]] const std::wstring& path() const noexcept { return m_path; }
        void keepFile() noexcept { m_shouldDelete = false; }

    private:
        std::wstring m_path;
        bool m_shouldDelete;
    };

    /// <summary>
    /// Generate unique temporary file path
    /// </summary>
    [[nodiscard]] std::wstring GetTempFilePath(const std::wstring& prefix = L"MIG");

    /// <summary>
    /// Creates a temporary file list containing source paths
    /// </summary>
    [[nodiscard]] std::wstring CreateFileList(
        const std::vector<std::wstring>& sourcePaths,
        bool verbose);

    // =========================================================================
    // Size Calculation Functions
    // =========================================================================

    /// <summary>
    /// Detects disk type for adaptive scanning strategy
    /// </summary>
    [[nodiscard]] DiskType DetectDiskTypeForPath(const wchar_t* path);

    /// <summary>
    /// Fast directory size calculation using Win32 API (sequential)
    /// </summary>
    [[nodiscard]] uint64_t FastCalculateDirectorySize(const std::wstring& path);

    /// <summary>
    /// Parallel directory size calculation for SSDs
    /// </summary>
    [[nodiscard]] uint64_t FastCalculateDirectorySizeParallel(const std::wstring& path);

    /// <summary>
    /// Calculate total size of source paths (auto-selects parallel/sequential)
    /// </summary>
    [[nodiscard]] uint64_t CalculateInputSize(const std::vector<std::wstring>& sourcePaths);

    // =========================================================================
    // Path Validation
    // =========================================================================

    /// <summary>
    /// Validates source paths and returns only valid ones
    /// </summary>
    [[nodiscard]] std::vector<std::wstring> ValidateSourcePaths(
        const std::vector<std::wstring>& sourcePaths);

    /// <summary>
    /// Validates archive path based on format
    /// </summary>
    [[nodiscard]] bool ValidateArchivePath(
        const std::wstring& archivePath,
        OwCompressionFormat format);

} // namespace MigrationTool

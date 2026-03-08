// ============================================================================
// ArchiveValidation.hpp
// Archive validation and format detection functions
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include "Common.hpp"
#include "Compression.hpp"
#include "OperationLogger.hpp"
#include "ProcessRunner.hpp"
#include <string>
#include <vector>
#include <filesystem>

namespace MigrationTool {

    // =========================================================================
    // Archive Header Validation
    // =========================================================================

    /// <summary>
    /// Validates ZIP archive by checking magic header
    /// </summary>
    [[nodiscard]] bool ValidateZipArchive(const std::wstring& archivePath);

    /// <summary>
    /// Validates 7z archive by checking magic header
    /// </summary>
    [[nodiscard]] bool Validate7zArchive(const std::wstring& archivePath);

    /// <summary>
    /// Validates archive integrity based on format
    /// </summary>
    [[nodiscard]] bool ValidateArchiveIntegrity(
        const std::wstring& archivePath, 
        OwCompressionFormat format,
        std::wstring& errorMessage);

    // =========================================================================
    // Format Detection
    // =========================================================================

    /// <summary>
    /// Auto-detect archive format based on file extension
    /// </summary>
    [[nodiscard]] OwCompressionFormat DetectArchiveFormat(const std::wstring& archivePath);

    // =========================================================================
    // Command Building
    // =========================================================================

    /// <summary>
    /// Result of command building operation
    /// </summary>
    struct CommandBuildResult {
        bool success = false;
        std::wstring command;
        std::wstring executableUsed;
        std::wstring errorMessage;
    };

    /// <summary>
    /// Builds compression command based on format and options
    /// </summary>
    [[nodiscard]] CommandBuildResult BuildCreateArchiveCommand(
        const std::wstring& archivePath,
        const std::wstring& listFilePath,
        const std::vector<std::wstring>& validPaths,
        const struct CompressionOptions& options,
        IOperationLogger* logger);

    /// <summary>
    /// Builds extraction command based on detected format
    /// </summary>
    [[nodiscard]] CommandBuildResult BuildExtractArchiveCommand(
        const std::wstring& archivePath,
        const std::wstring& destinationFolder,
        OwCompressionFormat format,
        const std::wstring& password,
        IOperationLogger* logger);

    // =========================================================================
    // Result Handling
    // =========================================================================

    /// <summary>
    /// Log compression failure causes based on exit code
    /// </summary>
    void LogCompressionFailureCauses(int exitCode, IOperationLogger* logger);

    /// <summary>
    /// Log extraction failure causes based on exit code
    /// </summary>
    void LogExtractionFailureCauses(int exitCode, IOperationLogger* logger);

    /// <summary>
    /// Handle successful compression result
    /// </summary>
    void HandleCompressionSuccess(
        struct CompressionResult& result,
        const ProcessResult& procResult,
        const std::filesystem::path& destPath,
        IOperationLogger* logger);

    /// <summary>
    /// Handle failed compression result
    /// </summary>
    void HandleCompressionFailure(
        struct CompressionResult& result,
        const ProcessResult& procResult,
        const std::filesystem::path& destPath,
        IOperationLogger* logger);

    /// <summary>
    /// Handle successful extraction result
    /// </summary>
    void HandleExtractionSuccess(
        struct CompressionResult& result,
        const ProcessResult& procResult,
        const std::wstring& destinationFolder,
        IOperationLogger* logger);

    /// <summary>
    /// Handle failed extraction result
    /// </summary>
    void HandleExtractionFailure(
        struct CompressionResult& result,
        const ProcessResult& procResult,
        const std::wstring& archivePath,
        const std::wstring& destinationFolder,
        OwCompressionFormat detectedFormat,
        bool passwordProvided,
        IOperationLogger* logger);

} // namespace MigrationTool

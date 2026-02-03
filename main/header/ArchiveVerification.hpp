// ============================================================================
// ArchiveVerification.hpp
// Archive integrity verification after export operations
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <functional>

namespace MigrationTool {

    /// <summary>
    /// Verification level for archive checks
    /// </summary>
    enum class VerificationLevel {
        Quick,          // Header check only
        Standard,       // Header + file list
        Full,           // Full decompression test
        Checksum        // Full + checksum verification
    };

    /// <summary>
    /// Status of a single file verification
    /// </summary>
    enum class FileVerifyStatus {
        OK,
        Missing,
        Corrupted,
        SizeMismatch,
        ChecksumMismatch,
        AccessDenied
    };

    /// <summary>
    /// Result of verifying a single file
    /// </summary>
    struct FileVerifyResult {
        std::wstring path;
        FileVerifyStatus status = FileVerifyStatus::OK;
        uint64_t expectedSize = 0;
        uint64_t actualSize = 0;
        std::wstring expectedChecksum;
        std::wstring actualChecksum;
        std::wstring errorMessage;
    };

    /// <summary>
    /// Result of full archive verification
    /// </summary>
    struct ArchiveVerifyResult {
        bool success = false;
        
        // Summary counts
        uint32_t totalFiles = 0;
        uint32_t verifiedOK = 0;
        uint32_t missing = 0;
        uint32_t corrupted = 0;
        uint32_t sizeMismatch = 0;
        uint32_t checksumMismatch = 0;
        uint32_t accessDenied = 0;

        // Size info
        uint64_t archiveSize = 0;
        uint64_t uncompressedSize = 0;
        double compressionRatio = 0.0;

        // Timing
        int64_t verificationTimeMs = 0;

        // Details
        std::vector<FileVerifyResult> fileResults;
        std::wstring errorMessage;

        // Helpers
        bool HasErrors() const { return missing > 0 || corrupted > 0 || 
            checksumMismatch > 0 || sizeMismatch > 0; }
        uint32_t ErrorCount() const { return missing + corrupted + 
            checksumMismatch + sizeMismatch; }
    };

    /// <summary>
    /// Progress callback for verification
    /// </summary>
    using VerifyProgressCallback = std::function<bool(
        uint32_t current, uint32_t total, const std::wstring& currentFile)>;

    /// <summary>
    /// Archive verification class
    /// </summary>
    class ArchiveVerifier {
    public:
        ArchiveVerifier() = default;
        ~ArchiveVerifier() = default;

        /// <summary>
        /// Verify archive integrity
        /// </summary>
        /// <param name="archivePath">Path to archive file</param>
        /// <param name="level">Verification level</param>
        /// <param name="progressCallback">Optional progress callback</param>
        /// <returns>Verification result</returns>
        ArchiveVerifyResult Verify(
            const std::wstring& archivePath,
            VerificationLevel level = VerificationLevel::Standard,
            VerifyProgressCallback progressCallback = nullptr);

        /// <summary>
        /// Verify archive against original source files
        /// </summary>
        /// <param name="archivePath">Path to archive</param>
        /// <param name="sourcePath">Original source directory</param>
        /// <param name="progressCallback">Optional progress callback</param>
        /// <returns>Verification result with comparison details</returns>
        ArchiveVerifyResult VerifyAgainstSource(
            const std::wstring& archivePath,
            const std::wstring& sourcePath,
            VerifyProgressCallback progressCallback = nullptr);

        /// <summary>
        /// Test extraction of archive without writing files
        /// </summary>
        ArchiveVerifyResult TestExtraction(
            const std::wstring& archivePath,
            const std::wstring& password = L"",
            VerifyProgressCallback progressCallback = nullptr);

        /// <summary>
        /// Calculate checksum for a file
        /// </summary>
        static std::wstring CalculateFileChecksum(const std::wstring& path);

        /// <summary>
        /// Get archive format info
        /// </summary>
        static bool GetArchiveInfo(
            const std::wstring& archivePath,
            uint64_t& archiveSize,
            uint64_t& uncompressedSize,
            uint32_t& fileCount);

    private:
        bool VerifyZstdHeader(const std::wstring& archivePath);
        bool VerifyTarContents(const std::wstring& tarPath, 
            std::vector<FileVerifyResult>& results);
        
        std::wstring m_lastError;
    };

    // =========================================================================
    // Exported C API for DLL
    // =========================================================================

    struct ExportedVerifyResult {
        int32_t success;
        int32_t totalFiles;
        int32_t verifiedOK;
        int32_t missing;
        int32_t corrupted;
        int32_t sizeMismatch;
        int32_t checksumMismatch;
        uint64_t archiveSize;
        uint64_t uncompressedSize;
        double compressionRatio;
        int64_t verificationTimeMs;
        wchar_t errorMessage[512];
    };

} // namespace MigrationTool

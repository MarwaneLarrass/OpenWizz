// ============================================================================
// ArchiveValidation.cpp
// Archive validation, format detection and command building
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#include "../include/ArchiveValidation.hpp"
#include "../include/CompressionUtils.hpp"
#include "../include/Compression.hpp"
#include <windows.h>
#include <algorithm>
#include <format>

namespace MigrationTool {

    // =========================================================================
    // Archive Header Validation
    // =========================================================================

    // Archive validation removed - formats are now:
    // - .wizz folders (no validation needed)
    // - .wizz.zst files (validated by zstd library)

    bool ValidateArchiveIntegrity(
        const std::wstring& archivePath, 
        OwCompressionFormat format,
        std::wstring& errorMessage) {
        
        // Check if it's a directory (.wizz folder)
        if (std::filesystem::is_directory(archivePath)) {
            // Folders always validate
            return true;
        }
        
        // Check if file exists
        if (!std::filesystem::exists(archivePath)) {
            errorMessage = L"Archive file not found";
            return false;
        }
        
        std::error_code ec;
        auto fileSize = std::filesystem::file_size(archivePath, ec);
        if (ec || fileSize < 1) {
            errorMessage = L"Archive file is too small or inaccessible";
            return false;
        }
        
        // WizzSecure (.wizz.zst) validation would be done by zstd library
        // For now, just check file exists and has size
        
        return true;
    }

    // =========================================================================
    // Format Detection
    // =========================================================================

    OwCompressionFormat DetectArchiveFormat(const std::wstring& archivePath) {
        // Check if it's a directory
        if (std::filesystem::is_directory(archivePath)) {
            LogInfoInternal(L"Detected .wizz folder format");
            return OwCompressionFormat::WizzFolder;
        }
        
        // Check file extension
        std::wstring lowerArchivePath = archivePath;
        std::transform(lowerArchivePath.begin(), lowerArchivePath.end(), 
                      lowerArchivePath.begin(), ::towlower);
        
        if (StringEndsWith(lowerArchivePath, L".wizz.zst") ||
            StringEndsWith(lowerArchivePath, L".zst")) {
            LogInfoInternal(L"Detected zstd compressed format");
            return OwCompressionFormat::WizzSecure;
        }
        
        // Default to folder format
        LogInfoInternal(L"Defaulting to .wizz folder format");
        return OwCompressionFormat::WizzFolder;
    }

    // =========================================================================
    // Command Building
    // =========================================================================

    CommandBuildResult BuildCreateArchiveCommand(
        const std::wstring& archivePath,
        const std::wstring& listFilePath,
        const std::vector<std::wstring>& validPaths,
        const CompressionOptions& options,
        IOperationLogger* logger) {

        CommandBuildResult result;
        
        // Archive creation is no longer done via external commands
        // - Default: Copy files to .wizz folder (handled by ProfileManager)
        // - Optional: Compress with zstd library (handled by ZstdStream)
        
        result.errorMessage = L"Archive creation should be handled by ProfileManager, not via command-line tools.\n"
                            L"Use .wizz folders (default) or .wizz.zst with zstd library.";
        logger->Error(result.errorMessage, L"CreateArchive");
        
        return result;
    }

    CommandBuildResult BuildExtractArchiveCommand(
        const std::wstring& archivePath,
        const std::wstring& destinationFolder,
        OwCompressionFormat format,
        const std::wstring& password,
        IOperationLogger* logger) {

        CommandBuildResult result;
        
        // Archive extraction is no longer done via external commands
        // - .wizz folders: Direct file copy
        // - .wizz.zst: Extract with zstd library
        
        result.errorMessage = L"Archive extraction should be handled directly, not via command-line tools.\n"
                            L"Use file copy for .wizz folders or ZstdStream for .wizz.zst files.";
        logger->Error(result.errorMessage, L"ExtractArchive");
        
        return result;
    }

    // =========================================================================
    // Result Handling
    // =========================================================================

    void LogCompressionFailureCauses(int exitCode, IOperationLogger* logger) {
        logger->Error(L"Possible causes:", L"CreateArchive");
        switch (exitCode) {
        case 1:
            logger->Error(L"  - Some files could not be archived (access denied or in use)", L"CreateArchive");
            break;
        case 2:
            logger->Error(L"  - Fatal error during archiving", L"CreateArchive");
            break;
        case 7:
            logger->Error(L"  - Command line error - invalid arguments", L"CreateArchive");
            break;
        case 8:
            logger->Error(L"  - Not enough memory", L"CreateArchive");
            break;
        }
    }

    void LogExtractionFailureCauses(int exitCode, IOperationLogger* logger) {
        switch (exitCode) {
        case 1:
            logger->Error(L"  - Wrong password or no password provided", L"ExtractArchive");
            logger->Error(L"  - Archive file is corrupted or incomplete", L"ExtractArchive");
            logger->Error(L"  - Insufficient disk space for extraction", L"ExtractArchive");
            logger->Error(L"  - Invalid archive format", L"ExtractArchive");
            break;
        case 2:
            logger->Error(L"  - Fatal error during extraction", L"ExtractArchive");
            break;
        case 7:
            logger->Error(L"  - Command line error - invalid syntax", L"ExtractArchive");
            break;
        case 8:
            logger->Error(L"  - Not enough memory to complete extraction", L"ExtractArchive");
            break;
        }
    }

    void HandleCompressionSuccess(
        CompressionResult& result,
        const ProcessResult& procResult,
        const std::filesystem::path& destPath,
        IOperationLogger* logger) {

        result.success = true;
        result.message = L"Archive created successfully";

        if (procResult.HasWarnings()) {
            result.message += L" (with warnings - check log)";
            logger->Warn(L"Archive created but process emitted warnings", L"CreateArchive");
        }

        try {
            if (std::filesystem::exists(destPath)) {
                result.outputBytes = std::filesystem::file_size(destPath);

                double ratio = result.inputBytes > 0
                    ? (100.0 * static_cast<double>(result.outputBytes) / static_cast<double>(result.inputBytes))
                    : 0.0;

                logger->Success(L"Archive created successfully", L"CreateArchive");
                logger->Info(L"Archive size: " + std::to_wstring(result.outputBytes) + 
                    L" bytes (" + std::to_wstring(result.outputBytes / 1024 / 1024) + L" MB)", L"CreateArchive");
                logger->Info(L"Compression ratio: " + std::to_wstring(static_cast<int>(ratio)) + L"%", L"CreateArchive");
                
                if (result.outputBytes < 100) {
                    logger->Warn(L"WARNING: Archive size is suspiciously small (" + 
                        std::to_wstring(result.outputBytes) + L" bytes)", L"CreateArchive");
                }
                
                LogInfoInternal(std::format(L"Archive size: {} MB", result.outputBytes / 1024 / 1024));
                LogInfoInternal(std::format(L"Compression ratio: {}%", static_cast<int>(ratio)));
            } else {
                logger->Error(L"Archive file was not created at: " + destPath.wstring(), L"CreateArchive");
                result.success = false;
                result.message = L"Archive file was not created";
            }
        }
        catch (const std::filesystem::filesystem_error& e) {
            logger->Warn(L"Could not determine archive size: " + StringToWString(e.what()), L"CreateArchive");
            LogWarningInternal(std::format(L"Could not determine archive size: {}", StringToWString(e.what())));
        }
    }

    void HandleCompressionFailure(
        CompressionResult& result,
        const ProcessResult& procResult,
        const std::filesystem::path& destPath,
        IOperationLogger* logger) {

        result.success = false;
        
        if (procResult.timedOut) {
            result.message = L"Compression timed out";
        } else if (!procResult.processCreated) {
            result.message = std::format(L"Failed to start compression process (error: {})", procResult.lastError);
        } else {
            result.message = std::format(L"Compression failed with exit code: {}", procResult.exitCode);
        }
        
        logger->Error(result.message, L"CreateArchive");
        LogCompressionFailureCauses(procResult.exitCode, logger);
        LogErrorInternal(result.message);

        try {
            if (std::filesystem::exists(destPath)) {
                std::filesystem::remove(destPath);
                logger->Info(L"Removed partial archive after failure", L"CreateArchive");
                LogInfoInternal(L"Removed partial archive after failure");
            }
        }
        catch (const std::filesystem::filesystem_error& e) {
            logger->Warn(L"Could not remove partial archive: " + StringToWString(e.what()), L"CreateArchive");
        }
    }

    void HandleExtractionSuccess(
        CompressionResult& result,
        const ProcessResult& procResult,
        const std::wstring& destinationFolder,
        IOperationLogger* logger) {

        result.success = true;
        result.message = L"Extraction completed successfully";

        if (procResult.HasWarnings()) {
            result.message += L" (with warnings - check log)";
            logger->Warn(L"Extraction completed but process emitted warnings", L"ExtractArchive");
        }

        try {
            result.outputBytes = CalculateInputSize({ destinationFolder });
            logger->Success(L"Extraction completed successfully", L"ExtractArchive");
            logger->Info(L"Extracted size: " + std::to_wstring(result.outputBytes) + 
                L" bytes (" + std::to_wstring(result.outputBytes / 1024 / 1024) + L" MB)", L"ExtractArchive");
            LogInfoInternal(std::format(L"Extracted size: {} MB", result.outputBytes / 1024 / 1024));

            if (result.outputBytes == 0) {
                logger->Warn(L"WARNING: Extraction produced 0 bytes - archive may be empty!", L"ExtractArchive");
                logger->Warn(L"Checking destination folder contents...", L"ExtractArchive");
                
                int fileCount = 0;
                for (const auto& entry : std::filesystem::recursive_directory_iterator(
                    destinationFolder, std::filesystem::directory_options::skip_permission_denied)) {
                    if (entry.is_regular_file()) fileCount++;
                }
                logger->Info(L"Files in destination: " + std::to_wstring(fileCount), L"ExtractArchive");
                
                if (fileCount == 0) {
                    logger->Error(L"EXTRACTION FAILURE: No files were extracted!", L"ExtractArchive");
                    result.success = false;
                    result.message = L"Extraction produced no files - archive may be empty or corrupted";
                }
            }
        }
        catch (const std::exception& e) {
            logger->Warn(L"Could not calculate extracted size: " + StringToWString(e.what()), L"ExtractArchive");
            LogWarningInternal(std::format(L"Could not calculate extracted size: {}", StringToWString(e.what())));
        }
    }

    void HandleExtractionFailure(
        CompressionResult& result,
        const ProcessResult& procResult,
        const std::wstring& archivePath,
        const std::wstring& destinationFolder,
        OwCompressionFormat detectedFormat,
        bool passwordProvided,
        IOperationLogger* logger) {

        result.success = false;
        
        if (procResult.timedOut) {
            result.message = L"Extraction timed out";
        } else if (!procResult.processCreated) {
            result.message = std::format(L"Failed to start extraction process (error: {})", procResult.lastError);
        } else {
            result.message = std::format(L"Extraction failed with exit code: {}", procResult.exitCode);
        }
        
        logger->Error(result.message, L"ExtractArchive");
        LogExtractionFailureCauses(procResult.exitCode, logger);
        
        logger->Error(L"=== EXTRACTION FAILURE DIAGNOSTICS ===", L"ExtractArchive");
        logger->Error(L"Exit code: " + std::to_wstring(procResult.exitCode), L"ExtractArchive");
        logger->Error(L"Archive: " + archivePath, L"ExtractArchive");
        logger->Error(L"Destination: " + destinationFolder, L"ExtractArchive");
        logger->Error(L"Format: " + std::to_wstring(static_cast<int>(detectedFormat)), L"ExtractArchive");
        logger->Error(L"Password provided: " + std::wstring(passwordProvided ? L"Yes" : L"No"), L"ExtractArchive");
        
        LogErrorInternal(result.message);
    }

} // namespace MigrationTool

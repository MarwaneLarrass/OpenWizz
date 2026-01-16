// ============================================================================
// ArchiveValidation.cpp
// Archive validation, format detection and command building
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#include "../header/ArchiveValidation.hpp"
#include "../header/CompressionUtils.hpp"
#include "../header/Compression.hpp"
#include <windows.h>
#include <algorithm>
#include <format>

namespace MigrationTool {

    // =========================================================================
    // Archive Header Validation
    // =========================================================================

    bool ValidateZipArchive(const std::wstring& archivePath) {
        HANDLE hFile = CreateFileW(archivePath.c_str(), GENERIC_READ, FILE_SHARE_READ,
            nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        
        if (hFile == INVALID_HANDLE_VALUE) {
            return false;
        }
        
        BYTE header[4] = {0};
        DWORD bytesRead = 0;
        
        bool validHeader = false;
        if (ReadFile(hFile, header, 4, &bytesRead, nullptr) && bytesRead == 4) {
            if (header[0] == 0x50 && header[1] == 0x4B) {
                if ((header[2] == 0x03 && header[3] == 0x04) ||
                    (header[2] == 0x05 && header[3] == 0x06) ||
                    (header[2] == 0x07 && header[3] == 0x08)) {
                    validHeader = true;
                }
            }
        }
        
        CloseHandle(hFile);
        return validHeader;
    }

    bool Validate7zArchive(const std::wstring& archivePath) {
        HANDLE hFile = CreateFileW(archivePath.c_str(), GENERIC_READ, FILE_SHARE_READ,
            nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        
        if (hFile == INVALID_HANDLE_VALUE) {
            return false;
        }
        
        BYTE header[6] = {0};
        DWORD bytesRead = 0;
        
        bool validHeader = false;
        if (ReadFile(hFile, header, 6, &bytesRead, nullptr) && bytesRead == 6) {
            if (header[0] == 0x37 && header[1] == 0x7A &&
                header[2] == 0xBC && header[3] == 0xAF &&
                header[4] == 0x27 && header[5] == 0x1C) {
                validHeader = true;
            }
        }
        
        CloseHandle(hFile);
        return validHeader;
    }

    bool ValidateArchiveIntegrity(
        const std::wstring& archivePath, 
        OwCompressionFormat format,
        std::wstring& errorMessage) {
        
        if (!std::filesystem::exists(archivePath)) {
            errorMessage = L"Archive file not found";
            return false;
        }
        
        std::error_code ec;
        auto fileSize = std::filesystem::file_size(archivePath, ec);
        if (ec || fileSize < 22) {
            errorMessage = L"Archive file is too small or inaccessible";
            return false;
        }
        
        switch (format) {
        case OwCompressionFormat::Zip:
            if (!ValidateZipArchive(archivePath)) {
                errorMessage = L"File does not appear to be a valid ZIP archive (invalid header)";
                return false;
            }
            break;
            
        case OwCompressionFormat::SevenZip:
            if (!Validate7zArchive(archivePath)) {
                errorMessage = L"File does not appear to be a valid 7z archive (invalid header)";
                return false;
            }
            break;
            
        case OwCompressionFormat::TarGz:
            // TarGz validation is more complex - skip for now
            break;
        }
        
        return true;
    }

    // =========================================================================
    // Format Detection
    // =========================================================================

    OwCompressionFormat DetectArchiveFormat(const std::wstring& archivePath) {
        std::wstring lowerArchivePath = archivePath;
        std::transform(lowerArchivePath.begin(), lowerArchivePath.end(), 
                      lowerArchivePath.begin(), ::towlower);
        
        if (StringEndsWith(lowerArchivePath, L".wizz.zip") || 
            StringEndsWith(lowerArchivePath, L".wizz") ||
            StringEndsWith(lowerArchivePath, L".zip")) {
            LogInfoInternal(L"Detected ZIP format");
            return OwCompressionFormat::Zip;
        }
        else if (StringEndsWith(lowerArchivePath, L".wizz.7z") ||
                 StringEndsWith(lowerArchivePath, L".7z")) {
            LogInfoInternal(L"Detected 7z format");
            return OwCompressionFormat::SevenZip;
        }
        else if (StringEndsWith(lowerArchivePath, L".tar.gz") ||
                 StringEndsWith(lowerArchivePath, L".tgz")) {
            LogInfoInternal(L"Detected tar.gz format");
            return OwCompressionFormat::TarGz;
        }
        
        return OwCompressionFormat::Zip;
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

        if (!options.password.empty()) {
            if (options.format != OwCompressionFormat::SevenZip) {
                LogWarningInternal(L"Password protection requires 7z format, switching to 7z");
            }
            
            auto sevenZipInfo = ProcessRunner::Resolve7zPath();
            if (!sevenZipInfo) {
                result.errorMessage = L"7z.exe not found in PATH or portable directory.\n\n"
                                L"Password protection requires 7-Zip.\n"
                                L"Please install 7-Zip from: https://www.7-zip.org/\n"
                                L"Or place 7z.exe in the application's bin/ directory.";
                return result;
            }
            
            result.executableUsed = sevenZipInfo.fullPath;
            logger->Info(L"Using 7z executable: " + result.executableUsed + 
                (sevenZipInfo.isPortable ? L" (portable)" : L" (system)"), L"CreateArchive");
            LogInfoInternal(L"Using 7z executable: " + result.executableUsed);
            
            result.command = ProcessRunner::Build7zCreateCommand(
                sevenZipInfo.fullPath,
                archivePath,
                listFilePath,
                options.level,
                options.solidArchive,
                options.password);
            result.success = true;
            return result;
        }

        switch (options.format) {
        case OwCompressionFormat::Zip:
        case OwCompressionFormat::TarGz:
            {
                auto tarInfo = ProcessRunner::ResolveTarPath();
                if (!tarInfo) {
                    result.errorMessage = L"tar.exe not found. Windows 10+ includes tar.exe by default.";
                    logger->Error(result.errorMessage, L"CreateArchive");
                    return result;
                }
                
                result.executableUsed = tarInfo.fullPath;
                logger->Info(L"Using tar executable: " + result.executableUsed, L"CreateArchive");
                LogInfoInternal(L"Using tar executable: " + result.executableUsed);
                
                std::filesystem::path firstPath(validPaths[0]);
                std::wstring workingDir = firstPath.parent_path().wstring();
                
                std::vector<std::wstring> relativePaths;
                relativePaths.reserve(validPaths.size());
                for (const auto& itemPath : validPaths) {
                    std::filesystem::path p(itemPath);
                    relativePaths.push_back(p.filename().wstring());
                }
                
                result.command = ProcessRunner::BuildTarCreateCommand(
                    tarInfo.fullPath,
                    archivePath,
                    workingDir,
                    relativePaths);
                result.success = true;
            }
            break;

        case OwCompressionFormat::SevenZip:
            {
                auto sevenZipInfo = ProcessRunner::Resolve7zPath();
                if (!sevenZipInfo) {
                    result.errorMessage = L"7z.exe not found in PATH or portable directory.\n\n"
                                    L"7-Zip is required for .7z archives.\n"
                                    L"Please install 7-Zip from: https://www.7-zip.org/\n"
                                    L"Or place 7z.exe in the application's bin/ directory.";
                    logger->Error(result.errorMessage, L"CreateArchive");
                    return result;
                }
                
                result.executableUsed = sevenZipInfo.fullPath;
                logger->Info(L"Using 7z executable: " + result.executableUsed + 
                    (sevenZipInfo.isPortable ? L" (portable)" : L" (system)"), L"CreateArchive");
                LogInfoInternal(L"Using 7z executable: " + result.executableUsed);
                
                result.command = ProcessRunner::Build7zCreateCommand(
                    sevenZipInfo.fullPath,
                    archivePath,
                    listFilePath,
                    options.level,
                    options.solidArchive,
                    L"");
                result.success = true;
            }
            break;

        default:
            result.errorMessage = L"Unsupported compression format";
            break;
        }

        return result;
    }

    CommandBuildResult BuildExtractArchiveCommand(
        const std::wstring& archivePath,
        const std::wstring& destinationFolder,
        OwCompressionFormat format,
        const std::wstring& password,
        IOperationLogger* logger) {

        CommandBuildResult result;

        switch (format) {
        case OwCompressionFormat::Zip:
        case OwCompressionFormat::TarGz:
            {
                auto tarInfo = ProcessRunner::ResolveTarPath();
                if (!tarInfo) {
                    result.errorMessage = L"tar.exe not found. Windows 10+ includes tar.exe by default.";
                    logger->Error(result.errorMessage, L"ExtractArchive");
                    return result;
                }
                
                result.executableUsed = tarInfo.fullPath;
                logger->Info(L"Using tar executable: " + result.executableUsed, L"ExtractArchive");
                LogInfoInternal(L"Using tar executable: " + result.executableUsed);
                
                result.command = ProcessRunner::BuildTarExtractCommand(
                    tarInfo.fullPath,
                    archivePath,
                    destinationFolder);
                
                if (!password.empty()) {
                    LogWarningInternal(L"Password provided but ZIP format doesn't support passwords. Ignoring password.");
                }
                result.success = true;
            }
            break;

        case OwCompressionFormat::SevenZip:
            {
                auto sevenZipInfo = ProcessRunner::Resolve7zPath();
                if (!sevenZipInfo) {
                    result.errorMessage = L"7z.exe not found in PATH or portable directory.\n\n"
                                    L"7-Zip is required for .7z archives.\n"
                                    L"Please install 7-Zip from: https://www.7-zip.org/\n"
                                    L"Or place 7z.exe in the application's bin/ directory.";
                    logger->Error(result.errorMessage, L"ExtractArchive");
                    return result;
                }
                
                result.executableUsed = sevenZipInfo.fullPath;
                logger->Info(L"Using 7z executable: " + result.executableUsed + 
                    (sevenZipInfo.isPortable ? L" (portable)" : L" (system)"), L"ExtractArchive");
                LogInfoInternal(L"Using 7z executable: " + result.executableUsed);
                
                result.command = ProcessRunner::Build7zExtractCommand(
                    sevenZipInfo.fullPath,
                    archivePath,
                    destinationFolder,
                    password);
                
                if (!password.empty()) {
                    LogInfoInternal(L"Using password-protected extraction");
                } else {
                    LogInfoInternal(L"Attempting extraction without password");
                }
                result.success = true;
            }
            break;

        default:
            result.errorMessage = L"Unsupported archive format";
            break;
        }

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

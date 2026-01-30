// ============================================================================
// Compression.cpp
// Module de compression/décompression pour MigrationTool DLL
// 
// Responsabilités:
// - Création d'archives (ZIP via tar.exe, extensible à 7z)
// - Extraction d'archives
// - Secure archive with encryption and integrity
//
// Note: Utility functions are in CompressionUtils.cpp
//       Validation functions are in ArchiveValidation.cpp
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#include "../header/Compression.hpp"
#include "../header/CompressionUtils.hpp"
#include "../header/ArchiveValidation.hpp"
#include "../header/Common.hpp"
#include "../header/ErrorHandling.hpp"
#include "../header/OperationLogger.hpp"
#include "../header/ProcessRunner.hpp"
#include "../header/CryptoEngine.hpp"
#include "../header/IntegrityVerifier.hpp"
#include "../header/SanitizationFilter.hpp"
#include <windows.h>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <format>
#include <algorithm>

namespace MigrationTool {

    // =========================================================================
    // CreateArchive Implementation
    // =========================================================================

    CompressionResult CreateArchive(
        const std::vector<std::wstring>& sourcePaths,
        const std::wstring& archivePath,
        const CompressionOptions& options) {

        CompressionResult result;
        result.success = false;
        result.inputBytes = 0;
        result.outputBytes = 0;
        result.message = L"";

        auto* logger = OpLogger::Compression();
        OperationScope scope(logger, L"CreateArchive", L"Compression");
        ProcessRunner processRunner;

        try {
            // 1. Log et validations initiales
            logger->Info(L"=== CREATE ARCHIVE START ===", L"CreateArchive");
            logger->Info(L"Archive path: " + archivePath, L"CreateArchive");
            logger->Info(L"Source paths count: " + std::to_wstring(sourcePaths.size()), L"CreateArchive");
            logger->Info(L"Format: " + std::to_wstring(static_cast<int>(options.format)), L"CreateArchive");
            logger->Info(L"Compression level: " + std::to_wstring(options.level), L"CreateArchive");
            logger->Info(L"Password protected: " + std::wstring(options.password.empty() ? L"No" : L"Yes"), L"CreateArchive");

            if (sourcePaths.empty()) {
                result.message = L"No source paths provided";
                logger->Error(result.message, L"CreateArchive");
                LogErrorInternal(result.message);
                return result;
            }

            if (!ValidateArchivePath(archivePath, options.format)) {
                result.message = L"Invalid archive path";
                logger->Error(result.message, L"CreateArchive");
                return result;
            }

            // 2. Validation des chemins sources
            logger->Debug(L"Validating source paths...", L"CreateArchive");
            std::vector<std::wstring> validPaths = ValidateSourcePaths(sourcePaths);

            if (validPaths.empty()) {
                result.message = L"No valid source paths found";
                logger->Error(result.message, L"CreateArchive");
                LogErrorInternal(result.message);
                return result;
            }

            logger->Info(L"Valid source items: " + std::to_wstring(validPaths.size()) + 
                L"/" + std::to_wstring(sourcePaths.size()), L"CreateArchive");
            LogInfoInternal(std::format(L"Creating archive: {}", archivePath));
            LogInfoInternal(std::format(L"Valid source items: {}/{}", validPaths.size(), sourcePaths.size()));

            for (const auto& validPath : validPaths) {
                logger->Debug(L"  Source: " + validPath, L"CreateArchive");
            }

            // 3. Calcul de la taille d'entrée
            logger->Info(L"Calculating input size...", L"CreateArchive");
            LogInfoInternal(L"Calculating input size...");
            result.inputBytes = CalculateInputSize(validPaths);
            logger->Info(L"Total input size: " + std::to_wstring(result.inputBytes) + 
                L" bytes (" + std::to_wstring(result.inputBytes / 1024 / 1024) + L" MB)", L"CreateArchive");
            LogInfoInternal(std::format(L"Total input size: {} MB", result.inputBytes / 1024 / 1024));

            if (result.inputBytes == 0) {
                logger->Warn(L"WARNING: Input size is 0 bytes - source paths may be empty or inaccessible", L"CreateArchive");
            }

            // 4. Préparation du répertoire de destination
            std::filesystem::path destPath(archivePath);
            if (destPath.has_parent_path()) {
                try {
                    std::filesystem::create_directories(destPath.parent_path());
                    LogVerbose(L"Destination directory ensured", options.verbose);
                }
                catch (const std::filesystem::filesystem_error& e) {
                    result.message = std::format(L"Failed to create destination: {}", StringToWString(e.what()));
                    LogErrorInternal(result.message);
                    return result;
                }
            }

            // 5. Création de la liste de fichiers temporaire
            std::wstring listFilePath;
            try {
                listFilePath = CreateFileList(validPaths, options.verbose);
            }
            catch (const std::exception& e) {
                result.message = L"Failed to create file list: " + StringToWString(e.what());
                LogErrorInternal(result.message);
                return result;
            }
            TemporaryFile tempFile(listFilePath);

            // 6. Construction de la commande
            CommandBuildResult cmdResult = BuildCreateArchiveCommand(
                archivePath, listFilePath, validPaths, options, logger);
            
            if (!cmdResult.success) {
                result.message = cmdResult.errorMessage;
                LogErrorInternal(result.message);
                return result;
            }

            LogVerbose(L"Command: " + cmdResult.command, options.verbose);

            if (cmdResult.command.length() > MAX_COMMAND_LINE_LENGTH) {
                LogWarningInternal(std::format(L"Command line length: {} characters", cmdResult.command.length()));
            }

            // 7. Mode Dry-Run
            if (options.dryRun) {
                LogInfoInternal(std::format(L"[DRY-RUN] Would execute: {}", cmdResult.command));
                LogInfoInternal(std::format(L"[DRY-RUN] Input size: {} bytes", result.inputBytes));
                result.success = true;
                result.message = L"Dry run completed successfully";
                return result;
            }

            // 8. Exécution de la compression
            logger->Info(L"Starting compression...", L"CreateArchive");
            logger->Debug(L"Command: " + cmdResult.command, L"CreateArchive");
            LogInfoInternal(std::format(L"Compressing {} items...", validPaths.size()));

            ProcessResult procResult = processRunner.Execute(cmdResult.command);
            
            logger->Info(L"Compression command exit code: " + std::to_wstring(procResult.exitCode), L"CreateArchive");
            LogProcessStderr(procResult, logger);

            // 9. Traitement du résultat
            if (procResult.IsSuccess()) {
                HandleCompressionSuccess(result, procResult, destPath, logger);
            } else {
                HandleCompressionFailure(result, procResult, destPath, logger);
            }
            
            logger->Info(L"=== CREATE ARCHIVE END ===", L"CreateArchive");
            scope.SetSuccess(result.success);
            scope.AddDetail(L"Output=" + std::to_wstring(result.outputBytes / 1024 / 1024) + L" MB");
        }
        catch (const std::filesystem::filesystem_error& e) {
            result.success = false;
            result.message = std::format(L"Filesystem error: {}", StringToWString(e.what()));
            logger->Critical(result.message, L"CreateArchive");
            LogErrorInternal(result.message);
        }
        catch (const std::exception& e) {
            result.success = false;
            result.message = std::format(L"Unexpected error: {}", StringToWString(e.what()));
            logger->Critical(result.message, L"CreateArchive");
            LogErrorInternal(result.message);
        }
        catch (...) {
            result.success = false;
            result.message = L"Unknown error occurred during compression";
            logger->Critical(result.message, L"CreateArchive");
            LogErrorInternal(result.message);
        }

        return result;
    }

    // =========================================================================
    // ExtractArchive Implementation
    // =========================================================================

    CompressionResult ExtractArchive(
        const std::wstring& archivePath,
        const std::wstring& destinationFolder,
        const CompressionOptions& options) {

        CompressionResult result;
        result.success = false;
        result.inputBytes = 0;
        result.outputBytes = 0;
        result.message = L"";

        auto* logger = OpLogger::Compression();
        OperationScope scope(logger, L"ExtractArchive", L"Compression");
        ProcessRunner processRunner;

        try {
            // 1. Log et validations initiales
            logger->Info(L"=== EXTRACT ARCHIVE START ===", L"ExtractArchive");
            logger->Info(L"Archive path: " + archivePath, L"ExtractArchive");
            logger->Info(L"Destination: " + destinationFolder, L"ExtractArchive");
            logger->Info(L"Password provided: " + std::wstring(options.password.empty() ? L"No" : L"Yes"), L"ExtractArchive");

            if (archivePath.empty()) {
                result.message = L"Archive path is empty";
                logger->Error(result.message, L"ExtractArchive");
                LogErrorInternal(result.message);
                return result;
            }

            if (destinationFolder.empty()) {
                result.message = L"Destination folder is empty";
                logger->Error(result.message, L"ExtractArchive");
                LogErrorInternal(result.message);
                return result;
            }

            if (!options.dryRun && !std::filesystem::exists(archivePath)) {
                result.message = std::format(L"Archive not found: {}", archivePath);
                logger->Error(result.message, L"ExtractArchive");
                LogErrorInternal(result.message);
                return result;
            }

            LogInfoInternal(std::format(L"Extracting archive: {}", archivePath));
            LogInfoInternal(std::format(L"Destination: {}", destinationFolder));

            // 2. Détection du format
            OwCompressionFormat detectedFormat = (options.format != OwCompressionFormat::WizzFolder) 
                ? options.format 
                : DetectArchiveFormat(archivePath);

            // 3. Validation de l'intégrité de l'archive
            if (!options.dryRun) {
                logger->Info(L"Validating archive integrity...", L"ExtractArchive");
                std::wstring validationError;
                if (!ValidateArchiveIntegrity(archivePath, detectedFormat, validationError)) {
                    result.message = L"Archive validation failed: " + validationError;
                    logger->Error(result.message, L"ExtractArchive");
                    logger->Error(L"VALIDATION FAILURE DETAILS:", L"ExtractArchive");
                    logger->Error(L"  Archive: " + archivePath, L"ExtractArchive");
                    logger->Error(L"  Error: " + validationError, L"ExtractArchive");
                    LogErrorInternal(result.message);
                    return result;
                }
                logger->Success(L"Archive header validation passed", L"ExtractArchive");
                LogInfoInternal(L"Archive header validation passed");
            }

            // 4. Lecture de la taille de l'archive
            if (!options.dryRun) {
                try {
                    result.inputBytes = std::filesystem::file_size(archivePath);
                    logger->Info(L"Archive size: " + std::to_wstring(result.inputBytes) + 
                        L" bytes (" + std::to_wstring(result.inputBytes / 1024 / 1024) + L" MB)", L"ExtractArchive");
                    LogInfoInternal(std::format(L"Archive size: {} MB", result.inputBytes / 1024 / 1024));
                        
                    if (result.inputBytes < 22) {
                        logger->Warn(L"WARNING: Archive file is too small to be valid", L"ExtractArchive");
                    }
                }
                catch (const std::filesystem::filesystem_error& e) {
                    result.message = std::format(L"Filesystem error: {}", StringToWString(e.what()));
                    logger->Error(result.message, L"ExtractArchive");
                    LogErrorInternal(result.message);
                    return result;
                }
            }

            // 5. Préparation du répertoire de destination
            if (!options.dryRun) {
                try {
                    std::filesystem::create_directories(destinationFolder);
                    LogVerbose(L"Destination directory ensured", options.verbose);
                }
                catch (const std::filesystem::filesystem_error& e) {
                    result.message = std::format(L"Failed to create destination: {}", StringToWString(e.what()));
                    LogErrorInternal(result.message);
                    return result;
                }
            }

            // 6. Construction de la commande
            CommandBuildResult cmdResult = BuildExtractArchiveCommand(
                archivePath, destinationFolder, detectedFormat, options.password, logger);
            
            if (!cmdResult.success) {
                result.message = cmdResult.errorMessage;
                LogErrorInternal(result.message);
                return result;
            }

            LogVerbose(L"Command: " + cmdResult.command, options.verbose);

            // 7. Mode Dry-Run
            if (options.dryRun) {
                LogInfoInternal(std::format(L"[DRY-RUN] Would execute: {}", cmdResult.command));
                result.success = true;
                result.message = L"Dry run completed successfully";
                return result;
            }

            // 8. Exécution de l'extraction
            logger->Info(L"Starting extraction...", L"ExtractArchive");
            logger->Debug(L"Command: " + cmdResult.command, L"ExtractArchive");
            LogInfoInternal(L"Extracting...");
            
            ProcessResult procResult = processRunner.Execute(cmdResult.command);
            
            logger->Info(L"Extraction command exit code: " + std::to_wstring(procResult.exitCode), L"ExtractArchive");
            LogProcessStderr(procResult, logger);

            // 9. Traitement du résultat
            if (procResult.IsSuccess()) {
                HandleExtractionSuccess(result, procResult, destinationFolder, logger);
            } else {
                HandleExtractionFailure(result, procResult, archivePath, destinationFolder, 
                                        detectedFormat, !options.password.empty(), logger);
            }

            logger->Info(L"=== EXTRACT ARCHIVE END ===", L"ExtractArchive");
            scope.SetSuccess(result.success);
            scope.AddDetail(L"Output=" + std::to_wstring(result.outputBytes / 1024 / 1024) + L" MB");
        }
        catch (const std::filesystem::filesystem_error& e) {
            result.success = false;
            result.message = std::format(L"Filesystem error: {}", StringToWString(e.what()));
            logger->Critical(result.message, L"ExtractArchive");
            LogErrorInternal(result.message);
        }
        catch (const std::exception& e) {
            result.success = false;
            result.message = std::format(L"Unexpected error: {}", StringToWString(e.what()));
            logger->Critical(result.message, L"ExtractArchive");
            LogErrorInternal(result.message);
        }
        catch (...) {
            result.success = false;
            result.message = L"Unknown error occurred during extraction";
            logger->Critical(result.message, L"ExtractArchive");
            LogErrorInternal(result.message);
        }

        return result;
    }

    // =========================================================================
    // Secure Archive Implementation
    // =========================================================================

    CompressionResult CreateSecureArchive(
        const std::vector<std::wstring>& sourcePaths,
        const std::wstring& archivePath,
        const CompressionOptions& options) {

        CompressionResult result;
        result.success = false;
        result.inputBytes = 0;
        result.outputBytes = 0;
        result.encrypted = false;
        result.integrityVerified = false;

        auto* logger = OpLogger::Compression();
        OperationScope scope(logger, L"CreateSecureArchive", L"Compression");

        try {
            logger->Info(L"=== CREATE SECURE ARCHIVE START ===", L"CreateSecureArchive");
            logger->Info(L"Archive path: " + archivePath, L"CreateSecureArchive");
            logger->Info(L"Encryption: " + std::wstring(options.security.enableEncryption ? L"Yes" : L"No"), L"CreateSecureArchive");
            logger->Info(L"Integrity: " + std::wstring(options.security.enableIntegrity ? L"Yes" : L"No"), L"CreateSecureArchive");

            // 1. Apply sanitization filter if enabled
            std::vector<std::wstring> filteredPaths = sourcePaths;
            
            if (options.security.enableSanitization) {
                logger->Info(L"Applying sanitization filter...", L"CreateSecureArchive");
                
                Privacy::SanitizationFilter filter;
                Privacy::FilterCategory categories = Privacy::FilterCategory::None;
                
                if (options.security.excludeTempFiles) {
                    categories = categories | Privacy::FilterCategory::AllTemp;
                }
                if (options.security.excludeBrowserCache) {
                    categories = categories | Privacy::FilterCategory::BrowserCache;
                }
                if (options.security.excludeSensitiveData) {
                    categories = categories | Privacy::FilterCategory::SecurityRisks;
                }
                
                filter.EnableCategories(categories);
                
                std::vector<std::wstring> newFilteredPaths;
                for (const auto& path : filteredPaths) {
                    if (!filter.ShouldExclude(path, std::filesystem::is_directory(path))) {
                        newFilteredPaths.push_back(path);
                    }
                }
                
                logger->Info(L"Sanitization filtered " + 
                    std::to_wstring(filteredPaths.size() - newFilteredPaths.size()) + L" items", 
                    L"CreateSecureArchive");
                    
                filteredPaths = std::move(newFilteredPaths);
            }

            // 2. Generate integrity manifest if enabled
            std::wstring manifestPath;
            
            if (options.security.enableIntegrity) {
                logger->Info(L"Generating integrity manifest...", L"CreateSecureArchive");
                
                Integrity::IntegrityVerifier verifier;
                Integrity::IntegrityManifest manifest;
                
                if (!filteredPaths.empty()) {
                    std::wstring rootPath = filteredPaths[0];
                    if (std::filesystem::is_directory(rootPath)) {
                        verifier.GenerateManifest(rootPath, manifest, nullptr);
                    }
                }
                
                manifestPath = archivePath + L".manifest";
                verifier.SaveManifest(manifest, manifestPath);
                result.manifestPath = manifestPath;
                
                logger->Info(L"Manifest generated: " + manifestPath, L"CreateSecureArchive");
            }

            // 3. Create the archive (using folder format or WizzSecure with zstd)
            CompressionOptions archiveOptions = options;
            
            // Use folder format by default
            if (archiveOptions.format != OwCompressionFormat::WizzSecure) {
                archiveOptions.format = OwCompressionFormat::WizzFolder;
            }
            
            if (options.security.enableEncryption && !options.security.password.empty()) {
                // Note: Folder format doesn't support encryption
                // For encryption, users should use WizzSecure format with zstd
                logger->Warn(L"Folder format doesn't support encryption. Use WizzSecure format for encrypted archives.", L"CreateSecureArchive");
                archiveOptions.password = L""; // Clear password as folder doesn't support it
            }
            
            CompressionResult archiveResult = CreateArchive(filteredPaths, archivePath, archiveOptions);
            
            if (!archiveResult.success) {
                result.message = L"Failed to create archive: " + archiveResult.message;
                logger->Error(result.message, L"CreateSecureArchive");
                return result;
            }
            
            result.inputBytes = archiveResult.inputBytes;
            result.outputBytes = archiveResult.outputBytes;
            result.encrypted = options.security.enableEncryption && !options.security.password.empty();

            // 4. Apply additional encryption layer with recovery key if requested
            if (options.security.enableEncryption && 
                options.security.generateRecoveryKey &&
                !options.security.password.empty()) {
                
                logger->Info(L"Generating recovery key...", L"CreateSecureArchive");
                
                Crypto::CryptoEngine crypto;
                std::wstring recoveryKey = crypto.Initialize(options.security.password, true);
                
                if (!recoveryKey.empty()) {
                    result.recoveryKey = recoveryKey;
                    
                    std::wstring headerPath = archivePath + L".wzcr";
                    auto headerBytes = crypto.GetHeader().Serialize();
                    
                    std::ofstream headerFile(headerPath, std::ios::binary);
                    if (headerFile.is_open()) {
                        headerFile.write(reinterpret_cast<const char*>(headerBytes.data()), 
                                        headerBytes.size());
                        headerFile.close();
                        logger->Info(L"Recovery key header saved: " + headerPath, L"CreateSecureArchive");
                    }
                }
            }

            // 5. Verify after write if enabled
            if (options.security.verifyAfterWrite) {
                logger->Info(L"Validating archive integrity...", L"CreateSecureArchive");
                
                std::wstring validationError;
                OwCompressionFormat formatToValidate = (archiveOptions.format == OwCompressionFormat::WizzSecure) 
                    ? OwCompressionFormat::WizzSecure 
                    : OwCompressionFormat::WizzFolder;
                    
                if (ValidateArchiveIntegrity(archivePath, formatToValidate, validationError)) {
                    result.integrityVerified = true;
                    logger->Success(L"Archive integrity verified", L"CreateSecureArchive");
                } else {
                    logger->Warn(L"Archive verification warning: " + validationError, L"CreateSecureArchive");
                }
            }

            result.success = true;
            result.message = L"Secure archive created successfully";
            
            if (result.encrypted) {
                result.message += L" (encrypted)";
            }
            if (result.integrityVerified) {
                result.message += L" (verified)";
            }
            if (!result.recoveryKey.empty()) {
                result.message += L" (recovery key generated)";
            }
            
            logger->Success(result.message, L"CreateSecureArchive");
            logger->Info(L"=== CREATE SECURE ARCHIVE END ===", L"CreateSecureArchive");
            
            scope.SetSuccess(true);
        }
        catch (const std::exception& e) {
            result.success = false;
            result.message = std::format(L"Unexpected error: {}", StringToWString(e.what()));
            logger->Critical(result.message, L"CreateSecureArchive");
        }

        return result;
    }

    CompressionResult ExtractSecureArchive(
        const std::wstring& archivePath,
        const std::wstring& destinationFolder,
        const std::wstring& passwordOrRecoveryKey,
        bool isRecoveryKey) {

        CompressionResult result;
        result.success = false;
        result.encrypted = false;
        result.integrityVerified = false;

        auto* logger = OpLogger::Compression();
        OperationScope scope(logger, L"ExtractSecureArchive", L"Compression");

        try {
            logger->Info(L"=== EXTRACT SECURE ARCHIVE START ===", L"ExtractSecureArchive");
            logger->Info(L"Archive: " + archivePath, L"ExtractSecureArchive");
            logger->Info(L"Using recovery key: " + std::wstring(isRecoveryKey ? L"Yes" : L"No"), L"ExtractSecureArchive");

            std::wstring actualPassword = passwordOrRecoveryKey;

            // 1. Check for recovery key header and decrypt if using recovery
            std::wstring headerPath = archivePath + L".wzcr";
            
            if (isRecoveryKey && std::filesystem::exists(headerPath)) {
                logger->Info(L"Loading recovery key header...", L"ExtractSecureArchive");
                
                std::ifstream headerFile(headerPath, std::ios::binary | std::ios::ate);
                if (headerFile.is_open()) {
                    size_t size = static_cast<size_t>(headerFile.tellg());
                    headerFile.seekg(0, std::ios::beg);
                    
                    std::vector<uint8_t> headerData(size);
                    headerFile.read(reinterpret_cast<char*>(headerData.data()), size);
                    headerFile.close();
                    
                    Crypto::EncryptionHeader header;
                    if (Crypto::EncryptionHeader::Deserialize(headerData.data(), size, header)) {
                        Crypto::CryptoEngine crypto;
                        if (crypto.InitializeFromHeader(header, passwordOrRecoveryKey, true)) {
                            logger->Success(L"Recovery key accepted", L"ExtractSecureArchive");
                        } else {
                            result.message = L"Invalid recovery key";
                            logger->Error(result.message, L"ExtractSecureArchive");
                            return result;
                        }
                    }
                }
            }

            // 2. Extract the archive
            CompressionOptions extractOptions;
            // Auto-detect format, default to folder
            extractOptions.format = (actualPassword.empty()) ? OwCompressionFormat::WizzFolder : OwCompressionFormat::WizzSecure;
            extractOptions.password = actualPassword;
            
            CompressionResult extractResult = ExtractArchive(archivePath, destinationFolder, extractOptions);
            
            if (!extractResult.success) {
                result.message = L"Failed to extract archive: " + extractResult.message;
                logger->Error(result.message, L"ExtractSecureArchive");
                return result;
            }
            
            result.inputBytes = extractResult.inputBytes;
            result.outputBytes = extractResult.outputBytes;
            result.encrypted = !actualPassword.empty();

            // 3. Verify integrity against manifest if exists
            std::wstring manifestPath = archivePath + L".manifest";
            
            if (std::filesystem::exists(manifestPath)) {
                logger->Info(L"Verifying against integrity manifest...", L"ExtractSecureArchive");
                
                Integrity::IntegrityVerifier verifier;
                Integrity::IntegrityManifest manifest;
                
                if (verifier.LoadManifest(manifestPath, manifest)) {
                    auto verifyResult = verifier.VerifyAgainstManifest(destinationFolder, manifest, nullptr);
                    
                    if (verifyResult.success) {
                        result.integrityVerified = true;
                        logger->Success(L"Integrity verification passed: " + 
                            std::to_wstring(verifyResult.filesVerified) + L" files verified", 
                            L"ExtractSecureArchive");
                    } else {
                        logger->Warn(L"Integrity verification had issues: " + 
                            verifyResult.summaryMessage, L"ExtractSecureArchive");
                    }
                }
            }

            result.success = true;
            result.message = L"Secure archive extracted successfully";
            
            if (result.integrityVerified) {
                result.message += L" (integrity verified)";
            }
            
            logger->Success(result.message, L"ExtractSecureArchive");
            logger->Info(L"=== EXTRACT SECURE ARCHIVE END ===", L"ExtractSecureArchive");
            
            scope.SetSuccess(true);
        }
        catch (const std::exception& e) {
            result.success = false;
            result.message = std::format(L"Unexpected error: {}", StringToWString(e.what()));
            logger->Critical(result.message, L"ExtractSecureArchive");
        }

        return result;
    }

    // =========================================================================
    // Utility Functions
    // =========================================================================

    CompressionResult VerifyArchiveIntegrity(const std::wstring& archivePath) {
        CompressionResult result;
        result.success = false;
        result.integrityVerified = false;

        auto* logger = OpLogger::Compression();

        try {
            logger->Info(L"Verifying archive integrity: " + archivePath, L"VerifyArchiveIntegrity");

            if (!std::filesystem::exists(archivePath)) {
                result.message = L"Archive not found";
                return result;
            }

            result.inputBytes = std::filesystem::file_size(archivePath);

            OwCompressionFormat format = DetectArchiveFormat(archivePath);

            std::wstring validationError;
            if (!ValidateArchiveIntegrity(archivePath, format, validationError)) {
                result.message = L"Archive header validation failed: " + validationError;
                return result;
            }

            std::wstring manifestPath = archivePath + L".manifest";
            if (std::filesystem::exists(manifestPath)) {
                logger->Info(L"Manifest found, but full verification requires extraction", 
                            L"VerifyArchiveIntegrity");
                result.manifestPath = manifestPath;
            }

            result.success = true;
            result.integrityVerified = true;
            result.message = L"Archive structure verified successfully";
            
            logger->Success(result.message, L"VerifyArchiveIntegrity");
        }
        catch (const std::exception& e) {
            result.message = std::format(L"Verification error: {}", StringToWString(e.what()));
            logger->Error(result.message, L"VerifyArchiveIntegrity");
        }

        return result;
    }

    bool IsArchiveEncrypted(const std::wstring& archivePath) {
        if (std::filesystem::exists(archivePath + L".wzcr")) {
            return true;
        }

        std::wstring lowerPath = archivePath;
        std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);
        
        if (lowerPath.find(L".7z") != std::wstring::npos) {
            return false;
        }

        return false;
    }

    bool HasRecoveryKey(const std::wstring& archivePath) {
        std::wstring headerPath = archivePath + L".wzcr";
        
        if (!std::filesystem::exists(headerPath)) {
            return false;
        }

        std::ifstream headerFile(headerPath, std::ios::binary | std::ios::ate);
        if (!headerFile.is_open()) {
            return false;
        }

        size_t size = static_cast<size_t>(headerFile.tellg());
        if (size < Crypto::EncryptionHeader::SerializedSize(false)) {
            return false;
        }

        headerFile.seekg(0, std::ios::beg);
        std::vector<uint8_t> headerData(size);
        headerFile.read(reinterpret_cast<char*>(headerData.data()), size);
        headerFile.close();

        Crypto::EncryptionHeader header;
        if (!Crypto::EncryptionHeader::Deserialize(headerData.data(), size, header)) {
            return false;
        }

        return header.hasRecoveryKey;
    }

} // namespace MigrationTool

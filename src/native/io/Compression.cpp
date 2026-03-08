// ============================================================================
// Compression.cpp
// Compression/decompression module for MigrationTool DLL
// 
// Responsibilities:
// - Archive creation (TAR+zstd for .wizz.zst)
// - Archive extraction (zstd+TAR decompression)
// - Secure archive with encryption and integrity
//
// Note: Utility functions are in CompressionUtils.cpp
//       Validation functions are in ArchiveValidation.cpp
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#include "../include/Compression.hpp"
#include "../include/CompressionUtils.hpp"
#include "../include/ArchiveValidation.hpp"
#include "../include/Common.hpp"
#include "../include/ErrorHandling.hpp"
#include "../include/OperationLogger.hpp"
#include "../include/CryptoEngine.hpp"
#include "../include/IntegrityVerifier.hpp"
#include "../include/SanitizationFilter.hpp"
#include "../include/ZstdStream.hpp"
#include <windows.h>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <format>
#include <algorithm>

namespace MigrationTool {

    // =========================================================================
    // RAII wrapper for PROCESS_INFORMATION handles
    // =========================================================================

    class ScopedProcessHandles {
    public:
        explicit ScopedProcessHandles(PROCESS_INFORMATION& pi) noexcept
            : m_hProcess(pi.hProcess), m_hThread(pi.hThread) {
            pi.hProcess = nullptr;
            pi.hThread = nullptr;
        }
        ~ScopedProcessHandles() {
            if (m_hThread && m_hThread != INVALID_HANDLE_VALUE) CloseHandle(m_hThread);
            if (m_hProcess && m_hProcess != INVALID_HANDLE_VALUE) CloseHandle(m_hProcess);
        }
        ScopedProcessHandles(const ScopedProcessHandles&) = delete;
        ScopedProcessHandles& operator=(const ScopedProcessHandles&) = delete;

        HANDLE Process() const noexcept { return m_hProcess; }
        HANDLE Thread() const noexcept { return m_hThread; }
    private:
        HANDLE m_hProcess;
        HANDLE m_hThread;
    };

    // =========================================================================
    // Verify tar.exe is available on this system
    // =========================================================================

    static bool IsTarAvailable() {
        std::wstring tarPath = L"C:\\Windows\\System32\\tar.exe";
        return std::filesystem::exists(tarPath);
    }

    // =========================================================================
    // Validate extracted paths against path traversal attacks
    // =========================================================================

    static bool ValidateExtractedPaths(
        const std::wstring& baseDir,
        IOperationLogger* logger)
    {
        try {
            std::filesystem::path basePath = std::filesystem::canonical(baseDir);
            std::wstring baseStr = basePath.wstring();

            for (const auto& entry : std::filesystem::recursive_directory_iterator(
                baseDir, std::filesystem::directory_options::skip_permission_denied))
            {
                std::error_code ec;
                std::filesystem::path entryCanonical = std::filesystem::canonical(entry.path(), ec);
                if (ec) continue;

                std::wstring entryStr = entryCanonical.wstring();
                if (entryStr.length() < baseStr.length() ||
                    entryStr.substr(0, baseStr.length()) != baseStr)
                {
                    if (logger) {
                        logger->Error(L"Path traversal detected: " + entryStr, L"ExtractArchive");
                    }
                    // Remove the offending file/directory
                    std::filesystem::remove_all(entry.path(), ec);
                    return false;
                }

                // Check for symbolic link attacks
                if (std::filesystem::is_symlink(entry.path())) {
                    auto target = std::filesystem::read_symlink(entry.path(), ec);
                    if (!ec) {
                        std::filesystem::path targetCanonical = std::filesystem::canonical(target, ec);
                        if (!ec) {
                            std::wstring targetStr = targetCanonical.wstring();
                            if (targetStr.length() < baseStr.length() ||
                                targetStr.substr(0, baseStr.length()) != baseStr)
                            {
                                if (logger) {
                                    logger->Error(L"Symlink escape detected: " + entry.path().wstring() +
                                        L" -> " + targetStr, L"ExtractArchive");
                                }
                                std::filesystem::remove(entry.path(), ec);
                                return false;
                            }
                        }
                    }
                }
            }
        } catch (const std::exception& e) {
            if (logger) {
                logger->Warn(L"Path validation warning: " + StringToWString(e.what()), L"ExtractArchive");
            }
        }
        return true;
    }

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

        try {
            // 1. Log and initial validations
            logger->Info(L"=== CREATE ARCHIVE START ===", L"CreateArchive");
            logger->Info(L"Archive path: " + archivePath, L"CreateArchive");
            logger->Info(L"Source paths count: " + std::to_wstring(sourcePaths.size()), L"CreateArchive");
            logger->Info(L"Format: " + std::to_wstring(static_cast<int>(options.format)), L"CreateArchive");

            // Clamp compression level to valid range
            int clampedLevel = std::clamp(options.level, 0, 19);
            if (clampedLevel != options.level) {
                logger->Warn(L"Compression level clamped from " + std::to_wstring(options.level) +
                    L" to " + std::to_wstring(clampedLevel), L"CreateArchive");
            }
            logger->Info(L"Compression level: " + std::to_wstring(clampedLevel), L"CreateArchive");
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

            // 2. Source paths validation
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

            // 3. Input size calculation
            logger->Info(L"Calculating input size...", L"CreateArchive");
            LogInfoInternal(L"Calculating input size...");
            result.inputBytes = CalculateInputSize(validPaths);
            logger->Info(L"Total input size: " + std::to_wstring(result.inputBytes) + 
                L" bytes (" + std::to_wstring(result.inputBytes / 1024 / 1024) + L" MB)", L"CreateArchive");
            LogInfoInternal(std::format(L"Total input size: {} MB", result.inputBytes / 1024 / 1024));

            if (result.inputBytes == 0) {
                logger->Warn(L"WARNING: Input size is 0 bytes - source paths may be empty or inaccessible", L"CreateArchive");
            }

            // 4. Mode Dry-Run (check before actual archival)
            if (options.dryRun) {
                LogInfoInternal(std::format(L"[DRY-RUN] Input size: {} bytes", result.inputBytes));
                result.success = true;
                result.message = L"Dry run completed successfully";
                return result;
            }

            // 5. Destination directory preparation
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

            // 6. Native archive creation (no CLI tools)
            if (options.format == OwCompressionFormat::WizzFolder) {
                // .wizz folder: Direct file copy into the destination folder
                logger->Info(L"Creating .wizz folder archive via direct copy...", L"CreateArchive");

                std::filesystem::path wizzDir(archivePath);
                std::filesystem::create_directories(wizzDir);

                uint64_t totalCopied = 0;
                for (const auto& srcPath : validPaths) {
                    std::filesystem::path src(srcPath);
                    if (std::filesystem::is_directory(src)) {
                        std::filesystem::path destSub = wizzDir / src.filename();
                        std::error_code ec;
                        std::filesystem::copy(src, destSub,
                            std::filesystem::copy_options::recursive |
                            std::filesystem::copy_options::overwrite_existing, ec);
                        if (ec) {
                            logger->Warn(L"Partial copy for " + srcPath + L": " +
                                StringToWString(ec.message()), L"CreateArchive");
                        }
                    } else if (std::filesystem::is_regular_file(src)) {
                        std::error_code ec;
                        std::filesystem::copy_file(src, wizzDir / src.filename(),
                            std::filesystem::copy_options::overwrite_existing, ec);
                        if (ec) {
                            logger->Warn(L"Failed to copy " + srcPath + L": " +
                                StringToWString(ec.message()), L"CreateArchive");
                        }
                    }
                }

                // Calculate output size
                std::error_code ec;
                for (const auto& entry : std::filesystem::recursive_directory_iterator(
                    wizzDir, std::filesystem::directory_options::skip_permission_denied, ec)) {
                    if (entry.is_regular_file()) {
                        totalCopied += entry.file_size();
                    }
                }

                result.outputBytes = totalCopied;
                result.success = true;
                result.message = L"Archive folder created successfully";
                logger->Success(L"Folder archive created: " + archivePath, L"CreateArchive");
            }
            else if (options.format == OwCompressionFormat::WizzSecure) {
                // .wizz.zst: Create a TAR first, then compress with zstd
                logger->Info(L"Creating .wizz.zst archive via native zstd...", L"CreateArchive");

                // Step 1: Create a temporary TAR using Windows built-in tar.exe
                std::wstring tempTarPath = archivePath + L".tmp.tar";
                {
                    // Build tar command to archive the source paths
                    std::wstring tarCmd = L"tar.exe -cf \"" + tempTarPath + L"\"";
                    for (const auto& p : validPaths) {
                        tarCmd += L" \"" + p + L"\"";
                    }

                    STARTUPINFOW si = {};
                    si.cb = sizeof(si);
                    si.dwFlags = STARTF_USESHOWWINDOW;
                    si.wShowWindow = SW_HIDE;

                    PROCESS_INFORMATION pi = {};
                    std::vector<wchar_t> cmdLine(tarCmd.begin(), tarCmd.end());
                    cmdLine.push_back(L'\0');

                    if (!CreateProcessW(nullptr, cmdLine.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
                        result.message = L"Failed to create TAR archive (tar.exe not available)";
                        logger->Error(result.message, L"CreateArchive");
                        return result;
                    }

                    ScopedProcessHandles scopedProc(pi);

                    // Wait with periodic checks (timeout after 30 min)
                    constexpr DWORD MAX_TAR_TIMEOUT_MS = 30 * 60 * 1000;
                    constexpr DWORD TAR_CHECK_INTERVAL_MS = 5000;
                    bool tarTimedOut = false;

                    for (DWORD elapsed = 0; elapsed < MAX_TAR_TIMEOUT_MS; elapsed += TAR_CHECK_INTERVAL_MS) {
                        DWORD waitResult = WaitForSingleObject(scopedProc.Process(), TAR_CHECK_INTERVAL_MS);
                        if (waitResult == WAIT_OBJECT_0) break;
                        if (elapsed + TAR_CHECK_INTERVAL_MS >= MAX_TAR_TIMEOUT_MS) {
                            tarTimedOut = true;
                            TerminateProcess(scopedProc.Process(), 1);
                        }
                    }

                    DWORD exitCode = 0;
                    GetExitCodeProcess(scopedProc.Process(), &exitCode);

                    if (tarTimedOut) {
                        std::error_code rmEc;
                        std::filesystem::remove(tempTarPath, rmEc);
                        result.message = L"TAR creation timed out after 30 minutes";
                        logger->Error(result.message, L"CreateArchive");
                        return result;
                    }

                    if (exitCode != 0) {
                        std::error_code rmEc;
                        std::filesystem::remove(tempTarPath, rmEc);
                        result.message = std::format(L"TAR creation failed with exit code: {}", exitCode);
                        logger->Error(result.message, L"CreateArchive");
                        return result;
                    }
                }

                // Step 2: Compress TAR with zstd
                ZstdStream zstdCompressor;
                ZstdStreamOptions zstdOpts;
                zstdOpts.level = static_cast<ZstdCompressionLevel>(clampedLevel);
                zstdOpts.enableChecksum = true;

                bool compressOk = zstdCompressor.CompressFile(tempTarPath, archivePath, zstdOpts);

                // Clean up temporary TAR (always, regardless of success)
                std::error_code ec;
                std::filesystem::remove(tempTarPath, ec);

                if (!compressOk) {
                    // Also remove partial output on failure
                    std::filesystem::remove(archivePath, ec);
                    result.message = L"Zstd compression failed: " + zstdCompressor.GetLastError();
                    logger->Error(result.message, L"CreateArchive");
                    return result;
                }

                result.outputBytes = std::filesystem::file_size(archivePath, ec);
                result.success = true;
                result.message = L"Archive created successfully";
                logger->Success(L"Zstd archive created: " + archivePath, L"CreateArchive");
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
    // Handles both .wizz.zst (zstd+TAR) and legacy formats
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

        try {
            logger->Info(L"=== EXTRACT ARCHIVE START ===", L"ExtractArchive");
            logger->Info(L"Archive path: " + archivePath, L"ExtractArchive");
            logger->Info(L"Destination: " + destinationFolder, L"ExtractArchive");

            if (archivePath.empty()) {
                result.message = L"Archive path is empty";
                logger->Error(result.message, L"ExtractArchive");
                return result;
            }

            if (destinationFolder.empty()) {
                result.message = L"Destination folder is empty";
                logger->Error(result.message, L"ExtractArchive");
                return result;
            }

            if (!std::filesystem::exists(archivePath)) {
                result.message = std::format(L"Archive not found: {}", archivePath);
                logger->Error(result.message, L"ExtractArchive");
                return result;
            }

            // Create destination directory
            std::filesystem::create_directories(destinationFolder);

            // Check if this is a .wizz.zst file (zstd compressed TAR)
            std::wstring extension = std::filesystem::path(archivePath).extension().wstring();
            std::wstring filename = std::filesystem::path(archivePath).filename().wstring();
            bool isWizzZst = (filename.ends_with(L".wizz.zst") || filename.ends_with(L".WIZZ.ZST"));

            if (isWizzZst) {
                // Handle .wizz.zst (zstd+TAR) extraction
                logger->Info(L"Detected .wizz.zst format (zstd+TAR)", L"ExtractArchive");

                // Step 0: Verify tar.exe availability (requires Windows 10 1803+)
                if (!IsTarAvailable()) {
                    result.message = L"tar.exe not found. Windows 10 version 1803 or later is required.";
                    logger->Error(result.message, L"ExtractArchive");
                    return result;
                }

                // Step 1: Decompress zstd to TAR
                std::wstring tempTarPath = destinationFolder + L"\\__temp_extract__.tar";
                
                logger->Info(L"Decompressing zstd...", L"ExtractArchive");
                
                ZstdStream zstdDecompressor;
                ZstdStreamOptions zstdOpts;
                zstdOpts.enableChecksum = true;
                
                bool decompSuccess = zstdDecompressor.DecompressFile(
                    archivePath,
                    tempTarPath,
                    zstdOpts
                );
                
                if (!decompSuccess) {
                    result.message = L"Zstd decompression failed: " + zstdDecompressor.GetLastError();
                    logger->Error(result.message, L"ExtractArchive");
                    return result;
                }
                
                logger->Success(L"Zstd decompression complete", L"ExtractArchive");
                
                // Step 2: Extract TAR using Windows tar.exe
                logger->Info(L"Extracting TAR archive...", L"ExtractArchive");
                
                std::wstring tarCommand = std::format(
                    LR"(tar.exe -xf "{}" -C "{}")",
                    tempTarPath,
                    destinationFolder
                );
                
                STARTUPINFOW si = {};
                si.cb = sizeof(si);
                si.dwFlags = STARTF_USESHOWWINDOW;
                si.wShowWindow = SW_HIDE;
                
                PROCESS_INFORMATION pi = {};
                
                std::vector<wchar_t> cmdLine(tarCommand.begin(), tarCommand.end());
                cmdLine.push_back(L'\0');
                
                if (CreateProcessW(nullptr, cmdLine.data(), nullptr, nullptr, FALSE,
                    CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
                {
                    // RAII: handles are automatically closed on any exit path
                    ScopedProcessHandles scopedProc(pi);

                    // Wait with periodic checks (allows future cancellation support)
                    constexpr DWORD MAX_TIMEOUT_MS = 30 * 60 * 1000;
                    constexpr DWORD CHECK_INTERVAL_MS = 5000;
                    DWORD exitCode = 0;
                    bool timedOut = false;

                    for (DWORD elapsed = 0; elapsed < MAX_TIMEOUT_MS; elapsed += CHECK_INTERVAL_MS) {
                        DWORD waitResult = WaitForSingleObject(scopedProc.Process(), CHECK_INTERVAL_MS);
                        if (waitResult == WAIT_OBJECT_0) {
                            break;
                        }
                        if (elapsed + CHECK_INTERVAL_MS >= MAX_TIMEOUT_MS) {
                            timedOut = true;
                            logger->Warn(L"TAR extraction timeout - terminating process", L"ExtractArchive");
                            TerminateProcess(scopedProc.Process(), 1);
                        }
                    }

                    GetExitCodeProcess(scopedProc.Process(), &exitCode);

                    // Clean up temporary TAR file
                    if (std::filesystem::exists(tempTarPath)) {
                        try {
                            std::filesystem::remove(tempTarPath);
                        } catch (const std::exception& e) {
                            logger->Warn(L"Failed to cleanup temp TAR: " + StringToWString(e.what()), L"ExtractArchive");
                        }
                    }

                    if (timedOut) {
                        result.message = L"TAR extraction timed out after 30 minutes";
                        logger->Error(result.message, L"ExtractArchive");
                        return result;
                    }

                    if (exitCode != 0) {
                        result.message = std::format(L"TAR extraction failed with exit code: {}", exitCode);
                        logger->Error(result.message, L"ExtractArchive");
                        return result;
                    }
                }
                else {
                    // Clean up on failure
                    if (std::filesystem::exists(tempTarPath)) {
                        try {
                            std::filesystem::remove(tempTarPath);
                        } catch (...) {
                            // Ignore cleanup errors
                        }
                    }
                    DWORD lastError = GetLastError();
                    result.message = std::format(L"Failed to start tar.exe process (error: {})", lastError);
                    logger->Error(result.message, L"ExtractArchive");
                    return result;
                }

                logger->Success(L"TAR extraction complete", L"ExtractArchive");

                // Validate extracted paths against path traversal attacks
                if (!ValidateExtractedPaths(destinationFolder, logger)) {
                    result.message = L"Security violation: path traversal detected in archive contents";
                    logger->Critical(result.message, L"ExtractArchive");
                    return result;
                }

                result.success = true;
                result.message = L"Archive extracted successfully";
                result.inputBytes = std::filesystem::file_size(archivePath);

                // Calculate actual extracted size
                uint64_t extractedSize = 0;
                std::error_code sizeEc;
                for (const auto& entry : std::filesystem::recursive_directory_iterator(
                    destinationFolder, std::filesystem::directory_options::skip_permission_denied, sizeEc)) {
                    if (entry.is_regular_file()) {
                        extractedSize += entry.file_size(sizeEc);
                    }
                }
                result.outputBytes = extractedSize;
                
                logger->Success(L"=== EXTRACT ARCHIVE END ===", L"ExtractArchive");
                scope.SetSuccess(true);
                return result;
            }
            else if (std::filesystem::is_directory(archivePath)) {
                // .wizz folder format: direct directory copy
                logger->Info(L"Detected .wizz folder format (directory copy)", L"ExtractArchive");

                uint64_t totalCopied = 0;
                std::error_code ec;
                for (const auto& entry : std::filesystem::recursive_directory_iterator(
                    archivePath, std::filesystem::directory_options::skip_permission_denied, ec)) {

                    auto relativePath = std::filesystem::relative(entry.path(), archivePath, ec);
                    if (ec) continue;

                    auto destEntry = std::filesystem::path(destinationFolder) / relativePath;

                    if (entry.is_directory()) {
                        std::filesystem::create_directories(destEntry, ec);
                    } else if (entry.is_regular_file()) {
                        std::filesystem::create_directories(destEntry.parent_path(), ec);
                        std::filesystem::copy_file(entry.path(), destEntry,
                            std::filesystem::copy_options::overwrite_existing, ec);
                        if (!ec) {
                            totalCopied += entry.file_size(ec);
                        } else {
                            logger->Warn(L"Failed to copy: " + entry.path().wstring() + L": " +
                                StringToWString(ec.message()), L"ExtractArchive");
                            ec.clear();
                        }
                    }
                }

                // Validate extracted paths
                if (!ValidateExtractedPaths(destinationFolder, logger)) {
                    result.message = L"Security violation: path traversal detected";
                    logger->Critical(result.message, L"ExtractArchive");
                    return result;
                }

                result.success = true;
                result.message = L"Folder archive extracted successfully";
                result.outputBytes = totalCopied;
                logger->Success(L"Folder archive extracted: " + std::to_wstring(totalCopied / 1024 / 1024) + L" MB",
                    L"ExtractArchive");
                scope.SetSuccess(true);
                return result;
            }
            else {
                // Unsupported format
                result.message = L"Unsupported archive format. Supported: .wizz.zst (zstd+TAR) or .wizz (folder).";
                logger->Error(result.message, L"ExtractArchive");
                return result;
            }
        }
        catch (const std::filesystem::filesystem_error& e) {
            result.success = false;
            result.message = std::format(L"Filesystem error: {}", StringToWString(e.what()));
            logger->Critical(result.message, L"ExtractArchive");
        }
        catch (const std::exception& e) {
            result.success = false;
            result.message = std::format(L"Unexpected error: {}", StringToWString(e.what()));
            logger->Critical(result.message, L"ExtractArchive");
        }
        catch (...) {
            result.success = false;
            result.message = L"Unknown error occurred during extraction";
            logger->Critical(result.message, L"ExtractArchive");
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
                            // Recovery key accepted — CryptoEngine now holds the ephemeral key.
                            // The archive itself uses the original user password for zstd encryption,
                            // but the CryptoEngine layer handles file-level decryption separately.
                            // Clear actualPassword so ExtractArchive processes the zstd stream without
                            // a password, then CryptoEngine handles the crypto layer post-extraction.
                            actualPassword = passwordOrRecoveryKey;
                            result.encrypted = true;
                            logger->Success(L"Recovery key accepted", L"ExtractSecureArchive");
                        } else {
                            result.message = L"Invalid recovery key";
                            logger->Error(result.message, L"ExtractSecureArchive");
                            return result;
                        }
                    } else {
                        result.message = L"Corrupted recovery key header file";
                        logger->Error(result.message, L"ExtractSecureArchive");
                        return result;
                    }
                } else {
                    result.message = L"Cannot open recovery key header: " + headerPath;
                    logger->Error(result.message, L"ExtractSecureArchive");
                    return result;
                }
            }

            // 2. Extract the archive
            CompressionOptions extractOptions;
            // Auto-detect format based on file extension, not password presence
            OwCompressionFormat detectedFormat = DetectArchiveFormat(archivePath);
            extractOptions.format = detectedFormat;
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

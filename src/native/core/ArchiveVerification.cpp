// ============================================================================
// ArchiveVerification.cpp
// Implementation of archive integrity verification
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "../include/ArchiveVerification.hpp"
#include "../include/Logging.hpp"
#include "../include/ZstdStream.hpp"
#include <windows.h>
#include <wincrypt.h>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <format>

#pragma comment(lib, "advapi32.lib")

namespace fs = std::filesystem;

namespace MigrationTool {

    // =========================================================================
    // ArchiveVerifier Implementation
    // =========================================================================

    ArchiveVerifyResult ArchiveVerifier::Verify(
        const std::wstring& archivePath,
        VerificationLevel level,
        VerifyProgressCallback progressCallback) {

        ArchiveVerifyResult result;
        auto startTime = std::chrono::high_resolution_clock::now();

        try {
            if (!fs::exists(archivePath)) {
                result.errorMessage = L"Archive file not found";
                return result;
            }

            result.archiveSize = fs::file_size(archivePath);

            // Determine archive type and verify accordingly
            std::wstring lowerPath = archivePath;
            std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);

            bool isZst = lowerPath.ends_with(L".zst") || lowerPath.ends_with(L".wizz.zst");

            if (isZst) {
                // Verify zstd archive
                if (!VerifyZstdHeader(archivePath)) {
                    result.errorMessage = m_lastError;
                    return result;
                }

                if (level >= VerificationLevel::Full) {
                    // Full extraction test
                    auto extractResult = TestExtraction(archivePath, L"", progressCallback);
                    result = extractResult;
                } else {
                    result.success = true;
                    result.verifiedOK = 1;
                    result.totalFiles = 1;
                }
            } else {
                result.errorMessage = L"Unsupported archive format for verification";
                return result;
            }

            // Calculate timing
            auto endTime = std::chrono::high_resolution_clock::now();
            result.verificationTimeMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                endTime - startTime).count();

            // Calculate compression ratio
            if (result.uncompressedSize > 0) {
                result.compressionRatio = static_cast<double>(result.archiveSize) / 
                    static_cast<double>(result.uncompressedSize);
            }

            OwLog::Info(std::format(L"Archive verification complete: {} files, {} errors in {}ms",
                result.totalFiles, result.ErrorCount(), result.verificationTimeMs),
                L"ArchiveVerifier");
        }
        catch (const std::exception& e) {
            result.errorMessage = std::format(L"Verification error: {}",
                std::wstring(e.what(), e.what() + strlen(e.what())));
            OwLog::Error(result.errorMessage, L"ArchiveVerifier");
        }

        return result;
    }

    ArchiveVerifyResult ArchiveVerifier::VerifyAgainstSource(
        const std::wstring& archivePath,
        const std::wstring& sourcePath,
        VerifyProgressCallback progressCallback) {

        ArchiveVerifyResult result;

        try {
            if (!fs::exists(archivePath)) {
                result.errorMessage = L"Archive file not found";
                return result;
            }

            if (!fs::exists(sourcePath)) {
                result.errorMessage = L"Source path not found";
                return result;
            }

            // Extract archive to temp location
            std::wstring tempDir = fs::temp_directory_path().wstring() + L"\\OpenWizz_Verify_" +
                std::to_wstring(GetTickCount64());
            fs::create_directories(tempDir);

            // TODO: Extract archive to tempDir

            // Compare files
            uint32_t filesChecked = 0;
            for (const auto& entry : fs::recursive_directory_iterator(sourcePath,
                fs::directory_options::skip_permission_denied)) {

                if (!entry.is_regular_file()) continue;

                std::wstring relativePath = entry.path().wstring().substr(sourcePath.length());
                std::wstring extractedPath = tempDir + relativePath;

                FileVerifyResult fileResult;
                fileResult.path = relativePath;

                if (!fs::exists(extractedPath)) {
                    fileResult.status = FileVerifyStatus::Missing;
                    result.missing++;
                } else {
                    uint64_t sourceSize = entry.file_size();
                    uint64_t extractedSize = fs::file_size(extractedPath);

                    fileResult.expectedSize = sourceSize;
                    fileResult.actualSize = extractedSize;

                    if (sourceSize != extractedSize) {
                        fileResult.status = FileVerifyStatus::SizeMismatch;
                        result.sizeMismatch++;
                    } else {
                        // Compare checksums
                        std::wstring sourceChecksum = CalculateFileChecksum(entry.path().wstring());
                        std::wstring extractedChecksum = CalculateFileChecksum(extractedPath);

                        fileResult.expectedChecksum = sourceChecksum;
                        fileResult.actualChecksum = extractedChecksum;

                        if (sourceChecksum == extractedChecksum) {
                            fileResult.status = FileVerifyStatus::OK;
                            result.verifiedOK++;
                        } else {
                            fileResult.status = FileVerifyStatus::ChecksumMismatch;
                            result.checksumMismatch++;
                        }
                    }
                }

                result.fileResults.push_back(fileResult);
                result.totalFiles++;
                filesChecked++;

                if (progressCallback) {
                    if (!progressCallback(filesChecked, result.totalFiles, relativePath)) {
                        result.errorMessage = L"Verification cancelled by user";
                        break;
                    }
                }
            }

            // Cleanup temp directory
            try {
                fs::remove_all(tempDir);
            } catch (...) {
                // Ignore cleanup errors
            }

            result.success = !result.HasErrors();
        }
        catch (const std::exception& e) {
            result.errorMessage = std::format(L"Verification error: {}",
                std::wstring(e.what(), e.what() + strlen(e.what())));
        }

        return result;
    }

    ArchiveVerifyResult ArchiveVerifier::TestExtraction(
        const std::wstring& archivePath,
        const std::wstring& password,
        VerifyProgressCallback progressCallback) {

        ArchiveVerifyResult result;
        auto startTime = std::chrono::high_resolution_clock::now();

        try {
            result.archiveSize = fs::file_size(archivePath);

            // For zst files, decompress to memory and verify TAR structure
            std::wstring lowerPath = archivePath;
            std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);

            if (lowerPath.ends_with(L".zst") || lowerPath.ends_with(L".wizz.zst")) {
                ZstdStream decompressor;
                ZstdStreamOptions opts;
                opts.enableChecksum = true;

                // Create temp file for decompressed TAR
                std::wstring tempTar = fs::temp_directory_path().wstring() + 
                    L"\\verify_" + std::to_wstring(GetTickCount64()) + L".tar";

                bool decompressOK = decompressor.DecompressFile(archivePath, tempTar, opts);

                if (!decompressOK) {
                    result.errorMessage = L"Decompression test failed: " + decompressor.GetLastError();
                    result.corrupted++;
                    return result;
                }

                // Verify TAR contents
                result.uncompressedSize = fs::file_size(tempTar);
                bool tarOK = VerifyTarContents(tempTar, result.fileResults);

                // Cleanup
                try { fs::remove(tempTar); } catch (...) {}

                if (tarOK) {
                    result.success = true;
                    result.totalFiles = static_cast<uint32_t>(result.fileResults.size());
                    result.verifiedOK = result.totalFiles;
                } else {
                    result.errorMessage = L"TAR structure verification failed";
                }
            }

            auto endTime = std::chrono::high_resolution_clock::now();
            result.verificationTimeMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                endTime - startTime).count();
        }
        catch (const std::exception& e) {
            result.errorMessage = std::format(L"Test extraction error: {}",
                std::wstring(e.what(), e.what() + strlen(e.what())));
        }

        return result;
    }

    std::wstring ArchiveVerifier::CalculateFileChecksum(const std::wstring& path) {
        HCRYPTPROV hProv = 0;
        HCRYPTHASH hHash = 0;
        std::wstring checksum;

        try {
            if (!CryptAcquireContextW(&hProv, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) {
                return L"";
            }

            if (!CryptCreateHash(hProv, CALG_SHA_256, 0, 0, &hHash)) {
                CryptReleaseContext(hProv, 0);
                return L"";
            }

            std::ifstream file(path, std::ios::binary);
            if (!file.is_open()) {
                CryptDestroyHash(hHash);
                CryptReleaseContext(hProv, 0);
                return L"";
            }

            char buffer[65536];
            while (file.read(buffer, sizeof(buffer)) || file.gcount() > 0) {
                DWORD bytesRead = static_cast<DWORD>(file.gcount());
                if (!CryptHashData(hHash, reinterpret_cast<BYTE*>(buffer), bytesRead, 0)) {
                    break;
                }
            }
            file.close();

            BYTE hashValue[32];
            DWORD hashLen = sizeof(hashValue);
            if (CryptGetHashParam(hHash, HP_HASHVAL, hashValue, &hashLen, 0)) {
                wchar_t hexDigits[] = L"0123456789abcdef";
                checksum.reserve(hashLen * 2);
                for (DWORD i = 0; i < hashLen; i++) {
                    checksum += hexDigits[(hashValue[i] >> 4) & 0xF];
                    checksum += hexDigits[hashValue[i] & 0xF];
                }
            }

            CryptDestroyHash(hHash);
            CryptReleaseContext(hProv, 0);
        }
        catch (...) {
            if (hHash) CryptDestroyHash(hHash);
            if (hProv) CryptReleaseContext(hProv, 0);
        }

        return checksum;
    }

    bool ArchiveVerifier::GetArchiveInfo(
        const std::wstring& archivePath,
        uint64_t& archiveSize,
        uint64_t& uncompressedSize,
        uint32_t& fileCount) {

        try {
            if (!fs::exists(archivePath)) {
                return false;
            }

            archiveSize = fs::file_size(archivePath);
            uncompressedSize = 0;
            fileCount = 0;

            // TODO: Read archive metadata for accurate counts
            return true;
        }
        catch (...) {
            return false;
        }
    }

    bool ArchiveVerifier::VerifyZstdHeader(const std::wstring& archivePath) {
        try {
            std::ifstream file(archivePath, std::ios::binary);
            if (!file.is_open()) {
                m_lastError = L"Cannot open archive file";
                return false;
            }

            // Zstd magic number: 0xFD2FB528
            uint32_t magic = 0;
            file.read(reinterpret_cast<char*>(&magic), sizeof(magic));

            if (magic != 0x28B52FFD) {  // Little-endian
                m_lastError = L"Invalid zstd magic number";
                return false;
            }

            return true;
        }
        catch (...) {
            m_lastError = L"Error reading archive header";
            return false;
        }
    }

    bool ArchiveVerifier::VerifyTarContents(
        const std::wstring& tarPath,
        std::vector<FileVerifyResult>& results) {

        // Basic TAR header verification
        try {
            std::ifstream tar(tarPath, std::ios::binary);
            if (!tar.is_open()) {
                return false;
            }

            // TAR uses 512-byte blocks
            char block[512];
            while (tar.read(block, sizeof(block))) {
                // Check for end of archive (two zero blocks)
                bool allZero = true;
                for (int i = 0; i < 512 && allZero; i++) {
                    if (block[i] != 0) allZero = false;
                }
                if (allZero) break;

                // Extract filename (first 100 bytes)
                std::string filename(block, 100);
                size_t nullPos = filename.find('\0');
                if (nullPos != std::string::npos) {
                    filename = filename.substr(0, nullPos);
                }

                if (!filename.empty()) {
                    FileVerifyResult fr;
                    fr.path = std::wstring(filename.begin(), filename.end());
                    fr.status = FileVerifyStatus::OK;
                    results.push_back(fr);
                }

                // Get file size (octal string at offset 124, 12 bytes)
                char sizeStr[13] = {0};
                memcpy(sizeStr, block + 124, 12);
                uint64_t fileSize = 0;
                sscanf_s(sizeStr, "%llo", &fileSize);

                // Skip file content blocks
                uint64_t blocks = (fileSize + 511) / 512;
                tar.seekg(blocks * 512, std::ios::cur);
            }

            return true;
        }
        catch (...) {
            return false;
        }
    }

} // namespace MigrationTool

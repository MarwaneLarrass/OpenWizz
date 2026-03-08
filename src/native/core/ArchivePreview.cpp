// ============================================================================
// ArchivePreview.cpp
// Implementation of archive content preview
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "../include/ArchivePreview.hpp"
#include "../include/ZstdStream.hpp"
#include "../include/Logging.hpp"
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <regex>
#include <format>
#include <map>

namespace fs = std::filesystem;

namespace MigrationTool {

    // =========================================================================
    // ArchivePreviewer Implementation
    // =========================================================================

    ArchivePreviewSummary ArchivePreviewer::GetQuickSummary(const std::wstring& archivePath) {
        ArchivePreviewSummary summary;
        summary.archivePath = archivePath;

        try {
            if (!fs::exists(archivePath)) {
                summary.errorMessage = L"Archive file not found";
                return summary;
            }

            summary.archiveSize = fs::file_size(archivePath);
            summary.archiveType = DetectFormat(archivePath);
            summary.profileName = ExtractProfileName(archivePath);
            summary.isValid = true;

            // Check for encryption header
            std::wstring headerPath = archivePath + L".wzcr";
            summary.isEncrypted = fs::exists(headerPath);
            summary.hasPassword = summary.isEncrypted;

            // Get file creation time
            auto ftime = fs::last_write_time(archivePath);
            auto sctp = std::chrono::time_point_cast<std::chrono::seconds>(
                std::chrono::clock_cast<std::chrono::system_clock>(ftime));
            auto tt = std::chrono::system_clock::to_time_t(sctp);
            
            wchar_t buffer[64];
            struct tm tm;
            localtime_s(&tm, &tt);
            wcsftime(buffer, 64, L"%Y-%m-%d %H:%M:%S", &tm);
            summary.createdDate = buffer;

            // For zst files, try to read uncompressed size from frame
            if (summary.archiveType == L"zst" || summary.archiveType == L"wizz.zst") {
                std::ifstream file(archivePath, std::ios::binary);
                if (file.is_open()) {
                    // Read zstd frame header to get content size
                    uint32_t magic = 0;
                    file.read(reinterpret_cast<char*>(&magic), 4);
                    
                    if (magic == 0x28B52FFD) {
                        // Read frame header descriptor
                        uint8_t descriptor = 0;
                        file.read(reinterpret_cast<char*>(&descriptor), 1);
                        
                        // Check if single segment flag is set and content size is known
                        bool hasContentSize = (descriptor & 0x20) != 0;
                        if (hasContentSize) {
                            uint8_t fcsBytes = (descriptor >> 6) & 0x03;
                            uint64_t contentSize = 0;
                            
                            switch (fcsBytes) {
                                case 0:
                                    file.read(reinterpret_cast<char*>(&contentSize), 1);
                                    break;
                                case 1:
                                    file.read(reinterpret_cast<char*>(&contentSize), 2);
                                    contentSize += 256;
                                    break;
                                case 2:
                                    file.read(reinterpret_cast<char*>(&contentSize), 4);
                                    break;
                                case 3:
                                    file.read(reinterpret_cast<char*>(&contentSize), 8);
                                    break;
                            }
                            
                            summary.uncompressedSize = contentSize;
                        }
                    }
                }
            }

            if (summary.archiveSize > 0 && summary.uncompressedSize > 0) {
                summary.compressionRatio = static_cast<double>(summary.archiveSize) /
                    static_cast<double>(summary.uncompressedSize);
            }

        }
        catch (const std::exception& e) {
            summary.errorMessage = std::format(L"Error reading archive: {}",
                std::wstring(e.what(), e.what() + strlen(e.what())));
            summary.isValid = false;
        }

        return summary;
    }

    ArchivePreviewResult ArchivePreviewer::GetFullPreview(
        const std::wstring& archivePath,
        PreviewProgressCallback progressCallback) {

        ArchivePreviewResult result;
        result.summary = GetQuickSummary(archivePath);

        if (!result.summary.isValid) {
            return result;
        }

        try {
            std::wstring format = result.summary.archiveType;

            if (format == L"zst" || format == L"wizz.zst") {
                result.success = PreviewZstArchive(archivePath, result, progressCallback);
            } else if (format == L"tar") {
                result.success = PreviewTarArchive(archivePath, result, progressCallback);
            } else {
                result.summary.errorMessage = L"Unsupported archive format: " + format;
            }

            if (result.success) {
                BuildFolderTree(result);
                CalculateStatistics(result);
            }
        }
        catch (const std::exception& e) {
            result.summary.errorMessage = std::format(L"Preview error: {}",
                std::wstring(e.what(), e.what() + strlen(e.what())));
        }

        return result;
    }

    FolderNode ArchivePreviewer::GetFolderTree(const std::wstring& archivePath) {
        auto preview = GetFullPreview(archivePath);
        return preview.rootFolder;
    }

    std::vector<ArchivePreviewEntry> ArchivePreviewer::ListFolder(
        const std::wstring& archivePath,
        const std::wstring& folderPath) {

        std::vector<ArchivePreviewEntry> results;
        auto preview = GetFullPreview(archivePath);

        for (const auto& entry : preview.entries) {
            fs::path entryPath(entry.path);
            fs::path folder(folderPath);
            
            // Check if entry is directly in the folder
            if (entryPath.parent_path() == folder) {
                results.push_back(entry);
            }
        }

        return results;
    }

    std::vector<ArchivePreviewEntry> ArchivePreviewer::SearchEntries(
        const std::wstring& archivePath,
        const std::wstring& searchPattern) {

        std::vector<ArchivePreviewEntry> results;
        auto preview = GetFullPreview(archivePath);

        // Convert pattern to regex
        std::wstring regexPattern = searchPattern;
        // Escape special characters except * and ?
        std::wregex specialChars(LR"([.^$|()[\]{}+\\])");
        regexPattern = std::regex_replace(regexPattern, specialChars, L"\\$&");
        // Convert wildcards
        std::replace(regexPattern.begin(), regexPattern.end(), L'*', L'.');
        regexPattern = std::regex_replace(regexPattern, std::wregex(L"\\."), L".*");
        std::replace(regexPattern.begin(), regexPattern.end(), L'?', L'.');

        try {
            std::wregex pattern(regexPattern, std::regex_constants::icase);

            for (const auto& entry : preview.entries) {
                if (std::regex_search(entry.name, pattern) ||
                    std::regex_search(entry.path, pattern)) {
                    results.push_back(entry);
                }
            }
        }
        catch (...) {
            // If regex fails, fall back to simple substring search
            std::wstring lowerPattern = searchPattern;
            std::transform(lowerPattern.begin(), lowerPattern.end(), 
                lowerPattern.begin(), ::towlower);

            for (const auto& entry : preview.entries) {
                std::wstring lowerName = entry.name;
                std::transform(lowerName.begin(), lowerName.end(), 
                    lowerName.begin(), ::towlower);

                if (lowerName.find(lowerPattern) != std::wstring::npos) {
                    results.push_back(entry);
                }
            }
        }

        return results;
    }

    bool ArchivePreviewer::RequiresPassword(const std::wstring& archivePath) {
        return fs::exists(archivePath + L".wzcr");
    }

    std::wstring ArchivePreviewer::DetectFormat(const std::wstring& archivePath) {
        std::wstring lowerPath = archivePath;
        std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);

        if (lowerPath.ends_with(L".wizz.zst")) return L"wizz.zst";
        if (lowerPath.ends_with(L".zst")) return L"zst";
        if (lowerPath.ends_with(L".tar")) return L"tar";
        if (lowerPath.ends_with(L".wizz")) return L"wizz";
        if (lowerPath.ends_with(L".zip")) return L"zip";

        // Try to detect from magic bytes
        try {
            std::ifstream file(archivePath, std::ios::binary);
            if (file.is_open()) {
                uint32_t magic = 0;
                file.read(reinterpret_cast<char*>(&magic), 4);

                if (magic == 0x28B52FFD) return L"zst";
                if (magic == 0x04034B50) return L"zip";
            }
        }
        catch (...) {}

        return L"unknown";
    }

    std::wstring ArchivePreviewer::ExtractProfileName(const std::wstring& archivePath) {
        fs::path p(archivePath);
        std::wstring filename = p.stem().wstring();

        // Remove common suffixes
        if (filename.ends_with(L".wizz")) {
            filename = filename.substr(0, filename.length() - 5);
        }

        // Try to extract profile name from patterns like "Profile_Username_2024..."
        std::wregex profilePattern(LR"((?:Profile_)?([^_]+)(?:_\d{4}.*)?)", 
            std::regex_constants::icase);
        std::wsmatch match;
        
        if (std::regex_match(filename, match, profilePattern) && match.size() > 1) {
            return match[1].str();
        }

        return filename;
    }

    bool ArchivePreviewer::PreviewZstArchive(
        const std::wstring& archivePath,
        ArchivePreviewResult& result,
        PreviewProgressCallback progressCallback) {

        try {
            // Decompress to temp file
            ZstdStream decompressor;
            ZstdStreamOptions opts;
            opts.enableChecksum = false;  // Skip checksum for speed

            std::wstring tempTar = fs::temp_directory_path().wstring() + 
                L"\\preview_" + std::to_wstring(GetTickCount64()) + L".tar";

            if (!decompressor.DecompressFile(archivePath, tempTar, opts)) {
                m_lastError = L"Failed to decompress archive";
                return false;
            }

            // Preview TAR contents
            bool success = PreviewTarArchive(tempTar, result, progressCallback);

            // Cleanup
            try { fs::remove(tempTar); } catch (...) {}

            return success;
        }
        catch (const std::exception& e) {
            m_lastError = std::format(L"Zst preview error: {}",
                std::wstring(e.what(), e.what() + strlen(e.what())));
            return false;
        }
    }

    bool ArchivePreviewer::PreviewTarArchive(
        const std::wstring& tarPath,
        ArchivePreviewResult& result,
        PreviewProgressCallback progressCallback) {

        try {
            std::ifstream tar(tarPath, std::ios::binary);
            if (!tar.is_open()) {
                m_lastError = L"Cannot open TAR file";
                return false;
            }

            result.summary.uncompressedSize = fs::file_size(tarPath);

            char block[512];
            uint32_t entriesRead = 0;

            while (tar.read(block, sizeof(block))) {
                // Check for end of archive
                bool allZero = true;
                for (int i = 0; i < 512 && allZero; i++) {
                    if (block[i] != 0) allZero = false;
                }
                if (allZero) break;

                ArchivePreviewEntry entry;

                // Extract filename (first 100 bytes + prefix at 345)
                char nameBuffer[256] = {0};
                char prefix[156] = {0};
                memcpy(nameBuffer, block, 100);
                memcpy(prefix, block + 345, 155);

                std::string fullName;
                if (prefix[0] != '\0') {
                    fullName = std::string(prefix) + "/" + std::string(nameBuffer);
                } else {
                    fullName = std::string(nameBuffer);
                }

                // Convert to wide string
                entry.path = std::wstring(fullName.begin(), fullName.end());
                entry.name = fs::path(entry.path).filename().wstring();

                // Get type (byte at offset 156)
                char typeFlag = block[156];
                switch (typeFlag) {
                    case '0':
                    case '\0':
                        entry.type = ArchiveEntryType::File;
                        result.summary.fileCount++;
                        break;
                    case '5':
                        entry.type = ArchiveEntryType::Directory;
                        result.summary.directoryCount++;
                        break;
                    case '1':
                        entry.type = ArchiveEntryType::HardLink;
                        break;
                    case '2': {
                        entry.type = ArchiveEntryType::SymLink;
                        result.summary.symlinkCount++;
                        // Get link target
                        char linkTarget[101] = {0};
                        memcpy(linkTarget, block + 157, 100);
                        entry.linkTarget = std::wstring(linkTarget, linkTarget + strlen(linkTarget));
                        break;
                    }
                    default:
                        entry.type = ArchiveEntryType::Unknown;
                        break;
                }

                // Get size (octal at offset 124, 12 bytes)
                char sizeStr[13] = {0};
                memcpy(sizeStr, block + 124, 12);
                sscanf_s(sizeStr, "%llo", &entry.size);

                // Get modified time (octal at offset 136, 12 bytes)
                char mtimeStr[13] = {0};
                memcpy(mtimeStr, block + 136, 12);
                long long mtime = 0;
                sscanf_s(mtimeStr, "%llo", &mtime);
                entry.modifiedTime = mtime * 1000;  // Convert to ms

                result.entries.push_back(entry);
                entriesRead++;
                result.summary.totalEntries++;

                if (progressCallback && (entriesRead % 100 == 0)) {
                    progressCallback(entriesRead, entry.name);
                }

                // Skip file content blocks
                if (entry.size > 0) {
                    uint64_t blocks = (entry.size + 511) / 512;
                    tar.seekg(blocks * 512, std::ios::cur);
                }
            }

            return true;
        }
        catch (const std::exception& e) {
            m_lastError = std::format(L"TAR preview error: {}",
                std::wstring(e.what(), e.what() + strlen(e.what())));
            return false;
        }
    }

    void ArchivePreviewer::BuildFolderTree(ArchivePreviewResult& result) {
        result.rootFolder.name = L"<root>";
        result.rootFolder.fullPath = L"";

        std::map<std::wstring, FolderNode*> folderMap;
        folderMap[L""] = &result.rootFolder;

        for (const auto& entry : result.entries) {
            fs::path p(entry.path);
            std::wstring parentPath = p.parent_path().wstring();

            // Ensure parent folders exist
            fs::path current;
            FolderNode* parentNode = &result.rootFolder;

            for (const auto& part : p.parent_path()) {
                current /= part;
                std::wstring currentStr = current.wstring();

                if (folderMap.find(currentStr) == folderMap.end()) {
                    FolderNode newFolder;
                    newFolder.name = part.wstring();
                    newFolder.fullPath = currentStr;
                    parentNode->subfolders.push_back(newFolder);
                    folderMap[currentStr] = &parentNode->subfolders.back();
                }
                parentNode = folderMap[currentStr];
            }

            // Add entry to parent
            if (entry.type == ArchiveEntryType::File) {
                parentNode->files.push_back(entry);
                parentNode->totalSize += entry.size;
                parentNode->fileCount++;
            }
        }
    }

    void ArchivePreviewer::CalculateStatistics(ArchivePreviewResult& result) {
        // Find largest files
        std::vector<std::pair<std::wstring, uint64_t>> fileSizes;
        for (const auto& entry : result.entries) {
            if (entry.type == ArchiveEntryType::File) {
                fileSizes.push_back({entry.path, entry.size});
            }
        }

        std::sort(fileSizes.begin(), fileSizes.end(),
            [](const auto& a, const auto& b) { return a.second > b.second; });

        result.largestFiles.clear();
        for (size_t i = 0; i < std::min(size_t(10), fileSizes.size()); i++) {
            result.largestFiles.push_back(fileSizes[i]);
        }

        // Calculate size by extension
        result.sizeByExtension.clear();
        for (const auto& entry : result.entries) {
            if (entry.type == ArchiveEntryType::File) {
                fs::path p(entry.path);
                std::wstring ext = p.extension().wstring();
                if (ext.empty()) ext = L"<none>";
                result.sizeByExtension[ext] += entry.size;
            }
        }
    }

} // namespace MigrationTool

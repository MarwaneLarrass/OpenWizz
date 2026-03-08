// ============================================================================
// IncrementalBackup.cpp
// Implementation of incremental backup support
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "../include/IncrementalBackup.hpp"
#include "../include/ArchiveVerification.hpp"
#include "../include/Logging.hpp"
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <chrono>
#include <random>
#include <format>
#include <algorithm>

namespace fs = std::filesystem;

namespace MigrationTool {

    // =========================================================================
    // BackupManifest Implementation
    // =========================================================================

    bool BackupManifest::HasFile(const std::wstring& relativePath) const {
        return pathIndex.find(relativePath) != pathIndex.end();
    }

    const ManifestEntry* BackupManifest::GetEntry(const std::wstring& relativePath) const {
        auto it = pathIndex.find(relativePath);
        if (it != pathIndex.end() && it->second < entries.size()) {
            return &entries[it->second];
        }
        return nullptr;
    }

    void BackupManifest::AddEntry(const ManifestEntry& entry) {
        pathIndex[entry.relativePath] = entries.size();
        entries.push_back(entry);
        totalFiles++;
        totalSize += entry.size;
    }

    void BackupManifest::BuildIndex() {
        pathIndex.clear();
        for (size_t i = 0; i < entries.size(); i++) {
            pathIndex[entries[i].relativePath] = i;
        }
    }

    // =========================================================================
    // IncrementalBackupManager Implementation
    // =========================================================================

    BackupManifest IncrementalBackupManager::CreateManifest(
        const std::wstring& sourcePath,
        const std::wstring& profileName,
        IncrementalProgressCallback progressCallback) {

        BackupManifest manifest;
        manifest.profileName = profileName;
        manifest.backupId = GenerateBackupId();
        manifest.isIncremental = false;

        auto now = std::chrono::system_clock::now();
        manifest.createdTime = std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()).count();

        uint32_t currentFile = 0;

        try {
            if (progressCallback) {
                progressCallback(L"scanning", 0, 0, L"Starting scan...");
            }

            ScanDirectory(sourcePath, L"", manifest, progressCallback, currentFile);
            manifest.BuildIndex();

            OwLog::Info(std::format(L"Manifest created: {} files, {} bytes",
                manifest.totalFiles, manifest.totalSize), L"IncrementalBackup");
        }
        catch (const std::exception& e) {
            OwLog::Error(std::format(L"Error creating manifest: {}",
                std::wstring(e.what(), e.what() + strlen(e.what()))),
                L"IncrementalBackup");
        }

        return manifest;
    }

    bool IncrementalBackupManager::SaveManifest(
        const BackupManifest& manifest,
        const std::wstring& path) {

        try {
            std::wofstream file(path, std::ios::out | std::ios::binary);
            if (!file.is_open()) {
                return false;
            }

            // Write header
            file << L"OWIZ_MANIFEST_V1\n";
            file << L"ProfileName=" << manifest.profileName << L"\n";
            file << L"BackupId=" << manifest.backupId << L"\n";
            file << L"ParentId=" << manifest.parentBackupId << L"\n";
            file << L"CreatedTime=" << manifest.createdTime << L"\n";
            file << L"IsIncremental=" << (manifest.isIncremental ? L"1" : L"0") << L"\n";
            file << L"TotalFiles=" << manifest.totalFiles << L"\n";
            file << L"TotalSize=" << manifest.totalSize << L"\n";
            file << L"---ENTRIES---\n";

            // Write entries
            for (const auto& entry : manifest.entries) {
                file << entry.relativePath << L"|"
                     << entry.size << L"|"
                     << entry.modifiedTime << L"|"
                     << entry.checksum << L"|"
                     << entry.attributes << L"\n";
            }

            file.close();
            return true;
        }
        catch (...) {
            return false;
        }
    }

    bool IncrementalBackupManager::LoadManifest(
        const std::wstring& path,
        BackupManifest& manifest) {

        try {
            std::wifstream file(path, std::ios::in | std::ios::binary);
            if (!file.is_open()) {
                return false;
            }

            std::wstring line;
            bool inEntries = false;

            while (std::getline(file, line)) {
                if (line.empty()) continue;

                if (line == L"---ENTRIES---") {
                    inEntries = true;
                    continue;
                }

                if (!inEntries) {
                    // Parse header
                    size_t eq = line.find(L'=');
                    if (eq != std::wstring::npos) {
                        std::wstring key = line.substr(0, eq);
                        std::wstring value = line.substr(eq + 1);

                        if (key == L"ProfileName") manifest.profileName = value;
                        else if (key == L"BackupId") manifest.backupId = value;
                        else if (key == L"ParentId") manifest.parentBackupId = value;
                        else if (key == L"CreatedTime") manifest.createdTime = std::stoll(value);
                        else if (key == L"IsIncremental") manifest.isIncremental = (value == L"1");
                        else if (key == L"TotalFiles") manifest.totalFiles = std::stoul(value);
                        else if (key == L"TotalSize") manifest.totalSize = std::stoull(value);
                    }
                } else {
                    // Parse entry
                    ManifestEntry entry;
                    std::wstringstream ss(line);
                    std::wstring token;
                    int field = 0;

                    while (std::getline(ss, token, L'|')) {
                        switch (field) {
                            case 0: entry.relativePath = token; break;
                            case 1: entry.size = std::stoull(token); break;
                            case 2: entry.modifiedTime = std::stoll(token); break;
                            case 3: entry.checksum = token; break;
                            case 4: entry.attributes = std::stoul(token); break;
                        }
                        field++;
                    }

                    if (!entry.relativePath.empty()) {
                        manifest.entries.push_back(entry);
                    }
                }
            }

            manifest.BuildIndex();
            return true;
        }
        catch (...) {
            return false;
        }
    }

    DiffResult IncrementalBackupManager::CompareWithManifest(
        const std::wstring& sourcePath,
        const BackupManifest& previousManifest,
        IncrementalProgressCallback progressCallback) {

        DiffResult diff;

        try {
            // Create current manifest
            auto currentManifest = CreateManifest(sourcePath, previousManifest.profileName, 
                progressCallback);

            if (progressCallback) {
                progressCallback(L"comparing", 0, currentManifest.totalFiles, L"Comparing files...");
            }

            uint32_t compared = 0;

            // Check each current file against previous
            for (const auto& current : currentManifest.entries) {
                const ManifestEntry* previous = previousManifest.GetEntry(current.relativePath);

                ManifestEntry diffEntry = current;

                if (!previous) {
                    diffEntry.changeType = FileChangeType::Added;
                    diff.added.push_back(diffEntry);
                    diff.addedBytes += current.size;
                } else if (current.checksum != previous->checksum) {
                    diffEntry.changeType = FileChangeType::Modified;
                    diff.modified.push_back(diffEntry);
                    diff.modifiedBytes += current.size;
                } else {
                    diffEntry.changeType = FileChangeType::Unchanged;
                    diff.unchanged.push_back(diffEntry);
                    diff.unchangedBytes += current.size;
                }

                compared++;
                if (progressCallback) {
                    progressCallback(L"comparing", compared, currentManifest.totalFiles,
                        current.relativePath);
                }
            }

            // Check for deleted files
            for (const auto& previous : previousManifest.entries) {
                if (!currentManifest.HasFile(previous.relativePath)) {
                    ManifestEntry diffEntry = previous;
                    diffEntry.changeType = FileChangeType::Deleted;
                    diff.deleted.push_back(diffEntry);
                    diff.deletedBytes += previous.size;
                }
            }

            OwLog::Info(std::format(L"Diff complete: {} added, {} modified, {} deleted, {} unchanged",
                diff.added.size(), diff.modified.size(), diff.deleted.size(), diff.unchanged.size()),
                L"IncrementalBackup");
        }
        catch (const std::exception& e) {
            OwLog::Error(std::format(L"Error comparing manifests: {}",
                std::wstring(e.what(), e.what() + strlen(e.what()))),
                L"IncrementalBackup");
        }

        return diff;
    }

    IncrementalBackupResult IncrementalBackupManager::CreateIncrementalBackup(
        const std::wstring& sourcePath,
        const std::wstring& destPath,
        const std::wstring& previousManifestPath,
        IncrementalProgressCallback progressCallback) {

        IncrementalBackupResult result;

        try {
            // Load previous manifest
            BackupManifest previousManifest;
            if (!LoadManifest(previousManifestPath, previousManifest)) {
                result.errorMessage = L"Failed to load previous manifest";
                return result;
            }

            // Compare with current state
            auto diff = CompareWithManifest(sourcePath, previousManifest, progressCallback);

            if (diff.TotalChanges() == 0) {
                result.success = true;
                result.filesUnchanged = static_cast<uint32_t>(diff.unchanged.size());
                result.errorMessage = L"No changes detected - backup skipped";
                return result;
            }

            // Create delta archive with only changed files
            result.backupId = GenerateBackupId();
            
            // Build list of files to archive
            std::vector<std::wstring> filesToArchive;
            for (const auto& entry : diff.added) {
                filesToArchive.push_back((fs::path(sourcePath) / entry.relativePath).wstring());
            }
            for (const auto& entry : diff.modified) {
                filesToArchive.push_back((fs::path(sourcePath) / entry.relativePath).wstring());
            }

            // TODO: Create archive with filesToArchive
            // For now, just update counts
            result.filesAdded = static_cast<uint32_t>(diff.added.size());
            result.filesModified = static_cast<uint32_t>(diff.modified.size());
            result.filesUnchanged = static_cast<uint32_t>(diff.unchanged.size());
            result.deltaBytes = diff.DeltaBytes();
            result.totalBytes = diff.addedBytes + diff.modifiedBytes + diff.unchangedBytes;

            // Calculate space savings
            if (result.totalBytes > 0) {
                result.spaceSavingsPercent = 100.0 * 
                    (1.0 - (static_cast<double>(result.deltaBytes) / 
                            static_cast<double>(result.totalBytes)));
            }

            // Save new manifest
            BackupManifest newManifest = CreateManifest(sourcePath, previousManifest.profileName, nullptr);
            newManifest.isIncremental = true;
            newManifest.parentBackupId = previousManifest.backupId;
            
            std::wstring manifestPath = destPath + L"\\" + result.backupId + L".manifest";
            SaveManifest(newManifest, manifestPath);
            result.manifestPath = manifestPath;

            result.success = true;
        }
        catch (const std::exception& e) {
            result.errorMessage = std::format(L"Incremental backup failed: {}",
                std::wstring(e.what(), e.what() + strlen(e.what())));
        }

        return result;
    }

    IncrementalBackupResult IncrementalBackupManager::CreateFullBackup(
        const std::wstring& sourcePath,
        const std::wstring& destPath,
        const std::wstring& profileName,
        IncrementalProgressCallback progressCallback) {

        IncrementalBackupResult result;

        try {
            // Create manifest
            auto manifest = CreateManifest(sourcePath, profileName, progressCallback);
            result.backupId = manifest.backupId;

            // TODO: Create full archive
            result.filesAdded = manifest.totalFiles;
            result.totalBytes = manifest.totalSize;
            result.deltaBytes = manifest.totalSize;

            // Save manifest
            std::wstring manifestPath = destPath + L"\\" + result.backupId + L".manifest";
            SaveManifest(manifest, manifestPath);
            result.manifestPath = manifestPath;

            result.success = true;
        }
        catch (const std::exception& e) {
            result.errorMessage = std::format(L"Full backup failed: {}",
                std::wstring(e.what(), e.what() + strlen(e.what())));
        }

        return result;
    }

    std::wstring IncrementalBackupManager::GenerateBackupId() {
        auto now = std::chrono::system_clock::now();
        auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(
            now.time_since_epoch()).count();

        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_int_distribution<> dis(0, 0xFFFF);

        return std::format(L"backup_{:X}_{:04X}", timestamp, dis(gen));
    }

    std::wstring IncrementalBackupManager::CalculateChecksum(const std::wstring& path) {
        return ArchiveVerifier::CalculateFileChecksum(path);
    }

    void IncrementalBackupManager::ScanDirectory(
        const std::wstring& basePath,
        const std::wstring& relativePath,
        BackupManifest& manifest,
        IncrementalProgressCallback progressCallback,
        uint32_t& currentFile) {

        std::wstring fullPath = relativePath.empty() ? basePath : 
            (fs::path(basePath) / relativePath).wstring();

        try {
            for (const auto& entry : fs::directory_iterator(fullPath,
                fs::directory_options::skip_permission_denied)) {

                std::wstring filename = entry.path().filename().wstring();
                std::wstring newRelPath = relativePath.empty() ? 
                    filename : relativePath + L"\\" + filename;

                if (entry.is_directory()) {
                    ScanDirectory(basePath, newRelPath, manifest, progressCallback, currentFile);
                } else if (entry.is_regular_file()) {
                    ManifestEntry me;
                    me.relativePath = newRelPath;
                    me.size = entry.file_size();
                    
                    auto ftime = entry.last_write_time();
                    auto sctp = std::chrono::time_point_cast<std::chrono::milliseconds>(
                        std::chrono::clock_cast<std::chrono::system_clock>(ftime));
                    me.modifiedTime = sctp.time_since_epoch().count();
                    
                    me.checksum = CalculateChecksum(entry.path().wstring());
                    me.attributes = GetFileAttributesW(entry.path().c_str());

                    manifest.AddEntry(me);
                    currentFile++;

                    if (progressCallback && (currentFile % 100 == 0)) {
                        progressCallback(L"scanning", currentFile, 0, newRelPath);
                    }
                }
            }
        }
        catch (const std::exception& e) {
            OwLog::Warn(std::format(L"Error scanning {}: {}",
                fullPath, std::wstring(e.what(), e.what() + strlen(e.what()))),
                L"IncrementalBackup");
        }
    }

} // namespace MigrationTool

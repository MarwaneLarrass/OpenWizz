// ============================================================================
// ConflictResolution.cpp
// Implementation of file conflict detection and resolution
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "../include/ConflictResolution.hpp"
#include "../include/Logging.hpp"
#include <windows.h>
#include <filesystem>
#include <algorithm>
#include <format>
#include <regex>

namespace fs = std::filesystem;

namespace MigrationTool {

    // =========================================================================
    // ConflictSummary Implementation
    // =========================================================================

    bool ConflictSummary::hasUnresolved() const {
        return std::any_of(conflicts.begin(), conflicts.end(),
            [](const FileConflict& c) { return c.action == ConflictAction::Undefined; });
    }

    void ConflictSummary::applyAction(ConflictAction action) {
        for (auto& conflict : conflicts) {
            if (conflict.action == ConflictAction::Undefined) {
                conflict.action = action;
            }
        }
    }

    // =========================================================================
    // ConflictResolver Implementation
    // =========================================================================

    ConflictSummary ConflictResolver::ScanForConflicts(
        const std::wstring& sourcePath,
        const std::wstring& destPath) {

        ConflictSummary summary;

        try {
            if (!fs::exists(sourcePath)) {
                OwLog::Error(L"Source path does not exist: " + sourcePath, L"ConflictResolver");
                return summary;
            }

            if (!fs::exists(destPath)) {
                // No conflicts if destination doesn't exist
                return summary;
            }

            if (fs::is_directory(sourcePath)) {
                ScanDirectory(sourcePath, destPath, L"", summary);
            } else {
                // Single file
                std::wstring filename = fs::path(sourcePath).filename().wstring();
                std::wstring destFile = (fs::path(destPath) / filename).wstring();
                
                if (fs::exists(destFile)) {
                    auto conflict = CreateConflict(sourcePath, destFile, filename);
                    summary.conflicts.push_back(conflict);
                    summary.totalConflicts++;
                    
                    if (conflict.type == ConflictType::FileExists) {
                        summary.fileConflicts++;
                    } else if (conflict.type == ConflictType::DirectoryExists) {
                        summary.directoryConflicts++;
                    }
                }
            }

            // Calculate totals
            for (const auto& conflict : summary.conflicts) {
                summary.totalSourceBytes += conflict.sourceSize;
                summary.totalDestBytes += conflict.destSize;
            }

            OwLog::Info(std::format(L"Conflict scan complete: {} conflicts found", 
                summary.totalConflicts), L"ConflictResolver");
        }
        catch (const std::exception& e) {
            OwLog::Error(std::format(L"Error scanning conflicts: {}", 
                std::wstring(e.what(), e.what() + strlen(e.what()))), L"ConflictResolver");
        }

        return summary;
    }

    ConflictSummary ConflictResolver::ScanArchiveConflicts(
        const std::wstring& archivePath,
        const std::wstring& destPath) {

        ConflictSummary summary;

        // TODO: Implement archive content listing and conflict detection
        // For now, return empty summary
        OwLog::Info(L"Archive conflict scanning not yet implemented", L"ConflictResolver");

        return summary;
    }

    ConflictResolutionResult ConflictResolver::ApplyResolutions(
        const ConflictSummary& conflicts) {

        ConflictResolutionResult result;
        result.success = true;

        for (const auto& conflict : conflicts.conflicts) {
            try {
                switch (conflict.action) {
                    case ConflictAction::Skip:
                        result.filesSkipped++;
                        break;

                    case ConflictAction::Overwrite:
                        if (fs::exists(conflict.destinationPath)) {
                            fs::remove_all(conflict.destinationPath);
                        }
                        fs::copy(conflict.sourcePath, conflict.destinationPath,
                            fs::copy_options::recursive | fs::copy_options::overwrite_existing);
                        result.filesOverwritten++;
                        break;

                    case ConflictAction::KeepBoth: {
                        std::wstring newPath = GenerateUniqueFilename(conflict.destinationPath);
                        fs::copy(conflict.sourcePath, newPath,
                            fs::copy_options::recursive);
                        result.filesRenamed++;
                        break;
                    }

                    case ConflictAction::KeepNewer:
                        if (conflict.IsSourceNewer()) {
                            fs::remove_all(conflict.destinationPath);
                            fs::copy(conflict.sourcePath, conflict.destinationPath,
                                fs::copy_options::recursive);
                            result.filesOverwritten++;
                        } else {
                            result.filesSkipped++;
                        }
                        break;

                    case ConflictAction::KeepLarger:
                        if (conflict.IsSourceLarger()) {
                            fs::remove_all(conflict.destinationPath);
                            fs::copy(conflict.sourcePath, conflict.destinationPath,
                                fs::copy_options::recursive);
                            result.filesOverwritten++;
                        } else {
                            result.filesSkipped++;
                        }
                        break;

                    case ConflictAction::Merge:
                        if (conflict.sourceIsDirectory && conflict.destIsDirectory) {
                            // Merge directory contents
                            fs::copy(conflict.sourcePath, conflict.destinationPath,
                                fs::copy_options::recursive | fs::copy_options::skip_existing);
                            result.filesMerged++;
                        }
                        break;

                    case ConflictAction::Undefined:
                        result.errors++;
                        break;
                }
            }
            catch (const std::exception& e) {
                result.errors++;
                result.errorMessage = std::format(L"Error resolving {}: {}",
                    conflict.relativePath,
                    std::wstring(e.what(), e.what() + strlen(e.what())));
                OwLog::Error(result.errorMessage, L"ConflictResolver");
            }
        }

        result.success = (result.errors == 0);
        return result;
    }

    std::wstring ConflictResolver::GenerateUniqueFilename(const std::wstring& path) {
        fs::path p(path);
        std::wstring stem = p.stem().wstring();
        std::wstring ext = p.extension().wstring();
        fs::path parent = p.parent_path();

        int counter = 1;
        std::wstring newPath;

        do {
            std::wstring newFilename = std::format(L"{} ({}){}", stem, counter, ext);
            newPath = (parent / newFilename).wstring();
            counter++;
        } while (fs::exists(newPath) && counter < 1000);

        return newPath;
    }

    bool ConflictResolver::IsSystemPath(const std::wstring& path) {
        std::wstring lowerPath = path;
        std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);

        // Check for system directories
        static const std::vector<std::wstring> systemPatterns = {
            L"\\windows\\",
            L"\\program files\\",
            L"\\program files (x86)\\",
            L"\\programdata\\",
            L"\\system32\\",
            L"\\syswow64\\",
            L"\\winsxs\\"
        };

        for (const auto& pattern : systemPatterns) {
            if (lowerPath.find(pattern) != std::wstring::npos) {
                return true;
            }
        }

        return false;
    }

    bool ConflictResolver::GetFileInfo(
        const std::wstring& path,
        uint64_t& size,
        int64_t& modifiedTime,
        bool& isDirectory) {

        try {
            if (!fs::exists(path)) {
                return false;
            }

            isDirectory = fs::is_directory(path);
            
            if (isDirectory) {
                size = 0;
                // Calculate directory size recursively
                for (const auto& entry : fs::recursive_directory_iterator(path,
                    fs::directory_options::skip_permission_denied)) {
                    if (entry.is_regular_file()) {
                        size += entry.file_size();
                    }
                }
            } else {
                size = fs::file_size(path);
            }

            auto ftime = fs::last_write_time(path);
            auto sctp = std::chrono::time_point_cast<std::chrono::milliseconds>(
                std::chrono::clock_cast<std::chrono::system_clock>(ftime));
            modifiedTime = sctp.time_since_epoch().count();

            return true;
        }
        catch (...) {
            return false;
        }
    }

    void ConflictResolver::ScanDirectory(
        const std::wstring& sourceDir,
        const std::wstring& destDir,
        const std::wstring& relativePath,
        ConflictSummary& summary) {

        try {
            for (const auto& entry : fs::directory_iterator(sourceDir,
                fs::directory_options::skip_permission_denied)) {

                std::wstring filename = entry.path().filename().wstring();
                std::wstring newRelPath = relativePath.empty() ? 
                    filename : relativePath + L"\\" + filename;
                std::wstring destPath = (fs::path(destDir) / filename).wstring();

                if (fs::exists(destPath)) {
                    auto conflict = CreateConflict(entry.path().wstring(), destPath, newRelPath);
                    summary.conflicts.push_back(conflict);
                    summary.totalConflicts++;

                    if (conflict.type == ConflictType::FileExists) {
                        summary.fileConflicts++;
                    } else if (conflict.type == ConflictType::DirectoryExists) {
                        summary.directoryConflicts++;
                    } else if (conflict.type == ConflictType::PermissionDenied) {
                        summary.permissionConflicts++;
                    }
                }

                // Recurse into directories
                if (entry.is_directory() && fs::exists(destPath) && fs::is_directory(destPath)) {
                    ScanDirectory(entry.path().wstring(), destPath, newRelPath, summary);
                }
            }
        }
        catch (const std::exception& e) {
            OwLog::Warn(std::format(L"Error scanning directory: {}",
                std::wstring(e.what(), e.what() + strlen(e.what()))), L"ConflictResolver");
        }
    }

    FileConflict ConflictResolver::CreateConflict(
        const std::wstring& sourcePath,
        const std::wstring& destPath,
        const std::wstring& relativePath) {

        FileConflict conflict;
        conflict.sourcePath = sourcePath;
        conflict.destinationPath = destPath;
        conflict.relativePath = relativePath;
        conflict.action = ConflictAction::Undefined;

        // Get source info
        GetFileInfo(sourcePath, conflict.sourceSize, conflict.sourceModifiedTime, 
            conflict.sourceIsDirectory);

        // Get destination info
        GetFileInfo(destPath, conflict.destSize, conflict.destModifiedTime,
            conflict.destIsDirectory);

        // Determine conflict type
        if (conflict.sourceIsDirectory != conflict.destIsDirectory) {
            conflict.type = ConflictType::TypeMismatch;
        } else if (conflict.sourceIsDirectory) {
            conflict.type = ConflictType::DirectoryExists;
        } else {
            conflict.type = ConflictType::FileExists;
        }

        // Check for system paths
        if (IsSystemPath(destPath)) {
            conflict.type = ConflictType::SystemFile;
        }

        return conflict;
    }

} // namespace MigrationTool

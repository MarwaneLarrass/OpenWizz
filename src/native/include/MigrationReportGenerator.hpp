// ============================================================================
// MigrationReportGenerator.hpp - Migration Report Generation
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY, without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <ctime>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <Windows.h>
#include "UserManifest.hpp"
#include "SmartFilter.hpp"
#include "ErrorHandling.hpp"

namespace MigrationTool {

    // =========================================================================
    // Migration Report Structure
    // =========================================================================
    
    struct MigrationReport {
        // Metadata
        std::wstring reportVersion = L"1.0";
        std::wstring generatedBy = L"OpenWizz";
        time_t generatedAt = 0;
        std::wstring reportPath;
        
        // Migration Type
        bool isExport = false;
        bool isImport = false;
        
        // User Information
        std::wstring sourceUsername;
        std::wstring targetUsername;
        std::wstring sourceComputer;
        std::wstring targetComputer;
        std::wstring sourceSid;
        std::wstring targetSid;
        
        // Account Status
        bool accountCreated = false;
        bool accountExisted = false;
        bool isAdmin = false;
        bool passwordWasReset = false;
        bool mustChangePassword = false;
        std::wstring accountStatusMessage;
        
        // File Transfer Statistics
        uint64_t totalFilesExpected = 0;
        uint64_t totalFilesTransferred = 0;
        uint64_t totalFilesFailed = 0;
        uint64_t totalBytesExpected = 0;
        uint64_t totalBytesTransferred = 0;
        
        // Skipped Data Statistics
        uint64_t totalSkippedFiles = 0;
        uint64_t totalSkippedBytes = 0;
        std::wstring skippedSummary;
        
        // Integrity Verification
        bool integrityVerified = false;
        bool integrityPassed = false;
        uint64_t expectedSize = 0;
        uint64_t actualSize = 0;
        int64_t sizeDifference = 0;
        std::wstring integrityMessage;
        
        // Per-Folder Status
        struct FolderStatus {
            std::wstring folderName;
            bool transferred = false;
            uint64_t fileCount = 0;
            uint64_t sizeBytes = 0;
            std::wstring status;
            std::wstring message;
        };
        std::vector<FolderStatus> folderStatuses;
        
        // WiFi Profiles
        bool wifiRestored = false;
        uint64_t wifiProfileCount = 0;
        std::vector<std::wstring> wifiProfiles;
        
        // Registry
        bool registryExported = false;
        bool registryRestored = false;
        uint64_t registryKeysCount = 0;
        
        // Errors and Warnings
        std::vector<std::wstring> errors;
        std::vector<std::wstring> warnings;
        std::vector<std::wstring> failedFiles;
        std::vector<std::wstring> lockedFiles;
        
        // Timing
        time_t operationStartTime = 0;
        time_t operationEndTime = 0;
        double elapsedSeconds = 0;
        
        // Overall Status
        bool overallSuccess = false;
        std::wstring finalMessage;
    };

    // =========================================================================
    // Migration Report Generator Class
    // =========================================================================
    
    class MigrationReportGenerator {
    public:
        MigrationReportGenerator();
        ~MigrationReportGenerator() = default;
        
        // Report Generation
        static MigrationReport CreateImportReport(
            const UserManifest& manifest,
            const ImportResult& importResult,
            const std::wstring& targetProfilePath);
        
        static MigrationReport CreateExportReport(
            const UserManifest& manifest,
            const ExclusionStatistics& exclusionStats,
            bool success,
            const std::wstring& archivePath);
        
        // Report Writing
        static OwResult WriteReport(
            const MigrationReport& report,
            const std::wstring& outputPath);
        
        static OwResult WriteReportToDesktop(
            const MigrationReport& report,
            const std::wstring& profilePath);
        
        static std::wstring GenerateReportContent(const MigrationReport& report);
        
        // Helper Methods
        static std::wstring GetDesktopPath(const std::wstring& profilePath);
        static std::wstring FormatBytes(uint64_t bytes);
        static std::wstring FormatTimestamp(time_t timestamp);
        static std::wstring FormatDuration(double seconds);
        
    private:
        static std::wstring GenerateHeader(const MigrationReport& report);
        static std::wstring GenerateAccountSection(const MigrationReport& report);
        static std::wstring GenerateFileTransferSection(const MigrationReport& report);
        static std::wstring GenerateSkippedDataSection(const MigrationReport& report);
        static std::wstring GenerateIntegritySection(const MigrationReport& report);
        static std::wstring GenerateFolderDetailsSection(const MigrationReport& report);
        static std::wstring GenerateWiFiSection(const MigrationReport& report);
        static std::wstring GenerateErrorsSection(const MigrationReport& report);
        static std::wstring GenerateSummarySection(const MigrationReport& report);
        static std::wstring GetSeparatorLine();
        static std::wstring GetDoubleSeparatorLine();
    };

    // =========================================================================
    // SkippedData Helper Methods
    // =========================================================================
    
    inline void SkippedData::AddSkipped(const std::wstring& path, uint64_t size, ExclusionReason reason) {
        totalSkippedSize += size;
        skippedFileCount++;
        
        switch (reason) {
            case ExclusionReason::CacheFile:
                cacheFilesSize += size;
                cacheFilesCount++;
                break;
            case ExclusionReason::TempFile:
                tempFilesSize += size;
                tempFilesCount++;
                break;
            case ExclusionReason::OutlookOST:
                outlookOstSize += size;
                outlookOstCount++;
                break;
            case ExclusionReason::RecycleBin:
                recycleBinSize += size;
                recycleBinCount++;
                break;
            case ExclusionReason::LargeFile:
                largeFilesSize += size;
                largeFilesCount++;
                break;
            case ExclusionReason::AccessDenied:
                accessDeniedSize += size;
                accessDeniedCount++;
                break;
            default:
                otherExcludedSize += size;
                otherExcludedCount++;
                break;
        }
        
        if (!detailedListTruncated && skippedFiles.size() < maxDetailedEntries) {
            SkippedFileInfo info;
            info.filePath = path;
            info.sizeBytes = size;
            info.reason = reason;
            info.reasonDescription = GetExclusionReasonDescription(reason);
            skippedFiles.push_back(info);
        } else {
            detailedListTruncated = true;
        }
    }
    
    inline std::wstring SkippedData::GetSummaryString() const {
        std::wstringstream ss;
        
        auto formatSize = [](uint64_t bytes) -> std::wstring {
            std::wstringstream s;
            s << std::fixed << std::setprecision(1);
            if (bytes >= 1024ULL * 1024 * 1024) {
                s << (static_cast<double>(bytes) / (1024.0 * 1024 * 1024)) << L" GB";
            } else if (bytes >= 1024ULL * 1024) {
                s << (static_cast<double>(bytes) / (1024.0 * 1024)) << L" MB";
            } else if (bytes >= 1024) {
                s << (static_cast<double>(bytes) / 1024.0) << L" KB";
            } else {
                s << bytes << L" bytes";
            }
            return s.str();
        };
        
        ss << L"Total skipped: " << formatSize(totalSkippedSize) 
           << L" (" << skippedFileCount << L" files)\n";
        
        if (cacheFilesCount > 0)
            ss << L"  - Cache: " << formatSize(cacheFilesSize) << L" (" << cacheFilesCount << L")\n";
        if (tempFilesCount > 0)
            ss << L"  - Temp: " << formatSize(tempFilesSize) << L" (" << tempFilesCount << L")\n";
        if (outlookOstCount > 0)
            ss << L"  - Outlook OST: " << formatSize(outlookOstSize) << L" (" << outlookOstCount << L")\n";
        if (recycleBinCount > 0)
            ss << L"  - Recycle Bin: " << formatSize(recycleBinSize) << L" (" << recycleBinCount << L")\n";
        if (largeFilesCount > 0)
            ss << L"  - Large files: " << formatSize(largeFilesSize) << L" (" << largeFilesCount << L")\n";
        if (accessDeniedCount > 0)
            ss << L"  - Access denied: " << formatSize(accessDeniedSize) << L" (" << accessDeniedCount << L")\n";
        if (otherExcludedCount > 0)
            ss << L"  - Other: " << formatSize(otherExcludedSize) << L" (" << otherExcludedCount << L")\n";
        
        return ss.str();
    }
    
    // =========================================================================
    // IntegrityManifest Helper Methods
    // =========================================================================
    
    inline std::wstring IntegrityManifest::GetSizeDifferenceExplanation() const {
        if (skipped.totalSkippedSize == 0) {
            return L"No files were excluded during export.";
        }
        
        std::wstringstream ss;
        ss << std::fixed << std::setprecision(1);
        
        double originalMB = static_cast<double>(originalProfileSize) / (1024.0 * 1024);
        double exportedMB = static_cast<double>(totalUncompressedSize) / (1024.0 * 1024);
        double skippedMB = static_cast<double>(skipped.totalSkippedSize) / (1024.0 * 1024);
        
        ss << L"Original: " << originalMB << L" MB\n";
        ss << L"Exported: " << exportedMB << L" MB\n";
        ss << L"Skipped: " << skippedMB << L" MB\n\n";
        ss << skipped.GetSummaryString();
        
        return ss.str();
    }

} // namespace MigrationTool

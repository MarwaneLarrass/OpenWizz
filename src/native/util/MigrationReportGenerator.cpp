// ============================================================================
// MigrationReportGenerator.cpp - Migration Report Generation Implementation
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

#include "../include/MigrationReportGenerator.hpp"
#include "../include/Logging.hpp"
#include <filesystem>
#include <iomanip>
#include <ShlObj.h>

namespace fs = std::filesystem;

namespace MigrationTool {

    MigrationReportGenerator::MigrationReportGenerator() {}

    MigrationReport MigrationReportGenerator::CreateImportReport(
        const UserManifest& manifest,
        const ImportResult& importResult,
        const std::wstring& targetProfilePath)
    {
        MigrationReport report;
        
        report.reportVersion = L"1.0";
        report.generatedBy = L"OpenWizz " + manifest.exportVersion;
        report.generatedAt = std::time(nullptr);
        report.isImport = true;
        
        report.sourceUsername = manifest.username;
        report.targetUsername = importResult.targetUsername;
        report.sourceComputer = manifest.sourceComputerName;
        
        wchar_t computerName[MAX_COMPUTERNAME_LENGTH + 1] = {0};
        DWORD computerNameLen = MAX_COMPUTERNAME_LENGTH + 1;
        if (GetComputerNameW(computerName, &computerNameLen)) {
            report.targetComputer = computerName;
        }
        
        report.sourceSid = manifest.originalSid;
        report.targetSid = importResult.targetSid;
        
        report.accountCreated = importResult.userCreated;
        report.accountExisted = importResult.userExisted;
        report.isAdmin = manifest.isAdmin;
        report.passwordWasReset = importResult.passwordWasReset;
        report.mustChangePassword = importResult.passwordExpireSet;
        
        if (importResult.userCreated) {
            report.accountStatusMessage = L"Account created successfully";
            if (importResult.passwordWasReset) {
                report.accountStatusMessage += L"\nTemp password: " + importResult.defaultPasswordUsed;
                if (importResult.passwordExpireSet) {
                    report.accountStatusMessage += L"\nMust change at first login";
                }
            }
        } else if (importResult.userExisted) {
            report.accountStatusMessage = L"Existing account used";
        } else {
            report.accountStatusMessage = L"Account creation failed: " + importResult.errorMessage;
        }
        
        report.totalFilesExpected = manifest.integrity.totalFileCount;
        report.totalFilesTransferred = importResult.filesRestored;
        report.totalFilesFailed = importResult.filesFailed;
        report.totalBytesExpected = manifest.integrity.totalUncompressedSize;
        report.totalBytesTransferred = importResult.bytesRestored;
        
        report.totalSkippedFiles = manifest.integrity.skipped.skippedFileCount;
        report.totalSkippedBytes = manifest.integrity.skipped.totalSkippedSize;
        report.skippedSummary = manifest.integrity.GetSizeDifferenceExplanation();
        
        report.integrityVerified = true;
        report.integrityPassed = importResult.integrityPassed;
        report.expectedSize = importResult.expectedSize;
        report.actualSize = importResult.actualSize;
        report.sizeDifference = importResult.sizeDifference;
        
        report.integrityMessage = importResult.integrityPassed ? 
            L"Integrity check passed" : L"Differences detected";
        for (const auto& warning : importResult.warnings) {
            report.integrityMessage += L"\n  - " + warning;
        }
        
        for (const auto& [folderName, folderInfo] : manifest.integrity.folders) {
            if (!folderInfo.included) continue;
            
            MigrationReport::FolderStatus status;
            status.folderName = folderName;
            status.fileCount = folderInfo.fileCount;
            status.sizeBytes = folderInfo.uncompressedSize;
            
            std::wstring targetFolder = targetProfilePath + L"\\" + folderName;
            status.transferred = fs::exists(targetFolder);
            status.status = status.transferred ? L"OK" : L"Failed";
            status.message = status.transferred ? L"Transferred" : L"Not found";
            
            report.folderStatuses.push_back(status);
        }
        
        report.wifiRestored = manifest.hasWifiProfiles;
        report.wifiProfileCount = manifest.integrity.wifiProfileCount;
        report.registryRestored = manifest.hasRegistry;
        report.registryKeysCount = manifest.integrity.registryKeysExported;
        
        if (!importResult.success && !importResult.errorMessage.empty()) {
            report.errors.push_back(importResult.errorMessage);
        }
        report.warnings = importResult.warnings;
        report.failedFiles = importResult.failedFiles;
        report.lockedFiles = importResult.lockedFiles;
        
        report.overallSuccess = importResult.success;
        
        if (importResult.success) {
            report.finalMessage = L"IMPORT SUCCESSFUL\n\n";
            report.finalMessage += L"Profile imported. User can login as '" + importResult.targetUsername + L".";
            if (report.passwordWasReset) {
                report.finalMessage += L"\n\nIMPORTANT: Temp password set.\n";
                report.finalMessage += L"Password: " + importResult.defaultPasswordUsed + L"\n";
                report.finalMessage += L"Must change at first login.";
            }
        } else {
            report.finalMessage = L"IMPORT FAILED\n\n";
            report.finalMessage += L"See errors section for details.";
        }
        
        return report;
    }
    
    MigrationReport MigrationReportGenerator::CreateExportReport(
        const UserManifest& manifest,
        const ExclusionStatistics& exclusionStats,
        bool success,
        const std::wstring& archivePath)
    {
        MigrationReport report;
        
        report.reportVersion = L"1.0";
        report.generatedBy = L"OpenWizz " + manifest.exportVersion;
        report.generatedAt = std::time(nullptr);
        report.isExport = true;
        
        report.sourceUsername = manifest.username;
        report.sourceComputer = manifest.sourceComputerName;
        report.sourceSid = manifest.originalSid;
        report.isAdmin = manifest.isAdmin;
        report.accountStatusMessage = manifest.isAdmin ? L"Administrator" : L"Standard User";
        
        report.totalFilesExpected = manifest.integrity.totalFileCount + exclusionStats.totalExcludedCount;
        report.totalFilesTransferred = manifest.integrity.totalFileCount;
        report.totalBytesExpected = manifest.integrity.totalUncompressedSize + exclusionStats.totalExcludedSize;
        report.totalBytesTransferred = manifest.integrity.totalUncompressedSize;
        
        report.totalSkippedFiles = exclusionStats.totalExcludedCount;
        report.totalSkippedBytes = exclusionStats.totalExcludedSize;
        report.skippedSummary = exclusionStats.GetSummaryString();
        
        for (const auto& [folderName, folderInfo] : manifest.integrity.folders) {
            MigrationReport::FolderStatus status;
            status.folderName = folderName;
            status.fileCount = folderInfo.fileCount;
            status.sizeBytes = folderInfo.uncompressedSize;
            status.transferred = folderInfo.included;
            status.status = folderInfo.included ? L"OK" : L"Excluded";
            status.message = folderInfo.included ? L"Exported" : L"Not included";
            report.folderStatuses.push_back(status);
        }
        
        report.wifiRestored = manifest.hasWifiProfiles;
        report.wifiProfileCount = manifest.integrity.wifiProfileCount;
        report.registryExported = manifest.hasRegistry;
        report.registryKeysCount = manifest.integrity.registryKeysExported;
        
        report.overallSuccess = success;
        
        if (success) {
            report.finalMessage = L"EXPORT SUCCESSFUL\n\n";
            report.finalMessage += L"Archive: " + archivePath + L"\n\n";
            if (exclusionStats.totalExcludedSize > 0) {
                report.finalMessage += L"Note: " + FormatBytes(exclusionStats.totalExcludedSize) + 
                    L" of cache/temp files excluded.";
            }
        } else {
            report.finalMessage = L"EXPORT FAILED";
        }
        
        return report;
    }

    OwResult MigrationReportGenerator::WriteReport(
        const MigrationReport& report,
        const std::wstring& outputPath)
    {
        try {
            // Use binary mode + manual UTF-8 BOM write to avoid wofstream locale issues
            std::wstring content = GenerateReportContent(report);

            // Convert to UTF-8
            int utf8Size = WideCharToMultiByte(CP_UTF8, 0, content.c_str(), 
                static_cast<int>(content.size()), nullptr, 0, nullptr, nullptr);
            if (utf8Size <= 0) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::GENERIC_FAILURE,
                    L"Failed to convert report to UTF-8",
                    L"MigrationReport") };
            }

            std::string utf8Content(utf8Size, '\0');
            WideCharToMultiByte(CP_UTF8, 0, content.c_str(), 
                static_cast<int>(content.size()), utf8Content.data(), utf8Size, nullptr, nullptr);

            std::ofstream file(outputPath, std::ios::out | std::ios::binary | std::ios::trunc);
            if (!file.is_open()) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::GENERIC_FAILURE,
                    L"Cannot create report file: " + outputPath,
                    L"MigrationReport") };
            }

            // Write UTF-8 BOM
            const char bom[] = { '\xEF', '\xBB', '\xBF' };
            file.write(bom, 3);
            file.write(utf8Content.data(), utf8Content.size());
            file.close();

            OwLog::Success(L"Report written: " + outputPath, L"MigrationReport");
            return { true, {} };
        }
        catch (const std::exception& e) {
            std::string what = e.what();
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                std::wstring(what.begin(), what.end()),
                L"MigrationReport") };
        }
    }
    
    OwResult MigrationReportGenerator::WriteReportToDesktop(
        const MigrationReport& report,
        const std::wstring& profilePath)
    {
        std::wstring desktopPath = GetDesktopPath(profilePath);
        
        if (desktopPath.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::PATH_INVALID,
                L"Cannot determine Desktop path",
                L"MigrationReport") };
        }
        
        if (!fs::exists(desktopPath)) {
            try {
                fs::create_directories(desktopPath);
            } catch (...) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::PATH_INVALID,
                    L"Cannot create Desktop folder",
                    L"MigrationReport") };
            }
        }
        
        std::wstring filename = L"MigrationReport_" + FormatTimestamp(report.generatedAt) + L".txt";
        for (wchar_t& c : filename) {
            if (c == L':' || c == L'/' || c == L'\\' || c == L' ') c = L'_';
        }
        
        return WriteReport(report, desktopPath + L"\\" + filename);
    }

    std::wstring MigrationReportGenerator::GenerateReportContent(const MigrationReport& report) {
        std::wstringstream ss;
        
        ss << GenerateHeader(report);
        ss << GenerateAccountSection(report);
        ss << GenerateFileTransferSection(report);
        
        if (report.totalSkippedBytes > 0) {
            ss << GenerateSkippedDataSection(report);
        }
        
        if (report.isImport) {
            ss << GenerateIntegritySection(report);
        }
        
        ss << GenerateFolderDetailsSection(report);
        ss << GenerateWiFiSection(report);
        
        if (!report.errors.empty() || !report.warnings.empty() || 
            !report.failedFiles.empty() || !report.lockedFiles.empty()) {
            ss << GenerateErrorsSection(report);
        }
        
        ss << GenerateSummarySection(report);
        
        return ss.str();
    }
    
    std::wstring MigrationReportGenerator::GenerateHeader(const MigrationReport& report) {
        std::wstringstream ss;
        
        ss << GetDoubleSeparatorLine();
        ss << L"    OPENWIZZ - MIGRATION REPORT\n";
        ss << GetDoubleSeparatorLine();
        ss << L"\n";
        ss << L"Operation: " << (report.isImport ? L"IMPORT" : L"EXPORT") << L"\n";
        ss << L"Date: " << FormatTimestamp(report.generatedAt) << L"\n";
        ss << L"Generated by: " << report.generatedBy << L"\n";
        if (report.elapsedSeconds > 0) {
            ss << L"Duration: " << FormatDuration(report.elapsedSeconds) << L"\n";
        }
        ss << L"\n";
        
        return ss.str();
    }
    
    std::wstring MigrationReportGenerator::GenerateAccountSection(const MigrationReport& report) {
        std::wstringstream ss;
        
        ss << GetSeparatorLine();
        ss << L"  ACCOUNT INFORMATION\n";
        ss << GetSeparatorLine();
        
        if (report.isImport) {
            ss << L"Source user: " << report.sourceUsername << L"\n";
            ss << L"Target user: " << report.targetUsername << L"\n";
            ss << L"Source PC: " << report.sourceComputer << L"\n";
            ss << L"Target PC: " << report.targetComputer << L"\n";
        } else {
            ss << L"User: " << report.sourceUsername << L"\n";
            ss << L"Computer: " << report.sourceComputer << L"\n";
        }
        
        ss << L"\nAccount type: " << (report.isAdmin ? L"Administrator" : L"Standard") << L"\n";
        
        if (report.isImport) {
            ss << L"\nAccount status:\n";
            if (report.accountCreated) ss << L"  [+] Account created\n";
            else if (report.accountExisted) ss << L"  [=] Existing account used\n";
            else ss << L"  [-] Account creation failed\n";
            
            if (report.passwordWasReset) {
                ss << L"  [!] Temp password set\n";
                if (report.mustChangePassword) ss << L"  [!] Must change at login\n";
            }
            if (!report.targetSid.empty()) ss << L"  SID: " << report.targetSid << L"\n";
        }
        ss << L"\n";
        
        return ss.str();
    }
    
    std::wstring MigrationReportGenerator::GenerateFileTransferSection(const MigrationReport& report) {
        std::wstringstream ss;
        
        ss << GetSeparatorLine();
        ss << L"  FILE TRANSFER\n";
        ss << GetSeparatorLine();
        
        ss << L"Files " << (report.isImport ? L"restored" : L"exported") << L": " 
           << report.totalFilesTransferred;
        if (report.totalFilesExpected > 0) ss << L" / " << report.totalFilesExpected;
        ss << L"\n";
        
        ss << L"Size " << (report.isImport ? L"restored" : L"exported") << L": " 
           << FormatBytes(report.totalBytesTransferred);
        if (report.totalBytesExpected > 0 && report.totalBytesExpected != report.totalBytesTransferred) {
            ss << L" / " << FormatBytes(report.totalBytesExpected);
        }
        ss << L"\n";
        
        if (report.totalFilesFailed > 0) {
            ss << L"Failed: " << report.totalFilesFailed << L"\n";
        }
        
        if (report.totalFilesExpected > 0) {
            double rate = (static_cast<double>(report.totalFilesTransferred) / 
                          static_cast<double>(report.totalFilesExpected)) * 100;
            ss << L"\nSuccess rate: " << std::fixed << std::setprecision(1) << rate << L"%\n";
        }
        ss << L"\n";
        
        return ss.str();
    }
    
    std::wstring MigrationReportGenerator::GenerateSkippedDataSection(const MigrationReport& report) {
        std::wstringstream ss;
        
        ss << GetSeparatorLine();
        ss << L"  SKIPPED FILES (SMART FILTER)\n";
        ss << GetSeparatorLine();
        
        ss << L"Total skipped: " << FormatBytes(report.totalSkippedBytes) 
           << L" (" << report.totalSkippedFiles << L" files)\n\n";
        
        ss << L"Excluded items:\n";
        ss << L"  - Browser/app cache\n";
        ss << L"  - Temporary files\n";
        ss << L"  - Outlook OST (regenerates)\n";
        ss << L"  - Recycle Bin\n\n";
        
        if (!report.skippedSummary.empty()) {
            ss << L"Detail:\n" << report.skippedSummary << L"\n";
        }
        
        ss << L"[!] This is NORMAL - these files regenerate automatically.\n\n";
        
        return ss.str();
    }
    
    std::wstring MigrationReportGenerator::GenerateIntegritySection(const MigrationReport& report) {
        std::wstringstream ss;
        
        ss << GetSeparatorLine();
        ss << L"  INTEGRITY CHECK\n";
        ss << GetSeparatorLine();
        
        ss << (report.integrityPassed ? L"[+] PASSED\n\n" : L"[-] WARNINGS\n\n");
        
        ss << L"Expected: " << FormatBytes(report.expectedSize) << L"\n";
        ss << L"Actual: " << FormatBytes(report.actualSize) << L"\n";
        
        if (report.sizeDifference != 0) {
            ss << L"Difference: " << FormatBytes(std::abs(report.sizeDifference));
            ss << (report.sizeDifference > 0 ? L" (surplus)" : L" (missing)") << L"\n";
        }
        
        ss << L"\n";
        if (!report.integrityMessage.empty()) {
            ss << report.integrityMessage << L"\n\n";
        }
        
        return ss.str();
    }
    
    std::wstring MigrationReportGenerator::GenerateFolderDetailsSection(const MigrationReport& report) {
        std::wstringstream ss;
        
        ss << GetSeparatorLine();
        ss << L"  FOLDER DETAILS\n";
        ss << GetSeparatorLine();
        
        for (const auto& folder : report.folderStatuses) {
            ss << L"  " << folder.folderName << L"\n";
            ss << L"    Files: " << folder.fileCount << L", Size: " << FormatBytes(folder.sizeBytes) << L"\n";
            ss << L"    Status: " << (folder.transferred ? L"[+] " : L"[-] ") << folder.status << L"\n\n";
        }
        
        return ss.str();
    }
    
    std::wstring MigrationReportGenerator::GenerateWiFiSection(const MigrationReport& report) {
        if (!report.wifiRestored && report.wifiProfileCount == 0) return L"";
        
        std::wstringstream ss;
        
        ss << GetSeparatorLine();
        ss << L"  WIFI PROFILES\n";
        ss << GetSeparatorLine();
        
        ss << (report.wifiRestored ? L"[+] " : L"[-] ") << report.wifiProfileCount 
           << L" profile(s) " << (report.isImport ? L"restored" : L"exported") << L"\n";
        
        for (const auto& ssid : report.wifiProfiles) {
            ss << L"  - " << ssid << L"\n";
        }
        ss << L"\n";
        
        return ss.str();
    }
    
    std::wstring MigrationReportGenerator::GenerateErrorsSection(const MigrationReport& report) {
        std::wstringstream ss;
        
        ss << GetSeparatorLine();
        ss << L"  ERRORS AND WARNINGS\n";
        ss << GetSeparatorLine();
        
        if (!report.errors.empty()) {
            ss << L"ERRORS:\n";
            for (const auto& error : report.errors) {
                ss << L"  [-] " << error << L"\n";
            }
            ss << L"\n";
        }
        
        if (!report.warnings.empty()) {
            ss << L"WARNINGS:\n";
            for (const auto& warning : report.warnings) {
                ss << L"  [!] " << warning << L"\n";
            }
            ss << L"\n";
        }
        
        if (!report.failedFiles.empty()) {
            ss << L"FAILED FILES (" << report.failedFiles.size() << L"):\n";
            int count = 0;
            for (const auto& file : report.failedFiles) {
                if (count++ >= 50) {
                    ss << L"  ... and " << (report.failedFiles.size() - 50) << L" more\n";
                    break;
                }
                ss << L"  - " << file << L"\n";
            }
            ss << L"\n";
        }
        
        if (!report.lockedFiles.empty()) {
            ss << L"LOCKED FILES (" << report.lockedFiles.size() << L"):\n";
            int count = 0;
            for (const auto& file : report.lockedFiles) {
                if (count++ >= 20) {
                    ss << L"  ... and " << (report.lockedFiles.size() - 20) << L" more\n";
                    break;
                }
                ss << L"  - " << file << L"\n";
            }
            ss << L"\n";
        }
        
        return ss.str();
    }
    
    std::wstring MigrationReportGenerator::GenerateSummarySection(const MigrationReport& report) {
        std::wstringstream ss;
        
        ss << GetDoubleSeparatorLine();
        ss << L"  SUMMARY\n";
        ss << GetDoubleSeparatorLine();
        
        ss << report.finalMessage << L"\n\n";
        
        ss << GetSeparatorLine();
        ss << L"Generated by OpenWizz - https://github.com/Sartome/OpenWizz\n";
        ss << GetSeparatorLine();
        
        return ss.str();
    }

    std::wstring MigrationReportGenerator::GetDesktopPath(const std::wstring& profilePath) {
        std::wstring desktopPath = profilePath + L"\\Desktop";
        if (fs::exists(desktopPath)) return desktopPath;
        
        desktopPath = profilePath + L"\\Bureau";
        if (fs::exists(desktopPath)) return desktopPath;
        
        return profilePath + L"\\Desktop";
    }
    
    std::wstring MigrationReportGenerator::FormatBytes(uint64_t bytes) {
        std::wstringstream ss;
        ss << std::fixed << std::setprecision(1);
        
        if (bytes >= 1024ULL * 1024 * 1024) {
            ss << (static_cast<double>(bytes) / (1024.0 * 1024 * 1024)) << L" GB";
        } else if (bytes >= 1024ULL * 1024) {
            ss << (static_cast<double>(bytes) / (1024.0 * 1024)) << L" MB";
        } else if (bytes >= 1024) {
            ss << (static_cast<double>(bytes) / 1024.0) << L" KB";
        } else {
            ss << bytes << L" bytes";
        }
        
        return ss.str();
    }
    
    std::wstring MigrationReportGenerator::FormatTimestamp(time_t timestamp) {
        std::tm tm = {};
        localtime_s(&tm, &timestamp);
        
        std::wstringstream ss;
        ss << std::put_time(&tm, L"%Y-%m-%d %H:%M:%S");
        return ss.str();
    }
    
    std::wstring MigrationReportGenerator::FormatDuration(double seconds) {
        std::wstringstream ss;
        
        if (seconds >= 3600) {
            int hours = static_cast<int>(seconds / 3600);
            int mins = static_cast<int>((seconds - hours * 3600) / 60);
            ss << hours << L"h " << mins << L"min";
        } else if (seconds >= 60) {
            int mins = static_cast<int>(seconds / 60);
            int secs = static_cast<int>(seconds) % 60;
            ss << mins << L"min " << secs << L"s";
        } else {
            ss << std::fixed << std::setprecision(1) << seconds << L"s";
        }
        
        return ss.str();
    }
    
    std::wstring MigrationReportGenerator::GetSeparatorLine() {
        return L"------------------------------------------------------------------------\n";
    }
    
    std::wstring MigrationReportGenerator::GetDoubleSeparatorLine() {
        return L"========================================================================\n";
    }

} // namespace MigrationTool

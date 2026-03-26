// ============================================================================
// UserManifest_Manifest.cpp - UserManifestManager: Integrity & Core Methods
// OpenWizz Profile Migration Tool
//
// Extracted from UserManifest.cpp for maintainability.
// Contains: CreateFromUserWithIntegrity, ValidateIntegrity, WriteIntegrityData,
//           ReadIntegrityData, CreateFromUser, GetUserGroups, helpers.
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "../include/UserManifest.hpp"
#include "../include/UserAccountManager.hpp"
#include "../include/Logging.hpp"
#include "../include/ErrorHandling.hpp"
#include <Windows.h>
#include <lm.h>
#include <Sddl.h>
#include <VersionHelpers.h>
#include <algorithm>
#include <memory>
#include <fstream>
#include <sstream>
#include <chrono>
#include <thread>

#pragma comment(lib, "netapi32.lib")
#pragma comment(lib, "advapi32.lib")

namespace MigrationTool {

    namespace {
        constexpr int INTEGRITY_OPEN_MAX_RETRIES = 8;
        constexpr int INTEGRITY_OPEN_BASE_DELAY_MS = 125;

        bool IsTransientIntegrityOpenError(DWORD errorCode) {
            return errorCode == ERROR_SHARING_VIOLATION ||
                   errorCode == ERROR_LOCK_VIOLATION ||
                   errorCode == ERROR_ACCESS_DENIED;
        }

        OwResult ReadIntegrityContentWithRetry(const std::wstring& filePath, std::wstring& content) {
            for (int attempt = 1; attempt <= INTEGRITY_OPEN_MAX_RETRIES; ++attempt) {
                std::wifstream file(filePath);
                if (file.is_open()) {
                    std::wstringstream buffer;
                    buffer << file.rdbuf();
                    content = buffer.str();
                    file.close();
                    return { true, {} };
                }

                DWORD lastError = ERROR_OPEN_FAILED;
                HANDLE probeHandle = ::CreateFileW(
                    filePath.c_str(),
                    GENERIC_READ,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    nullptr,
                    OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL,
                    nullptr);
                if (probeHandle != INVALID_HANDLE_VALUE) {
                    ::CloseHandle(probeHandle);
                } else {
                    lastError = ::GetLastError();
                }

                if (!IsTransientIntegrityOpenError(lastError) || attempt == INTEGRITY_OPEN_MAX_RETRIES) {
                    return { false, ErrorHandling::MakeError(
                        OwErrorCode::PATH_INVALID,
                        L"Integrity file not accessible: " + filePath +
                            L" (Win32=" + std::to_wstring(lastError) + L")",
                        L"UserManifest") };
                }

                OwLog::Warn(L"Integrity file temporarily locked (attempt " +
                    std::to_wstring(attempt) + L"/" + std::to_wstring(INTEGRITY_OPEN_MAX_RETRIES) +
                    L", Win32=" + std::to_wstring(lastError) + L"): " + filePath,
                    L"UserManifest");

                const int delayMs = INTEGRITY_OPEN_BASE_DELAY_MS * attempt;
                std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
            }

            return { false, ErrorHandling::MakeError(
                OwErrorCode::PATH_INVALID,
                L"Integrity file not accessible: " + filePath,
                L"UserManifest") };
        }
    }

    // =========================================================================
    // Enhanced Manifest Functions (Integrity)
    // =========================================================================

    UserManifest UserManifestManager::CreateFromUserWithIntegrity(
        const std::wstring& username,
        const std::wstring& stagingPath,
        const ExportSettings& settings)
    {
        UserManifest manifest = CreateFromUser(username);
        manifest.settings = settings;

        std::wstring filesPath = stagingPath;
        if (!filesPath.empty() && filesPath.back() != L'\\') {
            filesPath += L'\\';
        }
        filesPath += L"Files\\";

        const std::vector<std::pair<std::wstring, bool>> folders = {
            {L"Documents", settings.includeDocuments},
            {L"Desktop", settings.includeDesktop},
            {L"Downloads", settings.includeDownloads},
            {L"Pictures", settings.includePictures},
            {L"Videos", settings.includeVideos},
            {L"Music", settings.includeMusic},
            {L"AppData\\Roaming", settings.includeAppDataRoaming},
            {L"AppData\\Local", settings.includeAppDataLocal},
            {L"AppData\\LocalLow", settings.includeAppDataLocalLow},
            {L"Favorites", settings.includeFavorites},
            {L"Contacts", settings.includeContacts},
            {L"Saved Games", settings.includeSavedGames},
            {L"Links", settings.includeLinks},
            {L"Searches", settings.includeSearches}
        };

        uint64_t totalSize = 0;
        uint64_t totalFiles = 0;
        uint64_t totalDirs = 0;

        for (const auto& [folderName, included] : folders) {
            if (!included) continue;

            std::wstring folderPath = filesPath + folderName;
            if (std::filesystem::exists(folderPath)) {
                FolderIntegrityInfo info = IntegrityVerifier::CalculateFolderIntegrity(
                    folderPath, folderName);
                info.relativePath = L"Files\\" + folderName;
                info.included = true;

                manifest.integrity.folders[folderName] = info;

                totalSize += info.uncompressedSize;
                totalFiles += info.fileCount;
                totalDirs += info.directoryCount;

                OwLog::Debug(L"Integrity: " + folderName +
                    L" - " + std::to_wstring(info.fileCount) + L" files, " +
                    std::to_wstring(info.uncompressedSize / 1024 / 1024) + L" MB",
                    L"UserManifest");
            }
        }

        manifest.integrity.totalUncompressedSize = totalSize;
        manifest.integrity.totalFileCount = totalFiles;
        manifest.integrity.totalDirectoryCount = totalDirs;
        manifest.profileSizeBytes = totalSize;
        manifest.fileCount = totalFiles;

        manifest.integrity.globalChecksum = IntegrityVerifier::CalculateDirectoryChecksum(filesPath);

        OwLog::Success(L"Integrity manifest created: " +
            std::to_wstring(totalFiles) + L" files, " +
            std::to_wstring(totalSize / 1024 / 1024) + L" MB total",
            L"UserManifest");

        return manifest;
    }

    OwResult UserManifestManager::ValidateIntegrity(
        const UserManifest& manifest,
        const std::wstring& restoredPath,
        ImportResult& result)
    {
        OwLog::Info(L"Validating import integrity...", L"UserManifest");

        result.expectedSize = manifest.integrity.totalUncompressedSize;
        result.actualSize = IntegrityVerifier::GetDirectorySize(restoredPath);
        result.sizeDifference = static_cast<int64_t>(result.actualSize) -
            static_cast<int64_t>(result.expectedSize);

        const double tolerance = 0.01;
        double sizeDiff = std::abs(static_cast<double>(result.sizeDifference)) /
            static_cast<double>(result.expectedSize);

        if (sizeDiff > tolerance && result.expectedSize > 0) {
            std::wstring error = L"SIZE MISMATCH! Expected: " +
                std::to_wstring(result.expectedSize / 1024 / 1024) + L" MB, Got: " +
                std::to_wstring(result.actualSize / 1024 / 1024) + L" MB (Diff: " +
                std::to_wstring(result.sizeDifference / 1024 / 1024) + L" MB)";

            OwLog::Error(error, L"UserManifest");
            result.warnings.push_back(error);
            result.integrityPassed = false;

            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, error, L"UserManifest") };
        }

        for (const auto& [folderName, expected] : manifest.integrity.folders) {
            if (!expected.included) continue;

            std::wstring folderPath = restoredPath + L"\\" + folderName;
            std::wstring errorMsg;

            if (!IntegrityVerifier::VerifyFolderIntegrity(folderPath, expected, errorMsg)) {
                result.warnings.push_back(errorMsg);
                OwLog::Warn(errorMsg, L"UserManifest");
            }
        }

        uint64_t actualFiles = IntegrityVerifier::CountFiles(restoredPath);
        if (actualFiles < manifest.integrity.totalFileCount) {
            std::wstring warning = L"File count mismatch: Expected " +
                std::to_wstring(manifest.integrity.totalFileCount) +
                L", Got " + std::to_wstring(actualFiles);
            result.warnings.push_back(warning);
            OwLog::Warn(warning, L"UserManifest");
        }

        result.filesRestored = actualFiles;
        result.bytesRestored = result.actualSize;
        result.integrityPassed = result.warnings.empty();

        if (result.integrityPassed) {
            OwLog::Success(L"Integrity verification PASSED: " +
                std::to_wstring(actualFiles) + L" files, " +
                std::to_wstring(result.actualSize / 1024 / 1024) + L" MB",
                L"UserManifest");
        } else {
            OwLog::Warn(L"Integrity verification completed with " +
                std::to_wstring(result.warnings.size()) + L" warnings",
                L"UserManifest");
        }

        return { true, {} };
    }

    OwResult UserManifestManager::WriteIntegrityData(
        const IntegrityManifest& integrity,
        const std::wstring& directoryPath)
    {
        std::wstring filePath = directoryPath;
        if (!filePath.empty() && filePath.back() != L'\\') {
            filePath += L'\\';
        }
        filePath += INTEGRITY_FILENAME;

        try {
            std::wofstream file(filePath, std::ios::out | std::ios::trunc);
            if (!file.is_open() || file.fail()) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::GENERIC_FAILURE,
                    L"Cannot create integrity file: " + filePath,
                    L"UserManifest") };
            }

            file.exceptions(std::ios::failbit | std::ios::badbit);

            file << L"; OpenWizz Integrity Data\n";
            file << L"[Global]\n";
            file << L"TotalUncompressedSize=" << integrity.totalUncompressedSize << L"\n";
            file << L"TotalCompressedSize=" << integrity.totalCompressedSize << L"\n";
            file << L"TotalFileCount=" << integrity.totalFileCount << L"\n";
            file << L"TotalDirectoryCount=" << integrity.totalDirectoryCount << L"\n";
            file << L"GlobalChecksum=" << integrity.globalChecksum << L"\n";

            file << L"\n[Folders]\n";
            file << L"Count=" << integrity.folders.size() << L"\n";

            int idx = 0;
            for (const auto& [name, info] : integrity.folders) {
                file << L"\n[Folder" << idx << L"]\n";
                file << L"Name=" << info.folderName << L"\n";
                file << L"RelativePath=" << info.relativePath << L"\n";
                file << L"Size=" << info.uncompressedSize << L"\n";
                file << L"FileCount=" << info.fileCount << L"\n";
                file << L"DirectoryCount=" << info.directoryCount << L"\n";
                file << L"Checksum=" << info.checksum << L"\n";
                file << L"Included=" << (info.included ? L"1" : L"0") << L"\n";
                idx++;
            }

            file.flush();
            file.close();
            return { true, {} };
        }
        catch (const std::exception& e) {
            std::string what = e.what();
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                L"Failed to write integrity file: " + filePath + L" - " + std::wstring(what.begin(), what.end()),
                L"UserManifest") };
        }
    }

    OwResult UserManifestManager::ReadIntegrityData(
        const std::wstring& filePath,
        IntegrityManifest& integrity)
    {
        try {
            std::wstring content;
            auto readResult = ReadIntegrityContentWithRetry(filePath, content);
            if (!readResult.success) {
                return readResult;
            }

            integrity.totalUncompressedSize = _wtoi64(
                ReadINIValue(content, L"Global", L"TotalUncompressedSize", L"0").c_str());
            integrity.totalCompressedSize = _wtoi64(
                ReadINIValue(content, L"Global", L"TotalCompressedSize", L"0").c_str());
            integrity.totalFileCount = _wtoi64(
                ReadINIValue(content, L"Global", L"TotalFileCount", L"0").c_str());
            integrity.totalDirectoryCount = _wtoi64(
                ReadINIValue(content, L"Global", L"TotalDirectoryCount", L"0").c_str());
            integrity.globalChecksum = ReadINIValue(content, L"Global", L"GlobalChecksum");

            int folderCount = _wtoi(ReadINIValue(content, L"Folders", L"Count", L"0").c_str());

            for (int i = 0; i < folderCount; i++) {
                std::wstring section = L"Folder" + std::to_wstring(i);
                FolderIntegrityInfo info;

                info.folderName = ReadINIValue(content, section, L"Name");
                info.relativePath = ReadINIValue(content, section, L"RelativePath");
                info.uncompressedSize = _wtoi64(ReadINIValue(content, section, L"Size", L"0").c_str());
                info.fileCount = _wtoi64(ReadINIValue(content, section, L"FileCount", L"0").c_str());
                info.directoryCount = _wtoi64(ReadINIValue(content, section, L"DirectoryCount", L"0").c_str());
                info.checksum = ReadINIValue(content, section, L"Checksum");
                info.included = ParseBool(ReadINIValue(content, section, L"Included", L"0"));

                if (!info.folderName.empty()) {
                    integrity.folders[info.folderName] = info;
                }
            }

            return { true, {} };
        }
        catch (const std::exception& e) {
            std::string what = e.what();
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                std::wstring(what.begin(), what.end()),
                L"UserManifest") };
        }
    }

    // =========================================================================
    // Core UserManifestManager Methods
    // =========================================================================

    UserManifest UserManifestManager::CreateFromUser(const std::wstring& username) {
        UserManifest manifest;

        manifest.username = username;
        manifest.exportTimestamp = std::time(nullptr);
        manifest.exportVersion = L"2.5.0";
        manifest.sourceComputerName = GetComputerName();
        manifest.sourceWindowsVersion = GetWindowsVersion();
        manifest.isLocalAccount = true;

        USER_INFO_2* pUserInfo = nullptr;
        NET_API_STATUS status = NetUserGetInfo(
            nullptr,
            username.c_str(),
            2,
            reinterpret_cast<LPBYTE*>(&pUserInfo)
        );

        if (status == NERR_Success && pUserInfo) {
            manifest.fullName = pUserInfo->usri2_full_name ? pUserInfo->usri2_full_name : L"";
            manifest.description = pUserInfo->usri2_comment ? pUserInfo->usri2_comment : L"";
            NetApiBufferFree(pUserInfo);
        }

        auto sidInfo = UserAccountManager::GetUserSid(username);
        if (sidInfo.valid) {
            manifest.originalSid = sidInfo.sidString;
            manifest.domainName = sidInfo.domainName;
        }

        manifest.groups = GetUserGroups(username);
        manifest.isAdmin = IsUserAdmin(username);

        if (manifest.isAdmin) {
            manifest.accountType = UserAccountType::Administrator;
        } else {
            manifest.accountType = UserAccountType::Standard;
        }

        for (const auto& group : manifest.groups) {
            if (_wcsicmp(group.c_str(), L"Power Users") == 0) {
                manifest.isPowerUser = true;
            }
        }

        OwLog::Info(L"Created manifest for user: " + username +
            L" (Admin: " + (manifest.isAdmin ? L"Yes" : L"No") + L")",
            L"UserManifest");

        return manifest;
    }

    std::vector<std::wstring> UserManifestManager::GetUserGroups(const std::wstring& username) {
        std::vector<std::wstring> groups;

        LPLOCALGROUP_USERS_INFO_0 pBuf = nullptr;
        DWORD entriesRead = 0;
        DWORD totalEntries = 0;

        NET_API_STATUS status = NetUserGetLocalGroups(
            nullptr,
            username.c_str(),
            0,
            LG_INCLUDE_INDIRECT,
            reinterpret_cast<LPBYTE*>(&pBuf),
            MAX_PREFERRED_LENGTH,
            &entriesRead,
            &totalEntries
        );

        if (status == NERR_Success && pBuf) {
            for (DWORD i = 0; i < entriesRead; i++) {
                if (pBuf[i].lgrui0_name) {
                    groups.push_back(pBuf[i].lgrui0_name);
                }
            }
            NetApiBufferFree(pBuf);
        }

        return groups;
    }

    bool UserManifestManager::IsUserAdmin(const std::wstring& username) {
        auto groups = GetUserGroups(username);

        for (const auto& group : groups) {
            if (_wcsicmp(group.c_str(), L"Administrators") == 0 ||
                _wcsicmp(group.c_str(), L"Administrateurs") == 0) {
                return true;
            }
        }

        return false;
    }

    std::wstring UserManifestManager::GetComputerName() {
        wchar_t buffer[MAX_COMPUTERNAME_LENGTH + 1] = {0};
        DWORD size = MAX_COMPUTERNAME_LENGTH + 1;

        if (::GetComputerNameW(buffer, &size)) {
            return buffer;
        }
        return L"Unknown";
    }

    std::wstring UserManifestManager::GetWindowsVersion() {
        std::wstring version = L"Windows ";

        if (IsWindows10OrGreater()) {
            HKEY hKey;
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
                0, KEY_READ, &hKey) == ERROR_SUCCESS) {

                wchar_t buildStr[256] = {0};
                DWORD sz = sizeof(buildStr);
                if (RegQueryValueExW(hKey, L"CurrentBuild", nullptr, nullptr,
                    reinterpret_cast<LPBYTE>(buildStr), &sz) == ERROR_SUCCESS) {

                    int build = _wtoi(buildStr);
                    version += (build >= 22000) ? L"11" : L"10";
                    version += L" (Build " + std::wstring(buildStr) + L")";
                }
                RegCloseKey(hKey);
            }
        } else if (IsWindows8Point1OrGreater()) {
            version += L"8.1";
        } else if (IsWindows8OrGreater()) {
            version += L"8";
        } else if (IsWindows7OrGreater()) {
            version += L"7";
        } else {
            version += L"Unknown";
        }

        return version;
    }

    void UserManifestManager::WriteINISection(std::wofstream& file, const std::wstring& section) {
        file << L"\n[" << section << L"]\n";
    }

    void UserManifestManager::WriteINIValue(std::wofstream& file,
        const std::wstring& key, const std::wstring& value) {
        file << key << L"=" << value << L"\n";
    }

} // namespace MigrationTool

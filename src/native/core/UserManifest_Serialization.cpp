// ============================================================================
// UserManifest_Serialization.cpp - UserManifestManager: INI/XML Serialization
// OpenWizz Profile Migration Tool
//
// Extracted from UserManifest.cpp for maintainability.
// Contains: WriteManifestINI, ReadManifestINI, ReadManifestAuto,
//           ValidateManifest, WriteManifestXML, ReadManifestXML.
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "../include/UserManifest.hpp"
#include "../include/Logging.hpp"
#include "../include/ErrorHandling.hpp"
#include <fstream>
#include <sstream>
#include <filesystem>
#include <chrono>
#include <thread>
#include <Windows.h>

namespace MigrationTool {

    namespace {
        constexpr int MANIFEST_OPEN_MAX_RETRIES = 8;
        constexpr int MANIFEST_OPEN_BASE_DELAY_MS = 125;

        bool IsTransientFileOpenError(DWORD errorCode) {
            return errorCode == ERROR_SHARING_VIOLATION ||
                   errorCode == ERROR_LOCK_VIOLATION ||
                   errorCode == ERROR_ACCESS_DENIED;
        }

        OwResult ReadWideFileContentWithRetry(
            const std::wstring& filePath,
            std::wstring& content,
            std::wstring_view fileType)
        {
            for (int attempt = 1; attempt <= MANIFEST_OPEN_MAX_RETRIES; ++attempt) {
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

                if (!IsTransientFileOpenError(lastError) || attempt == MANIFEST_OPEN_MAX_RETRIES) {
                    return { false, ErrorHandling::MakeError(
                        OwErrorCode::PATH_INVALID,
                        std::wstring(fileType) + L" file not accessible: " + filePath +
                            L" (Win32=" + std::to_wstring(lastError) + L")",
                        L"UserManifest") };
                }

                OwLog::Warn(std::wstring(fileType) + L" temporarily locked (attempt " +
                    std::to_wstring(attempt) + L"/" + std::to_wstring(MANIFEST_OPEN_MAX_RETRIES) +
                    L", Win32=" + std::to_wstring(lastError) + L"): " + filePath,
                    L"UserManifest");

                const int delayMs = MANIFEST_OPEN_BASE_DELAY_MS * attempt;
                std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
            }

            return { false, ErrorHandling::MakeError(
                OwErrorCode::PATH_INVALID,
                std::wstring(fileType) + L" file not accessible: " + filePath,
                L"UserManifest") };
        }
    }

    // =========================================================================
    // INI Serialization
    // =========================================================================

    OwResult UserManifestManager::WriteManifestINI(
        const UserManifest& manifest,
        const std::wstring& directoryPath)
    {
        std::wstring filePath = directoryPath;
        if (!filePath.empty() && filePath.back() != L'\\') {
            filePath += L'\\';
        }
        filePath += MANIFEST_FILENAME;

        try {
            std::wofstream file(filePath, std::ios::out | std::ios::trunc);
            if (!file.is_open() || file.fail()) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::GENERIC_FAILURE,
                    L"Cannot create manifest file: " + filePath,
                    L"UserManifest") };
            }

            file.exceptions(std::ios::failbit | std::ios::badbit);

            // === Header ===
            file << L"; OpenWizz User Profile Manifest\n";
            file << L"; DO NOT MODIFY THIS FILE - Required for import\n";
            file << L"; Generated: " << manifest.exportTimestamp << L"\n";

            // === [Identity] Section ===
            WriteINISection(file, L"Identity");
            WriteINIValue(file, L"Username", manifest.username);
            WriteINIValue(file, L"FullName", manifest.fullName);
            WriteINIValue(file, L"Description", manifest.description);
            WriteINIValue(file, L"OriginalSID", manifest.originalSid);

            // === [AccountType] Section ===
            WriteINISection(file, L"AccountType");
            WriteINIValue(file, L"Type", std::to_wstring(static_cast<int>(manifest.accountType)));
            WriteINIValue(file, L"IsAdmin", manifest.isAdmin ? L"1" : L"0");
            WriteINIValue(file, L"IsPowerUser", manifest.isPowerUser ? L"1" : L"0");
            WriteINIValue(file, L"IsLocalAccount", manifest.isLocalAccount ? L"1" : L"0");
            WriteINIValue(file, L"DomainName", manifest.domainName);

            // === [Groups] Section ===
            WriteINISection(file, L"Groups");
            WriteINIValue(file, L"Count", std::to_wstring(manifest.groups.size()));
            for (size_t i = 0; i < manifest.groups.size(); i++) {
                WriteINIValue(file, L"Group" + std::to_wstring(i), manifest.groups[i]);
            }

            // === [Profile] Section ===
            WriteINISection(file, L"Profile");
            WriteINIValue(file, L"OriginalPath", manifest.originalProfilePath);
            WriteINIValue(file, L"SizeBytes", std::to_wstring(manifest.profileSizeBytes));
            WriteINIValue(file, L"FileCount", std::to_wstring(manifest.fileCount));

            // === [Export] Section ===
            WriteINISection(file, L"Export");
            WriteINIValue(file, L"Version", manifest.exportVersion);
            WriteINIValue(file, L"SourceComputer", manifest.sourceComputerName);
            WriteINIValue(file, L"SourceWindows", manifest.sourceWindowsVersion);
            WriteINIValue(file, L"Timestamp", std::to_wstring(manifest.exportTimestamp));

            // === [Content] Section ===
            WriteINISection(file, L"Content");
            WriteINIValue(file, L"HasWifiProfiles", manifest.hasWifiProfiles ? L"1" : L"0");
            WriteINIValue(file, L"HasRegistry", manifest.hasRegistry ? L"1" : L"0");
            WriteINIValue(file, L"HasDocuments", manifest.hasDocuments ? L"1" : L"0");
            WriteINIValue(file, L"HasDesktop", manifest.hasDesktop ? L"1" : L"0");
            WriteINIValue(file, L"HasDownloads", manifest.hasDownloads ? L"1" : L"0");
            WriteINIValue(file, L"HasAppData", manifest.hasAppData ? L"1" : L"0");
            WriteINIValue(file, L"HasPictures", manifest.hasPictures ? L"1" : L"0");
            WriteINIValue(file, L"HasVideos", manifest.hasVideos ? L"1" : L"0");
            WriteINIValue(file, L"HasMusic", manifest.hasMusic ? L"1" : L"0");

            // === [Checksums] Section ===
            WriteINISection(file, L"Checksums");
            WriteINIValue(file, L"ManifestChecksum", manifest.manifestChecksum);
            WriteINIValue(file, L"ArchiveChecksum", manifest.archiveChecksum);

            file.flush();
            file.close();

            OwLog::Success(L"Manifest written: " + filePath, L"UserManifest");
            return { true, {} };
        }
        catch (const std::exception& e) {
            std::string what = e.what();
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                L"Failed to write manifest file: " + filePath + L" - " + std::wstring(what.begin(), what.end()),
                L"UserManifest") };
        }
    }

    std::wstring UserManifestManager::ReadINIValue(
        const std::wstring& content,
        const std::wstring& section,
        const std::wstring& key,
        const std::wstring& defaultValue)
    {
        std::wstring sectionHeader = L"[" + section + L"]";
        size_t sectionPos = content.find(sectionHeader);
        if (sectionPos == std::wstring::npos) {
            return defaultValue;
        }

        size_t nextSection = content.find(L"\n[", sectionPos + 1);
        std::wstring sectionContent = content.substr(
            sectionPos,
            nextSection == std::wstring::npos ? std::wstring::npos : nextSection - sectionPos
        );

        std::wstring keyPattern = L"\n" + key + L"=";
        size_t keyPos = sectionContent.find(keyPattern);
        if (keyPos == std::wstring::npos) {
            keyPattern = key + L"=";
            keyPos = sectionContent.find(keyPattern);
            if (keyPos == std::wstring::npos) {
                return defaultValue;
            }
        } else {
            keyPos += 1;
        }

        size_t valueStart = keyPos + key.length() + 1;
        size_t valueEnd = sectionContent.find(L"\n", valueStart);
        if (valueEnd == std::wstring::npos) {
            valueEnd = sectionContent.length();
        }

        std::wstring value = sectionContent.substr(valueStart, valueEnd - valueStart);

        if (!value.empty() && value.back() == L'\r') {
            value.pop_back();
        }

        return value;
    }

    bool UserManifestManager::ParseBool(const std::wstring& value) {
        return value == L"1" ||
               _wcsicmp(value.c_str(), L"true") == 0 ||
               _wcsicmp(value.c_str(), L"yes") == 0;
    }

    OwResult UserManifestManager::ReadManifestINI(
        const std::wstring& filePath,
        UserManifest& manifest)
    {
        try {
            constexpr uint64_t MAX_MANIFEST_SIZE = 50ULL * 1024 * 1024;
            std::error_code ec;
            auto fileSize = std::filesystem::file_size(filePath, ec);
            if (!ec && fileSize > MAX_MANIFEST_SIZE) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::INTERNAL_EXCEPTION,
                    L"Manifest file is too large (" + std::to_wstring(fileSize / 1024 / 1024) + L" MB). Maximum: 50 MB",
                    L"UserManifest") };
            }

            std::wstring content;
            auto readResult = ReadWideFileContentWithRetry(filePath, content, L"Manifest");
            if (!readResult.success) {
                return readResult;
            }

            if (!content.empty() && (content[0] == L'\xFEFF' || content[0] == L'\xEF')) {
                content = content.substr(1);
            }

            // [Identity]
            manifest.username = ReadINIValue(content, L"Identity", L"Username");
            manifest.fullName = ReadINIValue(content, L"Identity", L"FullName");
            manifest.description = ReadINIValue(content, L"Identity", L"Description");
            manifest.originalSid = ReadINIValue(content, L"Identity", L"OriginalSID");

            // [AccountType]
            int typeInt = _wtoi(ReadINIValue(content, L"AccountType", L"Type", L"0").c_str());
            manifest.accountType = static_cast<UserAccountType>(typeInt);
            manifest.isAdmin = ParseBool(ReadINIValue(content, L"AccountType", L"IsAdmin", L"0"));
            manifest.isPowerUser = ParseBool(ReadINIValue(content, L"AccountType", L"IsPowerUser", L"0"));
            manifest.isLocalAccount = ParseBool(ReadINIValue(content, L"AccountType", L"IsLocalAccount", L"1"));
            manifest.domainName = ReadINIValue(content, L"AccountType", L"DomainName");

            // [Groups]
            int groupCount = _wtoi(ReadINIValue(content, L"Groups", L"Count", L"0").c_str());
            if (groupCount < 0 || groupCount > 1000) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::INTERNAL_EXCEPTION,
                    L"Invalid group count in manifest: " + std::to_wstring(groupCount),
                    L"UserManifest") };
            }
            manifest.groups.clear();
            for (int i = 0; i < groupCount; i++) {
                std::wstring group = ReadINIValue(content, L"Groups", L"Group" + std::to_wstring(i));
                if (!group.empty()) {
                    manifest.groups.push_back(group);
                }
            }

            // [Profile]
            manifest.originalProfilePath = ReadINIValue(content, L"Profile", L"OriginalPath");
            manifest.profileSizeBytes = _wtoi64(ReadINIValue(content, L"Profile", L"SizeBytes", L"0").c_str());
            manifest.fileCount = _wtoi64(ReadINIValue(content, L"Profile", L"FileCount", L"0").c_str());

            // [Export]
            manifest.exportVersion = ReadINIValue(content, L"Export", L"Version");
            manifest.sourceComputerName = ReadINIValue(content, L"Export", L"SourceComputer");
            manifest.sourceWindowsVersion = ReadINIValue(content, L"Export", L"SourceWindows");
            manifest.exportTimestamp = _wtoi64(ReadINIValue(content, L"Export", L"Timestamp", L"0").c_str());

            // [Content]
            manifest.hasWifiProfiles = ParseBool(ReadINIValue(content, L"Content", L"HasWifiProfiles", L"0"));
            manifest.hasRegistry = ParseBool(ReadINIValue(content, L"Content", L"HasRegistry", L"0"));
            manifest.hasDocuments = ParseBool(ReadINIValue(content, L"Content", L"HasDocuments", L"0"));
            manifest.hasDesktop = ParseBool(ReadINIValue(content, L"Content", L"HasDesktop", L"0"));
            manifest.hasDownloads = ParseBool(ReadINIValue(content, L"Content", L"HasDownloads", L"0"));
            manifest.hasAppData = ParseBool(ReadINIValue(content, L"Content", L"HasAppData", L"0"));
            manifest.hasPictures = ParseBool(ReadINIValue(content, L"Content", L"HasPictures", L"0"));
            manifest.hasVideos = ParseBool(ReadINIValue(content, L"Content", L"HasVideos", L"0"));
            manifest.hasMusic = ParseBool(ReadINIValue(content, L"Content", L"HasMusic", L"0"));

            // [Checksums]
            manifest.manifestChecksum = ReadINIValue(content, L"Checksums", L"ManifestChecksum");
            manifest.archiveChecksum = ReadINIValue(content, L"Checksums", L"ArchiveChecksum");

            OwLog::Success(L"Manifest read: " + manifest.username +
                L" (Admin: " + (manifest.isAdmin ? L"Yes" : L"No") + L")", L"UserManifest");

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

    OwResult UserManifestManager::ReadManifestAuto(
        const std::wstring& directoryPath,
        UserManifest& manifest)
    {
        std::wstring basePath = directoryPath;
        if (!basePath.empty() && basePath.back() != L'\\') {
            basePath += L'\\';
        }

        std::wstring iniPath = basePath + MANIFEST_FILENAME;
        if (std::filesystem::exists(iniPath)) {
            return ReadManifestINI(iniPath, manifest);
        }

        std::wstring xmlPath = basePath + MANIFEST_XML_FILENAME;
        if (std::filesystem::exists(xmlPath)) {
            return ReadManifestXML(xmlPath, manifest);
        }

        std::wstring legacyPath = basePath + L"metadata.xml";
        if (std::filesystem::exists(legacyPath)) {
            manifest.username = L"";
            manifest.isAdmin = false;
            manifest.accountType = UserAccountType::Standard;

            OwLog::Warn(L"Legacy metadata.xml found - user info may be incomplete", L"UserManifest");
            return { true, {} };
        }

        return { false, ErrorHandling::MakeError(
            OwErrorCode::PATH_INVALID,
            L"No manifest file found in: " + directoryPath,
            L"UserManifest") };
    }

    OwResult UserManifestManager::ValidateManifest(const UserManifest& manifest) {
        std::wstring errors;

        if (manifest.username.empty()) {
            errors += L"Username is required. ";
        }

        const std::wstring invalidChars = L"\\/:*?\"<>|";
        for (wchar_t c : manifest.username) {
            if (invalidChars.find(c) != std::wstring::npos) {
                errors += L"Username contains invalid character: " + std::wstring(1, c) + L". ";
                break;
            }
        }

        if (manifest.username.length() > 20) {
            errors += L"Username is too long (max 20 characters). ";
        }

        if (!errors.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                errors,
                L"UserManifest") };
        }

        return { true, {} };
    }

    // =========================================================================
    // XML Format
    // ===========================================================================

    std::wstring UserManifestManager::EscapeXML(const std::wstring& input) {
        std::wstring output;
        output.reserve(static_cast<size_t>(input.size() * 1.1));

        for (wchar_t c : input) {
            switch (c) {
                case L'&': output += L"&amp;"; break;
                case L'<': output += L"&lt;"; break;
                case L'>': output += L"&gt;"; break;
                case L'"': output += L"&quot;"; break;
                case L'\'': output += L"&apos;"; break;
                default: output += c;
            }
        }

        return output;
    }

    OwResult UserManifestManager::WriteManifestXML(
        const UserManifest& manifest,
        const std::wstring& directoryPath)
    {
        std::wstring filePath = directoryPath;
        if (!filePath.empty() && filePath.back() != L'\\') {
            filePath += L'\\';
        }
        filePath += MANIFEST_XML_FILENAME;

        try {
            std::wofstream file(filePath, std::ios::out | std::ios::trunc);
            if (!file.is_open() || file.fail()) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::GENERIC_FAILURE,
                    L"Cannot create manifest file: " + filePath,
                    L"UserManifest") };
            }

            file.exceptions(std::ios::failbit | std::ios::badbit);

            file << L"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
            file << L"<OpenWizzManifest version=\"2.4\">\n";

            file << L"  <Identity>\n";
            file << L"    <Username>" << EscapeXML(manifest.username) << L"</Username>\n";
            file << L"    <FullName>" << EscapeXML(manifest.fullName) << L"</FullName>\n";
            file << L"    <Description>" << EscapeXML(manifest.description) << L"</Description>\n";
            file << L"    <OriginalSID>" << EscapeXML(manifest.originalSid) << L"</OriginalSID>\n";
            file << L"  </Identity>\n";

            file << L"  <AccountType>\n";
            file << L"    <Type>" << static_cast<int>(manifest.accountType) << L"</Type>\n";
            file << L"    <IsAdmin>" << (manifest.isAdmin ? L"true" : L"false") << L"</IsAdmin>\n";
            file << L"    <IsPowerUser>" << (manifest.isPowerUser ? L"true" : L"false") << L"</IsPowerUser>\n";
            file << L"    <IsLocalAccount>" << (manifest.isLocalAccount ? L"true" : L"false") << L"</IsLocalAccount>\n";
            file << L"    <DomainName>" << EscapeXML(manifest.domainName) << L"</DomainName>\n";
            file << L"  </AccountType>\n";

            file << L"  <Groups>\n";
            for (const auto& group : manifest.groups) {
                file << L"    <Group>" << EscapeXML(group) << L"</Group>\n";
            }
            file << L"  </Groups>\n";

            file << L"  <Export>\n";
            file << L"    <Version>" << EscapeXML(manifest.exportVersion) << L"</Version>\n";
            file << L"    <SourceComputer>" << EscapeXML(manifest.sourceComputerName) << L"</SourceComputer>\n";
            file << L"    <SourceWindows>" << EscapeXML(manifest.sourceWindowsVersion) << L"</SourceWindows>\n";
            file << L"    <Timestamp>" << manifest.exportTimestamp << L"</Timestamp>\n";
            file << L"  </Export>\n";

            file << L"  <Content>\n";
            file << L"    <WiFiProfiles>" << (manifest.hasWifiProfiles ? L"true" : L"false") << L"</WiFiProfiles>\n";
            file << L"    <Registry>" << (manifest.hasRegistry ? L"true" : L"false") << L"</Registry>\n";
            file << L"    <Documents>" << (manifest.hasDocuments ? L"true" : L"false") << L"</Documents>\n";
            file << L"    <Desktop>" << (manifest.hasDesktop ? L"true" : L"false") << L"</Desktop>\n";
            file << L"    <Downloads>" << (manifest.hasDownloads ? L"true" : L"false") << L"</Downloads>\n";
            file << L"    <AppData>" << (manifest.hasAppData ? L"true" : L"false") << L"</AppData>\n";
            file << L"    <Pictures>" << (manifest.hasPictures ? L"true" : L"false") << L"</Pictures>\n";
            file << L"    <Videos>" << (manifest.hasVideos ? L"true" : L"false") << L"</Videos>\n";
            file << L"    <Music>" << (manifest.hasMusic ? L"true" : L"false") << L"</Music>\n";
            file << L"  </Content>\n";

            file << L"</OpenWizzManifest>\n";
            file.flush();
            file.close();

            OwLog::Success(L"XML Manifest written: " + filePath, L"UserManifest");
            return { true, {} };
        }
        catch (const std::exception& e) {
            std::string what = e.what();
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                L"Failed to write XML manifest file: " + filePath + L" - " + std::wstring(what.begin(), what.end()),
                L"UserManifest") };
        }
    }

    OwResult UserManifestManager::ReadManifestXML(
        const std::wstring& filePath,
        UserManifest& manifest)
    {
        try {
            constexpr uint64_t MAX_MANIFEST_SIZE = 50ULL * 1024 * 1024;
            std::error_code ec;
            auto fileSize = std::filesystem::file_size(filePath, ec);
            if (!ec && fileSize > MAX_MANIFEST_SIZE) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::INTERNAL_EXCEPTION,
                    L"Manifest XML file is too large (" + std::to_wstring(fileSize / 1024 / 1024) + L" MB). Maximum: 50 MB",
                    L"UserManifest") };
            }

            std::wstring content;
            auto readResult = ReadWideFileContentWithRetry(filePath, content, L"Manifest XML");
            if (!readResult.success) {
                return readResult;
            }

            auto extractTag = [&content](const std::wstring& tag) -> std::wstring {
                std::wstring openTag = L"<" + tag + L">";
                std::wstring closeTag = L"</" + tag + L">";

                size_t start = content.find(openTag);
                if (start == std::wstring::npos) return L"";
                start += openTag.length();

                size_t end = content.find(closeTag, start);
                if (end == std::wstring::npos) return L"";

                return content.substr(start, end - start);
            };

            manifest.username = extractTag(L"Username");
            manifest.fullName = extractTag(L"FullName");
            manifest.description = extractTag(L"Description");
            manifest.originalSid = extractTag(L"OriginalSID");

            manifest.isAdmin = extractTag(L"IsAdmin") == L"true";
            manifest.isPowerUser = extractTag(L"IsPowerUser") == L"true";
            manifest.isLocalAccount = extractTag(L"IsLocalAccount") == L"true";
            manifest.domainName = extractTag(L"DomainName");

            int typeInt = _wtoi(extractTag(L"Type").c_str());
            manifest.accountType = static_cast<UserAccountType>(typeInt);

            manifest.exportVersion = extractTag(L"Version");
            manifest.sourceComputerName = extractTag(L"SourceComputer");
            manifest.sourceWindowsVersion = extractTag(L"SourceWindows");

            manifest.hasWifiProfiles = extractTag(L"WiFiProfiles") == L"true";
            manifest.hasRegistry = extractTag(L"Registry") == L"true";
            manifest.hasDocuments = extractTag(L"Documents") == L"true";
            manifest.hasDesktop = extractTag(L"Desktop") == L"true";
            manifest.hasDownloads = extractTag(L"Downloads") == L"true";
            manifest.hasAppData = extractTag(L"AppData") == L"true";
            manifest.hasPictures = extractTag(L"Pictures") == L"true";
            manifest.hasVideos = extractTag(L"Videos") == L"true";
            manifest.hasMusic = extractTag(L"Music") == L"true";

            manifest.groups.clear();
            size_t pos = 0;
            while ((pos = content.find(L"<Group>", pos)) != std::wstring::npos) {
                size_t start = pos + 7;
                size_t end = content.find(L"</Group>", start);
                if (end != std::wstring::npos) {
                    manifest.groups.push_back(content.substr(start, end - start));
                }
                pos = end;
            }

            OwLog::Success(L"XML Manifest read: " + manifest.username, L"UserManifest");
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

} // namespace MigrationTool

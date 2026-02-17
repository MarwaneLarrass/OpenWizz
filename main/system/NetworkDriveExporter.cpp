// ============================================================================
// NetworkDriveExporter.cpp - Network Drive Export/Import
// OpenWizz Profile Migration Tool
//
// Enumerates persistent mapped drives from the user registry hive
// (HKCU\Network or HKU\{sid}\Network) and the live WNet session.
// Saves to / restores from a JSON manifest inside the migration archive.
//
// Safety:
// - No credentials are stored (only UNC paths and drive letters).
// - Import uses CONNECT_INTERACTIVE so Windows will prompt for auth
//   if the target share requires it.
// - All WNet calls are guarded with error logging.
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../header/NetworkDriveExporter.hpp"
#include "../header/Logging.hpp"

#include <windows.h>
#include <winnetwk.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <algorithm>

#pragma comment(lib, "mpr.lib")

namespace fs = std::filesystem;

namespace MigrationTool {

    // ========================================================================
    // Helpers
    // ========================================================================

    static std::wstring EscapeJson(const std::wstring& s) {
        std::wstring out;
        out.reserve(s.size() + 8);
        for (wchar_t ch : s) {
            switch (ch) {
                case L'\\': out += L"\\\\"; break;
                case L'"':  out += L"\\\""; break;
                case L'\n': out += L"\\n";  break;
                case L'\r': out += L"\\r";  break;
                case L'\t': out += L"\\t";  break;
                default:    out += ch;       break;
            }
        }
        return out;
    }

    static std::wstring UnescapeJson(const std::wstring& s) {
        std::wstring out;
        out.reserve(s.size());
        for (size_t i = 0; i < s.size(); ++i) {
            if (s[i] == L'\\' && i + 1 < s.size()) {
                switch (s[i + 1]) {
                    case L'\\': out += L'\\'; ++i; break;
                    case L'"':  out += L'"';  ++i; break;
                    case L'n':  out += L'\n'; ++i; break;
                    case L'r':  out += L'\r'; ++i; break;
                    case L't':  out += L'\t'; ++i; break;
                    default:    out += s[i];        break;
                }
            } else {
                out += s[i];
            }
        }
        return out;
    }

    /// Extract the value between quotes after a colon for a JSON key
    static std::wstring ExtractJsonStringValue(const std::wstring& line) {
        auto colonPos = line.find(L':');
        if (colonPos == std::wstring::npos) return L"";

        auto firstQuote = line.find(L'"', colonPos + 1);
        if (firstQuote == std::wstring::npos) return L"";

        auto lastQuote = line.rfind(L'"');
        if (lastQuote <= firstQuote) return L"";

        return UnescapeJson(line.substr(firstQuote + 1, lastQuote - firstQuote - 1));
    }

    static bool ExtractJsonBoolValue(const std::wstring& line) {
        return line.find(L"true") != std::wstring::npos;
    }

    // ========================================================================
    // Enumerate Mapped Drives (live WNet session)
    // ========================================================================

    std::vector<NetworkDriveInfo> NetworkDriveExporter::EnumerateMappedDrives() {
        std::vector<NetworkDriveInfo> drives;

        HANDLE hEnum = nullptr;
        DWORD result = WNetOpenEnumW(
            RESOURCE_REMEMBERED, RESOURCETYPE_DISK,
            0, nullptr, &hEnum);

        if (result != NO_ERROR) {
            OwLog::Warn(L"[NET-DRIVE] WNetOpenEnum failed, rc=" +
                        std::to_wstring(result), L"NetworkDrive");
            return drives;
        }

        constexpr DWORD kBufSize = 16384;
        auto buffer = std::make_unique<BYTE[]>(kBufSize);

        for (;;) {
            DWORD count = static_cast<DWORD>(-1);
            DWORD bufSize = kBufSize;
            result = WNetEnumResourceW(hEnum, &count,
                                       buffer.get(), &bufSize);

            if (result == ERROR_NO_MORE_ITEMS) break;
            if (result != NO_ERROR) {
                OwLog::Warn(L"[NET-DRIVE] WNetEnumResource failed, rc=" +
                            std::to_wstring(result), L"NetworkDrive");
                break;
            }

            auto pResource = reinterpret_cast<NETRESOURCEW*>(buffer.get());
            for (DWORD i = 0; i < count; ++i) {
                NetworkDriveInfo info;

                if (pResource[i].lpLocalName && wcslen(pResource[i].lpLocalName) >= 1) {
                    info.driveLetter = towupper(pResource[i].lpLocalName[0]);
                } else {
                    continue;
                }

                if (pResource[i].lpRemoteName) {
                    info.remotePath = pResource[i].lpRemoteName;
                }

                if (pResource[i].lpProvider) {
                    info.providerName = pResource[i].lpProvider;
                }

                info.isPersistent = true; // RESOURCE_REMEMBERED = persistent
                drives.push_back(std::move(info));
            }
        }

        WNetCloseEnum(hEnum);

        OwLog::Info(L"[NET-DRIVE] Enumerated " + std::to_wstring(drives.size()) +
                    L" mapped drives (WNet)", L"NetworkDrive");
        return drives;
    }

    // ========================================================================
    // Enumerate Persistent Drives (registry)
    // ========================================================================

    std::vector<NetworkDriveInfo> NetworkDriveExporter::EnumeratePersistentDrives(
        const std::wstring& userSid)
    {
        std::vector<NetworkDriveInfo> drives;

        // Registry path: HKCU\Network  or  HKU\{sid}\Network
        // Under Network, each subkey is the drive letter (e.g. "Z")
        // with values: RemotePath (REG_SZ), ProviderName (REG_SZ),
        //              ConnectionType (REG_DWORD), UserName (REG_SZ)

        HKEY hRoot = HKEY_CURRENT_USER;
        std::wstring subKeyPath = L"Network";

        if (!userSid.empty()) {
            hRoot = HKEY_USERS;
            subKeyPath = userSid + L"\\Network";
        }

        HKEY hNetwork = nullptr;
        LONG rc = RegOpenKeyExW(hRoot, subKeyPath.c_str(),
                                0, KEY_READ, &hNetwork);
        if (rc != ERROR_SUCCESS) {
            OwLog::Debug(L"[NET-DRIVE] No Network key found (rc=" +
                         std::to_wstring(rc) + L")", L"NetworkDrive");
            return drives;
        }

        // Enumerate subkeys (each is a drive letter)
        wchar_t subKeyName[16];
        DWORD subKeyNameLen;
        for (DWORD idx = 0; ; ++idx) {
            subKeyNameLen = _countof(subKeyName);
            rc = RegEnumKeyExW(hNetwork, idx, subKeyName, &subKeyNameLen,
                               nullptr, nullptr, nullptr, nullptr);
            if (rc != ERROR_SUCCESS) break;

            NetworkDriveInfo info;
            info.driveLetter = towupper(subKeyName[0]);
            info.isPersistent = true;

            // Open the drive letter subkey to read values
            HKEY hDriveKey = nullptr;
            rc = RegOpenKeyExW(hNetwork, subKeyName, 0, KEY_READ, &hDriveKey);
            if (rc != ERROR_SUCCESS) continue;

            // Read RemotePath
            wchar_t remotePath[512];
            DWORD remotePathSize = sizeof(remotePath);
            DWORD type = 0;
            rc = RegQueryValueExW(hDriveKey, L"RemotePath", nullptr, &type,
                                  reinterpret_cast<BYTE*>(remotePath), &remotePathSize);
            if (rc == ERROR_SUCCESS && type == REG_SZ) {
                info.remotePath = remotePath;
            }

            // Read ProviderName
            wchar_t providerName[256];
            DWORD providerNameSize = sizeof(providerName);
            rc = RegQueryValueExW(hDriveKey, L"ProviderName", nullptr, &type,
                                  reinterpret_cast<BYTE*>(providerName), &providerNameSize);
            if (rc == ERROR_SUCCESS && type == REG_SZ) {
                info.providerName = providerName;
            }

            RegCloseKey(hDriveKey);

            if (!info.remotePath.empty()) {
                drives.push_back(std::move(info));
            }
        }

        RegCloseKey(hNetwork);

        OwLog::Info(L"[NET-DRIVE] Enumerated " + std::to_wstring(drives.size()) +
                    L" persistent drives (registry)", L"NetworkDrive");
        return drives;
    }

    // ========================================================================
    // Export Drives to JSON
    // ========================================================================

    NetworkDriveExportResult NetworkDriveExporter::ExportDrives(
        const std::wstring& destinationFolder,
        const std::wstring& userSid,
        const NetworkDriveExportOptions& options)
    {
        NetworkDriveExportResult result;

        OwLog::Info(L"[NET-DRIVE] Starting network drive export to: " +
                    destinationFolder, L"NetworkDrive");

        // Combine results from both sources, prefer registry (persistent)
        auto persistentDrives = EnumeratePersistentDrives(userSid);
        auto liveDrives = EnumerateMappedDrives();

        // Merge: start with persistent, add live drives not already present
        std::vector<NetworkDriveInfo> allDrives = persistentDrives;
        for (const auto& liveDrive : liveDrives) {
            bool found = false;
            for (const auto& existing : allDrives) {
                if (existing.driveLetter == liveDrive.driveLetter) {
                    found = true;
                    break;
                }
            }
            if (!found) {
                allDrives.push_back(liveDrive);
            }
        }

        if (allDrives.empty()) {
            result.success = true;
            result.message = L"No mapped network drives found";
            result.driveCount = 0;
            OwLog::Info(L"[NET-DRIVE] No drives to export", L"NetworkDrive");
            return result;
        }

        if (options.dryRun) {
            result.success = true;
            result.message = L"[DRY-RUN] Would export " +
                             std::to_wstring(allDrives.size()) + L" drives";
            result.driveCount = static_cast<int>(allDrives.size());
            return result;
        }

        // Ensure destination exists
        std::error_code ec;
        fs::create_directories(destinationFolder, ec);

        std::wstring filePath = (fs::path(destinationFolder) / kDrivesFileName).wstring();

        if (!SaveDrivesToJson(allDrives, filePath)) {
            result.success = false;
            result.message = L"Failed to write " + filePath;
            OwLog::Error(result.message, L"NetworkDrive");
            return result;
        }

        result.success = true;
        result.driveCount = static_cast<int>(allDrives.size());
        result.exportFilePath = filePath;
        result.message = L"Exported " + std::to_wstring(allDrives.size()) +
                         L" network drive(s)";

        OwLog::Success(result.message, L"NetworkDrive");
        return result;
    }

    // ========================================================================
    // Import (Restore) Drives
    // ========================================================================

    NetworkDriveImportResult NetworkDriveExporter::ImportDrives(
        const std::wstring& sourceFolder,
        const NetworkDriveImportOptions& options)
    {
        NetworkDriveImportResult result;

        std::wstring filePath = (fs::path(sourceFolder) / kDrivesFileName).wstring();

        if (!fs::exists(filePath)) {
            result.success = true;
            result.message = L"No network drives manifest found — nothing to restore";
            return result;
        }

        std::vector<NetworkDriveInfo> drives;
        if (!LoadDrivesFromJson(filePath, drives)) {
            result.success = false;
            result.message = L"Failed to parse " + filePath;
            OwLog::Error(result.message, L"NetworkDrive");
            return result;
        }

        if (drives.empty()) {
            result.success = true;
            result.message = L"Drive manifest is empty";
            return result;
        }

        OwLog::Info(L"[NET-DRIVE] Restoring " + std::to_wstring(drives.size()) +
                    L" drive(s)", L"NetworkDrive");

        for (const auto& drive : drives) {
            std::wstring localName = std::wstring(1, drive.driveLetter) + L":";

            // Check if already mapped
            if (options.skipExisting) {
                wchar_t remoteBuf[512];
                DWORD remoteBufSize = _countof(remoteBuf);
                DWORD rc = WNetGetConnectionW(localName.c_str(), remoteBuf, &remoteBufSize);
                if (rc == NO_ERROR) {
                    OwLog::Info(L"[NET-DRIVE] " + localName +
                                L" already mapped to " + remoteBuf +
                                L" — skipping", L"NetworkDrive");
                    result.restoredDrives.push_back(localName + L" -> " +
                                                     drive.remotePath + L" (skipped, existing)");
                    continue;
                }
            }

            if (options.dryRun) {
                result.restoredDrives.push_back(localName + L" -> " +
                                                 drive.remotePath + L" [DRY-RUN]");
                continue;
            }

            NETRESOURCEW nr{};
            nr.dwType = RESOURCETYPE_DISK;
            nr.lpLocalName = const_cast<LPWSTR>(localName.c_str());
            nr.lpRemoteName = const_cast<LPWSTR>(drive.remotePath.c_str());
            nr.lpProvider = drive.providerName.empty()
                ? nullptr
                : const_cast<LPWSTR>(drive.providerName.c_str());

            DWORD flags = CONNECT_UPDATE_PROFILE; // Make persistent
            if (drive.isPersistent) {
                flags |= CONNECT_INTERACTIVE; // Prompt for credentials if needed
            }

            DWORD rc = WNetAddConnection2W(&nr, nullptr, nullptr, flags);

            if (rc == NO_ERROR) {
                result.restoredDrives.push_back(localName + L" -> " + drive.remotePath);
                OwLog::Success(L"[NET-DRIVE] Mapped " + localName +
                               L" -> " + drive.remotePath, L"NetworkDrive");
            } else {
                std::wstring errMsg = localName + L" -> " + drive.remotePath +
                                      L" (error " + std::to_wstring(rc) + L")";
                result.failedDrives.push_back(errMsg);
                OwLog::Warn(L"[NET-DRIVE] Failed to map " + errMsg, L"NetworkDrive");
            }
        }

        result.success = result.failedDrives.empty();
        result.message = L"Restored " + std::to_wstring(result.restoredDrives.size()) +
                         L" drive(s), " + std::to_wstring(result.failedDrives.size()) +
                         L" failed";

        OwLog::Info(L"[NET-DRIVE] " + result.message, L"NetworkDrive");
        return result;
    }

    // ========================================================================
    // JSON Serialization (minimal, no external dependency)
    // ========================================================================

    bool NetworkDriveExporter::SaveDrivesToJson(
        const std::vector<NetworkDriveInfo>& drives,
        const std::wstring& filePath)
    {
        std::wofstream file(filePath);
        if (!file.is_open()) return false;

        file << L"{\n";
        file << L"  \"version\": 1,\n";
        file << L"  \"drives\": [\n";

        for (size_t i = 0; i < drives.size(); ++i) {
            const auto& d = drives[i];
            file << L"    {\n";
            file << L"      \"driveLetter\": \"" << d.driveLetter << L"\",\n";
            file << L"      \"remotePath\": \"" << EscapeJson(d.remotePath) << L"\",\n";
            file << L"      \"providerName\": \"" << EscapeJson(d.providerName) << L"\",\n";
            file << L"      \"isPersistent\": " << (d.isPersistent ? L"true" : L"false") << L"\n";
            file << L"    }";
            if (i + 1 < drives.size()) file << L",";
            file << L"\n";
        }

        file << L"  ]\n";
        file << L"}\n";

        file.close();
        return file.good() || !file.fail();
    }

    bool NetworkDriveExporter::LoadDrivesFromJson(
        const std::wstring& filePath,
        std::vector<NetworkDriveInfo>& drives)
    {
        std::wifstream file(filePath);
        if (!file.is_open()) return false;

        drives.clear();

        // Simple line-by-line parser for the known JSON structure
        NetworkDriveInfo current;
        bool inDrive = false;
        std::wstring line;

        while (std::getline(file, line)) {
            // Trim whitespace
            auto start = line.find_first_not_of(L" \t\r\n");
            if (start == std::wstring::npos) continue;
            line = line.substr(start);

            if (line.find(L"\"driveLetter\"") != std::wstring::npos) {
                inDrive = true;
                current = NetworkDriveInfo();
                std::wstring val = ExtractJsonStringValue(line);
                if (!val.empty()) {
                    current.driveLetter = towupper(val[0]);
                }
            } else if (inDrive && line.find(L"\"remotePath\"") != std::wstring::npos) {
                current.remotePath = ExtractJsonStringValue(line);
            } else if (inDrive && line.find(L"\"providerName\"") != std::wstring::npos) {
                current.providerName = ExtractJsonStringValue(line);
            } else if (inDrive && line.find(L"\"isPersistent\"") != std::wstring::npos) {
                current.isPersistent = ExtractJsonBoolValue(line);
            } else if (inDrive && line.find(L"}") != std::wstring::npos) {
                if (current.driveLetter != L'\0' && !current.remotePath.empty()) {
                    drives.push_back(std::move(current));
                }
                inDrive = false;
            }
        }

        return true;
    }

} // namespace MigrationTool

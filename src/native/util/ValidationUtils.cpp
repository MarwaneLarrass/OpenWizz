// ============================================================================
// ValidationUtils.cpp
// Implementation of validation utilities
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

#include "../include/ValidationUtils.hpp"
#include "../include/Common.hpp"
#include <windows.h>
#include <lm.h>
#include <cctype>
#include <fstream>

#pragma comment(lib, "netapi32.lib")
#pragma comment(lib, "ws2_32.lib")

namespace fs = std::filesystem;

namespace MigrationTool {
    namespace ValidationUtils {

        // =========================================================================
        // Validation de Chemins
        // =========================================================================

        bool IsValidPath(const std::wstring& path) {
            if (path.empty()) return false;

            // Forbidden characters in Windows paths
            const std::wstring forbidden = L"<>:\"|?*";
            for (wchar_t c : forbidden) {
                if (path.find(c) != std::wstring::npos) {
                    return false;
                }
            }

            return true;
        }

        bool IsPathAccessible(const std::wstring& path, bool requireWrite) {
            try {
                if (!fs::exists(path)) {
                    return false;
                }

                if (requireWrite) {
                    // Try to create a test file
                    auto testFile = std::filesystem::path(path) / L".write_test_tmp";
                    std::ofstream f(testFile.wstring());
                    if (!f.good()) {
                        return false;
                    }
                    f.close();
                    try {
                        fs::remove(testFile);
                    }
                    catch (...) {}
                }

                return true;
            }
            catch (...) {
                return false;
            }
        }

        bool IsValidDirectory(const std::wstring& path) {
            try {
                return fs::exists(path) && fs::is_directory(path);
            }
            catch (...) {
                return false;
            }
        }

        bool IsValidFile(const std::wstring& path) {
            try {
                return fs::exists(path) && fs::is_regular_file(path);
            }
            catch (...) {
                return false;
            }
        }

        std::wstring NormalizePath(const std::wstring& path) {
            std::wstring result = path;

            // Remove surrounding quotes
            if (!result.empty() && result.front() == L'"' && result.back() == L'"') {
                result = result.substr(1, result.length() - 2);
            }

            // Normalize path
            try {
                result = fs::path(result).make_preferred().wstring();
            }
            catch (...) {}

            return result;
        }

        // =========================================================================
        // Validation de Noms
        // =========================================================================

        bool IsValidFileName(const std::wstring& name) {
            if (name.empty()) return false;

            // Forbidden characters in Windows filenames
            const std::wstring forbidden = L"<>:\"/\\|?*";
            for (wchar_t c : forbidden) {
                if (name.find(c) != std::wstring::npos) {
                    return false;
                }
            }

            // Cannot end with space or dot
            if (name.back() == L' ' || name.back() == L'.') {
                return false;
            }

            return true;
        }

        bool IsValidUsername(const std::wstring& username) {
            if (username.empty() || username.length() > 20) {
                return false;
            }

            // Check if user exists using Windows API
            NET_API_STATUS status;
            LPUSER_INFO_0 pUserInfo = NULL;

            status = NetUserGetInfo(NULL, const_cast<LPWSTR>(username.c_str()), 0, (LPBYTE*)&pUserInfo);

            if (status == NERR_Success) {
                NetApiBufferFree(pUserInfo);
                return true;
            }

            return false;
        }

        std::vector<std::wstring> GetLocalUsers() {
            std::vector<std::wstring> users;
            NET_API_STATUS status;
            LPUSER_INFO_0 pUserInfo = NULL;
            DWORD dwRead = 0;
            DWORD dwTotalRead = 0;
            DWORD dwResumeHandle = 0;

            do {
                status = NetUserEnum(NULL, 0, 0, (LPBYTE*)&pUserInfo, 256,
                    &dwRead, &dwTotalRead, &dwResumeHandle);

                if ((status == NERR_Success || status == ERROR_MORE_DATA) && dwRead > 0) {
                    LPUSER_INFO_0 pTmp = pUserInfo;
                    for (DWORD i = 0; i < dwRead; ++i) {
                        if (pTmp && pTmp->usri0_name) {
                            users.push_back(pTmp->usri0_name);
                        }
                        pTmp++;
                    }

                    if (pUserInfo) {
                        NetApiBufferFree(pUserInfo);
                        pUserInfo = NULL;
                    }
                }
            } while (status == ERROR_MORE_DATA);

            if (pUserInfo) {
                NetApiBufferFree(pUserInfo);
            }

            return users;
        }

        // =========================================================================
        // Validation de Contenu
        // =========================================================================

        bool IsValidArchive(const std::wstring& filePath) {
            try {
                if (!fs::exists(filePath) || !fs::is_regular_file(filePath)) {
                    return false;
                }

                std::wstring ext = fs::path(filePath).extension().wstring();
                return ext == L".zip" || ext == L".7z" || ext == L".rar" || ext == L".tar";
            }
            catch (...) {
                return false;
            }
        }

        bool IsValidBackupArchive(const std::wstring& filePath) {
            // For now, just check if it's a valid archive
            // In real implementation, would verify metadata.json or similar
            return IsValidArchive(filePath);
        }

        std::optional<ArchiveInfo> GetArchiveInfo(const std::wstring& filePath) {
            try {
                if (!fs::exists(filePath)) {
                    return std::nullopt;
                }

                ArchiveInfo info;
                info.compressedSize = fs::file_size(filePath);

                std::wstring ext = fs::path(filePath).extension().wstring();
                if (ext == L".zip") {
                    info.format = L"zip";
                }
                else if (ext == L".7z") {
                    info.format = L"7z";
                }
                else {
                    info.format = ext.empty() ? L"unknown" : ext.substr(1);
                }

                return info;
            }
            catch (...) {
                return std::nullopt;
            }
        }

        // =========================================================================
        // Validation Syst�me
        // =========================================================================

        bool HasSufficientDiskSpace(const std::wstring& drivePath, uint64_t requiredBytes) {
            auto available = GetAvailableDiskSpace(drivePath);
            if (!available) return false;
            return available.value() >= requiredBytes;
        }

        std::optional<uint64_t> GetAvailableDiskSpace(const std::wstring& drivePath) {
            try {
                ULARGE_INTEGER freeBytesAvailable;
                if (GetDiskFreeSpaceEx(drivePath.c_str(), &freeBytesAvailable, NULL, NULL)) {
                    return freeBytesAvailable.QuadPart;
                }
            }
            catch (...) {}

            return std::nullopt;
        }

    } // namespace ValidationUtils
} // namespace MigrationTool

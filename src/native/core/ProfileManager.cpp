// ============================================================================
// ProfileManager.cpp - User Profile Migration Manager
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
//
// Helper functions have been extracted to ProfileHelpers.cpp for better
// organization and reduced file size.
// ============================================================================

#include "../include/ProfileManager.hpp"
#include "../include/ProfileHelpers.hpp"
#include "../include/Common.hpp"
#include "../include/ErrorHandling.hpp"
#include "../include/VssHelper.hpp"
#include "../include/RegistryEngine.hpp"
#include "../include/RegistryExporter.hpp"
#include "../include/FileSystemCopier.hpp"
#include "../include/AsyncFileOperations.hpp"
#include "../include/WifiExporter.hpp"
#include "../include/Compression.hpp"
#include "../include/ZstdStream.hpp"
#include "../include/Logging.hpp"
#include "../include/UserAccountManager.hpp"
#include "../include/UserManifest.hpp"
#include "../include/SmartFilter.hpp"
#include "../include/ShellFolderRedirection.hpp"
#include "../include/MigrationReportGenerator.hpp"
#include "../include/CryptoEngine.hpp"

#include <memory>
#include <fstream>
#include <format>
#include <array>
#include <future>
#include <atomic>
#include <mutex>
#include <Windows.h>
#include <lm.h>

#pragma comment(lib, "netapi32.lib")

namespace MigrationTool {

    // ========================================================================
    // RAII Registry Key
    // ========================================================================

    class ScopedRegistryKey {
    public:
        explicit ScopedRegistryKey(HKEY key = nullptr) : m_key(key) {}
        ~ScopedRegistryKey() { Close(); }

        ScopedRegistryKey(const ScopedRegistryKey&) = delete;
        ScopedRegistryKey& operator=(const ScopedRegistryKey&) = delete;

        void Close() {
            if (m_key) {
                RegCloseKey(m_key);
                m_key = nullptr;
            }
        }

        HKEY Get() const { return m_key; }
        HKEY* GetAddress() { return &m_key; }

    private:
        HKEY m_key;
    };

    // ========================================================================
    // Helper Functions
    // ========================================================================

    static void SafeCleanup(const std::filesystem::path& path) noexcept {
        if (path.empty() || !std::filesystem::exists(path)) return;
        try {
            std::filesystem::remove_all(path);
        } catch (...) {
            OwLog::Warn(L"Failed to cleanup: " + path.wstring(), L"ProfileManager");
        }
    }

    static bool IsPathSafe(std::wstring_view path) {
        return path.find(L"..") == std::wstring_view::npos && path.length() <= MAX_PATH;
    }
    
    /// <summary>
    /// Copy user folders with async operations (extracted to reduce complexity)
    /// </summary>
    static std::pair<uint64_t, uint64_t> CopyUserFolders(
        const std::wstring& profilePath,
        const std::filesystem::path& stagingDir,
        const ExportOptions& options,
        const ProgressCallback& progressCallback)
    {
        AsyncFileOperations asyncCopier;
        asyncCopier.SetProgressCallback([&progressCallback](const FileOperationProgress& prog) {
            int mappedPercent = 15 + static_cast<int>(prog.overallPercent * 0.50);
            std::wstring status = std::format(L"Copying: {}", prog.currentFile);
            if (prog.speedMBps > 0.1) {
                status = std::format(L"Copying: {} ({:.1f} MB/s)", 
                    prog.currentFile, prog.speedMBps);
            }
            if (progressCallback) {
                progressCallback(status, mappedPercent);
            }
        });

        AsyncCopyOptions copyOpts;
        copyOpts.threadCount = 4;
        copyOpts.verifyChecksums = true;
        copyOpts.preserveTimestamps = true;
        copyOpts.bufferSize = 4 * 1024 * 1024;
        copyOpts.maxRetries = 3;
        
        // =====================================================================
        // CRITICAL: FILE EXCLUSION CONFIGURATION
        // =====================================================================
        // The exclusions below can significantly reduce the copied data size.
        // 
        // DATA INTEGRITY WARNING:
        // Previous exclusions caused 40-60% data loss (7GB → 3GB).
        // ROOT CAUSE: Pattern "\\Cache\\" was TOO BROAD and excluded:
        //   - Outlook PST/OST files (AppData\Local\Microsoft\Outlook\)
        //   - Application data caches with important content
        //   - Package caches needed for app functionality
        //
        // FIX: Use SPECIFIC cache paths instead of generic "\\Cache\\"
        //
        // KNOWN EXCLUSIONS (when fullCopy = false):
        // - Temp files: \\Temp\\, .tmp, .temp
        // - Browser caches: \\INetCache\\, \\Chrome\\Cache\\, \\Firefox\\cache2\\
        // - Windows caches: \\IconCache.db, \\thumbcache, \\CrashDumps\\
        // - ETW logs: .etl (safe to exclude)
        //
        // PRESERVED (NOT excluded):
        // - AppData\\Local\\Microsoft\\Outlook\\ (PST/OST files)
        // - Application caches (may contain important data)
        // - Package caches (avoid re-downloads)
        // - .log files (may contain critical app state)
        //
        // RECOMMENDED FOR MINIMAL DATA LOSS:
        // Use fullCopy = true for complete 1:1 copy (no exclusions)
        // =====================================================================
        
        // Full copy mode: disable all exclusions
        if (options.fullCopy) {
            copyOpts.excludePatterns = {};
            copyOpts.excludeExtensions = {};
            OwLog::Info(L"Full copy mode enabled - no exclusions", L"Export");
        } else {
            // FIX: SPECIFIC patterns instead of broad "\\Cache\\"
            copyOpts.excludePatterns = {
                L"\\Temp\\",
                L"\\INetCache\\",
                L"\\Google\\Chrome\\User Data\\Default\\Cache\\",
                L"\\Google\\Chrome\\User Data\\Default\\Code Cache\\",
                L"\\Mozilla\\Firefox\\Profiles\\",
                L"\\cache2\\",
                L"\\CrashDumps\\",
                L"\\thumbcache",
                L"\\IconCache.db"
            };
            copyOpts.excludeExtensions = {
                L".tmp",
                L".temp",
                L".dmp",
                L".etl"
            };
            
            OwLog::Info(L"Smart filtering enabled - browser caches and temp files excluded. "
                       L"AppData\\Local and application data preserved. Use fullCopy for exact replica.", 
                       L"Export");
        }

        const std::vector<std::pair<std::wstring, bool>> folders = {
            {L"Desktop", options.includeDesktop},
            {L"Documents", options.includeDocuments},
            {L"Downloads", options.includeDownloads},
            {L"Pictures", options.includePictures},
            {L"Videos", options.includeVideos},
            {L"Music", options.includeMusic},
            {L"Favorites", true},
            {L"AppData\\Roaming", options.includeAppDataRoaming},
            {L"AppData\\Local", options.includeAppDataLocal},
            {L"AppData\\LocalLow", options.includeAppDataLocalLow},
            {L"Contacts", options.includeContacts},
            {L"Saved Games", options.includeSavedGames},
            {L"Links", options.includeLinks},
            {L"Searches", options.includeSearches},
            {L"OneDrive", options.includeOneDrive}
        };

        uint64_t totalFilesCopied = 0;
        uint64_t totalBytesCopied = 0;

        for (const auto& [folder, include] : folders) {
            if (!include) continue;
            
            std::wstring src = profilePath + L"\\" + folder;
            std::filesystem::path dst = stagingDir / L"Files" / folder;
            
            if (std::filesystem::exists(src)) {
                // Log source folder size for diagnostics
                uint64_t sourceFolderSize = 0;
                try {
                    for (const auto& entry : std::filesystem::recursive_directory_iterator(
                        src, std::filesystem::directory_options::skip_permission_denied)) {
                        if (entry.is_regular_file()) {
                            std::error_code ec;
                            sourceFolderSize += entry.file_size(ec);
                        }
                    }
                } catch (...) {
                    // Ignore errors in size calculation
                }
                
                OwLog::Debug(std::format(L"Copying folder: {} (Source size: {})", 
                    folder, FormatBytes(sourceFolderSize)), L"Export");
                
                auto result = asyncCopier.CopyDirectoryAsync(src, dst.wstring(), copyOpts);
                totalFilesCopied += result.filesProcessed;
                totalBytesCopied += result.bytesProcessed;
                
                if (result.filesFailed > 0) {
                    OwLog::Warn(std::format(L"Some files failed in {}: {}",
                        folder, result.filesFailed), L"Export");
                }
                
                // Log size comparison for diagnostics (detect data loss)
                if (sourceFolderSize > 0 && result.bytesProcessed < sourceFolderSize / 2) {
                    OwLog::Warn(std::format(L"Significant data reduction in {}: {} → {} ({:.1f}% reduction)", 
                        folder, 
                        FormatBytes(sourceFolderSize), 
                        FormatBytes(result.bytesProcessed),
                        100.0 * (1.0 - static_cast<double>(result.bytesProcessed) / sourceFolderSize)),
                        L"Export");
                }
            }
        }

        OwLog::Success(std::format(L"Files copied: {} ({})",
            totalFilesCopied, FormatBytes(totalBytesCopied)), L"Export");
            
        return {totalFilesCopied, totalBytesCopied};
    }

    /// <summary>
    /// Checks if user account exists using NetUserGetInfo (reliable method)
    /// </summary>
    static bool CheckUserExistsNetApi(const std::wstring& username) {
        if (username.empty()) return false;
        
        USER_INFO_0* pUserInfo = nullptr;
        NET_API_STATUS status = NetUserGetInfo(
            nullptr,                    // Local computer
            username.c_str(),
            0,                         // Level 0 = just check existence
            // S3630: Using static_cast instead of reinterpret_cast for safer type conversion
            static_cast<LPBYTE*>(static_cast<void*>(&pUserInfo))
        );
        
        if (pUserInfo) {
            NetApiBufferFree(pUserInfo);
        }
        
        return (status == NERR_Success);
    }

    /// <summary>
    /// Translates NetAPI error codes to human-readable messages
    /// </summary>
    static std::wstring GetNetApiErrorMessage(NET_API_STATUS status) {
        switch (status) {
            case NERR_Success: return L"Success";
            case ERROR_ACCESS_DENIED: return L"Access denied - Administrator privileges required";
            case NERR_UserExists: return L"User already exists";
            case NERR_BadUsername: return L"Invalid username format";
            case NERR_PasswordTooShort: return L"Password does not meet complexity requirements";
            case NERR_InvalidComputer: return L"Invalid computer name";
            case NERR_NotPrimary: return L"Operation requires primary domain controller";
            case NERR_UserNotFound: return L"User not found";
            case NERR_GroupNotFound: return L"Group not found";
            default: return std::format(L"Unknown error (code: {})", status);
        }
    }

    /// <summary>
    /// Copies NTUSER.DAT using VSS snapshot if available (file is typically locked)
    /// </summary>
    /// <param name="sourcePath">Source NTUSER.DAT path</param>
    /// <param name="destPath">Destination path</param>
    /// <param name="vss">Optional VSS helper for snapshot access</param>
    static void CopyNtuserDat(const std::wstring& sourcePath, const std::filesystem::path& destPath, VssHelper* vss) {
        std::wstring actualSource = sourcePath;
        
        // If VSS is available, use snapshot path to access locked file
        if (vss && vss->IsSnapshotActive()) {
            actualSource = vss->ConvertToSnapshotPath(sourcePath);
            OwLog::Debug(L"Using VSS snapshot for NTUSER.DAT: " + actualSource, L"ProfileManager");
        }
        
        try {
            // S6010: destPath is now filesystem::path type
            auto destDir = destPath.parent_path();
            std::filesystem::create_directories(destDir);
            
            // Copy the file
            std::filesystem::copy_file(actualSource, destPath, 
                std::filesystem::copy_options::overwrite_existing);
            
            OwLog::Success(L"NTUSER.DAT copied successfully", L"ProfileManager");
        }
        catch (const std::filesystem::filesystem_error& e) {
            std::string what = e.what();
            OwLog::Warn(L"Failed to copy NTUSER.DAT: " + std::wstring(what.begin(), what.end()), 
                L"ProfileManager");
        }
    }

    // ========================================================================
    // ProfileManager Implementation
    // ========================================================================

    ProfileManager::ProfileManager() : m_progressCallback(nullptr) {}

    // ========================================================================
    // Profile Enumeration
    // ========================================================================

    OwResultT<std::vector<ProfileInfo>> ProfileManager::EnumerateProfiles() const {
        std::vector<ProfileInfo> profiles;

        ScopedRegistryKey hKey;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList",
            0, KEY_READ, hKey.GetAddress()) != ERROR_SUCCESS) {
            return OwResultT<std::vector<ProfileInfo>>::Fail(
                OwErrorCode::REGISTRY_LOAD_FAILED,
                L"Cannot open ProfileList registry key",
                L"ProfileManager");
        }

        // Well-known built-in SID prefixes
        static constexpr std::wstring_view kBuiltInPrefixes[] = {
            L"S-1-5-18",  // SYSTEM
            L"S-1-5-19",  // LocalService
            L"S-1-5-20",  // NetworkService
        };

        DWORD index = 0;
        std::array<wchar_t, 256> subkeyName{};
        DWORD subkeyNameLen;

        while (true) {
            subkeyNameLen = static_cast<DWORD>(subkeyName.size());
            if (RegEnumKeyExW(hKey.Get(), index++, subkeyName.data(),
                &subkeyNameLen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) {
                break;
            }

            std::wstring sidStr(subkeyName.data(), subkeyNameLen);

            ScopedRegistryKey hSubKey;
            if (RegOpenKeyExW(hKey.Get(), subkeyName.data(), 0, KEY_READ,
                hSubKey.GetAddress()) != ERROR_SUCCESS) {
                continue;
            }

            std::array<wchar_t, MAX_PATH> profilePath{};
            auto pathLen = static_cast<DWORD>(profilePath.size() * sizeof(wchar_t));
            DWORD pathType = 0;

            if (RegQueryValueExW(hSubKey.Get(), L"ProfileImagePath", nullptr, &pathType,
                reinterpret_cast<LPBYTE>(profilePath.data()), &pathLen) != ERROR_SUCCESS) {
                continue;
            }

            std::wstring pathStr;
            if (pathType == REG_EXPAND_SZ) {
                std::array<wchar_t, MAX_PATH> expanded{};
                DWORD res = ExpandEnvironmentStringsW(profilePath.data(), expanded.data(), MAX_PATH);
                pathStr = (res > 0 && res <= MAX_PATH) ? expanded.data() : profilePath.data();
            } else if (pathType == REG_SZ) {
                pathStr = profilePath.data();
            } else {
                continue;
            }

            ProfileInfo info;
            info.sid = sidStr;
            info.profilePath = pathStr;

            // Extract username from path
            size_t lastSlash = pathStr.find_last_of(L"\\/");
            info.username = (lastSlash != std::wstring::npos && lastSlash + 1 < pathStr.length())
                ? pathStr.substr(lastSlash + 1)
                : sidStr;

            // Check built-in
            for (auto prefix : kBuiltInPrefixes) {
                if (sidStr.starts_with(prefix)) {
                    info.isBuiltIn = true;
                    break;
                }
            }

            // Local vs domain: real user SIDs are S-1-5-21-...
            info.isLocal = !sidStr.starts_with(L"S-1-5-21-") || info.isBuiltIn;

            // Query last-use time from registry (Ref count or just last write)
            FILETIME ftLastWrite{};
            if (RegQueryInfoKeyW(hSubKey.Get(), nullptr, nullptr, nullptr,
                nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                nullptr, &ftLastWrite) == ERROR_SUCCESS) {
                SYSTEMTIME st;
                FileTimeToSystemTime(&ftLastWrite, &st);
                wchar_t buf[32];
                swprintf_s(buf, L"%04d-%02d-%02dT%02d:%02d:%02d",
                    st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
                info.lastUseTime = buf;
            }

            profiles.push_back(std::move(info));
        }

        OwLog::Write(LogLevel::Info, L"Enumerated profiles", L"ProfileManager",
            L"EnumerateProfiles",
            { {L"count", std::to_wstring(profiles.size())} });

        return OwResultT<std::vector<ProfileInfo>>::Ok(std::move(profiles));
    }

    // ========================================================================
    // Profile Exclusion Filter
    // ========================================================================

    void ProfileExclusionFilter::AddExcludedPath(const std::wstring& glob) {
        m_excludedPaths.push_back(glob);
    }

    void ProfileExclusionFilter::AddExcludedExtension(const std::wstring& ext) {
        std::wstring normalized = ext;
        if (!normalized.empty() && normalized[0] != L'.') normalized = L"." + normalized;
        m_excludedExtensions.push_back(normalized);
    }

    void ProfileExclusionFilter::SetMaxFileSize(uint64_t bytes)      { m_maxFileSize = bytes; }
    void ProfileExclusionFilter::SetExcludeJunctions(bool v)         { m_excludeJunctions = v; }
    void ProfileExclusionFilter::SetExcludeTempFiles(bool v)         { m_excludeTempFiles = v; }
    void ProfileExclusionFilter::SetExcludeBrowserCache(bool v)      { m_excludeBrowserCache = v; }

    bool ProfileExclusionFilter::MatchGlob(const std::wstring& pattern, const std::wstring& path) {
        // Simple case-insensitive substring match for now (glob patterns are path fragments)
        std::wstring lowerPat = pattern, lowerPath = path;
        for (auto& c : lowerPat)  c = static_cast<wchar_t>(towlower(c));
        for (auto& c : lowerPath) c = static_cast<wchar_t>(towlower(c));
        return lowerPath.find(lowerPat) != std::wstring::npos;
    }

    bool ProfileExclusionFilter::ShouldExclude(
        const std::wstring& relativePath,
        uint64_t fileSize,
        DWORD attributes) const {

        // Junction/reparse points
        if (m_excludeJunctions && (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
            return true;
        }

        // Max file size
        if (m_maxFileSize > 0 && fileSize > m_maxFileSize) {
            return true;
        }

        // Extension check
        if (!m_excludedExtensions.empty()) {
            size_t dot = relativePath.rfind(L'.');
            if (dot != std::wstring::npos) {
                std::wstring ext = relativePath.substr(dot);
                for (auto& c : ext) c = static_cast<wchar_t>(towlower(c));
                for (const auto& excl : m_excludedExtensions) {
                    std::wstring le = excl;
                    for (auto& c : le) c = static_cast<wchar_t>(towlower(c));
                    if (ext == le) return true;
                }
            }
        }

        // Temp files
        if (m_excludeTempFiles) {
            if (MatchGlob(L"\\Temp\\", relativePath) ||
                MatchGlob(L"\\tmp\\", relativePath)) {
                return true;
            }
        }

        // Browser cache (careful not to be too broad)
        if (m_excludeBrowserCache) {
            static const std::wstring_view browserCachePaths[] = {
                L"\\Google\\Chrome\\User Data\\Default\\Cache\\",
                L"\\Google\\Chrome\\User Data\\Default\\Code Cache\\",
                L"\\Microsoft\\Edge\\User Data\\Default\\Cache\\",
                L"\\Microsoft\\Edge\\User Data\\Default\\Code Cache\\",
                L"\\Mozilla\\Firefox\\Profiles\\",
            };
            for (auto pattern : browserCachePaths) {
                if (MatchGlob(std::wstring(pattern), relativePath)) {
                    return true;
                }
            }
        }

        // Glob patterns
        for (const auto& pat : m_excludedPaths) {
            if (MatchGlob(pat, relativePath)) return true;
        }

        return false;
    }

    ProfileExclusionFilter ProfileExclusionFilter::FromExportOptions(const ExportOptions& opts) {
        ProfileExclusionFilter f;
        f.SetExcludeJunctions(!opts.copyJunctions);
        f.SetExcludeTempFiles(opts.security.excludeTempFiles && !opts.fullCopy);
        f.SetExcludeBrowserCache(opts.security.excludeBrowserCache && !opts.fullCopy);
        f.SetMaxFileSize(opts.maxFileSizeBytes);
        for (const auto& p : opts.excludedPaths) f.AddExcludedPath(p);
        for (const auto& e : opts.excludedExtensions) f.AddExcludedExtension(e);
        return f;
    }

    void ProfileManager::SetProgressCallback(const ProgressCallback& callback) {
        m_progressCallback = callback;
    }

    void ProfileManager::ReportProgress(const int percent, const std::wstring& status) const {
        if (m_progressCallback) {
            m_progressCallback(status, percent);
        }
        OwLog::Info(std::format(L"[{}%] {}", percent, status), L"ProfileManager");
    }


    std::wstring ProfileManager::GetProfilePath(const std::wstring& username) const {
        return GetProfilePathStatic(username);
    }

    std::wstring ProfileManager::GetProfilePathStatic(const std::wstring& username) {
        ScopedRegistryKey hKey;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList",
            0, KEY_READ, hKey.GetAddress()) != ERROR_SUCCESS) {
            OwLog::Error(L"Failed to open ProfileList registry", L"ProfileManager");
            return L"";
        }

        DWORD index = 0;
        std::array<wchar_t, 256> subkeyName{};
        DWORD subkeyNameLen;

        OwLog::Debug(L"Searching for profile: " + username, L"ProfileManager");

        while (true) {
            subkeyNameLen = static_cast<DWORD>(subkeyName.size());
            const LONG enumResult = RegEnumKeyExW(hKey.Get(), index, subkeyName.data(), &subkeyNameLen,
                nullptr, nullptr, nullptr, nullptr);
            index++;
            if (enumResult != ERROR_SUCCESS) break;

            // Only check user SIDs (S-1-5-21-...)
            if (wcsncmp(subkeyName.data(), L"S-1-5-21-", 9) != 0) continue;

            ScopedRegistryKey hSubKey;
            if (RegOpenKeyExW(hKey.Get(), subkeyName.data(), 0, KEY_READ, 
                hSubKey.GetAddress()) != ERROR_SUCCESS) continue;

            std::array<wchar_t, MAX_PATH> profilePath{};
            auto pathLen = static_cast<DWORD>(profilePath.size() * sizeof(wchar_t));
            DWORD pathType = 0;

            if (RegQueryValueExW(hSubKey.Get(), L"ProfileImagePath", nullptr, &pathType,
                reinterpret_cast<LPBYTE>(profilePath.data()), &pathLen) != ERROR_SUCCESS) {
                continue;
            }

            // Handle both REG_SZ and REG_EXPAND_SZ
            std::wstring pathStr;
            if (pathType == REG_EXPAND_SZ) {
                // Expand environment variables
                std::array<wchar_t, MAX_PATH> expandedPath{};
                DWORD expandResult = ExpandEnvironmentStringsW(profilePath.data(), expandedPath.data(), MAX_PATH);
                if (expandResult > 0 && expandResult <= MAX_PATH) {
                    pathStr = expandedPath.data();
                } else {
                    pathStr = profilePath.data();
                }
            } else if (pathType == REG_SZ) {
                pathStr = profilePath.data();
            } else {
                continue;
            }

            // Extract username from path
            size_t lastSlash = pathStr.find_last_of(L"\\/");
            if (lastSlash != std::wstring::npos && lastSlash + 1 < pathStr.length()) {
                std::wstring regUsername = pathStr.substr(lastSlash + 1);
                
                OwLog::Debug(L"Checking SID " + std::wstring(subkeyName.data()) + 
                    L" - Username: " + regUsername + L" vs " + username, L"ProfileManager");
                
                if (_wcsicmp(regUsername.c_str(), username.c_str()) == 0) {
                    OwLog::Success(L"Found profile path: " + pathStr, L"ProfileManager");
                    return pathStr;
                }
            }
        }
        
        OwLog::Error(L"Profile path not found for: " + username, L"ProfileManager");
        return L"";
    }

    OwResult ProfileManager::ExportProfile(
        const std::wstring& username,
        const std::wstring& destinationPath,
        VssHelper* vss,
        const ExportOptions& options,
        const ProgressCallback& progress)
    {
        if (progress) m_progressCallback = progress;

        // Validation
        if (username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::PATH_INVALID, L"Username cannot be empty", L"ProfileManager") };
        }

        if (!IsPathSafe(destinationPath)) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::PATH_INVALID, L"Invalid destination path", L"ProfileManager") };
        }

        ReportProgress(3, L"Gathering user account information...");

        // ================================================================
        // CRITICAL: Create user manifest FIRST with all account metadata
        // This ensures the import knows how to recreate the account
        // ================================================================
        UserManifest manifest = UserManifestManager::CreateFromUser(username);
        
        // Validate the manifest was created successfully
        if (auto validateResult = UserManifestManager::ValidateManifest(manifest); !validateResult.success) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, 
                L"Failed to create user manifest: " + validateResult.error.message, 
                L"ProfileManager") };
        }
        
        // Populate export settings
        ExportSettings exportSettings;
        exportSettings.includeDocuments = options.includeDocuments;
        exportSettings.includeDesktop = options.includeDesktop;
        exportSettings.includeDownloads = options.includeDownloads;
        exportSettings.includePictures = options.includePictures;
        exportSettings.includeVideos = options.includeVideos;
        exportSettings.includeMusic = options.includeMusic;
        exportSettings.includeAppDataRoaming = options.includeAppDataRoaming;
        exportSettings.includeAppDataLocal = options.includeAppDataLocal;
        exportSettings.includeAppDataLocalLow = options.includeAppDataLocalLow;
        exportSettings.includeContacts = options.includeContacts;
        exportSettings.includeSavedGames = options.includeSavedGames;
        exportSettings.includeLinks = options.includeLinks;
        exportSettings.includeSearches = options.includeSearches;
        exportSettings.includeOneDrive = options.includeOneDrive;
        exportSettings.includeRegistry = options.includeRegistry;
        exportSettings.includeWiFi = true;
        manifest.settings = exportSettings;
        
        OwLog::Info(std::format(L"User manifest created - Admin: {}, Groups: {}",
            manifest.isAdmin ? L"Yes" : L"No", manifest.groups.size()), L"Export");

        ReportProgress(5, L"Locating user profile...");

        std::wstring profilePath = GetProfilePath(username);
        if (profilePath.empty() || !std::filesystem::exists(profilePath)) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::PATH_INVALID, L"Profile not found: " + username, L"ProfileManager") };
        }
        
        // Store original profile path in manifest
        manifest.originalProfilePath = profilePath;

        // Create staging directory
        ULONGLONG tickCount = GetTickCount64();
        std::filesystem::path stagingDir = std::format(L"C:\\Windows\\Temp\\OpenWizz_{}_{}", 
            username, tickCount);

        // RAII cleanup guard (S3624 - with move semantics)
        struct CleanupGuard {
            std::filesystem::path path;
            explicit CleanupGuard(std::filesystem::path p) : path(std::move(p)) {}
            ~CleanupGuard() { SafeCleanup(path); }
            CleanupGuard(const CleanupGuard&) = delete;
            CleanupGuard& operator=(const CleanupGuard&) = delete;
            CleanupGuard(CleanupGuard&&) noexcept = default;
            CleanupGuard& operator=(CleanupGuard&&) noexcept = default;
        };
        CleanupGuard guard{stagingDir};

        try {
            SafeCleanup(stagingDir);
            std::filesystem::create_directories(stagingDir);
            std::filesystem::create_directories(stagingDir / L"Files");

            ReportProgress(8, L"Staging directory created");

            // ================================================================
            // STEP 1: Write user manifest (CRITICAL for import)
            // ================================================================
            ReportProgress(10, L"Writing user manifest...");
            
            // Update manifest with content flags based on options
            manifest.hasDocuments = options.includeDocuments;
            manifest.hasDesktop = options.includeDesktop;
            manifest.hasDownloads = options.includeDownloads;
            manifest.hasPictures = options.includePictures;
            manifest.hasVideos = options.includeVideos;
            manifest.hasMusic = options.includeMusic;
            manifest.hasAppData = options.includeAppDataRoaming || options.includeAppDataLocal;
            manifest.hasRegistry = options.includeRegistry;
            
            // Write manifest in both formats for compatibility
            OwLog::Info(L"Manifest staging path: " + stagingDir.wstring(), L"Export");

            if (auto manifestIniResult = UserManifestManager::WriteManifestINI(manifest, stagingDir.wstring()); !manifestIniResult.success) {
                OwLog::Error(L"Failed to write INI manifest: " + manifestIniResult.error.message, L"Export");
                return { false, manifestIniResult.error };
            }

            if (auto manifestXmlResult = UserManifestManager::WriteManifestXML(manifest, stagingDir.wstring()); !manifestXmlResult.success) {
                OwLog::Error(L"Failed to write XML manifest: " + manifestXmlResult.error.message, L"Export");
                return { false, manifestXmlResult.error };
            }
            
            OwLog::Success(std::format(L"User manifest saved (Username: {}, Admin: {})",
                manifest.username, manifest.isAdmin ? L"Yes" : L"No"), L"Export");

            // ================================================================
            // WiFi profiles
            // ================================================================
            ReportProgress(15, L"Exporting WiFi profiles...");

            if (options.includeWiFiProfiles) {
                WifiExportOptions wifiOpts;
                wifiOpts.includeKeysClear = options.wifiIncludeClearPasswords;
                wifiOpts.dryRun = false;

                WifiExporter wifiExporter;
                auto wifiRes = wifiExporter.ExportAllProfiles((stagingDir / L"WiFi").wstring(), wifiOpts);
                manifest.hasWifiProfiles = wifiRes.success && !wifiRes.exportedFiles.empty();
                manifest.integrity.wifiProfileCount = wifiRes.exportedFiles.size();

                if (wifiRes.success) {
                    OwLog::Success(std::format(L"WiFi: {} profiles exported",
                        wifiRes.exportedFiles.size()), L"Export");
                }
            } else {
                OwLog::Info(L"WiFi export disabled", L"Export");
                manifest.hasWifiProfiles = false;
                manifest.integrity.wifiProfileCount = 0;
            }

            // ================================================================
            // Copy user files with tracking
            // ================================================================
            ReportProgress(15, L"Copying user files...");

            auto [totalFilesCopied, totalBytesCopied] = CopyUserFolders(
                profilePath, stagingDir, options, m_progressCallback);

            // ================================================================
            // CRITICAL: Calculate integrity BEFORE compression
            // ================================================================
            ReportProgress(66, L"Calculating integrity checksums...");
            
            manifest = UserManifestManager::CreateFromUserWithIntegrity(
                username, stagingDir, exportSettings);

            OwLog::Success(std::format(L"Integrity calculated: {} files, {} MB",
                manifest.integrity.totalFileCount,
                manifest.integrity.totalUncompressedSize / 1024 / 1024), L"Export");

            // Update content flags
            manifest.hasDocuments = options.includeDocuments;
            manifest.hasDesktop = options.includeDesktop;
            manifest.hasDownloads = options.includeDownloads;
            manifest.hasPictures = options.includePictures;
            manifest.hasVideos = options.includeVideos;
            manifest.hasMusic = options.includeMusic;
            manifest.hasAppData = options.includeAppDataRoaming || options.includeAppDataLocal;
            manifest.hasRegistry = options.includeRegistry;

            // ================================================================
            // Write manifest files
            // ================================================================
            ReportProgress(68, L"Writing manifest files...");
            OwLog::Info(L"Manifest rewrite path: " + stagingDir.wstring(), L"Export");

            if (auto manifestIniResult = UserManifestManager::WriteManifestINI(manifest, stagingDir.wstring()); !manifestIniResult.success) {
                OwLog::Error(L"Failed to write INI manifest with integrity data: " + manifestIniResult.error.message, L"Export");
                return { false, manifestIniResult.error };
            }

            if (auto manifestXmlResult = UserManifestManager::WriteManifestXML(manifest, stagingDir.wstring()); !manifestXmlResult.success) {
                OwLog::Error(L"Failed to write XML manifest with integrity data: " + manifestXmlResult.error.message, L"Export");
                return { false, manifestXmlResult.error };
            }

            if (auto integrityResult = UserManifestManager::WriteIntegrityData(manifest.integrity, stagingDir.wstring()); !integrityResult.success) {
                OwLog::Error(L"Failed to write integrity data: " + integrityResult.error.message, L"Export");
                return { false, integrityResult.error };
            }
            
            OwLog::Success(L"Manifest written with integrity data", L"Export");

            // ================================================================
            // Registry export
            // ================================================================
            if (options.includeRegistry) {
                ReportProgress(70, L"Exporting registry...");
                
                std::filesystem::create_directories(stagingDir / L"Registry");
                RegistryExporter::ExportHKCU(username, (stagingDir / L"Registry").wstring());
                RegistryExporter::ExportUsrClassDat(profilePath, (stagingDir / L"Registry").wstring());
                RegistryExporter::ExportEnvironmentVariables((stagingDir / L"Registry" / L"Environment.xml").wstring());
                RegistryExporter::ExportFileAssociations((stagingDir / L"Registry" / L"FileAssociations.reg").wstring());
                RegistryExporter::ExportNetworkDrives((stagingDir / L"Registry" / L"NetworkDrives.xml").wstring());
                RegistryExporter::ExportPrinters((stagingDir / L"Registry" / L"Printers.xml").wstring());

                std::wstring ntuserSrc = profilePath + L"\\NTUSER.DAT";
                std::wstring ntuserDst = (stagingDir / L"Registry" / L"NTUSER.DAT").wstring();

                if (std::filesystem::exists(ntuserSrc)) {
                    CopyNtuserDat(ntuserSrc, ntuserDst, vss);  // S1141 - extracted
                }
                OwLog::Success(L"Registry export complete", L"Export");
            }


            // ================================================================
            // Finalization - ALWAYS compress to .wizz.zst using zstd
            // ================================================================
            ReportProgress(80, L"Compressing archive with zstd...");
            
            std::filesystem::create_directories(destinationPath);
            
            std::wstring finalArchivePath = destinationPath;
            if (!finalArchivePath.empty() && finalArchivePath.back() != L'\\') {
                finalArchivePath += L'\\';
            }
            finalArchivePath += username + L".wizz.zst";
            
            // Use Windows built-in tar.exe to create TAR archive, then compress with zstd
            // This is available on Windows 10 1803+ and Windows 11
            std::wstring tempTarPath = stagingDir.wstring() + L".tar";
            std::filesystem::path encryptedTempPath;
            std::filesystem::path recoveryHeaderPath = std::filesystem::path(finalArchivePath + L".wzcr");
            
            try {
                // Step 1: Create TAR archive using Windows tar.exe
                ReportProgress(85, L"Creating TAR archive...");
                std::wstring tarCommand = std::format(
                    LR"(tar.exe -cf "{}" -C "{}" .)",
                    tempTarPath,
                    stagingDir.wstring()
                );
                
                OwLog::Info(L"Creating TAR: " + tarCommand, L"Export");
                
                STARTUPINFOW si = {};
                si.cb = sizeof(si);
                si.dwFlags = STARTF_USESHOWWINDOW;
                si.wShowWindow = SW_HIDE;
                
                PROCESS_INFORMATION pi = {};
                
                std::vector<wchar_t> cmdLine(tarCommand.begin(), tarCommand.end());
                cmdLine.push_back(L'\0');
                
                if (CreateProcessW(nullptr, cmdLine.data(), nullptr, nullptr, FALSE,
                    CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
                {
                    // RAII: ensure handles are closed on all exit paths (including exceptions)
                    struct ScopedProcHandles {
                        HANDLE hProcess;
                        HANDLE hThread;
                        explicit ScopedProcHandles(PROCESS_INFORMATION& p) noexcept
                            : hProcess(p.hProcess), hThread(p.hThread) {
                            p.hProcess = nullptr;
                            p.hThread = nullptr;
                        }
                        ~ScopedProcHandles() {
                            if (hThread && hThread != INVALID_HANDLE_VALUE) CloseHandle(hThread);
                            if (hProcess && hProcess != INVALID_HANDLE_VALUE) CloseHandle(hProcess);
                        }
                        ScopedProcHandles(const ScopedProcHandles&) = delete;
                        ScopedProcHandles& operator=(const ScopedProcHandles&) = delete;
                    };
                    ScopedProcHandles scopedProc(pi);

                    WaitForSingleObject(scopedProc.hProcess, INFINITE);

                    DWORD exitCode = 0;
                    GetExitCodeProcess(scopedProc.hProcess, &exitCode);

                    if (exitCode != 0) {
                        OwLog::Error(std::format(L"TAR creation failed with exit code: {}", exitCode), L"Export");
                        throw std::runtime_error("TAR creation failed");
                    }
                }
                else {
                    OwLog::Error(L"Failed to start tar.exe process", L"Export");
                    throw std::runtime_error("Failed to start tar.exe");
                }
                
                if (!std::filesystem::exists(tempTarPath)) {
                    OwLog::Error(L"TAR file was not created", L"Export");
                    throw std::runtime_error("TAR file not created");
                }
                
                OwLog::Success(L"TAR archive created successfully", L"Export");
                
                // Step 2: Compress TAR with zstd using ZstdStream
                ReportProgress(90, L"Compressing with zstd...");
                
                ZstdStream zstdCompressor;
                ZstdStreamOptions zstdOpts;
                
                // Determine compression level based on options
                if (!options.compressOutput) {
                    // Store mode - no compression
                    zstdOpts.level = ZstdCompressionLevel::Fastest;
                } else {
                    // Normal compression
                    zstdOpts.level = ZstdCompressionLevel::Default;
                }
                
                zstdOpts.enableChecksum = true;
                zstdOpts.threadCount = 0; // Auto-detect CPU cores
                
                // Progress callback for compression
                zstdOpts.progressCallback = [this](const ZstdStreamProgress& prog) {
                    if (m_progressCallback && prog.blocksTotal > 0) {
                        int percent = 90 + static_cast<int>((prog.blocksProcessed * 10) / prog.blocksTotal);
                        m_progressCallback(std::format(L"Compressing... {:.1f}%", 
                            (100.0 * prog.blocksProcessed) / prog.blocksTotal), percent);
                    }
                };
                
                bool compressionSuccess = zstdCompressor.CompressFile(
                    tempTarPath,
                    finalArchivePath,
                    zstdOpts
                );
                
                if (!compressionSuccess) {
                    std::wstring error = zstdCompressor.GetLastError();
                    OwLog::Error(L"Zstd compression failed: " + error, L"Export");
                    throw std::runtime_error("Zstd compression failed");
                }

                if (!options.password.empty()) {
                    ReportProgress(95, L"Encrypting archive...");

                    encryptedTempPath = std::filesystem::path(finalArchivePath + L".enc");

                    Crypto::CryptoEngine crypto;
                    (void)crypto.Initialize(options.password, true);
                    if (!crypto.IsInitialized()) {
                        OwLog::Error(L"Archive encryption initialization failed", L"Export");
                        throw std::runtime_error("Archive encryption initialization failed");
                    }

                    auto encryptResult = crypto.EncryptFile(finalArchivePath, encryptedTempPath.wstring());
                    if (!encryptResult.success) {
                        OwLog::Error(L"Archive encryption failed: " + encryptResult.errorMessage, L"Export");
                        throw std::runtime_error("Archive encryption failed");
                    }

                    auto headerBytes = crypto.GetHeader().Serialize();
                    std::ofstream headerFile(recoveryHeaderPath, std::ios::binary | std::ios::trunc);
                    if (!headerFile.is_open()) {
                        OwLog::Error(L"Failed to create recovery header: " + recoveryHeaderPath.wstring(), L"Export");
                        throw std::runtime_error("Failed to create recovery header");
                    }

                    headerFile.write(reinterpret_cast<const char*>(headerBytes.data()), static_cast<std::streamsize>(headerBytes.size()));
                    if (!headerFile.good()) {
                        OwLog::Error(L"Failed to write recovery header: " + recoveryHeaderPath.wstring(), L"Export");
                        throw std::runtime_error("Failed to write recovery header");
                    }
                    headerFile.close();

                    std::filesystem::remove(finalArchivePath);
                    std::filesystem::rename(encryptedTempPath, finalArchivePath);

                    OwLog::Success(L"Archive encrypted successfully", L"Export");
                }
                else if (std::filesystem::exists(recoveryHeaderPath)) {
                    std::error_code removeEc;
                    std::filesystem::remove(recoveryHeaderPath, removeEc);
                    if (removeEc) {
                        OwLog::Warn(L"Could not remove stale recovery header: " + recoveryHeaderPath.wstring(), L"Export");
                    }
                }
                
                // Calculate compression ratio
                auto tarSize = std::filesystem::file_size(tempTarPath);
                auto zstSize = std::filesystem::file_size(finalArchivePath);
                double ratio = (100.0 * zstSize) / tarSize;
                
                OwLog::Success(std::format(L"Compressed to {:.1f}% of original size", ratio), L"Export");
                OwLog::Success(std::format(L"Exported to: {}", finalArchivePath), L"Export");
                
                // Step 3: Clean up temporary files
                std::filesystem::remove(tempTarPath);
                
                ReportProgress(99, L"Export complete");
            }
            catch (const std::exception& ex) {
                // Clean up on failure
                if (std::filesystem::exists(tempTarPath)) {
                    std::filesystem::remove(tempTarPath);
                }
                if (std::filesystem::exists(encryptedTempPath)) {
                    std::filesystem::remove(encryptedTempPath);
                }
                if (std::filesystem::exists(recoveryHeaderPath)) {
                    std::filesystem::remove(recoveryHeaderPath);
                }
                if (std::filesystem::exists(finalArchivePath)) {
                    std::filesystem::remove(finalArchivePath);
                }
                
                std::string what = ex.what();
                OwLog::Error(L"Compression failed: " + std::wstring(what.begin(), what.end()), L"Export");
                
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::GENERIC_FAILURE,
                    L"Failed to compress export: " + std::wstring(what.begin(), what.end()),
                    L"ProfileManager") };
            }

            ReportProgress(100, std::format(L"Export complete - {} files, {} MB",
                manifest.integrity.totalFileCount,
                manifest.integrity.totalUncompressedSize / 1024 / 1024));

            return { true, {} };
        }
        catch (const std::filesystem::filesystem_error& e) {
            // Ensure temp TAR file (outside staging dir) is cleaned
            std::error_code cleanupEc;
            std::wstring orphanTar = stagingDir.wstring() + L".tar";
            std::filesystem::remove(orphanTar, cleanupEc);

            std::string what = e.what();
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                std::wstring(what.begin(), what.end()), L"ProfileManager") };
        }
        catch (const std::system_error& e) {
            std::error_code cleanupEc;
            std::wstring orphanTar = stagingDir.wstring() + L".tar";
            std::filesystem::remove(orphanTar, cleanupEc);

            std::string what = e.what();
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                std::wstring(what.begin(), what.end()), L"ProfileManager") };
        }
        catch (const std::bad_alloc&) {
            std::error_code cleanupEc;
            std::wstring orphanTar = stagingDir.wstring() + L".tar";
            std::filesystem::remove(orphanTar, cleanupEc);

            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                L"Memory allocation failed", L"ProfileManager") };
        }
    }

    OwResult ProfileManager::ImportProfile(
        const std::wstring& archivePath,
        const std::wstring& targetUser,
        const ImportOptions& options,
        const ProgressCallback& progress)
    {
        if (progress) m_progressCallback = progress;

        // Validation
        if (!std::filesystem::exists(archivePath)) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::PATH_INVALID, L"Archive not found: " + archivePath, L"ProfileManager") };
        }

        if (targetUser.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::PATH_INVALID, L"Target username cannot be empty", L"ProfileManager") };
        }

        // Initialize import result for tracking
        ImportResult importResult;
        importResult.targetUsername = targetUser;

        // Create extraction directory
        ULONGLONG tickCount = GetTickCount64();
        std::wstring extractDir = std::format(L"C:\\Windows\\Temp\\OpenWizz_Import_{}", tickCount);

        struct CleanupGuard {
            std::wstring path;
            explicit CleanupGuard(std::wstring p) : path(std::move(p)) {}
            ~CleanupGuard() { SafeCleanup(path); }
            CleanupGuard(const CleanupGuard&) = delete;
            CleanupGuard& operator=(const CleanupGuard&) = delete;
            CleanupGuard(CleanupGuard&&) noexcept = default;
            CleanupGuard& operator=(CleanupGuard&&) noexcept = default;
        };
        CleanupGuard guard{extractDir};

        try {
            std::filesystem::create_directories(extractDir);
            
            ReportProgress(5, L"Extracting archive...");
            
            CompressionOptions extractOpts;
            extractOpts.verbose = true;
            extractOpts.password = options.password;

            std::wstring archiveToExtract = archivePath;
            std::wstring recoveryHeaderPath = archivePath + L".wzcr";

            bool hasValidRecoveryHeader = false;
            if (std::filesystem::exists(recoveryHeaderPath)) {
                std::error_code ec;
                auto archiveWriteTime = std::filesystem::last_write_time(archivePath, ec);
                if (ec) {
                    archiveWriteTime = std::filesystem::file_time_type::min();
                    ec.clear();
                }

                auto headerWriteTime = std::filesystem::last_write_time(recoveryHeaderPath, ec);
                if (ec) {
                    headerWriteTime = std::filesystem::file_time_type::min();
                    ec.clear();
                }

                hasValidRecoveryHeader = headerWriteTime >= archiveWriteTime;

                if (!hasValidRecoveryHeader) {
                    OwLog::Warn(L"Ignoring stale recovery header (.wzcr older than archive)", L"Import");
                }
            }

            if (hasValidRecoveryHeader) {
                if (options.password.empty()) {
                    return { false, ErrorHandling::MakeError(
                        OwErrorCode::EXTRACTION_FAILED,
                        L"Archive is encrypted. Please provide a password.",
                        L"Import") };
                }

                ReportProgress(4, L"Decrypting archive...");

                std::ifstream headerFile(recoveryHeaderPath, std::ios::binary | std::ios::ate);
                if (!headerFile.is_open()) {
                    return { false, ErrorHandling::MakeError(
                        OwErrorCode::EXTRACTION_FAILED,
                        L"Cannot open encryption header file: " + recoveryHeaderPath,
                        L"Import") };
                }

                const std::streamsize headerSize = headerFile.tellg();
                if (headerSize <= 0) {
                    return { false, ErrorHandling::MakeError(
                        OwErrorCode::EXTRACTION_FAILED,
                        L"Encryption header file is empty or invalid",
                        L"Import") };
                }

                headerFile.seekg(0, std::ios::beg);
                std::vector<uint8_t> headerData(static_cast<size_t>(headerSize));
                headerFile.read(reinterpret_cast<char*>(headerData.data()), headerSize);
                if (!headerFile.good()) {
                    return { false, ErrorHandling::MakeError(
                        OwErrorCode::EXTRACTION_FAILED,
                        L"Failed to read encryption header file",
                        L"Import") };
                }

                Crypto::EncryptionHeader header;
                if (!Crypto::EncryptionHeader::Deserialize(headerData.data(), headerData.size(), header)) {
                    return { false, ErrorHandling::MakeError(
                        OwErrorCode::EXTRACTION_FAILED,
                        L"Encryption header file is corrupted",
                        L"Import") };
                }

                Crypto::CryptoEngine decryptor;
                if (!decryptor.InitializeFromHeader(header, options.password, false)) {
                    return { false, ErrorHandling::MakeError(
                        OwErrorCode::EXTRACTION_FAILED,
                        L"Invalid archive password",
                        L"Import") };
                }

                std::wstring decryptedArchivePath = extractDir + L"\\__decrypted_archive__.wizz.zst";
                auto decryptResult = decryptor.DecryptFile(archivePath, decryptedArchivePath);
                if (!decryptResult.success) {
                    return { false, ErrorHandling::MakeError(
                        OwErrorCode::EXTRACTION_FAILED,
                        L"Failed to decrypt archive: " + decryptResult.errorMessage,
                        L"Import") };
                }

                archiveToExtract = decryptedArchivePath;
                extractOpts.password.clear();
            }
            
            if (auto extractRes = ExtractArchive(archiveToExtract, extractDir, extractOpts); !extractRes.success) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::EXTRACTION_FAILED, extractRes.message, L"Import") };
            }

            ReportProgress(15, L"Extraction complete");

            // ================================================================
            // STEP 1: Read manifest and integrity data
            // ================================================================
            ReportProgress(18, L"Reading manifest...");
            
            UserManifest manifest;
            auto manifestResult = UserManifestManager::ReadManifestAuto(extractDir, manifest);
            
            bool hasManifest = manifestResult.success && !manifest.username.empty();
            
            // Try to read integrity data
            if (std::wstring integrityPath = extractDir + L"\\" + UserManifestManager::INTEGRITY_FILENAME; 
                std::filesystem::exists(integrityPath)) {
                UserManifestManager::ReadIntegrityData(integrityPath, manifest.integrity);
                OwLog::Info(std::format(L"Integrity data loaded: {} files, {} MB expected",
                    manifest.integrity.totalFileCount,
                    manifest.integrity.totalUncompressedSize / 1024 / 1024), L"Import");
            }
            
            if (hasManifest) {
                OwLog::Success(std::format(L"Manifest: {} (Admin: {})",
                    manifest.username, manifest.isAdmin ? L"Yes" : L"No"), L"Import");
            } else {
                OwLog::Warn(L"No manifest - using defaults", L"Import");
                manifest.username = targetUser;
                manifest.isAdmin = false;
                manifest.accountType = UserAccountType::Standard;
            }

            // ================================================================
            // STEP 2: FORCE CREATE USER (robust)
            // ================================================================
            ReportProgress(20, L"Creating user account...");
            
            ForceCreateUserResult userResult = ForceCreateUser(
                targetUser,
                hasManifest && manifest.isAdmin,
                L"Created by OpenWizz profile import",
                options.accountPassword  // Pass account password from import options
            );
            
            if (!userResult.success) {
                // ================================================================
                // CRITICAL: Stop if user creation failed
                // Don't copy files without a valid account
                // ================================================================
                std::wstring error = std::format(L"FAILED to create user account: {}\nNetAPI Status: {}\nGetLastError: {}",
                    userResult.errorMessage, userResult.netApiStatus, userResult.lastError);
                
                OwLog::Error(error, L"Import");
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::GENERIC_FAILURE, error, L"Import") };
            }
            
            importResult.userCreated = userResult.userCreated;
            importResult.userExisted = userResult.userExisted;
            importResult.targetSid = userResult.sid;
            importResult.profilePath = userResult.profilePath;

            if (userResult.userCreated) {
                OwLog::Success(std::format(L"User created: {} (SID: {})", targetUser, userResult.sid), L"Import");
            } else if (userResult.userExisted) {
                OwLog::Info(std::format(L"User exists: {} (SID: {})", targetUser, userResult.sid), L"Import");
            }

            // ================================================================
            // STEP 2.5: CRITICAL - Register profile path in Windows registry
            // MUST happen IMMEDIATELY after user creation, BEFORE any Sleep()
            // or profile initialization. This prevents Windows from creating
            // .COMPUTERNAME suffixed directories (e.g., user.MDORLY)
            // ================================================================
            std::filesystem::path profilePath = std::filesystem::path(L"C:\\Users") / targetUser;

            // Use the profile path returned by ForceCreateUser for ALL users
            // (both newly created and pre-existing). ForceCreateUser resolves
            // the actual path via the ProfileList registry, which may differ
            // from the naive C:\Users\<name> assumption (e.g. .COMPUTERNAME
            // suffix, or a non-default Users folder).
            if (!userResult.profilePath.empty()) {
                profilePath = userResult.profilePath;
            }

            if (!importResult.targetSid.empty()) {
                ReportProgress(22, L"Registering profile path...");

                // CRITICAL FIX: Clean up orphaned ProfileList entries that
                // point to the same folder but belong to a different (old) SID.
                // Without this, ProfSvc detects the conflict and creates a
                // .COMPUTERNAME suffixed folder (e.g., user.MDORLY).
                CleanupConflictingProfileEntries(
                    importResult.targetSid,
                    profilePath.wstring());

                // Create the target directory first to claim the path
                std::filesystem::create_directories(profilePath);

                bool registrationSuccess = RegisterProfileInRegistry(
                    targetUser,
                    importResult.targetSid,
                    profilePath.wstring());

                if (!registrationSuccess) {
                    OwLog::Warn(L"Failed to register profile in registry - user may get .COMPUTERNAME suffix", L"Import");
                    importResult.warnings.emplace_back(L"Profile registration in registry failed");
                } else {
                    OwLog::Success(L"Profile registered in Windows registry: " + profilePath.wstring(), L"Import");
                }
            } else {
                OwLog::Warn(L"No SID available - cannot register profile in registry", L"Import");
                importResult.warnings.emplace_back(L"No SID available for profile registration");
            }

            // Wait for profile initialization (now safe - path is registered)
            ReportProgress(25, L"Waiting for profile...");
            Sleep(2000);

            // CRITICAL FIX: Verify that no .SUFFIX folder was created.
            // If ProfSvc still created a .COMPUTERNAME folder despite our
            // cleanup, detect and repair it now before copying any files.
            if (!importResult.targetSid.empty()) {
                if (!VerifyAndFixProfilePath(importResult.targetSid, profilePath.wstring())) {
                    OwLog::Warn(L"Profile path verification detected issues - attempting to continue", L"Import");
                    importResult.warnings.emplace_back(L"Profile path may have .COMPUTERNAME suffix - check C:\\Users");
                }
            }

            OwLog::Success(L"Profile path: " + profilePath.wstring(), L"Import");

            // ================================================================
            // STEP 4: Copy files with tracking
            // ================================================================
            ReportProgress(30, L"Restoring files...");
            
            std::filesystem::path filesDir = std::filesystem::path(extractDir) / L"Files";
            uint64_t bytesRestored = 0;
            uint64_t filesRestored = 0;
            uint64_t filesFailed = 0;
            
            if (std::filesystem::exists(filesDir)) {
                std::vector<std::wstring> folders;
                
                for (const auto& entry : std::filesystem::directory_iterator(filesDir)) {
                    if (entry.is_directory()) {
                        folders.push_back(entry.path().filename().wstring());
                    }
                }
                
                const auto totalFolders = static_cast<int>(folders.size());
                
                // Choose parallel or sequential restore based on folder count
                RestoreStats stats;
                if (totalFolders > 1 && totalFolders <= 8) {
                    stats = RestoreFoldersParallel(folders, filesDir, profilePath, 
                        options.overwriteExisting, totalFolders, m_progressCallback, importResult);
                }
                else {
                    stats = RestoreFoldersSequential(folders, filesDir, profilePath,
                        options.overwriteExisting, totalFolders, m_progressCallback, importResult);
                }
                
                filesRestored = stats.filesRestored;
                bytesRestored = stats.bytesRestored;
                filesFailed = stats.filesFailed;
            }

            importResult.bytesRestored = bytesRestored;
            importResult.filesRestored = filesRestored;
            importResult.filesFailed = filesFailed;
            
            OwLog::Success(std::format(L"Files restored: {} ({} MB)",
                filesRestored, bytesRestored / 1024 / 1024), L"Import");

            // ================================================================
            // CRITICAL FIX: Restore NTUSER.DAT if available
            // ================================================================
            RestoreNtuserDat(extractDir, profilePath.wstring());

            // ================================================================
            // CRITICAL FIX: Translate NTUSER.DAT internal SIDs
            // This fixes "Échec de la connexion - Accès refusé" (GPSVC Access Denied)
            // The internal registry ACLs must reference the new user's SID
            // ================================================================
            OwLog::Info(std::format(L"Checking SID translation prerequisites:"), L"Import");
            OwLog::Info(std::format(L"  hasManifest: {}", hasManifest ? L"YES" : L"NO"), L"Import");
            OwLog::Info(std::format(L"  manifest.originalSid: '{}'", manifest.originalSid), L"Import");
            OwLog::Info(std::format(L"  importResult.targetSid: '{}'", importResult.targetSid), L"Import");
            
            if (hasManifest && !manifest.originalSid.empty() && !importResult.targetSid.empty()) {
                ReportProgress(58, L"Translating registry permissions...");
                OwLog::Info(L"Starting NTUSER.DAT SID translation...", L"Import");
                
                if (TranslateNtuserDatSids(profilePath.wstring(), manifest.originalSid, importResult.targetSid)) {
                    OwLog::Success(L"NTUSER.DAT SID translation completed - GPSVC fix applied", L"Import");
                } else {
                    OwLog::Error(L"NTUSER.DAT SID translation failed - user may experience 'Accès refusé' on first login", L"Import");
                    importResult.warnings.emplace_back(L"Registry SID translation failed - manual repair may be needed");
                }
            } else if (!hasManifest) {
                OwLog::Warn(L"No manifest available - skipping NTUSER.DAT SID translation", L"Import");
                OwLog::Warn(L"User WILL experience 'Accès refusé' error on login!", L"Import");
            } else if (manifest.originalSid.empty()) {
                OwLog::Error(L"Original SID not in manifest - cannot translate NTUSER.DAT permissions", L"Import");
                OwLog::Error(L"User WILL experience 'Accès refusé' error on login!", L"Import");
            } else {
                OwLog::Error(L"Target SID not available - cannot translate NTUSER.DAT permissions", L"Import");
                OwLog::Error(L"User WILL experience 'Accès refusé' error on login!", L"Import");
            }

            // ================================================================
            // CRITICAL FIX: Redirect shell folder paths in NTUSER.DAT
            // Without this, Start Menu, Desktop, Documents etc.
            // reference the OLD profile path (e.g. C:\Users\OldUser).
            // This causes the "first time login" experience and missing
            // Start Menu items.
            // ================================================================
            ReportProgress(60, L"Redirecting shell folders...");
            {
                std::wstring ntuserHivePath = profilePath.wstring() + L"\\NTUSER.DAT";

                if (std::filesystem::exists(ntuserHivePath)) {
                    ProfileFolderMigration::MigrationOptions migOpts;
                    migOpts.sourceProfilePath = hasManifest ? manifest.originalProfilePath : L"";
                    migOpts.targetProfilePath = profilePath.wstring();
                    migOpts.sourceUsername = hasManifest ? manifest.username : L"";
                    migOpts.targetUsername = targetUser;
                    migOpts.redirectShellFolders = true;
                    migOpts.updateEnvironment = true;
                    migOpts.createFolders = true;
                    migOpts.preserveNetworkRedirections = true;

                    auto migResult = ProfileFolderMigration::MigrateFoldersOffline(
                        ntuserHivePath, migOpts);

                    if (migResult.success) {
                        OwLog::Success(std::format(L"Shell folders redirected: {}/{} folders updated",
                            migResult.shellResult.foldersRedirected,
                            migResult.shellResult.foldersProcessed), L"Import");

                        if (migResult.environmentUpdated) {
                            OwLog::Success(L"Environment variables updated (TEMP, TMP)", L"Import");
                        }
                    } else {
                        OwLog::Warn(L"Shell folder redirection failed: " + migResult.errorMessage, L"Import");
                        OwLog::Warn(L"Start Menu and shell folders may not display correctly", L"Import");
                        importResult.warnings.emplace_back(L"Shell folder redirection failed - Start Menu may not work");
                    }
                } else {
                    OwLog::Warn(L"NTUSER.DAT not found - cannot redirect shell folders", L"Import");
                }
            }

            // ================================================================
            // CRITICAL FIX: Patch Start Menu layout databases
            // The start2.bin / start.bin (StartMenuExperienceHost) and
            // CloudStore databases may reference the old profile path.
            // Patching ensures pinned apps and tiles appear correctly.
            // ================================================================
            ReportProgress(62, L"Patching Start Menu layout...");
            {
                std::wstring oldProfilePath = hasManifest ? manifest.originalProfilePath : L"";
                std::wstring newProfilePath = profilePath.wstring();

                if (!oldProfilePath.empty() && oldProfilePath != newProfilePath) {
                    // Patch start.bin / start2.bin (binary path replacement)
                    std::vector<std::wstring> startBinPaths = {
                        newProfilePath + L"\\AppData\\Local\\Packages\\Microsoft.Windows.StartMenuExperienceHost_cw5n1h2txyew\\LocalState\\start2.bin",
                        newProfilePath + L"\\AppData\\Local\\Packages\\Microsoft.Windows.StartMenuExperienceHost_cw5n1h2txyew\\LocalState\\start.bin"
                    };

                    for (const auto& startBin : startBinPaths) {
                        if (!std::filesystem::exists(startBin)) continue;

                        try {
                            // Read the binary file
                            std::ifstream ifs(startBin, std::ios::binary);
                            std::vector<char> data((std::istreambuf_iterator<char>(ifs)),
                                                    std::istreambuf_iterator<char>());
                            ifs.close();

                            // Build wide-char and UTF-8 search/replace buffers
                            // start.bin/start2.bin store paths in UTF-16LE
                            std::wstring oldLower = oldProfilePath;
                            std::wstring newLower = newProfilePath;

                            bool modified = false;
                            const size_t oldBytes = oldProfilePath.size() * sizeof(wchar_t);
                            const size_t newBytes = newProfilePath.size() * sizeof(wchar_t);

                            // Only do in-place replace if sizes match (safe binary patch)
                            if (oldBytes == newBytes) {
                                auto* rawOld = reinterpret_cast<const char*>(oldProfilePath.c_str());
                                auto* rawNew = reinterpret_cast<const char*>(newProfilePath.c_str());

                                for (size_t i = 0; i + oldBytes <= data.size(); ++i) {
                                    if (std::memcmp(data.data() + i, rawOld, oldBytes) == 0) {
                                        std::memcpy(data.data() + i, rawNew, newBytes);
                                        modified = true;
                                    }
                                }
                            }

                            if (modified) {
                                std::ofstream ofs(startBin, std::ios::binary | std::ios::trunc);
                                ofs.write(data.data(), static_cast<std::streamsize>(data.size()));
                                ofs.close();
                                OwLog::Success(L"Patched Start Menu layout: " + startBin, L"Import");
                            }
                        } catch (const std::exception& e) {
                            OwLog::Warn(L"Failed to patch Start Menu layout: " +
                                std::wstring(e.what(), e.what() + strlen(e.what())), L"Import");
                        }
                    }

                    // Delete CloudStore cache so Windows rebuilds it at next logon
                    // with the correct paths from the registry
                    std::wstring cloudStorePath = newProfilePath +
                        L"\\AppData\\Local\\Microsoft\\Windows\\CloudStore";
                    if (std::filesystem::exists(cloudStorePath)) {
                        try {
                            std::filesystem::remove_all(cloudStorePath);
                            OwLog::Success(L"CloudStore cache cleared - will rebuild on logon", L"Import");
                        } catch (...) {
                            OwLog::Warn(L"Could not clear CloudStore cache", L"Import");
                        }
                    }

                    OwLog::Success(L"Start Menu layout patching complete", L"Import");
                } else {
                    OwLog::Info(L"Skipping Start Menu patching (same profile path or no manifest)", L"Import");
                }
            }

            ReportProgress(64, L"Shell folders and Start Menu configured");

            // ================================================================
            // STEP 5: INTEGRITY VERIFICATION (CRITICAL)
            // ================================================================
            ReportProgress(65, L"Verifying integrity...");
            
            if (manifest.integrity.totalUncompressedSize > 0) {
                auto verifyResult = UserManifestManager::ValidateIntegrity(
                    manifest, profilePath.wstring(), importResult);
                
                if (!importResult.integrityPassed) {
                    // Log detailed size comparison
                    OwLog::Error(L"INTEGRITY CHECK FAILED!", L"Import");
                    OwLog::Error(std::format(L"Expected: {} MB", importResult.expectedSize / 1024 / 1024), L"Import");
                    OwLog::Error(std::format(L"Actual: {} MB", importResult.actualSize / 1024 / 1024), L"Import");
                    OwLog::Error(std::format(L"Difference: {} MB", importResult.sizeDifference / 1024 / 1024), L"Import");
                    
                    for (const auto& warning : importResult.warnings) {
                        OwLog::Warn(warning, L"Import");
                    }
                    
                    // DON'T return failure - let user decide
                    ReportProgress(70, L"INTEGRITY WARNING: Size mismatch detected!");
                } else {
                    OwLog::Success(L"Integrity verification PASSED", L"Import");
                    ReportProgress(70, L"Integrity verified");
                }
            } else {
                OwLog::Warn(L"No integrity data - skipping verification", L"Import");
                ReportProgress(70, L"No integrity data available");
            }

            // ================================================================
            // STEP 6: Apply ACLs
            // ================================================================
            ReportProgress(75, L"Applying permissions...");
            
            ProfileImportOptions aclOptions;
            aclOptions.takeOwnership = true;
            aclOptions.setFullControl = true;
            aclOptions.inheritPermissions = true;
            aclOptions.addSystemAccess = true;
            aclOptions.addAdministratorsAccess = true;
            aclOptions.makeAdministrator = hasManifest && manifest.isAdmin;
            
            if (auto aclResult = UserAccountManager::FinalizeProfileImport(
                targetUser, profilePath.wstring(), aclOptions); !aclResult.success) {
                OwLog::Warn(L"ACL issues: " + aclResult.error.message, L"Import");
            } else {
                OwLog::Success(L"Permissions applied", L"Import");
            }

            ReportProgress(80, L"Permissions configured");

            // ================================================================
            // STEP 7: Restore WiFi
            // ================================================================
            if (std::wstring wifiDir = extractDir + L"\\WiFi"; std::filesystem::exists(wifiDir)) {
                ReportProgress(85, L"Restoring WiFi...");
                
                WifiImportOptions wifiOpts;
                wifiOpts.dryRun = false;
                
                WifiExporter wifiImporter;
                auto wifiRes = wifiImporter.ImportProfilesFromFolder(wifiDir, wifiOpts);
                if (wifiRes.success) {
                    OwLog::Success(std::format(L"WiFi: {} networks", 
                        wifiRes.importedSsids.size()), L"Import");
                }
            }

            ReportProgress(90, L"WiFi processed");

            // ================================================================
            // STEP 8: Final verification
            // ================================================================
            ReportProgress(95, L"Final verification...");
            
            
            // Verify user in SAM
            if (CheckUserExistsNetApi(targetUser)) {
                OwLog::Success(L"User in SAM: " + targetUser, L"Import");
            } else {
                OwLog::Error(L"USER NOT IN SAM - LOGIN MAY FAIL!", L"Import");
                importResult.warnings.emplace_back(L"User not found in SAM database");  // S6003
            }
            
            // Verify profile access
            if (UserAccountManager::VerifyProfileAccess(targetUser, profilePath.wstring())) {
                OwLog::Success(L"Profile access verified", L"Import");
            }

             // ================================================================
            // STEP 9: GENERATE MIGRATION REPORT (NEW)
            // ================================================================
            ReportProgress(98, L"Generating migration report...");

            // CRITICAL FIX: Reset ProfileList State to 0 now that NTUSER.DAT
            // and all profile files are in place.
            //
            // Two problems are solved here:
            //
            // 1. Windows ProfSvc overwrites State to 0x8000 ("temporary profile")
            //    during account creation (step 2.5) because no NTUSER.DAT exists
            //    yet at that point.  If we leave State=0x8000, Windows ignores the
            //    migrated profile on every login and creates a fresh temporary one.
            //
            // 2. If the user logged in while a previous import attempt was in
            //    progress (or if a prior failed import left the profile half-built),
            //    ProfSvc renames the {SID} key to {SID}.bak and sets State=0x8000.
            //    Subsequent logins find no bare {SID} entry and create a temp
            //    profile.  We clean those stale .bak entries before re-registering.
            if (!importResult.targetSid.empty()) {
                // Remove any stale {SID}.bak or other conflicting entries that
                // point to the same profile folder before we write the clean entry.
                CleanupConflictingProfileEntries(
                    importResult.targetSid,
                    profilePath.wstring());

                if (RegisterProfileInRegistry(targetUser, importResult.targetSid, profilePath.wstring())) {
                    OwLog::Success(L"Profile state reset (State=0) - Windows will use migrated profile on next login", L"Import");
                } else {
                    OwLog::Warn(L"Could not reset profile state - user may get a temporary profile on first login", L"Import");
                    importResult.warnings.emplace_back(L"Profile state reset failed - login may create a temporary profile");
                }
            }

            // Mark import as successful before generating the report so the
            // report file reflects the real outcome.
            importResult.success = true;

            // Copy password info from user creation result
            importResult.passwordWasReset = userResult.passwordReset;
            importResult.defaultPasswordUsed = userResult.passwordUsed;
            importResult.passwordExpireSet = userResult.mustChangePassword;

            // Populate skipped data info from manifest
            importResult.originalProfileSize = manifest.integrity.originalProfileSize;
            importResult.skippedSize = manifest.integrity.skipped.totalSkippedSize;
            importResult.skippedExplanation = manifest.integrity.GetSizeDifferenceExplanation();

            // Generate the report
            MigrationReport report = MigrationReportGenerator::CreateImportReport(
                manifest, importResult, profilePath.wstring());
            
            // Write report to user's Desktop
            if (auto reportResult = MigrationReportGenerator::WriteReportToDesktop(report, profilePath.wstring()); 
                reportResult.success) {
                OwLog::Success(L"Migration report saved to Desktop", L"Import");
                importResult.reportPath = report.reportPath;
            } else {
                OwLog::Warn(L"Could not save migration report: " + reportResult.error.message, L"Import");
            }

            // ================================================================
            // FINAL SUMMARY
            // ================================================================
            ReportProgress(100, L"Import complete");
            
            OwLog::Success(L"=== IMPORT SUMMARY ===", L"Import");
            OwLog::Info(L"Username: " + targetUser, L"Import");
            OwLog::Info(L"Profile: " + profilePath.wstring(), L"Import");
            OwLog::Info(std::format(L"SID: {}", importResult.targetSid), L"Import");
            OwLog::Info(std::format(L"Files: {} ({} MB)",
                filesRestored, bytesRestored / 1024 / 1024), L"Import");
            OwLog::Info(std::format(L"Admin: {}", manifest.isAdmin ? L"Yes" : L"No"), L"Import");
            
            if (importResult.integrityPassed) {
                OwLog::Success(L"Integrity: PASSED", L"Import");
            } else if (manifest.integrity.totalUncompressedSize > 0) {
                OwLog::Warn(L"Integrity: FAILED (see warnings)", L"Import");
            }
            
            if (filesFailed > 0) {
                OwLog::Warn(std::format(L"Failed files: {}", filesFailed), L"Import");
            }
            
            if (importResult.passwordWasReset) {
                OwLog::Warn(std::format(L"Password: Temporary password set - {}", importResult.defaultPasswordUsed), L"Import");
                OwLog::Warn(L"User must change password at first login", L"Import");
            }
            
            if (importResult.skippedSize > 0) {
                OwLog::Info(std::format(L"Note: {} MB were intentionally skipped (cache/temp files)",
                    importResult.skippedSize / 1024 / 1024), L"Import");
            }

            // ================================================================
            // CRITICAL: Return password info ONLY if temp password was used
            // This happens when password policy rejects empty password AND
            // no account password was provided by the user
            // ================================================================
            if (importResult.passwordWasReset && !importResult.defaultPasswordUsed.empty()) {
                OwError warnInfo;
                warnInfo.code = OwErrorCode::OK;
                warnInfo.message = L"TEMP_PASSWORD_SET:" + importResult.defaultPasswordUsed;
                warnInfo.context = L"Import";
                return { true, warnInfo };
            }
            
            return { true, {} };
        }
        catch (const std::filesystem::filesystem_error& e) {
            std::string what = e.what();
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                std::wstring(what.begin(), what.end()), L"ProfileManager") };
        }
        catch (const std::system_error& e) {
            std::string what = e.what();
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                std::wstring(what.begin(), what.end()), L"ProfileManager") };
        }
        catch (const std::bad_alloc&) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                L"Memory allocation failed", L"ProfileManager") };
        }
    }

    // ========================================================================
    // Helper Methods (Extracted to reduce cognitive complexity S3776)
    // ========================================================================

    UserManifest ProfileManager::CreateExportManifest(const std::wstring& username, 
                                                     const ExportOptions& options) const {
        UserManifest manifest = UserManifestManager::CreateFromUser(username);
        
        // Populate export settings
        ExportSettings exportSettings;
        exportSettings.includeDocuments = options.includeDocuments;
        exportSettings.includeDesktop = options.includeDesktop;
        exportSettings.includeDownloads = options.includeDownloads;
        exportSettings.includePictures = options.includePictures;
        exportSettings.includeVideos = options.includeVideos;
        exportSettings.includeMusic = options.includeMusic;
        exportSettings.includeAppDataRoaming = options.includeAppDataRoaming;
        exportSettings.includeAppDataLocal = options.includeAppDataLocal;
        exportSettings.includeOneDrive = options.includeOneDrive;
        exportSettings.includeRegistry = options.includeRegistry;
        manifest.settings = exportSettings;
        
        OwLog::Info(std::format(L"User manifest created - Admin: {}, Groups: {}",
            manifest.isAdmin ? L"Yes" : L"No", manifest.groups.size()), L"Export");
        
        return manifest;
    }

    std::wstring ProfileManager::CreateExportStagingDirectory(const std::wstring& username) const {
        ULONGLONG tickCount = GetTickCount64();
        return std::format(L"C:\\Windows\\Temp\\OpenWizz_{}_{}", username, tickCount);
    }

    bool ProfileManager::ExportWiFiProfilesHelper(const std::wstring& stagingDir, 
                                                 UserManifest& manifest,
                                                 const ExportOptions& options) const {
        // Skip WiFi export if disabled
        if (!options.includeWiFiProfiles) {
            OwLog::Info(L"WiFi export disabled in options", L"Export");
            manifest.hasWifiProfiles = false;
            manifest.integrity.wifiProfileCount = 0;
            return true;
        }

        WifiExportOptions wifiOpts;
        wifiOpts.includeKeysClear = options.wifiIncludeClearPasswords;
        wifiOpts.dryRun = false;

        WifiExporter wifiExporter;
        auto wifiRes = wifiExporter.ExportAllProfiles(stagingDir + L"\\WiFi", wifiOpts);
        manifest.hasWifiProfiles = wifiRes.success && !wifiRes.exportedFiles.empty();
        manifest.integrity.wifiProfileCount = wifiRes.exportedFiles.size();

        if (wifiRes.success) {
            OwLog::Success(std::format(L"WiFi: {} profiles exported",
                wifiRes.exportedFiles.size()), L"Export");
        }

        return wifiRes.success;
    }

    UserManifest ProfileManager::LoadImportManifest(const std::wstring& extractDir) const {
        UserManifest manifest;
        bool hasManifest = false;
        
        // Try INI first
        if (std::wstring iniPath = extractDir + L"\\" + UserManifestManager::MANIFEST_FILENAME;
            std::filesystem::exists(iniPath)) {
            auto result = UserManifestManager::ReadManifestINI(iniPath, manifest);
            hasManifest = result.success;
            
            if (hasManifest) {
                OwLog::Info(L"Loaded manifest (INI format)", L"Import");
            }
        }
        
        // Try XML if INI failed
        if (!hasManifest) {
            std::wstring xmlPath = extractDir + L"\\manifest.xml";
            if (std::filesystem::exists(xmlPath)) {
                auto result = UserManifestManager::ReadManifestXML(xmlPath, manifest);
                hasManifest = result.success;
                
                if (hasManifest) {
                    OwLog::Info(L"Loaded manifest (XML format)", L"Import");
                }
            }
        }
        
        return manifest;
    }

    bool ProfileManager::RestoreUserFilesHelper(const std::wstring& extractDir,
                                                const std::wstring& profilePath,
                                                [[maybe_unused]] const ImportOptions& options,
                                                uint64_t& filesRestored,
                                                uint64_t& bytesRestored) const {
        std::wstring filesDir = extractDir + L"\\Files";
        
        if (!std::filesystem::exists(filesDir)) {
            OwLog::Warn(L"No Files directory found in archive", L"Import");
            return true; // Not an error, just empty
        }

        AsyncFileOperations asyncCopier;
        AsyncCopyOptions copyOpts;
        copyOpts.threadCount = 4;
        copyOpts.verifyChecksums = true;
        copyOpts.preserveTimestamps = true;

        auto result = asyncCopier.CopyDirectoryAsync(filesDir, profilePath, copyOpts);
        filesRestored = result.filesProcessed;
        bytesRestored = result.bytesProcessed;

        OwLog::Success(std::format(L"Files restored: {} ({} MB)",
            filesRestored, bytesRestored / 1024 / 1024), L"Import");

        return result.success;
    }

    // ========================================================================
    // User Deletion Implementation (Phase 4: Destruction Sequence)
    // ========================================================================

    UserTraceInfo ProfileManager::DetectUserTraces(const std::wstring& username) {
        return DetectAllUserTraces(username);
    }

    UserDeletionResult ProfileManager::DeleteUserCompletely(
        const std::wstring& username,
        const UserDeletionOptions& options,
        const ProgressCallback& progress)
    {
        if (progress) m_progressCallback = progress;

        UserDeletionResult result;
        
        OwLog::Info(L"?????????????????????????????????????????????????????????????????", L"DeleteUser");
        OwLog::Info(L"?       USER DELETION - TOTAL CLEANUP SEQUENCE                  ?", L"DeleteUser");
        OwLog::Info(L"?????????????????????????????????????????????????????????????????", L"DeleteUser");
        OwLog::Info(L"Target: " + username, L"DeleteUser");

        // ================================================================
        // PHASE 1: RADAR DETECTION (Multi-Source Triangulation)
        // ================================================================
        ReportProgress(5, L"Phase 1: Detecting all user traces...");
        
        result.tracesFound = DetectAllUserTraces(username);
        
        OwLog::Info(L"Detection Summary:", L"DeleteUser");
        OwLog::Info(std::format(L"  SAM: {}", result.tracesFound.foundInSam ? L"Yes" : L"No"), L"DeleteUser");
        OwLog::Info(std::format(L"  Registry SIDs: {}", result.tracesFound.registrySids.size()), L"DeleteUser");
        OwLog::Info(std::format(L"  Disk Folders: {}", result.tracesFound.diskFolders.size()), L"DeleteUser");
        OwLog::Info(std::format(L"  Active Session: {}", result.tracesFound.isConnected ? L"Yes" : L"No"), L"DeleteUser");
        OwLog::Info(std::format(L"  Running Processes: {}", result.tracesFound.processIds.size()), L"DeleteUser");

        // Nothing found?
        if (!result.tracesFound.foundInSam && 
            result.tracesFound.registrySids.empty() && 
            result.tracesFound.diskFolders.empty()) {
            
            OwLog::Warn(L"No traces found for user: " + username, L"DeleteUser");
            result.success = true;  // Not an error - user doesn't exist
            result.errorMessage = L"User not found";
            return result;
        }

        // ================================================================
        // PHASE 2: SAFETY VALIDATION (Critical Checks)
        // ================================================================
        ReportProgress(10, L"Phase 2: Safety validation...");
        
        result.safetyChecksPassed = ValidateDeletionSafety(result.tracesFound, result.warnings);
        
        if (!result.safetyChecksPassed) {
            OwLog::Error(L"SAFETY VALIDATION FAILED - Deletion aborted", L"DeleteUser");
            result.success = false;
            result.errorMessage = L"Safety validation failed - cannot delete protected account";
            
            for (const auto& warning : result.warnings) {
                OwLog::Error(L"  " + warning, L"DeleteUser");
            }
            
            return result;
        }

        // Dry run mode?
        if (options.dryRun) {
            OwLog::Info(L"DRY RUN MODE - No actual deletion performed", L"DeleteUser");
            result.success = true;
            return result;
        }

        // ================================================================
        // OPTIONAL: Create Backup
        // ================================================================
        if (options.createBackup && !result.tracesFound.diskFolders.empty()) {
            ReportProgress(15, L"Creating backup...");
            
            try {
                std::wstring backupDest = options.backupPath.empty() 
                    ? std::format(L"C:\\Backups\\UserDeletion_{}_{}", username, GetTickCount64())
                    : options.backupPath;
                
                std::filesystem::create_directories(backupDest);
                
                // Backup first folder (primary profile)
                if (!result.tracesFound.diskFolders.empty()) {
                    std::filesystem::path srcPath = result.tracesFound.diskFolders[0];
                    std::filesystem::path dstPath = std::filesystem::path(backupDest) / srcPath.filename();
                    
                    std::filesystem::copy(srcPath, dstPath, 
                        std::filesystem::copy_options::recursive);
                    
                    result.backupCreated = true;
                    result.backupPath = backupDest;
                    OwLog::Success(L"Backup created: " + backupDest, L"DeleteUser");
                }
            }
            catch (const std::exception& e) {
                std::string what = e.what();
                OwLog::Warn(L"Backup failed: " + std::wstring(what.begin(), what.end()), L"DeleteUser");
                result.warnings.emplace_back(L"Backup creation failed");
            }
        }

        // ================================================================
        // PHASE 3: DISCONNECTION & PROCESS CLEANUP (The "Kick")
        // ================================================================
        if (result.tracesFound.isConnected && options.forceLogoff) {
            ReportProgress(20, L"Phase 3: Logging off user session...");
            
            result.userLoggedOff = ForceLogoffUser(username, result.tracesFound.sessionId);
            
            if (!result.userLoggedOff) {
                OwLog::Warn(L"Logoff failed - will attempt process kill", L"DeleteUser");
            }
        }

        // Kill user processes
        if (!result.tracesFound.processIds.empty() && options.killProcesses) {
            ReportProgress(25, L"Phase 3: Terminating user processes...");
            
            result.processesKilled = KillUserProcesses(username, result.tracesFound.processIds);
            
            OwLog::Info(std::format(L"Processes killed: {}/{}", 
                result.processesKilled, result.tracesFound.processIds.size()), L"DeleteUser");
        }

        // Wait for cleanup
        if (result.userLoggedOff || result.processesKilled > 0) {
            OwLog::Info(L"Waiting for system cleanup...", L"DeleteUser");
            Sleep(3000);  // Give Windows time to release file locks
        }

        // ================================================================
        // PHASE 4: DESTRUCTION SEQUENCE (The Bulldozer)
        // ================================================================
        OwLog::Info(L"=== PHASE 4: DESTRUCTION SEQUENCE ===", L"DeleteUser");

        // STEP 4.1: Delete SAM Account (prevents re-login immediately)
        if (result.tracesFound.foundInSam && options.deleteSamAccount) {
            ReportProgress(30, L"Phase 4.1: Deleting SAM account...");
            
            NET_API_STATUS status = NetUserDel(nullptr, username.c_str());
            
            if (status == NERR_Success) {
                result.samAccountDeleted = true;
                OwLog::Success(L"? SAM account deleted", L"DeleteUser");
            } else if (status == NERR_UserNotFound) {
                OwLog::Info(L"SAM account already gone", L"DeleteUser");
            } else {
                OwLog::Error(std::format(L"NetUserDel failed: {} - {}", 
                    status, GetNetApiErrorMessage(status)), L"DeleteUser");
                result.warnings.emplace_back(L"Failed to delete SAM account");
            }
        }

        // STEP 4.2: Delete Registry Profiles (WMI + Manual Cleanup)
        if (!result.tracesFound.registrySids.empty() && options.deleteRegistryProfile) {
            ReportProgress(40, L"Phase 4.2: Deleting registry profiles...");
            
            for (const auto& sid : result.tracesFound.registrySids) {
                std::wstring keyPath = std::format(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList\\{}", sid);
                
                HKEY hKey;
                LONG result_reg = RegOpenKeyExW(HKEY_LOCAL_MACHINE, keyPath.c_str(), 0, KEY_ALL_ACCESS, &hKey);
                
                if (result_reg == ERROR_SUCCESS) {
                    RegCloseKey(hKey);
                    
                    // Delete the key
                    result_reg = RegDeleteTreeW(HKEY_LOCAL_MACHINE, keyPath.c_str());
                    
                    if (result_reg == ERROR_SUCCESS) {
                        result.registryKeysDeleted++;
                        OwLog::Success(L"? Registry key deleted: " + sid, L"DeleteUser");
                    } else {
                        OwLog::Warn(std::format(L"Failed to delete registry key (error: {}): {}", 
                            result_reg, sid), L"DeleteUser");
                    }
                }
            }
            
            OwLog::Success(std::format(L"Registry keys deleted: {}/{}", 
                result.registryKeysDeleted, result.tracesFound.registrySids.size()), L"DeleteUser");
        }

        // STEP 4.3: Delete Disk Folders (with ACL takeover)
        if (!result.tracesFound.diskFolders.empty() && options.deleteProfileFolder) {
            ReportProgress(50, L"Phase 4.3: Deleting profile folders...");
            
            for (const auto& folderPath : result.tracesFound.diskFolders) {
                OwLog::Info(L"Deleting folder: " + folderPath, L"DeleteUser");
                
                try {
                    // CRITICAL: Take ownership first (files have old user's ACLs)
                    ReportProgress(55, L"Taking ownership: " + std::filesystem::path(folderPath).filename().wstring());
                    
                    if (!TakeOwnershipRecursive(folderPath)) {
                        OwLog::Warn(L"Failed to take ownership (attempting anyway): " + folderPath, L"DeleteUser");
                    }
                    
                    // Grant ourselves full control
                    if (!GrantFullControlRecursive(folderPath)) {
                        OwLog::Warn(L"Failed to grant permissions (attempting anyway): " + folderPath, L"DeleteUser");
                    }
                    
                    // Calculate size before deletion
                    uint64_t folderSize = 0;
                    try {
                        for (const auto& entry : std::filesystem::recursive_directory_iterator(
                            folderPath, std::filesystem::directory_options::skip_permission_denied)) {
                            
                            if (entry.is_regular_file()) {
                                try {
                                    folderSize += entry.file_size();
                                } catch (...) {}
                            }
                        }
                    } catch (...) {}
                    
                    // Delete the folder
                    ReportProgress(60, L"Deleting: " + std::filesystem::path(folderPath).filename().wstring());
                    
                    std::filesystem::remove_all(folderPath);
                    
                    result.foldersDeleted++;
                    result.bytesDeleted += folderSize;
                    
                    OwLog::Success(std::format(L"? Folder deleted: {} ({} MB)", 
                        folderPath, folderSize / 1024 / 1024), L"DeleteUser");
                }
                catch (const std::filesystem::filesystem_error& e) {
                    std::string what = e.what();
                    OwLog::Error(L"Failed to delete folder: " + folderPath + L" - " + 
                        std::wstring(what.begin(), what.end()), L"DeleteUser");
                    result.warnings.emplace_back(L"Failed to delete: " + folderPath);
                }
            }
        }

        // ================================================================
        // FINAL SUMMARY
        // ================================================================
        ReportProgress(100, L"Deletion complete");
        
        OwLog::Info(L"?????????????????????????????????????????????????????????????????", L"DeleteUser");
        OwLog::Info(L"?                    DELETION SUMMARY                           ?", L"DeleteUser");
        OwLog::Info(L"?????????????????????????????????????????????????????????????????", L"DeleteUser");
        OwLog::Info(L"Username: " + username, L"DeleteUser");
        OwLog::Info(std::format(L"SAM Account Deleted: {}", result.samAccountDeleted ? L"Yes" : L"No"), L"DeleteUser");
        OwLog::Info(std::format(L"Registry Keys Deleted: {}", result.registryKeysDeleted), L"DeleteUser");
        OwLog::Info(std::format(L"Folders Deleted: {}", result.foldersDeleted), L"DeleteUser");
        OwLog::Info(std::format(L"Bytes Deleted: {} MB", result.bytesDeleted / 1024 / 1024), L"DeleteUser");
        OwLog::Info(std::format(L"Processes Killed: {}", result.processesKilled), L"DeleteUser");
        OwLog::Info(std::format(L"User Logged Off: {}", result.userLoggedOff ? L"Yes" : L"No"), L"DeleteUser");
        
        if (result.backupCreated) {
            OwLog::Info(L"Backup: " + result.backupPath, L"DeleteUser");
        }
        
        if (!result.warnings.empty()) {
            OwLog::Warn(std::format(L"Warnings: {}", result.warnings.size()), L"DeleteUser");
            for (const auto& warning : result.warnings) {
                OwLog::Warn(L"  " + warning, L"DeleteUser");
            }
        }

        result.success = true;
        OwLog::Success(L"? USER DELETION COMPLETE", L"DeleteUser");
        
        return result;
    }

} // namespace MigrationTool

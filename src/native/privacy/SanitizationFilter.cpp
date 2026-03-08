// ============================================================================
// SanitizationFilter.cpp
// Privacy Sanitization Implementation for OpenWizz
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#include "../include/SanitizationFilter.hpp"
#include "../include/OperationLogger.hpp"

#include <Windows.h>
#include <bcrypt.h>
#include <filesystem>
#include <algorithm>
#include <random>
#include <sstream>
#include <iomanip>

// Undefine Windows macros that conflict with our method names
#ifdef DeleteFile
#undef DeleteFile
#endif

#pragma comment(lib, "bcrypt.lib")

namespace MigrationTool {
namespace Privacy {

    // =========================================================================
    // Logging Helper
    // =========================================================================

    static void LogFilter(const std::wstring& msg, const std::wstring& level = L"Info") {
        if (OpLogger::IsInitialized()) {
            if (level == L"Error") {
                OpLogger::Export()->Error(L"[FILTER] " + msg, L"SanitizationFilter");
            } else if (level == L"Warn") {
                OpLogger::Export()->Warn(L"[FILTER] " + msg, L"SanitizationFilter");
            } else if (level == L"Debug") {
                OpLogger::Export()->Debug(L"[FILTER] " + msg, L"SanitizationFilter");
            } else {
                OpLogger::Export()->Info(L"[FILTER] " + msg, L"SanitizationFilter");
            }
        }
    }

    // =========================================================================
    // Helper Functions
    // =========================================================================

    static std::wstring ToLower(const std::wstring& str) {
        std::wstring result = str;
        std::transform(result.begin(), result.end(), result.begin(), ::towlower);
        return result;
    }

    static std::wstring GetExtension(const std::wstring& path) {
        size_t pos = path.rfind(L'.');
        if (pos != std::wstring::npos) {
            return ToLower(path.substr(pos));
        }
        return L"";
    }

    static std::wstring GetFileName(const std::wstring& path) {
        size_t pos = path.find_last_of(L"\\/");
        if (pos != std::wstring::npos) {
            return path.substr(pos + 1);
        }
        return path;
    }

    std::wstring FormatSize(uint64_t bytes) {
        const wchar_t* units[] = { L"B", L"KB", L"MB", L"GB", L"TB" };
        int unitIndex = 0;
        double size = static_cast<double>(bytes);
        
        while (size >= 1024 && unitIndex < 4) {
            size /= 1024;
            unitIndex++;
        }
        
        std::wstringstream ss;
        ss << std::fixed << std::setprecision(2) << size << L" " << units[unitIndex];
        return ss.str();
    }

    // =========================================================================
    // SanitizationFilter Implementation
    // =========================================================================

    SanitizationFilter::SanitizationFilter() {
        LoadDefaultRules();
    }

    SanitizationFilter::~SanitizationFilter() = default;

    void SanitizationFilter::EnableCategories(FilterCategory categories) {
        m_enabledCategories = m_enabledCategories | categories;
        AddBuiltInRulesForCategory(categories);
    }

    void SanitizationFilter::DisableCategories(FilterCategory categories) {
        m_enabledCategories = static_cast<FilterCategory>(
            static_cast<int>(m_enabledCategories) & ~static_cast<int>(categories));
    }

    void SanitizationFilter::AddRule(const FilterRule& rule) {
        m_rules.push_back(rule);
    }

    void SanitizationFilter::ExcludePath(const std::wstring& path) {
        m_excludedPaths.insert(ToLower(path));
    }

    void SanitizationFilter::ExcludeExtension(const std::wstring& extension) {
        std::wstring ext = extension;
        if (!ext.empty() && ext[0] != L'.') {
            ext = L"." + ext;
        }
        m_excludedExtensions.insert(ToLower(ext));
    }

    void SanitizationFilter::ExcludeDirectory(const std::wstring& dirName) {
        m_excludedDirectories.insert(ToLower(dirName));
    }

    void SanitizationFilter::ClearRules() {
        m_rules.clear();
        m_excludedPaths.clear();
        m_excludedExtensions.clear();
        m_excludedDirectories.clear();
        m_enabledCategories = FilterCategory::None;
    }

    void SanitizationFilter::LoadDefaultRules() {
        // Temp extensions
        ExcludeExtension(L".tmp");
        ExcludeExtension(L".temp");
        ExcludeExtension(L".bak");
        ExcludeExtension(L".old");
        
        // Log files
        ExcludeExtension(L".log");
        ExcludeExtension(L".etl");
        
        // Crash dumps
        ExcludeExtension(L".dmp");
        ExcludeExtension(L".mdmp");
        ExcludeExtension(L".hdmp");
        
        // Common temp directories
        ExcludeDirectory(L"temp");
        ExcludeDirectory(L"tmp");
        ExcludeDirectory(L"cache");
        ExcludeDirectory(L"caches");
        ExcludeDirectory(L"__pycache__");
        ExcludeDirectory(L"node_modules");
        ExcludeDirectory(L".cache");
        
        // Windows specific
        ExcludeDirectory(L"thumbs.db");
        ExcludePath(L"desktop.ini");
        ExcludePath(L"ntuser.dat.log");
        ExcludePath(L"ntuser.dat.log1");
        ExcludePath(L"ntuser.dat.log2");
    }

    void SanitizationFilter::AddBuiltInRulesForCategory(FilterCategory category) {
        // Temp files
        if ((static_cast<int>(category) & static_cast<int>(FilterCategory::TempFiles)) != 0) {
            AddRule({ RuleType::DirectoryNameEquals, L"Temp", 0, FilterCategory::TempFiles, true, L"Temp folder" });
            AddRule({ RuleType::PathContains, L"\\Temp\\", 0, FilterCategory::TempFiles, true, L"Temp path" });
            AddRule({ RuleType::PathContains, L"\\tmp\\", 0, FilterCategory::TempFiles, true, L"Tmp path" });
        }

        // Browser cache
        if ((static_cast<int>(category) & static_cast<int>(FilterCategory::BrowserCache)) != 0) {
            AddRule({ RuleType::PathContains, L"\\Cache\\", 0, FilterCategory::BrowserCache, true, L"Browser cache" });
            AddRule({ RuleType::PathContains, L"\\Code Cache\\", 0, FilterCategory::BrowserCache, true, L"Code cache" });
            AddRule({ RuleType::PathContains, L"\\GPUCache\\", 0, FilterCategory::BrowserCache, true, L"GPU cache" });
            AddRule({ RuleType::PathContains, L"\\Service Worker\\", 0, FilterCategory::BrowserCache, true, L"Service worker cache" });
            AddRule({ RuleType::DirectoryNameEquals, L"cache2", 0, FilterCategory::BrowserCache, true, L"Firefox cache" });
        }

        // Browser cookies
        if ((static_cast<int>(category) & static_cast<int>(FilterCategory::BrowserCookies)) != 0) {
            AddRule({ RuleType::FileNameEquals, L"Cookies", 0, FilterCategory::BrowserCookies, true, L"Chrome cookies" });
            AddRule({ RuleType::FileNameEquals, L"Cookies-journal", 0, FilterCategory::BrowserCookies, true, L"Chrome cookies journal" });
            AddRule({ RuleType::PathContains, L"\\cookies.sqlite", 0, FilterCategory::BrowserCookies, true, L"Firefox cookies" });
        }

        // Browser passwords
        if ((static_cast<int>(category) & static_cast<int>(FilterCategory::BrowserPasswords)) != 0) {
            AddRule({ RuleType::FileNameEquals, L"Login Data", 0, FilterCategory::BrowserPasswords, true, L"Chrome passwords" });
            AddRule({ RuleType::FileNameEquals, L"Login Data-journal", 0, FilterCategory::BrowserPasswords, true, L"Chrome passwords journal" });
            AddRule({ RuleType::PathContains, L"\\logins.json", 0, FilterCategory::BrowserPasswords, true, L"Firefox passwords" });
            AddRule({ RuleType::PathContains, L"\\key4.db", 0, FilterCategory::BrowserPasswords, true, L"Firefox key db" });
        }

        // Browser history
        if ((static_cast<int>(category) & static_cast<int>(FilterCategory::BrowserHistory)) != 0) {
            AddRule({ RuleType::FileNameEquals, L"History", 0, FilterCategory::BrowserHistory, true, L"Chrome history" });
            AddRule({ RuleType::FileNameEquals, L"History-journal", 0, FilterCategory::BrowserHistory, true, L"Chrome history journal" });
            AddRule({ RuleType::PathContains, L"\\places.sqlite", 0, FilterCategory::BrowserHistory, true, L"Firefox history" });
        }

        // System cache
        if ((static_cast<int>(category) & static_cast<int>(FilterCategory::SystemCache)) != 0) {
            AddRule({ RuleType::PathContains, L"\\INetCache\\", 0, FilterCategory::SystemCache, true, L"IE cache" });
            AddRule({ RuleType::PathContains, L"\\IconCache", 0, FilterCategory::SystemCache, true, L"Icon cache" });
            AddRule({ RuleType::PathContains, L"\\FontCache", 0, FilterCategory::SystemCache, true, L"Font cache" });
        }

        // Thumbnail cache
        if ((static_cast<int>(category) & static_cast<int>(FilterCategory::ThumbnailCache)) != 0) {
            AddRule({ RuleType::DirectoryNameEquals, L"thumbcache", 0, FilterCategory::ThumbnailCache, true, L"Thumbnail cache" });
            AddRule({ RuleType::FileNameEquals, L"thumbs.db", 0, FilterCategory::ThumbnailCache, true, L"Thumbs.db" });
            AddRule({ RuleType::PathContains, L"\\Explorer\\thumbcache", 0, FilterCategory::ThumbnailCache, true, L"Explorer thumbs" });
        }

        // Log files
        if ((static_cast<int>(category) & static_cast<int>(FilterCategory::LogFiles)) != 0) {
            AddRule({ RuleType::ExtensionEquals, L".log", 0, FilterCategory::LogFiles, true, L"Log file" });
            AddRule({ RuleType::ExtensionEquals, L".etl", 0, FilterCategory::LogFiles, true, L"ETL file" });
            AddRule({ RuleType::PathContains, L"\\Logs\\", 0, FilterCategory::LogFiles, true, L"Logs folder" });
        }

        // Crash dumps
        if ((static_cast<int>(category) & static_cast<int>(FilterCategory::CrashDumps)) != 0) {
            AddRule({ RuleType::ExtensionEquals, L".dmp", 0, FilterCategory::CrashDumps, true, L"Crash dump" });
            AddRule({ RuleType::ExtensionEquals, L".mdmp", 0, FilterCategory::CrashDumps, true, L"Mini dump" });
            AddRule({ RuleType::PathContains, L"\\CrashDumps\\", 0, FilterCategory::CrashDumps, true, L"Crash dumps folder" });
        }

        // Update cache
        if ((static_cast<int>(category) & static_cast<int>(FilterCategory::UpdateCache)) != 0) {
            AddRule({ RuleType::PathContains, L"\\Package Cache\\", 0, FilterCategory::UpdateCache, true, L"Package cache" });
            AddRule({ RuleType::PathContains, L"\\SoftwareDistribution\\", 0, FilterCategory::UpdateCache, true, L"Windows Update" });
        }

        // Package cache
        if ((static_cast<int>(category) & static_cast<int>(FilterCategory::PackageCache)) != 0) {
            AddRule({ RuleType::DirectoryNameEquals, L"node_modules", 0, FilterCategory::PackageCache, true, L"Node modules" });
            AddRule({ RuleType::DirectoryNameEquals, L"__pycache__", 0, FilterCategory::PackageCache, true, L"Python cache" });
            AddRule({ RuleType::PathContains, L"\\.nuget\\", 0, FilterCategory::PackageCache, true, L"NuGet cache" });
            AddRule({ RuleType::PathContains, L"\\.npm\\", 0, FilterCategory::PackageCache, true, L"NPM cache" });
        }
    }

    bool SanitizationFilter::MatchesRule(const FilterRule& rule, const std::wstring& path,
                                         bool isDirectory, uint64_t fileSize) const {
        std::wstring lowerPath = ToLower(path);
        std::wstring fileName = GetFileName(path);
        std::wstring lowerFileName = ToLower(fileName);
        std::wstring extension = GetExtension(path);

        switch (rule.type) {
            case RuleType::PathContains:
                return lowerPath.find(ToLower(rule.pattern)) != std::wstring::npos;

            case RuleType::PathEndsWith:
                return lowerPath.length() >= rule.pattern.length() &&
                       lowerPath.substr(lowerPath.length() - rule.pattern.length()) == ToLower(rule.pattern);

            case RuleType::PathStartsWith:
                return lowerPath.find(ToLower(rule.pattern)) == 0;

            case RuleType::ExtensionEquals:
                return extension == ToLower(rule.pattern);

            case RuleType::FileNameEquals:
                return lowerFileName == ToLower(rule.pattern);

            case RuleType::DirectoryNameEquals:
                if (isDirectory) {
                    return lowerFileName == ToLower(rule.pattern);
                } else {
                    return lowerPath.find(L"\\" + ToLower(rule.pattern) + L"\\") != std::wstring::npos;
                }

            case RuleType::FileSizeGreater:
                return !isDirectory && fileSize > rule.sizeThreshold;

            case RuleType::FileSizeLess:
                return !isDirectory && fileSize < rule.sizeThreshold;

            case RuleType::PathRegex:
                try {
                    std::wregex regex(rule.pattern, std::regex::icase);
                    return std::regex_search(path, regex);
                } catch (...) {
                    return false;
                }

            default:
                return false;
        }
    }

    bool SanitizationFilter::ShouldExclude(const std::wstring& path, bool isDirectory, uint64_t fileSize) const {
        std::wstring lowerPath = ToLower(path);
        std::wstring fileName = GetFileName(path);
        std::wstring lowerFileName = ToLower(fileName);
        std::wstring extension = GetExtension(path);

        // Check direct path exclusions
        for (const auto& excludedPath : m_excludedPaths) {
            if (lowerPath.find(excludedPath) != std::wstring::npos) {
                return true;
            }
            if (lowerFileName == excludedPath) {
                return true;
            }
        }

        // Check extension exclusions
        if (!extension.empty() && m_excludedExtensions.count(extension) > 0) {
            return true;
        }

        // Check directory exclusions
        for (const auto& excludedDir : m_excludedDirectories) {
            if (isDirectory && lowerFileName == excludedDir) {
                return true;
            }
            if (lowerPath.find(L"\\" + excludedDir + L"\\") != std::wstring::npos) {
                return true;
            }
        }

        // Check rules
        for (const auto& rule : m_rules) {
            if (rule.exclude && MatchesRule(rule, path, isDirectory, fileSize)) {
                return true;
            }
        }

        return false;
    }

    std::wstring SanitizationFilter::GetExclusionReason(const std::wstring& path) const {
        std::wstring lowerPath = ToLower(path);
        std::wstring fileName = GetFileName(path);
        std::wstring extension = GetExtension(path);

        // Check rules with descriptions
        for (const auto& rule : m_rules) {
            if (rule.exclude && MatchesRule(rule, path, false, 0)) {
                return rule.description;
            }
        }

        // Check extensions
        if (!extension.empty() && m_excludedExtensions.count(extension) > 0) {
            return L"Excluded extension: " + extension;
        }

        // Check directories
        for (const auto& dir : m_excludedDirectories) {
            if (lowerPath.find(L"\\" + dir + L"\\") != std::wstring::npos) {
                return L"Excluded directory: " + dir;
            }
        }

        return L"Unknown";
    }

    std::vector<std::wstring> SanitizationFilter::GetExcludedFiles(
        const std::wstring& rootPath,
        FilterProgress progress) {

        std::vector<std::wstring> excluded;
        m_stats = FilterStatistics();

        std::error_code ec;
        uint64_t processedBytes = 0;

        for (const auto& entry : std::filesystem::recursive_directory_iterator(
            rootPath, std::filesystem::directory_options::skip_permission_denied, ec)) {

            m_stats.totalFiles++;
            uint64_t fileSize = 0;
            
            try {
                if (entry.is_regular_file()) {
                    fileSize = entry.file_size();
                    m_stats.totalBytes += fileSize;
                }
            } catch (...) {}

            if (ShouldExclude(entry.path().wstring(), entry.is_directory(), fileSize)) {
                excluded.push_back(entry.path().wstring());
                m_stats.filteredFiles++;
                m_stats.filteredBytes += fileSize;
            }

            processedBytes += fileSize;

            if (progress && m_stats.totalFiles % 100 == 0) {
                int percent = 50; // Can't know total in advance
                progress(percent, entry.path().wstring(), processedBytes);
            }
        }

        LogFilter(L"Filter complete: " + std::to_wstring(m_stats.filteredFiles) + 
                  L" files excluded (" + FormatSize(m_stats.filteredBytes) + L")");

        return excluded;
    }

    // =========================================================================
    // SecureDeleter Implementation
    // =========================================================================

    SecureDeleter::SecureDeleter() = default;

    SecureDeleter::SecureDeleter(const SecureDeleteOptions& options) : m_options(options) {}

    SecureDeleter::~SecureDeleter() = default;

    int SecureDeleter::GetPassCount() const {
        switch (m_options.method) {
            case SecureDeleteMethod::Simple: return 1;
            case SecureDeleteMethod::DoD3Pass: return 3;
            case SecureDeleteMethod::DoD7Pass: return 7;
            case SecureDeleteMethod::Gutmann35Pass: return 35;
            case SecureDeleteMethod::Random1Pass: return 1;
            case SecureDeleteMethod::Random3Pass: return 3;
            default: return 1;
        }
    }

    void SecureDeleter::OverwritePass(HANDLE hFile, uint64_t fileSize, uint8_t pattern) {
        constexpr size_t BUFFER_SIZE = 64 * 1024; // 64 KB
        std::vector<uint8_t> buffer(BUFFER_SIZE, pattern);

        SetFilePointer(hFile, 0, nullptr, FILE_BEGIN);
        
        uint64_t remaining = fileSize;
        while (remaining > 0) {
            DWORD toWrite = static_cast<DWORD>(std::min(remaining, static_cast<uint64_t>(BUFFER_SIZE)));
            DWORD written = 0;
            WriteFile(hFile, buffer.data(), toWrite, &written, nullptr);
            remaining -= written;
        }

        FlushFileBuffers(hFile);
    }

    void SecureDeleter::OverwritePassRandom(HANDLE hFile, uint64_t fileSize) {
        constexpr size_t BUFFER_SIZE = 64 * 1024;
        std::vector<uint8_t> buffer(BUFFER_SIZE);

        SetFilePointer(hFile, 0, nullptr, FILE_BEGIN);
        
        uint64_t remaining = fileSize;
        while (remaining > 0) {
            // Generate random data
            NTSTATUS status = BCryptGenRandom(nullptr, buffer.data(), static_cast<ULONG>(buffer.size()),
                           BCRYPT_USE_SYSTEM_PREFERRED_RNG);
            if (!BCRYPT_SUCCESS(status)) {
                // Fallback: fill with pseudo-random data
                for (size_t i = 0; i < buffer.size(); ++i) {
                    buffer[i] = static_cast<uint8_t>(rand() & 0xFF);
                }
            }

            DWORD toWrite = static_cast<DWORD>(std::min(remaining, static_cast<uint64_t>(BUFFER_SIZE)));
            DWORD written = 0;
            WriteFile(hFile, buffer.data(), toWrite, &written, nullptr);
            remaining -= written;
        }

        FlushFileBuffers(hFile);
    }

    bool SecureDeleter::OverwriteFile(const std::wstring& path) {
        // Open file for writing
        HANDLE hFile = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                                   OPEN_EXISTING, FILE_FLAG_WRITE_THROUGH, nullptr);
        
        if (hFile == INVALID_HANDLE_VALUE) {
            return false;
        }

        // Get file size
        LARGE_INTEGER fileSize;
        if (!GetFileSizeEx(hFile, &fileSize)) {
            CloseHandle(hFile);
            return false;
        }

        uint64_t size = static_cast<uint64_t>(fileSize.QuadPart);

        // Perform overwrite passes based on method
        switch (m_options.method) {
            case SecureDeleteMethod::Simple:
                OverwritePass(hFile, size, 0x00);
                break;

            case SecureDeleteMethod::DoD3Pass:
                OverwritePass(hFile, size, 0x00);
                OverwritePass(hFile, size, 0xFF);
                OverwritePassRandom(hFile, size);
                break;

            case SecureDeleteMethod::DoD7Pass:
                OverwritePass(hFile, size, 0x00);
                OverwritePass(hFile, size, 0xFF);
                OverwritePassRandom(hFile, size);
                OverwritePass(hFile, size, 0x00);
                OverwritePass(hFile, size, 0xFF);
                OverwritePassRandom(hFile, size);
                OverwritePassRandom(hFile, size);
                break;

            case SecureDeleteMethod::Random1Pass:
                OverwritePassRandom(hFile, size);
                break;

            case SecureDeleteMethod::Random3Pass:
                OverwritePassRandom(hFile, size);
                OverwritePassRandom(hFile, size);
                OverwritePassRandom(hFile, size);
                break;

            case SecureDeleteMethod::Gutmann35Pass:
                // Gutmann 35-pass (simplified)
                for (int i = 0; i < 4; i++) OverwritePassRandom(hFile, size);
                OverwritePass(hFile, size, 0x55);
                OverwritePass(hFile, size, 0xAA);
                for (int p = 0; p < 27; p++) {
                    uint8_t pattern = static_cast<uint8_t>((p * 37) % 256);
                    OverwritePass(hFile, size, pattern);
                }
                for (int i = 0; i < 4; i++) OverwritePassRandom(hFile, size);
                break;
        }

        CloseHandle(hFile);
        return true;
    }

    bool SecureDeleter::DeleteFile(const std::wstring& filePath) {
        LogFilter(L"Secure deleting file: " + filePath, L"Debug");

        // Overwrite file contents
        if (!OverwriteFile(filePath)) {
            LogFilter(L"Failed to overwrite file: " + filePath, L"Warn");
            // Continue to try deletion anyway
        }

        // Delete the file
        if (!DeleteFileW(filePath.c_str())) {
            LogFilter(L"Failed to delete file: " + filePath, L"Error");
            return false;
        }

        return true;
    }

    SecureDeleteResult SecureDeleter::DeleteDirectory(
        const std::wstring& directoryPath,
        FilterProgress progress) {

        SecureDeleteResult result;
        m_cancelled = false;

        LogFilter(L"Secure deleting directory: " + directoryPath);

        // Collect all files first
        std::vector<std::wstring> files;
        std::vector<std::wstring> directories;

        std::error_code ec;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(
            directoryPath, std::filesystem::directory_options::skip_permission_denied, ec)) {
            
            if (m_cancelled) {
                result.errorMessage = L"Operation cancelled";
                return result;
            }

            if (entry.is_regular_file()) {
                files.push_back(entry.path().wstring());
            } else if (entry.is_directory()) {
                directories.push_back(entry.path().wstring());
            }
        }

        // Delete files first (with overwrite)
        for (size_t i = 0; i < files.size() && !m_cancelled; i++) {
            if (progress) {
                int percent = static_cast<int>((i * 100) / files.size());
                progress(percent, files[i], result.bytesOverwritten);
            }

            try {
                uint64_t fileSize = std::filesystem::file_size(files[i]);
                if (DeleteFile(files[i])) {
                    result.filesDeleted++;
                    result.bytesOverwritten += fileSize;
                } else {
                    result.failedPaths.push_back(files[i]);
                }
            } catch (...) {
                result.failedPaths.push_back(files[i]);
            }
        }

        // Delete directories (from deepest first)
        if (m_options.deleteEmptyDirectories) {
            std::sort(directories.begin(), directories.end(),
                [](const std::wstring& a, const std::wstring& b) {
                    return a.length() > b.length();
                });

            for (const auto& dir : directories) {
                if (RemoveDirectoryW(dir.c_str())) {
                    result.directoriesDeleted++;
                }
            }

            // Finally, remove the root directory
            RemoveDirectoryW(directoryPath.c_str());
        }

        result.success = result.failedPaths.empty();
        
        LogFilter(L"Secure delete complete: " + std::to_wstring(result.filesDeleted) + 
                  L" files, " + FormatSize(result.bytesOverwritten) + L" overwritten");

        return result;
    }

    bool SecureDeleter::DeleteArchive(const std::wstring& archivePath) {
        LogFilter(L"Secure deleting archive: " + archivePath);
        return DeleteFile(archivePath);
    }

    // =========================================================================
    // BrowserPaths Implementation
    // =========================================================================

    BrowserPaths::BrowserInfo BrowserPaths::GetChromePaths(const std::wstring& profilePath) {
        BrowserInfo info;
        info.name = L"Chrome";
        
        std::wstring base = profilePath + L"\\AppData\\Local\\Google\\Chrome\\User Data\\Default";
        info.cachePath = base + L"\\Cache";
        info.cookiesPath = base + L"\\Cookies";
        info.historyPath = base + L"\\History";
        info.passwordsPath = base + L"\\Login Data";
        info.sessionPath = base + L"\\Sessions";
        
        return info;
    }

    BrowserPaths::BrowserInfo BrowserPaths::GetEdgePaths(const std::wstring& profilePath) {
        BrowserInfo info;
        info.name = L"Edge";
        
        std::wstring base = profilePath + L"\\AppData\\Local\\Microsoft\\Edge\\User Data\\Default";
        info.cachePath = base + L"\\Cache";
        info.cookiesPath = base + L"\\Cookies";
        info.historyPath = base + L"\\History";
        info.passwordsPath = base + L"\\Login Data";
        info.sessionPath = base + L"\\Sessions";
        
        return info;
    }

    BrowserPaths::BrowserInfo BrowserPaths::GetFirefoxPaths(const std::wstring& profilePath) {
        BrowserInfo info;
        info.name = L"Firefox";
        
        std::wstring base = profilePath + L"\\AppData\\Roaming\\Mozilla\\Firefox\\Profiles";
        info.cachePath = profilePath + L"\\AppData\\Local\\Mozilla\\Firefox\\Profiles";
        info.cookiesPath = base; // cookies.sqlite in profile folder
        info.historyPath = base; // places.sqlite in profile folder
        info.passwordsPath = base; // logins.json in profile folder
        
        return info;
    }

    std::vector<BrowserPaths::BrowserInfo> BrowserPaths::GetInstalledBrowsers(const std::wstring& profilePath) {
        std::vector<BrowserInfo> browsers;

        auto checkAndAdd = [&browsers](BrowserInfo info) {
            if (std::filesystem::exists(info.cachePath) || 
                std::filesystem::exists(info.cookiesPath)) {
                browsers.push_back(std::move(info));
            }
        };

        checkAndAdd(GetChromePaths(profilePath));
        checkAndAdd(GetEdgePaths(profilePath));
        checkAndAdd(GetFirefoxPaths(profilePath));

        return browsers;
    }

    std::vector<std::wstring> BrowserPaths::GetAllCachePaths(const std::wstring& profilePath) {
        std::vector<std::wstring> paths;
        auto browsers = GetInstalledBrowsers(profilePath);
        for (const auto& browser : browsers) {
            if (!browser.cachePath.empty()) {
                paths.push_back(browser.cachePath);
            }
        }
        return paths;
    }

    std::vector<std::wstring> BrowserPaths::GetAllCookiePaths(const std::wstring& profilePath) {
        std::vector<std::wstring> paths;
        auto browsers = GetInstalledBrowsers(profilePath);
        for (const auto& browser : browsers) {
            if (!browser.cookiesPath.empty()) {
                paths.push_back(browser.cookiesPath);
            }
        }
        return paths;
    }

    // =========================================================================
    // Convenience Functions
    // =========================================================================

    std::vector<std::wstring> QuickFilterProfile(
        const std::wstring& profilePath,
        FilterCategory categories) {

        SanitizationFilter filter;
        filter.EnableCategories(categories);
        return filter.GetExcludedFiles(profilePath, nullptr);
    }

    uint64_t CalculateFilterSavings(
        const std::wstring& profilePath,
        FilterCategory categories) {

        SanitizationFilter filter;
        filter.EnableCategories(categories);
        filter.GetExcludedFiles(profilePath, nullptr);
        return filter.GetStatistics().filteredBytes;
    }

} // namespace Privacy
} // namespace MigrationTool

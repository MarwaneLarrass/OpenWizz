// ============================================================================
// ProfileManager.cpp - User Profile Migration Manager
// OpenWizz Profile Migration Tool
// ============================================================================

#include "../header/ProfileManager.hpp"
#include "../header/Common.hpp"
#include "../header/ErrorHandling.hpp"
#include "../header/VssHelper.hpp"
#include "../header/RegistryEngine.hpp"
#include "../header/RegistryExporter.hpp"
#include "../header/FileSystemCopier.hpp"
#include "../header/AsyncFileOperations.hpp"
#include "../header/WifiExporter.hpp"
#include "../header/Compression.hpp"
#include "../header/Logging.hpp"
#include "../header/UserAccountManager.hpp"
#include "../header/UserManifest.hpp"
#include "../header/SmartFilter.hpp"
#include "../header/MigrationReportGenerator.hpp"

#include <memory>
#include <fstream>
#include <format>
#include <array>
#include <future>   // PHASE 1: For parallel folder restore
#include <atomic>   // PHASE 1: For atomic counters
#include <mutex>    // PHASE 1: For thread-safe progress reporting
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
    /// Checks if user account exists using NetUserGetInfo (reliable method)
    /// </summary>
    static bool CheckUserExistsNetApi(const std::wstring& username) {
        if (username.empty()) return false;
        
        USER_INFO_0* pUserInfo = nullptr;
        NET_API_STATUS status = NetUserGetInfo(
            nullptr,                    // Local computer
            username.c_str(),
            0,                         // Level 0 = just check existence
            reinterpret_cast<LPBYTE*>(&pUserInfo)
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
    static void CopyNtuserDat(const std::wstring& sourcePath, const std::wstring& destPath, VssHelper* vss) {
        std::wstring actualSource = sourcePath;
        
        // If VSS is available, use snapshot path to access locked file
        if (vss && vss->IsSnapshotActive()) {
            actualSource = vss->ConvertToSnapshotPath(sourcePath);
            OwLog::Debug(L"Using VSS snapshot for NTUSER.DAT: " + actualSource, L"ProfileManager");
        }
        
        try {
            // Ensure destination directory exists
            std::filesystem::path destDir = std::filesystem::path(destPath).parent_path();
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

    /// <summary>
    /// Restores a single folder during import (S1141 - extracted)
    /// </summary>
    struct RestoreFolderResult {
        uint64_t filesRestored = 0;
        uint64_t bytesRestored = 0;
        uint64_t filesFailed = 0;
        bool success = true;
    };

    static RestoreFolderResult RestoreFolder(
        const std::wstring& folderName,
        const std::filesystem::path& filesDir,
        const std::filesystem::path& profilePath,
        bool overwriteExisting)
    {
        RestoreFolderResult result;
        
        try {
            std::filesystem::path srcPath = filesDir / folderName;
            std::filesystem::path destFolder = profilePath / folderName;
            
            std::filesystem::create_directories(destFolder);
            
            // Count files before copy
            uint64_t folderFiles = IntegrityVerifier::CountFiles(srcPath.wstring());
            
            std::filesystem::copy(srcPath, destFolder,
                std::filesystem::copy_options::recursive |
                (overwriteExisting ? 
                    std::filesystem::copy_options::overwrite_existing :
                    std::filesystem::copy_options::skip_existing));
            
            // Verify copy
            uint64_t destFiles = IntegrityVerifier::CountFiles(destFolder.wstring());
            uint64_t destSize = IntegrityVerifier::GetDirectorySize(destFolder.wstring());
            
            if (destFiles < folderFiles) {
                OwLog::Warn(std::format(L"{}: {} files missing", 
                    folderName, folderFiles - destFiles), L"Import");
                result.filesFailed = folderFiles - destFiles;
            }
            
            result.filesRestored = destFiles;
            result.bytesRestored = destSize;
            
            OwLog::Success(std::format(L"Restored: {} ({} files)", 
                folderName, destFiles), L"Import");
        }
        catch (const std::filesystem::filesystem_error& ex) {
            result.success = false;
            std::string what = ex.what();
            OwLog::Warn(std::format(L"Failed: {} - {}", 
                folderName, std::wstring(what.begin(), what.end())), L"Import");
        }
        
        return result;
    }

    // ========================================================================
    // ProfileManager Implementation
    // ========================================================================

    ProfileManager::ProfileManager() : m_progressCallback(nullptr) {}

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
            DWORD pathLen = static_cast<DWORD>(profilePath.size() * sizeof(wchar_t));
            DWORD pathType = 0;

            if (RegQueryValueExW(hSubKey.Get(), L"ProfileImagePath", nullptr, &pathType,
                reinterpret_cast<BYTE*>(profilePath.data()), &pathLen) != ERROR_SUCCESS) {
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
        std::wstring stagingDir = std::format(L"C:\\Windows\\Temp\\OpenWizz_{}_{}", 
            username, tickCount);

        // RAII cleanup guard (S3624 - delete copy operations)
        struct CleanupGuard {
            std::wstring path;
            explicit CleanupGuard(std::wstring p) : path(std::move(p)) {}
            ~CleanupGuard() { SafeCleanup(path); }
            CleanupGuard(const CleanupGuard&) = delete;
            CleanupGuard& operator=(const CleanupGuard&) = delete;
            CleanupGuard(CleanupGuard&&) = default;
            CleanupGuard& operator=(CleanupGuard&&) = default;
        };
        CleanupGuard guard{stagingDir};

        try {
            SafeCleanup(stagingDir);
            std::filesystem::create_directories(stagingDir);
            std::filesystem::create_directories(stagingDir + L"\\Files");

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
            if (auto manifestResult = UserManifestManager::WriteManifestINI(manifest, stagingDir); !manifestResult.success) {
                OwLog::Warn(L"Could not write INI manifest: " + manifestResult.error.message, L"Export");
            }
            
            // Also write XML format
            UserManifestManager::WriteManifestXML(manifest, stagingDir);
            
            OwLog::Success(std::format(L"User manifest saved (Username: {}, Admin: {})",
                manifest.username, manifest.isAdmin ? L"Yes" : L"No"), L"Export");

            // ================================================================
            // WiFi profiles
            // ================================================================
            ReportProgress(15, L"Exporting WiFi profiles...");
            
            WifiExportOptions wifiOpts;
            wifiOpts.includeKeysClear = true;
            wifiOpts.dryRun = false;
            
            WifiExporter wifiExporter;
            auto wifiRes = wifiExporter.ExportAllProfiles(stagingDir + L"\\WiFi", wifiOpts);
            manifest.hasWifiProfiles = wifiRes.success && !wifiRes.exportedFiles.empty();
            manifest.integrity.wifiProfileCount = wifiRes.exportedFiles.size();
            
            if (wifiRes.success) {
                OwLog::Success(std::format(L"WiFi: {} profiles exported",
                    wifiRes.exportedFiles.size()), L"Export");
            }

            // ================================================================
            // Copy user files with tracking
            // ================================================================
            ReportProgress(15, L"Copying user files...");

            AsyncFileOperations asyncCopier;
            asyncCopier.SetProgressCallback([this](const FileOperationProgress& prog) {
                int mappedPercent = 15 + static_cast<int>(prog.overallPercent * 0.50);
                std::wstring status = std::format(L"Copying: {}", prog.currentFile);
                if (prog.speedMBps > 0.1) {
                    status = std::format(L"Copying: {} ({:.1f} MB/s)", 
                        prog.currentFile, prog.speedMBps);
                }
                ReportProgress(mappedPercent, status);
            });

            AsyncCopyOptions copyOpts;
            copyOpts.threadCount = 4;
            copyOpts.verifyChecksums = true;
            copyOpts.preserveTimestamps = true;
            copyOpts.bufferSize = 4 * 1024 * 1024;
            copyOpts.maxRetries = 3;
            
            // Full copy mode: disable all exclusions
            if (options.fullCopy) {
                copyOpts.excludePatterns = {};
                copyOpts.excludeExtensions = {};
                OwLog::Info(L"Full copy mode enabled - no exclusions", L"Export");
            } else {
                copyOpts.excludePatterns = {
                    L"\\Temp\\", L"\\INetCache\\", L"\\Cache\\", 
                    L"\\CrashDumps\\", L"\\thumbcache"
                };
                copyOpts.excludeExtensions = {
                    L".tmp", L".temp", L".log", L".dmp", L".etl"
                };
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
                std::wstring dst = stagingDir + L"\\Files\\" + folder;
                
                if (std::filesystem::exists(src)) {
                    auto result = asyncCopier.CopyDirectoryAsync(src, dst, copyOpts);
                    totalFilesCopied += result.filesProcessed;
                    totalBytesCopied += result.bytesProcessed;
                    
                    if (result.filesFailed > 0) {
                        OwLog::Warn(std::format(L"Some files failed in {}: {}",
                            folder, result.filesFailed), L"Export");
                    }
                }
            }

            OwLog::Success(std::format(L"Files copied: {} ({})",
                totalFilesCopied, FormatBytes(totalBytesCopied)), L"Export");

            // ================================================================
            // CRITICAL: Calculate integrity BEFORE compression
            // ================================================================
            ReportProgress(66, L"Calculating integrity checksums...");
            
            manifest = UserManifestManager::CreateFromUserWithIntegrity(
                username, stagingDir, exportSettings);
            
            // Restore manifest fields that CreateFromUserWithIntegrity doesn't set
            manifest.hasWifiProfiles = wifiRes.success && !wifiRes.exportedFiles.empty();
            manifest.integrity.wifiProfileCount = wifiRes.exportedFiles.size();
            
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
            
            UserManifestManager::WriteManifestINI(manifest, stagingDir);
            UserManifestManager::WriteManifestXML(manifest, stagingDir);
            UserManifestManager::WriteIntegrityData(manifest.integrity, stagingDir);
            
            OwLog::Success(L"Manifest written with integrity data", L"Export");

            // ================================================================
            // Registry export
            // ================================================================
            if (options.includeRegistry) {
                ReportProgress(70, L"Exporting registry...");
                
                std::filesystem::create_directories(stagingDir + L"\\Registry");
                RegistryExporter::ExportHKCU(username, stagingDir + L"\\Registry");
                RegistryExporter::ExportUsrClassDat(profilePath, stagingDir + L"\\Registry");
                RegistryExporter::ExportEnvironmentVariables(stagingDir + L"\\Registry\\Environment.xml");
                RegistryExporter::ExportFileAssociations(stagingDir + L"\\Registry\\FileAssociations.reg");
                RegistryExporter::ExportNetworkDrives(stagingDir + L"\\Registry\\NetworkDrives.xml");
                RegistryExporter::ExportPrinters(stagingDir + L"\\Registry\\Printers.xml");

                std::wstring ntuserSrc = profilePath + L"\\NTUSER.DAT";
                std::wstring ntuserDst = stagingDir + L"\\Registry\\NTUSER.DAT";

                if (std::filesystem::exists(ntuserSrc)) {
                    CopyNtuserDat(ntuserSrc, ntuserDst, vss);  // S1141 - extracted
                }
                OwLog::Success(L"Registry export complete", L"Export");
            }

            // ================================================================
            // Compression
            // ================================================================
            if (options.compressOutput) {
                ReportProgress(80, L"Creating archive...");

                std::vector<std::wstring> items;
                for (const auto& entry : std::filesystem::directory_iterator(stagingDir)) {
                    items.push_back(entry.path().wstring());
                }

                CompressionOptions zipOpts;
                zipOpts.format = options.password.empty() ? OwCompressionFormat::Zip : OwCompressionFormat::SevenZip;
                zipOpts.level = 6;
                zipOpts.solidArchive = false;
                zipOpts.verbose = true;
                zipOpts.password = options.password;

                std::filesystem::create_directories(destinationPath);
                
                std::wstring archivePath = destinationPath;
                if (!archivePath.empty() && archivePath.back() != L'\\') {
                    archivePath += L'\\';
                }
                
                std::wstring ext = options.password.empty() ? L".wizz.zip" : L".wizz.7z";
                archivePath += username + ext;

                ReportProgress(85, L"Compressing...");

                auto zipRes = CreateArchive(items, archivePath, zipOpts);
                
                if (!zipRes.success) {
                    return { false, ErrorHandling::MakeError(
                        OwErrorCode::COMPRESSION_FAILED, zipRes.message, L"Export") };
                }

                // Store compressed size in manifest (for reference)
                manifest.integrity.totalCompressedSize = zipRes.outputBytes;

                OwLog::Success(std::format(L"Archive: {} ({} MB)",
                    archivePath, zipRes.outputBytes / 1024 / 1024), L"Export");
                
                double ratio = zipRes.inputBytes > 0 
                    ? (1.0 - static_cast<double>(zipRes.outputBytes) / static_cast<double>(zipRes.inputBytes)) * 100.0 : 0.0;
                
                ReportProgress(99, std::format(L"Complete ({}% compressed)",
                    static_cast<int>(ratio)));
            }

            ReportProgress(100, std::format(L"Export complete - {} files, {} MB",
                manifest.integrity.totalFileCount,
                manifest.integrity.totalUncompressedSize / 1024 / 1024));
            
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
            CleanupGuard(CleanupGuard&&) = default;
            CleanupGuard& operator=(CleanupGuard&&) = default;
        };
        CleanupGuard guard{extractDir};

        try {
            std::filesystem::create_directories(extractDir);
            
            ReportProgress(5, L"Extracting archive...");
            
            CompressionOptions extractOpts;
            extractOpts.verbose = true;
            
            if (auto extractRes = ExtractArchive(archivePath, extractDir, extractOpts); !extractRes.success) {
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
                L"Created by OpenWizz profile import"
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

            // Wait for profile initialization
            ReportProgress(25, L"Waiting for profile...");
            Sleep(2000);

            // ================================================================
            // STEP 3: Get/Create profile directory
            // ================================================================
            std::wstring profilePath = userResult.profilePath;
            if (profilePath.empty()) {
                profilePath = GetOrCreateProfilePath(targetUser);
            }
            
            if (profilePath.empty() || !std::filesystem::exists(profilePath)) {
                profilePath = L"C:\\Users\\" + targetUser;
                std::filesystem::create_directories(profilePath);
            }
            
            OwLog::Success(L"Profile path: " + profilePath, L"Import");

            // ================================================================
            // STEP 4: Copy files with tracking
            // ================================================================
            ReportProgress(30, L"Restoring files...");
            
            std::wstring filesDir = extractDir + L"\\Files";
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
                
                int currentFolder = 0;
                const auto totalFolders = static_cast<int>(folders.size());  // S5827
                
                // PHASE 1 OPTIMIZATION: Parallel folder restore
                // Folders are independent, can be restored concurrently
                // Use std::async for simple parallelism (2-3x speedup)
                
                if (totalFolders > 1 && totalFolders <= 8) {
                    // Parallel restore for 2-8 folders (typical profile)
                    OwLog::Info(std::format(L"Parallel restore: {} folders", totalFolders), L"Import");
                    
                    std::vector<std::future<RestoreFolderResult>> futures;
                    std::mutex progressMutex;
                    std::atomic<int> completedFolders{0};
                    
                    for (const auto& folderName : folders) {
                        // S5019/S3608: Explicit captures for thread safety
                        futures.push_back(std::async(std::launch::async, 
                            [&filesDir, &profilePath, &options, &progressMutex, &completedFolders, &totalFolders, this, folderName]() {
                            auto result = RestoreFolder(folderName, filesDir, profilePath, options.overwriteExisting);
                            
                            // Update progress atomically
                            const int completed = completedFolders.fetch_add(1, std::memory_order_relaxed) + 1;
                            const auto progressPercent = 30 + (completed * 30 / totalFolders);
                            
                            {
                                std::lock_guard<std::mutex> lock(progressMutex);
                                ReportProgress(progressPercent, std::format(L"Restored {}...", folderName));
                            }
                            
                            return result;
                        }));
                    }
                    
                    // Collect results
                    for (auto& future : futures) {
                        try {
                            auto folderResult = future.get();
                            filesRestored += folderResult.filesRestored;
                            bytesRestored += folderResult.bytesRestored;
                            filesFailed += folderResult.filesFailed;
                            
                            if (!folderResult.success) {
                                importResult.failedFiles.push_back(L"<folder>");
                            }
                        }
                        catch (const std::exception& ex) {
                            OwLog::Error(std::format(L"Parallel restore error: {}", 
                                std::wstring(ex.what(), ex.what() + strlen(ex.what()))), L"Import");
                            filesFailed++;
                        }
                    }
                }
                else {
                    // Sequential restore for single folder or many folders (>8)
                    // Many folders (>8) = sequential to avoid too much parallelism
                    if (totalFolders > 8) {
                        OwLog::Info(std::format(L"Sequential restore: {} folders (too many for parallel)", totalFolders), L"Import");
                    }
                    
                    for (const auto& folderName : folders) {
                        currentFolder++;
                        const auto progressPercent = 30 + (currentFolder * 30 / std::max(totalFolders, 1));  // S5827
                        
                        ReportProgress(progressPercent, std::format(L"Restoring {}...", folderName));

                        auto folderResult = RestoreFolder(folderName, filesDir, profilePath, options.overwriteExisting);
                        
                        filesRestored += folderResult.filesRestored;
                        bytesRestored += folderResult.bytesRestored;
                        filesFailed += folderResult.filesFailed;
                        
                        if (!folderResult.success) {
                            importResult.failedFiles.push_back(folderName);
                        }
                    }
                }
            }

            importResult.bytesRestored = bytesRestored;
            importResult.filesRestored = filesRestored;
            importResult.filesFailed = filesFailed;
            
            OwLog::Success(std::format(L"Files restored: {} ({} MB)",
                filesRestored, bytesRestored / 1024 / 1024), L"Import");

            ReportProgress(60, L"Files restored");

            // ================================================================
            // STEP 5: INTEGRITY VERIFICATION (CRITICAL)
            // ================================================================
            ReportProgress(65, L"Verifying integrity...");
            
            if (manifest.integrity.totalUncompressedSize > 0) {
                auto verifyResult = UserManifestManager::ValidateIntegrity(
                    manifest, profilePath, importResult);
                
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
                targetUser, profilePath, aclOptions); !aclResult.success) {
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
            if (UserAccountManager::VerifyProfileAccess(targetUser, profilePath)) {
                OwLog::Success(L"Profile access verified", L"Import");
            }

            // ================================================================
            // STEP 9: GENERATE MIGRATION REPORT (NEW)
            // ================================================================
            ReportProgress(98, L"Generating migration report...");
            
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
                manifest, importResult, profilePath);
            
            // Write report to user's Desktop
            if (auto reportResult = MigrationReportGenerator::WriteReportToDesktop(report, profilePath); 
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
            OwLog::Info(L"Profile: " + profilePath, L"Import");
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
            
            importResult.success = true;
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
                                                 UserManifest& manifest) const {
        WifiExportOptions wifiOpts;
        wifiOpts.includeKeysClear = true;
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

} // namespace MigrationTool
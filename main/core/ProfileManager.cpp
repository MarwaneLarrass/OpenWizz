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

    static void SafeCleanup(const std::wstring& path) noexcept {
        if (path.empty() || !std::filesystem::exists(path)) return;
        try {
            std::filesystem::remove_all(path);
        } catch (...) {
            OwLog::Warn(L"Failed to cleanup: " + path, L"ProfileManager");
        }
    }

    static bool IsPathSafe(const std::wstring& path) {
        return path.find(L"..") == std::wstring::npos && path.length() <= MAX_PATH;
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
            default: return L"Unknown error (code: " + std::to_wstring(status) + L")";
        }
    }

    // ========================================================================
    // ProfileManager Implementation
    // ========================================================================

    ProfileManager::ProfileManager() : m_progressCallback(nullptr) {}

    void ProfileManager::SetProgressCallback(ProgressCallback callback) {
        m_progressCallback = callback;
    }

    void ProfileManager::ReportProgress(int percent, const std::wstring& status) {
        if (m_progressCallback) {
            m_progressCallback(status, percent);
        }
        OwLog::Info(L"[" + std::to_wstring(percent) + L"%] " + status, L"ProfileManager");
    }

    std::wstring ProfileManager::GetProfilePath(const std::wstring& username) {
        ScopedRegistryKey hKey;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList",
            0, KEY_READ, hKey.GetAddress()) != ERROR_SUCCESS) {
            OwLog::Error(L"Failed to open ProfileList registry", L"ProfileManager");
            return L"";
        }

        DWORD index = 0;
        wchar_t subkeyName[256];
        DWORD subkeyNameLen;

        OwLog::Debug(L"Searching for profile: " + username, L"ProfileManager");

        while (true) {
            subkeyNameLen = _countof(subkeyName);
            if (RegEnumKeyExW(hKey.Get(), index++, subkeyName, &subkeyNameLen,
                nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;

            // Only check user SIDs (S-1-5-21-...)
            if (wcsncmp(subkeyName, L"S-1-5-21-", 9) != 0) continue;

            ScopedRegistryKey hSubKey;
            if (RegOpenKeyExW(hKey.Get(), subkeyName, 0, KEY_READ, 
                hSubKey.GetAddress()) != ERROR_SUCCESS) continue;

            wchar_t profilePath[MAX_PATH] = {0};
            DWORD pathLen = sizeof(profilePath);
            DWORD pathType = 0;

            if (RegQueryValueExW(hSubKey.Get(), L"ProfileImagePath", nullptr, &pathType,
                reinterpret_cast<LPBYTE>(profilePath), &pathLen) != ERROR_SUCCESS) {
                continue;
            }

            // Handle both REG_SZ and REG_EXPAND_SZ
            std::wstring pathStr;
            if (pathType == REG_EXPAND_SZ) {
                // Expand environment variables
                wchar_t expandedPath[MAX_PATH] = {0};
                DWORD expandResult = ExpandEnvironmentStringsW(profilePath, expandedPath, MAX_PATH);
                if (expandResult > 0 && expandResult <= MAX_PATH) {
                    pathStr = expandedPath;
                } else {
                    pathStr = profilePath;
                }
            } else if (pathType == REG_SZ) {
                pathStr = profilePath;
            } else {
                continue;
            }

            // Extract username from path
            size_t lastSlash = pathStr.find_last_of(L"\\/");
            if (lastSlash != std::wstring::npos && lastSlash + 1 < pathStr.length()) {
                std::wstring regUsername = pathStr.substr(lastSlash + 1);
                
                OwLog::Debug(L"Checking SID " + std::wstring(subkeyName) + 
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
        ProgressCallback progress)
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
        auto validateResult = UserManifestManager::ValidateManifest(manifest);
        if (!validateResult.success) {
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
        
        OwLog::Info(L"User manifest created - Admin: " + 
            std::wstring(manifest.isAdmin ? L"Yes" : L"No") + 
            L", Groups: " + std::to_wstring(manifest.groups.size()), L"Export");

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
        std::wstring stagingDir = L"C:\\Windows\\Temp\\OpenWizz_" + username + L"_" + 
            std::to_wstring(tickCount);

        // RAII cleanup guard
        struct CleanupGuard {
            std::wstring path;
            ~CleanupGuard() { SafeCleanup(path); }
        } guard{stagingDir};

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
            auto manifestResult = UserManifestManager::WriteManifestINI(manifest, stagingDir);
            if (!manifestResult.success) {
                OwLog::Warn(L"Could not write INI manifest: " + manifestResult.error.message, L"Export");
            }
            
            // Also write XML format
            UserManifestManager::WriteManifestXML(manifest, stagingDir);
            
            OwLog::Success(L"User manifest saved (Username: " + manifest.username + 
                L", Admin: " + (manifest.isAdmin ? L"Yes" : L"No") + L")", L"Export");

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
                OwLog::Success(L"WiFi: " + std::to_wstring(wifiRes.exportedFiles.size()) + 
                    L" profiles exported", L"Export");
            }

            // ================================================================
            // Copy user files with tracking
            // ================================================================
            ReportProgress(15, L"Copying user files...");

            AsyncFileOperations asyncCopier;
            asyncCopier.SetProgressCallback([this](const FileOperationProgress& prog) {
                int mappedPercent = 15 + static_cast<int>(prog.overallPercent * 0.50);
                std::wstringstream status;
                status << L"Copying: " << prog.currentFile;
                if (prog.speedMBps > 0.1) {
                    status << L" (" << std::fixed << std::setprecision(1) 
                           << prog.speedMBps << L" MB/s)";
                }
                ReportProgress(mappedPercent, status.str());
            });

            AsyncCopyOptions copyOpts;
            copyOpts.threadCount = 4;
            copyOpts.verifyChecksums = true;
            copyOpts.preserveTimestamps = true;
            copyOpts.bufferSize = 4 * 1024 * 1024;
            copyOpts.maxRetries = 3;
            copyOpts.excludePatterns = {
                L"\\Temp\\", L"\\INetCache\\", L"\\Cache\\", 
                L"\\CrashDumps\\", L"\\thumbcache"
            };
            copyOpts.excludeExtensions = {
                L".tmp", L".temp", L".log", L".dmp", L".etl"
            };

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
                        OwLog::Warn(L"Some files failed in " + folder + 
                            L": " + std::to_wstring(result.filesFailed), L"Export");
                    }
                }
            }

            OwLog::Success(L"Files copied: " + std::to_wstring(totalFilesCopied) + 
                L" (" + FormatBytes(totalBytesCopied) + L")", L"Export");

            // ================================================================
            // CRITICAL: Calculate integrity BEFORE compression
            // ================================================================
            ReportProgress(66, L"Calculating integrity checksums...");
            
            manifest = UserManifestManager::CreateFromUserWithIntegrity(
                username, stagingDir, exportSettings);
            
            // Restore manifest fields that CreateFromUserWithIntegrity doesn't set
            manifest.hasWifiProfiles = wifiRes.success && !wifiRes.exportedFiles.empty();
            manifest.integrity.wifiProfileCount = wifiRes.exportedFiles.size();
            
            OwLog::Success(L"Integrity calculated: " + 
                std::to_wstring(manifest.integrity.totalFileCount) + L" files, " +
                std::to_wstring(manifest.integrity.totalUncompressedSize / 1024 / 1024) + L" MB",
                L"Export");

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
                    if (vss && vss->IsSnapshotActive()) {
                        try {
                            std::wstring vssPath = vss->ConvertToSnapshotPath(ntuserSrc);
                            std::filesystem::copy(vssPath, ntuserDst,
                                std::filesystem::copy_options::overwrite_existing);
                            OwLog::Success(L"NTUSER.DAT exported via VSS", L"Export");
                        } catch (...) {
                            try {
                                std::filesystem::copy(ntuserSrc, ntuserDst,
                                    std::filesystem::copy_options::overwrite_existing);
                            } catch (...) {
                                OwLog::Warn(L"NTUSER.DAT locked", L"Export");
                            }
                        }
                    }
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

                OwLog::Success(L"Archive: " + archivePath + L" (" + 
                    std::to_wstring(zipRes.outputBytes / 1024 / 1024) + L" MB)", L"Export");
                
                double ratio = zipRes.inputBytes > 0 
                    ? (1.0 - static_cast<double>(zipRes.outputBytes) / zipRes.inputBytes) * 100 : 0;
                
                ReportProgress(99, L"Complete (" + 
                    std::to_wstring(static_cast<int>(ratio)) + L"% compressed)");
            }

            ReportProgress(100, L"Export complete - " + 
                std::to_wstring(manifest.integrity.totalFileCount) + L" files, " +
                std::to_wstring(manifest.integrity.totalUncompressedSize / 1024 / 1024) + L" MB");
            
            return { true, {} };
        }
        catch (const std::exception& e) {
            std::string what = e.what();
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                std::wstring(what.begin(), what.end()), L"ProfileManager") };
        }
    }

    OwResult ProfileManager::ImportProfile(
        const std::wstring& archivePath,
        const std::wstring& targetUser,
        const ImportOptions& options,
        ProgressCallback progress)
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
        std::wstring extractDir = L"C:\\Windows\\Temp\\OpenWizz_Import_" + std::to_wstring(tickCount);

        struct CleanupGuard {
            std::wstring path;
            ~CleanupGuard() { SafeCleanup(path); }
        } guard{extractDir};

        try {
            std::filesystem::create_directories(extractDir);
            
            ReportProgress(5, L"Extracting archive...");
            
            CompressionOptions extractOpts;
            extractOpts.verbose = true;
            
            auto extractRes = ExtractArchive(archivePath, extractDir, extractOpts);
            
            if (!extractRes.success) {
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
            std::wstring integrityPath = extractDir + L"\\" + UserManifestManager::INTEGRITY_FILENAME;
            if (std::filesystem::exists(integrityPath)) {
                UserManifestManager::ReadIntegrityData(integrityPath, manifest.integrity);
                OwLog::Info(L"Integrity data loaded: " + 
                    std::to_wstring(manifest.integrity.totalFileCount) + L" files, " +
                    std::to_wstring(manifest.integrity.totalUncompressedSize / 1024 / 1024) + L" MB expected",
                    L"Import");
            }
            
            if (hasManifest) {
                OwLog::Success(L"Manifest: " + manifest.username + 
                    L" (Admin: " + (manifest.isAdmin ? L"Yes" : L"No") + L")", L"Import");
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
                std::wstring error = L"FAILED to create user account: " + userResult.errorMessage +
                    L"\nNetAPI Status: " + std::to_wstring(userResult.netApiStatus) +
                    L"\nGetLastError: " + std::to_wstring(userResult.lastError);
                
                OwLog::Error(error, L"Import");
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::GENERIC_FAILURE, error, L"Import") };
            }
            
            importResult.userCreated = userResult.userCreated;
            importResult.userExisted = userResult.userExisted;
            importResult.targetSid = userResult.sid;
            importResult.profilePath = userResult.profilePath;
            
            if (userResult.userCreated) {
                OwLog::Success(L"User created: " + targetUser + L" (SID: " + userResult.sid + L")", L"Import");
            } else if (userResult.userExisted) {
                OwLog::Info(L"User exists: " + targetUser + L" (SID: " + userResult.sid + L")", L"Import");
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
                int totalFolders = static_cast<int>(folders.size());
                
                for (const auto& folderName : folders) {
                    currentFolder++;
                    int progressPercent = 30 + (currentFolder * 30 / std::max(totalFolders, 1));
                    
                    ReportProgress(progressPercent, L"Restoring " + folderName + L"...");

                    std::wstring srcPath = filesDir + L"\\" + folderName;
                    std::wstring destFolder = profilePath + L"\\" + folderName;
                    
                    try {
                        std::filesystem::create_directories(destFolder);
                        
                        // Count files before copy
                        uint64_t folderFiles = IntegrityVerifier::CountFiles(srcPath);
                        uint64_t folderSize = IntegrityVerifier::GetDirectorySize(srcPath);
                        
                        std::filesystem::copy(srcPath, destFolder,
                            std::filesystem::copy_options::recursive |
                            (options.overwriteExisting ? 
                                std::filesystem::copy_options::overwrite_existing :
                                std::filesystem::copy_options::skip_existing));
                        
                        // Verify copy
                        uint64_t destFiles = IntegrityVerifier::CountFiles(destFolder);
                        uint64_t destSize = IntegrityVerifier::GetDirectorySize(destFolder);
                        
                        if (destFiles < folderFiles) {
                            OwLog::Warn(folderName + L": " + 
                                std::to_wstring(folderFiles - destFiles) + L" files missing", L"Import");
                            filesFailed += (folderFiles - destFiles);
                        }
                        
                        filesRestored += destFiles;
                        bytesRestored += destSize;
                        
                        OwLog::Success(L"Restored: " + folderName + L" (" + 
                            std::to_wstring(destFiles) + L" files)", L"Import");
                    } catch (const std::exception& ex) {
                        std::string what = ex.what();
                        OwLog::Warn(L"Failed: " + folderName + L" - " + 
                            std::wstring(what.begin(), what.end()), L"Import");
                        importResult.failedFiles.push_back(folderName);
                    }
                }
            }

            importResult.bytesRestored = bytesRestored;
            importResult.filesRestored = filesRestored;
            importResult.filesFailed = filesFailed;
            
            OwLog::Success(L"Files restored: " + std::to_wstring(filesRestored) + 
                L" (" + std::to_wstring(bytesRestored / 1024 / 1024) + L" MB)", L"Import");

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
                    OwLog::Error(L"Expected: " + std::to_wstring(importResult.expectedSize / 1024 / 1024) + L" MB", L"Import");
                    OwLog::Error(L"Actual: " + std::to_wstring(importResult.actualSize / 1024 / 1024) + L" MB", L"Import");
                    OwLog::Error(L"Difference: " + std::to_wstring(importResult.sizeDifference / 1024 / 1024) + L" MB", L"Import");
                    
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
            
            auto aclResult = UserAccountManager::FinalizeProfileImport(
                targetUser, profilePath, aclOptions);
            
            if (!aclResult.success) {
                OwLog::Warn(L"ACL issues: " + aclResult.error.message, L"Import");
            } else {
                OwLog::Success(L"Permissions applied", L"Import");
            }

            ReportProgress(80, L"Permissions configured");

            // ================================================================
            // STEP 7: Restore WiFi
            // ================================================================
            std::wstring wifiDir = extractDir + L"\\WiFi";
            if (std::filesystem::exists(wifiDir)) {
                ReportProgress(85, L"Restoring WiFi...");
                
                WifiImportOptions wifiOpts;
                wifiOpts.dryRun = false;
                
                WifiExporter wifiImporter;
                auto wifiRes = wifiImporter.ImportProfilesFromFolder(wifiDir, wifiOpts);
                if (wifiRes.success) {
                    OwLog::Success(L"WiFi: " + std::to_wstring(wifiRes.importedSsids.size()) + 
                        L" networks", L"Import");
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
                importResult.warnings.push_back(L"User not found in SAM database");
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
            auto reportResult = MigrationReportGenerator::WriteReportToDesktop(report, profilePath);
            if (reportResult.success) {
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
            OwLog::Info(L"SID: " + importResult.targetSid, L"Import");
            OwLog::Info(L"Files: " + std::to_wstring(filesRestored) + 
                L" (" + std::to_wstring(bytesRestored / 1024 / 1024) + L" MB)", L"Import");
            OwLog::Info(L"Admin: " + std::wstring(manifest.isAdmin ? L"Yes" : L"No"), L"Import");
            
            if (importResult.integrityPassed) {
                OwLog::Success(L"Integrity: PASSED", L"Import");
            } else if (manifest.integrity.totalUncompressedSize > 0) {
                OwLog::Warn(L"Integrity: FAILED (see warnings)", L"Import");
            }
            
            if (filesFailed > 0) {
                OwLog::Warn(L"Failed files: " + std::to_wstring(filesFailed), L"Import");
            }
            
            if (importResult.passwordWasReset) {
                OwLog::Warn(L"Password: Temporary password set - " + importResult.defaultPasswordUsed, L"Import");
                OwLog::Warn(L"User must change password at first login", L"Import");
            }
            
            if (importResult.skippedSize > 0) {
                OwLog::Info(L"Note: " + std::to_wstring(importResult.skippedSize / 1024 / 1024) + 
                    L" MB were intentionally skipped (cache/temp files)", L"Import");
            }
            
            importResult.success = true;
            return { true, {} };
        }
        catch (const std::exception& e) {
            std::string what = e.what();
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                std::wstring(what.begin(), what.end()), L"ProfileManager") };
        }
    }

} // namespace MigrationTool
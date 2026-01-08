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
#include "../header/WifiExporter.hpp"
#include "../header/Compression.hpp"
#include "../header/Logging.hpp"
#include "../header/UserAccountManager.hpp"

#include <memory>
#include <fstream>
#include <Windows.h>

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

    // ========================================================================
    // ProfileManager Implementation
    // ========================================================================

    ProfileManager::ProfileManager() : m_progressCallback(nullptr) {}

    void ProfileManager::SetProgressCallback(ProgressCallback callback) {
        m_progressCallback = callback;
    }

    void ProfileManager::ReportProgress(int percent, const std::wstring& status) {
        if (m_progressCallback) {
            m_progressCallback(percent, status);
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

        ReportProgress(5, L"Locating user profile...");

        std::wstring profilePath = GetProfilePath(username);
        if (profilePath.empty() || !std::filesystem::exists(profilePath)) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::PATH_INVALID, L"Profile not found: " + username, L"ProfileManager") };
        }

        // Create staging directory
        DWORD tickCount = GetTickCount();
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

            ReportProgress(10, L"Staging directory created");

            // Step 1: WiFi profiles (always included)
            ReportProgress(15, L"Exporting WiFi profiles...");
            
            WifiExportOptions wifiOpts;
            wifiOpts.includeKeysClear = true;
            wifiOpts.dryRun = false;
            
            auto wifiRes = WifiExporter::ExportAllProfiles(stagingDir + L"\\WiFi", wifiOpts);
            if (wifiRes.success) {
                OwLog::Success(L"WiFi: " + std::to_wstring(wifiRes.exportedFiles.size()) + 
                    L" profiles exported", L"Export");
            } else {
                OwLog::Warn(L"WiFi export had issues: " + wifiRes.message, L"Export");
            }

            // Step 2: User files
            ReportProgress(25, L"Copying user files...");
            
            FileSystemCopier copier;
            FsCopyStats stats;
            FsCopyOptions fsOpts;
            fsOpts.useVss = (vss != nullptr && vss->IsSnapshotActive());
            fsOpts.maxRetries = 3;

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

            // Copy standard folders
            int folderIndex = 0;
            for (const auto& [folder, include] : folders) {
                if (!include) {
                    folderIndex++;
                    continue;
                }

                std::wstring src = profilePath + L"\\" + folder;
                std::wstring dst = stagingDir + L"\\Files\\" + folder;

                if (std::filesystem::exists(src)) {
                    int progress = 25 + (folderIndex * 40 / static_cast<int>(folders.size()));
                    ReportProgress(progress, L"Copying " + folder + L"...");
                    
                    try {
                        copier.CopyDirectoryTree(src, dst, fsOpts, vss, stats, nullptr);
                    } catch (const std::exception& e) {
                        OwLog::Warn(L"Failed to copy " + folder + L": " + 
                            std::wstring(e.what(), e.what() + strlen(e.what())), L"Export");
                    }
                }
                folderIndex++;
            }

            // Copy source code folders if they exist
            if (options.includeSource) {
                const std::vector<std::wstring> sourceFolders = {L"source", L"repos", L"projects", L"dev", L"code"};
                
                for (const auto& srcFolder : sourceFolders) {
                    std::wstring src = profilePath + L"\\" + srcFolder;
                    std::wstring dst = stagingDir + L"\\Files\\" + srcFolder;

                    if (std::filesystem::exists(src)) {
                        ReportProgress(50, L"Copying " + srcFolder + L"...");
                        try {
                            copier.CopyDirectoryTree(src, dst, fsOpts, vss, stats, nullptr);
                            OwLog::Info(L"Copied source folder: " + srcFolder, L"Export");
                        } catch (const std::exception& e) {
                            OwLog::Warn(L"Failed to copy " + srcFolder, L"Export");
                        }
                    }
                }
            }

            // Copy hidden folders (dot folders like .cache, .vscode, .docker, etc.)
            if (options.includeHiddenFolders) {
                ReportProgress(55, L"Copying hidden folders...");
                
                try {
                    for (const auto& entry : std::filesystem::directory_iterator(profilePath)) {
                        if (entry.is_directory()) {
                            std::wstring folderName = entry.path().filename().wstring();
                            
                            // Check if it's a hidden folder (starts with dot)
                            if (folderName.length() > 0 && folderName[0] == L'.') {
                                std::wstring src = entry.path().wstring();
                                std::wstring dst = stagingDir + L"\\Files\\" + folderName;
                                
                                try {
                                    copier.CopyDirectoryTree(src, dst, fsOpts, vss, stats, nullptr);
                                    OwLog::Info(L"Copied hidden folder: " + folderName, L"Export");
                                } catch (...) {
                                    OwLog::Warn(L"Failed to copy hidden folder: " + folderName, L"Export");
                                }
                            }
                        }
                    }
                } catch (...) {
                    OwLog::Warn(L"Error scanning for hidden folders", L"Export");
                }
            }

            // Copy vendor/manufacturer folders (TOSHIBA, Dell, HP, Lenovo, ASUS, Acer, etc.)
            if (options.includeVendorFolders) {
                ReportProgress(58, L"Copying vendor folders...");
                
                const std::vector<std::wstring> vendorNames = {
                    L"TOSHIBA", L"Dell", L"HP", L"Lenovo", L"ASUS", L"Acer", 
                    L"Samsung", L"Sony", L"Fujitsu", L"MSI", L"Razer"
                };
                
                for (const auto& vendor : vendorNames) {
                    std::wstring src = profilePath + L"\\" + vendor;
                    std::wstring dst = stagingDir + L"\\Files\\" + vendor;

                    if (std::filesystem::exists(src)) {
                        try {
                            copier.CopyDirectoryTree(src, dst, fsOpts, vss, stats, nullptr);
                            OwLog::Info(L"Copied vendor folder: " + vendor, L"Export");
                        } catch (...) {
                            OwLog::Warn(L"Failed to copy vendor folder: " + vendor, L"Export");
                        }
                    }
                }
            }

            OwLog::Success(L"Files: " + std::to_wstring(stats.filesCopied) + L" copied", L"Export");

            // Step 3: Create metadata XML for import guidance
            ReportProgress(68, L"Creating metadata...");
            
            try {
                std::wstring metadataPath = stagingDir + L"\\metadata.xml";
                std::wofstream metadata(metadataPath);
                
                if (metadata.is_open()) {
                    metadata << L"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
                    metadata << L"<OpenWizzExport>\n";
                    metadata << L"  <Version>2.3.0</Version>\n";
                    metadata << L"  <ExportDate>" << std::time(nullptr) << L"</ExportDate>\n";
                    metadata << L"  <SourceUsername>" << username << L"</SourceUsername>\n";
                    metadata << L"  <ExportType>Profile</ExportType>\n";
                    metadata << L"  <Instructions>\n";
                    metadata << L"    <Step1>Extract this archive to view contents</Step1>\n";
                    metadata << L"    <Step2>Use OpenWizz Import to restore to a Windows account</Step2>\n";
                    metadata << L"    <Step3>OpenWizz will create the account if it doesn't exist</Step3>\n";
                    metadata << L"  </Instructions>\n";
                    metadata << L"  <Folders>\n";
                    if (options.includeDocuments) metadata << L"    <Folder>Documents</Folder>\n";
                    if (options.includeDesktop) metadata << L"    <Folder>Desktop</Folder>\n";
                    if (options.includeDownloads) metadata << L"    <Folder>Downloads</Folder>\n";
                    if (options.includePictures) metadata << L"    <Folder>Pictures</Folder>\n";
                    if (options.includeVideos) metadata << L"    <Folder>Videos</Folder>\n";
                    if (options.includeMusic) metadata << L"    <Folder>Music</Folder>\n";
                    if (options.includeAppDataRoaming) metadata << L"    <Folder>AppData\\Roaming</Folder>\n";
                    if (options.includeAppDataLocal) metadata << L"    <Folder>AppData\\Local</Folder>\n";
                    metadata << L"  </Folders>\n";
                    metadata << L"  <WiFiProfiles>" << (wifiRes.success ? L"Included" : L"Not Included") << L"</WiFiProfiles>\n";
                    metadata << L"  <Registry>" << (options.includeRegistry ? L"Included" : L"Not Included") << L"</Registry>\n";
                    metadata << L"</OpenWizzExport>\n";
                    metadata.close();
                    
                    OwLog::Success(L"Metadata XML created", L"Export");
                }
            } catch (...) {
                OwLog::Warn(L"Could not create metadata.xml", L"Export");
            }

            // Step 4: Registry (Full Export)
            if (options.includeRegistry) {
                ReportProgress(70, L"Exporting registry...");
                
                std::filesystem::create_directories(stagingDir + L"\\Registry");

                // Export full HKCU hive (all branches)
                RegistryExporter::ExportHKCU(username, stagingDir + L"\\Registry");
                
                // Export UsrClass.dat (file associations + COM objects)
                RegistryExporter::ExportUsrClassDat(profilePath, stagingDir + L"\\Registry");
                
                // Export special configurations
                RegistryExporter::ExportEnvironmentVariables(stagingDir + L"\\Registry\\Environment.xml");
                RegistryExporter::ExportFileAssociations(stagingDir + L"\\Registry\\FileAssociations.reg");
                RegistryExporter::ExportNetworkDrives(stagingDir + L"\\Registry\\NetworkDrives.xml");
                RegistryExporter::ExportPrinters(stagingDir + L"\\Registry\\Printers.xml");

                // Try to copy NTUSER.DAT via VSS if available
                std::wstring ntuserSrc = profilePath + L"\\NTUSER.DAT";
                std::wstring ntuserDst = stagingDir + L"\\Registry\\NTUSER.DAT";

                if (std::filesystem::exists(ntuserSrc)) {
                    // Try VSS first for locked files
                    if (vss && vss->IsSnapshotActive()) {
                        try {
                            std::wstring vssPath = vss->ConvertToSnapshotPath(ntuserSrc);
                            std::filesystem::copy(vssPath, ntuserDst,
                                std::filesystem::copy_options::overwrite_existing);
                            OwLog::Success(L"NTUSER.DAT exported via VSS", L"Export");
                        } catch (...) {
                            OwLog::Warn(L"VSS copy failed, trying direct copy", L"Export");
                            try {
                                std::filesystem::copy(ntuserSrc, ntuserDst,
                                    std::filesystem::copy_options::overwrite_existing);
                                OwLog::Success(L"NTUSER.DAT exported", L"Export");
                            } catch (...) {
                                OwLog::Warn(L"NTUSER.DAT locked - registry branches exported instead", L"Export");
                            }
                        }
                    } else {
                        // Try direct copy if VSS not available
                        try {
                            std::filesystem::copy(ntuserSrc, ntuserDst,
                                std::filesystem::copy_options::overwrite_existing);
                            OwLog::Success(L"NTUSER.DAT exported", L"Export");
                        } catch (...) {
                            OwLog::Warn(L"NTUSER.DAT locked - registry branches exported instead", L"Export");
                        }
                    }
                }

                OwLog::Success(L"Registry export complete", L"Export");
            }

            // Step 4: Compression
            if (options.compressOutput) {
                ReportProgress(80, L"Preparing archive...");

                std::vector<std::wstring> items;
                for (const auto& entry : std::filesystem::directory_iterator(stagingDir)) {
                    items.push_back(entry.path().wstring());
                    OwLog::Debug(L"Adding to archive list: " + entry.path().wstring(), L"Export");
                }

                OwLog::Info(L"Total items to archive: " + std::to_wstring(items.size()), L"Export");

                CompressionOptions zipOpts;
                // Use 7z if password is provided, otherwise use zip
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
                
                // Use .wizz.zip extension for better identification
                // Format: username.wizz.zip (without password) or username.wizz.7z (with password)
                std::wstring ext = options.password.empty() ? L".wizz.zip" : L".wizz.7z";
                archivePath += username + ext;

                if (!options.password.empty()) {
                    OwLog::Info(L"Using 7z format with password protection", L"Export");
                    ReportProgress(82, L"Creating encrypted 7-Zip archive...");
                } else {
                    ReportProgress(82, L"Creating ZIP archive...");
                }
                
                // Report progress during compression
                ReportProgress(85, L"Compressing profile data (WiFi, Files, Registry)...");

                auto zipRes = CreateArchive(items, archivePath, zipOpts);
                
                if (!zipRes.success) {
                    OwLog::Error(L"Compression error: " + zipRes.message, L"Export");
                    return { false, ErrorHandling::MakeError(
                        OwErrorCode::GENERIC_FAILURE, zipRes.message, L"Compression") };
                }

                OwLog::Success(L"Archive created: " + archivePath, L"Export");
                OwLog::Info(L"Archive size: " + std::to_wstring(zipRes.outputBytes / 1024 / 1024) + L" MB", L"Export");
                
                double compressionRatio = zipRes.inputBytes > 0 
                    ? (1.0 - static_cast<double>(zipRes.outputBytes) / zipRes.inputBytes) * 100 
                    : 0;
                    
                std::wstring compressionStats = L"Archive complete (" + 
                    std::to_wstring(zipRes.outputBytes / 1024 / 1024) + L" MB";
                    
                if (compressionRatio > 0) {
                    compressionStats += L", " + std::to_wstring(static_cast<int>(compressionRatio)) + L"% compressed";
                }
                compressionStats += L")";
                
                ReportProgress(99, compressionStats);
            }

            ReportProgress(100, L"Export complete");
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

        ReportProgress(5, L"Creating target user account...");

        // ALWAYS CREATE NEW ACCOUNT FIRST - Don't check if it exists first
        // This ensures we have a clean account to import to
        OwLog::Info(L"Creating new user account: " + targetUser, L"ProfileManager");
        
        auto createResult = UserAccountManager::CreateLocalUser(
            targetUser,
            L"",  // No password - user will set on first login  
            L"",  // No full name
            L"User account created by OpenWizz profile import");
        
        if (!createResult.success) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to create user account '" + targetUser + L"': " + createResult.error.message,
                L"ProfileManager") };
        }
        
        OwLog::Success(L"User account created successfully: " + targetUser, L"ProfileManager");
        ReportProgress(7, L"User account created successfully");
        
        // Wait for Windows to create the profile directory structure
        Sleep(2000);
        
        // Now get profile path (should exist now)
        std::wstring profilePath = GetProfilePath(targetUser);
        
        // If profile path still not found, wait a bit more and try again
        if (profilePath.empty()) {
            OwLog::Warn(L"Profile directory not immediately available, waiting...", L"ProfileManager");
            Sleep(3000);
            profilePath = GetProfilePath(targetUser);
            
            if (profilePath.empty()) {
                // Profile directory still doesn't exist - create it manually
                std::wstring usersRoot = L"C:\\Users";
                profilePath = usersRoot + L"\\" + targetUser;
                
                OwLog::Info(L"Creating profile directory manually: " + profilePath, L"ProfileManager");
                
                try {
                    std::filesystem::create_directories(profilePath);
                } catch (const std::exception& ex) {
                    std::string what = ex.what();
                    return { false, ErrorHandling::MakeError(
                        OwErrorCode::DIRECTORY_CREATE_FAILED,
                        L"Failed to create profile directory: " + profilePath + L" - " + 
                        std::wstring(what.begin(), what.end()),
                        L"ProfileManager") };
                }
            }
        }
        
        if (!std::filesystem::exists(profilePath)) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::PATH_INVALID, 
                L"Profile directory could not be created: " + profilePath, 
                L"ProfileManager") };
        }

        // Create extraction directory
        DWORD tickCount = GetTickCount();
        std::wstring extractDir = L"C:\\Windows\\Temp\\OpenWizz_Import_" + std::to_wstring(tickCount);

        struct CleanupGuard {
            std::wstring path;
            ~CleanupGuard() { SafeCleanup(path); }
        } guard{extractDir};

        try {
            std::filesystem::create_directories(extractDir);
            
            ReportProgress(10, L"Starting archive extraction...");
            
            // Extract archive with progress reporting
            CompressionOptions extractOpts;
            extractOpts.verbose = true;
            
            ReportProgress(15, L"Extracting archive (this may take a few minutes)...");
            
            auto extractRes = ExtractArchive(archivePath, extractDir, extractOpts);
            
            if (!extractRes.success) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::GENERIC_FAILURE, extractRes.message, L"Import") };
            }

            ReportProgress(30, L"Extraction complete - " + std::to_wstring(extractRes.outputBytes / 1024 / 1024) + L" MB extracted");

            // Restore user files
            std::wstring filesDir = extractDir + L"\\Files";
            if (std::filesystem::exists(filesDir)) {
                int folderCount = 0;
                std::vector<std::wstring> folders;
                
                // Count folders first for progress
                for (const auto& entry : std::filesystem::directory_iterator(filesDir)) {
                    if (entry.is_directory()) {
                        folders.push_back(entry.path().filename().wstring());
                    }
                }
                
                int currentFolder = 0;
                for (const auto& folderName : folders) {
                    currentFolder++;
                    int progressPercent = 30 + (currentFolder * 40 / static_cast<int>(folders.size()));
                    
                    ReportProgress(progressPercent, L"Restoring " + folderName + L"...");

                    std::wstring srcPath = filesDir + L"\\" + folderName;
                    std::wstring destFolder = profilePath + L"\\" + folderName;
                    
                    try {
                        std::filesystem::copy(srcPath, destFolder,
                            std::filesystem::copy_options::recursive |
                            (options.overwriteExisting ? 
                                std::filesystem::copy_options::overwrite_existing :
                                std::filesystem::copy_options::skip_existing));
                        
                        OwLog::Success(L"Restored folder: " + folderName, L"Import");
                    } catch (const std::exception& ex) {
                        std::string what = ex.what();
                        OwLog::Warn(L"Failed to restore " + folderName + L": " + 
                            std::wstring(what.begin(), what.end()), L"Import");
                    }
                }
            }

            ReportProgress(70, L"Files restored successfully");

            // Always restore WiFi profiles if available
            std::wstring wifiDir = extractDir + L"\\WiFi";
            if (std::filesystem::exists(wifiDir)) {
                ReportProgress(80, L"Restoring WiFi profiles...");
                
                WifiImportOptions wifiOpts;
                wifiOpts.dryRun = false;
                
                auto wifiRes = WifiExporter::ImportProfilesFromFolder(wifiDir, wifiOpts);
                if (wifiRes.success) {
                    OwLog::Success(L"WiFi: " + std::to_wstring(wifiRes.importedSsids.size()) + 
                        L" networks restored", L"Import");
                    ReportProgress(90, L"WiFi profiles restored (" + 
                        std::to_wstring(wifiRes.importedSsids.size()) + L" networks)");
                } else {
                    OwLog::Warn(L"WiFi import had issues: " + wifiRes.message, L"Import");
                    ReportProgress(90, L"WiFi import completed with warnings");
                }
            } else {
                ReportProgress(90, L"No WiFi profiles to restore");
            }

            ReportProgress(100, L"Import complete");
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
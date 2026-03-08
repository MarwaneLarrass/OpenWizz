// ============================================================================
// ShellFolderRedirection.cpp
// Shell Folder Redirection Implementation
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#include "../include/ShellFolderRedirection.hpp"
#include "../include/RegistryRemapping.hpp"
#include <sstream>
#include <algorithm>
#include <Shlwapi.h>

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "shlwapi.lib")

namespace MigrationTool {

    // =========================================================================
    // ShellFolderDatabase Implementation
    // =========================================================================

    std::map<ShellFolderType, ShellFolderInfo> ShellFolderDatabase::s_database;
    bool ShellFolderDatabase::s_initialized = false;

    void ShellFolderDatabase::InitializeDatabase() {
        if (s_initialized) return;

        // Desktop
        s_database[ShellFolderType::Desktop] = {
            ShellFolderType::Desktop,
            L"Desktop",
            L"Desktop",
            FOLDERID_Desktop,
            true, false
        };

        // Documents
        s_database[ShellFolderType::Documents] = {
            ShellFolderType::Documents,
            L"Personal",
            L"Documents",
            FOLDERID_Documents,
            true, false
        };

        // Downloads
        s_database[ShellFolderType::Downloads] = {
            ShellFolderType::Downloads,
            L"{374DE290-123F-4565-9164-39C4925E467B}",
            L"Downloads",
            FOLDERID_Downloads,
            true, false
        };

        // Music
        s_database[ShellFolderType::Music] = {
            ShellFolderType::Music,
            L"My Music",
            L"Music",
            FOLDERID_Music,
            true, false
        };

        // Pictures
        s_database[ShellFolderType::Pictures] = {
            ShellFolderType::Pictures,
            L"My Pictures",
            L"Pictures",
            FOLDERID_Pictures,
            true, false
        };

        // Videos
        s_database[ShellFolderType::Videos] = {
            ShellFolderType::Videos,
            L"My Video",
            L"Videos",
            FOLDERID_Videos,
            true, false
        };

        // AppData Local
        s_database[ShellFolderType::AppDataLocal] = {
            ShellFolderType::AppDataLocal,
            L"Local AppData",
            L"AppData\\Local",
            FOLDERID_LocalAppData,
            false, false
        };

        // AppData Roaming
        s_database[ShellFolderType::AppDataRoaming] = {
            ShellFolderType::AppDataRoaming,
            L"AppData",
            L"AppData\\Roaming",
            FOLDERID_RoamingAppData,
            true, false
        };

        // AppData LocalLow
        s_database[ShellFolderType::AppDataLocalLow] = {
            ShellFolderType::AppDataLocalLow,
            L"{A520A1A4-1780-4FF6-BD18-167343C5AF16}",
            L"AppData\\LocalLow",
            FOLDERID_LocalAppDataLow,
            false, false
        };

        // Templates
        s_database[ShellFolderType::Templates] = {
            ShellFolderType::Templates,
            L"Templates",
            L"AppData\\Roaming\\Microsoft\\Windows\\Templates",
            FOLDERID_Templates,
            false, true
        };

        // Favorites
        s_database[ShellFolderType::Favorites] = {
            ShellFolderType::Favorites,
            L"Favorites",
            L"Favorites",
            FOLDERID_Favorites,
            true, false
        };

        // Links
        s_database[ShellFolderType::Links] = {
            ShellFolderType::Links,
            L"{BFB9D5E0-C6A9-404C-B2B2-AE6DB6AF4968}",
            L"Links",
            FOLDERID_Links,
            false, false
        };

        // Saved Games
        s_database[ShellFolderType::SavedGames] = {
            ShellFolderType::SavedGames,
            L"{4C5C32FF-BB9D-43B0-B5B4-2D72E54EAAA4}",
            L"Saved Games",
            FOLDERID_SavedGames,
            false, false
        };

        // Searches
        s_database[ShellFolderType::Searches] = {
            ShellFolderType::Searches,
            L"{7D1D3A04-DEBB-4115-95CF-2F29DA2920DA}",
            L"Searches",
            FOLDERID_SavedSearches,
            false, false
        };

        // Contacts
        s_database[ShellFolderType::Contacts] = {
            ShellFolderType::Contacts,
            L"{56784854-C6CB-462B-8169-88E350ACB882}",
            L"Contacts",
            FOLDERID_Contacts,
            false, false
        };

        // Start Menu
        s_database[ShellFolderType::StartMenu] = {
            ShellFolderType::StartMenu,
            L"Start Menu",
            L"AppData\\Roaming\\Microsoft\\Windows\\Start Menu",
            FOLDERID_StartMenu,
            false, true
        };

        // Programs
        s_database[ShellFolderType::Programs] = {
            ShellFolderType::Programs,
            L"Programs",
            L"AppData\\Roaming\\Microsoft\\Windows\\Start Menu\\Programs",
            FOLDERID_Programs,
            false, true
        };

        // Startup
        s_database[ShellFolderType::Startup] = {
            ShellFolderType::Startup,
            L"Startup",
            L"AppData\\Roaming\\Microsoft\\Windows\\Start Menu\\Programs\\Startup",
            FOLDERID_Startup,
            false, true
        };

        // SendTo
        s_database[ShellFolderType::SendTo] = {
            ShellFolderType::SendTo,
            L"SendTo",
            L"AppData\\Roaming\\Microsoft\\Windows\\SendTo",
            FOLDERID_SendTo,
            false, true
        };

        // Recent
        s_database[ShellFolderType::Recent] = {
            ShellFolderType::Recent,
            L"Recent",
            L"AppData\\Roaming\\Microsoft\\Windows\\Recent",
            FOLDERID_Recent,
            false, true
        };

        // NetHood
        s_database[ShellFolderType::NetHood] = {
            ShellFolderType::NetHood,
            L"NetHood",
            L"AppData\\Roaming\\Microsoft\\Windows\\Network Shortcuts",
            FOLDERID_NetHood,
            false, true
        };

        // PrintHood
        s_database[ShellFolderType::PrintHood] = {
            ShellFolderType::PrintHood,
            L"PrintHood",
            L"AppData\\Roaming\\Microsoft\\Windows\\Printer Shortcuts",
            FOLDERID_PrintHood,
            false, true
        };

        // Cache
        s_database[ShellFolderType::Cache] = {
            ShellFolderType::Cache,
            L"Cache",
            L"AppData\\Local\\Microsoft\\Windows\\INetCache",
            FOLDERID_InternetCache,
            false, true
        };

        // Cookies
        s_database[ShellFolderType::Cookies] = {
            ShellFolderType::Cookies,
            L"Cookies",
            L"AppData\\Local\\Microsoft\\Windows\\INetCookies",
            FOLDERID_Cookies,
            false, true
        };

        // History
        s_database[ShellFolderType::History] = {
            ShellFolderType::History,
            L"History",
            L"AppData\\Local\\Microsoft\\Windows\\History",
            FOLDERID_History,
            false, true
        };

        s_initialized = true;
    }

    const ShellFolderInfo& ShellFolderDatabase::GetFolderInfo(ShellFolderType type) {
        InitializeDatabase();
        
        auto it = s_database.find(type);
        if (it != s_database.end()) {
            return it->second;
        }
        
        // Return a default for unknown types
        static ShellFolderInfo defaultInfo = {};
        return defaultInfo;
    }

    std::vector<ShellFolderType> ShellFolderDatabase::GetAllFolderTypes() {
        InitializeDatabase();
        
        std::vector<ShellFolderType> types;
        types.reserve(s_database.size());
        
        for (const auto& pair : s_database) {
            types.push_back(pair.first);
        }
        
        return types;
    }

    ShellFolderType ShellFolderDatabase::GetFolderTypeByRegistryName(const std::wstring& name) {
        InitializeDatabase();
        
        for (const auto& pair : s_database) {
            if (_wcsicmp(pair.second.registryValueName.c_str(), name.c_str()) == 0) {
                return pair.first;
            }
        }
        
        return ShellFolderType::Desktop; // Default fallback
    }

    std::wstring ShellFolderDatabase::GetFolderDisplayName(ShellFolderType type) {
        switch (type) {
            case ShellFolderType::Desktop: return L"Desktop";
            case ShellFolderType::Documents: return L"Documents";
            case ShellFolderType::Downloads: return L"Downloads";
            case ShellFolderType::Music: return L"Music";
            case ShellFolderType::Pictures: return L"Pictures";
            case ShellFolderType::Videos: return L"Videos";
            case ShellFolderType::AppDataLocal: return L"Local AppData";
            case ShellFolderType::AppDataRoaming: return L"Roaming AppData";
            case ShellFolderType::AppDataLocalLow: return L"LocalLow AppData";
            case ShellFolderType::Templates: return L"Templates";
            case ShellFolderType::Favorites: return L"Favorites";
            case ShellFolderType::Links: return L"Links";
            case ShellFolderType::SavedGames: return L"Saved Games";
            case ShellFolderType::Searches: return L"Searches";
            case ShellFolderType::Contacts: return L"Contacts";
            case ShellFolderType::StartMenu: return L"Start Menu";
            case ShellFolderType::Programs: return L"Programs";
            case ShellFolderType::Startup: return L"Startup";
            case ShellFolderType::SendTo: return L"SendTo";
            case ShellFolderType::Recent: return L"Recent";
            default: return L"Unknown";
        }
    }

    // =========================================================================
    // ShellFolderRedirector Implementation
    // =========================================================================

    ShellFolderRedirector::ShellFolderRedirector() = default;
    ShellFolderRedirector::~ShellFolderRedirector() = default;

    bool ShellFolderRedirector::Initialize(const ShellRedirectionOptions& options) {
        m_options = options;
        m_cancelled = false;
        m_initialized = true;
        return true;
    }

    std::vector<ShellFolderState> ShellFolderRedirector::GetFolderStates(
        const std::wstring& profilePath) {
        
        std::vector<ShellFolderState> states;
        
        // Read from current user's registry (for online profile)
        HKEY hKey = nullptr;
        std::wstring keyPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Folders";
        
        if (RegOpenKeyExW(HKEY_CURRENT_USER, keyPath.c_str(), 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
            return states;
        }

        for (auto type : ShellFolderDatabase::GetAllFolderTypes()) {
            const auto& info = ShellFolderDatabase::GetFolderInfo(type);
            
            ShellFolderState state;
            state.type = type;
            
            wchar_t path[MAX_PATH];
            DWORD pathSize = sizeof(path);
            
            if (RegQueryValueExW(hKey, info.registryValueName.c_str(), nullptr, nullptr,
                reinterpret_cast<LPBYTE>(path), &pathSize) == ERROR_SUCCESS) {
                
                state.currentPath = path;
                state.expandedPath = ExpandEnvironmentPath(path);
                state.exists = PathFileExistsW(state.expandedPath.c_str()) != FALSE;
                state.isNetworkPath = IsNetworkPath(state.expandedPath);
                
                // Check if redirected (not in profile path)
                std::wstring lowerExpanded = state.expandedPath;
                std::wstring lowerProfile = profilePath;
                std::transform(lowerExpanded.begin(), lowerExpanded.end(), 
                    lowerExpanded.begin(), ::towlower);
                std::transform(lowerProfile.begin(), lowerProfile.end(), 
                    lowerProfile.begin(), ::towlower);
                
                state.isRedirected = lowerExpanded.find(lowerProfile) != 0;
            }
            
            states.push_back(state);
        }

        RegCloseKey(hKey);
        return states;
    }

    std::vector<ShellFolderState> ShellFolderRedirector::GetFolderStatesFromHive(
        const std::wstring& hivePath) {
        
        std::vector<ShellFolderState> states;
        
        // Load the hive
        RegistryHiveLoader loader;
        if (!loader.Load(hivePath)) {
            return states;
        }

        HKEY hKey = nullptr;
        std::wstring keyPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Folders";
        
        if (RegOpenKeyExW(loader.GetKey(), keyPath.c_str(), 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
            return states;
        }

        for (auto type : ShellFolderDatabase::GetAllFolderTypes()) {
            const auto& info = ShellFolderDatabase::GetFolderInfo(type);
            
            ShellFolderState state;
            state.type = type;
            
            wchar_t path[MAX_PATH];
            DWORD pathSize = sizeof(path);
            
            if (RegQueryValueExW(hKey, info.registryValueName.c_str(), nullptr, nullptr,
                reinterpret_cast<LPBYTE>(path), &pathSize) == ERROR_SUCCESS) {
                
                state.currentPath = path;
                state.isNetworkPath = IsNetworkPath(path);
            }
            
            states.push_back(state);
        }

        RegCloseKey(hKey);
        return states;
    }

    ShellRedirectionResult ShellFolderRedirector::RedirectFoldersInHive(
        const std::wstring& hivePath,
        ShellRedirectionProgress progress) {
        
        ShellRedirectionResult result;
        
        if (!m_initialized) {
            result.errorMessage = L"Redirector not initialized";
            return result;
        }

        // Load the hive
        RegistryHiveLoader loader;
        if (!loader.Load(hivePath)) {
            result.errorMessage = L"Failed to load hive: " + loader.GetError();
            return result;
        }

        // Open Shell Folders key
        HKEY hShellFolders = nullptr;
        HKEY hUserShellFolders = nullptr;
        std::wstring shellFoldersPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Folders";
        std::wstring userShellFoldersPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\User Shell Folders";

        RegOpenKeyExW(loader.GetKey(), shellFoldersPath.c_str(), 0, KEY_ALL_ACCESS, &hShellFolders);
        RegOpenKeyExW(loader.GetKey(), userShellFoldersPath.c_str(), 0, KEY_ALL_ACCESS, &hUserShellFolders);

        if (!hShellFolders && !hUserShellFolders) {
            result.errorMessage = L"Cannot open shell folders registry keys";
            return result;
        }

        // Get folder types to process
        std::vector<ShellFolderType> foldersToProcess;
        if (m_options.foldersToRedirect.empty()) {
            foldersToProcess = ShellFolderDatabase::GetAllFolderTypes();
        } else {
            foldersToProcess = m_options.foldersToRedirect;
        }

        int totalFolders = static_cast<int>(foldersToProcess.size());
        int processed = 0;

        for (auto type : foldersToProcess) {
            if (m_cancelled) break;

            const auto& info = ShellFolderDatabase::GetFolderInfo(type);
            
            if (progress) {
                int percent = (processed * 100) / totalFolders;
                progress(percent, type, ShellFolderDatabase::GetFolderDisplayName(type));
            }

            result.foldersProcessed++;

            // Read current path from Shell Folders
            wchar_t currentPath[MAX_PATH] = {0};
            DWORD pathSize = sizeof(currentPath);
            
            if (hShellFolders) {
                RegQueryValueExW(hShellFolders, info.registryValueName.c_str(), nullptr, nullptr,
                    reinterpret_cast<LPBYTE>(currentPath), &pathSize);
            }

            // Skip network paths if configured
            if (m_options.preserveNetworkRedirections && IsNetworkPath(currentPath)) {
                processed++;
                continue;
            }

            // Calculate new path
            std::wstring newPath = CalculateNewPath(type, currentPath);
            
            if (newPath.empty()) {
                // Use default path
                newPath = m_options.targetProfilePath + L"\\" + info.defaultPath;
            }

            // Update Shell Folders (expanded paths)
            if (hShellFolders) {
                if (UpdateRegistryValue(hShellFolders, info.registryValueName, newPath)) {
                    result.foldersRedirected++;
                    result.newPaths[type] = newPath;
                } else {
                    result.foldersFailed++;
                    result.errors.push_back(L"Failed to update: " + info.registryValueName);
                }
            }

            // Update User Shell Folders (with environment variables)
            if (hUserShellFolders) {
                std::wstring envPath = CollapseEnvironmentPath(newPath, m_options.targetProfilePath);
                UpdateRegistryValue(hUserShellFolders, info.registryValueName, envPath);
            }

            processed++;
        }

        if (hShellFolders) RegCloseKey(hShellFolders);
        if (hUserShellFolders) RegCloseKey(hUserShellFolders);

        result.success = !m_cancelled && result.foldersFailed == 0;
        return result;
    }

    ShellRedirectionResult ShellFolderRedirector::RedirectFolders(
        ShellRedirectionProgress progress) {
        
        // For online redirection, use current user's registry
        ShellRedirectionResult result;
        result.errorMessage = L"Online redirection not implemented - use RedirectFoldersInHive";
        return result;
    }

    std::wstring ShellFolderRedirector::CalculateNewPath(
        ShellFolderType type,
        const std::wstring& currentPath) {
        
        if (currentPath.empty()) {
            return L"";
        }

        // Check if path contains old profile path
        std::wstring lowerCurrent = currentPath;
        std::wstring lowerOldProfile = m_options.sourceProfilePath;
        std::transform(lowerCurrent.begin(), lowerCurrent.end(), 
            lowerCurrent.begin(), ::towlower);
        std::transform(lowerOldProfile.begin(), lowerOldProfile.end(), 
            lowerOldProfile.begin(), ::towlower);

        size_t pos = lowerCurrent.find(lowerOldProfile);
        if (pos == std::wstring::npos) {
            // Path doesn't contain old profile path
            return L"";
        }

        // Replace old profile path with new one
        std::wstring newPath = currentPath;
        newPath.replace(pos, m_options.sourceProfilePath.length(), m_options.targetProfilePath);

        // Also replace old username if it appears
        if (!m_options.sourceUsername.empty() && !m_options.targetUsername.empty()) {
            std::wstring lowerNew = newPath;
            std::wstring lowerOldUser = m_options.sourceUsername;
            std::transform(lowerNew.begin(), lowerNew.end(), lowerNew.begin(), ::towlower);
            std::transform(lowerOldUser.begin(), lowerOldUser.end(), lowerOldUser.begin(), ::towlower);

            pos = lowerNew.find(lowerOldUser);
            if (pos != std::wstring::npos) {
                newPath.replace(pos, m_options.sourceUsername.length(), m_options.targetUsername);
            }
        }

        return newPath;
    }

    bool ShellFolderRedirector::UpdateRegistryValue(
        HKEY hKey,
        const std::wstring& valueName,
        const std::wstring& newPath) {
        
        std::wstring pathWithNull = newPath + L'\0';
        
        LONG result = RegSetValueExW(
            hKey,
            valueName.c_str(),
            0,
            REG_SZ,
            reinterpret_cast<const BYTE*>(pathWithNull.c_str()),
            static_cast<DWORD>((pathWithNull.length()) * sizeof(wchar_t)));
        
        return result == ERROR_SUCCESS;
    }

    bool ShellFolderRedirector::IsNetworkPath(const std::wstring& path) {
        if (path.length() < 2) return false;
        
        // UNC path
        if (path[0] == L'\\' && path[1] == L'\\') {
            return true;
        }
        
        // Mapped drive - check if it's a network drive
        if (path.length() >= 2 && path[1] == L':') {
            wchar_t rootPath[4] = { path[0], L':', L'\\', L'\0' };
            return GetDriveTypeW(rootPath) == DRIVE_REMOTE;
        }
        
        return false;
    }

    std::wstring ShellFolderRedirector::ExpandEnvironmentPath(const std::wstring& path) {
        wchar_t expanded[MAX_PATH * 2];
        DWORD result = ExpandEnvironmentStringsW(path.c_str(), expanded, MAX_PATH * 2);
        
        if (result > 0 && result < MAX_PATH * 2) {
            return expanded;
        }
        return path;
    }

    std::wstring ShellFolderRedirector::CollapseEnvironmentPath(
        const std::wstring& path,
        const std::wstring& profilePath) {
        
        // Replace profile path with %USERPROFILE%
        std::wstring result = path;
        
        std::wstring lowerPath = path;
        std::wstring lowerProfile = profilePath;
        std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);
        std::transform(lowerProfile.begin(), lowerProfile.end(), lowerProfile.begin(), ::towlower);

        size_t pos = lowerPath.find(lowerProfile);
        if (pos == 0) {
            result = L"%USERPROFILE%" + path.substr(profilePath.length());
        }
        
        return result;
    }

    bool ShellFolderRedirector::CreateFolderStructure(const std::wstring& profilePath) {
        for (auto type : ShellFolderDatabase::GetAllFolderTypes()) {
            const auto& info = ShellFolderDatabase::GetFolderInfo(type);
            
            std::wstring folderPath = profilePath + L"\\" + info.defaultPath;
            
            // Create directory (and parents)
            int result = SHCreateDirectoryExW(nullptr, folderPath.c_str(), nullptr);
            if (result != ERROR_SUCCESS && result != ERROR_ALREADY_EXISTS) {
                // Non-fatal error
            }
        }
        
        return true;
    }

    // =========================================================================
    // EnvironmentVariableManager Implementation
    // =========================================================================

    EnvironmentVariableManager::UserEnvironment EnvironmentVariableManager::ReadFromHive(
        const std::wstring& hivePath) {
        
        UserEnvironment env;
        
        RegistryHiveLoader loader;
        if (!loader.Load(hivePath)) {
            return env;
        }

        HKEY hKey = nullptr;
        if (RegOpenKeyExW(loader.GetKey(), L"Environment", 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
            return env;
        }

        auto readValue = [hKey](const wchar_t* name) -> std::wstring {
            wchar_t value[MAX_PATH];
            DWORD size = sizeof(value);
            if (RegQueryValueExW(hKey, name, nullptr, nullptr, 
                reinterpret_cast<LPBYTE>(value), &size) == ERROR_SUCCESS) {
                return value;
            }
            return L"";
        };

        env.temp = readValue(L"TEMP");
        env.tmp = readValue(L"TMP");

        RegCloseKey(hKey);
        return env;
    }

    bool EnvironmentVariableManager::WriteToHive(
        const std::wstring& hivePath,
        const UserEnvironment& env) {
        
        RegistryHiveLoader loader;
        if (!loader.Load(hivePath)) {
            return false;
        }

        HKEY hKey = nullptr;
        if (RegOpenKeyExW(loader.GetKey(), L"Environment", 0, KEY_ALL_ACCESS, &hKey) != ERROR_SUCCESS) {
            return false;
        }

        auto writeValue = [hKey](const wchar_t* name, const std::wstring& value) -> bool {
            if (value.empty()) return true;
            std::wstring valueWithNull = value + L'\0';
            return RegSetValueExW(hKey, name, 0, REG_EXPAND_SZ,
                reinterpret_cast<const BYTE*>(valueWithNull.c_str()),
                static_cast<DWORD>(valueWithNull.length() * sizeof(wchar_t))) == ERROR_SUCCESS;
        };

        bool success = true;
        if (!env.temp.empty()) success &= writeValue(L"TEMP", env.temp);
        if (!env.tmp.empty()) success &= writeValue(L"TMP", env.tmp);

        RegCloseKey(hKey);
        return success;
    }

    EnvironmentVariableManager::UserEnvironment EnvironmentVariableManager::CalculateMigratedEnvironment(
        const std::wstring& newProfilePath,
        const std::wstring& newUsername,
        const std::wstring& newDomain) {
        
        UserEnvironment env;
        
        env.userProfile = newProfilePath;
        env.appData = newProfilePath + L"\\AppData\\Roaming";
        env.localAppData = newProfilePath + L"\\AppData\\Local";
        env.temp = newProfilePath + L"\\AppData\\Local\\Temp";
        env.tmp = env.temp;
        env.homeDrive = newProfilePath.substr(0, 2);
        env.homePath = newProfilePath.substr(2);
        env.userName = newUsername;
        env.userDomain = newDomain.empty() ? L"" : newDomain;
        
        return env;
    }

    // =========================================================================
    // ProfileFolderMigration Implementation
    // =========================================================================

    ProfileFolderMigration::MigrationResult ProfileFolderMigration::MigrateFoldersOffline(
        const std::wstring& hivePath,
        const MigrationOptions& options,
        ShellRedirectionProgress progress) {
        
        MigrationResult result;

        // Redirect shell folders
        if (options.redirectShellFolders) {
            ShellRedirectionOptions shellOptions;
            shellOptions.sourceProfilePath = options.sourceProfilePath;
            shellOptions.targetProfilePath = options.targetProfilePath;
            shellOptions.sourceUsername = options.sourceUsername;
            shellOptions.targetUsername = options.targetUsername;
            shellOptions.preserveNetworkRedirections = options.preserveNetworkRedirections;
            shellOptions.createMissingFolders = options.createFolders;

            ShellFolderRedirector redirector;
            if (redirector.Initialize(shellOptions)) {
                result.shellResult = redirector.RedirectFoldersInHive(hivePath, progress);
            }
        }

        // Update environment variables
        if (options.updateEnvironment) {
            auto newEnv = EnvironmentVariableManager::CalculateMigratedEnvironment(
                options.targetProfilePath,
                options.targetUsername,
                options.targetDomain);
            
            result.environmentUpdated = EnvironmentVariableManager::WriteToHive(hivePath, newEnv);
        }

        // Create folder structure
        if (options.createFolders) {
            ShellFolderRedirector redirector;
            ShellRedirectionOptions shellOptions;
            shellOptions.targetProfilePath = options.targetProfilePath;
            redirector.Initialize(shellOptions);
            redirector.CreateFolderStructure(options.targetProfilePath);
        }

        result.success = result.shellResult.success;
        return result;
    }

    ProfileFolderMigration::MigrationResult ProfileFolderMigration::MigrateFolders(
        const MigrationOptions& options,
        ShellRedirectionProgress progress) {
        
        MigrationResult result;
        
        // Get NTUSER.DAT path
        std::wstring hivePath = options.sourceProfilePath + L"\\NTUSER.DAT";
        
        if (!PathFileExistsW(hivePath.c_str())) {
            result.errorMessage = L"NTUSER.DAT not found in profile path";
            return result;
        }
        
        return MigrateFoldersOffline(hivePath, options, progress);
    }

} // namespace MigrationTool

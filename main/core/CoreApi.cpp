// ============================================================================
// CoreApi.cpp - Core Migration Engine API
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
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

#include "../header/CoreApi.hpp"
#include "../header/Common.hpp"
#include "../header/ProfileManager.hpp"
#include "../header/VssHelper.hpp"
#include "../header/Privileges.hpp"
#include "../header/ErrorHandling.hpp"
#include "../header/Logging.hpp"

#include <memory>
#include <algorithm>
#include <format>
#include <Windows.h>
#include <Lm.h>

#pragma comment(lib, "netapi32.lib")

namespace MigrationTool {

    // ========================================================================
    // Helper Functions
    // ========================================================================

    std::wstring ProfileStatusToString(ProfileStatus status) {
        switch (status) {
        case ProfileStatus::Active:       return L"Active";
        case ProfileStatus::Inactive:     return L"Inactive";
        case ProfileStatus::Domain:       return L"Domain";
        case ProfileStatus::DomainCached: return L"Domain (Cached)";
        case ProfileStatus::NeverOpened:  return L"Never Opened";
        case ProfileStatus::Orphaned:     return L"Orphaned";
        case ProfileStatus::Special:      return L"Special";
        default:                          return L"Unknown";
        }
    }

    static bool IsDomainSID(const std::wstring& sid) {
        // Domain SIDs start with S-1-5-21-
        return sid.length() > 9 && sid.substr(0, 9) == L"S-1-5-21-";
    }

    static bool IsSpecialAccount(const std::wstring& sid) {
        // System accounts: S-1-5-18 (SYSTEM), S-1-5-19 (LOCAL SERVICE), S-1-5-20 (NETWORK SERVICE)
        if (sid == L"S-1-5-18" || sid == L"S-1-5-19" || sid == L"S-1-5-20") return true;
        
        // Built-in accounts: S-1-5-21-...-500 (Administrator), S-1-5-21-...-501 (Guest)
        if (sid.find(L"-500") != std::wstring::npos || sid.find(L"-501") != std::wstring::npos) {
            return true;
        }
        
        return false;
    }

    static std::wstring ExtractDomainFromPath(const std::wstring& path) {
        // Try to extract domain from path like C:\Users\DOMAIN\username
        size_t usersPos = path.find(L"\\Users\\");
        if (usersPos != std::wstring::npos) {
            std::wstring after = path.substr(usersPos + 7);
            size_t nextSlash = after.find(L'\\');
            if (nextSlash != std::wstring::npos) {
                std::wstring segment = after.substr(0, nextSlash);
                // Check if looks like a domain (uppercase, no spaces)
                if (::iswupper(segment[0])) {
                    return segment;
                }
            }
        }
        return L"";
    }

    static ProfileStatus DetermineProfileStatus(
        const std::wstring& sid,
        const std::wstring& path,
        bool hasLocalProfile,
        int64_t lastUseTime) {
        
        // Check if special account
        if (IsSpecialAccount(sid)) {
            return ProfileStatus::Special;
        }

        // Check if never opened
        if (!hasLocalProfile || lastUseTime == 0) {
            return ProfileStatus::NeverOpened;
        }

        // Check if domain account
        bool isDomain = IsDomainSID(sid);
        
        // Determine if active (used in last 30 days)
        FILETIME ft;
        GetSystemTimeAsFileTime(&ft);
        ULARGE_INTEGER now;
        now.LowPart = ft.dwLowDateTime;
        now.HighPart = ft.dwHighDateTime;
        
        const int64_t thirtyDaysInFileTime = 30LL * 24 * 60 * 60 * 10000000;
        
        if (isDomain) {
            if (now.QuadPart - lastUseTime < thirtyDaysInFileTime) {
                return ProfileStatus::DomainCached;
            }
            return ProfileStatus::Domain;
        }

        if (now.QuadPart - lastUseTime < thirtyDaysInFileTime) {
            return ProfileStatus::Active;
        }

        return ProfileStatus::Inactive;
    }

    static uint64_t EstimateProfileSize(const std::wstring& path) {
        try {
            if (!std::filesystem::exists(path)) return 0;
            
            uint64_t totalSize = 0;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(
                path, std::filesystem::directory_options::skip_permission_denied)) {
                try {
                    if (entry.is_regular_file()) {
                        totalSize += entry.file_size();
                    }
                } catch (...) {}
            }
            return totalSize;
        } catch (...) {
            return 0;
        }
    }

    // ========================================================================
    // RAII Registry Key
    // ========================================================================

    class RegistryKey {
    public:
        explicit RegistryKey(HKEY key = nullptr) : m_key(key) {}
        ~RegistryKey() { Close(); }

        RegistryKey(const RegistryKey&) = delete;
        RegistryKey& operator=(const RegistryKey&) = delete;
        
        RegistryKey(RegistryKey&& other) noexcept : m_key(other.m_key) {
            other.m_key = nullptr;
        }
        
        RegistryKey& operator=(RegistryKey&& other) noexcept {
            if (this != &other) {
                Close();
                m_key = other.m_key;
                other.m_key = nullptr;
            }
            return *this;
        }

        void Close() {
            if (m_key) {
                RegCloseKey(m_key);
                m_key = nullptr;
            }
        }

        HKEY Get() const { return m_key; }
        HKEY* GetAddress() { return &m_key; }
        explicit operator bool() const { return m_key != nullptr; }

    private:
        HKEY m_key;
    };

    // ========================================================================
    // Implementation Structure
    // ========================================================================

    struct CoreApi::Impl {
        std::unique_ptr<VssHelper> vss;
        std::unique_ptr<ProfileManager> profileMgr;
        bool isInitialized = false;
        bool vssAvailable = false;
        ProgressCallback progressCallback;

        Impl() 
            : vss(std::make_unique<VssHelper>())
            , profileMgr(std::make_unique<ProfileManager>()) {}
    };

    // ========================================================================
    // CoreApi Implementation
    // ========================================================================

    CoreApi::CoreApi() : m_impl(std::make_unique<Impl>()) {}

    CoreApi::~CoreApi() {
        Shutdown();
    }

    void CoreApi::SetProgressCallback(ProgressCallback callback) {
        m_impl->progressCallback = callback;
        if (m_impl->profileMgr) {
            m_impl->profileMgr->SetProgressCallback(callback);
        }
    }

    bool CoreApi::Initialize() {
        if (m_impl->isInitialized) return true;

        OwLog::Info(L"Initializing CoreApi", L"CoreApi");

        // Enable system privileges
        if (!OwSecurity::EnableCorePrivileges()) {
            OwLog::Warn(L"Could not enable all core privileges", L"CoreApi");
        }

        // Initialize VSS (non-fatal if fails)
        try {
            m_impl->vss->InitializeAndSnapshot(L"C:");
            m_impl->vssAvailable = true;
            OwLog::Success(L"VSS initialized successfully", L"CoreApi");
        }
        catch (const std::exception&) {
            m_impl->vssAvailable = false;
            OwLog::Warn(L"VSS unavailable - running in degraded mode", L"CoreApi");
        }

        m_impl->isInitialized = true;
        OwLog::Success(L"CoreApi initialized", L"CoreApi");
        return true;
    }

    void CoreApi::Shutdown() {
        if (m_impl->isInitialized) {
            OwLog::Info(L"Shutting down CoreApi", L"CoreApi");
            m_impl->isInitialized = false;
        }
    }

    std::vector<UserProfile> CoreApi::ScanProfiles() {
        std::vector<UserProfile> profiles;
        profiles.reserve(20);

        OwLog::Info(L"Scanning user profiles (enhanced detection)", L"Discovery");

        RegistryKey hKey;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList",
            0, KEY_READ, hKey.GetAddress()) != ERROR_SUCCESS) {
            OwLog::Error(L"Failed to open ProfileList registry", L"Discovery");
            return profiles;
        }

        DWORD index = 0;
        wchar_t subkeyName[256];
        DWORD subkeyNameLen;

        while (true) {
            subkeyNameLen = _countof(subkeyName);
            if (RegEnumKeyExW(hKey.Get(), index++, subkeyName, &subkeyNameLen,
                nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;

            // Only process user SIDs (S-1-5-21-...) and some special ones
            if (wcsncmp(subkeyName, L"S-1-5-", 6) != 0) continue;

            RegistryKey hSubKey;
            if (RegOpenKeyExW(hKey.Get(), subkeyName, 0, KEY_READ, 
                hSubKey.GetAddress()) != ERROR_SUCCESS) continue;

            UserProfile profile;
            profile.sid = subkeyName;
            profile.isDomain = IsDomainSID(profile.sid);

            // Get profile path
            wchar_t profilePath[MAX_PATH] = {0};
            DWORD pathLen = sizeof(profilePath);
            DWORD pathType = 0;

            if (RegQueryValueExW(hSubKey.Get(), L"ProfileImagePath", nullptr, &pathType,
                reinterpret_cast<LPBYTE>(profilePath), &pathLen) == ERROR_SUCCESS 
                && (pathType == REG_EXPAND_SZ || pathType == REG_SZ)) {
                
                // Expand environment variables if needed
                wchar_t expandedPath[MAX_PATH];
                if (ExpandEnvironmentStringsW(profilePath, expandedPath, MAX_PATH) > 0) {
                    profile.path = expandedPath;
                } else {
                    profile.path = profilePath;
                }
            }

            // Check if profile folder exists
            profile.hasLocalProfile = !profile.path.empty() && std::filesystem::exists(profile.path);

            // Extract username from path
            if (!profile.path.empty()) {
                size_t lastSlash = profile.path.find_last_of(L"\\/");
                if (lastSlash != std::wstring::npos && lastSlash + 1 < profile.path.length()) {
                    profile.username = profile.path.substr(lastSlash + 1);
                }
            }

            // Get last use time
            DWORD lastUseTimeLow = 0, lastUseTimeHigh = 0;
            DWORD dataSize = sizeof(DWORD);
            RegQueryValueExW(hSubKey.Get(), L"LocalProfileLoadTimeLow", nullptr, nullptr,
                reinterpret_cast<LPBYTE>(&lastUseTimeLow), &dataSize);
            RegQueryValueExW(hSubKey.Get(), L"LocalProfileLoadTimeHigh", nullptr, nullptr,
                reinterpret_cast<LPBYTE>(&lastUseTimeHigh), &dataSize);
            
            ULARGE_INTEGER uli;
            uli.LowPart = lastUseTimeLow;
            uli.HighPart = lastUseTimeHigh;
            profile.lastUseTime = uli.QuadPart;

            // Check if registry hive is loaded
            RegistryKey hUserHive;
            std::wstring hivePath = L"HKU\\" + profile.sid;
            profile.isLoaded = (RegOpenKeyExW(HKEY_USERS, profile.sid.c_str(), 
                0, KEY_READ, hUserHive.GetAddress()) == ERROR_SUCCESS);

            // Extract domain name if domain account
            if (profile.isDomain && profile.hasLocalProfile) {
                profile.domainName = ExtractDomainFromPath(profile.path);
            }

            // Determine profile status
            profile.status = DetermineProfileStatus(
                profile.sid, profile.path, profile.hasLocalProfile, profile.lastUseTime);

            // Skip special accounts unless they have profiles
            if (profile.status == ProfileStatus::Special && !profile.hasLocalProfile) {
                continue;
            }

            // Skip if no username could be determined
            if (profile.username.empty()) continue;

            // Estimate profile size (can be slow, do this last)
            if (profile.hasLocalProfile) {
                profile.profileSize = EstimateProfileSize(profile.path);
            }

            OwLog::Debug(std::format(L"Found profile: {} [{}]", profile.username, 
                ProfileStatusToString(profile.status)), L"Discovery");
            
            profiles.push_back(std::move(profile));
        }

        // Sort profiles: Active first, then by username
        std::sort(profiles.begin(), profiles.end(), 
            [](const UserProfile& a, const UserProfile& b) {
                if (a.status != b.status) {
                    return static_cast<int>(a.status) < static_cast<int>(b.status);
                }
                return _wcsicmp(a.username.c_str(), b.username.c_str()) < 0;
            });

        OwLog::Success(std::format(L"Scan complete: {} profiles found", profiles.size()), L"Discovery");
        return profiles;
    }

    OwResult CoreApi::StartExport(const std::wstring& username, 
                                   const std::wstring& destinationPath) {
        if (!m_impl->isInitialized) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, L"Core not initialized", L"CoreApi") };
        }

        OwLog::Info(std::format(L"Starting export: {} -> {}", username, destinationPath), L"Export");

        VssHelper* vss = m_impl->vssAvailable ? m_impl->vss.get() : nullptr;
        return m_impl->profileMgr->ExportProfile(username, destinationPath, vss);
    }
    
    OwResult CoreApi::StartExport(const std::wstring& username, 
                                   const std::wstring& destinationPath,
                                   const ExportOptions& options) {
        if (!m_impl->isInitialized) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, L"Core not initialized", L"CoreApi") };
        }

        OwLog::Info(std::format(L"Starting export: {} -> {}", username, destinationPath), L"Export");

        VssHelper* vss = m_impl->vssAvailable ? m_impl->vss.get() : nullptr;
        return m_impl->profileMgr->ExportProfile(username, destinationPath, vss, options);
    }

    OwResult CoreApi::StartImport(const std::wstring& archivePath, 
                                   const std::wstring& destinationUser) {
        if (!m_impl->isInitialized) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, L"Core not initialized", L"CoreApi") };
        }

        OwLog::Info(std::format(L"Starting import: {} -> {}", archivePath, destinationUser), L"Import");
        
        return m_impl->profileMgr->ImportProfile(archivePath, destinationUser);
    }
    
    OwResult CoreApi::StartImport(const std::wstring& archivePath, 
                                   const std::wstring& destinationUser,
                                   const ImportOptions& options) {
        if (!m_impl->isInitialized) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, L"Core not initialized", L"CoreApi") };
        }

        OwLog::Info(std::format(L"Starting import: {} -> {}", archivePath, destinationUser), L"Import");
        
        return m_impl->profileMgr->ImportProfile(archivePath, destinationUser, options);
    }

} // namespace MigrationTool
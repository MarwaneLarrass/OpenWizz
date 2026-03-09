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

#include "../include/CoreApi.hpp"
#include "../include/Common.hpp"
#include "../include/ProfileManager.hpp"
#include "../include/VssHelper.hpp"
#include "../include/Privileges.hpp"
#include "../include/ErrorHandling.hpp"
#include "../include/Logging.hpp"
#include "../include/OperationLogger.hpp"
#include "../include/DomainResolutionCache.hpp"

#include <memory>
#include <algorithm>
#include <format>
#include <Windows.h>
#include <Lm.h>
#include <sddl.h>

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

    static bool IsDomainSID(std::wstring_view sid) {
        // Domain SIDs start with S-1-5-21-
        return sid.starts_with(L"S-1-5-21-");
    }

    /// <summary>
    /// Check if the account is an Azure AD (Entra ID) account
    /// Azure AD accounts typically:
    /// - Have domain "AzureAD"
    /// - Have email-style usernames (user@domain.com)
    /// - SIDs with specific Azure patterns
    /// </summary>
    static bool IsAzureADAccount(const std::wstring& domain, std::wstring_view username, std::wstring_view profilePath) {
        // Check domain name
        if (_wcsicmp(domain.c_str(), L"AzureAD") == 0) {
            return true;
        }

        // Check for email-style username (contains @)
        if (username.contains(L'@')) {
            return true;
        }

        // Check profile path for Azure AD patterns (merged guard)
        // Azure AD accounts often have paths like C:\Users\user_domain.com
        if (!profilePath.empty() &&
            profilePath.contains(L"_") &&
            (profilePath.contains(L".com") || profilePath.contains(L".onmicrosoft"))) {
            return true;
        }

        return false;
    }

    static bool IsSpecialAccount(const std::wstring& sid) {
        // System accounts: S-1-5-18 (SYSTEM), S-1-5-19 (LOCAL SERVICE), S-1-5-20 (NETWORK SERVICE)
        if (sid == L"S-1-5-18" || sid == L"S-1-5-19" || sid == L"S-1-5-20") return true;
        
        // Built-in accounts: S-1-5-21-...-500 (Administrator), S-1-5-21-...-501 (Guest)
        // These are identified by the RID (last component) being 500 or 501
        if (sid.ends_with(L"-500") || sid.ends_with(L"-501")) {
            return true;
        }
        
        return false;
    }

    /// <summary>
    /// Resolve account name and domain from SID string using cached lookup
    /// This properly handles domain accounts and returns the actual domain name
    /// With graceful handling when DC is unreachable
    /// </summary>

    // Helper: determine account type after LookupAccountSid succeeds (S3776 extraction)
    static void DetermineAccountType(
        std::wstring& outDomain,
        const std::wstring& outUsername,
        const std::wstring& profilePath,
        bool& outIsDomainAccount)
    {
        std::array<wchar_t, MAX_COMPUTERNAME_LENGTH + 1> computerName{};
        DWORD size = static_cast<DWORD>(computerName.size());
        if (!GetComputerNameW(computerName.data(), &size)) {
            outIsDomainAccount = IsAzureADAccount(outDomain, outUsername, profilePath);
            return;
        }
        if (IsAzureADAccount(outDomain, outUsername, profilePath)) {
            outIsDomainAccount = true;
            if (outDomain.empty() || _wcsicmp(outDomain.c_str(), computerName.data()) == 0) {
                outDomain = L"AzureAD";
            }
        } else {
            outIsDomainAccount = (_wcsicmp(outDomain.c_str(), computerName.data()) != 0 &&
                                   outDomain != L"NT AUTHORITY" &&
                                   outDomain != L"BUILTIN");
        }
    }

    static bool ResolveAccountFromSid(const std::wstring& sidStr, 
                                       std::wstring& outUsername, 
                                       std::wstring& outDomain,
                                       bool& outIsDomainAccount,
                                       const std::wstring& profilePath = L"") {
        // Use cached resolution if available
        if (DomainCache::IsInitialized()) {
            auto* cache = DomainCache::Instance();
            if (cache) {
                CachedAccountInfo info = cache->ResolveAccount(sidStr, profilePath);
                
                if (info.lookupSucceeded || !info.username.empty()) {
                    outUsername = info.username;
                    outDomain = info.domain;
                    outIsDomainAccount = info.isDomainAccount;
                    return true;
                }
                
                // Log detailed failure for diagnostics
                if (info.lastError != 0) {
                    auto* logger = OpLogger::Import();
                    if (logger) {
                        logger->Debug(std::format(L"Cached lookup failed for SID: {}, Error: {}",
                            sidStr, info.lastError), L"CoreApi");
                    }
                }
                return false;
            }
        }
        
        // Fallback to direct lookup if cache not initialized
        PSID pSid = nullptr;
        if (!ConvertStringSidToSidW(sidStr.c_str(), &pSid)) {
            DWORD err = GetLastError();
            OwLog::Debug(std::format(L"ConvertStringSidToSidW failed for {}, error: {}", sidStr, err), L"CoreApi");
            return false;
        }

        // Use RAII for cleanup
        struct SidDeleter {
            void operator()(PSID p) const { if (p) LocalFree(p); }
        };
        std::unique_ptr<void, SidDeleter> scopedSid(pSid);

        std::array<wchar_t, 256> nameBuf{};
        DWORD cchName = static_cast<DWORD>(nameBuf.size());
        std::array<wchar_t, 256> domainBuf{};
        DWORD cchDomain = static_cast<DWORD>(domainBuf.size());

        if (SID_NAME_USE sidUse{};
            LookupAccountSidW(nullptr, pSid, nameBuf.data(), &cchName, domainBuf.data(), &cchDomain, &sidUse)) {
            outUsername = nameBuf.data();
            outDomain = domainBuf.data();
            DetermineAccountType(outDomain, outUsername, profilePath, outIsDomainAccount);
            return true;
        }
        
        // Log the error for diagnostics
        DWORD err = GetLastError();
        OwLog::Debug(std::format(L"LookupAccountSidW failed for {}, error: {}", sidStr, err), L"CoreApi");
        
        // Try fallback from path
        if (!profilePath.empty()) {
            size_t lastSlash = profilePath.find_last_of(L"\\/");
            if (lastSlash != std::wstring::npos && lastSlash + 1 < profilePath.length()) {
                outUsername = profilePath.substr(lastSlash + 1);
                outDomain = L"";
                outIsDomainAccount = false;
                OwLog::Debug(L"Using fallback username from path: " + outUsername, L"CoreApi");
                return true;
            }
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
        [[maybe_unused]] const std::wstring& path,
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

    // Helper for EstimateProfileSize: safely query a single entry size (S1141 extraction)
    static uint64_t SafeEntrySize(const std::filesystem::directory_entry& entry) noexcept {
        try {
            return entry.is_regular_file() ? entry.file_size() : 0ULL;
        } catch (const std::filesystem::filesystem_error&) {
            return 0ULL; // permission denied or stale handle
        }
    }

    static uint64_t EstimateProfileSize(const std::filesystem::path& path) {
        try {
            if (!std::filesystem::exists(path)) return 0;

            uint64_t totalSize = 0;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(
                path, std::filesystem::directory_options::skip_permission_denied)) {
                totalSize += SafeEntrySize(entry);
            }
            return totalSize;
        } catch (const std::filesystem::filesystem_error&) {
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
        std::unique_ptr<VssHelper> vss = std::make_unique<VssHelper>();
        std::unique_ptr<ProfileManager> profileMgr = std::make_unique<ProfileManager>();
        bool isInitialized = false;
        bool vssAvailable = false;
        ProgressCallback progressCallback;
        std::wstring logDirectory;
    };

    // ========================================================================
    // CoreApi Implementation
    // ========================================================================

    CoreApi::CoreApi() : m_impl(std::make_unique<Impl>()) {}

    CoreApi::~CoreApi() {
        Shutdown();
    }

    void CoreApi::SetProgressCallback(const ProgressCallback& callback) {
        m_impl->progressCallback = callback;
        if (m_impl->profileMgr) {
            m_impl->profileMgr->SetProgressCallback(callback);
        }
    }

    bool CoreApi::Initialize() {
        if (m_impl->isInitialized) return true;

        OwLog::Info(L"Initializing CoreApi", L"CoreApi");

        // =====================================================================
        // Initialize operation logging system
        // Creates log files for import/export/compression/useraccount
        // =====================================================================
        try {
            // Get application directory
            std::array<wchar_t, MAX_PATH> exePath{};
            if (GetModuleFileNameW(nullptr, exePath.data(), MAX_PATH) > 0) {
                std::wstring exeDir(exePath.data());
                if (size_t pos = exeDir.find_last_of(L"\\/"); pos != std::wstring::npos) {
                    exeDir = exeDir.substr(0, pos);
                }
                m_impl->logDirectory = exeDir + L"\\logs";
            } else {
                m_impl->logDirectory = L".\\logs";
            }

            // Ensure logs directory exists
            std::filesystem::create_directories(m_impl->logDirectory);

            // Initialize operation loggers
            OpLogger::Initialize(m_impl->logDirectory);

            if (OpLogger::IsInitialized()) {
                OwLog::Success(std::format(L"Operation logging initialized: {}", m_impl->logDirectory), L"CoreApi");
                OpLogger::Import()->Info(L"CoreApi initialized - import log ready", L"CoreApi");
                OpLogger::Export()->Info(L"CoreApi initialized - export log ready", L"CoreApi");
                OpLogger::Compression()->Info(L"CoreApi initialized - compression log ready", L"CoreApi");
                OpLogger::UserAccount()->Info(L"CoreApi initialized - user account log ready", L"CoreApi");
            }
        }
        catch (const std::filesystem::filesystem_error& ex) {
            OwLog::Warn(std::format(L"Could not initialize operation logging: {}",
                std::wstring(ex.what(), ex.what() + strlen(ex.what()))), L"CoreApi");
        }

        // =====================================================================
        // Initialize domain resolution cache
        // This improves performance and handles DC unreachable scenarios
        // =====================================================================
        try {
            DomainCache::Initialize(std::chrono::seconds(300)); // 5 minute TTL
            if (DomainCache::IsInitialized()) {
                OwLog::Success(L"Domain resolution cache initialized", L"CoreApi");
                if (OpLogger::IsInitialized()) {
                    OpLogger::Import()->Info(L"Domain cache initialized - SID lookups will be cached", L"CoreApi");
                }
            }
        }
        catch (const std::system_error& ex) {
            OwLog::Warn(std::format(L"Could not initialize domain cache: {}",
                std::wstring(ex.what(), ex.what() + strlen(ex.what()))), L"CoreApi");
        }

        // Enable system privileges
        if (!OwSecurity::EnableCorePrivileges()) {
            OwLog::Warn(L"Could not enable all core privileges", L"CoreApi");
            if (OpLogger::IsInitialized()) {
                OpLogger::Import()->Warn(L"Could not enable all core privileges - some operations may fail", L"CoreApi");
            }
        }

        // Initialize VSS (non-fatal if fails)
        try {
            m_impl->vss->InitializeAndSnapshot(L"C:");
            m_impl->vssAvailable = true;
            OwLog::Success(L"VSS initialized successfully", L"CoreApi");
            if (OpLogger::IsInitialized()) {
                OpLogger::Export()->Info(L"VSS initialized - can copy locked files", L"CoreApi");
            }
        }
        catch (const std::system_error& ex) {
            m_impl->vssAvailable = false;
            OwLog::Warn(L"VSS unavailable - running in degraded mode", L"CoreApi");
            if (OpLogger::IsInitialized()) {
                OpLogger::Export()->Warn(std::format(L"VSS unavailable: {}",
                    std::wstring(ex.what(), ex.what() + strlen(ex.what()))), L"CoreApi");
            }
        }

        m_impl->isInitialized = true;
        OwLog::Success(L"CoreApi initialized", L"CoreApi");
        
        // Log initialization summary to operation logs
        if (OpLogger::IsInitialized()) {
            std::wstring summary = L"CoreApi initialization complete. VSS: " + 
                std::wstring(m_impl->vssAvailable ? L"Available" : L"Not available") +
                L", Logs: " + m_impl->logDirectory;
            OpLogger::Import()->Info(summary, L"CoreApi");
        }
        
        return true;
    }

    void CoreApi::Shutdown() {
        if (m_impl->isInitialized) {
            OwLog::Info(L"Shutting down CoreApi", L"CoreApi");
            
            // Log cache statistics before shutdown
            if (DomainCache::IsInitialized()) {
                DomainCache::LogStatistics();
                DomainCache::Shutdown();
            }
            
            // Shutdown operation loggers
            if (OpLogger::IsInitialized()) {
                OpLogger::Import()->Info(L"CoreApi shutting down", L"CoreApi");
                OpLogger::Shutdown();
            }
            
            m_impl->isInitialized = false;
        }
    }

    // Helper: read and expand ProfileImagePath from an open SID subkey (S3776 extraction)
    static bool ReadProfilePath(HKEY hSubKey, std::wstring& outPath) {
        std::array<wchar_t, MAX_PATH> profilePath{};
        DWORD pathLen = static_cast<DWORD>(profilePath.size() * sizeof(wchar_t));
        DWORD pathType = 0;

        if (RegQueryValueExW(hSubKey, L"ProfileImagePath", nullptr, &pathType,
            reinterpret_cast<LPBYTE>(profilePath.data()), &pathLen) != ERROR_SUCCESS) {
            return false;
        }
        if (pathType != REG_EXPAND_SZ && pathType != REG_SZ) return false;

        std::array<wchar_t, MAX_PATH> expandedPath{};
        if (ExpandEnvironmentStringsW(profilePath.data(), expandedPath.data(), MAX_PATH) > 0) {
            outPath = expandedPath.data();
        } else {
            outPath = profilePath.data();
        }

        // Strip trailing path separators stored in the registry
        while (!outPath.empty() && (outPath.back() == L'\\' || outPath.back() == L'/')) {
            outPath.pop_back();
        }
        return true;
    }

    std::vector<UserProfile> CoreApi::ScanProfiles() const {
        std::vector<UserProfile> profiles;

        OwLog::Info(L"Scanning user profiles (enhanced detection)", L"Discovery");

        RegistryKey hKey;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList",
            0, KEY_READ, hKey.GetAddress()) != ERROR_SUCCESS) {
            OwLog::Error(L"Failed to open ProfileList registry", L"Discovery");
            return profiles;
        }

        // Reserve using the real sub-key count to avoid reallocations.
        {
            DWORD dwSubKeys = 0;
            if (RegQueryInfoKeyW(hKey.Get(), nullptr, nullptr, nullptr, &dwSubKeys,
                    nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS
                && dwSubKeys > 0) {
                profiles.reserve(dwSubKeys);
            } else {
                profiles.reserve(8);
            }
        }

        // Read ProfilesDirectory once from the already-open key.
        // This replaces the per-SID registry open that was inside the loop.
        wchar_t profilesRoot[MAX_PATH]{};
        {
            wchar_t raw[MAX_PATH]{};
            DWORD cb = sizeof(raw), type = 0;
            if (RegQueryValueExW(hKey.Get(), L"ProfilesDirectory", nullptr, &type,
                    reinterpret_cast<LPBYTE>(raw), &cb) == ERROR_SUCCESS) {
                if (type == REG_EXPAND_SZ)
                    ExpandEnvironmentStringsW(raw, profilesRoot, MAX_PATH);
                else
                    wcsncpy_s(profilesRoot, raw, _TRUNCATE);
            }
            size_t len = wcsnlen(profilesRoot, MAX_PATH);
            while (len > 0 && (profilesRoot[len-1] == L'\\' || profilesRoot[len-1] == L'/'))
                profilesRoot[--len] = L'\0';
        }
        const size_t profilesRootLen = wcsnlen(profilesRoot, MAX_PATH);

        DWORD index = 0;
        std::array<wchar_t, 256> subkeyName{};
        DWORD subkeyNameLen;

        while (true) {
            subkeyNameLen = static_cast<DWORD>(subkeyName.size());
            LSTATUS enumStatus = RegEnumKeyExW(hKey.Get(), index++, subkeyName.data(), &subkeyNameLen,
                nullptr, nullptr, nullptr, nullptr);
            if (enumStatus != ERROR_SUCCESS) break;

            // Only process user SIDs (S-1-5-21-...) and some special ones
            if (wcsncmp(subkeyName.data(), L"S-1-5-", 6) != 0) continue;

            RegistryKey hSubKey;
            if (RegOpenKeyExW(hKey.Get(), subkeyName.data(), 0, KEY_READ, 
                hSubKey.GetAddress()) != ERROR_SUCCESS) continue;

            UserProfile profile;
            profile.sid = subkeyName.data();

            // Get profile path via extracted helper
            if (!ReadProfilePath(hSubKey.Get(), profile.path)) continue;

            // Skip profiles whose path is not under the standard profiles root.
            // profilesRoot was read once before this loop.
            if (profilesRootLen > 0) {
                bool isValid = _wcsnicmp(profile.path.c_str(), profilesRoot, profilesRootLen) == 0
                           && profile.path.size() > profilesRootLen
                           && profile.path[profilesRootLen] == L'\\';
                if (isValid) {
                    auto rest = profile.path.substr(profilesRootLen + 1);
                    auto pos  = rest.find(L'\\');
                    isValid   = (pos == std::wstring::npos || pos == rest.size() - 1);
                }
                if (!isValid) continue;
            }

            // Check if profile folder exists
            profile.hasLocalProfile = !profile.path.empty() && std::filesystem::exists(profile.path);

            // =====================================================================
            // ENHANCED: Resolve username and domain using cached lookup
            // Gracefully handles DC unreachable scenarios with fallback
            // =====================================================================
            std::wstring resolvedUsername;
            std::wstring resolvedDomain;
            bool resolvedIsDomain = false;
            
            if (ResolveAccountFromSid(profile.sid, resolvedUsername, resolvedDomain, 
                                       resolvedIsDomain, profile.path)) {
                profile.username = resolvedUsername;
                profile.domainName = resolvedDomain;
                profile.isDomain = resolvedIsDomain;
            } else {
                // Fallback: Extract username from path
                if (!profile.path.empty()) {
                    size_t lastSlash = profile.path.find_last_of(L"\\/");
                    if (lastSlash != std::wstring::npos && lastSlash + 1 < profile.path.length()) {
                        profile.username = profile.path.substr(lastSlash + 1);
                    }
                }
                profile.isDomain = IsDomainSID(profile.sid);
                profile.domainName = L"";
                
                // Log for diagnostics
                OwLog::Debug(L"Could not resolve SID " + profile.sid + 
                    L", using fallback username: " + profile.username, L"Discovery");
            }

            // Get last use time
            DWORD lastUseTimeLow = 0;
            DWORD lastUseTimeHigh = 0;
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

            OwLog::Debug(std::format(L"Found profile: {} [{}] Domain: {}", 
                profile.username, 
                ProfileStatusToString(profile.status),
                profile.isDomain ? profile.domainName : L"Local"), L"Discovery");
            
            profiles.push_back(std::move(profile));
        }

        // Sort profiles: Active first, then by username
        std::sort(profiles.begin(), profiles.end(), 
            [](const UserProfile& a, const UserProfile& b) {
                if (a.status != b.status) {
                    return std::to_underlying(a.status) < std::to_underlying(b.status);
                }
                return _wcsicmp(a.username.c_str(), b.username.c_str()) < 0;
            });

        OwLog::Success(std::format(L"Scan complete: {} profiles found", profiles.size()), L"Discovery");
        
        // Log cache statistics after scan
        if (DomainCache::IsInitialized()) {
            DomainCache::LogStatistics();
        }
        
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

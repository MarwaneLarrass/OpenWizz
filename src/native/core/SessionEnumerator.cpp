// ============================================================================
// SessionEnumerator.cpp - OpenWizz component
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
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================
#include "../include/SessionEnumerator.hpp"
#include "../include/ErrorHandling.hpp"
#include <iostream>
#include <sddl.h>
#include <filesystem>
#include <algorithm>
#include <WtsApi32.h>
#pragma comment(lib, "Wtsapi32.lib")

namespace fs = std::filesystem;

namespace MigrationTool {

    // =========================================================
    // Helpers RAII locaux
    // =========================================================
    class ScopedRegKey {
    public:
        ScopedRegKey() = default;
        ~ScopedRegKey() { if (m_hKey) RegCloseKey(m_hKey); }
        ScopedRegKey(const ScopedRegKey&) = delete;
        ScopedRegKey& operator=(const ScopedRegKey&) = delete;
        HKEY* GetAddress() { return &m_hKey; }
        explicit operator HKEY() const { return m_hKey; }
        [[nodiscard]] bool IsValid() const { return m_hKey != nullptr; }
    private:
        HKEY m_hKey = nullptr;
    };

    class ScopedLocalFree {
    public:
        explicit ScopedLocalFree(HLOCAL ptr) : m_ptr(ptr) {}
        ~ScopedLocalFree() { if (m_ptr) LocalFree(m_ptr); }
        ScopedLocalFree(const ScopedLocalFree&) = delete;
        ScopedLocalFree& operator=(const ScopedLocalFree&) = delete;
    private:
        HLOCAL m_ptr;
    };

    class ScopedWtsFree {
    public:
        explicit ScopedWtsFree(WTS_SESSION_INFOW* ptr) : m_ptr(ptr) {}
        ~ScopedWtsFree() { if (m_ptr) WTSFreeMemory(m_ptr); }
        ScopedWtsFree(const ScopedWtsFree&) = delete;
        ScopedWtsFree& operator=(const ScopedWtsFree&) = delete;
    private:
        WTS_SESSION_INFOW* m_ptr;
    };

    // =========================================================
    // Implémentation SessionEnumerator
    // =========================================================

    SessionEnumerator::SessionEnumerator() = default;
    SessionEnumerator::~SessionEnumerator() = default;

    // File-local helper: clean registry paths (remove nulls, trailing whitespace/separators)
    static std::wstring CleanPath(const std::wstring& path) {
        std::wstring clean = path;
        // Supprimer les null terminators qui trainent parfois dans le registre
        std::erase(clean, L'\0');

        // Trim trailing whitespace
        while (!clean.empty() && iswspace(clean.back())) {
            clean.pop_back();
        }

        // Trim trailing path separators (registry may store paths with a trailing backslash)
        while (!clean.empty() && (clean.back() == L'\\' || clean.back() == L'/')) {
            clean.pop_back();
        }

        return clean;
    }

    bool SessionEnumerator::ResolveAccountFromSid(const std::wstring& sidStr, std::wstring& outName, std::wstring& outDomain) const {
        PSID pSid = nullptr;
        if (!ConvertStringSidToSidW(sidStr.c_str(), &pSid)) {
            return false;
        }
        ScopedLocalFree scopedSid(pSid);

        // Use stack arrays to avoid heap allocation for typical name sizes.
        wchar_t nameBuf[256]{};
        DWORD cchName = static_cast<DWORD>(std::size(nameBuf));
        wchar_t domainBuf[256]{};
        DWORD cchDomain = static_cast<DWORD>(std::size(domainBuf));
        SID_NAME_USE sidUse;

        if (LookupAccountSidW(nullptr, pSid, nameBuf, &cchName, domainBuf, &cchDomain, &sidUse)) {
            outName   = { nameBuf,   cchName   };
            outDomain = { domainBuf, cchDomain };
            return true;
        }

        return false;
    }

    bool SessionEnumerator::IsSystemProfile(const std::wstring& sidStr, const std::wstring& profilePath) const {
        // Filter well-known system SIDs
        if (sidStr == L"S-1-5-18" ||  // LocalSystem
            sidStr == L"S-1-5-19" ||  // LocalService
            sidStr == L"S-1-5-20") {  // NetworkService
            return true;
        }

        // Filter by path patterns
        std::wstring lowerPath = profilePath;
        std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);

        if (lowerPath.contains(L"\\systemprofile") ||
            lowerPath.contains(L"\\localservice") ||
            lowerPath.contains(L"\\networkservice") ||
            lowerPath.contains(L"\\default") ||
            lowerPath.contains(L"\\public")) {
            return true;
        }

        return false;
    }

    // Helper: classify account as local or domain after SID resolution (S3776 extraction)
    static void ClassifyAccount(
        SessionInfo& info,
        const std::wstring& domain)
    {
        // Cache computer name — it never changes within a process.
        // Static local initialization is thread-safe since C++11.
        static const std::wstring s_computerName = []() -> std::wstring {
            std::array<wchar_t, MAX_COMPUTERNAME_LENGTH + 1> buf{};
            DWORD size = static_cast<DWORD>(buf.size());
            if (GetComputerNameW(buf.data(), &size)) {
                return { buf.data(), size };
            }
            return {};
        }();

        if (s_computerName.empty()) {
            info.accountType  = L"LOCAL";
            info.isLocalAccount = true;
            return;
        }
        if (_wcsicmp(domain.c_str(), s_computerName.c_str()) == 0 ||
            domain == L"NT AUTHORITY" || domain == L"BUILTIN") {
            info.accountType  = L"LOCAL";
            info.isLocalAccount = true;
        } else {
            info.accountType  = L"DOMAIN";
            info.isLocalAccount = false;
        }
    }

    // ---- Helpers extracted from EnumerateProfiles to reduce cognitive complexity (S3776) ----

    /// Read ProfileImagePath from an open profile registry key.
    /// Returns the raw path string and its registry type, or empty on failure.
    static std::wstring ReadProfileImagePath(HKEY hKeyProfile, DWORD& outType) {
        std::wstring pathBuf(MAX_PATH, L'\0');
        auto cbPath = static_cast<DWORD>(pathBuf.size() * sizeof(wchar_t));
        outType = 0;

        if (RegQueryValueExW(hKeyProfile, L"ProfileImagePath", nullptr, &outType,
            reinterpret_cast<LPBYTE>(pathBuf.data()), &cbPath) != ERROR_SUCCESS) { // NOSONAR S3630
            return {};
        }

        if (cbPath == 0 || cbPath >= MAX_PATH * sizeof(wchar_t)) {
            return {};
        }
        pathBuf.resize(cbPath / sizeof(wchar_t));
        while (!pathBuf.empty() && pathBuf.back() == L'\0') {
            pathBuf.pop_back();
        }
        return pathBuf;
    }

    /// Expand environment variables (REG_EXPAND_SZ) and clean the path.
    static std::wstring ExpandAndCleanPath(
        const std::wstring& rawPath,
        DWORD regType)
    {
        if (regType == REG_EXPAND_SZ) {
            std::wstring expanded(MAX_PATH, L'\0');
            DWORD len = ExpandEnvironmentStringsW(rawPath.c_str(), expanded.data(), MAX_PATH);
            if (len != 0 && len <= MAX_PATH) {
                expanded.resize(len > 0 ? len - 1 : 0);
                return CleanPath(expanded);
            }
            return CleanPath(rawPath);
        }
        if (regType == REG_SZ) {
            return CleanPath(rawPath);
        }
        return {};  // Unexpected type
    }

    /// Assign fallback username / domain when SID lookup failed.
    static void AssignAccountFallback(SessionInfo& info) {
        try {
            info.username = fs::path(info.profilePath).filename().wstring();
            if (info.username.empty()) {
                info.username = L"UNKNOWN";
            }
        } catch (...) {
            info.username = L"UNKNOWN";
        }
        info.domain        = L"UNKNOWN";
        info.accountType   = L"UNKNOWN";
        info.isLocalAccount = true;
    }

    // ---- End helpers ----

    std::vector<SessionInfo> SessionEnumerator::EnumerateProfiles() const {
        std::vector<SessionInfo> profiles;
        ScopedRegKey hKeyProfileList;

        LONG lRes = RegOpenKeyExW(
            HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList",
            0, KEY_READ, hKeyProfileList.GetAddress());

        if (lRes != ERROR_SUCCESS || !hKeyProfileList.IsValid()) {
            std::wcerr << L"[ERROR] Cannot open ProfileList key. Error: " << lRes << std::endl;
            return profiles;
        }

        static constexpr DWORD MAX_SUBKEY_NAME = 256;
        std::array<wchar_t, MAX_SUBKEY_NAME> subKeyName{};
        DWORD cchSubKey = 0;
        int internalIdCounter = 1;

        for (DWORD dwIndex = 0; ; ++dwIndex) {
            cchSubKey = MAX_SUBKEY_NAME;
            subKeyName.fill(L'\0');

            lRes = RegEnumKeyExW(
                static_cast<HKEY>(hKeyProfileList), dwIndex,
                subKeyName.data(), &cchSubKey,
                nullptr, nullptr, nullptr, nullptr);

            if (lRes == ERROR_NO_MORE_ITEMS) { break; }
            if (lRes != ERROR_SUCCESS) { continue; }

            std::wstring sidStr(subKeyName.data(), cchSubKey);
            if (sidStr.length() < 10 || !sidStr.starts_with(L"S-1-5-21-")) { continue; }

            ScopedRegKey hKeyProfile;
            if (RegOpenKeyExW(static_cast<HKEY>(hKeyProfileList), subKeyName.data(),
                              0, KEY_READ, hKeyProfile.GetAddress()) != ERROR_SUCCESS
                || !hKeyProfile.IsValid()) {
                continue;
            }

            DWORD regType = 0;
            std::wstring rawPath = ReadProfileImagePath(static_cast<HKEY>(hKeyProfile), regType);
            if (rawPath.empty()) { continue; }

            SessionInfo info;
            info.id  = internalIdCounter++;
            info.sid = sidStr;
            info.profilePath = ExpandAndCleanPath(rawPath, regType);

            if (info.profilePath.empty() || IsSystemProfile(info.sid, info.profilePath)) { continue; }

            try {
                if (!fs::exists(info.profilePath)) { continue; }
            } catch (const fs::filesystem_error&) {
                continue;
            }

            if (ResolveAccountFromSid(info.sid, info.username, info.domain)) {
                ClassifyAccount(info, info.domain);
            } else {
                AssignAccountFallback(info);
            }
            if (info.username.empty() || info.username == L"UNKNOWN") { continue; }

            profiles.emplace_back(std::move(info));
        }

        return profiles;
    }

    std::vector<UserSession> SessionEnumerator::EnumerateActiveSessions() const {
        std::vector<UserSession> sessions;

        WTS_SESSION_INFOW* pSessionInfo = nullptr;
        DWORD count = 0;

        // WTSEnumerateSessions retourne la liste des sessions sur la machine locale
        if (!WTSEnumerateSessionsW(WTS_CURRENT_SERVER_HANDLE, 0, 1, &pSessionInfo, &count)) {
            DWORD error = GetLastError();
            std::wcerr << L"[ERROR] WTSEnumerateSessions failed. Error: " << error << std::endl;
            return sessions;
        }

        ScopedWtsFree scopedSessionInfo(pSessionInfo);

        // Get current session ID once
        DWORD currentSessionId = 0;
        if (!ProcessIdToSessionId(GetCurrentProcessId(), &currentSessionId)) {
            currentSessionId = 0xFFFFFFFF;
        }

        for (DWORD i = 0; i < count; i++) {
            UserSession us;
            us.sessionId        = pSessionInfo[i].SessionId;
            us.state            = pSessionInfo[i].State;
            us.isCurrentSession = (us.sessionId == currentSessionId);

            // Skip Console session (session 0) and Services session
            if (us.sessionId == 0) continue;

            // Récupérer le nom d'utilisateur
            LPWSTR buffer = nullptr;
            DWORD bytes = 0;

            if (WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, us.sessionId, WTSUserName, &buffer, &bytes)) {
                if (buffer && bytes > 0) {
                    us.username = buffer;
                }
                WTSFreeMemory(buffer);
                buffer = nullptr;
            }

            // Skip empty usernames (system sessions)
            if (us.username.empty()) continue;

            // Récupérer le domaine
            if (WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, us.sessionId, WTSDomainName, &buffer, &bytes)
                && buffer && bytes > 0) {
                us.domain = buffer;
            }
            if (buffer) WTSFreeMemory(buffer);

            sessions.emplace_back(std::move(us));
        }

        return sessions;
    }

    bool SessionEnumerator::GetProfileBySid(const std::wstring& sid, SessionInfo& out) const {
        if (sid.empty()) {
            return false;
        }

        // OPTIMIZATION OPPORTUNITY: Cache profiles if this is called frequently
        auto profiles = EnumerateProfiles();

        for (const auto& p : profiles) {
            if (p.sid == sid) {
                out = p;
                return true;
            }
        }

        return false;
    }

} // namespace MigrationTool

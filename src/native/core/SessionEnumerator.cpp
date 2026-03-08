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
        explicit ScopedWtsFree(LPVOID ptr) : m_ptr(ptr) {}
        ~ScopedWtsFree() { if (m_ptr) WTSFreeMemory(m_ptr); }
        ScopedWtsFree(const ScopedWtsFree&) = delete;
        ScopedWtsFree& operator=(const ScopedWtsFree&) = delete;
    private:
        LPVOID m_ptr;
    };

    // =========================================================
    // Implémentation SessionEnumerator
    // =========================================================

    SessionEnumerator::SessionEnumerator() = default;
    SessionEnumerator::~SessionEnumerator() = default;

    std::wstring SessionEnumerator::CleanPath(const std::wstring& path) const {
        std::wstring clean = path;
        // Supprimer les null terminators qui trainent parfois dans le registre
        std::erase(clean, L'\0');

        // Trim trailing whitespace
        while (!clean.empty() && iswspace(clean.back())) {
            clean.pop_back();
        }

        return clean;
    }

    bool SessionEnumerator::ResolveAccountFromSid(const std::wstring& sidStr, std::wstring& outName, std::wstring& outDomain) const {
        PSID pSid = nullptr;
        if (!ConvertStringSidToSidW(sidStr.c_str(), &pSid)) {
            return false;
        }
        ScopedLocalFree scopedSid(pSid); // Auto cleanup

        std::wstring nameBuf(256, L'\0');
        auto cchName = static_cast<DWORD>(nameBuf.size());
        std::wstring domainBuf(256, L'\0');
        auto cchDomain = static_cast<DWORD>(domainBuf.size());
        SID_NAME_USE sidUse;

        if (LookupAccountSidW(nullptr, pSid, nameBuf.data(), &cchName, domainBuf.data(), &cchDomain, &sidUse)) {
            nameBuf.resize(cchName);
            domainBuf.resize(cchDomain);
            outName = nameBuf;
            outDomain = domainBuf;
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

    std::vector<SessionInfo> SessionEnumerator::EnumerateProfiles() {
        std::vector<SessionInfo> profiles;
        ScopedRegKey hKeyProfileList;

        // 1. Ouvrir HKLM\...\ProfileList
        LONG lRes = RegOpenKeyExW(
            HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList",
            0,
            KEY_READ,
            hKeyProfileList.GetAddress()
        );

        if (lRes != ERROR_SUCCESS) {
            std::wcerr << L"[ERROR] Cannot open ProfileList key. Error: " << lRes << std::endl;
            return profiles;
        }

        if (!hKeyProfileList.IsValid()) {
            return profiles;
        }

        DWORD dwIndex = 0;
        static constexpr DWORD MAX_SUBKEY_NAME = 256;
        WCHAR subKeyName[MAX_SUBKEY_NAME];
        DWORD cchSubKey;

        int internalIdCounter = 1;

        // 2. Itérer sur les SIDs
        while (true) {
            cchSubKey = MAX_SUBKEY_NAME;
            ZeroMemory(subKeyName, sizeof(subKeyName));

            lRes = RegEnumKeyExW(static_cast<HKEY>(hKeyProfileList), dwIndex++, subKeyName, &cchSubKey, nullptr, nullptr, nullptr, nullptr);

            if (lRes == ERROR_NO_MORE_ITEMS) break;
            if (lRes != ERROR_SUCCESS) continue;

            std::wstring sidStr = subKeyName;

            // Basic filtering: User accounts typically start with S-1-5-21-
            if (sidStr.length() < 10 || sidStr.find(L"S-1-5-21-") != 0) {
                continue;
            }

            // Ouvrir la sous-clé du profil
            ScopedRegKey hKeyProfile;
            if (RegOpenKeyExW(static_cast<HKEY>(hKeyProfileList), subKeyName, 0, KEY_READ, hKeyProfile.GetAddress()) != ERROR_SUCCESS) {
                continue;
            }

            if (!hKeyProfile.IsValid()) {
                continue;
            }

            std::wstring pathBuf(MAX_PATH, L'\0');
            auto cbPath = static_cast<DWORD>(pathBuf.size() * sizeof(wchar_t));
            DWORD type = 0;

            // Lire ProfileImagePath
            if (RegQueryValueExW(static_cast<HKEY>(hKeyProfile), L"ProfileImagePath", nullptr, &type,
                reinterpret_cast<LPBYTE>(pathBuf.data()), &cbPath) != ERROR_SUCCESS) { // NOSONAR S3630
                continue;
            }

            // CRITICAL FIX: Check if buffer size is valid
            if (cbPath == 0 || cbPath >= MAX_PATH * sizeof(wchar_t)) {
                continue;
            }
            pathBuf.resize(cbPath / sizeof(wchar_t));
            while (!pathBuf.empty() && pathBuf.back() == L'\0') pathBuf.pop_back();

            SessionInfo info;
            info.id = internalIdCounter++;
            info.sid = sidStr;

            // Gérer les chemins avec variables d'environnement (%SystemDrive%)
            std::wstring expandedPath(MAX_PATH, L'\0');
            if (type == REG_EXPAND_SZ) {
                DWORD expandResult = ExpandEnvironmentStringsW(pathBuf.c_str(), expandedPath.data(), MAX_PATH);
                if (expandResult == 0 || expandResult > MAX_PATH) {
                    // Expansion failed, use original
                    info.profilePath = CleanPath(pathBuf);
                }
                else {
                    expandedPath.resize(expandResult > 0 ? expandResult - 1 : 0);
                    info.profilePath = CleanPath(expandedPath);
                }
            }
            else if (type == REG_SZ) {
                info.profilePath = CleanPath(pathBuf);
            }
            else {
                // Unexpected type
                continue;
            }

            // Validate path is not empty after cleaning
            if (info.profilePath.empty()) {
                continue;
            }

            // Filter system profiles BEFORE checking filesystem
            if (IsSystemProfile(info.sid, info.profilePath)) {
                continue;
            }

            // Ne pas lister si le dossier n'existe plus
            try {
                if (!fs::exists(info.profilePath)) {
                    continue;
                }
            }
            catch (const fs::filesystem_error&) {
                // Path might be invalid or inaccessible
                continue;
            }

            // Résoudre le nom d'utilisateur et le domaine proprement via le SID
            if (ResolveAccountFromSid(info.sid, info.username, info.domain)) {
                // Détection Local vs Domaine
                WCHAR computerName[MAX_COMPUTERNAME_LENGTH + 1] = { 0 };
                DWORD size = MAX_COMPUTERNAME_LENGTH + 1;

                if (GetComputerNameW(computerName, &size)) {
                    if (_wcsicmp(info.domain.c_str(), computerName) == 0 ||
                        info.domain == L"NT AUTHORITY" ||
                        info.domain == L"BUILTIN") {
                        info.accountType = L"LOCAL";
                        info.isLocalAccount = true;
                    }
                    else {
                        info.accountType = L"DOMAIN";
                        info.isLocalAccount = false;
                    }
                }
                else {
                    // Failed to get computer name, assume local
                    info.accountType = L"LOCAL";
                    info.isLocalAccount = true;
                }
            }
            else {
                // Fallback : Déduire du chemin (moins fiable mais utile si le DC est HS)
                try {
                    info.username = fs::path(info.profilePath).filename().wstring();
                    if (info.username.empty()) {
                        info.username = L"UNKNOWN";
                    }
                }
                catch (...) {
                    info.username = L"UNKNOWN";
                }
                info.domain = L"UNKNOWN";
                info.accountType = L"UNKNOWN";
                info.isLocalAccount = true; // Assume local when unknown
            }

            // Skip if username is still empty after all attempts
            if (info.username.empty() || info.username == L"UNKNOWN") {
                continue;
            }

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
            currentSessionId = 0xFFFFFFFF; // Invalid marker
        }

        for (DWORD i = 0; i < count; i++) {
            UserSession us;
            us.sessionId = pSessionInfo[i].SessionId;
            us.state = pSessionInfo[i].State;
            us.isCurrentSession = (us.sessionId == currentSessionId);

            // Skip Console session (session 0) and Services session
            if (us.sessionId == 0) {
                continue;
            }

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
            if (us.username.empty()) {
                continue;
            }

            // Récupérer le domaine
            if (WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, us.sessionId, WTSDomainName, &buffer, &bytes)) {
                if (buffer && bytes > 0) {
                    us.domain = buffer;
                }
                WTSFreeMemory(buffer);
            }

            sessions.emplace_back(std::move(us));
        }

        return sessions;
    }

    bool SessionEnumerator::GetProfileBySid(const std::wstring& sid, SessionInfo& out) {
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

} // namespace MigrationTool} // namespace MigrationTool

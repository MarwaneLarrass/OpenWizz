// ============================================================================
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
// ============================================================================

#include "pch.h"
#include "ProfileMigrationExports.h"
#include "CoreApiExports_Security_Internal.hpp"

#include <sddl.h>
#include <aclapi.h>
#include <userenv.h>
#include <string>
#include <vector>
#include <algorithm>
#include <format>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "userenv.lib")

using namespace OpenWizz::Security;

// ============================================================================
// Internal Constants
// ============================================================================

namespace {

constexpr const wchar_t* PROFILE_LIST_KEY =
    L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList";

constexpr const wchar_t* HIVE_TEST_MOUNT = L"OW_PROFMIG_TEST";

// ProfileMigrationPhase values — must match the C# enum
enum class Phase : int32_t {
    NotStarted       = 0,
    IdentityResolution = 1,
    RegistryCleanup  = 2,
    FileSystemAcl    = 3,
    HiveValidation   = 4,
    Completed        = 5,
    Failed           = 6
};

// ============================================================================
// Tiny helpers
// ============================================================================

void AppendWarning(NativeProfileMigResult* r, const wchar_t* msg) noexcept {
    if (!r || !msg) return;
    const size_t cur = wcsnlen(r->Warnings, _countof(r->Warnings));
    const size_t room = _countof(r->Warnings) - cur - 1;
    if (room < 2) return;
    if (cur > 0) r->Warnings[cur] = L'\n';
    wcsncpy_s(r->Warnings + cur + (cur > 0 ? 1 : 0),
              room - (cur > 0 ? 1 : 0),
              msg, _TRUNCATE);
}

// ============================================================================
// Safety: detect if a SID belongs to the currently logged-on process user
// ============================================================================

[[nodiscard]] bool IsCurrentProcessUserSid(const wchar_t* sidString) noexcept {
    if (!sidString || !sidString[0]) return false;

    HANDLE hToken = nullptr;
    if (!::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &hToken))
        return false;

    DWORD needed = 0;
    ::GetTokenInformation(hToken, TokenUser, nullptr, 0, &needed);
    auto buf = std::make_unique<BYTE[]>(needed);
    bool match = false;

    if (::GetTokenInformation(hToken, TokenUser, buf.get(), needed, &needed)) {
        auto* tu = reinterpret_cast<TOKEN_USER*>(buf.get());
        wchar_t* currentSidStr = nullptr;
        if (::ConvertSidToStringSidW(tu->User.Sid, &currentSidStr)) {
            match = (_wcsicmp(sidString, currentSidStr) == 0);
            ::LocalFree(currentSidStr);
        }
    }
    ::CloseHandle(hToken);
    return match;
}

// ============================================================================
// RAII ProfileList backup/restore guard
// Saves the current ProfileImagePath before any modification and restores it
// if the caller signals a rollback (or on destruction if armed).
// ============================================================================

class ProfileListGuard {
public:
    ProfileListGuard(const wchar_t* sidString) noexcept
        : m_armed(false), m_hadKey(false) {
        if (!sidString || !sidString[0]) return;
        m_sidKeyPath = std::wstring(PROFILE_LIST_KEY) + L"\\" + sidString;

        HKEY hKey = nullptr;
        if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE, m_sidKeyPath.c_str(),
                            0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            m_hadKey = true;
            wchar_t buf[MAX_PATH]{};
            DWORD sz = sizeof(buf);
            DWORD type = 0;
            if (::RegQueryValueExW(hKey, L"ProfileImagePath", nullptr, &type,
                                   reinterpret_cast<LPBYTE>(buf), &sz) == ERROR_SUCCESS) {
                m_originalPath.assign(buf);
                m_originalType = type;
            }
            ::RegCloseKey(hKey);
        }
    }

    /// Arm the guard — if Rollback() is not explicitly called, the destructor
    /// will automatically restore on scope exit.
    void Arm() noexcept { m_armed = true; }

    /// Disarm after a successful pipeline run — no rollback needed.
    void Disarm() noexcept { m_armed = false; }

    /// Explicitly restore the original ProfileImagePath (idempotent).
    void Rollback() noexcept {
        if (!m_hadKey || m_originalPath.empty()) return;
        HKEY hKey = nullptr;
        if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE, m_sidKeyPath.c_str(),
                            0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS) {
            ::RegSetValueExW(hKey, L"ProfileImagePath", 0, m_originalType,
                             reinterpret_cast<const BYTE*>(m_originalPath.c_str()),
                             static_cast<DWORD>((m_originalPath.size() + 1) * sizeof(wchar_t)));
            ::RegCloseKey(hKey);
        }
        m_armed = false;
    }

    ~ProfileListGuard() noexcept {
        if (m_armed) Rollback();
    }

    ProfileListGuard(const ProfileListGuard&) = delete;
    ProfileListGuard& operator=(const ProfileListGuard&) = delete;

private:
    std::wstring m_sidKeyPath;
    std::wstring m_originalPath;
    DWORD        m_originalType = REG_EXPAND_SZ;
    bool         m_armed;
    bool         m_hadKey;
};

void Report(
    ProfileMigProgressCallback cb,
    Phase phase,
    int32_t percent,
    const wchar_t* msg) noexcept
{
    if (cb) cb(percent, static_cast<int32_t>(phase), msg);
}

// ============================================================================
// Phase 1 Internals — SID Resolution
// ============================================================================

[[nodiscard]] bool ResolveSidInternal(
    const wchar_t*   accountName,
    const wchar_t*   systemName,    // DC hostname or nullptr
    wchar_t*         sidOut,        // buffer to receive SID string
    size_t           sidOutLen,
    wchar_t*         domainOut,
    size_t           domainOutLen,
    wchar_t*         userOut,
    size_t           userOutLen,
    DWORD*           lastErrorOut) noexcept
{
    if (!accountName || !accountName[0]) {
        if (lastErrorOut) *lastErrorOut = ERROR_INVALID_PARAMETER;
        return false;
    }

    // Two-call pattern: first call determines buffer sizes
    DWORD cbSid    = 0;
    DWORD cchDomain = 0;
    SID_NAME_USE sidUse{};

    ::LookupAccountNameW(systemName, accountName,
                         nullptr, &cbSid,
                         nullptr, &cchDomain, &sidUse);

    if (cbSid == 0) {
        if (lastErrorOut) *lastErrorOut = ::GetLastError();
        return false;
    }

    UniqueLocalPtr sidBuf(::LocalAlloc(LPTR, cbSid), LocalMemoryDeleter{});
    auto domainBuf = std::make_unique<wchar_t[]>(cchDomain + 1);

    if (!sidBuf || !domainBuf) {
        if (lastErrorOut) *lastErrorOut = ERROR_NOT_ENOUGH_MEMORY;
        return false;
    }

    if (!::LookupAccountNameW(systemName, accountName,
                               sidBuf.get(), &cbSid,
                               domainBuf.get(), &cchDomain, &sidUse)) {
        if (lastErrorOut) *lastErrorOut = ::GetLastError();
        return false;
    }

    // Convert binary SID to string
    wchar_t* stringSid = nullptr;
    if (!::ConvertSidToStringSidW(static_cast<PSID>(sidBuf.get()), &stringSid)) {
        if (lastErrorOut) *lastErrorOut = ::GetLastError();
        return false;
    }

    wcsncpy_s(sidOut, sidOutLen, stringSid, _TRUNCATE);
    ::LocalFree(stringSid);

    // Copy domain
    if (domainOut && domainOutLen > 0)
        wcsncpy_s(domainOut, domainOutLen, domainBuf.get(), _TRUNCATE);

    // Extract username from accountName (DOMAIN\user or plain user)
    if (userOut && userOutLen > 0) {
        const wchar_t* slash = wcschr(accountName, L'\\');
        wcsncpy_s(userOut, userOutLen, slash ? slash + 1 : accountName, _TRUNCATE);
    }

    if (lastErrorOut) *lastErrorOut = ERROR_SUCCESS;
    return true;
}

// ============================================================================
// Phase 2 Internals — Registry Cleanup
// ============================================================================

/// Remove [SID].bak sub-key if present. Returns true if it was removed.
[[nodiscard]] bool RemoveBakKey(const wchar_t* sidString) noexcept {
    HKEY hProfileList = nullptr;
    if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE, PROFILE_LIST_KEY,
                        0, KEY_READ | KEY_WRITE, &hProfileList) != ERROR_SUCCESS) {
        return false;
    }

    std::wstring bakName(sidString);
    bakName += L".bak";

    // Check existence first
    HKEY hBak = nullptr;
    bool exists = (::RegOpenKeyExW(hProfileList, bakName.c_str(),
                                   0, KEY_READ, &hBak) == ERROR_SUCCESS);
    if (exists) ::RegCloseKey(hBak);

    bool removed = false;
    if (exists) {
        removed = (::RegDeleteTreeW(hProfileList, bakName.c_str()) == ERROR_SUCCESS);
    }

    ::RegCloseKey(hProfileList);
    return removed;
}

/// Create or update the ProfileList entry — sets ProfileImagePath, RefCount,
/// State, and Flags all to 0/given-path for a clean first-login.
[[nodiscard]] bool EnsureProfileListEntry(
    const wchar_t* sidString,
    const wchar_t* profilePath,
    DWORD* lastErrorOut) noexcept
{
    std::wstring sidKeyPath = std::wstring(PROFILE_LIST_KEY) + L"\\" + sidString;

    HKEY hKey = nullptr;
    DWORD disposition = 0;
    LONG rc = ::RegCreateKeyExW(HKEY_LOCAL_MACHINE, sidKeyPath.c_str(),
                                0, nullptr, REG_OPTION_NON_VOLATILE,
                                KEY_READ | KEY_WRITE, nullptr,
                                &hKey, &disposition);
    if (rc != ERROR_SUCCESS) {
        if (lastErrorOut) *lastErrorOut = static_cast<DWORD>(rc);
        return false;
    }

    // Expand the path (e.g. %SystemDrive%\Users\...)
    std::wstring expandedPath(MAX_PATH, L'\0');
    DWORD expLen = ::ExpandEnvironmentStringsW(
        profilePath,
        expandedPath.data(),
        static_cast<DWORD>(expandedPath.size()));
    const wchar_t* finalPath = (expLen > 0 && expLen < MAX_PATH)
        ? expandedPath.c_str()
        : profilePath;

    // ProfileImagePath
    rc = ::RegSetValueExW(hKey, L"ProfileImagePath", 0, REG_EXPAND_SZ,
                          reinterpret_cast<const BYTE*>(finalPath),
                          static_cast<DWORD>((wcslen(finalPath) + 1) * sizeof(wchar_t)));

    // Zero RefCount, State, Flags
    const DWORD zero = 0;
    ::RegSetValueExW(hKey, L"RefCount", 0, REG_DWORD,
                     reinterpret_cast<const BYTE*>(&zero), sizeof(zero));
    ::RegSetValueExW(hKey, L"State",    0, REG_DWORD,
                     reinterpret_cast<const BYTE*>(&zero), sizeof(zero));
    ::RegSetValueExW(hKey, L"Flags",    0, REG_DWORD,
                     reinterpret_cast<const BYTE*>(&zero), sizeof(zero));

    ::RegCloseKey(hKey);

    if (lastErrorOut) *lastErrorOut = (rc == ERROR_SUCCESS) ? ERROR_SUCCESS
                                                            : static_cast<DWORD>(rc);
    return rc == ERROR_SUCCESS;
}

// ============================================================================
// Phase 3 Internals — Filesystem ACL Update
// ============================================================================

/// Take ownership and apply GENERIC_ALL for target SID + SYSTEM + Admins
/// on a single path. errorOut receives the Win32 error code on failure.
[[nodiscard]] DWORD ApplyAclToPath(
    const wchar_t* path,
    PSID targetSid,
    PSID systemSid,
    PSID adminsSid) noexcept
{
    if (!path || !targetSid || !systemSid || !adminsSid)
        return ERROR_INVALID_PARAMETER;

    // Strip read-only / hidden / system attributes temporarily
    const DWORD originalAttrs = ::GetFileAttributesW(path);
    bool attrsModified = false;
    if (originalAttrs != INVALID_FILE_ATTRIBUTES) {
        constexpr DWORD problematic =
            FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_READONLY;
        if ((originalAttrs & problematic) != 0) {
            DWORD cleaned = originalAttrs & ~problematic;
            if (cleaned == 0) cleaned = FILE_ATTRIBUTE_NORMAL;
            if (::SetFileAttributesW(path, cleaned)) attrsModified = true;
        }
    }

    // Take ownership
    std::wstring pathMut(path);
    DWORD result = ::SetNamedSecurityInfoW(
        pathMut.data(), SE_FILE_OBJECT,
        OWNER_SECURITY_INFORMATION,
        targetSid, nullptr, nullptr, nullptr);

    if (result != ERROR_SUCCESS) {
        if (attrsModified) ::SetFileAttributesW(path, originalAttrs);
        return result;
    }

    // Build ACL: target (GENERIC_ALL), SYSTEM (GENERIC_ALL), Admins (GENERIC_ALL)
    EXPLICIT_ACCESSW ea[3]{};

    ea[0].grfAccessPermissions = GENERIC_ALL;
    ea[0].grfAccessMode        = SET_ACCESS;
    ea[0].grfInheritance       = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
    ea[0].Trustee.TrusteeForm  = TRUSTEE_IS_SID;
    ea[0].Trustee.TrusteeType  = TRUSTEE_IS_USER;
    ea[0].Trustee.ptstrName    = reinterpret_cast<LPWSTR>(targetSid);

    ea[1].grfAccessPermissions = GENERIC_ALL;
    ea[1].grfAccessMode        = SET_ACCESS;
    ea[1].grfInheritance       = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
    ea[1].Trustee.TrusteeForm  = TRUSTEE_IS_SID;
    ea[1].Trustee.TrusteeType  = TRUSTEE_IS_WELL_KNOWN_GROUP;
    ea[1].Trustee.ptstrName    = reinterpret_cast<LPWSTR>(systemSid);

    ea[2].grfAccessPermissions = GENERIC_ALL;
    ea[2].grfAccessMode        = SET_ACCESS;
    ea[2].grfInheritance       = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
    ea[2].Trustee.TrusteeForm  = TRUSTEE_IS_SID;
    ea[2].Trustee.TrusteeType  = TRUSTEE_IS_GROUP;
    ea[2].Trustee.ptstrName    = reinterpret_cast<LPWSTR>(adminsSid);

    PACL pDacl = nullptr;
    DWORD aclErr = ::SetEntriesInAclW(3, ea, nullptr, &pDacl);
    if (aclErr != ERROR_SUCCESS) {
        if (attrsModified) ::SetFileAttributesW(path, originalAttrs);
        return aclErr;
    }

    result = ::SetNamedSecurityInfoW(
        pathMut.data(), SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
        nullptr, nullptr, pDacl, nullptr);

    ::LocalFree(pDacl);
    if (attrsModified && result != ERROR_SUCCESS)
        ::SetFileAttributesW(path, originalAttrs);

    return result;
}

/// Recursively apply ACL to profilePath and all its contents.
/// Returns the count of items successfully processed.
[[nodiscard]] int32_t ApplyAclRecursive(
    const wchar_t* profilePath,
    PSID targetSid,
    PSID systemSid,
    PSID adminsSid) noexcept
{
    int32_t count = 0;

    // Process the root folder first
    if (ApplyAclToPath(profilePath, targetSid, systemSid, adminsSid) == ERROR_SUCCESS)
        ++count;

    // Enumerate children
    std::wstring searchPat = std::wstring(profilePath) + L"\\*";
    WIN32_FIND_DATAW fd{};
    HANDLE hFind = ::FindFirstFileW(searchPat.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) return count;

    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0)
            continue;

        std::wstring child = std::wstring(profilePath) + L"\\" + fd.cFileName;

        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
            continue;   // Skip junction points

        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            count += ApplyAclRecursive(child.c_str(), targetSid, systemSid, adminsSid);
        } else {
            if (ApplyAclToPath(child.c_str(), targetSid, systemSid, adminsSid) == ERROR_SUCCESS)
                ++count;
        }
    } while (::FindNextFileW(hFind, &fd));

    ::FindClose(hFind);
    return count;
}

// ============================================================================
// Phase 4 Internals — Hive Validation
// ============================================================================

[[nodiscard]] bool TryLoadHive(const wchar_t* hivePath) noexcept {
    LONG rc = ::RegLoadKeyW(HKEY_USERS, HIVE_TEST_MOUNT, hivePath);
    if (rc != ERROR_SUCCESS) return false;

    // Immediate unload — ignore unload error (hive is still valid)
    ::RegUnLoadKeyW(HKEY_USERS, HIVE_TEST_MOUNT);
    return true;
}

void RepairHiveLogPermissions(
    const wchar_t* profilePath,
    PSID targetSid,
    PSID systemSid,
    PSID adminsSid) noexcept
{
    const wchar_t* logFiles[] = {
        L"ntuser.dat.LOG",
        L"ntuser.dat.LOG1",
        L"ntuser.dat.LOG2"
    };

    for (const auto* logFile : logFiles) {
        std::wstring fullPath = std::wstring(profilePath) + L"\\" + logFile;
        if (::GetFileAttributesW(fullPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
            (void)ApplyAclToPath(fullPath.c_str(), targetSid, systemSid, adminsSid);
        }
    }
}

// ============================================================================
// Privilege Helper
// ============================================================================

void EnableMigrationPrivileges() noexcept {
    const wchar_t* privs[] = {
        SE_BACKUP_NAME,
        SE_RESTORE_NAME,
        SE_TAKE_OWNERSHIP_NAME,
        SE_SECURITY_NAME
    };

    HANDLE hToken = nullptr;
    if (!::OpenProcessToken(::GetCurrentProcess(),
                            TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken))
        return;

    for (const auto* priv : privs) {
        LUID luid{};
        if (!::LookupPrivilegeValueW(nullptr, priv, &luid)) continue;

        TOKEN_PRIVILEGES tp{ 1, { { luid, SE_PRIVILEGE_ENABLED } } };
        ::AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), nullptr, nullptr);
    }

    ::CloseHandle(hToken);
}

} // anonymous namespace

// ============================================================================
// Exported Functions — Implementation
// ============================================================================

extern "C" {

// ---------------------------------------------------------------------------
// ProfileMig_ResolveSid
// ---------------------------------------------------------------------------

__declspec(dllexport) int32_t __stdcall ProfileMig_ResolveSid(
    const wchar_t*        accountName,
    const wchar_t*        domainController,
    NativeIdentityResult* result)
{
    if (!result) return 0;
    *result = NativeIdentityResult{};

    if (!accountName || !accountName[0]) {
        wcsncpy_s(result->ErrorMessage, L"accountName must not be empty.", _TRUNCATE);
        return 0;
    }

    // domainController may be nullptr or empty
    const wchar_t* dc = (domainController && domainController[0]) ? domainController : nullptr;

    DWORD err = ERROR_SUCCESS;
    bool ok = ResolveSidInternal(
        accountName, dc,
        result->SidString,    _countof(result->SidString),
        result->ResolvedDomain, _countof(result->ResolvedDomain),
        result->ResolvedUsername, _countof(result->ResolvedUsername),
        &err);

    if (!ok) {
        _snwprintf_s(result->ErrorMessage, _countof(result->ErrorMessage), _TRUNCATE,
                     L"LookupAccountNameW failed (Win32: %lu)", err);
        return 0;
    }

    result->Success = 1;
    return 1;
}

// ---------------------------------------------------------------------------
// ProfileMig_CleanupProfileList
// ---------------------------------------------------------------------------

__declspec(dllexport) int32_t __stdcall ProfileMig_CleanupProfileList(
    const wchar_t*          sidString,
    const wchar_t*          profilePath,
    NativeProfileMigResult* result)
{
    if (!result) return 0;
    if (!sidString || !sidString[0] || !profilePath || !profilePath[0]) {
        if (result) {
            result->LastWin32Error = ERROR_INVALID_PARAMETER;
            wcsncpy_s(result->Message, L"sidString and profilePath are required.", _TRUNCATE);
        }
        return 0;
    }

    // Remove .bak key
    result->BakKeyRemoved = RemoveBakKey(sidString) ? 1 : 0;

    // Create / update ProfileList entry
    DWORD regErr = ERROR_SUCCESS;
    bool ok = EnsureProfileListEntry(sidString, profilePath, &regErr);

    if (!ok) {
        result->LastWin32Error = regErr;
        _snwprintf_s(result->Message, _countof(result->Message), _TRUNCATE,
                     L"ProfileList entry update failed (Win32: %lu)", regErr);
        return 0;
    }

    result->ProfileListUpdated = 1;
    result->Success = 1;
    return 1;
}

// ---------------------------------------------------------------------------
// ProfileMig_ValidateHive
// ---------------------------------------------------------------------------

__declspec(dllexport) int32_t __stdcall ProfileMig_ValidateHive(
    const wchar_t* profilePath)
{
    if (!profilePath || !profilePath[0]) return 0;

    std::wstring hivePath = std::wstring(profilePath) + L"\\NTUSER.DAT";

    // Ensure privileges
    EnableMigrationPrivileges();

    return TryLoadHive(hivePath.c_str()) ? 1 : 0;
}

// ---------------------------------------------------------------------------
// ProfileMig_Execute — Full 4-phase pipeline
// ---------------------------------------------------------------------------

__declspec(dllexport) int32_t __stdcall ProfileMig_Execute(
    const NativeProfileMigOptions* options,
    ProfileMigProgressCallback     progressCallback,
    NativeProfileMigResult*        result)
{
    if (!result) return 0;
    *result = NativeProfileMigResult{};

    if (!options) {
        wcsncpy_s(result->Message, L"options must not be null.", _TRUNCATE);
        result->FinalPhase = static_cast<int32_t>(Phase::Failed);
        return 0;
    }

    // Enable required privileges once, at the start
    EnableMigrationPrivileges();

    // ==================================================================
    // Phase 1 — Identity Resolution
    // ==================================================================
    result->FinalPhase = static_cast<int32_t>(Phase::IdentityResolution);
    Report(progressCallback, Phase::IdentityResolution, 0,
           L"Resolving AD identity (SID)...");

    const wchar_t* dc = (options->DomainController[0]) ? options->DomainController : nullptr;
    DWORD err = ERROR_SUCCESS;

    bool sidOk = ResolveSidInternal(
        options->TargetAccountName, dc,
        result->ResolvedSid,      _countof(result->ResolvedSid),
        nullptr, 0,
        nullptr, 0,
        &err);

    if (!sidOk) {
        result->LastWin32Error = err;
        _snwprintf_s(result->Message, _countof(result->Message), _TRUNCATE,
                     L"SID resolution failed for '%s' (Win32: %lu). "
                     L"Verify AD connectivity.",
                     options->TargetAccountName, err);
        result->FinalPhase = static_cast<int32_t>(Phase::Failed);
        return 0;
    }

    Report(progressCallback, Phase::IdentityResolution, 25,
           result->ResolvedSid);

    // Dry-run stops here
    if (options->DryRun) {
        _snwprintf_s(result->Message, _countof(result->Message), _TRUNCATE,
                     L"Dry-run: SID %s resolved. No changes applied.",
                     result->ResolvedSid);
        result->Success    = 1;
        result->FinalPhase = static_cast<int32_t>(Phase::Completed);
        return 1;
    }

    // ==================================================================
    // SAFETY: block modification of the currently logged-on user's profile
    // ==================================================================
    if (IsCurrentProcessUserSid(result->ResolvedSid)) {
        _snwprintf_s(result->Message, _countof(result->Message), _TRUNCATE,
                     L"BLOCKED: SID %s is the current process user. "
                     L"Modifying the active profile's ProfileList entry would "
                     L"corrupt the running session. Use a dedicated test account.",
                     result->ResolvedSid);
        result->FinalPhase = static_cast<int32_t>(Phase::Failed);
        return 0;
    }

    // ==================================================================
    // PRE-FLIGHT: verify NTUSER.DAT exists BEFORE touching the registry
    // ==================================================================
    std::wstring ntuserPath =
        std::wstring(options->SourceProfilePath) + L"\\NTUSER.DAT";
    if (::GetFileAttributesW(ntuserPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        _snwprintf_s(result->Message, _countof(result->Message), _TRUNCATE,
                     L"NTUSER.DAT not found at '%s'. Migration aborted "
                     L"(registry was NOT modified).",
                     ntuserPath.c_str());
        result->FinalPhase = static_cast<int32_t>(Phase::Failed);
        return 0;
    }

    // Verify source profile directory itself exists
    if (::GetFileAttributesW(options->SourceProfilePath) == INVALID_FILE_ATTRIBUTES) {
        _snwprintf_s(result->Message, _countof(result->Message), _TRUNCATE,
                     L"Source profile path '%s' does not exist. Migration aborted.",
                     options->SourceProfilePath);
        result->FinalPhase = static_cast<int32_t>(Phase::Failed);
        return 0;
    }

    // ==================================================================
    // Phase 2 — Registry Cleanup (with RAII rollback guard)
    // ==================================================================
    result->FinalPhase = static_cast<int32_t>(Phase::RegistryCleanup);
    Report(progressCallback, Phase::RegistryCleanup, 25,
           L"Cleaning ProfileList registry entries...");

    // RAII guard: saves ProfileImagePath and auto-restores if we fail later
    ProfileListGuard regGuard(result->ResolvedSid);

    result->BakKeyRemoved = RemoveBakKey(result->ResolvedSid) ? 1 : 0;

    DWORD regErr = ERROR_SUCCESS;
    bool profileListOk = EnsureProfileListEntry(
        result->ResolvedSid, options->SourceProfilePath, &regErr);

    if (!profileListOk) {
        result->LastWin32Error = regErr;
        _snwprintf_s(result->Message, _countof(result->Message), _TRUNCATE,
                     L"ProfileList entry update failed (Win32: %lu)", regErr);
        result->FinalPhase = static_cast<int32_t>(Phase::Failed);
        return 0;  // guard not armed — no rollback needed (write failed)
    }

    // Arm the guard: if anything fails from now on, the registry will be restored
    regGuard.Arm();

    result->ProfileListUpdated = 1;
    Report(progressCallback, Phase::RegistryCleanup, 50,
           L"ProfileList updated — RefCount/State/Flags reset to 0.");

    // ==================================================================
    // Phase 3 — Filesystem ACL Update
    // ==================================================================
    result->FinalPhase = static_cast<int32_t>(Phase::FileSystemAcl);
    Report(progressCallback, Phase::FileSystemAcl, 50,
           L"Updating ownership and ACLs...");

    // Resolve SIDs for ACL building
    UniqueLocalPtr targetSidPtr(GetSidFromString(result->ResolvedSid), LocalMemoryDeleter{});
    UniqueLocalPtr systemSidPtr(GetWellKnownSid(WinLocalSystemSid),    LocalMemoryDeleter{});
    UniqueLocalPtr adminsSidPtr(GetWellKnownSid(WinBuiltinAdministratorsSid), LocalMemoryDeleter{});

    if (!targetSidPtr || !systemSidPtr || !adminsSidPtr) {
        result->LastWin32Error = ::GetLastError();
        wcsncpy_s(result->Message,
                  L"Failed to resolve SIDs for ACL building.", _TRUNCATE);
        result->FinalPhase = static_cast<int32_t>(Phase::Failed);
        // regGuard is armed — destructor will auto-rollback ProfileImagePath
        return 0;
    }

    PSID targetSid = static_cast<PSID>(targetSidPtr.get());
    PSID systemSid = static_cast<PSID>(systemSidPtr.get());
    PSID adminsSid = static_cast<PSID>(adminsSidPtr.get());

    if (options->ApplyAclRecursively) {
        result->AclItemsProcessed = ApplyAclRecursive(
            options->SourceProfilePath, targetSid, systemSid, adminsSid);
    } else {
        DWORD aclErr = ApplyAclToPath(
            options->SourceProfilePath, targetSid, systemSid, adminsSid);
        result->AclItemsProcessed = (aclErr == ERROR_SUCCESS) ? 1 : 0;
        if (aclErr != ERROR_SUCCESS)
            AppendWarning(result, L"Root ACL apply returned non-success.");
    }

    Report(progressCallback, Phase::FileSystemAcl, 75,
           std::format(L"ACL update complete: {} items.", result->AclItemsProcessed).c_str());

    // ==================================================================
    // Phase 4 — Hive Validation
    // ==================================================================
    if (options->ValidateHive) {
        result->FinalPhase = static_cast<int32_t>(Phase::HiveValidation);
        Report(progressCallback, Phase::HiveValidation, 75,
               L"Validating NTUSER.DAT integrity...");

        bool hiveOk = TryLoadHive(ntuserPath.c_str());

        if (!hiveOk) {
            // Fallback: repair log-file permissions and retry
            RepairHiveLogPermissions(
                options->SourceProfilePath, targetSid, systemSid, adminsSid);
            hiveOk = TryLoadHive(ntuserPath.c_str());

            if (!hiveOk) {
                AppendWarning(result,
                    L"Hive validation failed after log-permission repair. "
                    L"Profile may require manual registry recovery.");
            }
        }

        result->HiveValidationPassed = hiveOk ? 1 : 0;

        Report(progressCallback, Phase::HiveValidation, 95,
               hiveOk ? L"Hive validated." : L"Hive validation failed (non-fatal).");
    } else {
        result->HiveValidationPassed = 1; // skipped = treated as passed
    }

    // ==================================================================
    // Success — disarm the registry guard (changes are intentional)
    // ==================================================================
    regGuard.Disarm();

    result->Success    = 1;
    result->FinalPhase = static_cast<int32_t>(Phase::Completed);
    _snwprintf_s(result->Message, _countof(result->Message), _TRUNCATE,
                 L"Profile migration completed. SID: %s, ACL items: %d",
                 result->ResolvedSid, result->AclItemsProcessed);

    Report(progressCallback, Phase::Completed, 100, result->Message);
    return 1;
}

} // extern "C"

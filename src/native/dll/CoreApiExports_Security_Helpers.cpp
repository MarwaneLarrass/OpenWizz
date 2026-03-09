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
#include "CoreApiExports_Security_Internal.hpp"
#include <array>
#include <memory>

namespace OpenWizz::Security {

// ============================================================================
// SID Resolution Functions
// ============================================================================

PSID GetWellKnownSid(WELL_KNOWN_SID_TYPE sidType) noexcept {
    constexpr DWORD sidSize = SECURITY_MAX_SID_SIZE;
    PSID sid = ::LocalAlloc(LPTR, sidSize);
    
    if (!sid) {
        return nullptr;
    }
    
    DWORD actualSize = sidSize;
    if (!::CreateWellKnownSid(sidType, nullptr, sid, &actualSize)) {
        ::LocalFree(sid);
        return nullptr;
    }
    
    return sid;
}

PSID GetUserSid(const wchar_t* username) noexcept {
    if (!username || username[0] == L'\0') {
        return nullptr;
    }
    
    // First call to get required buffer sizes
    DWORD sidSize = 0;
    DWORD domainSize = 0;
    SID_NAME_USE sidType{};
    
    ::LookupAccountNameW(
        nullptr,
        username,
        nullptr,
        &sidSize,
        nullptr,
        &domainSize,
        &sidType);
    
    if (sidSize == 0) {
        return nullptr;
    }
    
    // Allocate buffers
    PSID sid = ::LocalAlloc(LPTR, sidSize);
    if (!sid) {
        return nullptr;
    }
    
    auto domainBuffer = std::make_unique<wchar_t[]>(domainSize);
    
    // Actual lookup
    if (!::LookupAccountNameW(
            nullptr,
            username,
            sid,
            &sidSize,
            domainBuffer.get(),
            &domainSize,
            &sidType)) {
        ::LocalFree(sid);
        return nullptr;
    }
    
    return sid;
}

PSID GetSidFromString(const wchar_t* sidString) noexcept {
    if (!sidString || sidString[0] == L'\0') {
        return nullptr;
    }
    
    PSID sid = nullptr;
    if (!::ConvertStringSidToSidW(sidString, &sid)) {
        return nullptr;
    }
    
    return sid;
}

// ============================================================================
// ACL Building Functions
// ============================================================================

PACL BuildFullControlAcl(
    PSID userSid,
    PSID systemSid,
    PSID adminsSid,
    bool enableInheritance) noexcept 
{
    if (!userSid || !systemSid || !adminsSid) {
        return nullptr;
    }
    
    // Get well-known SIDs for modern Windows
    UniqueLocalPtr interactiveSid(GetWellKnownSid(WinInteractiveSid), LocalMemoryDeleter{});
    UniqueLocalPtr authenticatedSid(GetWellKnownSid(WinAuthenticatedUserSid), LocalMemoryDeleter{});
    UniqueLocalPtr allAppPackagesSid(GetWellKnownSid(WinBuiltinAnyPackageSid), LocalMemoryDeleter{});
    
    // Count valid SIDs (minimum 3)
    size_t numEntries = 3;
    if (interactiveSid) {
        ++numEntries;
    }
    if (authenticatedSid) {
        ++numEntries;
    }
    if (allAppPackagesSid) {
        ++numEntries;
    }
    
    // Access masks - GPSVC requires explicit permissions for login
    // Full Control includes all rights needed for profile access
    constexpr DWORD fullControlMask = GENERIC_ALL;
    
    // Read/Execute mask with explicit TRAVERSE and SYNCHRONIZE for GPSVC compatibility
    // These are critical for fixing "Échec de la connexion par le service Client de stratégie de groupe"
    // FILE_TRAVERSE (0x20) - Allows navigation through directory
    // FILE_LIST_DIRECTORY (0x01) - Allows listing directory contents  
    // SYNCHRONIZE (0x100000) - Required for GPSVC hive loading
    constexpr DWORD readExecuteMask = GENERIC_READ | GENERIC_EXECUTE | 
                                       FILE_TRAVERSE | FILE_LIST_DIRECTORY | SYNCHRONIZE;
    
    // Inheritance flags
    const DWORD inheritFlags = enableInheritance 
        ? (CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE) 
        : 0;
    
    // Build EXPLICIT_ACCESS entries
    std::array<EXPLICIT_ACCESS_W, MAX_ACE_ENTRIES> ea{};
    size_t aceIndex = 0;
    
    // User - Full Control (profile owner)
    ea[aceIndex] = EXPLICIT_ACCESS_W{
        fullControlMask,
        SET_ACCESS,
        inheritFlags,
        {nullptr, NO_MULTIPLE_TRUSTEE, TRUSTEE_IS_SID, TRUSTEE_IS_USER, static_cast<LPWSTR>(userSid)}
    };
    ++aceIndex;
    
    // SYSTEM - Full Control (Critical for GPSVC - Group Policy Client Service)
    // Without this: "Échec de la connexion par le service Client de stratégie de groupe - Accès refusé"
    ea[aceIndex] = EXPLICIT_ACCESS_W{
        fullControlMask,
        SET_ACCESS,
        inheritFlags,
        {nullptr, NO_MULTIPLE_TRUSTEE, TRUSTEE_IS_SID, TRUSTEE_IS_WELL_KNOWN_GROUP, static_cast<LPWSTR>(systemSid)}
    };
    ++aceIndex;
    
    // Administrators - Full Control (for maintenance and support)
    ea[aceIndex] = EXPLICIT_ACCESS_W{
        fullControlMask,
        SET_ACCESS,
        inheritFlags,
        {nullptr, NO_MULTIPLE_TRUSTEE, TRUSTEE_IS_SID, TRUSTEE_IS_WELL_KNOWN_GROUP, static_cast<LPWSTR>(adminsSid)}
    };
    ++aceIndex;
    
    // Interactive (S-1-5-4) - Read/Execute with explicit TRAVERSE
    // Required for Userinit.exe to navigate into the profile folder
    if (interactiveSid) {
        ea[aceIndex] = EXPLICIT_ACCESS_W{
            readExecuteMask,
            SET_ACCESS,
            inheritFlags,
            {nullptr, NO_MULTIPLE_TRUSTEE, TRUSTEE_IS_SID, TRUSTEE_IS_WELL_KNOWN_GROUP, static_cast<LPWSTR>(interactiveSid.get())}
        };
        ++aceIndex;
    }
    
    // Authenticated Users (S-1-5-11) - Read/Execute with explicit TRAVERSE
    // Required for profile loading during interactive logon
    if (authenticatedSid) {
        ea[aceIndex] = EXPLICIT_ACCESS_W{
            readExecuteMask,
            SET_ACCESS,
            inheritFlags,
            {nullptr, NO_MULTIPLE_TRUSTEE, TRUSTEE_IS_SID, TRUSTEE_IS_WELL_KNOWN_GROUP, static_cast<LPWSTR>(authenticatedSid.get())}
        };
        ++aceIndex;
    }
    
    // ALL APPLICATION PACKAGES (S-1-15-2-1) - Read/Execute (Windows 10/11 UWP apps)
    // Without this: Start Menu, Settings, Photos, Calculator, etc. won't work
    if (allAppPackagesSid) {
        ea[aceIndex] = EXPLICIT_ACCESS_W{
            readExecuteMask,
            SET_ACCESS,
            inheritFlags,
            {nullptr, NO_MULTIPLE_TRUSTEE, TRUSTEE_IS_SID, TRUSTEE_IS_WELL_KNOWN_GROUP, static_cast<LPWSTR>(allAppPackagesSid.get())}
        };
        ++aceIndex;
    }
    
    // Create ACL
    PACL acl = nullptr;
    const DWORD result = ::SetEntriesInAclW(static_cast<ULONG>(aceIndex), ea.data(), nullptr, &acl);
    
    if (result != ERROR_SUCCESS) {
        return nullptr;
    }
    
    return acl;
}

// ============================================================================
// Privilege Management
// ============================================================================

bool EnablePrivilege(const wchar_t* privilegeName) noexcept {
    if (!privilegeName) {
        return false;
    }
    
    HANDLE hToken = nullptr;
    if (!::OpenProcessToken(::GetCurrentProcess(), 
        TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
        return false;
    }
    
    TOKEN_PRIVILEGES tp{};
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    
    if (!::LookupPrivilegeValueW(nullptr, privilegeName, &tp.Privileges[0].Luid)) {
        ::CloseHandle(hToken);
        return false;
    }
    
    const BOOL result = ::AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), nullptr, nullptr);
    const DWORD err = ::GetLastError();
    
    ::CloseHandle(hToken);
    
    return (result != 0) && (err != ERROR_NOT_ALL_ASSIGNED);
}

void EnableSecurityPrivileges() noexcept {
    (void)EnablePrivilege(SE_TAKE_OWNERSHIP_NAME);
    (void)EnablePrivilege(SE_RESTORE_NAME);
    (void)EnablePrivilege(SE_SECURITY_NAME);
    (void)EnablePrivilege(SE_BACKUP_NAME);
}

} // namespace OpenWizz::Security

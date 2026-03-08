// ============================================================================
// UserAccountSecurity.cpp - SID Management and Privilege Operations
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

#include "../include/UserAccountManager.hpp"
#include "../include/Logging.hpp"
#include <Windows.h>
#include <Sddl.h>
#include <vector>

#pragma comment(lib, "advapi32.lib")

namespace MigrationTool {

    // =========================================================================
    // SID Management Functions
    // =========================================================================

    UserSidInfo UserAccountManager::GetUserSid(const std::wstring& username) {
        UserSidInfo result;
        result.valid = false;

        if (username.empty()) {
            OwLog::Error(L"GetUserSid: Username is empty", L"UserAccountManager");
            return result;
        }

        // Buffer sizes
        DWORD sidSize = 0;
        DWORD domainSize = 0;
        SID_NAME_USE sidType;

        // First call to get required buffer sizes
        LookupAccountNameW(
            nullptr,              // Local computer
            username.c_str(),
            nullptr,              // SID buffer (null to get size)
            &sidSize,
            nullptr,              // Domain buffer (null to get size)
            &domainSize,
            &sidType
        );

        if (sidSize == 0) {
            DWORD err = GetLastError();
            OwLog::Error(L"GetUserSid: LookupAccountName failed for '" + username + 
                L"' (error: " + std::to_wstring(err) + L")", L"UserAccountManager");
            return result;
        }

        // Allocate buffers
        result.sidBinary.resize(sidSize);
        std::vector<wchar_t> domainBuffer(domainSize);

        // Second call to get actual data
        if (!LookupAccountNameW(
            nullptr,
            username.c_str(),
            result.sidBinary.data(),
            &sidSize,
            domainBuffer.data(),
            &domainSize,
            &sidType))
        {
            DWORD err = GetLastError();
            OwLog::Error(L"GetUserSid: Failed to get SID for '" + username + 
                L"' (error: " + std::to_wstring(err) + L")", L"UserAccountManager");
            return result;
        }

        result.domainName = domainBuffer.data();
        result.sidType = sidType;

        // Convert SID to string
        LPWSTR sidString = nullptr;
        if (ConvertSidToStringSidW(reinterpret_cast<PSID>(result.sidBinary.data()), &sidString)) {
            result.sidString = sidString;
            LocalFree(sidString);
        }

        result.valid = true;
        OwLog::Debug(L"GetUserSid: Found SID for '" + username + L"': " + result.sidString, 
            L"UserAccountManager");
        
        return result;
    }

    std::wstring UserAccountManager::SidToString(PSID sid) {
        if (!sid || !IsValidSid(sid)) {
            return L"";
        }

        LPWSTR sidString = nullptr;
        if (ConvertSidToStringSidW(sid, &sidString)) {
            std::wstring result = sidString;
            LocalFree(sidString);
            return result;
        }
        return L"";
    }

    std::vector<BYTE> UserAccountManager::StringToSid(const std::wstring& sidString) {
        std::vector<BYTE> result;
        
        if (sidString.empty()) return result;

        PSID sid = nullptr;
        if (ConvertStringSidToSidW(sidString.c_str(), &sid)) {
            DWORD sidLength = GetLengthSid(sid);
            result.resize(sidLength);
            CopySid(sidLength, result.data(), sid);
            LocalFree(sid);
        }
        
        return result;
    }

    // =========================================================================
    // Privilege Management (Internal Helpers)
    // =========================================================================

    bool UserAccountManager::EnableTakeOwnershipPrivilege() {
        HANDLE hToken;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
            return false;
        }

        TOKEN_PRIVILEGES tp;
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

        if (!LookupPrivilegeValueW(nullptr, SE_TAKE_OWNERSHIP_NAME, &tp.Privileges[0].Luid)) {
            CloseHandle(hToken);
            return false;
        }

        bool success = AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), nullptr, nullptr) != 0
            && GetLastError() != ERROR_NOT_ALL_ASSIGNED;

        CloseHandle(hToken);
        return success;
    }

    bool UserAccountManager::EnableRestorePrivilege() {
        HANDLE hToken;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
            return false;
        }

        TOKEN_PRIVILEGES tp;
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

        if (!LookupPrivilegeValueW(nullptr, SE_RESTORE_NAME, &tp.Privileges[0].Luid)) {
            CloseHandle(hToken);
            return false;
        }

        bool success = AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), nullptr, nullptr) != 0
            && GetLastError() != ERROR_NOT_ALL_ASSIGNED;

        CloseHandle(hToken);
        return success;
    }

    bool UserAccountManager::EnableSecurityPrivilege() {
        HANDLE hToken;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
            return false;
        }

        TOKEN_PRIVILEGES tp;
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

        if (!LookupPrivilegeValueW(nullptr, SE_SECURITY_NAME, &tp.Privileges[0].Luid)) {
            CloseHandle(hToken);
            return false;
        }

        bool success = AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), nullptr, nullptr) != 0
            && GetLastError() != ERROR_NOT_ALL_ASSIGNED;

        CloseHandle(hToken);
        return success;
    }

} // namespace MigrationTool

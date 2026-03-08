// ============================================================================
// UserAccountPermissions.cpp - ACL and Ownership Management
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
#include "../include/OperationLogger.hpp"
#include "../include/SecurityUtils.hpp"
#include <Windows.h>
#include <AclAPI.h>
#include <Sddl.h>
#include <filesystem>
#include <array>

#pragma comment(lib, "advapi32.lib")

namespace MigrationTool {

    // =========================================================================
    // Helper: Check if Registry Hive is Loaded
    // =========================================================================

    namespace {
        /// <summary>
        /// Checks if a registry hive file is currently loaded by checking HKEY_USERS
        /// </summary>
        bool IsRegistryHiveLoaded(const std::wstring& sidString) {
            if (sidString.empty()) return false;

            // Try to open HKEY_USERS\<SID>
            HKEY hKey = nullptr;
            std::wstring keyPath = sidString;
            
            LONG result = RegOpenKeyExW(
                HKEY_USERS,
                keyPath.c_str(),
                0,
                KEY_READ,
                &hKey
            );

            if (result == ERROR_SUCCESS && hKey) {
                RegCloseKey(hKey);
                return true;  // Hive is loaded
            }

            return false;  // Hive not loaded
        }
    }

    // =========================================================================
    // ACL Application Helper
    // =========================================================================

    DWORD UserAccountManager::ApplyAclToPath(
        const std::wstring& path,
        PSID userSid,
        DWORD accessMask,
        bool inherit)
    {
        if (path.empty() || !userSid) {
            return ERROR_INVALID_PARAMETER;
        }

        // Create explicit access entry
        EXPLICIT_ACCESS_W ea = {};
        ea.grfAccessPermissions = accessMask;
        ea.grfAccessMode = SET_ACCESS;  // Replace existing ACE for this SID
        ea.grfInheritance = inherit ? (CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE) : NO_INHERITANCE;
        ea.Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea.Trustee.TrusteeType = TRUSTEE_IS_USER;
        ea.Trustee.ptstrName = reinterpret_cast<LPWSTR>(userSid);

        // Get current DACL
        PACL pOldDacl = nullptr;
        PSECURITY_DESCRIPTOR pSD = nullptr;
        
        DWORD result = GetNamedSecurityInfoW(
            path.c_str(),
            SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION,
            nullptr,
            nullptr,
            &pOldDacl,
            nullptr,
            &pSD
        );

        if (result != ERROR_SUCCESS) {
            return result;
        }

        // Create new DACL with the new ACE
        PACL pNewDacl = nullptr;
        result = SetEntriesInAclW(1, &ea, pOldDacl, &pNewDacl);

        if (pSD) LocalFree(pSD);

        if (result != ERROR_SUCCESS) {
            return result;
        }

        // Apply new DACL
        result = SetNamedSecurityInfoW(
            const_cast<LPWSTR>(path.c_str()),
            SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION,
            nullptr,
            nullptr,
            pNewDacl,
            nullptr
        );

        LocalFree(pNewDacl);
        return result;
    }

    // =========================================================================
    // Take Ownership
    // =========================================================================

    OwResult UserAccountManager::TakeOwnership(
        const std::wstring& path,
        const std::wstring& username,
        bool recursive)
    {
        if (path.empty() || username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Path and username are required",
                L"UserAccountManager") };
        }

        // Enable required privileges
        if (!EnableTakeOwnershipPrivilege()) {
            OwLog::Warn(L"Could not enable SE_TAKE_OWNERSHIP_NAME privilege", L"UserAccountManager");
        }
        if (!EnableRestorePrivilege()) {
            OwLog::Warn(L"Could not enable SE_RESTORE_NAME privilege", L"UserAccountManager");
        }

        // Get user SID
        UserSidInfo sidInfo = GetUserSid(username);
        if (!sidInfo.valid) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to get SID for user: " + username,
                L"UserAccountManager") };
        }

        PSID userSid = reinterpret_cast<PSID>(sidInfo.sidBinary.data());

        // Take ownership of the root path
        DWORD result = SetNamedSecurityInfoW(
            const_cast<LPWSTR>(path.c_str()),
            SE_FILE_OBJECT,
            OWNER_SECURITY_INFORMATION,
            userSid,
            nullptr,
            nullptr,
            nullptr
        );

        if (result != ERROR_SUCCESS) {
            std::wstring errorMsg = L"Failed to take ownership of '" + path + 
                L"' (error: " + std::to_wstring(result) + L")";
            OwLog::Error(errorMsg, L"UserAccountManager");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                errorMsg,
                L"UserAccountManager") };
        }

        OwLog::Debug(L"Took ownership of: " + path, L"UserAccountManager");

        // Recursively take ownership of all contents
        if (recursive && std::filesystem::exists(path) && std::filesystem::is_directory(path)) {
            try {
                for (const auto& entry : std::filesystem::recursive_directory_iterator(
                    path, std::filesystem::directory_options::skip_permission_denied))
                {
                    std::wstring entryPath = entry.path().wstring();
                    
                    DWORD entryResult = SetNamedSecurityInfoW(
                        const_cast<LPWSTR>(entryPath.c_str()),
                        SE_FILE_OBJECT,
                        OWNER_SECURITY_INFORMATION,
                        userSid,
                        nullptr,
                        nullptr,
                        nullptr
                    );

                    if (entryResult != ERROR_SUCCESS) {
                        OwLog::Warn(L"Failed to take ownership of: " + entryPath, L"UserAccountManager");
                    }
                }
            }
            catch (const std::filesystem::filesystem_error& e) {
                OwLog::Warn(L"Filesystem error during ownership change: " + 
                    std::wstring(e.what(), e.what() + strlen(e.what())), L"UserAccountManager");
            }
        }

        OwLog::Success(L"Ownership taken for: " + path, L"UserAccountManager");
        return { true, {} };
    }

    // =========================================================================
    // Set Full Control
    // =========================================================================

    OwResult UserAccountManager::SetFullControlForUser(
        const std::wstring& path,
        const std::wstring& username,
        bool inherit)
    {
        if (path.empty() || username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Path and username are required",
                L"UserAccountManager") };
        }

        // Enable required privileges
        EnableSecurityPrivilege();
        EnableRestorePrivilege();

        // Get user SID
        UserSidInfo sidInfo = GetUserSid(username);
        if (!sidInfo.valid) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to get SID for user: " + username,
                L"UserAccountManager") };
        }

        auto* userSid = reinterpret_cast<PSID>(sidInfo.sidBinary.data());

        // Apply Full Control to the root path
        DWORD result = ApplyAclToPath(path, userSid, GENERIC_ALL, inherit);

        if (result != ERROR_SUCCESS) {
            std::wstring errorMsg = L"Failed to set ACL on '" + path + 
                L"' (error: " + std::to_wstring(result) + L")";
            OwLog::Error(errorMsg, L"UserAccountManager");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                errorMsg,
                L"UserAccountManager") };
        }

        OwLog::Success(L"Set Full Control for '" + username + L"' on: " + path, L"UserAccountManager");
        return { true, {} };
    }

    // =========================================================================
    // Apply Profile Folder Permissions (The Trinity: User, SYSTEM, Admins)
    // =========================================================================

    OwResult UserAccountManager::ApplyProfileFolderPermissions(
        const std::wstring& profilePath,
        const std::wstring& username)
    {
        if (profilePath.empty() || username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Profile path and username are required",
                L"UserAccountManager") };
        }

        // Enable privileges
        EnableSecurityPrivilege();
        EnableRestorePrivilege();
        EnableTakeOwnershipPrivilege();

        // Get user SID
        UserSidInfo userSid = GetUserSid(username);
        if (!userSid.valid) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to get SID for user: " + username,
                L"UserAccountManager") };
        }

        // Get well-known SIDs for SYSTEM and Administrators
        std::array<BYTE, SECURITY_MAX_SID_SIZE> systemSidBuffer{};
        DWORD systemSidSize = SECURITY_MAX_SID_SIZE;
        CreateWellKnownSid(WinLocalSystemSid, nullptr, systemSidBuffer.data(), &systemSidSize);

        std::array<BYTE, SECURITY_MAX_SID_SIZE> adminsSidBuffer{};
        DWORD adminsSidSize = SECURITY_MAX_SID_SIZE;
        CreateWellKnownSid(WinBuiltinAdministratorsSid, nullptr, adminsSidBuffer.data(), &adminsSidSize);

        // Create ACL with 3 ACEs: User (Full), SYSTEM (Full), Administrators (Full)
        std::array<EXPLICIT_ACCESS_W, 3> ea{};

        // User - Full Control
        ea[0].grfAccessPermissions = GENERIC_ALL;
        ea[0].grfAccessMode = SET_ACCESS;
        ea[0].grfInheritance = CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE;
        ea[0].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea[0].Trustee.TrusteeType = TRUSTEE_IS_USER;
        ea[0].Trustee.ptstrName = reinterpret_cast<LPWSTR>(userSid.sidBinary.data());

        // SYSTEM - Full Control
        ea[1].grfAccessPermissions = GENERIC_ALL;
        ea[1].grfAccessMode = SET_ACCESS;
        ea[1].grfInheritance = CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE;
        ea[1].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea[1].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        ea[1].Trustee.ptstrName = reinterpret_cast<LPWSTR>(systemSidBuffer.data());

        // Administrators - Full Control
        ea[2].grfAccessPermissions = GENERIC_ALL;
        ea[2].grfAccessMode = SET_ACCESS;
        ea[2].grfInheritance = CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE;
        ea[2].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea[2].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        ea[2].Trustee.ptstrName = reinterpret_cast<LPWSTR>(adminsSidBuffer.data());

        // Create new ACL
        PACL pNewDacl = nullptr;
        DWORD result = SetEntriesInAclW(3, ea.data(), nullptr, &pNewDacl);

        if (result != ERROR_SUCCESS) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                std::format(L"Failed to create ACL (error: {})", result),
                L"UserAccountManager") };
        }

        // Apply to root folder with inheritance
        result = SetNamedSecurityInfoW(
            const_cast<LPWSTR>(profilePath.c_str()),
            SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
            nullptr,
            nullptr,
            pNewDacl,
            nullptr
        );

        if (result != ERROR_SUCCESS) {
            LocalFree(pNewDacl);
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to apply ACL to profile folder (error: " + std::to_wstring(result) + L")",
                L"UserAccountManager") };
        }

        LocalFree(pNewDacl);

        OwLog::Success(L"Applied profile folder permissions for: " + username, L"UserAccountManager");
        return { true, {} };
    }

    // =========================================================================
    // Force Permissions on Critical Hidden/System Files (NTUSER.DAT, etc.)
    // =========================================================================

    OwResult UserAccountManager::ForcePermissionsOnCriticalFiles(
        const std::wstring& profilePath,
        const std::wstring& username)
    {
        auto* logger = OpLogger::UserAccount();
        logger->Info(L"Forcing permissions on critical profile files for: " + username, L"ForcePermissionsOnCriticalFiles");
        
        if (profilePath.empty() || username.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Profile path and username are required",
                L"UserAccountManager") };
        }

        // Enable privileges
        EnableSecurityPrivilege();
        EnableRestorePrivilege();
        EnableTakeOwnershipPrivilege();

        // Get user SID
        UserSidInfo userSid = GetUserSid(username);
        if (!userSid.valid) {
            logger->Error(L"Failed to get SID for user: " + username, L"ForcePermissionsOnCriticalFiles");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to get SID for user: " + username,
                L"UserAccountManager") };
        }

        // =========================================================================
        // ISSUE #2 FIX: Early detection of loaded registry hives
        // If the user is logged in, NTUSER.DAT is locked by the kernel
        // =========================================================================
        bool hiveIsLoaded = IsRegistryHiveLoaded(userSid.sidString);
        if (hiveIsLoaded) {
            logger->Warn(L"Registry hive is currently loaded (user may be logged in): " + username, 
                L"ForcePermissionsOnCriticalFiles");
            logger->Warn(L"GPSVC fix may be incomplete - user should log out before profile import", 
                L"ForcePermissionsOnCriticalFiles");
            logger->Info(L"Will attempt to set permissions on accessible files only", 
                L"ForcePermissionsOnCriticalFiles");
        }

        // Get well-known SIDs
        std::array<BYTE, SECURITY_MAX_SID_SIZE> systemSidBuffer{};
        DWORD systemSidSize = SECURITY_MAX_SID_SIZE;
        CreateWellKnownSid(WinLocalSystemSid, nullptr, systemSidBuffer.data(), &systemSidSize);

        std::array<BYTE, SECURITY_MAX_SID_SIZE> adminsSidBuffer{};
        DWORD adminsSidSize = SECURITY_MAX_SID_SIZE;
        CreateWellKnownSid(WinBuiltinAdministratorsSid, nullptr, adminsSidBuffer.data(), &adminsSidSize);

        // Create ACL with the "Trinity" (no inheritance flags for files)
        std::array<EXPLICIT_ACCESS_W, 3> ea{};

        // User - Full Control
        ea[0].grfAccessPermissions = GENERIC_ALL;
        ea[0].grfAccessMode = SET_ACCESS;
        ea[0].grfInheritance = NO_INHERITANCE;  // Direct permission on file
        ea[0].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea[0].Trustee.TrusteeType = TRUSTEE_IS_USER;
        ea[0].Trustee.ptstrName = reinterpret_cast<LPWSTR>(userSid.sidBinary.data());

        // SYSTEM - Full Control (CRITICAL - fixes "denied by group policy")
        ea[1].grfAccessPermissions = GENERIC_ALL;
        ea[1].grfAccessMode = SET_ACCESS;
        ea[1].grfInheritance = NO_INHERITANCE;
        ea[1].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea[1].Trustee.TrusteeType = TRUSTEE_IS_USER;  // SYSTEM is a user, not a group
        ea[1].Trustee.ptstrName = reinterpret_cast<LPWSTR>(systemSidBuffer.data());

        // Administrators - Full Control
        ea[2].grfAccessPermissions = GENERIC_ALL;
        ea[2].grfAccessMode = SET_ACCESS;
        ea[2].grfInheritance = NO_INHERITANCE;
        ea[2].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea[2].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        ea[2].Trustee.ptstrName = reinterpret_cast<LPWSTR>(adminsSidBuffer.data());

        // Create new ACL
        PACL pNewDacl = nullptr;
        DWORD result = SetEntriesInAclW(3, ea.data(), nullptr, &pNewDacl);

        if (result != ERROR_SUCCESS) {
            logger->Error(std::format(L"Failed to create ACL. Error: {}", result), L"ForcePermissionsOnCriticalFiles");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                std::format(L"Failed to create ACL (error: {})", result),
                L"UserAccountManager") };
        }

        // List of critical files that MUST have correct permissions
        std::vector<std::wstring> criticalFiles = {
            L"NTUSER.DAT",           // User registry hive - MOST CRITICAL
            L"ntuser.dat.LOG1",      // Registry transaction log
            L"ntuser.dat.LOG2",      // Registry transaction log
            L"ntuser.ini",           // User profile configuration
            L"AppData\\Local\\Microsoft\\Windows\\UsrClass.dat",  // User classes registry
            L"AppData\\Local\\Microsoft\\Windows\\UsrClass.dat.LOG1",
            L"AppData\\Local\\Microsoft\\Windows\\UsrClass.dat.LOG2"
        };

        int successCount = 0;
        int totalAttempted = 0;

        for (const auto& fileName : criticalFiles) {
            std::wstring filePath = profilePath + L"\\" + fileName;
            
            // Check if file exists
            DWORD fileAttribs = GetFileAttributesW(filePath.c_str());
            if (fileAttribs == INVALID_FILE_ATTRIBUTES) {
                logger->Debug(L"Critical file not found (ok if not present): " + filePath, L"ForcePermissionsOnCriticalFiles");
                continue;
            }

            totalAttempted++;
            logger->Info(L"Setting permissions on: " + fileName, L"ForcePermissionsOnCriticalFiles");

            // Remove Hidden/System/ReadOnly attributes before ACL changes
            Security::FileAttributeGuard attrGuard(filePath.c_str());
            
            if (attrGuard.WasModified()) {
                logger->Debug(L"Removed Hidden/System attributes from: " + fileName, 
                    L"ForcePermissionsOnCriticalFiles");
            }

            // First, take ownership (user becomes owner)
            auto* userSidPtr = reinterpret_cast<PSID>(userSid.sidBinary.data());
            result = SetNamedSecurityInfoW(
                const_cast<LPWSTR>(filePath.c_str()),
                SE_FILE_OBJECT,
                OWNER_SECURITY_INFORMATION,
                userSidPtr,
                nullptr,
                nullptr,
                nullptr
            );

            if (result != ERROR_SUCCESS) {
                logger->Warn(L"Failed to set owner on " + fileName + L". Error: " + std::to_wstring(result), 
                    L"ForcePermissionsOnCriticalFiles");
            }

            // Now apply the Trinity ACL (disable inheritance, set explicit permissions)
            result = SetNamedSecurityInfoW(
                const_cast<LPWSTR>(filePath.c_str()),
                SE_FILE_OBJECT,
                DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,  // Disable inheritance
                nullptr,
                nullptr,
                pNewDacl,
                nullptr
            );

            if (result == ERROR_SUCCESS) {
                logger->Success(L"Permissions set on: " + fileName, L"ForcePermissionsOnCriticalFiles");
                successCount++;
            } else {
                logger->Error(L"Failed to set ACL on " + fileName + L". Error: " + std::to_wstring(result), 
                    L"ForcePermissionsOnCriticalFiles");
            }
        }

        LocalFree(pNewDacl);

        if (totalAttempted > 0 && successCount == 0) {
            logger->Error(L"Failed to set permissions on any critical files!", L"ForcePermissionsOnCriticalFiles");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to set permissions on critical profile files",
                L"UserAccountManager") };
        }

        logger->Success(L"Permissions forced on " + std::to_wstring(successCount) + 
            L" of " + std::to_wstring(totalAttempted) + L" critical files", L"ForcePermissionsOnCriticalFiles");
        
        // =========================================================================
        // ISSUE #4 FIX: Verify SYSTEM has access to NTUSER.DAT for GPSVC
        // This is the final synchronization check
        // =========================================================================
        std::wstring ntuserPath = profilePath + L"\\NTUSER.DAT";
        if (std::filesystem::exists(ntuserPath)) {
            bool systemHasAccess = VerifySystemAccessToFile(ntuserPath);
            if (!systemHasAccess) {
                logger->Error(L"CRITICAL: SYSTEM does not have access to NTUSER.DAT after permission fix!", 
                    L"ForcePermissionsOnCriticalFiles");
                logger->Error(L"Group Policy Client (GPSVC) will likely fail at logon", 
                    L"ForcePermissionsOnCriticalFiles");
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::GENERIC_FAILURE,
                    L"Failed to grant SYSTEM access to NTUSER.DAT - GPSVC will fail",
                    L"UserAccountManager") };
            } else {
                logger->Success(L"Verified: SYSTEM has access to NTUSER.DAT - GPSVC should work correctly", 
                    L"ForcePermissionsOnCriticalFiles");
            }
        }
        
        OwLog::Success(L"Critical file permissions configured for: " + username, L"UserAccountManager");
        return { true, {} };
    }

    // =========================================================================
    // Helper: Verify SYSTEM Access to Specific File
    // =========================================================================

    bool UserAccountManager::VerifySystemAccessToFile(const std::wstring& filePath)
    {
        if (filePath.empty() || !std::filesystem::exists(filePath)) {
            return false;
        }

        // Get well-known SYSTEM SID
        std::array<BYTE, SECURITY_MAX_SID_SIZE> systemSidBuffer{};
        DWORD systemSidSize = SECURITY_MAX_SID_SIZE;
        if (!CreateWellKnownSid(WinLocalSystemSid, nullptr, systemSidBuffer.data(), &systemSidSize)) {
            return false;
        }

        // Get the DACL
        PACL pDacl = nullptr;
        PSECURITY_DESCRIPTOR pSD = nullptr;

        DWORD result = GetNamedSecurityInfoW(
            filePath.c_str(),
            SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION,
            nullptr,
            nullptr,
            &pDacl,
            nullptr,
            &pSD
        );

        if (result != ERROR_SUCCESS || !pDacl) {
            if (pSD) LocalFree(pSD);
            return false;
        }

        // Check each ACE for SYSTEM SID
        ACL_SIZE_INFORMATION aclInfo;
        if (!GetAclInformation(pDacl, &aclInfo, sizeof(aclInfo), AclSizeInformation)) {
            LocalFree(pSD);
            return false;
        }

        bool systemHasAccess = false;
        auto* systemSid = reinterpret_cast<PSID>(systemSidBuffer.data());

        for (DWORD i = 0; i < aclInfo.AceCount; i++) {
            LPVOID pAce;
            if (GetAce(pDacl, i, &pAce)) {
                const auto* aceHeader = reinterpret_cast<const ACE_HEADER*>(pAce);
                
                if (aceHeader->AceType == ACCESS_ALLOWED_ACE_TYPE) {
                    auto* allowedAce = reinterpret_cast<ACCESS_ALLOWED_ACE*>(pAce);
                    PSID aceSid = &allowedAce->SidStart;
                    
                    if (EqualSid(aceSid, systemSid)) {
                        // Check if SYSTEM has at least READ access
                        if (allowedAce->Mask & (GENERIC_ALL | GENERIC_READ | FILE_GENERIC_READ)) {
                            systemHasAccess = true;
                            break;
                        }
                    }
                }
            }
        }

        LocalFree(pSD);
        return systemHasAccess;
    }

    // =========================================================================
    // Verify Profile Access
    // =========================================================================

    bool UserAccountManager::VerifyProfileAccess(
        const std::wstring& username,
        const std::wstring& profilePath)
    {
        if (username.empty() || profilePath.empty()) {
            return false;
        }

        // Get user SID
        UserSidInfo sidInfo = GetUserSid(username);
        if (!sidInfo.valid) {
            OwLog::Warn(L"VerifyProfileAccess: Could not get SID for " + username, L"UserAccountManager");
            return false;
        }

        // Check if path exists
        if (!std::filesystem::exists(profilePath)) {
            OwLog::Warn(L"VerifyProfileAccess: Profile path does not exist: " + profilePath, 
                L"UserAccountManager");
            return false;
        }

        // Get the DACL and check if user has access
        PACL pDacl = nullptr;
        PSECURITY_DESCRIPTOR pSD = nullptr;

        DWORD result = GetNamedSecurityInfoW(
            profilePath.c_str(),
            SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION,
            nullptr,
            nullptr,
            &pDacl,
            nullptr,
            &pSD
        );

        if (result != ERROR_SUCCESS || !pDacl) {
            OwLog::Warn(L"VerifyProfileAccess: Could not read security info (error: " + 
                std::to_wstring(result) + L")", L"UserAccountManager");
            if (pSD) LocalFree(pSD);
            return false;
        }

        // Simple check: ensure DACL exists and is not empty
        ACL_SIZE_INFORMATION aclInfo;
        if (!GetAclInformation(pDacl, &aclInfo, sizeof(aclInfo), AclSizeInformation)) {
            LocalFree(pSD);
            return false;
        }

        bool hasUserAccess = false;
        auto* userSid = reinterpret_cast<PSID>(sidInfo.sidBinary.data());

        // Check each ACE for the user SID
        for (DWORD i = 0; i < aclInfo.AceCount; i++) {
            LPVOID pAce;
            if (GetAce(pDacl, i, &pAce)) {
                const auto* aceHeader = reinterpret_cast<const ACE_HEADER*>(pAce);
                
                if (aceHeader->AceType == ACCESS_ALLOWED_ACE_TYPE) {
                    auto* allowedAce = reinterpret_cast<ACCESS_ALLOWED_ACE*>(pAce);
                    PSID aceSid = &allowedAce->SidStart;
                    
                    if (EqualSid(aceSid, userSid)) {
                        hasUserAccess = true;
                        break;
                    }
                }
            }
        }

        LocalFree(pSD);

        if (hasUserAccess) {
            OwLog::Debug(L"VerifyProfileAccess: User has access to profile folder", L"UserAccountManager");
        } else {
            OwLog::Warn(L"VerifyProfileAccess: User may not have proper access", L"UserAccountManager");
        }

        return hasUserAccess;
    }

} // namespace MigrationTool

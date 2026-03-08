// ============================================================================
// UserAccountProfileSetup.cpp - Profile Import Finalization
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
#include "../include/ProfileSecurityManager.hpp"

namespace MigrationTool {

    // =========================================================================
    // Complete Profile Import Finalization
    // =========================================================================

    OwResult UserAccountManager::FinalizeProfileImport(
        const std::wstring& username,
        const std::wstring& profilePath,
        const ProfileImportOptions& options)
    {
        auto* logger = OpLogger::Import();
        OperationScope scope(logger, L"FinalizeProfileImport", L"UserAccountManager");
        
        logger->Info(L"=== FINALIZING PROFILE IMPORT ===", L"FinalizeProfileImport");
        logger->Info(L"Username: " + username, L"FinalizeProfileImport");
        logger->Info(L"Profile path: " + profilePath, L"FinalizeProfileImport");
        logger->Info(L"Options:", L"FinalizeProfileImport");
        logger->Debug(L"  takeOwnership: " + std::wstring(options.takeOwnership ? L"true" : L"false"), L"FinalizeProfileImport");
        logger->Debug(L"  setFullControl: " + std::wstring(options.setFullControl ? L"true" : L"false"), L"FinalizeProfileImport");
        logger->Debug(L"  makeAdministrator: " + std::wstring(options.makeAdministrator ? L"true" : L"false"), L"FinalizeProfileImport");
        
        OwLog::Info(L"Finalizing profile import for: " + username, L"UserAccountManager");

        // Step 1: Create user account if needed
        logger->Info(L"Step 1: Checking/creating user account...", L"FinalizeProfileImport");
        if (!UserExists(username)) {
            logger->Info(L"Creating user account: " + username, L"FinalizeProfileImport");
            OwLog::Info(L"Creating user account: " + username, L"UserAccountManager");
            auto createResult = CreateLocalUser(username, L"", L"", 
                L"User account created by OpenWizz profile import");
            
            if (!createResult.success) {
                logger->Error(L"FAILED to create user account!", L"FinalizeProfileImport");
                return createResult;
            }
            logger->Success(L"User account created", L"FinalizeProfileImport");
        } else {
            logger->Info(L"User account already exists", L"FinalizeProfileImport");
        }

        // Step 2: Get user SID (needed for ACL operations)
        logger->Info(L"Step 2: Getting user SID...", L"FinalizeProfileImport");
        UserSidInfo sidInfo = GetUserSid(username);
        if (!sidInfo.valid) {
            logger->Error(L"FAILED to get SID for user: " + username, L"FinalizeProfileImport");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Failed to get SID for newly created user: " + username,
                L"UserAccountManager") };
        }

        logger->Success(L"User SID: " + sidInfo.sidString, L"FinalizeProfileImport");
        OwLog::Debug(L"User SID: " + sidInfo.sidString, L"UserAccountManager");

        // Step 3: Take ownership of the imported profile folder
        if (options.takeOwnership) {
            logger->Info(L"Step 3: Taking ownership of profile folder...", L"FinalizeProfileImport");
            OwLog::Info(L"Taking ownership of profile folder...", L"UserAccountManager");
            auto ownershipResult = TakeOwnership(profilePath, username, true);
            if (!ownershipResult.success) {
                logger->Warn(L"Ownership change had issues: " + ownershipResult.error.message, L"FinalizeProfileImport");
                OwLog::Warn(L"Ownership change had issues: " + ownershipResult.error.message, 
                    L"UserAccountManager");
                // Continue anyway - might still work
            } else {
                logger->Success(L"Ownership taken successfully", L"FinalizeProfileImport");
            }
        } else {
            logger->Info(L"Step 3: Skipped (takeOwnership=false)", L"FinalizeProfileImport");
        }

        // Step 4: Apply standard profile permissions
        if (options.setFullControl) {
            logger->Info(L"Step 4: Applying profile folder permissions...", L"FinalizeProfileImport");
            OwLog::Info(L"Applying profile folder permissions...", L"UserAccountManager");
            auto aclResult = ApplyProfileFolderPermissions(profilePath, username);
            if (!aclResult.success) {
                logger->Error(L"FAILED to set profile permissions: " + aclResult.error.message, L"FinalizeProfileImport");
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::GENERIC_FAILURE,
                    L"Failed to set profile permissions: " + aclResult.error.message,
                    L"UserAccountManager") };
            }
            logger->Success(L"Profile permissions applied", L"FinalizeProfileImport");
        } else {
            logger->Info(L"Step 4: Skipped (setFullControl=false)", L"FinalizeProfileImport");
        }

        // Step 5: Add user to appropriate groups
        logger->Info(L"Step 5: Adding user to groups...", L"FinalizeProfileImport");
        AddToUsers(username);  // Always add to Users group

        if (options.makeAdministrator) {
            logger->Info(L"Adding user to Administrators group...", L"FinalizeProfileImport");
            OwLog::Info(L"Adding user to Administrators group...", L"UserAccountManager");
            auto adminResult = AddToAdministrators(username);
            if (!adminResult.success) {
                logger->Warn(L"Failed to add to Administrators: " + adminResult.error.message, L"FinalizeProfileImport");
                OwLog::Warn(L"Failed to add to Administrators: " + adminResult.error.message, 
                    L"UserAccountManager");
            } else {
                logger->Success(L"User added to Administrators group", L"FinalizeProfileImport");
            }
        }

        // Step 6: Verify access (optional check)
        logger->Info(L"Step 6: Verifying profile access...", L"FinalizeProfileImport");
        if (!VerifyProfileAccess(username, profilePath)) {
            logger->Warn(L"Profile access verification returned warnings", L"FinalizeProfileImport");
            OwLog::Warn(L"Profile access verification returned warnings", L"UserAccountManager");
        } else {
            logger->Success(L"Profile access verified", L"FinalizeProfileImport");
        }

        // Step 7: Configure logon rights and account state
        logger->Info(L"Step 7: Configuring user logon rights...", L"FinalizeProfileImport");
        OwLog::Info(L"Configuring logon rights for imported user...", L"UserAccountManager");
        auto rightsResult = ConfigureImportedUserRights(username, false);
        if (!rightsResult.success) {
            logger->Warn(L"Failed to configure logon rights: " + rightsResult.error.message, L"FinalizeProfileImport");
            OwLog::Warn(L"Failed to configure logon rights: " + rightsResult.error.message, 
                L"UserAccountManager");
            // Don't fail the entire import, but warn the user
        } else {
            logger->Success(L"Logon rights configured successfully", L"FinalizeProfileImport");
        }

        // Step 8: CRITICAL - Force permissions on hidden/system files (NTUSER.DAT, etc.)
        logger->Info(L"Step 8: Forcing permissions on critical profile files (NTUSER.DAT)...", L"FinalizeProfileImport");
        OwLog::Info(L"Forcing permissions on critical files to fix group policy issues...", L"UserAccountManager");
        auto criticalFilesResult = ForcePermissionsOnCriticalFiles(profilePath, username);
        if (!criticalFilesResult.success) {
            logger->Warn(L"Failed to set permissions on some critical files: " + criticalFilesResult.error.message, 
                L"FinalizeProfileImport");
            OwLog::Warn(L"Critical file permissions may be incomplete: " + criticalFilesResult.error.message, 
                L"UserAccountManager");
            // Don't fail - folder permissions might be enough
        } else {
            logger->Success(L"Critical file permissions set (fixes NTUSER.DAT access for SYSTEM)", L"FinalizeProfileImport");
        }

        // Step 9: Verify SYSTEM access to prevent GPSVC errors
        logger->Info(L"Step 9: Verifying SYSTEM access to NTUSER.DAT...", L"FinalizeProfileImport");
        if (!ProfileSecurityManager::VerifySystemAccess(profilePath)) {
            logger->Warn(L"SYSTEM may not have access to NTUSER.DAT - GPSVC errors possible", L"FinalizeProfileImport");
            OwLog::Warn(L"SYSTEM access to NTUSER.DAT could not be verified", L"UserAccountManager");
            // Attempt one more repair using ProfileSecurityManager
            logger->Info(L"Attempting additional NTUSER.DAT repair...", L"FinalizeProfileImport");
            auto repairResult = ProfileSecurityManager::RepairNtuserDat(profilePath, username);
            if (repairResult.success) {
                logger->Success(L"Additional NTUSER.DAT repair completed", L"FinalizeProfileImport");
            }
        } else {
            logger->Success(L"SYSTEM access to NTUSER.DAT verified - GPSVC should work correctly", L"FinalizeProfileImport");
        }

        logger->Success(L"=== PROFILE IMPORT FINALIZED ===", L"FinalizeProfileImport");
        OwLog::Success(L"Profile import finalized for: " + username, L"UserAccountManager");
        
        scope.SetSuccess(true);
        scope.AddDetail(L"SID=" + sidInfo.sidString);
        return { true, {} };
    }

} // namespace MigrationTool

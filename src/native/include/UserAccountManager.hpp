// ============================================================================
// UserAccountManager.hpp - Windows User Account Management
// OpenWizz Profile Migration Tool
//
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

#pragma once

#include <string>
#include <vector>
#include <windows.h>
#include "ErrorHandling.hpp"

namespace MigrationTool {

    /// <summary>
    /// User SID information
    /// </summary>
    struct UserSidInfo {
        bool valid = false;
        std::wstring sidString;          // SID as string (e.g., "S-1-5-21-...")
        std::vector<BYTE> sidBinary;     // Raw SID binary data
        std::wstring domainName;         // Domain name
        SID_NAME_USE sidType = SidTypeUnknown;            // Type of SID (user, group, etc.)
    };

    /// <summary>
    /// Profile import finalization options
    /// </summary>
    struct ProfileImportOptions {
        bool makeAdministrator = false;       // Add user to Administrators group
        bool takeOwnership = true;            // Take ownership of files
        bool setFullControl = true;           // Grant Full Control to user
        bool inheritPermissions = true;       // Enable permission inheritance
        bool removeOldOwner = false;          // Remove old owner's permissions
        bool addSystemAccess = true;          // Ensure SYSTEM has access
        bool addAdministratorsAccess = true;  // Ensure Administrators have access
    };

    /// <summary>
    /// Manages Windows local user accounts and profile permissions
    /// </summary>
    class UserAccountManager {
    public:
        /// <summary>
        /// Checks if a local user account exists
        /// </summary>
        /// <param name="username">Username to check</param>
        /// <returns>True if account exists</returns>
        static bool UserExists(const std::wstring& username);

        /// <summary>
        /// Creates a new local user account
        /// </summary>
        /// <param name="username">Username for the new account</param>
        /// <param name="password">Password (empty for no password)</param>
        /// <param name="fullName">Full name (optional)</param>
        /// <param name="description">Description (optional)</param>
        /// <returns>Operation result</returns>
        static OwResult CreateLocalUser(
            const std::wstring& username,
            const std::wstring& password = L"",
            const std::wstring& fullName = L"",
            const std::wstring& description = L"Migrated user account");

        /// <summary>
        /// Adds a user to the Administrators group
        /// </summary>
        static OwResult AddToAdministrators(const std::wstring& username);

        /// <summary>
        /// Adds a user to the Users group
        /// </summary>
        static OwResult AddToUsers(const std::wstring& username);

        // =====================================================================
        // NEW: SID and ACL Management Functions
        // =====================================================================

        /// <summary>
        /// Gets the SID (Security Identifier) for a user account
        /// </summary>
        /// <param name="username">Username to look up (can be "DOMAIN\\user" or just "user")</param>
        /// <returns>UserSidInfo with SID details, valid=false if lookup failed</returns>
        static UserSidInfo GetUserSid(const std::wstring& username);

        /// <summary>
        /// Converts a SID to its string representation
        /// </summary>
        static std::wstring SidToString(PSID sid);

        /// <summary>
        /// Converts a SID string to a binary SID
        /// </summary>
        static std::vector<BYTE> StringToSid(const std::wstring& sidString);

        /// <summary>
        /// Sets Full Control ACL permissions for a user on a folder and all subfolders
        /// This is CRITICAL for imported profiles - files have ACLs from old machine
        /// </summary>
        /// <param name="path">Path to folder (or file)</param>
        /// <param name="username">Username to grant permissions</param>
        /// <param name="inherit">Apply to subfolders and files</param>
        /// <returns>Operation result</returns>
        static OwResult SetFullControlForUser(
            const std::wstring& path,
            const std::wstring& username,
            bool inherit = true);

        /// <summary>
        /// Takes ownership of a folder and all contents for a user
        /// Required before setting ACLs on files owned by another user
        /// </summary>
        static OwResult TakeOwnership(
            const std::wstring& path,
            const std::wstring& username,
            bool recursive = true);

        /// <summary>
        /// Applies standard Windows profile folder permissions
        /// Sets: User (Full Control), SYSTEM (Full Control), Administrators (Full Control)
        /// </summary>
        static OwResult ApplyProfileFolderPermissions(
            const std::wstring& profilePath,
            const std::wstring& username);

        /// <summary>
        /// Forces correct permissions on critical profile files (NTUSER.DAT, etc.)
        /// These files are often hidden/system and may have protected ACLs
        /// CRITICAL for fixing "Denied by group policy" login errors
        /// </summary>
        static OwResult ForcePermissionsOnCriticalFiles(
            const std::wstring& profilePath,
            const std::wstring& username);

        /// <summary>
        /// Complete profile import finalization:
        /// 1. Creates user account if needed
        /// 2. Gets user SID
        /// 3. Takes ownership of imported folder
        /// 4. Sets Full Control ACLs for the user
        /// 5. Ensures SYSTEM and Administrators have access
        /// 6. Adds user to appropriate groups
        /// </summary>
        /// <param name="username">Username for the account</param>
        /// <param name="profilePath">Path to imported profile folder (e.g., C:\Users\Username)</param>
        /// <param name="options">Import options</param>
        /// <returns>Operation result</returns>
        static OwResult FinalizeProfileImport(
            const std::wstring& username,
            const std::wstring& profilePath,
            const ProfileImportOptions& options = ProfileImportOptions());

        /// <summary>
        /// Verifies that a user can access their profile folder
        /// </summary>
        static bool VerifyProfileAccess(
            const std::wstring& username,
            const std::wstring& profilePath);

        // =====================================================================
        // NEW: Logon Rights and Account State Management
        // =====================================================================

        /// <summary>
        /// Grants "Allow log on locally" right to a user
        /// Required for users to log in interactively on the machine
        /// </summary>
        /// <param name="username">Username to grant logon right</param>
        /// <returns>Operation result</returns>
        static OwResult GrantLogonLocally(const std::wstring& username);

        /// <summary>
        /// Grants "Allow log on through Remote Desktop Services" right
        /// </summary>
        static OwResult GrantRemoteDesktopLogon(const std::wstring& username);

        /// <summary>
        /// Enables a user account (clears UF_ACCOUNTDISABLE flag)
        /// </summary>
        /// <param name="username">Username to enable</param>
        /// <returns>Operation result</returns>
        static OwResult EnableAccount(const std::wstring& username);

        /// <summary>
        /// Unlocks a locked user account
        /// </summary>
        /// <param name="username">Username to unlock</param>
        /// <returns>Operation result</returns>
        static OwResult UnlockAccount(const std::wstring& username);

        /// <summary>
        /// Checks if a user has "Allow log on locally" right
        /// </summary>
        /// <param name="username">Username to check</param>
        /// <returns>True if user has logon right</returns>
        static bool HasLogonLocally(const std::wstring& username);

        /// <summary>
        /// Gets user account flags (disabled, locked, password expired, etc.)
        /// </summary>
        /// <param name="username">Username to query</param>
        /// <param name="flags">Output: User account flags (UF_* constants)</param>
        /// <returns>True if successful</returns>
        static bool GetAccountFlags(const std::wstring& username, DWORD& flags);

        /// <summary>
        /// Configures all necessary rights for a newly imported user:
        /// - Enables account
        /// - Unlocks if locked
        /// - Grants logon locally right
        /// - Optionally grants remote desktop logon
        /// </summary>
        /// <param name="username">Username to configure</param>
        /// <param name="enableRemoteDesktop">Also grant RDP logon right</param>
        /// <returns>Operation result</returns>
        static OwResult ConfigureImportedUserRights(
            const std::wstring& username, 
            bool enableRemoteDesktop = false);

        /// <summary>
        /// Delete a Windows local user account from SAM (Security Account Manager)
        /// This removes the account from login screen and user management
        /// CRITICAL for complete profile deletion - removes account identity
        /// </summary>
        /// <param name="username">Username to delete</param>
        /// <returns>Operation result</returns>
        static OwResult DeleteLocalUser(const std::wstring& username);

        /// <summary>
        /// Sets the password for a target (migrated) Windows account using
        /// NetUserSetInfo with USER_INFO_1003 and forces UF_PASSWORD_REQD.
        ///
        /// Uses exclusively Netapi32.lib — zero external dependencies.
        ///
        /// Security guarantees:
        ///   1. The password is injected into the SAM database securely via
        ///      the NetApi32 RPC channel.
        ///   2. UF_PASSWORD_REQD is set on the account so Windows never allows
        ///      a blank-password logon for this user.
        ///   3. The in-memory password buffer is wiped after the call.
        /// </summary>
        /// <param name="username">Target local user account</param>
        /// <param name="password">New password to set (must meet complexity policy)</param>
        /// <returns>Operation result</returns>
        static OwResult SetTargetAccountPassword(
            const std::wstring& username,
            const std::wstring& password);

    private:
        /// <summary>
        /// Internal helper to enable SE_TAKE_OWNERSHIP_NAME privilege
        /// </summary>
        static bool EnableTakeOwnershipPrivilege();

        /// <summary>
        /// Internal helper to enable SE_RESTORE_NAME privilege
        /// </summary>
        static bool EnableRestorePrivilege();

        /// <summary>
        /// Internal helper to enable SE_SECURITY_NAME privilege
        /// </summary>
        static bool EnableSecurityPrivilege();

        /// <summary>
        /// Applies ACL to a single file/folder
        /// </summary>
        static DWORD ApplyAclToPath(
            const std::wstring& path,
            PSID userSid,
            DWORD accessMask,
            bool inherit);

        /// <summary>
        /// Verifies that SYSTEM has read access to a specific file
        /// Critical for ensuring Group Policy Client (GPSVC) can access NTUSER.DAT
        /// </summary>
        static bool VerifySystemAccessToFile(const std::wstring& filePath);
    };

} // namespace MigrationTool

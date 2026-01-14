// ============================================================================
// UserAccountManager.hpp - Windows User Account Management
// OpenWizz Profile Migration Tool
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
    };

} // namespace MigrationTool

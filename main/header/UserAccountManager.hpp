// ============================================================================
// UserAccountManager.hpp - Windows User Account Management
// OpenWizz Profile Migration Tool
// ============================================================================

#pragma once

#include <string>
#include <windows.h>
#include "ErrorHandling.hpp"

namespace MigrationTool {

    /// <summary>
    /// Manages Windows local user accounts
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
    };

} // namespace MigrationTool

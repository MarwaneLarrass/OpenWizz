// ============================================================================
// UserAccountManager.hpp - User Account Creation and Management
// OpenWizz Profile Migration Tool
//
// Purpose:
// - Create new local Windows user accounts
// - Manage user account properties
// - Handle account creation for profile imports
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#pragma once

#include <string>
#include "ErrorHandling.hpp"

namespace MigrationTool {

    /// <summary>
    /// User account manager for creating and managing Windows user accounts
    /// </summary>
    class UserAccountManager {
    public:
        /// <summary>
        /// Creates a new local user account
        /// </summary>
        /// <param name="username">Username for the new account</param>
        /// <param name="password">Initial password (empty for no password)</param>
        /// <param name="fullName">Full name of the user</param>
        /// <param name="description">Account description</param>
        /// <returns>Operation result with success/failure</returns>
        static OwResult CreateLocalUser(
            const std::wstring& username,
            const std::wstring& password = L"",
            const std::wstring& fullName = L"",
            const std::wstring& description = L"");

        /// <summary>
        /// Checks if a user account exists
        /// </summary>
        /// <param name="username">Username to check</param>
        /// <returns>True if account exists</returns>
        static bool UserExists(const std::wstring& username);

        /// <summary>
        /// Sets password for an existing user
        /// </summary>
        /// <param name="username">Username</param>
        /// <param name="password">New password</param>
        /// <returns>Operation result</returns>
        static OwResult SetPassword(
            const std::wstring& username,
            const std::wstring& password);

        /// <summary>
        /// Enables or disables a user account
        /// </summary>
        /// <param name="username">Username</param>
        /// <param name="enabled">True to enable, false to disable</param>
        /// <returns>Operation result</returns>
        static OwResult SetAccountEnabled(
            const std::wstring& username,
            bool enabled);

        /// <summary>
        /// Adds user to a local group (e.g., "Administrators", "Users")
        /// </summary>
        /// <param name="username">Username</param>
        /// <param name="groupName">Group name</param>
        /// <returns>Operation result</returns>
        static OwResult AddToGroup(
            const std::wstring& username,
            const std::wstring& groupName);
    };

} // namespace MigrationTool

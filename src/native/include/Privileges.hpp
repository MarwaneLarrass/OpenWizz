// ============================================================================
// Privileges.hpp
// Windows privileges management module
//
// Responsibilities:
// - Check for administrator rights
// - Enable system privileges
// - Privilege diagnostics
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include <string>
#include <vector>

namespace MigrationTool {
    namespace OwSecurity {

        // =========================================================================
        // Structures
        // =========================================================================

        /// <summary>
        /// State of a system privilege
        /// </summary>
        struct PrivilegeState {
            std::wstring name;      // Privilege name (e.g., "SeBackupPrivilege")
            bool present = false;   // Is the privilege present in the token?
            bool enabled = false;   // Is the privilege enabled?
        };

        // =========================================================================
        // Public Functions
        // =========================================================================

        /// <summary>
        /// Check if the process is running with administrator rights
        /// </summary>
        /// <returns>true if administrator, false otherwise</returns>
        bool IsRunAsAdmin();

        /// <summary>
        /// Enable a system privilege by name
        /// </summary>
        /// <param name="privilegeName">Privilege name (e.g., SE_BACKUP_NAME)</param>
        /// <returns>true if activation successful, false otherwise</returns>
        bool EnablePrivilege(const wchar_t* privilegeName);

        /// <summary>
        /// Enable essential privileges for migration
        /// Target: SE_BACKUP_NAME and SE_RESTORE_NAME
        /// </summary>
        /// <returns>true if at least critical privileges are enabled</returns>
        bool EnableCorePrivileges();

        /// <summary>
        /// Get the state of key system privileges
        /// </summary>
        /// <returns>Vector containing the state of each privilege</returns>
        std::vector<PrivilegeState> GetCorePrivilegesState();

    } // namespace OwSecurity
} // namespace MigrationTool
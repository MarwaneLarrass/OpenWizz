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
#include "../include/Privileges.hpp"
#include <windows.h>
#include <cstring>
#include <cstdint>
#include <vector>
#include <string>

using namespace MigrationTool::OwSecurity;

// ============================================================================
// Exported Structures (must match C# interop)
// ============================================================================

#pragma pack(push, 4)

/// <summary>
/// State of a single privilege - matches C# PrivilegeState struct
/// </summary>
struct ExportedPrivilegeState {
    wchar_t name[64];       // Privilege name (e.g., "SeBackupPrivilege")
    int32_t present;        // Is the privilege present in the token?
    int32_t enabled;        // Is the privilege enabled?
};

/// <summary>
/// Result of privilege operations - matches C# PrivilegeResult struct
/// </summary>
struct ExportedPrivilegeResult {
    int32_t success;
    int32_t isAdmin;
    int32_t backupPrivilegeEnabled;
    int32_t restorePrivilegeEnabled;
    int32_t debugPrivilegeEnabled;
    int32_t takeOwnershipEnabled;
    wchar_t errorMessage[256];
    int32_t lastWin32Error;
};

#pragma pack(pop)

// ============================================================================
// Helper Functions
// ============================================================================

static void SafeCopyWString(wchar_t* dest, size_t destSize, const std::wstring& src) {
    if (dest && destSize > 0) {
        wcsncpy_s(dest, destSize, src.c_str(), _TRUNCATE);
    }
}

// ============================================================================
// Exported Functions
// ============================================================================

extern "C" {

/// <summary>
/// Check if the current process is running with administrator rights
/// </summary>
/// <returns>1 if admin, 0 if not</returns>
__declspec(dllexport) int32_t __stdcall Privilege_IsRunAsAdmin() {
    return IsRunAsAdmin() ? 1 : 0;
}

/// <summary>
/// Enable a specific Windows privilege by name
/// </summary>
/// <param name="privilegeName">Privilege name (e.g., "SeBackupPrivilege")</param>
/// <returns>1 if successful, 0 if failed</returns>
__declspec(dllexport) int32_t __stdcall Privilege_EnableByName(const wchar_t* privilegeName) {
    if (!privilegeName || privilegeName[0] == L'\0') {
        return 0;
    }
    return EnablePrivilege(privilegeName) ? 1 : 0;
}

/// <summary>
/// Enable core migration privileges: SeBackupPrivilege and SeRestorePrivilege
/// These are required for:
/// - Reading files regardless of ACLs (NTUSER.DAT, locked files)
/// - Writing files and registry with full access
/// - VSS operations
/// </summary>
/// <returns>1 if all critical privileges enabled, 0 if failed</returns>
__declspec(dllexport) int32_t __stdcall Privilege_EnableCorePrivileges() {
    return EnableCorePrivileges() ? 1 : 0;
}

/// <summary>
/// Enable core privileges and return detailed result
/// </summary>
/// <param name="result">Output structure with privilege states</param>
/// <returns>1 if all critical privileges enabled, 0 if any failed</returns>
__declspec(dllexport) int32_t __stdcall Privilege_EnableCorePrivilegesEx(
    ExportedPrivilegeResult* result) {
    
    if (!result) {
        return 0;
    }

    // Initialize result
    memset(result, 0, sizeof(ExportedPrivilegeResult));
    result->isAdmin = IsRunAsAdmin() ? 1 : 0;

    if (!result->isAdmin) {
        SafeCopyWString(result->errorMessage, 256, 
            L"Process is not running as Administrator. Privileges cannot be enabled.");
        result->lastWin32Error = ERROR_ACCESS_DENIED;
        return 0;
    }

    // Enable SeBackupPrivilege (critical for reading locked files)
    result->backupPrivilegeEnabled = EnablePrivilege(SE_BACKUP_NAME) ? 1 : 0;
    
    // Enable SeRestorePrivilege (critical for writing and registry)
    result->restorePrivilegeEnabled = EnablePrivilege(SE_RESTORE_NAME) ? 1 : 0;
    
    // Enable SeDebugPrivilege (optional, for process access)
    result->debugPrivilegeEnabled = EnablePrivilege(SE_DEBUG_NAME) ? 1 : 0;
    
    // Enable SeTakeOwnershipPrivilege (for taking ownership of files)
    result->takeOwnershipEnabled = EnablePrivilege(SE_TAKE_OWNERSHIP_NAME) ? 1 : 0;

    // Success requires at least Backup and Restore privileges
    result->success = (result->backupPrivilegeEnabled && result->restorePrivilegeEnabled) ? 1 : 0;

    if (!result->success) {
        if (!result->backupPrivilegeEnabled && !result->restorePrivilegeEnabled) {
            SafeCopyWString(result->errorMessage, 256,
                L"Failed to enable SeBackupPrivilege and SeRestorePrivilege");
        } else if (!result->backupPrivilegeEnabled) {
            SafeCopyWString(result->errorMessage, 256,
                L"Failed to enable SeBackupPrivilege");
        } else {
            SafeCopyWString(result->errorMessage, 256,
                L"Failed to enable SeRestorePrivilege");
        }
        result->lastWin32Error = static_cast<int32_t>(GetLastError());
    }

    return result->success;
}

/// <summary>
/// Get the current state of all core privileges
/// </summary>
/// <param name="states">Output array for privilege states</param>
/// <param name="maxCount">Maximum number of states to return</param>
/// <returns>Number of privileges returned</returns>
__declspec(dllexport) int32_t __stdcall Privilege_GetCorePrivilegesState(
    ExportedPrivilegeState* states,
    int32_t maxCount) {
    
    if (!states || maxCount <= 0) {
        return 0;
    }

    std::vector<PrivilegeState> coreStates = GetCorePrivilegesState();
    
    int32_t count = 0;
    for (size_t i = 0; i < coreStates.size() && count < maxCount; i++) {
        SafeCopyWString(states[count].name, 64, coreStates[i].name);
        states[count].present = coreStates[i].present ? 1 : 0;
        states[count].enabled = coreStates[i].enabled ? 1 : 0;
        count++;
    }

    return count;
}

/// <summary>
/// Check if all required privileges for migration are available
/// </summary>
/// <returns>1 if ready for migration, 0 if not</returns>
__declspec(dllexport) int32_t __stdcall Privilege_IsReadyForMigration() {
    if (!IsRunAsAdmin()) {
        return 0;
    }

    std::vector<PrivilegeState> states = GetCorePrivilegesState();
    
    bool hasBackup = false;
    bool hasRestore = false;

    for (const auto& state : states) {
        if (state.name == SE_BACKUP_NAME && state.enabled) {
            hasBackup = true;
        }
        if (state.name == SE_RESTORE_NAME && state.enabled) {
            hasRestore = true;
        }
    }

    return (hasBackup && hasRestore) ? 1 : 0;
}

/// <summary>
/// Get diagnostic information about the current privilege state
/// </summary>
/// <param name="diagnostics">Output buffer for diagnostic text</param>
/// <param name="bufferSize">Size of output buffer</param>
/// <returns>1 if successful</returns>
__declspec(dllexport) int32_t __stdcall Privilege_GetDiagnostics(
    wchar_t* diagnostics,
    int32_t bufferSize) {
    
    if (!diagnostics || bufferSize <= 0) {
        return 0;
    }

    std::wstring diag;
    diag += L"=== Privilege Diagnostics ===\n";
    diag += IsRunAsAdmin() ? L"Running as Administrator: YES\n" : L"Running as Administrator: NO\n";
    diag += L"\nPrivilege States:\n";

    std::vector<PrivilegeState> states = GetCorePrivilegesState();
    for (const auto& state : states) {
        diag += L"  " + state.name + L": ";
        if (!state.present) {
            diag += L"NOT PRESENT\n";
        } else if (state.enabled) {
            diag += L"ENABLED\n";
        } else {
            diag += L"DISABLED\n";
        }
    }

    diag += L"\nFor full migration capability, enable:\n";
    diag += L"  - SeBackupPrivilege (read locked files)\n";
    diag += L"  - SeRestorePrivilege (write with full access)\n";

    SafeCopyWString(diagnostics, static_cast<size_t>(bufferSize), diag);
    return 1;
}

} // extern "C"

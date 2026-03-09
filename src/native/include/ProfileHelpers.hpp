// ============================================================================
// ProfileHelpers.hpp - Profile Manager Helper Functions
// OpenWizz Profile Migration Tool
//
// Contains extracted helper functions for profile operations to reduce
// the complexity of ProfileManager.cpp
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
#include <array>
#include <filesystem>
#include <functional>
#include <atomic>
#include <mutex>
#include <cstdint>
#include <Windows.h>

namespace MigrationTool {

    // Forward declarations
    class VssHelper;
    struct ImportResult;

    // ========================================================================
    // Helper Types
    // ========================================================================

    /// <summary>
    /// Result of restoring a single folder during import
    /// </summary>
    struct RestoreFolderResult {
        uint64_t filesRestored = 0;
        uint64_t bytesRestored = 0;
        uint64_t filesFailed = 0;
        bool success = true;
    };

    /// <summary>
    /// Statistics from folder restoration
    /// </summary>
    struct RestoreStats {
        uint64_t filesRestored = 0;
        uint64_t bytesRestored = 0;
        uint64_t filesFailed = 0;
    };

    // ========================================================================
    // Cleanup Helpers
    // ========================================================================

    /// <summary>
    /// Safely cleanup a filesystem path, ignoring errors
    /// </summary>
    void SafeCleanup(const std::filesystem::path& path) noexcept;

    /// <summary>
    /// Check if a path is safe (no path traversal, reasonable length)
    /// </summary>
    bool IsPathSafe(std::wstring_view path);

    // ========================================================================
    // User Account Helpers
    // ========================================================================

    /// <summary>
    /// Check if user account exists using NetUserGetInfo
    /// </summary>
    bool CheckUserExistsNetApi(const std::wstring& username);

    /// <summary>
    /// Translate NetAPI error codes to human-readable messages
    /// </summary>
    std::wstring GetNetApiErrorMessage(unsigned long status);

    // ========================================================================
    // File Copy Helpers
    // ========================================================================

    /// <summary>
    /// Copy NTUSER.DAT using VSS snapshot if available
    /// </summary>
    void CopyNtuserDat(
        const std::wstring& sourcePath, 
        const std::filesystem::path& destPath, 
        VssHelper* vss);

    /// <summary>
    /// Restore NTUSER.DAT during import
    /// </summary>
    void RestoreNtuserDat(
        const std::wstring& extractDir, 
        const std::wstring& profilePath);

    /// <summary>
    /// Translate SIDs inside NTUSER.DAT after restoration
    /// This is CRITICAL for fixing "Accès refusé" (Access Denied) after profile migration
    /// The internal registry ACLs must reference the new user's SID, not the source user
    /// </summary>
    /// <param name="profilePath">Path to the target profile directory</param>
    /// <param name="sourceSid">Original user's SID (from archive manifest)</param>
    /// <param name="targetSid">New user's SID</param>
    /// <returns>True if translation succeeded or was not needed, false on failure</returns>
    bool TranslateNtuserDatSids(
        const std::wstring& profilePath,
        const std::wstring& sourceSid,
        const std::wstring& targetSid);

    // ========================================================================
    // Folder Restoration Helpers
    // ========================================================================

    /// <summary>
    /// Restore a single folder during import
    /// </summary>
    RestoreFolderResult RestoreFolder(
        const std::filesystem::path& folderName,
        const std::filesystem::path& filesDir,
        const std::filesystem::path& profilePath,
        bool overwriteExisting);

    /// <summary>
    /// Progress callback type for folder restoration
    /// </summary>
    using ProgressCallback = std::function<void(const std::wstring&, int)>;

    /// <summary>
    /// Restore folders in parallel
    /// </summary>
    RestoreStats RestoreFoldersParallel(
        const std::vector<std::wstring>& folders,
        const std::filesystem::path& filesDir,
        const std::filesystem::path& profilePath,
        bool overwriteExisting,
        int totalFolders,
        const ProgressCallback& progressCallback,
        ImportResult& importResult);

    /// <summary>
    /// Restore folders sequentially
    /// </summary>
    RestoreStats RestoreFoldersSequential(
        const std::vector<std::wstring>& folders,
        const std::filesystem::path& filesDir,
        const std::filesystem::path& profilePath,
        bool overwriteExisting,
        int totalFolders,
        const ProgressCallback& progressCallback,
        ImportResult& importResult);

    // ========================================================================
    // User Deletion Helpers (Phase 1-3)
    // ========================================================================

    /// Forward declarations for deletion structures
    struct UserTraceInfo;
    struct UserDeletionOptions;

    /// <summary>
    /// Phase 1: Detects all traces of a user across SAM, Registry, and Disk
    /// Implements "Radar Detection" from cahier des charges
    /// </summary>
    UserTraceInfo DetectAllUserTraces(const std::wstring& username);

    /// <summary>
    /// Scans ProfileList registry for all SIDs matching username
    /// </summary>
    std::vector<std::wstring> ScanProfileListRegistry(const std::wstring& username);

    /// <summary>
    /// Scans C:\Users for all folders matching username (including .SUFFIX)
    /// </summary>
    std::vector<std::wstring> ScanUsersFolders(const std::wstring& username);

    /// <summary>
    /// Phase 2: Validates deletion safety (protected accounts check)
    /// </summary>
    bool ValidateDeletionSafety(const UserTraceInfo& traces, std::vector<std::wstring>& warnings);

    /// <summary>
    /// Checks if account is protected (System, Administrator, Default, etc.)
    /// </summary>
    bool IsProtectedAccount(const std::wstring& username);

    /// <summary>
    /// Phase 3: Force logoff user if connected
    /// </summary>
    bool ForceLogoffUser(const std::wstring& username, DWORD sessionId);

    /// <summary>
    /// Kill all processes owned by username
    /// </summary>
    uint32_t KillUserProcesses(const std::wstring& username, const std::vector<DWORD>& processIds);

    /// <summary>
    /// Takes ownership recursively (required before deletion)
    /// </summary>
    bool TakeOwnershipRecursive(const std::wstring& path);

    /// <summary>
    /// Grant full control recursively to current user
    /// </summary>
    bool GrantFullControlRecursive(const std::wstring& path);

} // namespace MigrationTool

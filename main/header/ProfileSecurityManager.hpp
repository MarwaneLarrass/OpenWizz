// ============================================================================
// ProfileSecurityManager.hpp - Profile-Specific Security Operations
// OpenWizz Profile Migration Tool
//
// Purpose:
// - High-level security operations for user profile folders
// - NTUSER.DAT repair with proper file attribute handling
// - GPSVC error prevention through correct ACL application
// - Administrator group membership with retry logic
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include "SecurityUtils.hpp"
#include "ErrorHandling.hpp"
#include <string>
#include <vector>

namespace MigrationTool {

// ============================================================================
// Profile Security Options
// ============================================================================

struct ProfileSecurityOptions {
    bool takeOwnership = true;          // Change file ownership to user
    bool setFullControl = true;         // Grant Full Control ACL
    bool ensureSystemAccess = true;     // CRITICAL: Ensure SYSTEM has access (fixes GPSVC)
    bool ensureAdminAccess = true;      // Ensure Administrators have access
    bool protectDacl = true;            // Disable inheritance from parent
    bool repairNtuserDat = true;        // Special handling for NTUSER.DAT files
    bool restoreFileAttributes = true;  // Restore Hidden/System after ACL changes
};

// ============================================================================
// Admin Promotion Options
// ============================================================================

struct AdminPromotionOptions {
    bool useSidBasedLookup = true;      // Use WinBuiltinAdministratorsSid instead of name
    int maxRetries = 10;                // Max retries if user not found in SAM
    DWORD retryDelayMs = 100;           // Delay between retries
    bool waitForSamCommit = true;       // Wait for SAM to commit before adding to group
};

// ============================================================================
// Detailed Result Structure
// ============================================================================

struct ProfileSecurityResult {
    bool success = false;
    int itemsProcessed = 0;
    int itemsSucceeded = 0;
    int itemsFailed = 0;
    std::wstring lastErrorMessage;
    DWORD lastWin32Error = 0;
    std::vector<std::wstring> warnings;  // Non-fatal warnings during operation
    bool verificationPassed = false;     // TRUE if SYSTEM access was verified
    
    /// <summary>
    /// Returns success rate as percentage
    /// </summary>
    [[nodiscard]] double SuccessRate() const noexcept {
        if (itemsProcessed == 0) return 100.0;
        return (static_cast<double>(itemsSucceeded) / itemsProcessed) * 100.0;
    }
    
    /// <summary>
    /// Returns true if operation mostly succeeded (>50%)
    /// </summary>
    [[nodiscard]] bool MostlySucceeded() const noexcept {
        return SuccessRate() >= 50.0;
    }
};

// ============================================================================
// ProfileSecurityManager Class
// ============================================================================

/// <summary>
/// Manages security operations on user profile folders
/// Handles the critical NTUSER.DAT permissions for GPSVC access
/// </summary>
class ProfileSecurityManager {
public:
    // =========================================================================
    // Core Profile Security Operations
    // =========================================================================

    /// <summary>
    /// Apply complete security configuration to a profile folder
    /// This is the main entry point for post-import security setup
    /// </summary>
    /// <param name="profilePath">Full path to user profile (e.g., C:\Users\John)</param>
    /// <param name="username">Username to grant access</param>
    /// <param name="options">Security options</param>
    /// <returns>Detailed result with processed item counts</returns>
    static ProfileSecurityResult ApplyProfileSecurity(
        const std::wstring& profilePath,
        const std::wstring& username,
        const ProfileSecurityOptions& options = ProfileSecurityOptions());

    /// <summary>
    /// Repair NTUSER.DAT and related critical files
    /// FIXES: GPSVC "Access Denied" / "denied by group policy" errors
    /// </summary>
    /// <param name="profilePath">Full path to user profile</param>
    /// <param name="username">Username to grant access</param>
    /// <returns>Result with repair status</returns>
    static ProfileSecurityResult RepairNtuserDat(
        const std::wstring& profilePath,
        const std::wstring& username);

    /// <summary>
    /// Take ownership of entire profile folder recursively
    /// </summary>
    /// <param name="profilePath">Full path to user profile</param>
    /// <param name="username">Username to become owner</param>
    /// <returns>Result with processed item counts</returns>
    static ProfileSecurityResult TakeProfileOwnership(
        const std::wstring& profilePath,
        const std::wstring& username);

    // =========================================================================
    // Administrator Group Management
    // =========================================================================

    /// <summary>
    /// Add user to Administrators group with retry logic
    /// FIXES: Admin elevation failure after account creation
    /// Uses SID-based group lookup for locale independence
    /// </summary>
    /// <param name="username">Username to add to Administrators</param>
    /// <param name="options">Retry and timing options</param>
    /// <returns>Operation result</returns>
    static OwResult PromoteToAdministrator(
        const std::wstring& username,
        const AdminPromotionOptions& options = AdminPromotionOptions());

    /// <summary>
    /// Add user to a specific group by well-known SID
    /// </summary>
    /// <param name="username">Username to add</param>
    /// <param name="groupSidType">Well-known SID type (e.g., WinBuiltinAdministratorsSid)</param>
    /// <param name="options">Retry options</param>
    /// <returns>Operation result</returns>
    static OwResult AddToGroupBySid(
        const std::wstring& username,
        WELL_KNOWN_SID_TYPE groupSidType,
        const AdminPromotionOptions& options = AdminPromotionOptions());

    // =========================================================================
    // Verification Operations
    // =========================================================================

    /// <summary>
    /// Verify that SYSTEM has access to NTUSER.DAT
    /// Returns false if GPSVC will likely fail to load the profile
    /// </summary>
    /// <param name="profilePath">Full path to user profile</param>
    /// <returns>true if SYSTEM has access</returns>
    static bool VerifySystemAccess(const std::wstring& profilePath);

    /// <summary>
    /// Verify that user has access to their profile folder
    /// </summary>
    /// <param name="profilePath">Full path to user profile</param>
    /// <param name="username">Username to check</param>
    /// <returns>true if user has access</returns>
    static bool VerifyUserAccess(
        const std::wstring& profilePath,
        const std::wstring& username);

    /// <summary>
    /// Get a list of critical profile files that need special permission handling
    /// </summary>
    /// <param name="profilePath">Profile folder path</param>
    /// <returns>Vector of full paths to critical files that exist</returns>
    static std::vector<std::wstring> GetCriticalProfileFiles(
        const std::wstring& profilePath);

private:
    // =========================================================================
    // Internal Helpers
    // =========================================================================

    /// <summary>
    /// Apply security to a single file with attribute handling
    /// </summary>
    static Security::SecurityResult ApplySecurityToFile(
        const std::wstring& filePath,
        PSID userSid,
        PSID systemSid,
        PSID adminsSid,
        bool restoreAttributes);

    /// <summary>
    /// Recursively apply security to directory tree
    /// </summary>
    static void ApplySecurityRecursive(
        const std::wstring& path,
        PSID userSid,
        PSID systemSid,
        PSID adminsSid,
        ProfileSecurityResult& result);

    /// <summary>
    /// Get localized group name from well-known SID
    /// </summary>
    static std::wstring GetGroupNameFromSid(WELL_KNOWN_SID_TYPE sidType);
};

} // namespace MigrationTool

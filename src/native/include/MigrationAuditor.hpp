// ============================================================================
// MigrationAuditor.hpp - Post-Migration Audit System
// OpenWizz Profile Migration Tool
//
// Purpose:
// - Comprehensive post-import verification
// - Identity audit (SAM/NetUser API)
// - Registry audit (ProfileList verification)
// - Data integrity audit (filesystem comparison)
// - Security audit (ACLs/SID ownership verification)
//
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <Windows.h>
#include <lm.h>  // For NET_API_STATUS

#pragma comment(lib, "netapi32.lib")

namespace MigrationTool {

    // Forward declaration
    struct UserManifest;

    // =========================================================================
    // Audit Result Status
    // =========================================================================

    enum class AuditStatus {
        OK = 0,          // Check passed
        WARNING,         // Check passed with warnings (e.g., size difference explained)
        FAIL,            // Check failed - critical issue
        SKIPPED          // Check was skipped (e.g., manifest data not available)
    };

    // =========================================================================
    // Individual Audit Results
    // =========================================================================

    /// <summary>
    /// Result of identity audit (SAM database verification)
    /// </summary>
    struct IdentityAuditResult {
        AuditStatus status = AuditStatus::SKIPPED;
        
        // Account existence
        bool accountExists = false;
        std::wstring accountName;
        std::wstring fullName;
        
        // Account status
        bool accountActive = false;         // Not disabled
        bool accountNotLocked = false;      // Not locked out
        bool passwordNeverExpires = false;
        bool mustChangePassword = false;
        
        // Group verification
        bool isInExpectedGroups = false;
        bool isAdminAsExpected = false;     // If manifest said admin, verify admin
        std::vector<std::wstring> actualGroups;
        std::vector<std::wstring> missingGroups;
        std::vector<std::wstring> extraGroups;
        
        // SID information
        std::wstring newSid;
        std::wstring expectedOldSid;        // From manifest (for reference)
        
        // Error details
        std::wstring errorMessage;
        DWORD lastError = 0;
        NET_API_STATUS netApiStatus = 0;
    };

    /// <summary>
    /// Result of registry audit (ProfileList verification)
    /// </summary>
    struct RegistryAuditResult {
        AuditStatus status = AuditStatus::SKIPPED;
        
        // ProfileList key check
        bool profileKeyExists = false;
        std::wstring profileListKeyPath;    // Full registry path checked
        std::wstring profileImagePath;      // Value from registry
        std::wstring expectedProfilePath;   // Expected path
        
        // Path verification
        bool pathMatchesExactly = false;
        bool pathExistsOnDisk = false;
        
        // Profile state
        DWORD profileState = 0;             // State flags from registry
        bool isTemporaryProfile = false;    // If state indicates temp profile
        bool isBackupProfile = false;       // If .bak suffix detected
        
        // Error details
        std::wstring errorMessage;
        DWORD lastError = 0;
    };

    /// <summary>
    /// Result of data integrity audit (filesystem verification)
    /// </summary>
    struct IntegrityAuditResult {
        AuditStatus status = AuditStatus::SKIPPED;
        
        // Size comparison
        uint64_t expectedSize = 0;          // From manifest
        uint64_t actualSize = 0;            // Measured on disk
        int64_t sizeDifference = 0;         // Actual - Expected
        double sizeDifferencePercent = 0.0;
        
        // Size explanation (for WARNING status)
        uint64_t skippedSizeFromManifest = 0;  // Files excluded during export
        bool sizeDifferenceExplained = false;   // If diff ? skipped size
        std::wstring sizeExplanation;
        
        // File count comparison
        uint64_t expectedFileCount = 0;
        uint64_t actualFileCount = 0;
        int64_t fileCountDifference = 0;
        
        // Directory count
        uint64_t expectedDirCount = 0;
        uint64_t actualDirCount = 0;
        
        // Critical file spot check
        bool ntuserDatExists = false;
        bool appDataRoamingExists = false;
        bool desktopExists = false;
        std::vector<std::wstring> missingCriticalFiles;
        std::vector<std::wstring> verifiedCriticalFiles;
        
        // Error details
        std::wstring errorMessage;
    };

    /// <summary>
    /// Result of security audit (ACL/ownership verification)
    /// </summary>
    struct SecurityAuditResult {
        AuditStatus status = AuditStatus::SKIPPED;
        
        // Ownership check
        std::wstring sampleFilePath;        // File checked for ownership
        std::wstring ownerSid;              // Actual owner SID
        std::wstring ownerAccountName;      // Owner account name (if resolvable)
        std::wstring expectedOwnerSid;      // Expected SID (new user)
        
        bool ownerIsNewUser = false;        // Owner matches new user
        bool ownerIsOldUser = false;        // Owner still points to old SID!
        bool ownerIsSystem = false;         // Owner is SYSTEM
        bool ownerIsAdmin = false;          // Owner is Administrators
        
        // Multiple file sampling
        int filesChecked = 0;
        int filesWithCorrectOwner = 0;
        int filesWithOldOwner = 0;
        int filesWithOtherOwner = 0;
        
        // ACL presence
        bool daclPresent = false;
        bool saclPresent = false;
        bool aclInheritanceEnabled = false;
        
        // Permission check
        bool newUserHasAccess = false;      // New user can access files
        
        // Error details
        std::wstring errorMessage;
        DWORD lastError = 0;
    };

    // =========================================================================
    // Complete Audit Report
    // =========================================================================

    /// <summary>
    /// Complete audit report containing all verification results
    /// </summary>
    struct MigrationAuditReport {
        // Identification
        std::wstring profilePath;
        std::wstring username;
        std::wstring manifestPath;
        int64_t auditTimestamp = 0;
        
        // Individual results
        IdentityAuditResult identityAudit;
        RegistryAuditResult registryAudit;
        IntegrityAuditResult integrityAudit;
        SecurityAuditResult securityAudit;
        
        // Overall status
        AuditStatus overallStatus = AuditStatus::SKIPPED;
        int totalChecks = 0;
        int passedChecks = 0;
        int warningChecks = 0;
        int failedChecks = 0;
        int skippedChecks = 0;
        
        // Report generation
        std::wstring reportFilePath;
        bool reportGenerated = false;
    };

    // =========================================================================
    // Audit Options
    // =========================================================================

    /// <summary>
    /// Options to customize audit behavior
    /// </summary>
    struct AuditOptions {
        // Enable/disable individual audits
        bool performIdentityAudit = true;
        bool performRegistryAudit = true;
        bool performIntegrityAudit = true;
        bool performSecurityAudit = true;
        
        // Integrity options
        double sizeTolerance = 0.05;        // 5% size difference tolerance
        bool countFilesRecursively = true;
        bool verifyChecksums = false;       // Slower but more thorough
        
        // Security options
        int securitySampleCount = 5;        // Number of files to check for ownership
        bool sampleFromDocuments = true;    // Sample from Documents folder
        bool checkAclInheritance = true;
        
        // Report options
        bool generateReport = true;
        std::wstring reportDirectory;       // If empty, uses profile directory
        bool appendTimestamp = true;
        bool verboseReport = true;
    };

    // =========================================================================
    // MigrationAuditor Class
    // =========================================================================

    /// <summary>
    /// Post-migration audit class
    /// Performs comprehensive verification after profile import
    /// </summary>
    class MigrationAuditor {
    public:
        /// <summary>
        /// Constructor
        /// </summary>
        /// <param name="profilePath">Path to the restored profile (e.g., C:\Users\Toto)</param>
        /// <param name="username">Target username (e.g., Toto)</param>
        /// <param name="manifestPath">Path to manifest file (user_manifest.ini or directory containing it)</param>
        MigrationAuditor(
            const std::wstring& profilePath,
            const std::wstring& username,
            const std::wstring& manifestPath);

        /// <summary>
        /// Destructor
        /// </summary>
        ~MigrationAuditor();

        // =====================================================================
        // Main Audit Entry Point
        // =====================================================================

        /// <summary>
        /// Performs complete audit with all 4 verification stages
        /// </summary>
        /// <param name="options">Audit options (optional)</param>
        /// <returns>Complete audit report</returns>
        MigrationAuditReport PerformFullAudit(const AuditOptions& options = AuditOptions());

        // =====================================================================
        // Individual Audit Methods
        // =====================================================================

        /// <summary>
        /// Stage 1: Identity Audit (SAM API)
        /// Verifies account exists, is active, and has correct group memberships
        /// </summary>
        IdentityAuditResult AuditIdentity();

        /// <summary>
        /// Stage 2: Registry Audit (ProfileList)
        /// Verifies ProfileImagePath points to correct location
        /// </summary>
        RegistryAuditResult AuditRegistry();

        /// <summary>
        /// Stage 3: Data Integrity Audit (Filesystem)
        /// Compares file count and size with manifest, checks critical files
        /// </summary>
        /// <param name="sizeTolerance">Size tolerance (0.05 = 5%)</param>
        IntegrityAuditResult AuditIntegrity(double sizeTolerance = 0.05);

        /// <summary>
        /// Stage 4: Security Audit (ACLs/SID)
        /// Verifies file ownership matches new user
        /// </summary>
        /// <param name="sampleCount">Number of files to sample</param>
        SecurityAuditResult AuditSecurity(int sampleCount = 5);

        // =====================================================================
        // Report Generation
        // =====================================================================

        /// <summary>
        /// Generates a human-readable audit report file
        /// </summary>
        /// <param name="report">Audit report to write</param>
        /// <param name="outputPath">Output file path (if empty, auto-generates)</param>
        /// <param name="verbose">Include detailed information</param>
        /// <returns>Path to generated report file</returns>
        std::wstring GenerateReport(
            const MigrationAuditReport& report,
            const std::wstring& outputPath = L"",
            bool verbose = true);

        // =====================================================================
        // Utility Methods
        // =====================================================================

        /// <summary>
        /// Gets the SID for a username
        /// </summary>
        static std::wstring GetUserSid(const std::wstring& username);

        /// <summary>
        /// Gets the owner SID of a file
        /// </summary>
        static std::wstring GetFileOwnerSid(const std::wstring& filePath);

        /// <summary>
        /// Converts AuditStatus to string for reporting
        /// </summary>
        static std::wstring StatusToString(AuditStatus status);

        /// <summary>
        /// Converts AuditStatus to report prefix ([OK], [WARNING], etc.)
        /// </summary>
        static std::wstring StatusToPrefix(AuditStatus status);

    private:
        // Configuration
        std::wstring m_profilePath;
        std::wstring m_username;
        std::wstring m_manifestPath;
        
        // Cached data
        std::wstring m_userSid;
        bool m_manifestLoaded = false;
        UserManifest* m_manifest = nullptr;  // Loaded on demand
        
        // Internal helpers
        bool LoadManifest();
        std::wstring FindSidInProfileList(const std::wstring& username);
        std::vector<std::wstring> GetFilesInDirectory(
            const std::wstring& directory,
            bool recursive = true,
            int maxFiles = 0);
        uint64_t GetDirectorySize(const std::wstring& directory);
        uint64_t CountFilesInDirectory(const std::wstring& directory);
        uint64_t CountDirectoriesInDirectory(const std::wstring& directory);
        std::wstring ResolveAccountName(const std::wstring& sid);
    };

} // namespace MigrationTool

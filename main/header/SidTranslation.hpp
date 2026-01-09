// ============================================================================
// SidTranslation.hpp
// Security Identifier (SID) Translation for Profile Migration
//
// Purpose:
// - Translate old SID to new SID in file/folder ACLs
// - Update SID references in registry hives
// - Handle domain to local, local to domain, and cross-domain migrations
// - Support Azure AD / Entra ID account migrations
//
// Technical Details:
// - Uses Windows Security APIs (SetSecurityInfo, GetSecurityInfo)
// - Handles DACL, SACL, owner, and group SID replacement
// - Supports recursive directory traversal
// - Thread-safe for parallel processing
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <functional>
#include <memory>
#include <Windows.h>
#include <Sddl.h>
#include <AclAPI.h>

namespace MigrationTool {

    // =========================================================================
    // SID Types and Structures
    // =========================================================================

    /// <summary>
    /// Represents a Security Identifier with helper methods
    /// </summary>
    class SecurityId {
    public:
        SecurityId() = default;
        explicit SecurityId(PSID sid);
        explicit SecurityId(const std::wstring& sidString);
        SecurityId(const SecurityId& other);
        SecurityId& operator=(const SecurityId& other);
        SecurityId(SecurityId&& other) noexcept;
        SecurityId& operator=(SecurityId&& other) noexcept;
        ~SecurityId();

        bool IsValid() const;
        PSID GetPSID() const { return m_sid; }
        std::wstring ToString() const;
        bool Equals(const SecurityId& other) const;
        
        // Static factory methods
        static SecurityId FromUsername(const std::wstring& username, const std::wstring& domain = L"");
        static SecurityId FromSidString(const std::wstring& sidString);
        static SecurityId GetCurrentUser();
        static SecurityId GetWellKnownSid(WELL_KNOWN_SID_TYPE type);

    private:
        PSID m_sid = nullptr;
        void Free();
        void CopyFrom(PSID source);
    };

    /// <summary>
    /// Migration context for SID translation
    /// </summary>
    struct SidMigrationContext {
        SecurityId sourceSid;           // Original user's SID
        SecurityId targetSid;           // New user's SID
        std::wstring sourceUsername;    // Original username (e.g., "DOMAIN\olduser")
        std::wstring targetUsername;    // New username (e.g., "NEWDOMAIN\newuser")
        std::wstring sourceDomain;      // Source domain name
        std::wstring targetDomain;      // Target domain name
        bool isAzureAdSource = false;   // Source is Azure AD account
        bool isAzureAdTarget = false;   // Target is Azure AD account
        bool translateOwner = true;     // Translate file/folder ownership
        bool translateDacl = true;      // Translate DACL entries
        bool translateSacl = false;     // Translate SACL entries (requires privilege)
        bool preserveInheritance = true;// Preserve inherited permissions
    };

    /// <summary>
    /// Result of SID translation operation
    /// </summary>
    struct SidTranslationResult {
        bool success = false;
        uint64_t filesProcessed = 0;
        uint64_t filesTranslated = 0;
        uint64_t filesFailed = 0;
        uint64_t registryKeysProcessed = 0;
        uint64_t registryKeysTranslated = 0;
        std::wstring errorMessage;
        std::vector<std::wstring> failedPaths;
    };

    /// <summary>
    /// Progress callback for SID translation
    /// </summary>
    using SidTranslationProgress = std::function<void(
        int percentComplete,
        uint64_t filesProcessed,
        const std::wstring& currentPath
    )>;

    // =========================================================================
    // SID Translation Engine
    // =========================================================================

    /// <summary>
    /// Main class for SID translation operations
    /// Handles all aspects of security identifier migration
    /// </summary>
    class SidTranslator {
    public:
        SidTranslator();
        ~SidTranslator();

        // Non-copyable, movable
        SidTranslator(const SidTranslator&) = delete;
        SidTranslator& operator=(const SidTranslator&) = delete;
        SidTranslator(SidTranslator&&) noexcept;
        SidTranslator& operator=(SidTranslator&&) noexcept;

        /// <summary>
        /// Initialize translator with migration context
        /// </summary>
        bool Initialize(const SidMigrationContext& context);

        /// <summary>
        /// Translate SIDs in file/folder ACLs recursively
        /// </summary>
        /// <param name="rootPath">Root path to start translation</param>
        /// <param name="progress">Progress callback</param>
        /// <returns>Translation result</returns>
        SidTranslationResult TranslateFileSystem(
            const std::wstring& rootPath,
            SidTranslationProgress progress = nullptr);

        /// <summary>
        /// Translate SIDs in a single file's security descriptor
        /// </summary>
        bool TranslateFileSecurity(const std::wstring& filePath);

        /// <summary>
        /// Translate SIDs in a registry hive (NTUSER.DAT)
        /// </summary>
        /// <param name="hivePath">Path to the registry hive file</param>
        /// <param name="progress">Progress callback</param>
        /// <returns>Translation result</returns>
        SidTranslationResult TranslateRegistryHive(
            const std::wstring& hivePath,
            SidTranslationProgress progress = nullptr);

        /// <summary>
        /// Translate SIDs in a loaded registry key recursively
        /// </summary>
        bool TranslateRegistryKey(HKEY hKey, const std::wstring& subKey);

        /// <summary>
        /// Get migration context
        /// </summary>
        const SidMigrationContext& GetContext() const { return m_context; }

        /// <summary>
        /// Cancel ongoing operation
        /// </summary>
        void Cancel() { m_cancelled = true; }
        bool IsCancelled() const { return m_cancelled; }

    private:
        SidMigrationContext m_context;
        bool m_initialized = false;
        bool m_cancelled = false;
        bool m_hasTakeOwnershipPrivilege = false;
        bool m_hasSecurityPrivilege = false;

        // Internal methods
        bool EnableRequiredPrivileges();
        bool TranslateSecurityDescriptor(
            PSECURITY_DESCRIPTOR pSD,
            PSECURITY_DESCRIPTOR* ppNewSD);
        bool TranslateAcl(PACL pAcl, PACL* ppNewAcl);
        bool ReplaceSidInAce(ACCESS_ALLOWED_ACE* pAce);
        void ProcessDirectory(
            const std::wstring& path,
            SidTranslationResult& result,
            SidTranslationProgress progress);
        void ProcessRegistryKeyRecursive(
            HKEY hKey,
            const std::wstring& keyPath,
            SidTranslationResult& result,
            SidTranslationProgress progress);
    };

    // =========================================================================
    // Domain and Azure AD Utilities
    // =========================================================================

    /// <summary>
    /// Detect domain membership and account type
    /// </summary>
    class DomainDetector {
    public:
        struct DomainInfo {
            bool isJoined = false;
            bool isAzureAdJoined = false;
            std::wstring domainName;
            std::wstring azureTenantId;
            std::wstring computerName;
        };

        static DomainInfo GetCurrentDomainInfo();
        static bool IsAzureAdAccount(const std::wstring& username);
        static bool IsDomainAccount(const std::wstring& username);
        static std::wstring GetDomainFromUsername(const std::wstring& fullUsername);
        static std::wstring GetUsernameWithoutDomain(const std::wstring& fullUsername);
    };

    // =========================================================================
    // Profile SID Migration Helper
    // =========================================================================

    /// <summary>
    /// High-level helper for complete profile SID migration
    /// </summary>
    class ProfileSidMigration {
    public:
        struct MigrationOptions {
            std::wstring sourceUsername;
            std::wstring targetUsername;
            std::wstring profilePath;
            bool translateFiles = true;
            bool translateRegistry = true;
            bool translateShellFolders = true;
            bool backupOriginalSecurity = true;
        };

        struct MigrationResult {
            bool success = false;
            SidTranslationResult fileResult;
            SidTranslationResult registryResult;
            std::wstring errorMessage;
        };

        /// <summary>
        /// Perform complete SID migration for a profile
        /// </summary>
        static MigrationResult MigrateProfile(
            const MigrationOptions& options,
            SidTranslationProgress progress = nullptr);

        /// <summary>
        /// Validate migration is possible
        /// </summary>
        static bool ValidateMigration(
            const MigrationOptions& options,
            std::wstring& errorMessage);
    };

} // namespace MigrationTool

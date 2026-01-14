// ============================================================================
// VssEnforcer.hpp
// Volume Shadow Copy Service Enforcement and Atomic Restoration Module
//
// Purpose:
// - Enforce VSS availability for locked file access
// - Atomic restoration to prevent half-broken profiles
// - Partial profile protection during restore
// - VSS snapshot management with guaranteed cleanup
//
// Safety Features:
// - Refuse export if VSS unavailable (configurable)
// - Atomic restore: restore to .partial, rename on success
// - Automatic rollback on failure
// - Protected restoration with verification
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <cstdint>

namespace MigrationTool {

    // =========================================================================
    // VSS Status
    // =========================================================================

    enum class VssStatus {
        Available,          // VSS is running and functional
        ServiceStopped,     // VSS service not running
        ServiceDisabled,    // VSS service disabled
        InsufficientSpace,  // Not enough space for shadow copy
        ProviderError,      // VSS provider error
        AccessDenied,       // Requires elevation
        NotSupported,       // Not supported on this volume
        Unknown             // Unknown status
    };

    struct VssStatusInfo {
        VssStatus status = VssStatus::Unknown;
        bool isAvailable = false;
        std::wstring message;
        std::wstring volumePath;
        uint64_t freeSpaceBytes = 0;
        uint64_t requiredSpaceBytes = 0;
    };

    // =========================================================================
    // Atomic Restoration State
    // =========================================================================

    enum class RestoreState {
        NotStarted,
        InProgress,
        Verifying,
        Completed,
        Failed,
        RolledBack
    };

    struct AtomicRestoreInfo {
        std::wstring targetPath;          // Final destination (e.g., C:\Users\Bob)
        std::wstring partialPath;         // Temporary path (e.g., C:\Users\Bob.partial)
        std::wstring backupPath;          // Original backup (e.g., C:\Users\Bob.backup)
        RestoreState state = RestoreState::NotStarted;
        uint64_t bytesRestored = 0;
        uint64_t totalBytes = 0;
        std::wstring lastError;
    };

    /// <summary>
    /// Progress callback for VSS operations
    /// </summary>
    using VssProgress = std::function<void(
        int percentComplete,
        const std::wstring& currentOperation,
        uint64_t bytesProcessed
    )>;

    // =========================================================================
    // VssEnforcer Class
    // =========================================================================

    /// <summary>
    /// Enforces VSS availability and manages atomic restoration
    /// </summary>
    class VssEnforcer {
    public:
        /// <summary>
        /// Configuration options
        /// </summary>
        struct Config {
            bool requireVssForExport = true;    // Fail export if VSS unavailable
            bool enableAtomicRestore = true;    // Use .partial rename strategy
            bool keepBackupOnSuccess = false;   // Keep .backup folder after success
            bool verifyAfterRestore = true;     // Verify integrity after restore
            uint64_t minFreeSpacePercent = 10;  // Min free space for VSS (%)
            uint32_t vssTimeoutSeconds = 120;   // VSS operation timeout
        };

        VssEnforcer();
        explicit VssEnforcer(const Config& config);
        ~VssEnforcer();

        // Non-copyable
        VssEnforcer(const VssEnforcer&) = delete;
        VssEnforcer& operator=(const VssEnforcer&) = delete;

        /// <summary>
        /// Check VSS availability for a volume
        /// </summary>
        /// <param name="volumePath">Volume to check (e.g., "C:" or "C:\Users")</param>
        /// <returns>VSS status information</returns>
        VssStatusInfo CheckVssAvailability(const std::wstring& volumePath);

        /// <summary>
        /// Enforce VSS requirement - throws if unavailable and required
        /// </summary>
        /// <param name="volumePath">Volume to enforce</param>
        /// <returns>true if VSS is available or not required</returns>
        bool EnforceVssRequirement(const std::wstring& volumePath);

        /// <summary>
        /// Start atomic restoration process
        /// Creates .partial directory and prepares for restore
        /// </summary>
        /// <param name="targetPath">Final destination path</param>
        /// <returns>Restore info with .partial path to use</returns>
        AtomicRestoreInfo BeginAtomicRestore(const std::wstring& targetPath);

        /// <summary>
        /// Complete atomic restoration
        /// Renames .partial to final, creates .backup of original
        /// </summary>
        /// <param name="info">Restore info from BeginAtomicRestore</param>
        /// <returns>true if rename succeeded</returns>
        bool CommitAtomicRestore(AtomicRestoreInfo& info);

        /// <summary>
        /// Rollback atomic restoration on failure
        /// Removes .partial, restores .backup if exists
        /// </summary>
        /// <param name="info">Restore info</param>
        void RollbackAtomicRestore(AtomicRestoreInfo& info);

        /// <summary>
        /// Verify restored data integrity
        /// </summary>
        /// <param name="info">Restore info</param>
        /// <param name="progress">Progress callback</param>
        /// <returns>true if verification passed</returns>
        bool VerifyRestoredData(
            const AtomicRestoreInfo& info,
            VssProgress progress = nullptr);

        /// <summary>
        /// Clean up temporary files (.partial, .backup)
        /// </summary>
        /// <param name="targetPath">Base path</param>
        void CleanupTemporaryPaths(const std::wstring& targetPath);

        /// <summary>
        /// Get current configuration
        /// </summary>
        const Config& GetConfig() const { return m_config; }

        /// <summary>
        /// Update configuration
        /// </summary>
        void SetConfig(const Config& config) { m_config = config; }

    private:
        Config m_config;

        bool StartVssService();
        bool CheckVssServiceRunning();
        bool HasSufficientSpace(const std::wstring& volumePath, uint64_t& freeSpace);
        bool RenameWithRetry(const std::wstring& from, const std::wstring& to, int maxRetries = 3);
        bool DeleteDirectoryRecursive(const std::wstring& path);
    };

    // =========================================================================
    // Safe Profile Restoration Helper
    // =========================================================================

    /// <summary>
    /// High-level helper for safe profile restoration
    /// Combines VSS enforcement with atomic restoration
    /// </summary>
    class SafeProfileRestorer {
    public:
        struct RestoreOptions {
            std::wstring archivePath;           // Source archive
            std::wstring targetUsername;        // Target user
            std::wstring targetProfilePath;     // Target profile path
            bool requireVss = true;
            bool atomicRestore = true;
            bool verifyIntegrity = true;
            bool preserveExisting = true;       // Keep backup of existing profile
        };

        struct RestoreResult {
            bool success = false;
            RestoreState finalState = RestoreState::NotStarted;
            std::wstring errorMessage;
            AtomicRestoreInfo restoreInfo;
            uint64_t bytesRestored = 0;
            bool integrityVerified = false;
        };

        /// <summary>
        /// Perform safe profile restoration
        /// </summary>
        /// <param name="options">Restoration options</param>
        /// <param name="progress">Progress callback</param>
        /// <returns>Restoration result</returns>
        static RestoreResult RestoreProfile(
            const RestoreOptions& options,
            VssProgress progress = nullptr);

        /// <summary>
        /// Check if safe restoration is possible
        /// </summary>
        static bool ValidateRestoration(
            const RestoreOptions& options,
            std::wstring& errorMessage);

        /// <summary>
        /// Recover from a failed restoration
        /// Cleans up .partial and restores .backup
        /// </summary>
        static bool RecoverFromFailedRestore(const std::wstring& profilePath);
    };

    // =========================================================================
    // VSS Snapshot Guard (RAII)
    // =========================================================================

    /// <summary>
    /// RAII guard for VSS snapshot lifecycle
    /// Automatically cleans up snapshot on destruction
    /// </summary>
    class VssSnapshotGuard {
    public:
        VssSnapshotGuard(const std::wstring& volumePath);
        ~VssSnapshotGuard();

        // Non-copyable
        VssSnapshotGuard(const VssSnapshotGuard&) = delete;
        VssSnapshotGuard& operator=(const VssSnapshotGuard&) = delete;

        /// <summary>
        /// Check if snapshot is valid
        /// </summary>
        bool IsValid() const { return m_valid; }

        /// <summary>
        /// Get snapshot device path
        /// </summary>
        const std::wstring& GetSnapshotPath() const { return m_snapshotPath; }

        /// <summary>
        /// Convert a local path to snapshot path
        /// </summary>
        std::wstring ConvertPath(const std::wstring& localPath);

        /// <summary>
        /// Release snapshot without cleanup (e.g., if handed off)
        /// </summary>
        void Release() { m_valid = false; }

    private:
        bool m_valid = false;
        std::wstring m_volumePath;
        std::wstring m_snapshotPath;
        void* m_snapshotId = nullptr;  // Opaque VSS ID

        void Cleanup();
    };

} // namespace MigrationTool

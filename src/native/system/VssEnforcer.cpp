// ============================================================================
// VssEnforcer.cpp
// Volume Shadow Copy Service Enforcement Implementation
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#include "../include/VssEnforcer.hpp"
#include "../include/OperationLogger.hpp"
#include "../include/VssHelper.hpp"

#include <Windows.h>
#include <filesystem>
#include <format>
#include <thread>
#include <chrono>

namespace MigrationTool {

    // =========================================================================
    // Logging Helper
    // =========================================================================

    static void LogVss(const std::wstring& msg, const std::wstring& level = L"Info") {
        if (OpLogger::IsInitialized()) {
            if (level == L"Error") {
                OpLogger::Export()->Error(L"[VSS] " + msg, L"VssEnforcer");
            } else if (level == L"Warn") {
                OpLogger::Export()->Warn(L"[VSS] " + msg, L"VssEnforcer");
            } else {
                OpLogger::Export()->Info(L"[VSS] " + msg, L"VssEnforcer");
            }
        }
    }

    // =========================================================================
    // VssEnforcer Implementation
    // =========================================================================

    VssEnforcer::VssEnforcer() = default;

    VssEnforcer::VssEnforcer(const Config& config) : m_config(config) {}

    VssEnforcer::~VssEnforcer() = default;

    // =========================================================================
    // Static IsVssAvailable Implementation
    // =========================================================================

    bool VssEnforcer::IsVssAvailable() {
        SC_HANDLE hSCM = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
        if (!hSCM) {
            return false;
        }

        SC_HANDLE hService = OpenServiceW(hSCM, L"VSS", SERVICE_QUERY_STATUS);
        if (!hService) {
            CloseServiceHandle(hSCM);
            return false;
        }

        SERVICE_STATUS status;
        BOOL result = QueryServiceStatus(hService, &status);
        
        CloseServiceHandle(hService);
        CloseServiceHandle(hSCM);

        // VSS is available if the service exists and is either running or can be started
        return result && (status.dwCurrentState == SERVICE_RUNNING || 
                         status.dwCurrentState == SERVICE_STOPPED);
    }

    bool VssEnforcer::CheckVssServiceRunning() const {
        SC_HANDLE hSCM = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
        if (!hSCM) return false;

        SC_HANDLE hService = OpenServiceW(hSCM, L"VSS", SERVICE_QUERY_STATUS);
        if (!hService) {
            CloseServiceHandle(hSCM);
            return false;
        }

        SERVICE_STATUS status;
        BOOL result = QueryServiceStatus(hService, &status);
        
        CloseServiceHandle(hService);
        CloseServiceHandle(hSCM);

        return result && status.dwCurrentState == SERVICE_RUNNING;
    }

    bool VssEnforcer::StartVssService() const {
        SC_HANDLE hSCM = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
        if (!hSCM) return false;

        SC_HANDLE hService = OpenServiceW(hSCM, L"VSS", SERVICE_START | SERVICE_QUERY_STATUS);
        if (!hService) {
            CloseServiceHandle(hSCM);
            return false;
        }

        // Check if already running
        SERVICE_STATUS status;
        if (QueryServiceStatus(hService, &status) && status.dwCurrentState == SERVICE_RUNNING) {
            CloseServiceHandle(hService);
            CloseServiceHandle(hSCM);
            return true;
        }

        // Try to start
        if (!StartServiceW(hService, 0, nullptr)) {
            DWORD err = GetLastError();
            if (err != ERROR_SERVICE_ALREADY_RUNNING) {
                CloseServiceHandle(hService);
                CloseServiceHandle(hSCM);
                return false;
            }
        }

        // Wait for service to start
        for (int i = 0; i < 30; i++) {
            if (QueryServiceStatus(hService, &status) && status.dwCurrentState == SERVICE_RUNNING) {
                CloseServiceHandle(hService);
                CloseServiceHandle(hSCM);
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }

        CloseServiceHandle(hService);
        CloseServiceHandle(hSCM);
        return false;
    }

    bool VssEnforcer::HasSufficientSpace(const std::wstring& volumePath, uint64_t& freeSpace) const {
        ULARGE_INTEGER freeBytesAvailable, totalBytes, totalFreeBytes;
        
        std::wstring root = volumePath;
        if (root.length() >= 2 && root[1] == L':') {
            root = root.substr(0, 3); // "C:\"
            if (root.length() == 2) root += L"\\";
        }

        if (!GetDiskFreeSpaceExW(root.c_str(), &freeBytesAvailable, &totalBytes, &totalFreeBytes)) {
            return false;
        }

        freeSpace = freeBytesAvailable.QuadPart;
        
        // VSS requires at least some percentage free
        uint64_t minRequired = (totalBytes.QuadPart * m_config.minFreeSpacePercent) / 100;
        return freeSpace >= minRequired;
    }

    VssStatusInfo VssEnforcer::CheckVssAvailability(const std::wstring& volumePath) {
        VssStatusInfo info;
        info.volumePath = volumePath;

        LogVss(L"Checking VSS availability for: " + volumePath);

        // Check service status
        SC_HANDLE hSCM = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
        if (!hSCM) {
            info.status = VssStatus::AccessDenied;
            info.message = L"Cannot access Service Control Manager - elevation required";
            LogVss(info.message, L"Error");
            return info;
        }

        SC_HANDLE hService = OpenServiceW(hSCM, L"VSS", SERVICE_QUERY_STATUS | SERVICE_QUERY_CONFIG);
        if (!hService) {
            CloseServiceHandle(hSCM);
            info.status = VssStatus::ServiceStopped;
            info.message = L"VSS service not found";
            LogVss(info.message, L"Error");
            return info;
        }

        // Check service config
        DWORD bytesNeeded = 0;
        QueryServiceConfigW(hService, nullptr, 0, &bytesNeeded);
        std::vector<BYTE> configBuffer(bytesNeeded);
        auto config = reinterpret_cast<LPQUERY_SERVICE_CONFIGW>(configBuffer.data());
        
        if (QueryServiceConfigW(hService, config, bytesNeeded, &bytesNeeded)) {
            if (config->dwStartType == SERVICE_DISABLED) {
                CloseServiceHandle(hService);
                CloseServiceHandle(hSCM);
                info.status = VssStatus::ServiceDisabled;
                info.message = L"VSS service is disabled";
                LogVss(info.message, L"Warn");
                return info;
            }
        }

        // Check service status
        SERVICE_STATUS status;
        if (!QueryServiceStatus(hService, &status)) {
            CloseServiceHandle(hService);
            CloseServiceHandle(hSCM);
            info.status = VssStatus::Unknown;
            info.message = L"Cannot query VSS service status";
            return info;
        }

        CloseServiceHandle(hService);
        CloseServiceHandle(hSCM);

        if (status.dwCurrentState != SERVICE_RUNNING) {
            // Try to start it
            if (StartVssService()) {
                LogVss(L"VSS service started successfully");
            } else {
                info.status = VssStatus::ServiceStopped;
                info.message = L"VSS service is not running and could not be started";
                LogVss(info.message, L"Warn");
                return info;
            }
        }

        // Check disk space
        if (!HasSufficientSpace(volumePath, info.freeSpaceBytes)) {
            info.status = VssStatus::InsufficientSpace;
            info.message = L"Insufficient disk space for VSS snapshot";
            LogVss(info.message, L"Warn");
            return info;
        }

        // All checks passed
        info.status = VssStatus::Available;
        info.isAvailable = true;
        info.message = L"VSS is available";
        LogVss(L"VSS is available for " + volumePath);

        return info;
    }

    bool VssEnforcer::EnforceVssRequirement(const std::wstring& volumePath) {
        auto status = CheckVssAvailability(volumePath);
        
        if (status.isAvailable) {
            return true;
        }

        if (!m_config.requireVssForExport) {
            LogVss(L"VSS not available but not required - continuing in degraded mode", L"Warn");
            return true;
        }

        LogVss(L"VSS requirement enforced but VSS unavailable: " + status.message, L"Error");
        return false;
    }

    // =========================================================================
    // VSS Snapshot Management
    // =========================================================================

    bool VssEnforcer::CreateSnapshot(const std::wstring& volumePath, VssSnapshotInfo& info) {
        LogVss(L"Creating VSS snapshot for: " + volumePath);

        try {
            // Create VssHelper if not exists
            if (!m_vssHelper) {
                m_vssHelper = std::make_unique<VssHelper>();
            }

            // Initialize and create snapshot
            m_vssHelper->InitializeAndSnapshot(volumePath);

            if (!m_vssHelper->IsSnapshotActive()) {
                LogVss(L"Failed to create snapshot - not active", L"Error");
                return false;
            }

            // Fill in snapshot info
            info.snapshotId = GUID_NULL;  // VssHelper doesn't expose raw ID currently
            info.snapshotSetId = GUID_NULL;
            info.originalVolumeName = m_vssHelper->GetOriginalVolume();
            info.snapshotDeviceObject = m_vssHelper->GetSnapshotDevice();
            info.creationTimestamp = std::chrono::system_clock::now().time_since_epoch().count();
            info.providerType = VssProviderType::System;

            // Store current snapshot
            m_currentSnapshot = info;

            LogVss(L"Snapshot created: " + info.snapshotDeviceObject);
            return true;
        }
        catch (const VssException& ex) {
            LogVss(L"VSS Exception: " + std::wstring(ex.what(), ex.what() + strlen(ex.what())), L"Error");
            return false;
        }
        catch (const std::exception& ex) {
            LogVss(L"Exception creating snapshot: " + std::wstring(ex.what(), ex.what() + strlen(ex.what())), L"Error");
            return false;
        }
        catch (...) {
            LogVss(L"Unknown exception creating snapshot", L"Error");
            return false;
        }
    }

    bool VssEnforcer::DeleteSnapshot(const GUID& snapshotId) {
        LogVss(L"Deleting VSS snapshot");
        (void)snapshotId; // Currently using VssHelper which manages its own lifecycle

        try {
            // VssHelper cleans up in destructor, but we can reset it to force cleanup
            if (m_vssHelper) {
                m_vssHelper.reset();
                m_currentSnapshot = VssSnapshotInfo{};
            }

            LogVss(L"Snapshot deleted");
            return true;
        }
        catch (...) {
            LogVss(L"Error deleting snapshot", L"Error");
            return false;
        }
    }

    std::wstring VssEnforcer::GetSnapshotPath(const std::wstring& originalPath) {
        if (!m_vssHelper || !m_vssHelper->IsSnapshotActive()) {
            return std::wstring();
        }

        try {
            return m_vssHelper->ConvertToSnapshotPath(originalPath);
        }
        catch (...) {
            return std::wstring();
        }
    }

    AtomicRestoreInfo VssEnforcer::BeginAtomicRestore(const std::wstring& targetPath) {
        AtomicRestoreInfo info;
        info.targetPath = targetPath;
        info.partialPath = targetPath + L".partial";
        info.backupPath = targetPath + L".backup";
        info.state = RestoreState::NotStarted;

        LogVss(L"Beginning atomic restore to: " + info.partialPath);

        // Clean up any existing .partial
        if (std::filesystem::exists(info.partialPath)) {
            LogVss(L"Removing existing .partial directory");
            if (!DeleteDirectoryRecursive(info.partialPath)) {
                info.lastError = L"Failed to remove existing .partial directory";
                info.state = RestoreState::Failed;
                return info;
            }
        }

        // Create .partial directory
        std::error_code ec;
        if (!std::filesystem::create_directories(info.partialPath, ec)) {
            if (ec) {
                auto ecMsg = ec.message();
                info.lastError = L"Failed to create .partial directory: " + 
                    std::wstring(ecMsg.begin(), ecMsg.end());
                info.state = RestoreState::Failed;
                return info;
            }
        }

        info.state = RestoreState::InProgress;
        LogVss(L"Atomic restore started - restoring to .partial");

        return info;
    }

    bool VssEnforcer::CommitAtomicRestore(AtomicRestoreInfo& info) {
        LogVss(L"Committing atomic restore: " + info.partialPath + L" -> " + info.targetPath);

        if (info.state != RestoreState::InProgress && info.state != RestoreState::Verifying) {
            info.lastError = L"Invalid state for commit";
            return false;
        }

        // If target exists, rename to .backup
        if (std::filesystem::exists(info.targetPath)) {
            // Remove existing backup if present
            if (std::filesystem::exists(info.backupPath)) {
                LogVss(L"Removing existing .backup");
                if (!DeleteDirectoryRecursive(info.backupPath)) {
                    info.lastError = L"Failed to remove existing backup";
                    info.state = RestoreState::Failed;
                    return false;
                }
            }

            LogVss(L"Creating backup of existing profile");
            if (!RenameWithRetry(info.targetPath, info.backupPath)) {
                info.lastError = L"Failed to backup existing profile";
                info.state = RestoreState::Failed;
                return false;
            }
        }

        // Rename .partial to target
        LogVss(L"Renaming .partial to final target");
        if (!RenameWithRetry(info.partialPath, info.targetPath)) {
            // Try to restore backup
            if (std::filesystem::exists(info.backupPath)) {
                RenameWithRetry(info.backupPath, info.targetPath);
            }
            info.lastError = L"Failed to rename .partial to target";
            info.state = RestoreState::Failed;
            return false;
        }

        // Cleanup backup if not keeping
        if (!m_config.keepBackupOnSuccess && std::filesystem::exists(info.backupPath)) {
            LogVss(L"Cleaning up backup directory");
            DeleteDirectoryRecursive(info.backupPath);
        }

        info.state = RestoreState::Completed;
        LogVss(L"Atomic restore committed successfully");
        return true;
    }

    void VssEnforcer::RollbackAtomicRestore(AtomicRestoreInfo& info) {
        LogVss(L"Rolling back atomic restore", L"Warn");

        // Remove .partial
        if (std::filesystem::exists(info.partialPath)) {
            DeleteDirectoryRecursive(info.partialPath);
        }

        // Restore backup if exists and target doesn't
        if (std::filesystem::exists(info.backupPath) && !std::filesystem::exists(info.targetPath)) {
            RenameWithRetry(info.backupPath, info.targetPath);
        }

        info.state = RestoreState::RolledBack;
    }

    bool VssEnforcer::VerifyRestoredData(
        const AtomicRestoreInfo& info,
        VssProgress progress) {

        LogVss(L"Verifying restored data");

        std::wstring pathToVerify = (info.state == RestoreState::InProgress) ?
            info.partialPath : info.targetPath;

        if (!std::filesystem::exists(pathToVerify)) {
            return false;
        }

        // Basic verification: check that key files exist
        uint64_t totalFiles = 0;
        uint64_t verifiedFiles = 0;

        std::error_code ec;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(
            pathToVerify, std::filesystem::directory_options::skip_permission_denied, ec)) {
            if (entry.is_regular_file()) {
                totalFiles++;
                
                // Verify file is readable
                HANDLE hFile = CreateFileW(entry.path().c_str(), GENERIC_READ,
                    FILE_SHARE_READ, nullptr, OPEN_EXISTING, 
                    FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
                
                if (hFile != INVALID_HANDLE_VALUE) {
                    verifiedFiles++;
                    CloseHandle(hFile);
                }

                if (progress && totalFiles % 100 == 0) {
                    int percent = 50; // Can't know total in advance
                    progress(percent, entry.path().wstring(), verifiedFiles);
                }
            }
        }

        bool success = totalFiles > 0 && verifiedFiles == totalFiles;
        LogVss(std::format(L"Verification complete: {}/{} files verified",
               verifiedFiles, totalFiles));

        return success;
    }

    void VssEnforcer::CleanupTemporaryPaths(const std::wstring& targetPath) {
        std::wstring partialPath = targetPath + L".partial";
        std::wstring backupPath = targetPath + L".backup";

        if (std::filesystem::exists(partialPath)) {
            LogVss(L"Cleaning up .partial directory");
            DeleteDirectoryRecursive(partialPath);
        }

        if (std::filesystem::exists(backupPath)) {
            LogVss(L"Cleaning up .backup directory");
            DeleteDirectoryRecursive(backupPath);
        }
    }

    bool VssEnforcer::RenameWithRetry(const std::wstring& from, const std::wstring& to, int maxRetries) const {
        for (int i = 0; i < maxRetries; i++) {
            std::error_code ec;
            std::filesystem::rename(from, to, ec);
            if (!ec) return true;

            // Wait and retry
            std::this_thread::sleep_for(std::chrono::milliseconds(500 * (i + 1)));
        }
        return false;
    }

    bool VssEnforcer::DeleteDirectoryRecursive(const std::wstring& path) const {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
        return !ec;
    }

    // =========================================================================
    // SafeProfileRestorer Implementation
    // =========================================================================

    SafeProfileRestorer::RestoreResult SafeProfileRestorer::RestoreProfile(
        const RestoreOptions& options,
        VssProgress progress) {

        RestoreResult result;
        VssEnforcer enforcer;

        // Validate first
        if (!ValidateRestoration(options, result.errorMessage)) {
            result.finalState = RestoreState::Failed;
            return result;
        }

        // Check VSS if required
        if (options.requireVss) {
            auto vssStatus = enforcer.CheckVssAvailability(options.targetProfilePath);
            if (!vssStatus.isAvailable) {
                result.errorMessage = L"VSS required but not available: " + vssStatus.message;
                result.finalState = RestoreState::Failed;
                return result;
            }
        }

        // Begin atomic restore if enabled
        if (options.atomicRestore) {
            result.restoreInfo = enforcer.BeginAtomicRestore(options.targetProfilePath);
            if (result.restoreInfo.state == RestoreState::Failed) {
                result.errorMessage = result.restoreInfo.lastError;
                result.finalState = RestoreState::Failed;
                return result;
            }
        } else {
            result.restoreInfo.targetPath = options.targetProfilePath;
            result.restoreInfo.state = RestoreState::InProgress;
        }

        // Actual restoration would happen here (via ProfileManager)
        // For now, we return the info for the caller to use

        result.success = true;
        result.finalState = result.restoreInfo.state;
        return result;
    }

    bool SafeProfileRestorer::ValidateRestoration(
        const RestoreOptions& options,
        std::wstring& errorMessage) {

        if (options.archivePath.empty()) {
            errorMessage = L"Archive path is required";
            return false;
        }

        if (options.targetProfilePath.empty()) {
            errorMessage = L"Target profile path is required";
            return false;
        }

        if (!std::filesystem::exists(options.archivePath)) {
            errorMessage = L"Archive not found: " + options.archivePath;
            return false;
        }

        return true;
    }

    bool SafeProfileRestorer::RecoverFromFailedRestore(const std::wstring& profilePath) {
        std::wstring partialPath = profilePath + L".partial";
        std::wstring backupPath = profilePath + L".backup";

        // If .partial exists, remove it
        if (std::filesystem::exists(partialPath)) {
            std::error_code ec;
            std::filesystem::remove_all(partialPath, ec);
            if (ec) return false;
        }

        // If .backup exists and main doesn't, restore it
        if (std::filesystem::exists(backupPath) && !std::filesystem::exists(profilePath)) {
            std::error_code ec;
            std::filesystem::rename(backupPath, profilePath, ec);
            if (ec) return false;
        }

        return true;
    }

    // =========================================================================
    // VssSnapshotGuard Implementation
    // =========================================================================

    VssSnapshotGuard::VssSnapshotGuard(const std::wstring& volumePath)
        : m_volumePath(volumePath) {

        try {
            auto helper = std::make_unique<VssHelper>();
            helper->InitializeAndSnapshot(volumePath);
            
            m_snapshotPath = helper->GetSnapshotDevice();
            m_valid = !m_snapshotPath.empty();

            if (m_valid) {
                LogVss(L"VSS snapshot created: " + m_snapshotPath);
            }
        } catch (const std::exception& e) {
            LogVss(L"Failed to create VSS snapshot: " + 
                   std::wstring(e.what(), e.what() + strlen(e.what())), L"Error");
            m_valid = false;
        }
    }

    VssSnapshotGuard::~VssSnapshotGuard() {
        Cleanup();
    }

    std::wstring VssSnapshotGuard::ConvertPath(const std::wstring& localPath) const {
        if (!m_valid || m_snapshotPath.empty()) {
            return localPath;
        }

        // Extract volume root from local path
        std::wstring root;
        if (localPath.length() >= 2 && localPath[1] == L':') {
            root = localPath.substr(0, 2);
        }

        // Replace volume with snapshot path
        if (!root.empty() && localPath.length() > 2) {
            return m_snapshotPath + localPath.substr(2);
        }

        return localPath;
    }

    void VssSnapshotGuard::Cleanup() {
        if (m_valid) {
            LogVss(L"Cleaning up VSS snapshot");
            // VSS snapshot is automatically cleaned up by VssHelper destructor
            m_valid = false;
        }
    }

} // namespace MigrationTool

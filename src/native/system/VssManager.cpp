// ============================================================================
// VssManager.cpp - Volume Shadow Copy Service Helper
// OpenWizz Profile Migration Tool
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

#include "../include/VssHelper.hpp"
#include "../include/Logging.hpp"
#include <iostream>
#include <sstream>

#pragma comment(lib, "vssapi.lib")

namespace MigrationTool {

    static std::string HResultToHex(HRESULT hr) {
        std::ostringstream ss;
        ss << "0x" << std::hex << std::uppercase << (static_cast<unsigned long>(hr) & 0xFFFFFFFFu);
        return ss.str();
    }

    VssHelper::VssHelper()
        : m_snapshotSetId(GUID_NULL)
        , m_snapshotId(GUID_NULL)
        , m_comInitialized(false)
        , m_snapshotCreated(false)
    {
        HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
        if (SUCCEEDED(hr)) {
            m_comInitialized = true;
        } else if (hr == RPC_E_CHANGED_MODE || hr == S_FALSE) {
            // COM already initialized (possibly STA) - proceed without owning it
            m_comInitialized = false;
        } else {
            throw VssException("CoInitializeEx failed", hr);
        }

        hr = CoInitializeSecurity(
            NULL, -1, NULL, NULL,
            RPC_C_AUTHN_LEVEL_PKT_PRIVACY,
            RPC_C_IMP_LEVEL_IDENTIFY,
            NULL, EOAC_NONE, NULL
        );

        // RPC_E_TOO_LATE is expected when security was already configured
        if (FAILED(hr) && hr != RPC_E_TOO_LATE) {
            // Non-fatal: some environments don't permit changing security settings.
            // Log but continue, as VSS may still work with default security.
        }
    }

    VssHelper::~VssHelper() {
        // Release COM resources before CoUninitialize - order matters.
        // Each step is individually guarded so a failure in BackupComplete
        // does not prevent snapshot deletion or interface release.
        if (m_pBackupComponents) {
            if (m_snapshotCreated) {
                // Step 1: BackupComplete (best-effort, ignore failures)
                try {
                    Microsoft::WRL::ComPtr<IVssAsync> pAsync;
                    HRESULT hr = m_pBackupComponents->BackupComplete(&pAsync);
                    if (SUCCEEDED(hr) && pAsync) {
                        // Short timeout - don't block destruction indefinitely
                        pAsync->Wait(10000);
                    }
                } catch (...) {
                    // Suppress - must not throw from destructor
                }

                // Step 2: DeleteSnapshots (independent of BackupComplete success)
                try {
                    LONG lSnapshotsDeleted = 0;
                    VSS_ID nonDeletedSnapshotID = GUID_NULL;

                    m_pBackupComponents->DeleteSnapshots(
                        m_snapshotSetId,
                        VSS_OBJECT_SNAPSHOT_SET,
                        TRUE,
                        &lSnapshotsDeleted,
                        &nonDeletedSnapshotID
                    );
                } catch (...) {
                    // Suppress
                }

                m_snapshotCreated = false;
            }

            // Step 3: AbortBackup to ensure the VSS service releases any
            // lingering session state.  This prevents VSS_E_BAD_STATE
            // (0x80042301) on subsequent snapshot attempts.
            try { m_pBackupComponents->AbortBackup(); } catch (...) {}

            // Step 4: Release the COM interface before CoUninitialize
            m_pBackupComponents.Reset();
        }

        if (m_comInitialized) {
            CoUninitialize();
            m_comInitialized = false;
        }
    }

    void VssHelper::CheckHRESULT(HRESULT hr, const std::string& message) {
        if (FAILED(hr)) {
            throw VssException(message + " HR: " + HResultToHex(hr), hr);
        }
    }

    void VssHelper::WaitForAsync(Microsoft::WRL::ComPtr<IVssAsync> async, DWORD timeoutMs) {
        if (!async) {
            throw VssException("Invalid IVssAsync pointer");
        }

        HRESULT hr = async->Wait(timeoutMs);
        CheckHRESULT(hr, "VSS async wait failed");

        HRESULT status = VSS_S_ASYNC_PENDING;
        hr = async->QueryStatus(&status, NULL);
        CheckHRESULT(hr, "QueryStatus failed");

        if (status != VSS_S_ASYNC_FINISHED) {
            if (status == VSS_S_ASYNC_CANCELLED) {
                throw VssException("VSS operation was cancelled");
            }
            throw VssException("VSS async operation failed", status);
        }
    }

    // Internal method that performs the actual VSS initialization and snapshot.
    // Returns an HRESULT-like code: S_OK on success, or the failing HRESULT.
    // On failure it cleans up m_pBackupComponents so the caller can retry.
    void VssHelper::DoInitializeAndSnapshot(const std::wstring& volumeRoot) {
        HRESULT hr = CreateVssBackupComponents(&m_pBackupComponents);
        CheckHRESULT(hr, "CreateVssBackupComponents failed - run as Administrator");

        if (!m_pBackupComponents) {
            throw VssException("CreateVssBackupComponents returned NULL");
        }

        try {
            hr = m_pBackupComponents->InitializeForBackup();
            CheckHRESULT(hr, "InitializeForBackup failed");

            // Use FILE_SHARE_BACKUP context — this creates a snapshot for
            // file access without engaging the full writer backup protocol.
            // VSS_CTX_BACKUP would force writers through the backup cycle
            // and leave them in "Waiting for Completion" state if the
            // operation fails, causing VSS_E_BAD_STATE on subsequent calls.
            hr = m_pBackupComponents->SetContext(VSS_CTX_FILE_SHARE_BACKUP);
            CheckHRESULT(hr, "SetContext failed");

            // FILE_SHARE_BACKUP does not use writer infrastructure.
            // Skip GatherWriterMetadata, SetBackupState, and
            // PrepareForBackup — go directly to snapshot creation.
            hr = m_pBackupComponents->StartSnapshotSet(&m_snapshotSetId);
            CheckHRESULT(hr, "StartSnapshotSet failed");

            hr = m_pBackupComponents->AddToSnapshotSet(
                const_cast<LPWSTR>(volumeRoot.c_str()),
                GUID_NULL,
                &m_snapshotId
            );
            CheckHRESULT(hr, "AddToSnapshotSet failed");

            // PrepareForBackup is skipped for FILE_SHARE_BACKUP context —
            // it notifies writers which is unnecessary and can cause
            // VSS_E_BAD_STATE if writers are already in a stale state.

            Microsoft::WRL::ComPtr<IVssAsync> pAsync;
            hr = m_pBackupComponents->DoSnapshotSet(&pAsync);
            CheckHRESULT(hr, "DoSnapshotSet failed");
            WaitForAsync(pAsync, 180000);

            VSS_SNAPSHOT_PROP prop = {};
            hr = m_pBackupComponents->GetSnapshotProperties(m_snapshotId, &prop);
            CheckHRESULT(hr, "GetSnapshotProperties failed");

            if (prop.m_pwszSnapshotDeviceObject) {
                m_snapshotDeviceObject = prop.m_pwszSnapshotDeviceObject;
            }

            VssFreeSnapshotProperties(&prop);

            if (m_snapshotDeviceObject.empty()) {
                throw VssException("Failed to retrieve snapshot device path");
            }

            m_snapshotCreated = true;
            OwLog::Success(L"VSS snapshot created: " + m_snapshotDeviceObject, L"VSS");
        }
        catch (...) {
            // Clean up any partially created snapshot set
            if (m_pBackupComponents) {
                // AbortBackup tells VSS to abandon the session so the
                // service resets its internal writer state.  Without this
                // the next CreateVssBackupComponents may inherit a stale
                // BAD_STATE from the failed session.
                try { m_pBackupComponents->AbortBackup(); } catch (...) {}

                try {
                    LONG lSnapshotsDeleted = 0;
                    VSS_ID nonDeletedSnapshotID = GUID_NULL;
                    m_pBackupComponents->DeleteSnapshots(
                        m_snapshotSetId,
                        VSS_OBJECT_SNAPSHOT_SET,
                        TRUE,
                        &lSnapshotsDeleted,
                        &nonDeletedSnapshotID
                    );
                } catch (...) {
                    // Suppress nested exceptions during cleanup
                }
                m_pBackupComponents.Reset();
            }
            m_snapshotCreated = false;
            throw;
        }
    }

    void VssHelper::InitializeAndSnapshot(const std::wstring& driveLetter) {
        if (m_snapshotCreated) {
            throw VssException("A snapshot is already active");
        }

        // Verify administrator privileges before attempting VSS operations
        {
            BOOL isAdmin = FALSE;
            PSID adminGroup = nullptr;
            SID_IDENTIFIER_AUTHORITY ntAuth = SECURITY_NT_AUTHORITY;
            if (AllocateAndInitializeSid(&ntAuth, 2,
                SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS,
                0, 0, 0, 0, 0, 0, &adminGroup)) {
                CheckTokenMembership(nullptr, adminGroup, &isAdmin);
                FreeSid(adminGroup);
            }
            if (!isAdmin) {
                throw VssException("VSS snapshot creation requires administrator privileges");
            }
        }

        m_originalVolume = driveLetter;
        while (!m_originalVolume.empty() && m_originalVolume.back() == L'\\') {
            m_originalVolume.pop_back();
        }

        if (m_originalVolume.length() != 2 || m_originalVolume[1] != L':') {
            throw VssException("Invalid drive format");
        }

        std::wstring volumeRoot = m_originalVolume + L"\\";
        UINT driveType = GetDriveTypeW(volumeRoot.c_str());
        if (driveType == DRIVE_NO_ROOT_DIR || driveType == DRIVE_UNKNOWN) {
            throw VssException("Drive does not exist or is not accessible");
        }

        OwLog::Info(L"Initializing VSS snapshot for: " + m_originalVolume, L"VSS");

        // Attempt snapshot creation with one retry on VSS_E_BAD_STATE.
        // BAD_STATE (0x80042301) occurs when VSS writers have stale sessions
        // from previous failed backups. The cleanup path now calls
        // AbortBackup() to properly terminate the session, and the retry
        // uses a longer delay to let the service fully reset.
        try {
            DoInitializeAndSnapshot(volumeRoot);
        }
        catch (const VssException& ex) {
            HRESULT failHr = ex.GetHResult();
            // VSS_E_BAD_STATE (0x80042301) or VSS_E_UNEXPECTED_WRITER_ERROR
            // (0x80042302) both indicate stale writer state.
            bool isRecoverable = (failHr == static_cast<HRESULT>(0x80042301)
                               || failHr == static_cast<HRESULT>(0x80042302));
            if (isRecoverable) {
                std::string hrHex = HResultToHex(failHr);
                OwLog::Warn(L"VSS error on first attempt (HR=" +
                    std::wstring(hrHex.begin(), hrHex.end()) +
                    L"), resetting and retrying...", L"VSS");

                // Reset state for retry
                m_pBackupComponents.Reset();
                m_snapshotCreated = false;
                m_snapshotDeviceObject.clear();
                m_snapshotSetId = GUID_NULL;
                m_snapshotId = GUID_NULL;

                // Longer delay — the VSS service needs time to fully
                // release internal writer sessions after AbortBackup.
                Sleep(3000);

                // Second attempt — propagate any exception
                DoInitializeAndSnapshot(volumeRoot);
            }
            else {
                throw; // Non-recoverable errors propagate immediately
            }
        }
    }

    std::wstring VssHelper::ConvertToSnapshotPath(const std::wstring& localPath) {
        if (!m_snapshotCreated || localPath.empty()) {
            return localPath;
        }

        std::wstring pathToCheck = localPath;

        // Remove \\?\ prefix if present
        if (pathToCheck.length() > 4 && pathToCheck.substr(0, 4) == L"\\\\?\\") {
            pathToCheck = pathToCheck.substr(4);
        }

        // Skip UNC paths
        if (pathToCheck.length() > 2 && pathToCheck.substr(0, 2) == L"\\\\") {
            return localPath;
        }

        // Check drive letter match
        if (pathToCheck.length() < 2) return localPath;

        std::wstring pathDrive = pathToCheck.substr(0, 2);
        for (auto& c : pathDrive) c = towupper(c);

        std::wstring volumeUpper = m_originalVolume;
        for (auto& c : volumeUpper) c = towupper(c);

        if (pathDrive != volumeUpper) {
            return localPath;
        }

        // Extract path after drive letter
        size_t prefixLen = (pathToCheck.length() > 2 && pathToCheck[2] == L'\\') ? 3 : 2;
        std::wstring suffix = pathToCheck.substr(prefixLen);
        if (!suffix.empty() && suffix[0] != L'\\') {
            suffix = L"\\" + suffix;
        }

        return m_snapshotDeviceObject + suffix;
    }

    bool VssHelper::IsSnapshotActive() const {
        return m_snapshotCreated && m_pBackupComponents != nullptr;
    }

    std::wstring VssHelper::GetSnapshotDevice() const {
        return m_snapshotCreated ? m_snapshotDeviceObject : L"";
    }

    std::wstring VssHelper::GetOriginalVolume() const {
        return m_originalVolume;
    }

} // namespace MigrationTool

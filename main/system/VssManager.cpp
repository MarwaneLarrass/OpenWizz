// ============================================================================
// VssManager.cpp - Volume Shadow Copy Service Helper
// OpenWizz Profile Migration Tool
// ============================================================================

#include "../header/VssHelper.hpp"
#include "../header/Logging.hpp"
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

        if (FAILED(hr) && hr != RPC_E_TOO_LATE) {
            if (m_comInitialized) {
                CoUninitialize();
                m_comInitialized = false;
            }
            throw VssException("CoInitializeSecurity failed", hr);
        }
    }

    VssHelper::~VssHelper() {
        if (m_pBackupComponents) {
            try {
                if (m_snapshotCreated) {
                    Microsoft::WRL::ComPtr<IVssAsync> pAsync;
                    HRESULT hr = m_pBackupComponents->BackupComplete(&pAsync);
                    if (SUCCEEDED(hr) && pAsync) {
                        WaitForAsync(pAsync, 30000);
                    }

                    LONG lSnapshotsDeleted = 0;
                    VSS_ID nonDeletedSnapshotID = GUID_NULL;

                    m_pBackupComponents->DeleteSnapshots(
                        m_snapshotSetId,
                        VSS_OBJECT_SNAPSHOT_SET,
                        TRUE,
                        &lSnapshotsDeleted,
                        &nonDeletedSnapshotID
                    );

                    m_snapshotCreated = false;
                }

                m_pBackupComponents.Reset();
            } catch (...) {
                // Suppress exceptions in destructor
            }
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

    void VssHelper::InitializeAndSnapshot(const std::wstring& driveLetter) {
        if (m_snapshotCreated) {
            throw VssException("A snapshot is already active");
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

        HRESULT hr = CreateVssBackupComponents(&m_pBackupComponents);
        CheckHRESULT(hr, "CreateVssBackupComponents failed - run as Administrator");

        if (!m_pBackupComponents) {
            throw VssException("CreateVssBackupComponents returned NULL");
        }

        try {
            hr = m_pBackupComponents->InitializeForBackup();
            CheckHRESULT(hr, "InitializeForBackup failed");

            Microsoft::WRL::ComPtr<IVssAsync> pAsync;
            hr = m_pBackupComponents->GatherWriterMetadata(&pAsync);
            CheckHRESULT(hr, "GatherWriterMetadata failed");
            WaitForAsync(pAsync, 60000);

            hr = m_pBackupComponents->SetContext(VSS_CTX_FILE_SHARE_BACKUP);
            if (FAILED(hr)) {
                hr = m_pBackupComponents->SetContext(VSS_CTX_BACKUP);
            }
            CheckHRESULT(hr, "SetContext failed");

            hr = m_pBackupComponents->SetBackupState(TRUE, TRUE, VSS_BT_FULL, FALSE);
            CheckHRESULT(hr, "SetBackupState failed");

            hr = m_pBackupComponents->StartSnapshotSet(&m_snapshotSetId);
            CheckHRESULT(hr, "StartSnapshotSet failed");

            // From this point, snapshot set exists and must be cleaned up on failure
            bool snapshotSetStarted = true;

            hr = m_pBackupComponents->AddToSnapshotSet(
                const_cast<LPWSTR>(volumeRoot.c_str()),
                GUID_NULL,
                &m_snapshotId
            );
            CheckHRESULT(hr, "AddToSnapshotSet failed");

            pAsync.Reset();
            hr = m_pBackupComponents->PrepareForBackup(&pAsync);
            CheckHRESULT(hr, "PrepareForBackup failed");
            WaitForAsync(pAsync, 120000);

            pAsync.Reset();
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

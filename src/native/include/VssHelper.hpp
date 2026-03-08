// ============================================================================
// VssHelper.hpp
// Wrapper class for Volume Shadow Copy Service (VSS)
//
// Responsibilities:
// - Create VSS snapshots
// - Convert local paths to snapshot paths
// - Manage snapshot lifecycle
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include <string>
#include <wrl/client.h>

// VSS includes
#include <vss.h>
#include <vswriter.h>
#include <vsbackup.h>

namespace MigrationTool {

    // =========================================================================
    // VSS Exception
    // =========================================================================

    /// <summary>
    /// Exception thrown on VSS errors
    /// </summary>
    class VssException : public std::exception {
    public:
        explicit VssException(const std::string& message, HRESULT hr = S_OK)
            : m_message(message), m_hresult(hr) {
        }

        const char* what() const noexcept override {
            return m_message.c_str();
        }

        HRESULT GetHResult() const { return m_hresult; }

    private:
        std::string m_message;
        HRESULT m_hresult;
    };

    // =========================================================================
    // VssHelper Class
    // =========================================================================

    /// <summary>
    /// Wrapper to simplify use of Volume Shadow Copy Service
    /// </summary>
    class VssHelper {
    public:
        VssHelper();
        ~VssHelper();

        // Non-copyable
        VssHelper(const VssHelper&) = delete;
        VssHelper& operator=(const VssHelper&) = delete;

        /// <summary>
        /// Initialize COM, configure privileges and create a snapshot
        /// </summary>
        /// <param name="driveLetter">Drive letter (e.g., "C:" or "C:\\")</param>
        /// <throws>VssException on error</throws>
        void InitializeAndSnapshot(const std::wstring& driveLetter);

        /// <summary>
        /// Convert a local path to snapshot path
        /// Example: C:\Users\Bob\file.txt -> \\?\GLOBALROOT\Device\HarddiskVolumeShadowCopy1\Users\Bob\file.txt
        /// </summary>
        /// <param name="localPath">Local path to convert</param>
        /// <returns>Snapshot path or original path if not applicable</returns>
        std::wstring ConvertToSnapshotPath(const std::wstring& localPath);

        /// <summary>
        /// Check if a snapshot is currently active
        /// </summary>
        /// <returns>true if a snapshot is created and valid</returns>
        bool IsSnapshotActive() const;

        /// <summary>
        /// Returns the snapshot device path
        /// </summary>
        /// <returns>Device snapshot path or empty if not available</returns>
        std::wstring GetSnapshotDevice() const;

        /// <summary>
        /// Returns the original volume (e.g., "C:")
        /// </summary>
        /// <returns>Volume letter</returns>
        std::wstring GetOriginalVolume() const;

    private:
        // VSS components
        Microsoft::WRL::ComPtr<IVssBackupComponents> m_pBackupComponents;

        // Snapshot state
        VSS_ID m_snapshotSetId;
        VSS_ID m_snapshotId;
        std::wstring m_snapshotDeviceObject; // Ex: \\?\GLOBALROOT\Device\HarddiskVolumeShadowCopy1
        std::wstring m_originalVolume;       // Ex: C:

        bool m_snapshotCreated = false;
        bool m_comInitialized = false;

        // Private helpers
        void DoInitializeAndSnapshot(const std::wstring& volumeRoot);
        void CheckHRESULT(HRESULT hr, const std::string& message);
        void WaitForAsync(Microsoft::WRL::ComPtr<IVssAsync> async, DWORD timeoutMs = 120000);
    };

} // namespace MigrationTool

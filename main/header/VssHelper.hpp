// ============================================================================
// VssHelper.hpp
// Classe wrapper pour Volume Shadow Copy Service (VSS)
//
// Responsabilités:
// - Création de snapshots VSS
// - Conversion de chemins locaux en chemins snapshot
// - Gestion du cycle de vie des snapshots
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include <string>
#include <wrl/client.h>

// Inclusions VSS
#include <vss.h>
#include <vswriter.h>
#include <vsbackup.h>

namespace MigrationTool {

    // =========================================================================
    // Exception pour VSS
    // =========================================================================

    /// <summary>
    /// Exception levée lors d'erreurs VSS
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
    // Classe VssHelper
    // =========================================================================

    /// <summary>
    /// Wrapper pour faciliter l'utilisation du Volume Shadow Copy Service
    /// </summary>
    class VssHelper {
    public:
        VssHelper();
        ~VssHelper();

        // Non-copiable
        VssHelper(const VssHelper&) = delete;
        VssHelper& operator=(const VssHelper&) = delete;

        /// <summary>
        /// Initialise COM, configure les privilèges et crée un snapshot
        /// </summary>
        /// <param name="driveLetter">Lettre du lecteur (ex: "C:" ou "C:\\")</param>
        /// <throws>VssException en cas d'erreur</throws>
        void InitializeAndSnapshot(const std::wstring& driveLetter);

        /// <summary>
        /// Convertit un chemin local en chemin snapshot
        /// Exemple: C:\Users\Bob\file.txt -> \\?\GLOBALROOT\Device\HarddiskVolumeShadowCopy1\Users\Bob\file.txt
        /// </summary>
        /// <param name="localPath">Chemin local à convertir</param>
        /// <returns>Chemin snapshot ou chemin original si pas applicable</returns>
        std::wstring ConvertToSnapshotPath(const std::wstring& localPath);

        /// <summary>
        /// Vérifie si un snapshot est actuellement actif
        /// </summary>
        /// <returns>true si un snapshot est créé et valide</returns>
        bool IsSnapshotActive() const;

        /// <summary>
        /// Retourne le chemin du snapshot device
        /// </summary>
        /// <returns>Chemin du device snapshot ou vide si non disponible</returns>
        std::wstring GetSnapshotDevice() const;

        /// <summary>
        /// Retourne le volume original (ex: "C:")
        /// </summary>
        /// <returns>Lettre du volume</returns>
        std::wstring GetOriginalVolume() const;

    private:
        // Composants VSS
        Microsoft::WRL::ComPtr<IVssBackupComponents> m_pBackupComponents;

        // État du snapshot
        VSS_ID m_snapshotSetId;
        VSS_ID m_snapshotId;
        std::wstring m_snapshotDeviceObject; // Ex: \\?\GLOBALROOT\Device\HarddiskVolumeShadowCopy1
        std::wstring m_originalVolume;       // Ex: C:

        bool m_snapshotCreated = false;
        bool m_comInitialized = false;

        // Helpers privés
        void CheckHRESULT(HRESULT hr, const std::string& message);
        void WaitForAsync(Microsoft::WRL::ComPtr<IVssAsync> async, DWORD timeoutMs = 120000);
    };

} // namespace MigrationTool
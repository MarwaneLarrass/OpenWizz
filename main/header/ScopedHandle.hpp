// ============================================================================
// CommonHelper.hpp
// Utilitaires centralisés réutilisables
//
// Responsabilités:
// - RAII réutilisable (ScopedHandle)
// - Logging centralisé
// - Helpers de chemins longs
// - Évite la duplication à travers les modules
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include <string>
#include <windows.h>

namespace MigrationTool {
    namespace OwCommon {

        // =========================================================================
        // RAII - Gestion des Handles Windows
        // =========================================================================

        /// <summary>
        /// Classe RAII pour fermeture automatique des handles Windows
        /// Réutilisable partout dans le projet
        /// </summary>
        class ScopedHandle {
        public:
            explicit ScopedHandle(HANDLE h = INVALID_HANDLE_VALUE) : m_handle(h) {
            }

            ~ScopedHandle() {
                if (m_handle && m_handle != INVALID_HANDLE_VALUE) {
                    CloseHandle(m_handle);
                }
            }

            // Non-copiable
            ScopedHandle(const ScopedHandle&) = delete;
            ScopedHandle& operator=(const ScopedHandle&) = delete;

            // Movable
            ScopedHandle(ScopedHandle&& other) noexcept
                : m_handle(other.m_handle) {
                other.m_handle = INVALID_HANDLE_VALUE;
            }

            ScopedHandle& operator=(ScopedHandle&& other) noexcept {
                if (this != &other) {
                    if (m_handle && m_handle != INVALID_HANDLE_VALUE) {
                        CloseHandle(m_handle);
                    }
                    m_handle = other.m_handle;
                    other.m_handle = INVALID_HANDLE_VALUE;
                }
                return *this;
            }

            HANDLE get() const { return m_handle; }
            operator HANDLE() const { return m_handle; }

        private:
            HANDLE m_handle;
        };

        // =========================================================================
        // Logging Centralisé
        // =========================================================================

        namespace Logging {

            /// <summary>
            /// Enregistre un message d'information
            /// </summary>
            void LogInfo(const std::wstring& msg);

            /// <summary>
            /// Enregistre un message d'avertissement
            /// </summary>
            void LogWarning(const std::wstring& msg);

            /// <summary>
            /// Enregistre un message d'erreur
            /// </summary>
            void LogError(const std::wstring& msg);

            /// <summary>
            /// Enregistre un message de verbosité (conditionnel)
            /// </summary>
            void LogVerbose(const std::wstring& msg, bool enabled = false);

        } // namespace Logging

        // =========================================================================
        // Helpers de Chemins
        // =========================================================================

        /// <summary>
        /// Ajoute le préfixe \\?\ pour support des chemins longs (> 260 caractères)
        /// Gère les chemins locaux (C:\...) et UNC (\\server\share)
        /// </summary>
        /// <param name="path">Chemin à convertir</param>
        /// <returns>Chemin avec préfixe long path</returns>
        std::wstring EnsureLongPath(const std::wstring& path);

        /// <summary>
        /// Obtient le message d'erreur système pour un code d'erreur Windows
        /// </summary>
        /// <param name="errorCode">Code d'erreur (DWORD ou HRESULT)</param>
        /// <returns>Message d'erreur formaté</returns>
        std::wstring GetSystemErrorMessage(DWORD errorCode);

    } // namespace OwCommon
} // namespace MigrationTool
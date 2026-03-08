// ============================================================================
// OperationCallback.hpp
// Callbacks and progress tracking for long operations
//
// Rôle:
// - Interface de callback pour opérations asynchrones
// - Suivi de la progression avec messages
// - Gestion des annulations d'opération
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include <string>
#include <functional>

namespace MigrationTool {
    namespace Operations {

        // =========================================================================
        // Interface de Callback pour Opérations
        // =========================================================================

        /// <summary>
        /// Callback pour le suivi des opérations longues
        /// Permet à l'UI de mettre à jour en temps réel
        /// </summary>
        class IOperationCallback {
        public:
            virtual ~IOperationCallback() = default;

            /// <summary>
            /// Appelé quand l'opération démarre
            /// </summary>
            virtual void OnOperationStarted(const std::wstring& operationName) = 0;

            /// <summary>
            /// Appelé périodiquement pour update la progression
            /// current: compteur actuel
            /// total: nombre total d'étapes
            /// </summary>
            virtual void OnProgress(int current, int total, const std::wstring& message = L"") = 0;

            /// <summary>
            /// Appelé quand l'opération réussit
            /// </summary>
            virtual void OnOperationSuccess(const std::wstring& message) = 0;

            /// <summary>
            /// Appelé en cas d'erreur
            /// </summary>
            virtual void OnOperationError(const std::wstring& message, const std::wstring& details = L"") = 0;

            /// <summary>
            /// L'utilisateur a demandé l'annulation
            /// Retourne true si l'opération doit être annulée
            /// </summary>
            virtual bool ShouldCancel() const = 0;

            /// <summary>
            /// Log un message d'information intermédiaire
            /// </summary>
            virtual void LogMessage(const std::wstring& message) = 0;
        };

        // =========================================================================
        // Implémentation Simple pour Console
        // =========================================================================

        /// <summary>
        /// Implémentation standard pour interface console
        /// Affiche une barre de progression et les messages
        /// </summary>
        class ConsoleOperationCallback : public IOperationCallback {
        public:
            ConsoleOperationCallback();
            ~ConsoleOperationCallback() override = default;

            void OnOperationStarted(const std::wstring& operationName) override;
            void OnProgress(int current, int total, const std::wstring& message = L"") override;
            void OnOperationSuccess(const std::wstring& message) override;
            void OnOperationError(const std::wstring& message, const std::wstring& details = L"") override;
            bool ShouldCancel() const override;
            void LogMessage(const std::wstring& message) override;

        private:
            bool m_cancelled = false;
        };

        // =========================================================================
        // Utilitaires pour Opérations
        // =========================================================================

        /// <summary>
        /// Décrit les étapes d'une opération d'export
        /// </summary>
        enum class ExportStep {
            DISCOVERING_PROFILES = 0,
            SCANNING_FILES = 1,
            READING_REGISTRY = 2,
            CREATING_SNAPSHOT = 3,
            COPYING_FILES = 4,
            EXPORTING_REGISTRY = 5,
            COMPRESSING_ARCHIVE = 6,
            CLEANUP = 7,
            COMPLETE = 8
        };

        /// <summary>
        /// Décrit les étapes d'une opération d'import
        /// </summary>
        enum class ImportStep {
            VALIDATING_ARCHIVE = 0,
            EXTRACTING_FILES = 1,
            LOADING_REGISTRY = 2,
            RESTORING_FILES = 3,
            APPLYING_REGISTRY = 4,
            RESTORING_PERMISSIONS = 5,
            CLEANUP = 6,
            COMPLETE = 7
        };

        /// <summary>
        /// Obtient la description textuelle d'une étape d'export
        /// </summary>
        std::wstring GetExportStepDescription(ExportStep step);

        /// <summary>
        /// Obtient la description textuelle d'une étape d'import
        /// </summary>
        std::wstring GetImportStepDescription(ImportStep step);

    } // namespace Operations
} // namespace MigrationTool

// ============================================================================
// OperationCallback.cpp
// Implementation of operation callbacks and progress tracking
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

#include "../include/OperationCallback.hpp"
#include "../include/UIHelper.hpp"
#include <iostream>

namespace MigrationTool {
    namespace Operations {

        // =========================================================================
        // ConsoleOperationCallback Implementation
        // =========================================================================

        ConsoleOperationCallback::ConsoleOperationCallback()
            : m_cancelled(false) {
        }

        void ConsoleOperationCallback::OnOperationStarted(const std::wstring& operationName) {
            UIHelper::PrintSection(operationName);
            m_cancelled = false;
        }

        void ConsoleOperationCallback::OnProgress(int current, int total, const std::wstring& message) {
            if (!message.empty()) {
                std::wcout << L"  " << message << std::endl;
            }
            UIHelper::PrintProgressBar(current, total);
        }

        void ConsoleOperationCallback::OnOperationSuccess(const std::wstring& message) {
            std::wcout << UIHelper::SuccessMessage(message) << std::endl;
        }

        void ConsoleOperationCallback::OnOperationError(const std::wstring& message, const std::wstring& details) {
            std::wcout << UIHelper::ErrorMessage(message) << std::endl;
            if (!details.empty()) {
                std::wcout << L"  D�tails: " << details << std::endl;
            }
        }

        bool ConsoleOperationCallback::ShouldCancel() const {
            return m_cancelled;
        }

        void ConsoleOperationCallback::LogMessage(const std::wstring& message) {
            std::wcout << UIHelper::InfoMessage(message) << std::endl;
        }

        // =========================================================================
        // Step Description Helpers
        // =========================================================================

        std::wstring GetExportStepDescription(ExportStep step) {
            switch (step) {
            case ExportStep::DISCOVERING_PROFILES:
                return L"D�couverte des profils utilisateur...";
            case ExportStep::SCANNING_FILES:
                return L"Scan des fichiers...";
            case ExportStep::READING_REGISTRY:
                return L"Lecture du registre...";
            case ExportStep::CREATING_SNAPSHOT:
                return L"Cr�ation du snapshot VSS...";
            case ExportStep::COPYING_FILES:
                return L"Copie des fichiers...";
            case ExportStep::EXPORTING_REGISTRY:
                return L"Export du registre...";
            case ExportStep::COMPRESSING_ARCHIVE:
                return L"Compression de l'archive...";
            case ExportStep::CLEANUP:
                return L"Nettoyage...";
            case ExportStep::COMPLETE:
                return L"Op�ration termin�e avec succ�s";
            default:
                return L"�tape inconnue";
            }
        }

        std::wstring GetImportStepDescription(ImportStep step) {
            switch (step) {
            case ImportStep::VALIDATING_ARCHIVE:
                return L"Validation de l'archive...";
            case ImportStep::EXTRACTING_FILES:
                return L"Extraction des fichiers...";
            case ImportStep::LOADING_REGISTRY:
                return L"Chargement de la ruche du registre...";
            case ImportStep::RESTORING_FILES:
                return L"Restauration des fichiers...";
            case ImportStep::APPLYING_REGISTRY:
                return L"Application des param�tres du registre...";
            case ImportStep::RESTORING_PERMISSIONS:
                return L"Restauration des permissions...";
            case ImportStep::CLEANUP:
                return L"Nettoyage...";
            case ImportStep::COMPLETE:
                return L"Op�ration termin�e avec succ�s";
            default:
                return L"�tape inconnue";
            }
        }

    } // namespace Operations
} // namespace MigrationTool

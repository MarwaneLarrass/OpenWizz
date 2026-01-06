// ============================================================================
// UIHelper.hpp
// Professional Console UI Helpers
//
// Rôle:
// - Formatage cohérent de l'interface console
// - Gestion des couleurs ANSI
// - Helpers d'affichage (tables, listes, barres de progression)
// - Validation d'entrées utilisateur
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <functional>
#include <iostream>
#include <iomanip>
#include <filesystem>
#include <utility>

// Suppress IntelliSense errors for C++17 features
#pragma warning(disable: 5050)

namespace MigrationTool {
    namespace UIHelper {

        // =========================================================================
        // ANSI Color Codes
        // =========================================================================

        namespace Color {
            constexpr const wchar_t* RESET = L"\x1b[0m";
            constexpr const wchar_t* BOLD = L"\x1b[1m";
            constexpr const wchar_t* DIM = L"\x1b[2m";

            // Foreground
            constexpr const wchar_t* BLACK = L"\x1b[30m";
            constexpr const wchar_t* RED = L"\x1b[31m";
            constexpr const wchar_t* GREEN = L"\x1b[32m";
            constexpr const wchar_t* YELLOW = L"\x1b[33m";
            constexpr const wchar_t* BLUE = L"\x1b[34m";
            constexpr const wchar_t* MAGENTA = L"\x1b[35m";
            constexpr const wchar_t* CYAN = L"\x1b[36m";
            constexpr const wchar_t* WHITE = L"\x1b[37m";

            // Bright
            constexpr const wchar_t* BRIGHT_GREEN = L"\x1b[92m";
            constexpr const wchar_t* BRIGHT_YELLOW = L"\x1b[93m";
            constexpr const wchar_t* BRIGHT_CYAN = L"\x1b[96m";
            constexpr const wchar_t* BRIGHT_WHITE = L"\x1b[97m";
        }

        // =========================================================================
        // Formatting Functions
        // =========================================================================

        std::wstring FormatMessage(
            const std::wstring& tag,
            const std::wstring& message,
            const wchar_t* color = Color::BRIGHT_WHITE);

        std::wstring SuccessMessage(const std::wstring& message);
        std::wstring ErrorMessage(const std::wstring& message);
        std::wstring WarningMessage(const std::wstring& message);
        std::wstring InfoMessage(const std::wstring& message);

        void PrintSeparator(wchar_t separator = L'=', int width = 50);
        void PrintSection(const std::wstring& title);
        void PrintList(const std::vector<std::wstring>& items, bool numbered = false);
        void PrintTable(
            const std::vector<std::wstring>& headers,
            const std::vector<std::vector<std::wstring>>& rows);

        // =========================================================================
        // Progress Bar
        // =========================================================================

        void PrintProgressBar(int current, int total, int width = 30);

        // =========================================================================
        // Input and Validation
        // =========================================================================

        std::wstring ReadInput(const std::wstring& prompt);

        // Changed from std::optional to output parameter for C++14 compatibility
        bool ReadValidPath(const std::wstring& prompt, std::wstring& outPath, bool mustExist = false);

        bool ConfirmOperation(const std::wstring& message);

        int SelectOption(const std::vector<std::wstring>& options);

        std::wstring ReadMenuChoice(const std::vector<std::pair<std::wstring, std::wstring>>& options);

        // =========================================================================
        // Screen Control
        // =========================================================================

        void ClearScreen();
        void Pause(const std::wstring& message = L"Appuyez sur une touche pour continuer...");

    } // namespace UIHelper
} // namespace MigrationTool

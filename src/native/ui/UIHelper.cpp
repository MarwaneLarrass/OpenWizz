// ============================================================================
// UIHelper.cpp - Console UI Utilities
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

#include "../include/UIHelper.hpp"
#include "../include/Common.hpp"
#include <Windows.h>
#include <iostream>
#include <iomanip>
#include <algorithm>

namespace MigrationTool {
    namespace UIHelper {

        // ====================================================================
        // Message Formatting
        // ====================================================================

        std::wstring FormatMessage(const std::wstring& tag, const std::wstring& message, 
                                   const wchar_t* color) {
            return std::wstring(color) + L"[" + tag + L"] " + Color::RESET + message;
        }

        std::wstring SuccessMessage(const std::wstring& message) {
            return FormatMessage(L"OK", message, Color::BRIGHT_GREEN);
        }

        std::wstring ErrorMessage(const std::wstring& message) {
            return FormatMessage(L"ERROR", message, Color::RED);
        }

        std::wstring WarningMessage(const std::wstring& message) {
            return FormatMessage(L"WARN", message, Color::BRIGHT_YELLOW);
        }

        std::wstring InfoMessage(const std::wstring& message) {
            return FormatMessage(L"INFO", message, Color::CYAN);
        }

        // ====================================================================
        // Display Functions
        // ====================================================================

        void PrintSeparator(wchar_t separator, int width) {
            std::wcout << std::wstring(width, separator) << std::endl;
        }

        void PrintSection(const std::wstring& title) {
            std::wcout << std::endl;
            PrintSeparator(L'=', 50);
            std::wcout << Color::BOLD << Color::CYAN << title << Color::RESET << std::endl;
            PrintSeparator(L'=', 50);
        }

        void PrintList(const std::vector<std::wstring>& items, bool numbered) {
            for (size_t i = 0; i < items.size(); ++i) {
                if (numbered) {
                    std::wcout << std::setw(3) << (i + 1) << L". " << items[i] << std::endl;
                } else {
                    std::wcout << L"  * " << items[i] << std::endl;
                }
            }
        }

        void PrintTable(const std::vector<std::wstring>& headers,
                        const std::vector<std::vector<std::wstring>>& rows) {
            if (headers.empty()) return;

            // Calculate column widths
            std::vector<size_t> widths(headers.size(), 0);
            for (size_t i = 0; i < headers.size(); ++i) {
                widths[i] = headers[i].length() + 2;
            }
            for (const auto& row : rows) {
                for (size_t i = 0; i < (std::min)(row.size(), headers.size()); ++i) {
                    widths[i] = (std::max)(widths[i], row[i].length() + 2);
                }
            }

            // Print headers
            std::wcout << Color::BOLD << Color::CYAN;
            for (size_t i = 0; i < headers.size(); ++i) {
                std::wcout << std::setw(widths[i]) << std::left << headers[i];
            }
            std::wcout << Color::RESET << std::endl;

            // Print separator
            for (size_t i = 0; i < headers.size(); ++i) {
                std::wcout << std::wstring(widths[i], L'-');
            }
            std::wcout << std::endl;

            // Print rows
            for (const auto& row : rows) {
                for (size_t i = 0; i < headers.size(); ++i) {
                    std::wcout << std::setw(widths[i]) << std::left 
                               << (i < row.size() ? row[i] : L"");
                }
                std::wcout << std::endl;
            }
        }

        void PrintProgressBar(int current, int total, int width) {
            if (total <= 0) return;

            int filled = (current * width) / total;
            filled = (std::max)(0, (std::min)(width, filled));
            int percent = (current * 100) / total;

            std::wcout << L"\r[";
            for (int i = 0; i < width; ++i) {
                std::wcout << (i < filled ? L"#" : L"-");
            }
            std::wcout << L"] " << std::setw(3) << percent << L"%" << std::flush;
        }

        // ====================================================================
        // Input Functions
        // ====================================================================

        std::wstring ReadInput(const std::wstring& prompt) {
            std::wcout << prompt << L": ";
            std::wstring input;
            std::getline(std::wcin, input);
            
            // Trim whitespace
            size_t start = input.find_first_not_of(L" \t");
            size_t end = input.find_last_not_of(L" \t");
            if (start == std::wstring::npos) return L"";
            return input.substr(start, end - start + 1);
        }

        bool ReadValidPath(const std::wstring& prompt, std::wstring& outPath, bool mustExist) {
            std::wstring path = ReadInput(prompt);

            if (path.empty()) {
                std::wcout << WarningMessage(L"Empty path entered") << std::endl;
                return false;
            }

            // Remove surrounding quotes
            if (path.length() >= 2 && path.front() == L'"' && path.back() == L'"') {
                path = path.substr(1, path.length() - 2);
            }

            if (mustExist && !std::filesystem::exists(path)) {
                std::wcout << ErrorMessage(L"Path does not exist: " + path) << std::endl;
                return false;
            }

            outPath = path;
            return true;
        }

        bool ConfirmOperation(const std::wstring& message) {
            std::wcout << Color::BOLD << message << L" (y/n): " << Color::RESET;
            std::wstring response;
            std::getline(std::wcin, response);
            return !response.empty() && (response[0] == L'Y' || response[0] == L'y');
        }

        int SelectOption(const std::vector<std::wstring>& options) {
            for (size_t i = 0; i < options.size(); ++i) {
                std::wcout << L"  " << (i + 1) << L". " << options[i] << std::endl;
            }
            std::wcout << L"  0. Cancel" << std::endl;
            
            std::wstring input = ReadInput(L"Select option");
            
            try {
                int choice = std::stoi(input);
                if (choice >= 0 && choice <= static_cast<int>(options.size())) {
                    return choice - 1;  // -1 for cancel
                }
            } catch (...) {}
            
            std::wcout << ErrorMessage(L"Invalid selection") << std::endl;
            return -1;
        }

        std::wstring ReadMenuChoice(const std::vector<std::pair<std::wstring, std::wstring>>& options) {
            for (const auto& opt : options) {
                std::wcout << L"  " << opt.first << L". " << opt.second << std::endl;
            }
            return ReadInput(L"Choice");
        }

        void ClearScreen() {
            #ifdef _WIN32
            HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
            CONSOLE_SCREEN_BUFFER_INFO csbi;
            DWORD count, cellCount;
            COORD homeCoords = { 0, 0 };

            if (GetConsoleScreenBufferInfo(hConsole, &csbi)) {
                cellCount = csbi.dwSize.X * csbi.dwSize.Y;
                FillConsoleOutputCharacter(hConsole, L' ', cellCount, homeCoords, &count);
                FillConsoleOutputAttribute(hConsole, csbi.wAttributes, cellCount, homeCoords, &count);
                SetConsoleCursorPosition(hConsole, homeCoords);
            }
            #else
            std::wcout << L"\033[2J\033[H";
            #endif
        }

        void Pause(const std::wstring& message) {
            std::wcout << std::endl << Color::DIM << message << Color::RESET;
            std::wcin.get();
        }

    } // namespace UIHelper
} // namespace MigrationTool

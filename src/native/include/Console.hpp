// ============================================================================
// Console.hpp - Console utilities for OpenWizz CLI
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
// ============================================================================

#pragma once

#include <iostream>
#include <string>
#include <windows.h>

namespace Console {

/// <summary>
/// Initialize console for UTF-8 output and virtual terminal processing
/// </summary>
inline void Initialize() {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD dwMode = 0;
    if (GetConsoleMode(hOut, &dwMode)) {
        dwMode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
        SetConsoleMode(hOut, dwMode);
    }

    SetConsoleTitleW(L"OpenWizz - Profile Migration Tool");
}

inline void SetColor(int color) {
    SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE), static_cast<WORD>(color));
}

inline void ResetColor() { SetColor(7); }
inline void Cyan() { SetColor(11); }
inline void Green() { SetColor(10); }
inline void Yellow() { SetColor(14); }
inline void Red() { SetColor(12); }
inline void White() { SetColor(15); }
inline void Gray() { SetColor(8); }

inline void PrintLine(wchar_t ch = L'-', int width = 60) {
    std::wcout << std::wstring(width, ch) << std::endl;
}

inline void PrintBanner(const wchar_t* appName, const wchar_t* version, const wchar_t* build) {
    std::wcout << L"\n";
    Cyan();
    PrintLine(L'=');
    std::wcout << L"  " << appName << L" v" << version << L" - " << build << std::endl;
    std::wcout << L"  Professional Profile Migration Tool for Windows" << std::endl;
    PrintLine(L'=');
    ResetColor();
    std::wcout << std::endl;
}

inline void PrintHeader(const std::wstring& title) {
    std::wcout << std::endl;
    Cyan();
    std::wcout << L"[ " << title << L" ]" << std::endl;
    PrintLine(L'-', 40);
    ResetColor();
}

inline void PrintSuccess(const std::wstring& msg) {
    Green();
    std::wcout << L"[OK] " << msg << std::endl;
    ResetColor();
}

inline void PrintError(const std::wstring& msg) {
    Red();
    std::wcout << L"[ERROR] " << msg << std::endl;
    ResetColor();
}

inline void PrintWarning(const std::wstring& msg) {
    Yellow();
    std::wcout << L"[WARN] " << msg << std::endl;
    ResetColor();
}

inline void PrintInfo(const std::wstring& msg) {
    White();
    std::wcout << L"[INFO] " << msg << std::endl;
    ResetColor();
}

inline std::wstring ReadLine(const std::wstring& prompt) {
    Cyan();
    std::wcout << prompt << L": ";
    ResetColor();
    std::wstring input;
    std::getline(std::wcin, input);
    return input;
}

inline bool Confirm(const std::wstring& prompt) {
    Yellow();
    std::wcout << prompt << L" (y/n): ";
    ResetColor();
    std::wstring input;
    std::getline(std::wcin, input);
    return !input.empty() && (input[0] == L'y' || input[0] == L'Y');
}

} // namespace Console

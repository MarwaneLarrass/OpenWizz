// ============================================================================
// CommandLineHandler.cpp - Command line argument processing
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
// ============================================================================

#include "../include/OpenWizzApp.hpp"

namespace MigrationTool {

int OpenWizzApp::RunCommandLine(int argc, wchar_t* argv[]) {
    std::wstring command = argv[1];

    if (command == L"--help" || command == L"-h") {
        PrintHelp();
        return 0;
    }
    
    if (command == L"--version" || command == L"-v") {
        std::wcout << APP_NAME << L" v" << APP_VERSION << std::endl;
        return 0;
    }

    if (command == L"--list" || command == L"-l") {
        auto profiles = m_coreApi.ScanProfiles();
        for (const auto& p : profiles) {
            std::wcout << p.username << L"|" << p.path << std::endl;
        }
        return 0;
    }

    if (command == L"--export" || command == L"-e") {
        if (argc < 4) {
            Console::PrintError(L"Usage: --export <username> <destination>");
            return 1;
        }
        
        auto result = m_coreApi.StartExport(argv[2], argv[3]);
        return result.success ? 0 : static_cast<int>(result.error.code);
    }

    if (command == L"--import" || command == L"-i") {
        if (argc < 4) {
            Console::PrintError(L"Usage: --import <archive> <username>");
            return 1;
        }
        
        auto result = m_coreApi.StartImport(argv[2], argv[3]);
        return result.success ? 0 : static_cast<int>(result.error.code);
    }

    Console::PrintError(L"Unknown command: " + command);
    PrintHelp();
    return 1;
}

void OpenWizzApp::PrintHelp() {
    std::wcout << L"\nUsage: " << APP_NAME << L" [command] [options]\n\n";
    std::wcout << L"Commands:\n";
    std::wcout << L"  --help, -h              Show this help message\n";
    std::wcout << L"  --version, -v           Show version information\n";
    std::wcout << L"  --list, -l              List available user profiles\n";
    std::wcout << L"  --export, -e <user> <dest>    Export user profile\n";
    std::wcout << L"  --import, -i <archive> <user> Import profile archive\n";
    std::wcout << L"\nNote: WiFi profiles are automatically included.\n";
    std::wcout << L"\nRun without arguments for interactive mode.\n";
}

} // namespace MigrationTool

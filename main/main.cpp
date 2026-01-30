// ============================================================================
// main.cpp - OpenWizz Profile Migration Tool v2.3.0
// Entry point - Application logic split into modular files
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
//
// Implementation files:
// - core/OpenWizzApp.cpp       - Main application class
// - core/InteractiveMode.cpp   - Interactive CLI and profile operations
// - core/CommandLineHandler.cpp - Command line argument processing
// - core/AdvancedFeatures.cpp  - v2.3 advanced features
// ============================================================================

#include "header/OpenWizzApp.hpp"

using namespace MigrationTool;

/// <summary>
/// Application entry point
/// </summary>
int wmain(int argc, wchar_t* argv[]) {
    OpenWizzApp app;
    
    try {
        if (!app.Initialize()) {
            return 1;
        }

        int result = app.Run(argc, argv);
        app.Shutdown();
        return result;
    } catch (const std::exception& e) {
        std::wcerr << L"Unexpected error: " << e.what() << std::endl;
        return 1;
    } catch (...) {
        std::wcerr << L"Unknown error occurred" << std::endl;
        return 1;
    }
}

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

#include "../include/OpenWizzApp.hpp"

using namespace MigrationTool;

/// <summary>
/// Application entry point
/// </summary>
int wmain(int argc, wchar_t* argv[]) {
    OpenWizzApp app;
    int exitCode = 1;
    
    try {
        if (!app.Initialize()) {
            std::wcerr << L"\n[FATAL] Application initialization failed" << std::endl;
            std::wcerr << L"Please ensure:" << std::endl;
            std::wcerr << L"  - You are running as Administrator" << std::endl;
            std::wcerr << L"  - All dependencies are installed" << std::endl;
            std::wcerr << L"  - System has sufficient permissions" << std::endl;
            return 1;
        }

        exitCode = app.Run(argc, argv);
        
        app.Shutdown();
        
        if (exitCode != 0) {
            std::wcerr << L"\nApplication exited with code: " << exitCode << std::endl;
        }
        
        return exitCode;
        
    } catch (const std::bad_alloc& e) {
        std::wcerr << L"\n[FATAL] Memory allocation failed: " << e.what() << std::endl;
        std::wcerr << L"System may be low on memory" << std::endl;
        return 2;
        
    } catch (const std::filesystem::filesystem_error& e) {
        std::wcerr << L"\n[FATAL] Filesystem error: " << e.what() << std::endl;
        std::wcerr << L"Path: " << e.path1() << std::endl;
        return 3;
        
    } catch (const std::runtime_error& e) {
        std::wcerr << L"\n[FATAL] Runtime error: " << e.what() << std::endl;
        return 4;
        
    } catch (const std::exception& e) {
        std::wcerr << L"\n[FATAL] Unexpected exception: " << e.what() << std::endl;
        std::wcerr << L"Please report this issue with the log file" << std::endl;
        return 5;
        
    } catch (...) {
        std::wcerr << L"\n[FATAL] Unknown critical error occurred" << std::endl;
        std::wcerr << L"Application cannot continue" << std::endl;
        return 99;
    }
}

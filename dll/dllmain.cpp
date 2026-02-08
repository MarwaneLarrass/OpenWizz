// ============================================================================
// dllmain.cpp - DLL entry point for OpenWizz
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
// ============================================================================

#include "pch.h"
#include <Windows.h>
#include "../main/header/CpuFeatures.hpp"
#include "../main/header/SimdOperations.hpp"

// Global DLL instance handle
HMODULE g_hModule = nullptr;

BOOL APIENTRY DllMain( HMODULE hModule,
                       DWORD  ul_reason_for_call,
                       [[maybe_unused]] LPVOID lpReserved
                     )
{
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
        g_hModule = hModule;
        // Disable thread library calls for performance
        DisableThreadLibraryCalls(hModule);
        
        // Initialize CPU feature detection and SIMD dispatch early
        // This is thread-safe and idempotent
        MigrationTool::Cpu::DetectFeatures();
        MigrationTool::Simd::Initialize();
        break;
        
    case DLL_PROCESS_DETACH:
        // Clean up any resources if needed
        g_hModule = nullptr;
        break;
        
    case DLL_THREAD_ATTACH:
    case DLL_THREAD_DETACH:
        // These are disabled by DisableThreadLibraryCalls
        break;
    
    default:
        // All cases handled
        break;
    }
    return TRUE;
}


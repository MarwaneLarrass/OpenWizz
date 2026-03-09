// ============================================================================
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

#include "pch.h"
#include "../include/CoreApi.hpp"
#include "../include/ErrorHandling.hpp"
#include "../include/ProfileManager.hpp"
#include "CoreApiExports_Internal.hpp"

using namespace MigrationTool;

extern "C" {

// =========================================================================
// Core API Lifecycle Management
// =========================================================================

__declspec(dllexport) void* __stdcall CoreApi_Create() {
    try {
        auto api = std::make_unique<CoreApi>();
        if (!api) {
            return nullptr;
        }
        
        GetProfileCache().cached = false;
        
        auto* handle = new CoreApiHandle(std::move(api));
        return handle;
    }
    catch (const std::bad_alloc&) {
        // Memory allocation failed
        return nullptr;
    }
    catch (const std::exception&) {
        // Other exceptions
        return nullptr;
    }
    catch (...) {
        // Unknown error
        return nullptr;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_Initialize(void* handle) {
    if (!handle) {
        return 0;
    }
    
    try {
        const auto* apiHandle = ToHandle(handle);
        if (!apiHandle || !apiHandle->get()) {
            return 0;
        }
        
        CoreApi* api = apiHandle->get();
        if (!api) {
            return 0;
        }
        
        const bool result = api->Initialize();
        
        if (result) {
            try {
                GetProfileCache().profiles = api->ScanProfiles();
                GetProfileCache().cached = true;
            }
            catch (...) {
                // Cache update failed but initialization succeeded
                GetProfileCache().cached = false;
            }
        }
        
        return result ? 1 : 0;
    }
    catch (const std::exception&) {
        return 0;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) void __stdcall CoreApi_Destroy(void* handle) {
    if (!handle) {
        return;
    }
    
    try {
        auto* apiHandle = ToHandle(handle);
        if (!apiHandle) {
            return;
        }
        
        // Shutdown API if still active
        if (apiHandle->get()) {
            try {
                apiHandle->get()->Shutdown();
            }
            catch (...) {
                // Continue with cleanup even if shutdown fails
            }
        }
        
        // Clear cache
        try {
            GetProfileCache().profiles.clear();
            GetProfileCache().cached = false;
        }
        catch (...) {
            // Non-critical, continue
        }
        
        // Delete handle
        delete apiHandle;
    }
    catch (...) {
        // Ensure no exceptions escape from destroy
    }
}

} // extern "C"

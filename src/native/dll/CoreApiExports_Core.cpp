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
            SetCoreApiInteropLastError(ERROR_OUTOFMEMORY, L"CoreApi_Create: failed to allocate CoreApi instance");
            return nullptr;
        }

        {
            std::scoped_lock lock(GetProfileCache().mutex);
            GetProfileCache().profiles.clear();
            GetProfileCache().cached = false;
        }
        
        auto* handle = new CoreApiHandle(std::move(api));
        ClearCoreApiInteropLastError();
        return handle;
    }
    catch (const std::bad_alloc&) {
        SetCoreApiInteropLastError(ERROR_OUTOFMEMORY, L"CoreApi_Create: memory allocation failed");
        return nullptr;
    }
    catch (const std::exception& ex) {
        std::wstring message = L"CoreApi_Create exception: ";
        const std::string what = ex.what();
        message.append(what.begin(), what.end());
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, message.c_str());
        return nullptr;
    }
    catch (...) {
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, L"CoreApi_Create: unknown exception");
        return nullptr;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_Initialize(void* handle) {
    if (!handle) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_Initialize: handle is null");
        return 0;
    }
    
    try {
        const auto* apiHandle = ToHandle(handle);
        if (!apiHandle || !apiHandle->get()) {
            SetCoreApiInteropLastError(ERROR_INVALID_HANDLE, L"CoreApi_Initialize: invalid API handle");
            return 0;
        }
        
        CoreApi* api = apiHandle->get();
        if (!api) {
            SetCoreApiInteropLastError(ERROR_INVALID_HANDLE, L"CoreApi_Initialize: API instance is null");
            return 0;
        }
        
        const bool result = api->Initialize();
        
        if (result) {
            try {
                std::scoped_lock lock(GetProfileCache().mutex);
                GetProfileCache().profiles = api->ScanProfiles();
                GetProfileCache().cached = true;
            }
            catch (...) {
                std::scoped_lock lock(GetProfileCache().mutex);
                GetProfileCache().profiles.clear();
                GetProfileCache().cached = false;
            }

            ClearCoreApiInteropLastError();
            return 1;
        }

        {
            std::scoped_lock lock(GetProfileCache().mutex);
            GetProfileCache().profiles.clear();
            GetProfileCache().cached = false;
        }
        SetCoreApiInteropLastError(ERROR_GEN_FAILURE, L"CoreApi_Initialize: CoreApi::Initialize returned false");
        return 0;
    }
    catch (const std::exception& ex) {
        std::wstring message = L"CoreApi_Initialize exception: ";
        const std::string what = ex.what();
        message.append(what.begin(), what.end());
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, message.c_str());
        return 0;
    }
    catch (...) {
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, L"CoreApi_Initialize: unknown exception");
        return 0;
    }
}

__declspec(dllexport) void __stdcall CoreApi_Destroy(void* handle) {
    if (!handle) {
        SetCoreApiInteropLastError(ERROR_INVALID_PARAMETER, L"CoreApi_Destroy: handle is null");
        return;
    }
    
    try {
        auto* apiHandle = ToHandle(handle);
        if (!apiHandle) {
            SetCoreApiInteropLastError(ERROR_INVALID_HANDLE, L"CoreApi_Destroy: invalid API handle");
            return;
        }
        
        if (apiHandle->get()) {
            try {
                apiHandle->get()->Shutdown();
            }
            catch (...) {
            }
        }
        
        try {
            std::scoped_lock lock(GetProfileCache().mutex);
            GetProfileCache().profiles.clear();
            GetProfileCache().cached = false;
        }
        catch (...) {
        }
        
        delete apiHandle;
        ClearCoreApiInteropLastError();
    }
    catch (...) {
        SetCoreApiInteropLastError(ERROR_UNHANDLED_EXCEPTION, L"CoreApi_Destroy: unknown exception during cleanup");
    }
}

} // extern "C"

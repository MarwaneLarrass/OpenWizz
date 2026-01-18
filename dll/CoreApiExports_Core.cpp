// ============================================================================
// CoreApiExports_Core.cpp
// Core API lifecycle and initialization exports
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "pch.h"
#include "../main/header/CoreApi.hpp"
#include "../main/header/ErrorHandling.hpp"
#include "../main/header/ProfileManager.hpp"
#include "CoreApiExports_Internal.hpp"

using namespace MigrationTool;

extern "C" {

// =========================================================================
// Core API Lifecycle Management
// =========================================================================

__declspec(dllexport) void* __stdcall CoreApi_Create() {
    try {
        auto api = std::make_unique<CoreApi>();
        GetProfileCache().cached = false;
        
        auto* handle = new CoreApiHandle(std::move(api));
        return handle;
    }
    catch (...) {
        return nullptr;
    }
}

__declspec(dllexport) int32_t __stdcall CoreApi_Initialize(void* handle) {
    if (!handle) return 0;
    
    try {
        const auto* apiHandle = ToHandle(handle);
        if (!apiHandle || !apiHandle->get()) return 0;
        
        CoreApi* api = apiHandle->get();
        const bool result = api->Initialize();
        
        if (result) {
            GetProfileCache().profiles = api->ScanProfiles();
            GetProfileCache().cached = true;
        }
        
        return result ? 1 : 0;
    }
    catch (...) {
        return 0;
    }
}

__declspec(dllexport) void __stdcall CoreApi_Destroy(void* handle) {
    if (!handle) return;
    
    try {
        auto* apiHandle = ToHandle(handle);
        if (!apiHandle) return;
        
        if (apiHandle->get()) {
            apiHandle->get()->Shutdown();
        }
        
        delete apiHandle;
        
        GetProfileCache().profiles.clear();
        GetProfileCache().cached = false;
    }
    catch (...) {
        // Ensure no exceptions escape
    }
}

} // extern "C"

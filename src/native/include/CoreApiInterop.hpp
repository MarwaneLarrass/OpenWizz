// ============================================================================
// CoreApiInterop.hpp - Native interop layer
// OpenWizz Profile Migration Tool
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
#pragma once

#include "CoreApi.hpp"
#include <vector>
#include <cstring>

namespace MigrationTool {

    using CoreApiHandle = CoreApi;

    // Factory functions
    __declspec(dllexport) CoreApiHandle* __stdcall CoreApi_Create();
    __declspec(dllexport) void __stdcall CoreApi_Delete(CoreApiHandle* pApi);

    // Lifecycle
    __declspec(dllexport) bool __stdcall CoreApi_Initialize(CoreApiHandle* pApi);
    __declspec(dllexport) void __stdcall CoreApi_Shutdown(CoreApiHandle* pApi);

    // Profile operations
    __declspec(dllexport) int __stdcall CoreApi_ScanProfiles(
        CoreApiHandle* pApi,
        UserProfile* profiles,
        int maxCount
    );

    // Export/Import operations (using C++ linkage due to C++ return type)
    __declspec(dllexport) OwResult __stdcall CoreApi_StartExport(
        CoreApiHandle* pApi,
        const wchar_t* username,
        const wchar_t* destinationPath
    );

    __declspec(dllexport) OwResult __stdcall CoreApi_StartImport(
        CoreApiHandle* pApi,
        const wchar_t* archivePath,
        const wchar_t* destinationUser
    );

} // namespace MigrationTool

#pragma once

#include "CoreApi.hpp"
#include <vector>
#include <cstring>

namespace MigrationTool {

    // Factory functions
    __declspec(dllexport) void* __stdcall CoreApi_Create();
    __declspec(dllexport) void __stdcall CoreApi_Delete(void* pApi);

    // Lifecycle
    __declspec(dllexport) bool __stdcall CoreApi_Initialize(void* pApi);
    __declspec(dllexport) void __stdcall CoreApi_Shutdown(void* pApi);

    // Profile operations
    __declspec(dllexport) int __stdcall CoreApi_ScanProfiles(
        void* pApi,
        UserProfile* profiles,
        int maxCount
    );

    // Export/Import operations (using C++ linkage due to C++ return type)
    __declspec(dllexport) OwResult __stdcall CoreApi_StartExport(
        void* pApi,
        const wchar_t* username,
        const wchar_t* destinationPath
    );

    __declspec(dllexport) OwResult __stdcall CoreApi_StartImport(
        void* pApi,
        const wchar_t* archivePath,
        const wchar_t* destinationUser
    );

} // namespace MigrationTool

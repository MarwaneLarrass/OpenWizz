// ============================================================================
// CoreApiInterop.cpp - Native interop layer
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
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz. If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

#include "../include/CoreApiInterop.hpp"
#include <new>
#include <iostream>
#include <cassert>

// ============================================================================
// Platform / calling-convention portability
// ============================================================================

#if defined(_WIN32)
#   define OW_STDCALL   __stdcall
#   define OW_EXPORT    __declspec(dllexport)
#else
#   define OW_STDCALL
#   define OW_EXPORT    __attribute__((visibility("default")))
#endif

// ============================================================================
// Logging helpers
// (Replace with your logging back-end; never assume host streams are usable.)
// ============================================================================

namespace
{

    void LogInfo(const wchar_t* msg) noexcept
    {
        try { std::wcout << L"[DLL] " << msg << L'\n'; }
        catch (...) {}
    }

    void LogWarn(const wchar_t* msg) noexcept
    {
        try { std::wcout << L"[WARNING] " << msg << L'\n'; }
        catch (...) {}
    }

    void LogError(const wchar_t* msg) noexcept
    {
        try { std::wcerr << L"[ERROR] " << msg << L'\n'; }
        catch (...) {}
    }

    void LogError(const wchar_t* prefix, const char* what) noexcept
    {
        try { std::wcerr << L"[ERROR] " << prefix << what << L'\n'; }
        catch (...) {}
    }

} // anonymous namespace

// ============================================================================
// Helpers
// ============================================================================

namespace
{

    /// Build a failure result with the given error code.
    inline MigrationTool::OwResult MakeFailure(MigrationTool::OwErrorCode code) noexcept
    {
        MigrationTool::OwError err{};
        err.code = code;
        return MigrationTool::OwResult{ false, err };
    }

} // anonymous namespace

using namespace MigrationTool;

// ============================================================================
// All interop functions use extern "C" so the linker emits unmangled names,
// making them discoverable via GetProcAddress / dlsym without a .def file.
// ============================================================================
extern "C" {

    // ============================================================================
    // Factory functions - Instance creation / destruction
    // ============================================================================

    /// <summary>
    /// Allocates and returns a new CoreApi instance.
    /// The caller is responsible for eventually passing the pointer to
    /// CoreApi_Delete.  Returns nullptr on allocation failure.
    /// </summary>
    OW_EXPORT CoreApi* OW_STDCALL CoreApi_Create() noexcept
    {
        try
        {
            return new CoreApi();
        }
        catch (const std::bad_alloc& e)
        {
            LogError(L"CoreApi_Create: allocation failed: ", e.what());
            return nullptr;
        }
        catch (const std::exception& e)
        {
            LogError(L"CoreApi_Create: ", e.what());
            return nullptr;
        }
        catch (...)
        {
            LogError(L"CoreApi_Create: unknown exception");
            return nullptr;
        }
    }

    /// <summary>
    /// Destroys a CoreApi instance previously created by CoreApi_Create.
    /// Safe to call with nullptr.
    /// </summary>
    OW_EXPORT void OW_STDCALL CoreApi_Delete(CoreApi* pApi) noexcept
    {
        if (!pApi)
        {
            return;
        }

        try
        {
            delete pApi;
        }
        catch (const std::exception& e)
        {
            // A throwing destructor is a bug in CoreApi itself; log and swallow.
            LogError(L"CoreApi_Delete: exception in destructor: ", e.what());
        }
        catch (...)
        {
            LogError(L"CoreApi_Delete: unknown exception in destructor");
        }
    }

    // ============================================================================
    // Lifecycle - Initialisation / Shutdown
    // ============================================================================

    /// <summary>
    /// Initializes a CoreApi instance. Must be called once after CoreApi_Create
    /// and before any other function.
    /// Returns true on success, false otherwise.
    /// </summary>
    [[nodiscard]]
    OW_EXPORT bool OW_STDCALL CoreApi_Initialize(CoreApi* pApi) noexcept
    {
        if (!pApi)
        {
            LogError(L"CoreApi_Initialize: pApi is null");
            return false;
        }

        try
        {
            const bool ok = pApi->Initialize();
            if (ok)
            {
                LogInfo(L"CoreApi initialized successfully");
            }
            else
            {
                LogWarn(L"CoreApi_Initialize returned false");
            }
            return ok;
        }
        catch (const std::exception& e)
        {
            LogError(L"CoreApi_Initialize: ", e.what());
            return false;
        }
        catch (...)
        {
            LogError(L"CoreApi_Initialize: unknown exception");
            return false;
        }
    }

    /// <summary>
    /// Gracefully shuts down a CoreApi instance.
    /// Must be called before CoreApi_Delete.
    /// </summary>
    OW_EXPORT void OW_STDCALL CoreApi_Shutdown(CoreApi* pApi) noexcept
    {
        if (!pApi)
        {
            LogError(L"CoreApi_Shutdown: pApi is null");
            return;
        }

        try
        {
            pApi->Shutdown();
            LogInfo(L"CoreApi shutdown complete");
        }
        catch (const std::exception& e)
        {
            LogError(L"CoreApi_Shutdown: ", e.what());
        }
        catch (...)
        {
            LogError(L"CoreApi_Shutdown: unknown exception");
        }
    }

    // ============================================================================
    // Profile scanning
    // ============================================================================

    /// <summary>
    /// Scans all available user profiles and writes them into [profiles].
    ///
    /// Parameters:
    ///   pApi          - Valid CoreApi instance (must not be null).
    ///   profiles      - Caller-owned buffer of at least [maxCount] UserProfile entries.
    ///   maxCount      - Capacity of [profiles]. Must be > 0.
    ///   outTotalFound - Optional. If non-null, receives the total number of profiles
    ///                   found before any buffer-cap truncation.
    ///
    /// Returns:
    ///   >= 0  Number of profiles written into [profiles].
    ///   -1    On error (null arguments, exception, etc.).
    ///
    /// NOTE: If the return value equals maxCount AND *outTotalFound > maxCount,
    ///       the result set was truncated. Re-allocate and retry.
    /// </summary>
    [[nodiscard]]
    OW_EXPORT int OW_STDCALL CoreApi_ScanProfiles(
        CoreApi* pApi,
        MigrationTool::UserProfile* profiles,
        int          maxCount,
        int* outTotalFound   // optional, may be nullptr
    ) noexcept
    {
        // Initialise optional out-param defensively.
        if (outTotalFound)
        {
            *outTotalFound = 0;
        }

        if (!pApi)
        {
            LogError(L"CoreApi_ScanProfiles: pApi is null");
            return -1;
        }
        if (!profiles)
        {
            LogError(L"CoreApi_ScanProfiles: profiles buffer is null");
            return -1;
        }
        if (maxCount <= 0)
        {
            LogError(L"CoreApi_ScanProfiles: maxCount must be > 0");
            return -1;
        }

        try
        {
            const auto vec = pApi->ScanProfiles();
            const int  total = static_cast<int>(vec.size());

            if (outTotalFound)
            {
                *outTotalFound = total;
            }

            const int toWrite = (total > maxCount) ? maxCount : total;

            if (total > maxCount)
            {
                LogWarn(L"CoreApi_ScanProfiles: result truncated; increase buffer");
            }

            for (int i = 0; i < toWrite; ++i)
            {
                profiles[i] = vec[static_cast<std::size_t>(i)];
            }

            // Log count without allocating a wide string in production code;
            // a real implementation would use a proper logger with format support.
            LogInfo(L"CoreApi_ScanProfiles: complete");
            return toWrite;
        }
        catch (const std::exception& e)
        {
            LogError(L"CoreApi_ScanProfiles: ", e.what());
            return -1;
        }
        catch (...)
        {
            LogError(L"CoreApi_ScanProfiles: unknown exception");
            return -1;
        }
    }

    // ============================================================================
    // Export operation
    // ============================================================================

    /// <summary>
    /// Starts a profile export operation.
    ///
    /// Parameters:
    ///   pApi            - Valid CoreApi instance.
    ///   username        - Null-terminated wide string; the user to export.
    ///   destinationPath - Null-terminated wide string; target directory or archive path.
    ///
    /// Returns an OwResult via an output parameter to avoid returning a non-trivial
    /// type across the DLL boundary (ABI safety).
    /// </summary>
    OW_EXPORT void OW_STDCALL CoreApi_StartExport(
        CoreApi* pApi,
        const wchar_t* username,
        const wchar_t* destinationPath,
        MigrationTool::OwResult* outResult          // must not be null
    ) noexcept
    {
        assert(outResult && "outResult must not be null");

        *outResult = MakeFailure(MigrationTool::OwErrorCode::GENERIC_FAILURE);

        if (!pApi)
        {
            LogError(L"CoreApi_StartExport: pApi is null");
            return;
        }
        if (!username)
        {
            LogError(L"CoreApi_StartExport: username is null");
            return;
        }
        if (!destinationPath)
        {
            LogError(L"CoreApi_StartExport: destinationPath is null");
            return;
        }
        if (!outResult)
        {
            LogError(L"CoreApi_StartExport: outResult is null");
            return;
        }

        try
        {
            *outResult = pApi->StartExport(username, destinationPath);

            if (outResult->success)
            {
                LogInfo(L"CoreApi_StartExport: started successfully");
            }
            else
            {
                LogError(L"CoreApi_StartExport: StartExport returned failure");
            }
        }
        catch (const std::exception& e)
        {
            LogError(L"CoreApi_StartExport: ", e.what());
            *outResult = MakeFailure(MigrationTool::OwErrorCode::GENERIC_FAILURE);
        }
        catch (...)
        {
            LogError(L"CoreApi_StartExport: unknown exception");
            *outResult = MakeFailure(MigrationTool::OwErrorCode::GENERIC_FAILURE);
        }
    }

    // ============================================================================
    // Import operation
    // ============================================================================

    /// <summary>
    /// Starts a profile import operation.
    ///
    /// Parameters:
    ///   pApi            - Valid CoreApi instance.
    ///   archivePath     - Null-terminated wide string; path to the source archive.
    ///   destinationUser - Null-terminated wide string; target user account.
    ///   outResult       - Caller-owned OwResult; receives success/failure detail.
    /// </summary>
    OW_EXPORT void OW_STDCALL CoreApi_StartImport(
        CoreApi* pApi,
        const wchar_t* archivePath,
        const wchar_t* destinationUser,
        MigrationTool::OwResult* outResult          // must not be null
    ) noexcept
    {
        assert(outResult && "outResult must not be null");

        *outResult = MakeFailure(MigrationTool::OwErrorCode::GENERIC_FAILURE);

        if (!pApi)
        {
            LogError(L"CoreApi_StartImport: pApi is null");
            return;
        }
        if (!archivePath)
        {
            LogError(L"CoreApi_StartImport: archivePath is null");
            return;
        }
        if (!destinationUser)
        {
            LogError(L"CoreApi_StartImport: destinationUser is null");
            return;
        }
        if (!outResult)
        {
            LogError(L"CoreApi_StartImport: outResult is null");
            return;
        }

        try
        {
            *outResult = pApi->StartImport(archivePath, destinationUser);

            if (outResult->success)
            {
                LogInfo(L"CoreApi_StartImport: started successfully");
            }
            else
            {
                LogError(L"CoreApi_StartImport: StartImport returned failure");
            }
        }
        catch (const std::exception& e)
        {
            LogError(L"CoreApi_StartImport: ", e.what());
            *outResult = MakeFailure(MigrationTool::OwErrorCode::GENERIC_FAILURE);
        }
        catch (...)
        {
            LogError(L"CoreApi_StartImport: unknown exception");
            *outResult = MakeFailure(MigrationTool::OwErrorCode::GENERIC_FAILURE);
        }
    }

} // extern "C"

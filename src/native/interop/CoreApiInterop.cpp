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
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================
#include "../include/CoreApiInterop.hpp"
#include <new>
#include <iostream>

using namespace MigrationTool;

// ============================================================================
// Factory functions - Cr�ation/Suppression d'instances
// ============================================================================

/// <summary>
///
/// </summary>
void* __stdcall CoreApi_Create() {
    try {
        CoreApi* pCore = new CoreApi();
        return static_cast<void*>(pCore);
    }
    catch (const std::exception& e) {
        std::wcerr << L"[ERROR] CoreApi_Create failed: " << e.what() << std::endl;
        return nullptr;
    }
    catch (...) {
        std::wcerr << L"[ERROR] CoreApi_Create failed with unknown exception" << std::endl;
        return nullptr;
    }
}

/// <summary>
/// Supprime une instance de CoreApi
/// </summary>
void __stdcall CoreApi_Delete(void* pApi) {
    if (pApi) {
        try {
            CoreApi* pCore = static_cast<CoreApi*>(pApi);
            delete pCore;
        }
        catch (...) {
            // Ignorer les exceptions lors de la suppression
        }
    }
}

// ============================================================================
// Lifecycle - Initialisation/Arr�t
// ============================================================================

/// <summary>
/// Initialise l'instance CoreApi
/// </summary>
bool __stdcall CoreApi_Initialize(void* pApi) {
    if (!pApi) {
        return false;
    }

    try {
        CoreApi* pCore = static_cast<CoreApi*>(pApi);
        bool result = pCore->Initialize();
        if (result) {
            std::wcout << L"[DLL] CoreApi initialized successfully" << std::endl;
        } else {
            std::wcout << L"[DLL] CoreApi initialization returned false" << std::endl;
        }
        return result;
    }
    catch (const std::exception& e) {
        std::wcerr << L"[ERROR] CoreApi_Initialize failed: " << e.what() << std::endl;
        return false;
    }
    catch (...) {
        std::wcerr << L"[ERROR] CoreApi_Initialize failed with unknown exception" << std::endl;
        return false;
    }
}

/// <summary>
/// Arr�te proprement l'instance CoreApi
/// </summary>
void __stdcall CoreApi_Shutdown(void* pApi) {
    if (!pApi) {
        return;
    }

    try {
        CoreApi* pCore = static_cast<CoreApi*>(pApi);
        pCore->Shutdown();
        std::wcout << L"[DLL] CoreApi shutdown complete" << std::endl;
    }
    catch (const std::exception& e) {
        std::wcerr << L"[ERROR] CoreApi_Shutdown failed: " << e.what() << std::endl;
    }
    catch (...) {
        std::wcerr << L"[ERROR] CoreApi_Shutdown failed with unknown exception" << std::endl;
    }
}

// ============================================================================
// Profile scanning - Listage des profils
// ============================================================================

/// <summary>
/// Scanne tous les profils utilisateur disponibles
/// </summary>
int __stdcall CoreApi_ScanProfiles(
    void* pApi,
    UserProfile* profiles,
    int maxCount
) {
    if (!pApi) {
        std::wcerr << L"[ERROR] CoreApi_ScanProfiles: pApi is null" << std::endl;
        return 0;
    }

    if (!profiles) {
        std::wcerr << L"[ERROR] CoreApi_ScanProfiles: profiles buffer is null" << std::endl;
        return 0;
    }

    if (maxCount <= 0) {
        std::wcerr << L"[ERROR] CoreApi_ScanProfiles: maxCount must be > 0" << std::endl;
        return 0;
    }

    try {
        CoreApi* pCore = static_cast<CoreApi*>(pApi);
        std::vector<UserProfile> vec = pCore->ScanProfiles();

        int count = static_cast<int>(vec.size());
        if (count > maxCount) {
            std::wcout << L"[WARNING] Found " << count << L" profiles but buffer size is " 
                      << maxCount << L", truncating" << std::endl;
            count = maxCount;
        }

        // Copier les profils dans le buffer
        for (int i = 0; i < count; i++) {
            profiles[i] = vec[i];
        }

        std::wcout << L"[DLL] ScanProfiles returned " << count << L" profile(s)" << std::endl;
        return count;
    }
    catch (const std::exception& e) {
        std::wcerr << L"[ERROR] CoreApi_ScanProfiles failed: " << e.what() << std::endl;
        return 0;
    }
    catch (...) {
        std::wcerr << L"[ERROR] CoreApi_ScanProfiles failed with unknown exception" << std::endl;
        return 0;
    }
}

// ============================================================================
// Export operation - Exportation de profil
// ============================================================================

/// <summary>
/// Lance une op�ration d'export de profil
/// </summary>
OwResult __stdcall CoreApi_StartExport(
    void* pApi,
    const wchar_t* username,
    const wchar_t* destinationPath
) {
    OwError error;
    error.code = OwErrorCode::GENERIC_FAILURE;
    OwResult result(false, error);

    if (!pApi) {
        std::wcerr << L"[ERROR] CoreApi_StartExport: pApi is null" << std::endl;
        return result;
    }

    if (!username) {
        std::wcerr << L"[ERROR] CoreApi_StartExport: username is null" << std::endl;
        return result;
    }

    if (!destinationPath) {
        std::wcerr << L"[ERROR] CoreApi_StartExport: destinationPath is null" << std::endl;
        return result;
    }

    try {
        CoreApi* pCore = static_cast<CoreApi*>(pApi);
        result = pCore->StartExport(username, destinationPath);

        if (result.success) {
            std::wcout << L"[DLL] Export started successfully for user: " << username << std::endl;
        } else {
            std::wcerr << L"[DLL] Export failed for user: " << username << std::endl;
        }

        return result;
    }
    catch (const std::exception& e) {
        std::wcerr << L"[ERROR] CoreApi_StartExport failed: " << e.what() << std::endl;
        result.success = false;
        return result;
    }
    catch (...) {
        std::wcerr << L"[ERROR] CoreApi_StartExport failed with unknown exception" << std::endl;
        result.success = false;
        return result;
    }
}

// ============================================================================
// Import operation - Importation de profil
// ============================================================================

/// <summary>
/// Lance une op�ration d'import de profil
/// </summary>
OwResult __stdcall CoreApi_StartImport(
    void* pApi,
    const wchar_t* archivePath,
    const wchar_t* destinationUser
) {
    OwError error;
    error.code = OwErrorCode::GENERIC_FAILURE;
    OwResult result(false, error);

    if (!pApi) {
        std::wcerr << L"[ERROR] CoreApi_StartImport: pApi is null" << std::endl;
        return result;
    }

    if (!archivePath) {
        std::wcerr << L"[ERROR] CoreApi_StartImport: archivePath is null" << std::endl;
        return result;
    }

    if (!destinationUser) {
        std::wcerr << L"[ERROR] CoreApi_StartImport: destinationUser is null" << std::endl;
        return result;
    }

    try {
        CoreApi* pCore = static_cast<CoreApi*>(pApi);
        result = pCore->StartImport(archivePath, destinationUser);

        if (result.success) {
            std::wcout << L"[DLL] Import started successfully for archive: " << archivePath << std::endl;
        } else {
            std::wcerr << L"[DLL] Import failed for archive: " << archivePath << std::endl;
        }

        return result;
    }
    catch (const std::exception& e) {
        std::wcerr << L"[ERROR] CoreApi_StartImport failed: " << e.what() << std::endl;
        result.success = false;
        return result;
    }
    catch (...) {
        std::wcerr << L"[ERROR] CoreApi_StartImport failed with unknown exception" << std::endl;
        result.success = false;
        return result;
    }
}

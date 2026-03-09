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
#include "CoreApiExports_Internal.hpp"
#include "CoreApiExports_Security_Internal.hpp"
#include <lm.h>
#include <userenv.h>
#include <format>
#include <array>
#include <cstddef>

#pragma comment(lib, "Netapi32.lib")
#pragma comment(lib, "userenv.lib")

using namespace OpenWizz::Security;

// Forward declaration
extern "C" {
    __declspec(dllexport) int32_t __stdcall VerifyProfileListRegistry(
        const wchar_t* profilePath,
        const wchar_t* targetUsername);
}

// ============================================================================
// Result Structures
// ============================================================================

#pragma pack(push, 4)
struct ExportedSecurityResult {
    int32_t success = 0;
    int32_t itemsProcessed = 0;
    int32_t errorsEncountered = 0;
    std::array<wchar_t, 512> errorMessage{};
    int32_t lastWin32Error = 0;
    int32_t verificationPassed = 0;  // MUST match C# NativeSecurityResult.VerificationPassedInt
};

struct NuclearRepairResult {
    int32_t success = 0;
    int32_t ownershipTaken = 0;
    int32_t aclsApplied = 0;
    int32_t filesProcessed = 0;
    int32_t filesSucceeded = 0;
    std::array<wchar_t, 512> lastError{};
    int32_t lastWin32Error = 0;
};
#pragma pack(pop)

// ============================================================================
// Helper: Apply security to single file (Nuclear mode)
// ============================================================================

namespace {

[[nodiscard]] DWORD RepairSingleFileNuclear(
    const wchar_t* filePath,
    PSID userSid,
    PSID systemSid,
    PSID adminsSid) noexcept
{
    if (!filePath || !userSid || !systemSid || !adminsSid) {
        return ERROR_INVALID_PARAMETER;
    }
    
    // Handle file attributes
    const DWORD originalAttrs = ::GetFileAttributesW(filePath);
    if (originalAttrs == INVALID_FILE_ATTRIBUTES) {
        return ::GetLastError();
    }
    
    // Temporarily remove problematic attributes
    constexpr DWORD problematicAttrs = 
        FILE_ATTRIBUTE_HIDDEN | 
        FILE_ATTRIBUTE_SYSTEM | 
        FILE_ATTRIBUTE_READONLY;
    
    bool attrsModified = false;
    DWORD finalResult = ERROR_SUCCESS;
    
    if ((originalAttrs & problematicAttrs) != 0) {
        DWORD newAttrs = originalAttrs & ~problematicAttrs;
        if (newAttrs == 0) {
            newAttrs = FILE_ATTRIBUTE_NORMAL;
        }
        
        if (::SetFileAttributesW(filePath, newAttrs)) {
            attrsModified = true;
        }
    }
    
    // Take ownership (need mutable string for Windows API)
    std::wstring pathMutable(filePath);
    DWORD result = ::SetNamedSecurityInfoW(
        pathMutable.data(),
        SE_FILE_OBJECT,
        OWNER_SECURITY_INFORMATION,
        userSid,
        nullptr, nullptr, nullptr);
    
    if (result != ERROR_SUCCESS) {
        finalResult = result;
    }
    
    // Build ACL
    UniqueLocalPtr acl(BuildFullControlAcl(userSid, systemSid, adminsSid, false), LocalMemoryDeleter{});
    if (!acl) {
        if (attrsModified && finalResult != ERROR_SUCCESS) {
            ::SetFileAttributesW(filePath, originalAttrs);
        }
        return finalResult != ERROR_SUCCESS ? finalResult : ERROR_NOT_ENOUGH_MEMORY;
    }
    
    // Apply ACL
    result = ::SetNamedSecurityInfoW(
        pathMutable.data(),
        SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
        nullptr, nullptr,
        static_cast<PACL>(acl.get()),
        nullptr);
    
    if (result != ERROR_SUCCESS) {
        finalResult = result;
    }
    
    // Only restore attributes on error
    if (attrsModified && finalResult != ERROR_SUCCESS) {
        ::SetFileAttributesW(filePath, originalAttrs);
    }
    
    return finalResult;
}

} // anonymous namespace

// ============================================================================
// Exported Functions
// ============================================================================

extern "C" {

/// <summary>
/// Repair profile security (full version with result)
/// </summary>
__declspec(dllexport) int32_t __stdcall RepairProfileSecurity(
    const wchar_t* profilePath,
    const wchar_t* targetUsername,
    ExportedSecurityResult* result)
{
    if (result) {
        *result = ExportedSecurityResult{};
    }
    
    if (!profilePath || !targetUsername || !profilePath[0]) {
        if (result) {
            result->lastWin32Error = ERROR_INVALID_PARAMETER;
            std::copy_n(L"Invalid parameters", 18, result->errorMessage.data());
        }
        return 0;
    }
    
    // Verify path exists
    const DWORD attrs = ::GetFileAttributesW(profilePath);
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        if (result) {
            result->lastWin32Error = ::GetLastError();
            std::copy_n(L"Profile path not found", 23, result->errorMessage.data());
        }
        return 0;
    }
    
    EnableSecurityPrivileges();
    
    // Resolve SIDs
    UniqueLocalPtr userSid(GetUserSid(targetUsername), LocalMemoryDeleter{});
    if (!userSid) {
        if (result) {
            result->lastWin32Error = ::GetLastError();
            _snwprintf_s(result->errorMessage.data(), result->errorMessage.size(), _TRUNCATE,
                        L"Failed to resolve user SID for '%s'", targetUsername);
        }
        return 0;
    }
    
    UniqueLocalPtr systemSid(GetWellKnownSid(WinLocalSystemSid), LocalMemoryDeleter{});
    UniqueLocalPtr adminsSid(GetWellKnownSid(WinBuiltinAdministratorsSid), LocalMemoryDeleter{});
    
    if (!systemSid || !adminsSid) {
        if (result) {
            result->lastWin32Error = ::GetLastError();
            std::copy_n(L"Failed to get well-known SIDs", 30, result->errorMessage.data());
        }
        return 0;
    }
    
    // Build ACLs
    UniqueLocalPtr folderAcl(BuildFullControlAcl(userSid.get(), systemSid.get(), adminsSid.get(), true), LocalMemoryDeleter{});
    UniqueLocalPtr fileAcl(BuildFullControlAcl(userSid.get(), systemSid.get(), adminsSid.get(), false), LocalMemoryDeleter{});
    
    if (!folderAcl || !fileAcl) {
        if (result) {
            result->lastWin32Error = ::GetLastError();
            std::copy_n(L"Failed to build ACLs", 21, result->errorMessage.data());
        }
        return 0;
    }
    
    // Apply security
    int32_t processedCount = 0;
    int32_t errorCount = 0;
    
    // Root folder
    std::wstring pathMutable(profilePath);
    DWORD rootResult = ApplySecurityToPath(
        pathMutable.data(),
        userSid.get(),
        static_cast<PACL>(folderAcl.get()),
        true);
    
    ++processedCount;
    if (rootResult != ERROR_SUCCESS) {
        ++errorCount;
        if (result) {
            result->lastWin32Error = rootResult;
        }
    }
    
    // NTUSER.DAT
    const DWORD ntuserResult = RepairNtuserDat(profilePath, userSid.get(), static_cast<PACL>(fileAcl.get()));
    if (ntuserResult != ERROR_SUCCESS && result && result->lastWin32Error == 0) {
        result->lastWin32Error = ntuserResult;
    }
    
    // Recursive
    (void)ApplySecurityRecursive(
        profilePath,
        userSid.get(),
        static_cast<PACL>(folderAcl.get()),
        static_cast<PACL>(fileAcl.get()),
        &processedCount,
        &errorCount);
    
    // Populate result
    if (result) {
        result->itemsProcessed = processedCount;
        result->errorsEncountered = errorCount;

        if (errorCount == 0) {
            result->success = 1;
            result->verificationPassed = 1;
            std::copy_n(L"Success", 8, result->errorMessage.data());
        } else if (errorCount < processedCount / 2) {
            result->success = 1;
            result->verificationPassed = 1;
            _snwprintf_s(result->errorMessage.data(), result->errorMessage.size(), _TRUNCATE,
                        L"%d errors out of %d items", errorCount, processedCount);
        } else {
            std::copy_n(L"Too many errors", 16, result->errorMessage.data());
        }
    }

    return (errorCount < processedCount / 2) ? 1 : 0;
}

/// <summary>
/// Nuclear repair - complete permissions reset
/// </summary>
__declspec(dllexport) int32_t __stdcall RepairProfileACLs_Nuclear(
    const wchar_t* profilePath,
    const wchar_t* targetUsername,
    NuclearRepairResult* result)
{
    if (result) {
        *result = NuclearRepairResult{};
    }
    
    if (!profilePath || !targetUsername || !profilePath[0] || !targetUsername[0]) {
        if (result) {
            result->lastWin32Error = ERROR_INVALID_PARAMETER;
            std::copy_n(L"Invalid parameters", 19, result->lastError.data());
        }
        return 0;
    }
    
    EnableSecurityPrivileges();
    
    // Resolve SIDs
    UniqueLocalPtr userSid(GetUserSid(targetUsername), LocalMemoryDeleter{});
    if (!userSid) {
        userSid.reset(GetSidFromString(targetUsername));
    }
    
    if (!userSid) {
        if (result) {
            result->lastWin32Error = ::GetLastError();
            _snwprintf_s(result->lastError.data(), result->lastError.size(), _TRUNCATE,
                        L"Failed to resolve user '%s'", targetUsername);
        }
        return 0;
    }
    
    UniqueLocalPtr systemSid(GetWellKnownSid(WinLocalSystemSid), LocalMemoryDeleter{});
    UniqueLocalPtr adminsSid(GetWellKnownSid(WinBuiltinAdministratorsSid), LocalMemoryDeleter{});
    
    if (!systemSid || !adminsSid) {
        if (result) {
            result->lastWin32Error = ::GetLastError();
            std::copy_n(L"Failed to get SIDs", 19, result->lastError.data());
        }
        return 0;
    }
    
    // Take ownership
    std::wstring pathMutable(profilePath);
    const DWORD ownerResult = ::SetNamedSecurityInfoW(
        pathMutable.data(),
        SE_FILE_OBJECT,
        OWNER_SECURITY_INFORMATION,
        userSid.get(),
        nullptr, nullptr, nullptr);
    
    if (result) {
        result->ownershipTaken = (ownerResult == ERROR_SUCCESS) ? 1 : 0;
    }
    
    // Build and apply folder ACL
    UniqueLocalPtr folderAcl(BuildFullControlAcl(userSid.get(), systemSid.get(), adminsSid.get(), true), LocalMemoryDeleter{});
    
    DWORD aclResult = ERROR_NOT_ENOUGH_MEMORY;
    if (folderAcl) {
        aclResult = ::SetNamedSecurityInfoW(
            pathMutable.data(),
            SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
            nullptr, nullptr,
            static_cast<PACL>(folderAcl.get()),
            nullptr);
        
        if (result) {
            result->aclsApplied = (aclResult == ERROR_SUCCESS) ? 1 : 0;
        }
    }
    
    // Process critical files
    constexpr std::array<const wchar_t*, 10> criticalFiles = {
        L"NTUSER.DAT", L"ntuser.dat",
        L"NTUSER.DAT.LOG", L"ntuser.dat.LOG",
        L"NTUSER.DAT.LOG1", L"ntuser.dat.LOG1",
        L"NTUSER.DAT.LOG2", L"ntuser.dat.LOG2",
        L"ntuser.ini", L"NTUSER.MAN"
    };
    
    int filesProcessed = 0;
    int filesSucceeded = 0;
    DWORD lastError = ERROR_SUCCESS;
    
    for (const auto* fileName : criticalFiles) {
        std::wstring filePath = std::wstring(profilePath) + L"\\" + fileName;
        
        if (::GetFileAttributesW(filePath.c_str()) == INVALID_FILE_ATTRIBUTES) {
            continue;
        }
        
        ++filesProcessed;
        
        const DWORD fileResult = RepairSingleFileNuclear(
            filePath.c_str(),
            userSid.get(),
            systemSid.get(),
            adminsSid.get());
        
        if (fileResult == ERROR_SUCCESS) {
            ++filesSucceeded;
        } else {
            lastError = fileResult;
        }
    }
    
    // Populate result
    if (result) {
        result->filesProcessed = filesProcessed;
        result->filesSucceeded = filesSucceeded;
        result->lastWin32Error = (lastError != ERROR_SUCCESS) ? static_cast<int32_t>(lastError) : 0;
        
        if (filesProcessed > 0 && filesSucceeded == filesProcessed) {
            result->success = 1;
            std::copy_n(L"All files repaired", 19, result->lastError.data());
        } else if (filesSucceeded > 0) {
            result->success = 1;
            _snwprintf_s(result->lastError.data(), result->lastError.size(), _TRUNCATE,
                        L"Repaired %d of %d files", filesSucceeded, filesProcessed);
        } else if (filesProcessed == 0) {
            result->success = result->aclsApplied;
            std::copy_n(L"No NTUSER.DAT found", 20, result->lastError.data());
        } else {
            std::copy_n(L"Failed to repair files", 23, result->lastError.data());
        }
    }
    
    const int finalSuccess = (result && result->success) ? 1 : 
                            (filesSucceeded > 0 || aclResult == ERROR_SUCCESS) ? 1 : 0;
    return finalSuccess;
}

/// <summary>
/// Simplified nuclear repair
/// </summary>
__declspec(dllexport) int32_t __stdcall RepairProfileACLs_Nuclear_Simple(
    const wchar_t* profilePath,
    const wchar_t* targetUsername)
{
    NuclearRepairResult result{};
    const int32_t aclResult = RepairProfileACLs_Nuclear(profilePath, targetUsername, &result);
    
    // Also verify registry
    (void)VerifyProfileListRegistry(profilePath, targetUsername);
    
    return aclResult;
}

// ============================================================================
// Targeted Security Operations
// These match the C# CoreApiNativeSecurity P/Invoke declarations
// ============================================================================

/// <summary>
/// Quick repair for NTUSER.DAT and related files only.
/// Resolves SID, builds ACL, and repairs just the critical hive files.
/// </summary>
__declspec(dllexport) int32_t __stdcall RepairNtuserDatSecurity(
    const wchar_t* profilePath,
    const wchar_t* targetUsername)
{
    if (!profilePath || !targetUsername || !profilePath[0] || !targetUsername[0]) {
        return 0;
    }

    EnableSecurityPrivileges();

    UniqueLocalPtr userSid(GetUserSid(targetUsername), LocalMemoryDeleter{});
    if (!userSid) return 0;

    UniqueLocalPtr systemSid(GetWellKnownSid(WinLocalSystemSid), LocalMemoryDeleter{});
    UniqueLocalPtr adminsSid(GetWellKnownSid(WinBuiltinAdministratorsSid), LocalMemoryDeleter{});
    if (!systemSid || !adminsSid) return 0;

    UniqueLocalPtr fileAcl(BuildFullControlAcl(userSid.get(), systemSid.get(), adminsSid.get(), false), LocalMemoryDeleter{});
    if (!fileAcl) return 0;

    const DWORD result = RepairNtuserDat(profilePath, userSid.get(), static_cast<PACL>(fileAcl.get()));
    return (result == ERROR_SUCCESS) ? 1 : 0;
}

/// <summary>
/// Repair security using SID string (S-1-5-21-...) instead of username.
/// </summary>
__declspec(dllexport) int32_t __stdcall RepairProfileSecurityBySid(
    const wchar_t* profilePath,
    const wchar_t* targetSidString,
    ExportedSecurityResult* result)
{
    if (result) {
        *result = ExportedSecurityResult{};
    }

    if (!profilePath || !targetSidString || !profilePath[0] || !targetSidString[0]) {
        if (result) {
            result->lastWin32Error = ERROR_INVALID_PARAMETER;
            std::copy_n(L"Invalid parameters", 18, result->errorMessage.data());
        }
        return 0;
    }

    EnableSecurityPrivileges();

    // Convert SID string to PSID
    PSID rawSid = nullptr;
    if (!::ConvertStringSidToSidW(targetSidString, &rawSid)) {
        if (result) {
            result->lastWin32Error = ::GetLastError();
            _snwprintf_s(result->errorMessage.data(), result->errorMessage.size(), _TRUNCATE,
                        L"Failed to convert SID string '%s'", targetSidString);
        }
        return 0;
    }
    UniqueLocalPtr userSid(rawSid, LocalMemoryDeleter{});

    UniqueLocalPtr systemSid(GetWellKnownSid(WinLocalSystemSid), LocalMemoryDeleter{});
    UniqueLocalPtr adminsSid(GetWellKnownSid(WinBuiltinAdministratorsSid), LocalMemoryDeleter{});

    if (!systemSid || !adminsSid) {
        if (result) {
            result->lastWin32Error = ::GetLastError();
            std::copy_n(L"Failed to get well-known SIDs", 30, result->errorMessage.data());
        }
        return 0;
    }

    UniqueLocalPtr folderAcl(BuildFullControlAcl(userSid.get(), systemSid.get(), adminsSid.get(), true), LocalMemoryDeleter{});
    UniqueLocalPtr fileAcl(BuildFullControlAcl(userSid.get(), systemSid.get(), adminsSid.get(), false), LocalMemoryDeleter{});

    if (!folderAcl || !fileAcl) {
        if (result) {
            result->lastWin32Error = ::GetLastError();
            std::copy_n(L"Failed to build ACLs", 21, result->errorMessage.data());
        }
        return 0;
    }

    int32_t processedCount = 0;
    int32_t errorCount = 0;

    // Root folder
    std::wstring pathMutable(profilePath);
    (void)ApplySecurityToPath(pathMutable.data(), userSid.get(), static_cast<PACL>(folderAcl.get()), true);
    ++processedCount;

    // NTUSER.DAT
    (void)RepairNtuserDat(profilePath, userSid.get(), static_cast<PACL>(fileAcl.get()));

    // Recursive
    (void)ApplySecurityRecursive(profilePath, userSid.get(),
        static_cast<PACL>(folderAcl.get()), static_cast<PACL>(fileAcl.get()),
        &processedCount, &errorCount);

    if (result) {
        result->itemsProcessed = processedCount;
        result->errorsEncountered = errorCount;
        result->success = (errorCount < processedCount / 2) ? 1 : 0;
        result->verificationPassed = result->success;
    }

    return (errorCount < processedCount / 2) ? 1 : 0;
}

/// <summary>
/// Take ownership of a file or folder for the specified user.
/// </summary>
__declspec(dllexport) int32_t __stdcall TakeOwnership(
    const wchar_t* path,
    const wchar_t* newOwnerUsername)
{
    if (!path || !newOwnerUsername || !path[0] || !newOwnerUsername[0]) {
        return 0;
    }

    EnableSecurityPrivileges();

    UniqueLocalPtr userSid(GetUserSid(newOwnerUsername), LocalMemoryDeleter{});
    if (!userSid) return 0;

    const DWORD setResult = ::SetNamedSecurityInfoW(
        const_cast<wchar_t*>(path),
        SE_FILE_OBJECT,
        OWNER_SECURITY_INFORMATION,
        userSid.get(),
        nullptr, nullptr, nullptr);

    return (setResult == ERROR_SUCCESS) ? 1 : 0;
}

/// <summary>
/// Grant SYSTEM full access to a path (fixes GPSVC "Access Denied" issues).
/// </summary>
__declspec(dllexport) int32_t __stdcall GrantSystemAccess(
    const wchar_t* path)
{
    if (!path || !path[0]) {
        return 0;
    }

    EnableSecurityPrivileges();

    UniqueLocalPtr systemSid(GetWellKnownSid(WinLocalSystemSid), LocalMemoryDeleter{});
    if (!systemSid) return 0;

    const DWORD attrs = ::GetFileAttributesW(path);
    const bool isDirectory = (attrs != INVALID_FILE_ATTRIBUTES) && (attrs & FILE_ATTRIBUTE_DIRECTORY);

    // Build minimal ACL granting SYSTEM full control
    EXPLICIT_ACCESS_W ea = {};
    ea.grfAccessPermissions = GENERIC_ALL;
    ea.grfAccessMode = GRANT_ACCESS;
    ea.grfInheritance = isDirectory ? (CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE) : NO_INHERITANCE;
    ea.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea.Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    ea.Trustee.ptstrName = static_cast<LPWSTR>(systemSid.get());

    // Get existing DACL
    PACL existingDacl = nullptr;
    PSECURITY_DESCRIPTOR sd = nullptr;
    DWORD getResult = ::GetNamedSecurityInfoW(
        path, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
        nullptr, nullptr, &existingDacl, nullptr, &sd);

    if (getResult != ERROR_SUCCESS) {
        return 0;
    }

    // Merge SYSTEM ACE into existing DACL
    PACL newDacl = nullptr;
    DWORD setResult = ::SetEntriesInAclW(1, &ea, existingDacl, &newDacl);

    if (sd) ::LocalFree(sd);

    if (setResult != ERROR_SUCCESS) {
        return 0;
    }

    setResult = ::SetNamedSecurityInfoW(
        const_cast<wchar_t*>(path),
        SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION,
        nullptr, nullptr, newDacl, nullptr);

    if (newDacl) ::LocalFree(newDacl);

    return (setResult == ERROR_SUCCESS) ? 1 : 0;
}

} // extern "C"

// ============================================================================
// ProfileSecurityManager.cpp - Profile-Specific Security Operations
// OpenWizz Profile Migration Tool
//
// Purpose:
// - High-level security operations for user profile folders
// - NTUSER.DAT repair with proper file attribute handling
// - GPSVC error prevention through correct ACL application
// - Administrator group membership with retry logic
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "../include/ProfileSecurityManager.hpp"
#include "../include/Logging.hpp"
#include "../include/OperationLogger.hpp"
#include <Lm.h>
#include <filesystem>
#include <format>
#include <array>

#pragma comment(lib, "netapi32.lib")
#pragma comment(lib, "advapi32.lib")

namespace MigrationTool {

using namespace Security;

// ============================================================================
// Critical File List - Files requiring special ACL handling
// ============================================================================

static constexpr std::array<const wchar_t*, 11> CRITICAL_FILES = {
    L"NTUSER.DAT",               // User registry hive - MOST CRITICAL
    L"NTUSER.DAT.LOG",           // Registry transaction log
    L"NTUSER.DAT.LOG1",          // Registry transaction log
    L"NTUSER.DAT.LOG2",          // Registry transaction log
    L"ntuser.dat.LOG1",          // Case variations
    L"ntuser.dat.LOG2",
    L"ntuser.ini",               // User profile configuration
    L"NTUSER.MAN",               // Mandatory profile
    L"AppData\\Local\\Microsoft\\Windows\\UsrClass.dat",      // User classes
    L"AppData\\Local\\Microsoft\\Windows\\UsrClass.dat.LOG1",
    L"AppData\\Local\\Microsoft\\Windows\\UsrClass.dat.LOG2"
};

// ============================================================================
// ProfileSecurityManager - Core Operations
// ============================================================================

ProfileSecurityResult ProfileSecurityManager::ApplyProfileSecurity(
    const std::wstring& profilePath,
    const std::wstring& username,
    const ProfileSecurityOptions& options)
{
    auto* logger = OpLogger::Import();
    OperationScope scope(logger, L"ApplyProfileSecurity", L"ProfileSecurityManager");
    
    ProfileSecurityResult result{};
    
    logger->Info(L"=== APPLYING PROFILE SECURITY ===", L"ApplyProfileSecurity");
    logger->Info(L"Profile: " + profilePath, L"ApplyProfileSecurity");
    logger->Info(L"User: " + username, L"ApplyProfileSecurity");

    // Validate inputs
    if (profilePath.empty() || username.empty()) {
        result.lastErrorMessage = L"Profile path and username are required";
        result.lastWin32Error = ERROR_INVALID_PARAMETER;
        logger->Error(result.lastErrorMessage, L"ApplyProfileSecurity");
        return result;
    }

    // Check path exists
    if (!std::filesystem::exists(profilePath)) {
        result.lastErrorMessage = L"Profile path does not exist: " + profilePath;
        result.lastWin32Error = ERROR_PATH_NOT_FOUND;
        logger->Error(result.lastErrorMessage, L"ApplyProfileSecurity");
        return result;
    }

    // Enable all required privileges
    EnableSecurityPrivileges();

    // Resolve all SIDs
    logger->Info(L"Resolving SIDs...", L"ApplyProfileSecurity");
    
    UniqueLocalPtr userSid(WaitForUserSid(username.c_str(), 10, 100), LocalMemoryDeleter{});
    if (!userSid) {
        result.lastErrorMessage = L"Failed to resolve user SID for: " + username;
        result.lastWin32Error = ::GetLastError();
        logger->Error(result.lastErrorMessage, L"ApplyProfileSecurity");
        return result;
    }
    
    UniqueLocalPtr systemSid(GetWellKnownSid(WinLocalSystemSid), LocalMemoryDeleter{});
    UniqueLocalPtr adminsSid(GetWellKnownSid(WinBuiltinAdministratorsSid), LocalMemoryDeleter{});
    
    if (!systemSid || !adminsSid) {
        result.lastErrorMessage = L"Failed to get well-known SIDs (SYSTEM/Administrators)";
        result.lastWin32Error = ::GetLastError();
        logger->Error(result.lastErrorMessage, L"ApplyProfileSecurity");
        return result;
    }

    logger->Success(L"SIDs resolved: User=" + SidToString(userSid.get()), L"ApplyProfileSecurity");

    // Step 1: Take ownership if requested
    if (options.takeOwnership) {
        logger->Info(L"Step 1: Taking ownership of profile folder...", L"ApplyProfileSecurity");
        auto ownershipResult = TakeProfileOwnership(profilePath, username);
        result.itemsProcessed += ownershipResult.itemsProcessed;
        result.itemsSucceeded += ownershipResult.itemsSucceeded;
        result.itemsFailed += ownershipResult.itemsFailed;
        
        if (ownershipResult.itemsFailed > 0) {
            logger->Warn(std::format(L"Ownership: {} succeeded, {} failed", 
                ownershipResult.itemsSucceeded, ownershipResult.itemsFailed), 
                L"ApplyProfileSecurity");
        } else {
            logger->Success(std::format(L"Ownership: {} items processed", 
                ownershipResult.itemsProcessed), L"ApplyProfileSecurity");
        }
    }

    // Step 2: Apply folder ACLs with inheritance
    if (options.setFullControl) {
        logger->Info(L"Step 2: Applying profile folder ACLs...", L"ApplyProfileSecurity");
        
        // Build folder ACL with inheritance
        UniqueLocalPtr folderAcl(
            BuildTrinityAcl(userSid.get(), systemSid.get(), adminsSid.get(), true),
            LocalMemoryDeleter{});
        
        if (!folderAcl) {
            result.lastErrorMessage = L"Failed to build folder ACL";
            logger->Error(result.lastErrorMessage, L"ApplyProfileSecurity");
        } else {
            // Apply to root folder
            auto rootResult = ApplySecurityToPath(
                profilePath.c_str(),
                options.takeOwnership ? userSid.get() : nullptr,
                static_cast<PACL>(folderAcl.get()),
                true,
                options.protectDacl);
            
            result.itemsProcessed++;
            if (rootResult.success) {
                result.itemsSucceeded++;
                logger->Success(L"Root folder security applied", L"ApplyProfileSecurity");
            } else {
                result.itemsFailed++;
                result.lastErrorMessage = rootResult.message;
                result.lastWin32Error = rootResult.win32Error;
                logger->Warn(L"Root folder security failed: " + rootResult.message, 
                    L"ApplyProfileSecurity");
            }

            // Recursively apply to subdirectories
            ApplySecurityRecursive(profilePath, userSid.get(), systemSid.get(), 
                adminsSid.get(), result);
        }
    }

    // Step 3: CRITICAL - Repair NTUSER.DAT and critical files
    if (options.repairNtuserDat) {
        logger->Info(L"Step 3: Repairing NTUSER.DAT and critical files...", L"ApplyProfileSecurity");
        auto ntuserResult = RepairNtuserDat(profilePath, username);
        
        result.itemsProcessed += ntuserResult.itemsProcessed;
        result.itemsSucceeded += ntuserResult.itemsSucceeded;
        result.itemsFailed += ntuserResult.itemsFailed;
        
        if (ntuserResult.itemsFailed > 0) {
            logger->Warn(std::format(L"Critical files: {} succeeded, {} failed",
                ntuserResult.itemsSucceeded, ntuserResult.itemsFailed), 
                L"ApplyProfileSecurity");
        } else {
            logger->Success(std::format(L"Critical files: {} repaired",
                ntuserResult.itemsSucceeded), L"ApplyProfileSecurity");
        }
    }

    // Determine overall success
    result.success = result.MostlySucceeded();
    
    logger->Info(std::format(L"=== PROFILE SECURITY COMPLETE: {}/{} items ===",
        result.itemsSucceeded, result.itemsProcessed), L"ApplyProfileSecurity");
    
    scope.SetSuccess(result.success);
    return result;
}

ProfileSecurityResult ProfileSecurityManager::RepairNtuserDat(
    const std::wstring& profilePath,
    const std::wstring& username)
{
    auto* logger = OpLogger::Import();
    ProfileSecurityResult result{};
    
    logger->Info(L"Repairing NTUSER.DAT for: " + username, L"RepairNtuserDat");

    // Enable privileges
    EnableSecurityPrivileges();

    // Resolve SIDs (with retry for newly created users)
    UniqueLocalPtr userSid(WaitForUserSid(username.c_str(), 10, 100), LocalMemoryDeleter{});
    UniqueLocalPtr systemSid(GetWellKnownSid(WinLocalSystemSid), LocalMemoryDeleter{});
    UniqueLocalPtr adminsSid(GetWellKnownSid(WinBuiltinAdministratorsSid), LocalMemoryDeleter{});

    if (!userSid || !systemSid || !adminsSid) {
        result.lastErrorMessage = L"Failed to resolve required SIDs";
        result.lastWin32Error = ::GetLastError();
        logger->Error(result.lastErrorMessage, L"RepairNtuserDat");
        return result;
    }

    // Build file ACL (no inheritance for files)
    UniqueLocalPtr fileAcl(
        BuildTrinityAcl(userSid.get(), systemSid.get(), adminsSid.get(), false),
        LocalMemoryDeleter{});

    if (!fileAcl) {
        result.lastErrorMessage = L"Failed to build file ACL";
        logger->Error(result.lastErrorMessage, L"RepairNtuserDat");
        return result;
    }

    // Process each critical file
    for (const auto* fileName : CRITICAL_FILES) {
        std::wstring filePath = profilePath + L"\\" + fileName;
        
        // Check if file exists
        DWORD attrs = ::GetFileAttributesW(filePath.c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES) {
            continue; // File doesn't exist, skip
        }

        result.itemsProcessed++;
        logger->Debug(L"Processing: " + std::wstring(fileName), L"RepairNtuserDat");

        // Use FileAttributeGuard to handle Hidden/System/ReadOnly
        auto fileResult = ApplySecurityToFile(
            filePath,
            userSid.get(),
            systemSid.get(),
            adminsSid.get(),
            true);  // Restore attributes

        if (fileResult.success) {
            result.itemsSucceeded++;
            logger->Success(L"Repaired: " + std::wstring(fileName), L"RepairNtuserDat");
        } else {
            result.itemsFailed++;
            result.lastErrorMessage = fileResult.message;
            result.lastWin32Error = fileResult.win32Error;
            logger->Warn(L"Failed to repair " + std::wstring(fileName) + 
                L": " + fileResult.message, L"RepairNtuserDat");
        }
    }

    // =====================================================================
    // CRITICAL FIX: Normalize NTUSER.DAT attributes permanently
    // Remove Hidden/System/ReadOnly to prevent GPSVC from failing to load
    // =====================================================================
    std::wstring ntuserPath = profilePath + L"\\NTUSER.DAT";
    if (::GetFileAttributesW(ntuserPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
        logger->Info(L"Normalizing NTUSER.DAT attributes...", L"RepairNtuserDat");
        auto attrResult = NormalizeNtuserDatAttributes(ntuserPath.c_str());
        
        if (!attrResult.success) {
            logger->Warn(L"Failed to normalize NTUSER.DAT attributes: " + attrResult.message, 
                L"RepairNtuserDat");
            result.warnings.push_back(L"Failed to normalize NTUSER.DAT attributes");
        } else {
            logger->Success(L"NTUSER.DAT attributes normalized", L"RepairNtuserDat");
        }
    }

    // =====================================================================
    // CRITICAL FIX: Repair internal registry ACLs (The "Transwiz Gap")
    // Mount the hive and fix permissions on internal keys
    // This addresses old SID references inside the registry hive
    // =====================================================================
    if (::GetFileAttributesW(ntuserPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
        logger->Info(L"Repairing internal registry ACLs...", L"RepairNtuserDat");
        auto registryResult = RepairInternalRegistryACLs(
            ntuserPath.c_str(),
            userSid.get(),
            systemSid.get(),
            adminsSid.get());
        
        if (!registryResult.success) {
            logger->Warn(L"Failed to repair internal registry ACLs: " + registryResult.message, 
                L"RepairNtuserDat");
            result.warnings.push_back(L"Failed to repair internal registry ACLs");
            // Not fatal - continue
        } else {
            logger->Success(L"Internal registry ACLs repaired", L"RepairNtuserDat");
        }
    }

    result.success = (result.itemsFailed == 0) || result.MostlySucceeded();
    
    logger->Info(std::format(L"NTUSER.DAT repair: {}/{} files",
        result.itemsSucceeded, result.itemsProcessed), L"RepairNtuserDat");
    
    // =====================================================================
    // VERIFICATION: Confirm SYSTEM has access to NTUSER.DAT
    // This step is critical to prevent GPSVC "Access Denied" errors
    // =====================================================================
    logger->Info(L"Step 9: Verifying SYSTEM access to NTUSER.DAT...", L"RepairNtuserDat");
    bool systemHasAccess = VerifySystemAccess(profilePath);
    
    if (systemHasAccess) {
        logger->Success(L"VERIFICATION PASSED: SYSTEM can access NTUSER.DAT - GPSVC should work correctly", L"RepairNtuserDat");
        result.verificationPassed = true;
    } else {
        logger->Error(L"VERIFICATION FAILED: SYSTEM does NOT have access to NTUSER.DAT!", L"RepairNtuserDat");
        logger->Error(L"This WILL cause GPSVC login failures ('Access Denied')", L"RepairNtuserDat");
        logger->Warn(L"You may need to manually fix permissions on: " + ntuserPath, L"RepairNtuserDat");
        result.warnings.push_back(L"SYSTEM access verification failed - manual repair may be required");
        result.verificationPassed = false;
        
        // Try one more repair attempt
        logger->Info(L"Attempting emergency SYSTEM access repair...", L"RepairNtuserDat");
        DWORD grantResult = ::SetNamedSecurityInfoW(
            const_cast<LPWSTR>(ntuserPath.c_str()),
            SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION,
            nullptr, nullptr,
            static_cast<PACL>(fileAcl.get()),
            nullptr);
        
        if (grantResult == ERROR_SUCCESS) {
            logger->Info(L"Emergency repair applied, re-verifying...", L"RepairNtuserDat");
            if (VerifySystemAccess(profilePath)) {
                logger->Success(L"Emergency repair successful!", L"RepairNtuserDat");
                result.verificationPassed = true;
            }
        }
    }
    
    return result;
}

ProfileSecurityResult ProfileSecurityManager::TakeProfileOwnership(
    const std::wstring& profilePath,
    const std::wstring& username)
{
    auto* logger = OpLogger::Import();
    ProfileSecurityResult result{};
    
    logger->Info(L"Taking ownership of: " + profilePath, L"TakeProfileOwnership");

    // Enable take ownership privilege
    EnableSecurityPrivileges();

    // Resolve user SID with retry
    UniqueLocalPtr userSid(WaitForUserSid(username.c_str(), 10, 100), LocalMemoryDeleter{});
    if (!userSid) {
        result.lastErrorMessage = L"Failed to resolve user SID: " + username;
        result.lastWin32Error = ::GetLastError();
        logger->Error(result.lastErrorMessage, L"TakeProfileOwnership");
        return result;
    }

    // Take ownership of root folder
    result.itemsProcessed++;
    DWORD ownerResult = ::SetNamedSecurityInfoW(
        const_cast<LPWSTR>(profilePath.c_str()),
        SE_FILE_OBJECT,
        OWNER_SECURITY_INFORMATION,
        userSid.get(),
        nullptr, nullptr, nullptr);

    if (ownerResult == ERROR_SUCCESS) {
        result.itemsSucceeded++;
    } else {
        result.itemsFailed++;
        result.lastWin32Error = ownerResult;
    }

    // Recursively take ownership
    try {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(
            profilePath, std::filesystem::directory_options::skip_permission_denied))
        {
            result.itemsProcessed++;
            
            DWORD entryResult = ::SetNamedSecurityInfoW(
                const_cast<LPWSTR>(entry.path().wstring().c_str()),
                SE_FILE_OBJECT,
                OWNER_SECURITY_INFORMATION,
                userSid.get(),
                nullptr, nullptr, nullptr);

            if (entryResult == ERROR_SUCCESS) {
                result.itemsSucceeded++;
            } else {
                result.itemsFailed++;
            }
        }
    }
    catch (const std::filesystem::filesystem_error& e) {
        logger->Warn(L"Filesystem error during ownership: " + 
            std::wstring(e.what(), e.what() + strlen(e.what())), L"TakeProfileOwnership");
    }

    result.success = result.MostlySucceeded();
    
    logger->Info(std::format(L"Ownership: {}/{} items",
        result.itemsSucceeded, result.itemsProcessed), L"TakeProfileOwnership");
    
    return result;
}

// ============================================================================
// Administrator Group Management
// ============================================================================

OwResult ProfileSecurityManager::PromoteToAdministrator(
    const std::wstring& username,
    const AdminPromotionOptions& options)
{
    return AddToGroupBySid(username, WinBuiltinAdministratorsSid, options);
}

OwResult ProfileSecurityManager::AddToGroupBySid(
    const std::wstring& username,
    WELL_KNOWN_SID_TYPE groupSidType,
    const AdminPromotionOptions& options)
{
    auto* logger = OpLogger::UserAccount();
    logger->Info(L"Adding user to group: " + username, L"AddToGroupBySid");

    if (username.empty()) {
        return { false, ErrorHandling::MakeError(
            OwErrorCode::GENERIC_FAILURE,
            L"Username cannot be empty",
            L"ProfileSecurityManager") };
    }

    // Get the group SID
    BYTE groupSidBuffer[SECURITY_MAX_SID_SIZE];
    DWORD groupSidSize = SECURITY_MAX_SID_SIZE;
    
    if (!::CreateWellKnownSid(groupSidType, nullptr, groupSidBuffer, &groupSidSize)) {
        DWORD err = ::GetLastError();
        logger->Error(L"Failed to create group SID: " + std::to_wstring(err), L"AddToGroupBySid");
        return { false, ErrorHandling::MakeError(
            OwErrorCode::GENERIC_FAILURE,
            L"Failed to create group SID: " + std::to_wstring(err),
            L"ProfileSecurityManager") };
    }

    // Get localized group name for NetLocalGroupAddMembers
    std::wstring groupName = GetGroupNameFromSid(groupSidType);
    if (groupName.empty()) {
        // Fallback names
        if (groupSidType == WinBuiltinAdministratorsSid) {
            groupName = L"Administrators";
        } else if (groupSidType == WinBuiltinUsersSid) {
            groupName = L"Users";
        } else {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"Could not resolve group name",
                L"ProfileSecurityManager") };
        }
        logger->Warn(L"Using fallback group name: " + groupName, L"AddToGroupBySid");
    }

    logger->Debug(L"Resolved group name: " + groupName, L"AddToGroupBySid");

    // If waiting for SAM commit, ensure user SID is resolvable first
    if (options.waitForSamCommit) {
        logger->Debug(L"Waiting for user SID to become available...", L"AddToGroupBySid");
        UniqueLocalPtr userSid(
            WaitForUserSid(username.c_str(), options.maxRetries, options.retryDelayMs),
            LocalMemoryDeleter{});
        
        if (!userSid) {
            logger->Error(L"User SID not found after retries: " + username, L"AddToGroupBySid");
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                L"User not found in SAM database after " + std::to_wstring(options.maxRetries) + 
                    L" retries: " + username,
                L"ProfileSecurityManager") };
        }
        logger->Debug(L"User SID found: " + SidToString(userSid.get()), L"AddToGroupBySid");
    }

    // Add user to group with retry
    LOCALGROUP_MEMBERS_INFO_3 member = {};
    member.lgrmi3_domainandname = const_cast<LPWSTR>(username.c_str());

    NET_API_STATUS status = ERROR_NOT_FOUND;
    
    for (int attempt = 0; attempt < options.maxRetries; ++attempt) {
        logger->Debug(std::format(L"NetLocalGroupAddMembers attempt {}/{}", 
            attempt + 1, options.maxRetries), L"AddToGroupBySid");
        
        status = ::NetLocalGroupAddMembers(
            nullptr,                    // Local computer
            groupName.c_str(),
            3,                          // Info level
            reinterpret_cast<LPBYTE>(&member),
            1);                         // One member

        if (status == NERR_Success || status == ERROR_MEMBER_IN_ALIAS) {
            break; // Success or already member
        }

        // If user not found, retry after delay
        if (status == NERR_UserNotFound || status == ERROR_NO_SUCH_MEMBER) {
            if (attempt < options.maxRetries - 1) {
                logger->Debug(std::format(L"User not found, retrying in {}ms...", 
                    options.retryDelayMs), L"AddToGroupBySid");
                ::Sleep(options.retryDelayMs);
            }
        } else {
            // Other errors - don't retry
            break;
        }
    }

    if (status != NERR_Success && status != ERROR_MEMBER_IN_ALIAS) {
        std::wstring errorMsg = std::format(
            L"Failed to add '{}' to group '{}' (NetAPI error: {})",
            username, groupName, status);
        logger->Error(errorMsg, L"AddToGroupBySid");
        return { false, ErrorHandling::MakeError(
            OwErrorCode::GENERIC_FAILURE,
            errorMsg,
            L"ProfileSecurityManager") };
    }

    if (status == ERROR_MEMBER_IN_ALIAS) {
        logger->Info(L"User already in group: " + groupName, L"AddToGroupBySid");
    } else {
        logger->Success(L"User added to group: " + groupName, L"AddToGroupBySid");
    }

    return { true, {} };
}

// ============================================================================
// Verification Operations
// ============================================================================

bool ProfileSecurityManager::VerifySystemAccess(const std::wstring& profilePath) {
    if (profilePath.empty()) return false;

    std::wstring ntuserPath = profilePath + L"\\NTUSER.DAT";
    
    // Check if file exists
    DWORD attrs = ::GetFileAttributesW(ntuserPath.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        return false; // File doesn't exist
    }

    // Get SYSTEM SID
    UniqueLocalPtr systemSid(GetWellKnownSid(WinLocalSystemSid), LocalMemoryDeleter{});
    if (!systemSid) return false;

    // Get current DACL
    PACL pDacl = nullptr;
    PSECURITY_DESCRIPTOR pSD = nullptr;
    
    DWORD result = ::GetNamedSecurityInfoW(
        ntuserPath.c_str(),
        SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION,
        nullptr, nullptr,
        &pDacl, nullptr,
        &pSD);

    if (result != ERROR_SUCCESS) {
        return false;
    }

    // Check each ACE for SYSTEM SID
    ACL_SIZE_INFORMATION aclInfo;
    if (!::GetAclInformation(pDacl, &aclInfo, sizeof(aclInfo), AclSizeInformation)) {
        ::LocalFree(pSD);
        return false;
    }

    bool hasSystemAccess = false;
    for (DWORD i = 0; i < aclInfo.AceCount; ++i) {
        LPVOID pAce;
        if (::GetAce(pDacl, i, &pAce)) {
            const auto* aceHeader = reinterpret_cast<const ACE_HEADER*>(pAce);
            
            if (aceHeader->AceType == ACCESS_ALLOWED_ACE_TYPE) {
                auto* allowedAce = reinterpret_cast<ACCESS_ALLOWED_ACE*>(pAce);
                auto* aceSid = &allowedAce->SidStart;
                
                if (::EqualSid(aceSid, systemSid.get())) {
                    hasSystemAccess = true;
                    break;
                }
            }
        }
    }

    ::LocalFree(pSD);
    return hasSystemAccess;
}

bool ProfileSecurityManager::VerifyUserAccess(
    const std::wstring& profilePath,
    const std::wstring& username)
{
    if (profilePath.empty() || username.empty()) return false;

    UniqueLocalPtr userSid(GetSidFromUsername(username.c_str()), LocalMemoryDeleter{});
    if (!userSid) return false;

    PACL pDacl = nullptr;
    PSECURITY_DESCRIPTOR pSD = nullptr;
    
    DWORD result = ::GetNamedSecurityInfoW(
        profilePath.c_str(),
        SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION,
        nullptr, nullptr,
        &pDacl, nullptr,
        &pSD);

    if (result != ERROR_SUCCESS) {
        return false;
    }

    ACL_SIZE_INFORMATION aclInfo;
    if (!::GetAclInformation(pDacl, &aclInfo, sizeof(aclInfo), AclSizeInformation)) {
        ::LocalFree(pSD);
        return false;
    }

    bool hasAccess = false;
    for (DWORD i = 0; i < aclInfo.AceCount; ++i) {
        LPVOID pAce;
        if (::GetAce(pDacl, i, &pAce)) {
            const auto* aceHeader = reinterpret_cast<const ACE_HEADER*>(pAce);
            
            if (aceHeader->AceType == ACCESS_ALLOWED_ACE_TYPE) {
                auto* allowedAce = reinterpret_cast<ACCESS_ALLOWED_ACE*>(pAce);
                auto* aceSid = &allowedAce->SidStart;
                
                if (::EqualSid(aceSid, userSid.get())) {
                    hasAccess = true;
                    break;
                }
            }
        }
    }

    ::LocalFree(pSD);
    return hasAccess;
}

std::vector<std::wstring> ProfileSecurityManager::GetCriticalProfileFiles(
    const std::wstring& profilePath)
{
    std::vector<std::wstring> existingFiles;
    
    for (const auto* fileName : CRITICAL_FILES) {
        std::wstring filePath = profilePath + L"\\" + fileName;
        
        DWORD attrs = ::GetFileAttributesW(filePath.c_str());
        if (attrs != INVALID_FILE_ATTRIBUTES) {
            existingFiles.push_back(filePath);
        }
    }
    
    return existingFiles;
}

// ============================================================================
// Private Helpers
// ============================================================================

Security::SecurityResult ProfileSecurityManager::ApplySecurityToFile(
    const std::wstring& filePath,
    PSID userSid,
    PSID systemSid,
    PSID adminsSid,
    [[maybe_unused]] bool restoreAttributes)
{
    // CRITICAL: Use FileAttributeGuard to remove Hidden/System before ACL changes
    // FileAttributeGuard automatically restores attributes on destruction
    FileAttributeGuard attrGuard(filePath.c_str());

    // Build file ACL (no inheritance)
    UniqueLocalPtr fileAcl(
        BuildTrinityAcl(userSid, systemSid, adminsSid, false),
        LocalMemoryDeleter{});

    if (!fileAcl) {
        return SecurityResult::Fail(
            SecurityError::AclConstructionFailed,
            ::GetLastError(),
            L"Failed to build ACL for: " + filePath);
    }

    // First, take ownership
    DWORD ownerResult = ::SetNamedSecurityInfoW(
        const_cast<LPWSTR>(filePath.c_str()),
        SE_FILE_OBJECT,
        OWNER_SECURITY_INFORMATION,
        userSid,
        nullptr, nullptr, nullptr);

    if (ownerResult != ERROR_SUCCESS) {
        OwLog::Warn(std::format(L"Could not set owner on '{}': error {}",
            filePath, ownerResult), L"ProfileSecurityManager");
    }

    // Apply DACL
    DWORD aclResult = ::SetNamedSecurityInfoW(
        const_cast<LPWSTR>(filePath.c_str()),
        SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
        nullptr, nullptr,
        static_cast<PACL>(fileAcl.get()),
        nullptr);

    // FileAttributeGuard destructor will restore attributes if restoreAttributes is true
    // (it always restores, we handle the logic in the guard)

    if (aclResult != ERROR_SUCCESS) {
        return SecurityResult::Fail(
            SecurityError::PermissionApplyFailed,
            aclResult,
            std::format(L"SetNamedSecurityInfo failed on '{}': error {}", 
                filePath, aclResult));
    }

    return SecurityResult::Ok(L"Security applied to: " + filePath);
}

void ProfileSecurityManager::ApplySecurityRecursive(
    const std::wstring& path,
    PSID userSid,
    PSID systemSid,
    PSID adminsSid,
    ProfileSecurityResult& result)
{
    // Build folder ACL with inheritance
    UniqueLocalPtr folderAcl(
        BuildTrinityAcl(userSid, systemSid, adminsSid, true),
        LocalMemoryDeleter{});

    // Build file ACL without inheritance
    UniqueLocalPtr fileAcl(
        BuildTrinityAcl(userSid, systemSid, adminsSid, false),
        LocalMemoryDeleter{});

    if (!folderAcl || !fileAcl) return;

    try {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(
            path, std::filesystem::directory_options::skip_permission_denied))
        {
            result.itemsProcessed++;
            
            bool isDir = entry.is_directory();
            PACL acl = isDir ? static_cast<PACL>(folderAcl.get()) 
                             : static_cast<PACL>(fileAcl.get());

            // For files, use attribute guard
            FileAttributeGuard guard(isDir ? nullptr : entry.path().wstring().c_str());

            DWORD applyResult = ::SetNamedSecurityInfoW(
                const_cast<LPWSTR>(entry.path().wstring().c_str()),
                SE_FILE_OBJECT,
                DACL_SECURITY_INFORMATION,
                nullptr, nullptr,
                acl, nullptr);

            if (applyResult == ERROR_SUCCESS) {
                result.itemsSucceeded++;
            } else {
                result.itemsFailed++;
                result.lastWin32Error = applyResult;
            }
        }
    }
    catch (const std::filesystem::filesystem_error& e) {
        // Log filesystem errors but continue processing other files
        OwLog::Warn(std::format(L"Filesystem error during security application: {}", 
            std::wstring(e.what(), e.what() + strlen(e.what()))), 
            L"ProfileSecurityManager");
    }
}

std::wstring ProfileSecurityManager::GetGroupNameFromSid(WELL_KNOWN_SID_TYPE sidType) {
    std::array<BYTE, SECURITY_MAX_SID_SIZE> sidBuffer{};
    DWORD sidSize = SECURITY_MAX_SID_SIZE;
    
    if (!::CreateWellKnownSid(sidType, nullptr, sidBuffer.data(), &sidSize)) {
        return L"";
    }

    std::array<WCHAR, 256> groupName{};
    DWORD groupNameSize = 256;
    std::array<WCHAR, 256> domainName{};
    DWORD domainNameSize = 256;
    SID_NAME_USE sidNameUse;

    if (!::LookupAccountSidW(nullptr, sidBuffer.data(), groupName.data(), &groupNameSize,
                              domainName.data(), &domainNameSize, &sidNameUse)) {
        return L"";
    }

    return groupName.data();
}

} // namespace MigrationTool

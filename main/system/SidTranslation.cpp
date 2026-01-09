// ============================================================================
// SidTranslation.cpp
// Security Identifier (SID) Translation Implementation
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#include "../header/SidTranslation.hpp"
#include "../header/ErrorHandling.hpp"
#include <sstream>
#include <queue>
#include <mutex>
#include <atomic>
#include <LM.h>
#include <DsGetDC.h>
#include <Shlwapi.h>
#include <algorithm>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "netapi32.lib")
#pragma comment(lib, "shlwapi.lib")

namespace MigrationTool {

    // =========================================================================
    // SecurityId Implementation
    // =========================================================================

    SecurityId::SecurityId(PSID sid) {
        if (sid && IsValidSid(sid)) {
            CopyFrom(sid);
        }
    }

    SecurityId::SecurityId(const std::wstring& sidString) {
        PSID tempSid = nullptr;
        if (ConvertStringSidToSidW(sidString.c_str(), &tempSid)) {
            CopyFrom(tempSid);
            LocalFree(tempSid);
        }
    }

    SecurityId::SecurityId(const SecurityId& other) {
        if (other.m_sid) {
            CopyFrom(other.m_sid);
        }
    }

    SecurityId& SecurityId::operator=(const SecurityId& other) {
        if (this != &other) {
            Free();
            if (other.m_sid) {
                CopyFrom(other.m_sid);
            }
        }
        return *this;
    }

    SecurityId::SecurityId(SecurityId&& other) noexcept 
        : m_sid(other.m_sid) {
        other.m_sid = nullptr;
    }

    SecurityId& SecurityId::operator=(SecurityId&& other) noexcept {
        if (this != &other) {
            Free();
            m_sid = other.m_sid;
            other.m_sid = nullptr;
        }
        return *this;
    }

    SecurityId::~SecurityId() {
        Free();
    }

    void SecurityId::Free() {
        if (m_sid) {
            HeapFree(GetProcessHeap(), 0, m_sid);
            m_sid = nullptr;
        }
    }

    void SecurityId::CopyFrom(PSID source) {
        if (!source || !IsValidSid(source)) return;
        
        DWORD sidLength = GetLengthSid(source);
        m_sid = HeapAlloc(GetProcessHeap(), 0, sidLength);
        if (m_sid) {
            CopySid(sidLength, m_sid, source);
        }
    }

    bool SecurityId::IsValid() const {
        return m_sid && IsValidSid(m_sid);
    }

    std::wstring SecurityId::ToString() const {
        if (!IsValid()) return L"";
        
        LPWSTR sidString = nullptr;
        if (ConvertSidToStringSidW(m_sid, &sidString)) {
            std::wstring result(sidString);
            LocalFree(sidString);
            return result;
        }
        return L"";
    }

    bool SecurityId::Equals(const SecurityId& other) const {
        if (!IsValid() || !other.IsValid()) return false;
        return EqualSid(m_sid, other.m_sid) != FALSE;
    }

    SecurityId SecurityId::FromUsername(const std::wstring& username, const std::wstring& domain) {
        std::wstring fullName = domain.empty() ? username : domain + L"\\" + username;
        
        DWORD sidSize = 0;
        DWORD domainSize = 0;
        SID_NAME_USE sidType;
        
        // First call to get sizes
        LookupAccountNameW(nullptr, fullName.c_str(), nullptr, &sidSize, nullptr, &domainSize, &sidType);
        
        if (sidSize == 0) return SecurityId();
        
        std::vector<BYTE> sidBuffer(sidSize);
        std::vector<wchar_t> domainBuffer(domainSize);
        
        if (LookupAccountNameW(nullptr, fullName.c_str(), 
            sidBuffer.data(), &sidSize, 
            domainBuffer.data(), &domainSize, &sidType)) {
            return SecurityId(reinterpret_cast<PSID>(sidBuffer.data()));
        }
        
        return SecurityId();
    }

    SecurityId SecurityId::FromSidString(const std::wstring& sidString) {
        return SecurityId(sidString);
    }

    SecurityId SecurityId::GetCurrentUser() {
        HANDLE hToken = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) {
            return SecurityId();
        }
        
        DWORD size = 0;
        GetTokenInformation(hToken, TokenUser, nullptr, 0, &size);
        
        std::vector<BYTE> buffer(size);
        if (GetTokenInformation(hToken, TokenUser, buffer.data(), size, &size)) {
            TOKEN_USER* pUser = reinterpret_cast<TOKEN_USER*>(buffer.data());
            CloseHandle(hToken);
            return SecurityId(pUser->User.Sid);
        }
        
        CloseHandle(hToken);
        return SecurityId();
    }

    SecurityId SecurityId::GetWellKnownSid(WELL_KNOWN_SID_TYPE type) {
        DWORD sidSize = SECURITY_MAX_SID_SIZE;
        std::vector<BYTE> sidBuffer(sidSize);
        
        if (CreateWellKnownSid(type, nullptr, sidBuffer.data(), &sidSize)) {
            return SecurityId(reinterpret_cast<PSID>(sidBuffer.data()));
        }
        return SecurityId();
    }

    // =========================================================================
    // SidTranslator Implementation
    // =========================================================================

    SidTranslator::SidTranslator() = default;
    SidTranslator::~SidTranslator() = default;

    SidTranslator::SidTranslator(SidTranslator&& other) noexcept
        : m_context(std::move(other.m_context))
        , m_initialized(other.m_initialized)
        , m_cancelled(other.m_cancelled)
        , m_hasTakeOwnershipPrivilege(other.m_hasTakeOwnershipPrivilege)
        , m_hasSecurityPrivilege(other.m_hasSecurityPrivilege) {
        other.m_initialized = false;
    }

    SidTranslator& SidTranslator::operator=(SidTranslator&& other) noexcept {
        if (this != &other) {
            m_context = std::move(other.m_context);
            m_initialized = other.m_initialized;
            m_cancelled = other.m_cancelled;
            m_hasTakeOwnershipPrivilege = other.m_hasTakeOwnershipPrivilege;
            m_hasSecurityPrivilege = other.m_hasSecurityPrivilege;
            other.m_initialized = false;
        }
        return *this;
    }

    bool SidTranslator::EnableRequiredPrivileges() {
        HANDLE hToken = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
            return false;
        }

        auto enablePrivilege = [hToken](LPCWSTR privilegeName) -> bool {
            TOKEN_PRIVILEGES tp;
            LUID luid;
            
            if (!LookupPrivilegeValueW(nullptr, privilegeName, &luid)) {
                return false;
            }
            
            tp.PrivilegeCount = 1;
            tp.Privileges[0].Luid = luid;
            tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
            
            return AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), nullptr, nullptr) &&
                   GetLastError() != ERROR_NOT_ALL_ASSIGNED;
        };

        m_hasTakeOwnershipPrivilege = enablePrivilege(SE_TAKE_OWNERSHIP_NAME);
        m_hasSecurityPrivilege = enablePrivilege(SE_SECURITY_NAME);
        
        // Also try to enable backup and restore privileges
        enablePrivilege(SE_BACKUP_NAME);
        enablePrivilege(SE_RESTORE_NAME);

        CloseHandle(hToken);
        return m_hasTakeOwnershipPrivilege;
    }

    bool SidTranslator::Initialize(const SidMigrationContext& context) {
        m_context = context;
        m_cancelled = false;
        
        // Validate SIDs
        if (!m_context.sourceSid.IsValid() || !m_context.targetSid.IsValid()) {
            return false;
        }
        
        // Enable required privileges
        if (!EnableRequiredPrivileges()) {
            // Continue even without privileges - some operations may still work
        }
        
        m_initialized = true;
        return true;
    }

    SidTranslationResult SidTranslator::TranslateFileSystem(
        const std::wstring& rootPath,
        SidTranslationProgress progress) {
        
        SidTranslationResult result;
        result.success = false;
        
        if (!m_initialized) {
            result.errorMessage = L"Translator not initialized";
            return result;
        }
        
        if (!PathFileExistsW(rootPath.c_str())) {
            result.errorMessage = L"Root path does not exist: " + rootPath;
            return result;
        }
        
        m_cancelled = false;
        ProcessDirectory(rootPath, result, progress);
        
        result.success = !m_cancelled && result.filesFailed == 0;
        return result;
    }

    void SidTranslator::ProcessDirectory(
        const std::wstring& path,
        SidTranslationResult& result,
        SidTranslationProgress progress) {
        
        if (m_cancelled) return;
        
        // Process the directory itself first
        if (TranslateFileSecurity(path)) {
            result.filesTranslated++;
        }
        result.filesProcessed++;
        
        // Report progress
        if (progress) {
            uint64_t total = result.filesProcessed + 100;
            int percent = static_cast<int>((result.filesProcessed * 100) / total);
            progress(percent, result.filesProcessed, path);
        }
        
        // Enumerate contents
        std::wstring searchPath = path + L"\\*";
        WIN32_FIND_DATAW findData;
        
        HANDLE hFind = FindFirstFileExW(
            searchPath.c_str(),
            FindExInfoBasic,
            &findData,
            FindExSearchNameMatch,
            nullptr,
            FIND_FIRST_EX_LARGE_FETCH);
        
        if (hFind == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_ACCESS_DENIED) {
                result.filesFailed++;
                result.failedPaths.push_back(path);
            }
            return;
        }
        
        do {
            if (m_cancelled) break;
            
            // Skip . and ..
            if (findData.cFileName[0] == L'.' && 
                (findData.cFileName[1] == L'\0' || 
                 (findData.cFileName[1] == L'.' && findData.cFileName[2] == L'\0'))) {
                continue;
            }
            
            std::wstring fullPath = path + L"\\" + findData.cFileName;
            
            // Skip reparse points to avoid cycles
            if (findData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
                continue;
            }
            
            if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                // Recurse into subdirectory
                ProcessDirectory(fullPath, result, progress);
            } else {
                // Process file
                if (TranslateFileSecurity(fullPath)) {
                    result.filesTranslated++;
                } else {
                    result.filesFailed++;
                    result.failedPaths.push_back(fullPath);
                }
                result.filesProcessed++;
            }
        } while (FindNextFileW(hFind, &findData));
        
        FindClose(hFind);
    }

    bool SidTranslator::TranslateFileSecurity(const std::wstring& filePath) {
        if (!m_initialized) return false;
        
        // Get security info flags
        SECURITY_INFORMATION secInfo = 0;
        if (m_context.translateOwner) secInfo |= OWNER_SECURITY_INFORMATION;
        if (m_context.translateDacl) secInfo |= DACL_SECURITY_INFORMATION;
        if (m_context.translateSacl && m_hasSecurityPrivilege) {
            secInfo |= SACL_SECURITY_INFORMATION;
        }
        
        if (secInfo == 0) return true; // Nothing to do
        
        // Get current security descriptor
        PSECURITY_DESCRIPTOR pSD = nullptr;
        PSID pOwner = nullptr;
        PSID pGroup = nullptr;
        PACL pDacl = nullptr;
        PACL pSacl = nullptr;
        
        DWORD result = GetNamedSecurityInfoW(
            filePath.c_str(),
            SE_FILE_OBJECT,
            secInfo,
            &pOwner,
            &pGroup,
            &pDacl,
            m_context.translateSacl ? &pSacl : nullptr,
            &pSD);
        
        if (result != ERROR_SUCCESS) {
            return false;
        }
        
        bool modified = false;
        PSID newOwner = nullptr;
        PACL newDacl = nullptr;
        PACL newSacl = nullptr;
        
        // Check and translate owner
        if (m_context.translateOwner && pOwner) {
            if (EqualSid(pOwner, m_context.sourceSid.GetPSID())) {
                newOwner = m_context.targetSid.GetPSID();
                modified = true;
            }
        }
        
        // Translate DACL
        if (m_context.translateDacl && pDacl) {
            if (TranslateAcl(pDacl, &newDacl)) {
                modified = true;
            }
        }
        
        // Translate SACL
        if (m_context.translateSacl && pSacl) {
            if (TranslateAcl(pSacl, &newSacl)) {
                modified = true;
            }
        }
        
        // Apply changes if any modifications were made
        if (modified) {
            SECURITY_INFORMATION setInfo = 0;
            if (newOwner) setInfo |= OWNER_SECURITY_INFORMATION;
            if (newDacl) setInfo |= DACL_SECURITY_INFORMATION;
            if (newSacl) setInfo |= SACL_SECURITY_INFORMATION;
            
            result = SetNamedSecurityInfoW(
                const_cast<LPWSTR>(filePath.c_str()),
                SE_FILE_OBJECT,
                setInfo,
                newOwner,
                nullptr,  // Group (not changing)
                newDacl,
                newSacl);
            
            // Clean up allocated ACLs
            if (newDacl) HeapFree(GetProcessHeap(), 0, newDacl);
            if (newSacl) HeapFree(GetProcessHeap(), 0, newSacl);
        }
        
        LocalFree(pSD);
        return result == ERROR_SUCCESS || !modified;
    }

    bool SidTranslator::TranslateAcl(PACL pAcl, PACL* ppNewAcl) {
        if (!pAcl || !ppNewAcl) return false;
        
        *ppNewAcl = nullptr;
        
        ACL_SIZE_INFORMATION aclInfo;
        if (!GetAclInformation(pAcl, &aclInfo, sizeof(aclInfo), AclSizeInformation)) {
            return false;
        }
        
        bool hasModifications = false;
        
        // First pass: check if any modifications are needed
        for (DWORD i = 0; i < aclInfo.AceCount; i++) {
            ACCESS_ALLOWED_ACE* pAce = nullptr;
            if (GetAce(pAcl, i, reinterpret_cast<LPVOID*>(&pAce))) {
                PSID aceSid = &pAce->SidStart;
                if (EqualSid(aceSid, m_context.sourceSid.GetPSID())) {
                    hasModifications = true;
                    break;
                }
            }
        }
        
        if (!hasModifications) {
            return false; // No changes needed
        }
        
        // Calculate new ACL size (may be larger if target SID is bigger)
        DWORD sourceSidLength = GetLengthSid(m_context.sourceSid.GetPSID());
        DWORD targetSidLength = GetLengthSid(m_context.targetSid.GetPSID());
        DWORD sizeDiff = targetSidLength > sourceSidLength ? 
            (targetSidLength - sourceSidLength) * aclInfo.AceCount : 0;
        
        DWORD newAclSize = aclInfo.AclBytesInUse + sizeDiff + 64; // Extra padding
        
        *ppNewAcl = static_cast<PACL>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, newAclSize));
        if (!*ppNewAcl) return false;
        
        if (!InitializeAcl(*ppNewAcl, newAclSize, ACL_REVISION)) {
            HeapFree(GetProcessHeap(), 0, *ppNewAcl);
            *ppNewAcl = nullptr;
            return false;
        }
        
        // Copy ACEs with SID replacement
        for (DWORD i = 0; i < aclInfo.AceCount; i++) {
            ACCESS_ALLOWED_ACE* pAce = nullptr;
            if (!GetAce(pAcl, i, reinterpret_cast<LPVOID*>(&pAce))) {
                continue;
            }
            
            PSID aceSid = &pAce->SidStart;
            PSID sidToUse = aceSid;
            
            // Check if this ACE's SID matches our source SID
            if (EqualSid(aceSid, m_context.sourceSid.GetPSID())) {
                sidToUse = m_context.targetSid.GetPSID();
            }
            
            // Add the ACE with the appropriate SID
            DWORD aceType = pAce->Header.AceType;
            ACCESS_MASK accessMask = pAce->Mask;
            
            BOOL added = FALSE;
            switch (aceType) {
                case ACCESS_ALLOWED_ACE_TYPE:
                    added = AddAccessAllowedAceEx(*ppNewAcl, ACL_REVISION,
                        pAce->Header.AceFlags, accessMask, sidToUse);
                    break;
                case ACCESS_DENIED_ACE_TYPE:
                    added = AddAccessDeniedAceEx(*ppNewAcl, ACL_REVISION,
                        pAce->Header.AceFlags, accessMask, sidToUse);
                    break;
                case SYSTEM_AUDIT_ACE_TYPE:
                    added = AddAuditAccessAceEx(*ppNewAcl, ACL_REVISION,
                        pAce->Header.AceFlags, accessMask, sidToUse, TRUE, TRUE);
                    break;
                default:
                    // For other ACE types, try to copy as-is
                    added = AddAce(*ppNewAcl, ACL_REVISION, MAXDWORD, pAce, 
                        pAce->Header.AceSize);
                    break;
            }
        }
        
        return true;
    }

    SidTranslationResult SidTranslator::TranslateRegistryHive(
        const std::wstring& hivePath,
        SidTranslationProgress progress) {
        
        SidTranslationResult result;
        result.success = false;
        
        if (!m_initialized) {
            result.errorMessage = L"Translator not initialized";
            return result;
        }
        
        // Generate a unique key name for loading the hive
        std::wstring keyName = L"OpenWizzTempHive_" + 
            std::to_wstring(GetCurrentProcessId());
        
        // Load the hive
        LONG regResult = RegLoadKeyW(HKEY_USERS, keyName.c_str(), hivePath.c_str());
        if (regResult != ERROR_SUCCESS) {
            result.errorMessage = L"Failed to load registry hive: " + 
                std::to_wstring(regResult);
            return result;
        }
        
        // Process the loaded hive
        HKEY hKey = nullptr;
        regResult = RegOpenKeyExW(HKEY_USERS, keyName.c_str(), 0, KEY_ALL_ACCESS, &hKey);
        
        if (regResult == ERROR_SUCCESS) {
            ProcessRegistryKeyRecursive(hKey, L"", result, progress);
            RegCloseKey(hKey);
        }
        
        // Unload the hive
        RegUnLoadKeyW(HKEY_USERS, keyName.c_str());
        
        result.success = !m_cancelled && result.registryKeysTranslated > 0;
        return result;
    }

    bool SidTranslator::TranslateRegistryKey(HKEY hKey, const std::wstring& subKey) {
        // Get security descriptor for the key
        DWORD sdSize = 0;
        RegGetKeySecurity(hKey, 
            OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
            nullptr, &sdSize);
        
        if (sdSize == 0) return false;
        
        std::vector<BYTE> sdBuffer(sdSize);
        PSECURITY_DESCRIPTOR pSD = reinterpret_cast<PSECURITY_DESCRIPTOR>(sdBuffer.data());
        
        if (RegGetKeySecurity(hKey,
            OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
            pSD, &sdSize) != ERROR_SUCCESS) {
            return false;
        }
        
        // Get owner and DACL
        PSID pOwner = nullptr;
        BOOL ownerDefaulted = FALSE;
        GetSecurityDescriptorOwner(pSD, &pOwner, &ownerDefaulted);
        
        PACL pDacl = nullptr;
        BOOL daclPresent = FALSE;
        BOOL daclDefaulted = FALSE;
        GetSecurityDescriptorDacl(pSD, &daclPresent, &pDacl, &daclDefaulted);
        
        bool modified = false;
        PSID newOwner = nullptr;
        PACL newDacl = nullptr;
        
        // Check owner
        if (pOwner && m_context.translateOwner) {
            if (EqualSid(pOwner, m_context.sourceSid.GetPSID())) {
                newOwner = m_context.targetSid.GetPSID();
                modified = true;
            }
        }
        
        // Translate DACL
        if (daclPresent && pDacl && m_context.translateDacl) {
            if (TranslateAcl(pDacl, &newDacl)) {
                modified = true;
            }
        }
        
        if (modified) {
            // Create new security descriptor
            SECURITY_DESCRIPTOR newSD;
            InitializeSecurityDescriptor(&newSD, SECURITY_DESCRIPTOR_REVISION);
            
            if (newOwner) {
                SetSecurityDescriptorOwner(&newSD, newOwner, FALSE);
            }
            if (newDacl) {
                SetSecurityDescriptorDacl(&newSD, TRUE, newDacl, FALSE);
            }
            
            SECURITY_INFORMATION setInfo = 0;
            if (newOwner) setInfo |= OWNER_SECURITY_INFORMATION;
            if (newDacl) setInfo |= DACL_SECURITY_INFORMATION;
            
            LONG result = RegSetKeySecurity(hKey, setInfo, &newSD);
            
            if (newDacl) HeapFree(GetProcessHeap(), 0, newDacl);
            
            return result == ERROR_SUCCESS;
        }
        
        return true;
    }

    void SidTranslator::ProcessRegistryKeyRecursive(
        HKEY hKey,
        const std::wstring& keyPath,
        SidTranslationResult& result,
        SidTranslationProgress progress) {
        
        if (m_cancelled) return;
        
        // Process this key's security
        if (TranslateRegistryKey(hKey, keyPath)) {
            result.registryKeysTranslated++;
        }
        result.registryKeysProcessed++;
        
        // Report progress
        if (progress) {
            progress(50, result.registryKeysProcessed, keyPath);
        }
        
        // Enumerate subkeys
        DWORD index = 0;
        wchar_t subKeyName[256];
        DWORD nameSize = 256;
        
        while (RegEnumKeyExW(hKey, index, subKeyName, &nameSize, 
               nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) {
            
            if (m_cancelled) break;
            
            HKEY hSubKey = nullptr;
            if (RegOpenKeyExW(hKey, subKeyName, 0, KEY_ALL_ACCESS, &hSubKey) == ERROR_SUCCESS) {
                std::wstring subKeyPath = keyPath.empty() ? 
                    subKeyName : keyPath + L"\\" + subKeyName;
                ProcessRegistryKeyRecursive(hSubKey, subKeyPath, result, progress);
                RegCloseKey(hSubKey);
            }
            
            index++;
            nameSize = 256;
        }
    }

    // =========================================================================
    // DomainDetector Implementation
    // =========================================================================

    DomainDetector::DomainInfo DomainDetector::GetCurrentDomainInfo() {
        DomainInfo info;
        
        // Get computer name
        wchar_t computerName[MAX_COMPUTERNAME_LENGTH + 1];
        DWORD size = MAX_COMPUTERNAME_LENGTH + 1;
        if (GetComputerNameW(computerName, &size)) {
            info.computerName = computerName;
        }
        
        // Check domain membership
        LPWSTR domainName = nullptr;
        NETSETUP_JOIN_STATUS joinStatus;
        
        if (NetGetJoinInformation(nullptr, &domainName, &joinStatus) == NERR_Success) {
            if (joinStatus == NetSetupDomainName) {
                info.isJoined = true;
                info.domainName = domainName;
            }
            NetApiBufferFree(domainName);
        }
        
        // Check Azure AD join status (via registry)
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
            L"SYSTEM\\CurrentControlSet\\Control\\CloudDomainJoin\\JoinInfo",
            0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            
            wchar_t tenantId[256];
            DWORD size = sizeof(tenantId);
            if (RegQueryValueExW(hKey, L"TenantId", nullptr, nullptr,
                reinterpret_cast<LPBYTE>(tenantId), &size) == ERROR_SUCCESS) {
                info.isAzureAdJoined = true;
                info.azureTenantId = tenantId;
            }
            RegCloseKey(hKey);
        }
        
        return info;
    }

    bool DomainDetector::IsAzureAdAccount(const std::wstring& username) {
        // Azure AD accounts typically use email format or AzureAD\ prefix
        return username.find(L"AzureAD\\") != std::wstring::npos ||
               username.find(L"@") != std::wstring::npos;
    }

    bool DomainDetector::IsDomainAccount(const std::wstring& username) {
        // Domain accounts have DOMAIN\username format
        size_t pos = username.find(L'\\');
        if (pos == std::wstring::npos) return false;
        
        std::wstring domain = username.substr(0, pos);
        
        // Check if it's not the local computer name
        wchar_t computerName[MAX_COMPUTERNAME_LENGTH + 1];
        DWORD size = MAX_COMPUTERNAME_LENGTH + 1;
        if (GetComputerNameW(computerName, &size)) {
            return _wcsicmp(domain.c_str(), computerName) != 0;
        }
        
        return true;
    }

    std::wstring DomainDetector::GetDomainFromUsername(const std::wstring& fullUsername) {
        size_t pos = fullUsername.find(L'\\');
        if (pos != std::wstring::npos) {
            return fullUsername.substr(0, pos);
        }
        
        // Check for email format
        pos = fullUsername.find(L'@');
        if (pos != std::wstring::npos) {
            return fullUsername.substr(pos + 1);
        }
        
        return L"";
    }

    std::wstring DomainDetector::GetUsernameWithoutDomain(const std::wstring& fullUsername) {
        size_t pos = fullUsername.find(L'\\');
        if (pos != std::wstring::npos) {
            return fullUsername.substr(pos + 1);
        }
        
        // Check for email format
        pos = fullUsername.find(L'@');
        if (pos != std::wstring::npos) {
            return fullUsername.substr(0, pos);
        }
        
        return fullUsername;
    }

    // =========================================================================
    // ProfileSidMigration Implementation
    // =========================================================================

    ProfileSidMigration::MigrationResult ProfileSidMigration::MigrateProfile(
        const MigrationOptions& options,
        SidTranslationProgress progress) {
        
        MigrationResult result;
        
        // Validate first
        if (!ValidateMigration(options, result.errorMessage)) {
            return result;
        }
        
        // Create migration context
        SidMigrationContext context;
        context.sourceUsername = options.sourceUsername;
        context.targetUsername = options.targetUsername;
        context.sourceSid = SecurityId::FromUsername(
            DomainDetector::GetUsernameWithoutDomain(options.sourceUsername),
            DomainDetector::GetDomainFromUsername(options.sourceUsername));
        context.targetSid = SecurityId::FromUsername(
            DomainDetector::GetUsernameWithoutDomain(options.targetUsername),
            DomainDetector::GetDomainFromUsername(options.targetUsername));
        context.isAzureAdSource = DomainDetector::IsAzureAdAccount(options.sourceUsername);
        context.isAzureAdTarget = DomainDetector::IsAzureAdAccount(options.targetUsername);
        
        // Initialize translator
        SidTranslator translator;
        if (!translator.Initialize(context)) {
            result.errorMessage = L"Failed to initialize SID translator";
            return result;
        }
        
        // Translate file system
        if (options.translateFiles) {
            result.fileResult = translator.TranslateFileSystem(options.profilePath, progress);
            if (!result.fileResult.success) {
                result.errorMessage = L"File system translation failed: " + 
                    result.fileResult.errorMessage;
            }
        }
        
        // Translate registry
        if (options.translateRegistry) {
            std::wstring ntuserPath = options.profilePath + L"\\NTUSER.DAT";
            if (PathFileExistsW(ntuserPath.c_str())) {
                result.registryResult = translator.TranslateRegistryHive(ntuserPath, progress);
            }
        }
        
        result.success = result.fileResult.success && 
            (!options.translateRegistry || result.registryResult.success);
        
        return result;
    }

    bool ProfileSidMigration::ValidateMigration(
        const MigrationOptions& options,
        std::wstring& errorMessage) {
        
        if (options.sourceUsername.empty()) {
            errorMessage = L"Source username is required";
            return false;
        }
        
        if (options.targetUsername.empty()) {
            errorMessage = L"Target username is required";
            return false;
        }
        
        if (options.profilePath.empty()) {
            errorMessage = L"Profile path is required";
            return false;
        }
        
        if (!PathFileExistsW(options.profilePath.c_str())) {
            errorMessage = L"Profile path does not exist: " + options.profilePath;
            return false;
        }
        
        // Verify we can resolve source SID
        SecurityId sourceSid = SecurityId::FromUsername(
            DomainDetector::GetUsernameWithoutDomain(options.sourceUsername),
            DomainDetector::GetDomainFromUsername(options.sourceUsername));
        
        if (!sourceSid.IsValid()) {
            errorMessage = L"Cannot resolve source user SID: " + options.sourceUsername;
            return false;
        }
        
        // Verify we can resolve target SID
        SecurityId targetSid = SecurityId::FromUsername(
            DomainDetector::GetUsernameWithoutDomain(options.targetUsername),
            DomainDetector::GetDomainFromUsername(options.targetUsername));
        
        if (!targetSid.IsValid()) {
            errorMessage = L"Cannot resolve target user SID: " + options.targetUsername;
            return false;
        }
        
        return true;
    }

} // namespace MigrationTool

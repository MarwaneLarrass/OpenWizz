// ============================================================================
// SidTranslation.cpp
// Security Identifier (SID) Translation Implementation
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#include "../include/SidTranslation.hpp"
#include "../include/ErrorHandling.hpp"
#include <sstream>
#include <fstream>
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
            return SecurityId(static_cast<PSID>(static_cast<void*>(sidBuffer.data())));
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
            auto* pUser = reinterpret_cast<TOKEN_USER*>(buffer.data()); // NOSONAR S3630 - Windows TOKEN_USER buffer pattern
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
            return SecurityId(static_cast<PSID>(static_cast<void*>(sidBuffer.data())));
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

        // RAII guard to ensure token is closed on all exit paths
        struct TokenGuard {
            HANDLE h;
            ~TokenGuard() { if (h) CloseHandle(h); }
        } tokenGuard{ hToken };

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
        (void)enablePrivilege(SE_BACKUP_NAME);
        (void)enablePrivilege(SE_RESTORE_NAME);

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
        const SidTranslationProgress& progress) {
        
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
        const SidTranslationProgress& progress) {
        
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
        if (m_context.translateOwner && pOwner &&
            EqualSid(pOwner, m_context.sourceSid.GetPSID())) {
            newOwner = m_context.targetSid.GetPSID();
            modified = true;
        }

        // Translate DACL
        if (m_context.translateDacl && pDacl &&
            TranslateAcl(pDacl, &newDacl)) {
            modified = true;
        }

        // Translate SACL
        if (m_context.translateSacl && pSacl &&
            TranslateAcl(pSacl, &newSacl)) {
            modified = true;
        }
        
        // Apply changes if any modifications were made
        if (modified) {
            SECURITY_INFORMATION setInfo = 0;
            if (newOwner) setInfo |= OWNER_SECURITY_INFORMATION;
            if (newDacl) setInfo |= DACL_SECURITY_INFORMATION;
            if (newSacl) setInfo |= SACL_SECURITY_INFORMATION;
            
            std::wstring mutablePath = filePath;
            result = SetNamedSecurityInfoW(
                mutablePath.data(),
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

    bool SidTranslator::TranslateAcl(PACL pAcl, PACL* ppNewAcl) const {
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
            if (GetAce(pAcl, i, reinterpret_cast<LPVOID*>(&pAce))) { // NOSONAR S3630 - GetAce API requires LPVOID*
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
            if (!GetAce(pAcl, i, reinterpret_cast<LPVOID*>(&pAce))) { // NOSONAR S3630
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

            BOOL aceAdded = FALSE;
            switch (aceType) {
                case ACCESS_ALLOWED_ACE_TYPE:
                    aceAdded = AddAccessAllowedAceEx(*ppNewAcl, ACL_REVISION,
                        pAce->Header.AceFlags, accessMask, sidToUse);
                    break;
                case ACCESS_DENIED_ACE_TYPE:
                    aceAdded = AddAccessDeniedAceEx(*ppNewAcl, ACL_REVISION,
                        pAce->Header.AceFlags, accessMask, sidToUse);
                    break;
                case SYSTEM_AUDIT_ACE_TYPE:
                    aceAdded = AddAuditAccessAceEx(*ppNewAcl, ACL_REVISION,
                        pAce->Header.AceFlags, accessMask, sidToUse, TRUE, TRUE);
                    break;
                default:
                    // For other ACE types, try to copy as-is
                    aceAdded = AddAce(*ppNewAcl, ACL_REVISION, MAXDWORD, pAce, 
                        pAce->Header.AceSize);
                    break;
            }

            if (!aceAdded) {
                // ACE translation failed - continue with remaining ACEs
                continue;
            }
        }

        return true;
    }

    SidTranslationResult SidTranslator::TranslateRegistryHive(
        const std::wstring& hivePath,
        const SidTranslationProgress& progress) {
        
        SidTranslationResult result;
        result.success = false;
        
        if (!m_initialized) {
            result.errorMessage = L"Translator not initialized";
            return result;
        }
        
        // Generate a unique key name for loading the hive
        std::wstring keyName = std::format(L"OpenWizzTempHive_{}",
            GetCurrentProcessId());
        
        // Load the hive
        LONG regResult = RegLoadKeyW(HKEY_USERS, keyName.c_str(), hivePath.c_str());
        if (regResult != ERROR_SUCCESS) {
            result.errorMessage = std::format(L"Failed to load registry hive: {}",
                regResult);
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
        LONG unloadResult = RegUnLoadKeyW(HKEY_USERS, keyName.c_str());
        if (unloadResult != ERROR_SUCCESS) {
            result.errorMessage = std::format(L"Warning: Failed to unload registry hive: {}",
                unloadResult);
        }

        result.success = !m_cancelled && result.registryKeysTranslated > 0;
        return result;
    }

    bool SidTranslator::TranslateRegistryKey(HKEY hKey, [[maybe_unused]] const std::wstring& subKey) {
        // Get security descriptor for the key
        DWORD sdSize = 0;
        RegGetKeySecurity(hKey, 
            OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
            nullptr, &sdSize);
        
        if (sdSize == 0) return false;
        
        std::vector<BYTE> sdBuffer(sdSize);
        auto* pSD = static_cast<PSECURITY_DESCRIPTOR>(static_cast<void*>(sdBuffer.data()));
        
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
        if (pOwner && m_context.translateOwner &&
            EqualSid(pOwner, m_context.sourceSid.GetPSID())) {
            newOwner = m_context.targetSid.GetPSID();
            modified = true;
        }

        // Translate DACL
        if (daclPresent && pDacl && m_context.translateDacl &&
            TranslateAcl(pDacl, &newDacl)) {
            modified = true;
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
        const SidTranslationProgress& progress) {
        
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
        static constexpr DWORD MAX_SUBKEY_LEN = 256;
        DWORD index = 0;
        std::wstring subKeyName(MAX_SUBKEY_LEN, L'\0');
        DWORD nameSize = MAX_SUBKEY_LEN;

        while (RegEnumKeyExW(hKey, index, subKeyName.data(), &nameSize,
               nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) {

            if (m_cancelled) break;
            subKeyName.resize(nameSize);

            HKEY hSubKey = nullptr;
            if (RegOpenKeyExW(hKey, subKeyName.c_str(), 0, KEY_ALL_ACCESS, &hSubKey) == ERROR_SUCCESS) {
                std::wstring subKeyPath = keyPath.empty() ?
                    subKeyName : keyPath + L"\\" + subKeyName;
                ProcessRegistryKeyRecursive(hSubKey, subKeyPath, result, progress);
                RegCloseKey(hSubKey);
            }

            index++;
            subKeyName.resize(MAX_SUBKEY_LEN);
            nameSize = MAX_SUBKEY_LEN;
        }
    }

    // =========================================================================
    // DomainDetector Implementation
    // =========================================================================

    DomainDetector::DomainInfo DomainDetector::GetCurrentDomainInfo() {
        DomainInfo info;
        
        // Get computer name
        std::wstring computerName(MAX_COMPUTERNAME_LENGTH + 1, L'\0');
        DWORD compSize = MAX_COMPUTERNAME_LENGTH + 1;
        if (GetComputerNameW(computerName.data(), &compSize)) {
            computerName.resize(compSize);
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

            std::wstring tenantId(256, L'\0');
            DWORD tenantSize = static_cast<DWORD>(tenantId.size() * sizeof(wchar_t));
            if (RegQueryValueExW(hKey, L"TenantId", nullptr, nullptr,
                reinterpret_cast<LPBYTE>(tenantId.data()), &tenantSize) == ERROR_SUCCESS) { // NOSONAR S3630
                tenantId.resize(tenantSize / sizeof(wchar_t));
                while (!tenantId.empty() && tenantId.back() == L'\0') tenantId.pop_back();
                info.isAzureAdJoined = true;
                info.azureTenantId = tenantId;
            }
            RegCloseKey(hKey);
        }
        
        return info;
    }

    bool DomainDetector::IsAzureAdAccount(const std::wstring& username) {
        // Azure AD accounts typically use email format or AzureAD\ prefix
        return username.contains(L"AzureAD\\") ||
               username.contains(L"@");
    }

    bool DomainDetector::IsDomainAccount(const std::wstring& username) {
        // Domain accounts have DOMAIN\username format
        size_t pos = username.find(L'\\');
        if (pos == std::wstring::npos) return false;
        
        std::wstring domain = username.substr(0, pos);
        
        // Check if it's not the local computer name
        std::wstring computerBuf(MAX_COMPUTERNAME_LENGTH + 1, L'\0');
        DWORD compSize = MAX_COMPUTERNAME_LENGTH + 1;
        if (GetComputerNameW(computerBuf.data(), &compSize)) {
            computerBuf.resize(compSize);
            return _wcsicmp(domain.c_str(), computerBuf.c_str()) != 0;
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
        const SidTranslationProgress& progress) {
        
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
                result.errorMessage = std::format(L"File system translation failed: {}",
                    result.fileResult.errorMessage);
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
        auto sourceSid = SecurityId::FromUsername(
            DomainDetector::GetUsernameWithoutDomain(options.sourceUsername),
            DomainDetector::GetDomainFromUsername(options.sourceUsername));
        
        if (!sourceSid.IsValid()) {
            errorMessage = L"Cannot resolve source user SID: " + options.sourceUsername;
            return false;
        }
        
        // Verify we can resolve target SID
        auto targetSid = SecurityId::FromUsername(
            DomainDetector::GetUsernameWithoutDomain(options.targetUsername),
            DomainDetector::GetDomainFromUsername(options.targetUsername));
        
        if (!targetSid.IsValid()) {
            errorMessage = L"Cannot resolve target user SID: " + options.targetUsername;
            return false;
        }
        
        return true;
    }

    // =========================================================================
    // SddlManifest Implementation
    // =========================================================================

    static std::wstring EscapeJsonStr(const std::wstring& str) {
        std::wstring result;
        result.reserve(str.size() + 10);
        for (wchar_t c : str) {
            switch (c) {
                case L'\\': result += L"\\\\"; break;
                case L'"': result += L"\\\""; break;
                case L'\n': result += L"\\n"; break;
                case L'\r': result += L"\\r"; break;
                case L'\t': result += L"\\t"; break;
                default: result += c; break;
            }
        }
        return result;
    }

    std::wstring SddlManifest::SerializeToJson() const {
        std::wstringstream ss;
        ss << L"{\n";
        ss << L"  \"magic\": " << magic << L",\n";
        ss << L"  \"version\": " << version << L",\n";
        ss << L"  \"creationTime\": " << creationTime << L",\n";
        ss << L"  \"sourceSid\": \"" << EscapeJsonStr(sourceSid) << L"\",\n";
        ss << L"  \"sourceUsername\": \"" << EscapeJsonStr(sourceUsername) << L"\",\n";
        ss << L"  \"sourceComputer\": \"" << EscapeJsonStr(sourceComputer) << L"\",\n";
        ss << L"  \"sourceDomain\": \"" << EscapeJsonStr(sourceDomain) << L"\",\n";
        ss << L"  \"entries\": [\n";

        for (size_t i = 0; i < entries.size(); i++) {
            const auto& e = entries[i];
            ss << L"    {\n";
            ss << L"      \"path\": \"" << EscapeJsonStr(e.relativePath) << L"\",\n";
            ss << L"      \"sddl\": \"" << EscapeJsonStr(e.sddlString) << L"\",\n";
            ss << L"      \"attributes\": " << e.attributes << L",\n";
            ss << L"      \"isDirectory\": " << (e.isDirectory ? L"true" : L"false") << L"\n";
            ss << L"    }";
            if (i < entries.size() - 1) ss << L",";
            ss << L"\n";
        }

        ss << L"  ]\n";
        ss << L"}\n";

        return ss.str();
    }

    bool SddlManifest::DeserializeFromJson(const std::wstring& json, SddlManifest& out) {
        // Simple JSON parser for our format
        out.entries.clear();
        
        auto findValue = [&json](const std::wstring& key) -> std::wstring {
            size_t pos = json.find(L"\"" + key + L"\"");
            if (pos == std::wstring::npos) return L"";
            pos = json.find(L':', pos);
            if (pos == std::wstring::npos) return L"";
            pos++;
            while (pos < json.size() && (json[pos] == L' ' || json[pos] == L'\t')) pos++;
            
            if (json[pos] == L'"') {
                pos++;
                size_t end = pos;
                while (end < json.size() && json[end] != L'"') {
                    if (json[end] == L'\\' && end + 1 < json.size()) end++;
                    end++;
                }
                return json.substr(pos, end - pos);
            } else {
                size_t end = json.find_first_of(L",\n}", pos);
                if (end == std::wstring::npos) return L"";
                std::wstring val = json.substr(pos, end - pos);
                // Trim whitespace
                while (!val.empty() && (val.back() == L' ' || val.back() == L'\t')) val.pop_back();
                return val;
            }
        };

        try {
            out.magic = static_cast<uint32_t>(std::stoul(findValue(L"magic")));
            out.version = static_cast<uint16_t>(std::stoul(findValue(L"version")));
            out.creationTime = std::stoull(findValue(L"creationTime"));
            out.sourceSid = findValue(L"sourceSid");
            out.sourceUsername = findValue(L"sourceUsername");
            out.sourceComputer = findValue(L"sourceComputer");
            out.sourceDomain = findValue(L"sourceDomain");
            
            if (out.magic != SddlManifest::MAGIC) return false;
            
            // Parse entries array
            size_t entriesPos = json.find(L"\"entries\"");
            if (entriesPos == std::wstring::npos) return true;
            
            size_t arrayStart = json.find(L'[', entriesPos);
            if (arrayStart == std::wstring::npos) return true;
            
            size_t pos = arrayStart + 1;
            while (pos < json.size()) {
                size_t objStart = json.find(L'{', pos);
                if (objStart == std::wstring::npos) break;
                
                size_t objEnd = json.find(L'}', objStart);
                if (objEnd == std::wstring::npos) break;
                
                std::wstring objStr = json.substr(objStart, objEnd - objStart + 1);
                
                SddlEntry entry;
                
                auto findInObj = [&objStr](const std::wstring& key) -> std::wstring {
                    size_t p = objStr.find(L"\"" + key + L"\"");
                    if (p == std::wstring::npos) return L"";
                    p = objStr.find(L':', p);
                    if (p == std::wstring::npos) return L"";
                    p++;
                    while (p < objStr.size() && (objStr[p] == L' ' || objStr[p] == L'\t')) p++;
                    
                    if (objStr[p] == L'"') {
                        p++;
                        size_t e = p;
                        while (e < objStr.size() && objStr[e] != L'"') {
                            if (objStr[e] == L'\\' && e + 1 < objStr.size()) e++;
                            e++;
                        }
                        return objStr.substr(p, e - p);
                    } else {
                        size_t e = objStr.find_first_of(L",\n}", p);
                        if (e == std::wstring::npos) return L"";
                        std::wstring val = objStr.substr(p, e - p);
                        while (!val.empty() && (val.back() == L' ' || val.back() == L'\t')) val.pop_back();
                        return val;
                    }
                };
                
                entry.relativePath = findInObj(L"path");
                entry.sddlString = findInObj(L"sddl");
                entry.attributes = static_cast<DWORD>(std::stoul(findInObj(L"attributes")));
                entry.isDirectory = findInObj(L"isDirectory") == L"true";
                
                out.entries.push_back(std::move(entry));
                pos = objEnd + 1;
            }
            
            return true;
        } catch (...) {
            return false;
        }
    }

    std::vector<uint8_t> SddlManifest::SerializeBinary() const {
        // For simplicity, use JSON for binary too with UTF-8 encoding
        std::wstring json = SerializeToJson();
        int len = WideCharToMultiByte(CP_UTF8, 0, json.c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::vector<uint8_t> result(len - 1);
        WideCharToMultiByte(CP_UTF8, 0, json.c_str(), -1, 
            reinterpret_cast<char*>(result.data()), len, nullptr, nullptr);
        return result;
    }

    bool SddlManifest::DeserializeBinary(const uint8_t* data, size_t size, SddlManifest& out) {
        int len = MultiByteToWideChar(CP_UTF8, 0, 
            reinterpret_cast<const char*>(data), static_cast<int>(size), nullptr, 0);
        std::wstring json(len, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, 
            reinterpret_cast<const char*>(data), static_cast<int>(size), &json[0], len);
        return DeserializeFromJson(json, out);
    }

    // =========================================================================
    // SddlPreserver Implementation
    // =========================================================================

    SddlPreserver::SddlPreserver() = default;
    SddlPreserver::~SddlPreserver() = default;

    std::wstring SddlPreserver::GetFileSddl(const std::wstring& filePath) {
        PSECURITY_DESCRIPTOR pSD = nullptr;
        
        DWORD result = GetNamedSecurityInfoW(
            filePath.c_str(),
            SE_FILE_OBJECT,
            OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION | 
            DACL_SECURITY_INFORMATION,
            nullptr, nullptr, nullptr, nullptr,
            &pSD);
        
        if (result != ERROR_SUCCESS || !pSD) {
            return L"";
        }
        
        LPWSTR sddlString = nullptr;
        BOOL converted = ConvertSecurityDescriptorToStringSecurityDescriptorW(
            pSD,
            SDDL_REVISION_1,
            OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION | 
            DACL_SECURITY_INFORMATION,
            &sddlString,
            nullptr);
        
        LocalFree(pSD);
        
        if (!converted || !sddlString) {
            return L"";
        }
        
        std::wstring result_str(sddlString);
        LocalFree(sddlString);
        return result_str;
    }

    bool SddlPreserver::SetFileSddl(const std::wstring& filePath, const std::wstring& sddl) {
        PSECURITY_DESCRIPTOR pSD = nullptr;
        
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            sddl.c_str(),
            SDDL_REVISION_1,
            &pSD,
            nullptr)) {
            return false;
        }
        
        // Extract components
        PSID pOwner = nullptr;
        PSID pGroup = nullptr;
        PACL pDacl = nullptr;
        BOOL ownerDefaulted, groupDefaulted, daclPresent, daclDefaulted;
        
        GetSecurityDescriptorOwner(pSD, &pOwner, &ownerDefaulted);
        GetSecurityDescriptorGroup(pSD, &pGroup, &groupDefaulted);
        GetSecurityDescriptorDacl(pSD, &daclPresent, &pDacl, &daclDefaulted);
        
        SECURITY_INFORMATION secInfo = 0;
        if (pOwner) secInfo |= OWNER_SECURITY_INFORMATION;
        if (pGroup) secInfo |= GROUP_SECURITY_INFORMATION;
        if (daclPresent) secInfo |= DACL_SECURITY_INFORMATION;
        
        std::wstring mutablePath = filePath;
        DWORD result = SetNamedSecurityInfoW(
            mutablePath.data(),
            SE_FILE_OBJECT,
            secInfo,
            pOwner,
            pGroup,
            pDacl,
            nullptr);
        
        LocalFree(pSD);
        return result == ERROR_SUCCESS;
    }

    std::wstring SddlPreserver::TranslateSddl(
        const std::wstring& sddl,
        const std::wstring& sourceSid,
        const std::wstring& targetSid) {
        
        if (sourceSid.empty() || targetSid.empty() || sddl.empty()) {
            return sddl;
        }
        
        // Simple string replacement of SID
        std::wstring result = sddl;
        size_t pos = 0;
        
        while ((pos = result.find(sourceSid, pos)) != std::wstring::npos) {
            result.replace(pos, sourceSid.length(), targetSid);
            pos += targetSid.length();
        }
        
        return result;
    }

    SddlOperationResult SddlPreserver::ExportSddl(
        const std::wstring& rootPath,
        SddlManifest& manifest,
        const std::wstring& sourceSid,
        const SidTranslationProgress& progress) {
        
        SddlOperationResult result;
        result.success = false;
        
        manifest = SddlManifest();
        manifest.sourceSid = sourceSid;
        
        // Get system info
        std::wstring computerName(MAX_COMPUTERNAME_LENGTH + 1, L'\0');
        DWORD compLen = MAX_COMPUTERNAME_LENGTH + 1;
        GetComputerNameW(computerName.data(), &compLen);
        computerName.resize(compLen);
        manifest.sourceComputer = computerName;
        
        FILETIME ft;
        GetSystemTimeAsFileTime(&ft);
        manifest.creationTime = (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
        
        // Enumerate files
        WIN32_FIND_DATAW findData;
        std::vector<std::pair<std::wstring, bool>> items; // path, isDirectory
        
        // Use a queue for non-recursive enumeration
        std::queue<std::wstring> directories;
        directories.push(rootPath);
        
        while (!directories.empty() && !m_cancelled) {
            std::wstring currentDir = directories.front();
            directories.pop();
            
            std::wstring searchPath = currentDir + L"\\*";
            HANDLE hFind = FindFirstFileExW(searchPath.c_str(), FindExInfoBasic, &findData,
                                            FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
            
            if (hFind == INVALID_HANDLE_VALUE) continue;
            
            do {
                if (m_cancelled) break;
                
                if (findData.cFileName[0] == L'.' && 
                    (findData.cFileName[1] == L'\0' || 
                     (findData.cFileName[1] == L'.' && findData.cFileName[2] == L'\0'))) {
                    continue;
                }
                
                std::wstring fullPath = currentDir + L"\\" + findData.cFileName;
                bool isDir = (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
                
                // Skip reparse points
                if (findData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
                
                items.emplace_back(fullPath, isDir);
                
                if (isDir) {
                    directories.push(fullPath);
                }
            } while (FindNextFileW(hFind, &findData));
            
            FindClose(hFind);
        }
        
        // Process items
        manifest.entries.reserve(items.size());
        
        for (size_t i = 0; i < items.size() && !m_cancelled; i++) {
            const auto& [fullPath, isDir] = items[i];
            
            if (progress) {
                int percent = static_cast<int>((i * 100) / items.size());
                std::wstring relativePath = fullPath.substr(rootPath.length() + 1);
                progress(percent, result.entriesProcessed, relativePath);
            }
            
            SddlEntry entry;
            entry.relativePath = fullPath.substr(rootPath.length() + 1);
            entry.isDirectory = isDir;
            
            // Get attributes
            entry.attributes = GetFileAttributesW(fullPath.c_str());
            
            // Get SDDL
            entry.sddlString = GetFileSddl(fullPath);
            
            if (!entry.sddlString.empty()) {
                manifest.entries.push_back(std::move(entry));
                result.entriesProcessed++;
            } else {
                result.entriesFailed++;
                result.failedPaths.push_back(fullPath);
            }
        }
        
        result.success = !m_cancelled && result.entriesFailed == 0;
        return result;
    }

    SddlOperationResult SddlPreserver::RestoreSddl(
        const std::wstring& rootPath,
        const SddlManifest& manifest,
        const SidMigrationContext& context,
        const SidTranslationProgress& progress) {
        
        SddlOperationResult result;
        result.success = false;
        
        std::wstring sourceSid = manifest.sourceSid;
        std::wstring targetSid = context.targetSid.ToString();
        
        for (size_t i = 0; i < manifest.entries.size() && !m_cancelled; i++) {
            const auto& entry = manifest.entries[i];
            
            if (progress) {
                int percent = static_cast<int>((i * 100) / manifest.entries.size());
                progress(percent, result.entriesProcessed, entry.relativePath);
            }
            
            std::wstring fullPath = rootPath + L"\\" + entry.relativePath;
            
            // Check if file exists
            if (GetFileAttributesW(fullPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
                result.entriesFailed++;
                result.failedPaths.push_back(fullPath);
                continue;
            }
            
            // Translate SDDL if needed
            std::wstring sddlToApply = entry.sddlString;
            if (context.useSddlMapping && !sourceSid.empty() && !targetSid.empty()) {
                sddlToApply = TranslateSddl(entry.sddlString, sourceSid, targetSid);
            }
            
            // Apply SDDL
            if (SetFileSddl(fullPath, sddlToApply)) {
                result.entriesProcessed++;
            } else {
                result.entriesFailed++;
                result.failedPaths.push_back(fullPath);
            }
        }
        
        result.success = !m_cancelled && result.entriesFailed == 0;
        return result;
    }

    bool SddlPreserver::SaveManifest(const SddlManifest& manifest, const std::wstring& filePath) const {
        try {
            std::wstring json = manifest.SerializeToJson();
            std::ofstream file(filePath, std::ios::binary);
            if (!file.is_open()) return false;
            
            // UTF-8 BOM
            file.put(static_cast<char>(0xEF));
            file.put(static_cast<char>(0xBB));
            file.put(static_cast<char>(0xBF));
            
            int len = WideCharToMultiByte(CP_UTF8, 0, json.c_str(), -1, nullptr, 0, nullptr, nullptr);
            std::string utf8(len - 1, '\0');
            WideCharToMultiByte(CP_UTF8, 0, json.c_str(), -1, &utf8[0], len, nullptr, nullptr);
            file.write(utf8.c_str(), utf8.size());
            
            return file.good();
        } catch (...) {
            return false;
        }
    }

    bool SddlPreserver::LoadManifest(const std::wstring& filePath, SddlManifest& manifest) const {
        try {
            std::ifstream file(filePath, std::ios::binary);
            if (!file.is_open()) return false;
            
            std::stringstream ss;
            ss << file.rdbuf();
            std::string utf8 = ss.str();
            
            // Skip BOM
            size_t start = 0;
            if (utf8.size() >= 3 && 
                static_cast<uint8_t>(utf8[0]) == 0xEF &&
                static_cast<uint8_t>(utf8[1]) == 0xBB &&
                static_cast<uint8_t>(utf8[2]) == 0xBF) {
                start = 3;
            }
            
            int len = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str() + start, -1, nullptr, 0);
            std::wstring json(len - 1, L'\0');
            MultiByteToWideChar(CP_UTF8, 0, utf8.c_str() + start, -1, &json[0], len);
            
            return SddlManifest::DeserializeFromJson(json, manifest);
        } catch (...) {
            return false;
        }
    }

    // =========================================================================
    // ProfileSidMigration SDDL Methods
    // =========================================================================

    SddlOperationResult ProfileSidMigration::ExportProfileSddl(
        const std::wstring& profilePath,
        const std::wstring& manifestPath,
        const std::wstring& username) {
        
        // Get user SID
        SecurityId userSid = SecurityId::FromUsername(
            DomainDetector::GetUsernameWithoutDomain(username),
            DomainDetector::GetDomainFromUsername(username));
        
        std::wstring sidString = userSid.IsValid() ? userSid.ToString() : L"";
        
        SddlPreserver preserver;
        SddlManifest manifest;
        manifest.sourceUsername = username;
        
        auto result = preserver.ExportSddl(profilePath, manifest, sidString, nullptr);
        
        if (result.success || result.entriesProcessed > 0) {
            preserver.SaveManifest(manifest, manifestPath);
        }
        
        return result;
    }

    SddlOperationResult ProfileSidMigration::RestoreProfileSddl(
        const std::wstring& profilePath,
        const std::wstring& manifestPath,
        const std::wstring& sourceUsername,
        const std::wstring& targetUsername) {
        
        SddlOperationResult result;
        
        SddlPreserver preserver;
        SddlManifest manifest;
        
        if (!preserver.LoadManifest(manifestPath, manifest)) {
            result.errorMessage = L"Failed to load SDDL manifest";
            return result;
        }
        
        // Create migration context
        SidMigrationContext context;
        context.sourceUsername = sourceUsername;
        context.targetUsername = targetUsername;
        context.sourceSid = SecurityId::FromUsername(
            DomainDetector::GetUsernameWithoutDomain(sourceUsername),
            DomainDetector::GetDomainFromUsername(sourceUsername));
        context.targetSid = SecurityId::FromUsername(
            DomainDetector::GetUsernameWithoutDomain(targetUsername),
            DomainDetector::GetDomainFromUsername(targetUsername));
        context.useSddlMapping = true;
        
        return preserver.RestoreSddl(profilePath, manifest, context, nullptr);
    }

} // namespace MigrationTool

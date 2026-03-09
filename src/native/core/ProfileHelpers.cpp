// ============================================================================
// ProfileHelpers.cpp - Profile Manager Helper Functions Implementation
// OpenWizz Profile Migration Tool
//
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
//
// Contains extracted helper functions for profile operations to reduce
// the complexity of ProfileManager.cpp
// ============================================================================

#include "../include/ProfileHelpers.hpp"
#include "../include/Logging.hpp"
#include "../include/VssHelper.hpp"
#include "../include/Common.hpp"
#include "../include/UserManifest.hpp"
#include "../include/ProfileManager.hpp"

#include <format>
#include <future>
#include <array>
#include <algorithm>
#include <tlhelp32.h>
#include <userenv.h>
#include <Wtsapi32.h>
#include <AclAPI.h>
#include <Sddl.h>
#include <Windows.h>
#include <lm.h>

#pragma comment(lib, "netapi32.lib")
#pragma comment(lib, "userenv.lib")
#pragma comment(lib, "Wtsapi32.lib")
#pragma comment(lib, "advapi32.lib")

namespace MigrationTool {

// ========================================================================
// Internal Helpers & RAII Wrappers (SonarQube optimizations)
// ========================================================================

namespace {
    // Constants (avoid magic numbers)
    constexpr DWORD LOGOFF_WAIT_MS = 2000;
    constexpr DWORD PROCESS_CLEANUP_WAIT_MS = 1000;
    constexpr DWORD PROFILE_CLEANUP_WAIT_MS = 3000;
    constexpr size_t USERNAME_BUFFER_SIZE = 256;
    constexpr size_t SID_BUFFER_SIZE = 256;

    /// <summary>
    /// Convert std::string to std::wstring efficiently
    /// </summary>
    inline std::wstring StringToWString(const std::string& str) {
        if (str.empty()) return L"";
        return std::wstring(str.begin(), str.end());
    }

    /// <summary>
    /// Convert exception message to wstring
    /// </summary>
    inline std::wstring ExceptionToWString(const std::exception& e) {
        return StringToWString(e.what());
    }

    /// <summary>
    /// RAII wrapper for Windows HANDLE
    /// </summary>
    class ScopedHandle {
    public:
        explicit ScopedHandle(HANDLE h = nullptr) noexcept : m_handle(h) {}
        ~ScopedHandle() noexcept { Close(); }

        ScopedHandle(const ScopedHandle&) = delete;
        ScopedHandle& operator=(const ScopedHandle&) = delete;

        ScopedHandle(ScopedHandle&& other) noexcept : m_handle(other.m_handle) {
            other.m_handle = nullptr;
        }

        ScopedHandle& operator=(ScopedHandle&& other) noexcept {
            if (this != &other) {
                Close();
                m_handle = other.m_handle;
                other.m_handle = nullptr;
            }
            return *this;
        }

        void Close() noexcept {
            if (m_handle && m_handle != INVALID_HANDLE_VALUE) {
                CloseHandle(m_handle);
                m_handle = nullptr;
            }
        }

        [[nodiscard]] HANDLE Get() const noexcept { return m_handle; }
        [[nodiscard]] HANDLE* GetAddress() noexcept { return &m_handle; }
        [[nodiscard]] bool IsValid() const noexcept { 
            return m_handle && m_handle != INVALID_HANDLE_VALUE; 
        }

        void Reset(HANDLE h = nullptr) noexcept {
            Close();
            m_handle = h;
        }

    private:
        HANDLE m_handle;
    };

    /// <summary>
    /// RAII wrapper for registry HKEY
    /// </summary>
    class ScopedRegistryKey {
    public:
        explicit ScopedRegistryKey(HKEY key = nullptr) noexcept : m_key(key) {}
        ~ScopedRegistryKey() noexcept { Close(); }

        ScopedRegistryKey(const ScopedRegistryKey&) = delete;
        ScopedRegistryKey& operator=(const ScopedRegistryKey&) = delete;

        ScopedRegistryKey(ScopedRegistryKey&& other) noexcept : m_key(other.m_key) {
            other.m_key = nullptr;
        }

        ScopedRegistryKey& operator=(ScopedRegistryKey&& other) noexcept {
            if (this != &other) {
                Close();
                m_key = other.m_key;
                other.m_key = nullptr;
            }
            return *this;
        }

        void Close() noexcept {
            if (m_key) {
                RegCloseKey(m_key);
                m_key = nullptr;
            }
        }

        [[nodiscard]] HKEY Get() const noexcept { return m_key; }
        [[nodiscard]] HKEY* GetAddress() noexcept { return &m_key; }
        [[nodiscard]] bool IsValid() const noexcept { return m_key != nullptr; }

    private:
        HKEY m_key;
    };

    /// <summary>
    /// Helper to get current user SID (reusable)
    /// </summary>
    std::unique_ptr<BYTE[]> GetCurrentUserSid(DWORD& sidSize) {
        ScopedHandle hToken;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, hToken.GetAddress())) {
            return nullptr;
        }

        sidSize = 0;
        GetTokenInformation(hToken.Get(), TokenUser, nullptr, 0, &sidSize);
            
        if (sidSize == 0) {
            return nullptr;
        }

        auto pTokenUser = std::make_unique<BYTE[]>(sidSize);
        if (!GetTokenInformation(hToken.Get(), TokenUser, pTokenUser.get(), sidSize, &sidSize)) {
            return nullptr;
        }

        return pTokenUser;
    }

    /// <summary>
    /// Helper to enable a specific privilege
    /// </summary>
    bool EnablePrivilege(LPCWSTR privilegeName) {
        ScopedHandle hToken;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, hToken.GetAddress())) {
            return false;
        }

        TOKEN_PRIVILEGES tp;
        LUID luid;
        if (!LookupPrivilegeValueW(nullptr, privilegeName, &luid)) {
            return false;
        }

        tp.PrivilegeCount = 1;
        tp.Privileges[0].Luid = luid;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
            
        return AdjustTokenPrivileges(hToken.Get(), FALSE, &tp, sizeof(TOKEN_PRIVILEGES), 
            nullptr, nullptr) != FALSE;
    }

    /// <summary>
    /// Convert string to lowercase in-place
    /// </summary>
    void ToLowerInPlace(std::wstring& str) {
        std::transform(str.begin(), str.end(), str.begin(), ::towlower);
    }

    /// <summary>
    /// Get current username efficiently
    /// </summary>
    std::wstring GetCurrentUserName() {
        std::array<wchar_t, USERNAME_BUFFER_SIZE> buffer{};
        DWORD size = static_cast<DWORD>(buffer.size());
            
        if (GetUserNameW(buffer.data(), &size)) {
            return std::wstring(buffer.data());
        }
            
        return L"";
    }

} // anonymous namespace

// ========================================================================
// Cleanup Helpers
// ========================================================================

    void SafeCleanup(const std::filesystem::path& path) noexcept {
        if (path.empty() || !std::filesystem::exists(path)) return;
        try {
            std::filesystem::remove_all(path);
        } catch (...) {
            OwLog::Warn(L"Failed to cleanup: " + path.wstring(), L"ProfileHelpers");
        }
    }

    bool IsPathSafe(std::wstring_view path) {
        return path.find(L"..") == std::wstring_view::npos && path.length() <= MAX_PATH;
    }

    // ========================================================================
    // User Account Helpers
    // ========================================================================

    bool CheckUserExistsNetApi(const std::wstring& username) {
        if (username.empty()) return false;
        
        USER_INFO_0* pUserInfo = nullptr;
        NET_API_STATUS status = NetUserGetInfo(
            nullptr,
            username.c_str(),
            0,
            static_cast<LPBYTE*>(static_cast<void*>(&pUserInfo))
        );
        
        if (pUserInfo) {
            NetApiBufferFree(pUserInfo);
        }
        
        return (status == NERR_Success);
    }

    std::wstring GetNetApiErrorMessage(unsigned long status) {
        switch (status) {
            case NERR_Success: return L"Success";
            case ERROR_ACCESS_DENIED: return L"Access denied - Administrator privileges required";
            case NERR_UserExists: return L"User already exists";
            case NERR_BadUsername: return L"Invalid username format";
            case NERR_PasswordTooShort: return L"Password does not meet complexity requirements";
            case NERR_InvalidComputer: return L"Invalid computer name";
            case NERR_NotPrimary: return L"Operation requires primary domain controller";
            case NERR_UserNotFound: return L"User not found";
            case NERR_GroupNotFound: return L"Group not found";
            default: return std::format(L"Unknown error (code: {})", status);
        }
    }

    // ========================================================================
    // File Copy Helpers
    // ========================================================================

    void CopyNtuserDat(const std::wstring& sourcePath, const std::filesystem::path& destPath, VssHelper* vss) {
        std::wstring actualSource = sourcePath;
        
        if (vss && vss->IsSnapshotActive()) {
            actualSource = vss->ConvertToSnapshotPath(sourcePath);
            OwLog::Debug(L"Using VSS snapshot for NTUSER.DAT: " + actualSource, L"ProfileHelpers");
        }
        
        try {
            auto destDir = destPath.parent_path();
            std::filesystem::create_directories(destDir);
            
            std::filesystem::copy_file(actualSource, destPath, 
                std::filesystem::copy_options::overwrite_existing);
            
            OwLog::Success(L"NTUSER.DAT copied successfully", L"ProfileHelpers");
        }
        catch (const std::filesystem::filesystem_error& e) {
            OwLog::Warn(L"Failed to copy NTUSER.DAT: " + ExceptionToWString(e), 
                L"ProfileHelpers");
        }
    }

    void RestoreNtuserDat(const std::wstring& extractDir, const std::wstring& profilePath) {
        std::filesystem::path ntuserSrc = std::filesystem::path(extractDir) / L"Registry" / L"NTUSER.DAT";
        std::filesystem::path ntuserDst = std::filesystem::path(profilePath) / L"NTUSER.DAT";
        
        if (std::filesystem::exists(ntuserSrc)) {
            OwLog::Info(L"Restoring NTUSER.DAT...", L"Import");
            try {
                std::filesystem::copy_file(ntuserSrc, ntuserDst,
                    std::filesystem::copy_options::overwrite_existing);
                OwLog::Success(L"NTUSER.DAT restored successfully", L"Import");
            }
            catch (const std::filesystem::filesystem_error& e) {
                OwLog::Warn(L"Failed to restore NTUSER.DAT: " + ExceptionToWString(e), L"Import");
                OwLog::Info(L"User may need to reconfigure Windows settings on first login", L"Import");
            }
        } else {
            OwLog::Warn(L"NTUSER.DAT not found in archive (expected at: " + ntuserSrc.wstring() + L")", L"Import");
        }
    }

    // ========================================================================
    // NTUSER.DAT SID Translation Implementation
    // Fixes the "Transwiz Gap" - internal registry ACLs still pointing to source SID
    // ========================================================================

    namespace {
        /// <summary>
        /// Enable a specific privilege in the current process token
        /// </summary>
        bool EnablePrivilegeLocal(const wchar_t* privilegeName) {
            HANDLE hToken = nullptr;
            if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
                return false;
            }

            LUID luid{};
            if (!LookupPrivilegeValueW(nullptr, privilegeName, &luid)) {
                CloseHandle(hToken);
                return false;
            }

            TOKEN_PRIVILEGES tp{};
            tp.PrivilegeCount = 1;
            tp.Privileges[0].Luid = luid;
            tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

            bool result = AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), nullptr, nullptr) != FALSE;
            CloseHandle(hToken);
            return result && GetLastError() != ERROR_NOT_ALL_ASSIGNED;
        }

        /// <summary>
        /// Enable required privileges for registry hive operations
        /// </summary>
        void EnableHivePrivileges() {
            EnablePrivilegeLocal(SE_RESTORE_NAME);
            EnablePrivilegeLocal(SE_BACKUP_NAME);
            EnablePrivilegeLocal(SE_TAKE_OWNERSHIP_NAME);
            EnablePrivilegeLocal(SE_SECURITY_NAME);
        }

        /// <summary>
        /// Compare two SIDs for equality
        /// </summary>
        bool SidsEqualLocal(PSID sid1, PSID sid2) {
            if (!sid1 || !sid2) return false;
            return EqualSid(sid1, sid2) != FALSE;
        }

        /// <summary>
        /// Translate SIDs in an ACL from source to target
        /// Returns new ACL (caller must LocalFree) or nullptr if no changes needed
        /// </summary>
        PACL TranslateAclSidsLocal(PACL sourceAcl, PSID sourceSid, PSID targetSid) {
            if (!sourceAcl || !sourceSid || !targetSid) return nullptr;
            
            ACL_SIZE_INFORMATION aclSizeInfo{};
            if (!GetAclInformation(sourceAcl, &aclSizeInfo, sizeof(aclSizeInfo), AclSizeInformation)) {
                return nullptr;
            }
            
            bool needsTranslation = false;
            
            // First pass: check if any ACE contains the source SID
            for (DWORD i = 0; i < aclSizeInfo.AceCount; ++i) {
                LPVOID ace = nullptr;
                if (!GetAce(sourceAcl, i, &ace)) continue;
                
                auto* aceHeader = static_cast<PACE_HEADER>(ace);
                PSID aceSid = nullptr;
                
                switch (aceHeader->AceType) {
                    case ACCESS_ALLOWED_ACE_TYPE:
                        aceSid = &(static_cast<PACCESS_ALLOWED_ACE>(ace)->SidStart);
                        break;
                    case ACCESS_DENIED_ACE_TYPE:
                        aceSid = &(static_cast<PACCESS_DENIED_ACE>(ace)->SidStart);
                        break;
                    default:
                        continue;
                }
                
                if (aceSid && SidsEqualLocal(aceSid, sourceSid)) {
                    needsTranslation = true;
                    break;
                }
            }
            
            if (!needsTranslation) return nullptr;
            
            // Calculate new ACL size
            DWORD sourceSidLen = GetLengthSid(sourceSid);
            DWORD targetSidLen = GetLengthSid(targetSid);
            LONG sizeDelta = static_cast<LONG>(targetSidLen) - static_cast<LONG>(sourceSidLen);
            
            DWORD sidReplacements = 0;
            for (DWORD i = 0; i < aclSizeInfo.AceCount; ++i) {
                LPVOID ace = nullptr;
                if (!GetAce(sourceAcl, i, &ace)) continue;
                
                auto* aceHeader = static_cast<PACE_HEADER>(ace);
                PSID aceSid = nullptr;
                
                if (aceHeader->AceType == ACCESS_ALLOWED_ACE_TYPE) {
                    aceSid = &(static_cast<PACCESS_ALLOWED_ACE>(ace)->SidStart);
                } else if (aceHeader->AceType == ACCESS_DENIED_ACE_TYPE) {
                    aceSid = &(static_cast<PACCESS_DENIED_ACE>(ace)->SidStart);
                }
                
                if (aceSid && SidsEqualLocal(aceSid, sourceSid)) {
                    ++sidReplacements;
                }
            }
            
            // Allocate new ACL
            DWORD newAclSize = aclSizeInfo.AclBytesInUse + (sizeDelta * static_cast<LONG>(sidReplacements));
            if (newAclSize < sizeof(ACL)) newAclSize = sizeof(ACL) + 256;
            
            auto* newAcl = static_cast<PACL>(LocalAlloc(LPTR, newAclSize));
            if (!newAcl) return nullptr;
            
            if (!InitializeAcl(newAcl, newAclSize, ACL_REVISION)) {
                LocalFree(newAcl);
                return nullptr;
            }
            
            // Copy ACEs with SID translation
            for (DWORD i = 0; i < aclSizeInfo.AceCount; ++i) {
                LPVOID ace = nullptr;
                if (!GetAce(sourceAcl, i, &ace)) continue;
                
                auto* aceHeader = static_cast<PACE_HEADER>(ace);
                PSID aceSid = nullptr;
                ACCESS_MASK accessMask = 0;
                
                if (aceHeader->AceType == ACCESS_ALLOWED_ACE_TYPE) {
                    auto* allowedAce = static_cast<PACCESS_ALLOWED_ACE>(ace);
                    aceSid = &allowedAce->SidStart;
                    accessMask = allowedAce->Mask;
                } else if (aceHeader->AceType == ACCESS_DENIED_ACE_TYPE) {
                    auto* deniedAce = static_cast<PACCESS_DENIED_ACE>(ace);
                    aceSid = &deniedAce->SidStart;
                    accessMask = deniedAce->Mask;
                } else {
                    AddAce(newAcl, ACL_REVISION, MAXDWORD, ace, aceHeader->AceSize);
                    continue;
                }
                
                PSID sidToUse = SidsEqualLocal(aceSid, sourceSid) ? targetSid : aceSid;
                
                if (aceHeader->AceType == ACCESS_ALLOWED_ACE_TYPE) {
                    AddAccessAllowedAceEx(newAcl, ACL_REVISION, aceHeader->AceFlags, accessMask, sidToUse);
                } else {
                    AddAccessDeniedAceEx(newAcl, ACL_REVISION, aceHeader->AceFlags, accessMask, sidToUse);
                }
            }
            
            return newAcl;
        }

        /// <summary>
        /// Recursively translate SIDs in registry key security descriptors
        /// </summary>
        void TranslateRegistryKeySecurityRecursiveLocal(
            HKEY hKey,
            PSID sourceSid,
            PSID targetSid,
            int32_t* keysProcessed,
            int32_t* keysTranslated)
        {
            if (!hKey || !sourceSid || !targetSid) return;
            
            // Get current security descriptor
            DWORD sdSize = 0;
            LONG result = RegGetKeySecurity(hKey, 
                OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
                nullptr, &sdSize);
            
            if (result == ERROR_INSUFFICIENT_BUFFER && sdSize > 0) {
                auto sdBuffer = std::make_unique<BYTE[]>(sdSize);
                auto* pSD = reinterpret_cast<PSECURITY_DESCRIPTOR>(sdBuffer.get());
                
                result = RegGetKeySecurity(hKey,
                    OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
                    pSD, &sdSize);
                
                if (result == ERROR_SUCCESS) {
                    if (keysProcessed) ++(*keysProcessed);
                    
                    // Check/translate owner
                    PSID owner = nullptr;
                    BOOL ownerDefaulted = FALSE;
                    bool ownerChanged = false;
                    
                    if (GetSecurityDescriptorOwner(pSD, &owner, &ownerDefaulted) && owner) {
                        if (SidsEqualLocal(owner, sourceSid)) {
                            ownerChanged = true;
                        }
                    }
                    
                    // Check/translate DACL
                    PACL dacl = nullptr;
                    BOOL daclPresent = FALSE;
                    BOOL daclDefaulted = FALSE;
                    PACL newDacl = nullptr;
                    
                    if (GetSecurityDescriptorDacl(pSD, &daclPresent, &dacl, &daclDefaulted) && 
                        daclPresent && dacl) {
                        newDacl = TranslateAclSidsLocal(dacl, sourceSid, targetSid);
                    }
                    
                    // Apply changes if needed
                    if (ownerChanged || newDacl) {
                        SECURITY_INFORMATION si = 0;
                        
                        if (ownerChanged) si |= OWNER_SECURITY_INFORMATION;
                        if (newDacl) si |= DACL_SECURITY_INFORMATION;
                        
                        SECURITY_DESCRIPTOR newSD{};
                        InitializeSecurityDescriptor(&newSD, SECURITY_DESCRIPTOR_REVISION);
                        
                        if (ownerChanged) {
                            SetSecurityDescriptorOwner(&newSD, targetSid, FALSE);
                        } else if (owner) {
                            SetSecurityDescriptorOwner(&newSD, owner, ownerDefaulted);
                        }
                        
                        if (newDacl) {
                            SetSecurityDescriptorDacl(&newSD, TRUE, newDacl, FALSE);
                        } else if (daclPresent && dacl) {
                            SetSecurityDescriptorDacl(&newSD, daclPresent, dacl, daclDefaulted);
                        }
                        
                        result = RegSetKeySecurity(hKey, si, &newSD);
                        
                        if (result == ERROR_SUCCESS && keysTranslated) {
                            ++(*keysTranslated);
                        }
                        
                        if (newDacl) {
                            LocalFree(newDacl);
                        }
                    }
                }
            }
            
            // Enumerate and process subkeys
            DWORD subKeyIndex = 0;
            std::array<wchar_t, 256> subKeyName{};
            
            while (true) {
                DWORD nameLen = static_cast<DWORD>(subKeyName.size());
                result = RegEnumKeyExW(hKey, subKeyIndex, subKeyName.data(), 
                    &nameLen, nullptr, nullptr, nullptr, nullptr);
                
                if (result != ERROR_SUCCESS) break;
                
                HKEY hSubKey = nullptr;
                result = RegOpenKeyExW(hKey, subKeyName.data(), 0,
                    KEY_READ | KEY_WRITE | READ_CONTROL | WRITE_OWNER | WRITE_DAC,
                    &hSubKey);
                
                if (result == ERROR_SUCCESS) {
                    TranslateRegistryKeySecurityRecursiveLocal(hSubKey, sourceSid, targetSid,
                        keysProcessed, keysTranslated);
                    RegCloseKey(hSubKey);
                }
                
                ++subKeyIndex;
            }
        }
    } // anonymous namespace

    bool TranslateNtuserDatSids(
        const std::wstring& profilePath,
        const std::wstring& sourceSid,
        const std::wstring& targetSid)
    {
        // Validate inputs
        if (profilePath.empty() || sourceSid.empty() || targetSid.empty()) {
            OwLog::Warn(L"TranslateNtuserDatSids: Invalid parameters", L"Import");
            return false;
        }

        // Skip if source and target are the same (no translation needed)
        if (sourceSid == targetSid) {
            OwLog::Info(L"TranslateNtuserDatSids: Source and target SIDs are identical, skipping", L"Import");
            return true;
        }

        // Build path to NTUSER.DAT
        std::filesystem::path ntuserPath = std::filesystem::path(profilePath) / L"NTUSER.DAT";
        
        if (!std::filesystem::exists(ntuserPath)) {
            OwLog::Warn(L"TranslateNtuserDatSids: NTUSER.DAT not found at " + ntuserPath.wstring(), L"Import");
            return false;
        }

        OwLog::Info(std::format(L"Translating NTUSER.DAT internal SIDs: {} -> {}", sourceSid, targetSid), L"Import");
        OwLog::Info(L"This fixes the 'Accès refusé' (Access Denied) GPSVC error", L"Import");

        // Enable required privileges
        EnableHivePrivileges();

        // Convert SID strings to PSID
        PSID pSourceSid = nullptr;
        PSID pTargetSid = nullptr;
        
        if (!ConvertStringSidToSidW(sourceSid.c_str(), &pSourceSid)) {
            OwLog::Warn(std::format(L"TranslateNtuserDatSids: Invalid source SID: {}", sourceSid), L"Import");
            return false;
        }
        
        if (!ConvertStringSidToSidW(targetSid.c_str(), &pTargetSid)) {
            LocalFree(pSourceSid);
            OwLog::Warn(std::format(L"TranslateNtuserDatSids: Invalid target SID: {}", targetSid), L"Import");
            return false;
        }

        // Generate unique key name for loading hive
        DWORD tickCount = GetTickCount();
        std::wstring tempKeyName = std::format(L"OpenWizz_Temp_{}", tickCount);

        DWORD originalAttrs = GetFileAttributesW(ntuserPath.c_str());
        if (originalAttrs != INVALID_FILE_ATTRIBUTES && 
            (originalAttrs & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0) {
            DWORD newAttrs = originalAttrs & ~(FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM);
            if (newAttrs == 0) newAttrs = FILE_ATTRIBUTE_NORMAL;
            SetFileAttributesW(ntuserPath.c_str(), newAttrs);
        }

        // Load the hive
        LONG loadResult = RegLoadKeyW(HKEY_USERS, tempKeyName.c_str(), ntuserPath.c_str());
        
        if (loadResult != ERROR_SUCCESS) {
            // Restore attributes
            if (originalAttrs != INVALID_FILE_ATTRIBUTES) {
                SetFileAttributesW(ntuserPath.c_str(), originalAttrs);
            }
            LocalFree(pSourceSid);
            LocalFree(pTargetSid);
            
            OwLog::Warn(std::format(L"TranslateNtuserDatSids: RegLoadKey failed with error {} - hive may be in use", loadResult), L"Import");
            return false;
        }

        OwLog::Info(L"NTUSER.DAT hive loaded successfully", L"Import");

        // Open the loaded hive root
        HKEY hLoadedHive = nullptr;
        LONG openResult = RegOpenKeyExW(HKEY_USERS, tempKeyName.c_str(), 0,
            KEY_READ | KEY_WRITE | READ_CONTROL | WRITE_OWNER | WRITE_DAC,
            &hLoadedHive);

        int32_t keysProcessed = 0;
        int32_t keysTranslated = 0;

        if (openResult == ERROR_SUCCESS && hLoadedHive) {
            // Perform recursive SID translation
            TranslateRegistryKeySecurityRecursiveLocal(
                hLoadedHive,
                pSourceSid,
                pTargetSid,
                &keysProcessed,
                &keysTranslated);
            
            RegCloseKey(hLoadedHive);
        }

        // Unload the hive (saves changes)
        LONG unloadResult = RegUnLoadKeyW(HKEY_USERS, tempKeyName.c_str());

        // Restore original attributes
        if (originalAttrs != INVALID_FILE_ATTRIBUTES) {
            SetFileAttributesW(ntuserPath.c_str(), originalAttrs);
        }

        // Cleanup
        LocalFree(pSourceSid);
        LocalFree(pTargetSid);

        if (unloadResult != ERROR_SUCCESS) {
            OwLog::Warn(std::format(L"TranslateNtuserDatSids: RegUnLoadKey failed with error {}", unloadResult), L"Import");
            return false;
        }

        OwLog::Success(std::format(L"NTUSER.DAT SID translation: {} keys processed, {} translated", 
            keysProcessed, keysTranslated), L"Import");
        
        return true;
    }

    // ========================================================================
    // Folder Restoration Helpers
    // ========================================================================

    RestoreFolderResult RestoreFolder(
        const std::filesystem::path& folderName,
        const std::filesystem::path& filesDir,
        const std::filesystem::path& profilePath,
        bool overwriteExisting)
    {
        RestoreFolderResult result;

        try {
            std::filesystem::path srcPath = filesDir / folderName;
            std::filesystem::path destFolder = profilePath / folderName;

            std::filesystem::create_directories(destFolder);

            // Copy files individually so one failure does not abort the
            // entire folder.  Imported files should normally overwrite
            // Windows defaults, so overwrite_existing is the recommended
            // default (callers pass true).
            auto copyFlag = overwriteExisting
                ? std::filesystem::copy_options::overwrite_existing
                : std::filesystem::copy_options::skip_existing;

            for (const auto& entry :
                     std::filesystem::recursive_directory_iterator(
                         srcPath, std::filesystem::directory_options::skip_permission_denied))
            {
                try {
                    auto relativePath = std::filesystem::relative(entry.path(), srcPath);
                    auto destPath = destFolder / relativePath;

                    if (entry.is_directory()) {
                        std::filesystem::create_directories(destPath);
                    } else if (entry.is_regular_file()) {
                        // Ensure parent directory exists
                        std::filesystem::create_directories(destPath.parent_path());
                        std::filesystem::copy_file(entry.path(), destPath, copyFlag);
                        ++result.filesRestored;
                        result.bytesRestored += entry.file_size();
                    }
                }
                catch (const std::filesystem::filesystem_error& ex) {
                    ++result.filesFailed;
                    OwLog::Warn(std::format(L"{}: per-file error - {}",
                        folderName.wstring(), ExceptionToWString(ex)), L"Import");
                }
            }

            OwLog::Success(std::format(L"Restored: {} ({} files, {} failed)", 
                folderName.wstring(), result.filesRestored, result.filesFailed), L"Import");
        }
        catch (const std::filesystem::filesystem_error& ex) {
            result.success = false;
            OwLog::Warn(std::format(L"Failed: {} - {}", 
                folderName.wstring(), ExceptionToWString(ex)), L"Import");
        }

        return result;
    }

    RestoreStats RestoreFoldersParallel(
        const std::vector<std::wstring>& folders,
        const std::filesystem::path& filesDir,
        const std::filesystem::path& profilePath,
        bool overwriteExisting,
        int totalFolders,
        const ProgressCallback& progressCallback,
        ImportResult& importResult)
    {
        OwLog::Info(std::format(L"Parallel restore: {} folders", totalFolders), L"Import");
        
        std::vector<std::future<RestoreFolderResult>> futures;
        std::mutex progressMutex;
        std::atomic<int> completedFolders{0};
        
        for (const auto& folderName : folders) {
            futures.push_back(std::async(std::launch::async, 
                [&filesDir, &profilePath, overwriteExisting, &progressMutex, &completedFolders, totalFolders, &progressCallback, folderName]() {
                auto result = RestoreFolder(folderName, filesDir.wstring(), profilePath.wstring(), overwriteExisting);
                
                const int completed = completedFolders.fetch_add(1, std::memory_order_relaxed) + 1;
                const auto progressPercent = 30 + (completed * 30 / totalFolders);
                
                {
                    std::lock_guard lock(progressMutex);
                    if (progressCallback) {
                        progressCallback(std::format(L"Restored {}...", folderName), progressPercent);
                    }
                }
                
                return result;
            }));
        }
        
        RestoreStats stats;
        for (auto& future : futures) {
            try {
                auto folderResult = future.get();
                stats.filesRestored += folderResult.filesRestored;
                stats.bytesRestored += folderResult.bytesRestored;
                stats.filesFailed += folderResult.filesFailed;
                
                if (!folderResult.success) {
                    importResult.failedFiles.emplace_back(L"<folder>");
                }
            }
            catch (const std::filesystem::filesystem_error& ex) {
                OwLog::Error(std::format(L"Parallel restore filesystem error: {}", 
                    ExceptionToWString(ex)), L"Import");
                stats.filesFailed++;
            }
            catch (const std::system_error& ex) {
                OwLog::Error(std::format(L"Parallel restore system error: {}", 
                    ExceptionToWString(ex)), L"Import");
                stats.filesFailed++;
            }
        }
        
        return stats;
    }

    RestoreStats RestoreFoldersSequential(
        const std::vector<std::wstring>& folders,
        const std::filesystem::path& filesDir,
        const std::filesystem::path& profilePath,
        bool overwriteExisting,
        int totalFolders,
        const ProgressCallback& progressCallback,
        ImportResult& importResult)
    {
        if (totalFolders > 8) {
            OwLog::Info(std::format(L"Sequential restore: {} folders (too many for parallel)", totalFolders), L"Import");
        }
        
        RestoreStats stats;
        int currentFolder = 0;
        
        for (const auto& folderName : folders) {
            currentFolder++;
            const auto progressPercent = 30 + (currentFolder * 30 / std::max(totalFolders, 1));
            
            if (progressCallback) {
                progressCallback(std::format(L"Restoring {}...", folderName), progressPercent);
            }

            auto folderResult = RestoreFolder(folderName, filesDir.wstring(), profilePath.wstring(), overwriteExisting);
            
            stats.filesRestored += folderResult.filesRestored;
            stats.bytesRestored += folderResult.bytesRestored;
            stats.filesFailed += folderResult.filesFailed;
            
            if (!folderResult.success) {
                importResult.failedFiles.push_back(folderName);
            }
        }
        
        return stats;
    }

    // ========================================================================
    // User Deletion Helpers (Phase 1-3)
    // ========================================================================

    namespace {
        /// <summary>
        /// Helper: Check for active user sessions
        /// </summary>
        void CheckUserSessions(const std::wstring& username, UserTraceInfo& traces) {
            PWTS_SESSION_INFOW pSessionInfo = nullptr;
            DWORD sessionCount = 0;
            
            if (!WTSEnumerateSessionsW(WTS_CURRENT_SERVER_HANDLE, 0, 1, &pSessionInfo, &sessionCount)) {
                return;
            }

            for (DWORD i = 0; i < sessionCount; i++) {
                if (pSessionInfo[i].State != WTSActive && pSessionInfo[i].State != WTSDisconnected) {
                    continue;
                }

                LPWSTR pUserName = nullptr;
                DWORD bytesReturned = 0;
                
                if (!WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, 
                    pSessionInfo[i].SessionId, WTSUserName, &pUserName, &bytesReturned)) {
                    continue;
                }
                
                if (pUserName && _wcsicmp(pUserName, username.c_str()) == 0) {
                    traces.isConnected = true;
                    traces.sessionId = pSessionInfo[i].SessionId;
                    OwLog::Warn(std::format(L"? User has active session (ID: {})", 
                        traces.sessionId), L"CheckUserSessions");
                }
                
                if (pUserName) {
                    WTSFreeMemory(pUserName);
                }
            }
            
            WTSFreeMemory(pSessionInfo);
        }

        /// <summary>
        /// Helper: Scan for user processes
        /// </summary>
        void ScanUserProcesses(const std::wstring& username, UserTraceInfo& traces) {
            ScopedHandle hSnapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
            if (!hSnapshot.IsValid()) {
                return;
            }

            PROCESSENTRY32W pe32;
            pe32.dwSize = sizeof(PROCESSENTRY32W);
            
            if (!Process32FirstW(hSnapshot.Get(), &pe32)) {
                return;
            }

            do {
                ScopedHandle hProcess(OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pe32.th32ProcessID));
                if (!hProcess.IsValid()) {
                    continue;
                }

                ScopedHandle hToken;
                if (!OpenProcessToken(hProcess.Get(), TOKEN_QUERY, hToken.GetAddress())) {
                    continue;
                }

                DWORD dwSize = 0;
                GetTokenInformation(hToken.Get(), TokenUser, nullptr, 0, &dwSize);
                
                if (dwSize == 0) {
                    continue;
                }

                auto pTokenUser = std::make_unique<BYTE[]>(dwSize);
                if (!GetTokenInformation(hToken.Get(), TokenUser, pTokenUser.get(), dwSize, &dwSize)) {
                    continue;
                }

                auto* pUser = reinterpret_cast<PTOKEN_USER>(pTokenUser.get());
                
                std::array<wchar_t, USERNAME_BUFFER_SIZE> userName{};
                std::array<wchar_t, USERNAME_BUFFER_SIZE> domainName{};
                DWORD userNameSize = static_cast<DWORD>(userName.size());
                DWORD domainNameSize = static_cast<DWORD>(domainName.size());
                SID_NAME_USE sidType;
                
                if (LookupAccountSidW(nullptr, pUser->User.Sid, userName.data(), &userNameSize,
                    domainName.data(), &domainNameSize, &sidType)) {
                    
                    if (_wcsicmp(userName.data(), username.c_str()) == 0) {
                        traces.processIds.push_back(pe32.th32ProcessID);
                    }
                }
            } while (Process32NextW(hSnapshot.Get(), &pe32));

            if (!traces.processIds.empty()) {
                OwLog::Warn(std::format(L"? User has {} running process(es)", 
                    traces.processIds.size()), L"ScanUserProcesses");
            }
        }
    }

    /// <summary>
    /// Phase 2: Checks if account is protected (System, Administrator, Default, etc.)
    /// </summary>
    bool IsProtectedAccount(const std::wstring& username) {
        if (username.empty()) return true;

        // Convert to lowercase for comparison
        std::wstring lowerUsername = username;
        ToLowerInPlace(lowerUsername);

        // Protected system accounts
        static const std::vector<std::wstring> protectedAccounts = {
            L"system",
            L"local service",
            L"network service",
            L"public",
            L"default",
            L"default user",
            L"all users",
            L"administrator",
            L"defaultaccount",
            L"guest",
            L"wdagutilityaccount"  // Windows Defender Application Guard
        };

        // Check against protected accounts
        if (std::any_of(protectedAccounts.begin(), protectedAccounts.end(),
            [&lowerUsername](const std::wstring& protected_acc) {
                return lowerUsername == protected_acc;
            })) {
            return true;
        }

        // Check if it's the current user
        std::wstring currentUser = GetCurrentUserName();
        if (!currentUser.empty()) {
            ToLowerInPlace(currentUser);
            if (lowerUsername == currentUser) {
                return true;  // Can't delete yourself
            }
        }

        return false;
    }

    /// <summary>
    /// Phase 1: Scans C:\Users for all folders matching username (including .SUFFIX)
    /// </summary>
    std::vector<std::wstring> ScanUsersFolders(const std::wstring& username) {
        std::vector<std::wstring> foundFolders;
        std::filesystem::path usersDir = L"C:\\Users";

        if (!std::filesystem::exists(usersDir)) {
            OwLog::Error(L"C:\\Users directory not found", L"ScanUsersFolders");
            return foundFolders;
        }

        try {
            for (const auto& entry : std::filesystem::directory_iterator(usersDir)) {
                if (!entry.is_directory()) continue;

                std::wstring folderName = entry.path().filename().wstring();
                
                // Check if folder name matches username exactly or starts with username followed by dot
                if (_wcsicmp(folderName.c_str(), username.c_str()) == 0 ||
                    (folderName.length() > username.length() && 
                     _wcsnicmp(folderName.c_str(), username.c_str(), username.length()) == 0 &&
                     folderName[username.length()] == L'.')) {
                    
                    foundFolders.push_back(entry.path().wstring());
                    OwLog::Debug(L"Found folder: " + entry.path().wstring(), L"ScanUsersFolders");
                }
            }
        }
        catch (const std::filesystem::filesystem_error& e) {
            OwLog::Error(L"Filesystem error scanning Users folder: " + ExceptionToWString(e), 
                L"ScanUsersFolders");
        }

        return foundFolders;
    }

    /// <summary>
    /// Phase 1: Scans ProfileList registry for all SIDs matching username
    /// </summary>
    std::vector<std::wstring> ScanProfileListRegistry(const std::wstring& username) {
        std::vector<std::wstring> foundSids;

        ScopedRegistryKey hProfileList;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList",
            0, KEY_READ, hProfileList.GetAddress()) != ERROR_SUCCESS) {
            OwLog::Error(L"Failed to open ProfileList registry", L"ScanProfileListRegistry");
            return foundSids;
        }

        DWORD index = 0;
        std::array<wchar_t, SID_BUFFER_SIZE> sidName{};

        while (true) {
            DWORD sidNameLen = static_cast<DWORD>(sidName.size());
            LONG enumResult = RegEnumKeyExW(hProfileList.Get(), index, sidName.data(), &sidNameLen,
                nullptr, nullptr, nullptr, nullptr);
            index++;

            if (enumResult != ERROR_SUCCESS) break;

            // Only check user SIDs (S-1-5-21-...)
            if (wcsncmp(sidName.data(), L"S-1-5-21-", 9) != 0) continue;

            ScopedRegistryKey hSubKey;
            if (RegOpenKeyExW(hProfileList.Get(), sidName.data(), 0, KEY_READ, 
                hSubKey.GetAddress()) != ERROR_SUCCESS) {
                continue;
            }

            std::array<wchar_t, MAX_PATH> profilePath{};
            DWORD pathLen = static_cast<DWORD>(profilePath.size() * sizeof(wchar_t));
            DWORD pathType = 0;

            if (RegQueryValueExW(hSubKey.Get(), L"ProfileImagePath", nullptr, &pathType,
                reinterpret_cast<LPBYTE>(profilePath.data()), &pathLen) != ERROR_SUCCESS) {
                continue;
            }

            // Handle REG_EXPAND_SZ
            std::wstring pathStr;
            if (pathType == REG_EXPAND_SZ) {
                std::array<wchar_t, MAX_PATH> expandedPath{};
                if (ExpandEnvironmentStringsW(profilePath.data(), expandedPath.data(), MAX_PATH) > 0) {
                    pathStr = expandedPath.data();
                } else {
                    pathStr = profilePath.data();
                }
            } else {
                pathStr = profilePath.data();
            }

            // Extract username from path
            const size_t lastSlash = pathStr.find_last_of(L"\\/");
            if (lastSlash != std::wstring::npos && lastSlash + 1 < pathStr.length()) {
                std::wstring regUsername = pathStr.substr(lastSlash + 1);

                // Match exact username OR username.SUFFIX (e.g., user.MDORLY)
                bool matches = (_wcsicmp(regUsername.c_str(), username.c_str()) == 0);
                if (!matches && regUsername.length() > username.length() &&
                    _wcsnicmp(regUsername.c_str(), username.c_str(), username.length()) == 0 &&
                    regUsername[username.length()] == L'.') {
                    matches = true;
                }

                if (matches) {
                    foundSids.emplace_back(sidName.data());
                    OwLog::Debug(L"Found SID in registry: " + std::wstring(sidName.data())
                        + L" (" + regUsername + L")", 
                        L"ScanProfileListRegistry");
                }
            }
        }

        return foundSids;
    }

    /// <summary>
    /// Phase 1: Detects all traces of a user across SAM, Registry, and Disk
    /// </summary>
    UserTraceInfo DetectAllUserTraces(const std::wstring& username) {
        UserTraceInfo traces;
        traces.username = username;

        OwLog::Info(L"=== PHASE 1: RADAR DETECTION ===", L"DetectAllUserTraces");
        OwLog::Info(L"Scanning for traces of: " + username, L"DetectAllUserTraces");

        // SOURCE A: SAM Database
        traces.foundInSam = CheckUserExistsNetApi(username);
        OwLog::Info(traces.foundInSam ? L"? Found in SAM database" : L"? Not found in SAM database", 
            L"DetectAllUserTraces");

        // SOURCE B: Registry ProfileList
        traces.registrySids = ScanProfileListRegistry(username);
        traces.foundInRegistry = !traces.registrySids.empty();
        
        if (traces.foundInRegistry) {
            OwLog::Success(std::format(L"? Found {} SID(s) in registry", traces.registrySids.size()), 
                L"DetectAllUserTraces");
            for (const auto& sid : traces.registrySids) {
                OwLog::Debug(L"  - " + sid, L"DetectAllUserTraces");
            }
        } else {
            OwLog::Info(L"? Not found in registry", L"DetectAllUserTraces");
        }

        // SOURCE C: Disk Folders (including .SUFFIX variations)
        traces.diskFolders = ScanUsersFolders(username);
        
        if (!traces.diskFolders.empty()) {
            OwLog::Success(std::format(L"? Found {} folder(s) on disk", traces.diskFolders.size()), 
                L"DetectAllUserTraces");
            for (const auto& folder : traces.diskFolders) {
                OwLog::Debug(L"  - " + folder, L"DetectAllUserTraces");
            }
            traces.primaryProfilePath = traces.diskFolders[0];  // First one is likely primary
        } else {
            OwLog::Info(L"? No folders found on disk", L"DetectAllUserTraces");
        }

        // Check if it's the current user
        std::wstring currentUser = GetCurrentUserName();
        traces.isCurrentUser = !currentUser.empty() && 
            (_wcsicmp(currentUser.c_str(), username.c_str()) == 0);

        // Check if it's a system account
        traces.isSystemAccount = IsProtectedAccount(username);

        // Check for active sessions
        CheckUserSessions(username, traces);

        // Scan for user processes
        ScanUserProcesses(username, traces);

        OwLog::Info(L"=== DETECTION COMPLETE ===", L"DetectAllUserTraces");
        return traces;
    }

    /// <summary>
    /// Phase 2: Validates deletion safety (protected accounts check)
    /// </summary>
    bool ValidateDeletionSafety(const UserTraceInfo& traces, std::vector<std::wstring>& warnings) {
        OwLog::Info(L"=== PHASE 2: SAFETY VALIDATION ===", L"ValidateDeletionSafety");

        bool safe = true;

        // Check 1: Current user
        if (traces.isCurrentUser) {
            warnings.emplace_back(L"CRITICAL: Cannot delete the currently logged-in user");
            OwLog::Error(L"? Current user check FAILED", L"ValidateDeletionSafety");
            safe = false;
        } else {
            OwLog::Success(L"? Not current user", L"ValidateDeletionSafety");
        }

        // Check 2: System account
        if (traces.isSystemAccount) {
            warnings.emplace_back(L"CRITICAL: Cannot delete protected system account");
            OwLog::Error(L"? System account check FAILED", L"ValidateDeletionSafety");
            safe = false;
        } else {
            OwLog::Success(L"? Not a system account", L"ValidateDeletionSafety");
        }

        // Check 3: Active session (warning only, not blocking)
        if (traces.isConnected) {
            warnings.emplace_back(std::format(L"WARNING: User has active session (ID: {})", traces.sessionId));
            OwLog::Warn(L"? User has active session (will be logged off)", L"ValidateDeletionSafety");
        }

        // Check 4: Running processes (warning only)
        if (!traces.processIds.empty()) {
            warnings.emplace_back(std::format(L"WARNING: User has {} running processes", traces.processIds.size()));
            OwLog::Warn(std::format(L"? User has {} running processes (will be killed)", 
                traces.processIds.size()), L"ValidateDeletionSafety");
        }

        if (safe) {
            OwLog::Success(L"? All safety checks passed", L"ValidateDeletionSafety");
        } else {
            OwLog::Error(L"? Safety validation FAILED - deletion blocked", L"ValidateDeletionSafety");
        }

        return safe;
    }

    /// <summary>
    /// Phase 3: Force logoff user if connected
    /// </summary>
    bool ForceLogoffUser([[maybe_unused]] const std::wstring& username, DWORD sessionId) {
        OwLog::Info(std::format(L"Forcing logoff for session ID: {}", sessionId), L"ForceLogoffUser");

        if (!WTSLogoffSession(WTS_CURRENT_SERVER_HANDLE, sessionId, TRUE)) {
            DWORD error = GetLastError();
            OwLog::Error(std::format(L"WTSLogoffSession failed with error: {}", error), L"ForceLogoffUser");
            return false;
        }

        OwLog::Success(L"User session logged off successfully", L"ForceLogoffUser");
        
        // Wait for session cleanup
        Sleep(LOGOFF_WAIT_MS);
        
        return true;
    }

    /// <summary>
    /// Phase 3: Kill all processes owned by username
    /// </summary>
    uint32_t KillUserProcesses(const std::wstring& username, const std::vector<DWORD>& processIds) {
        uint32_t killedCount = 0;

        OwLog::Info(std::format(L"Killing {} processes for user: {}", processIds.size(), username), 
            L"KillUserProcesses");

        for (DWORD pid : processIds) {
            ScopedHandle hProcess(OpenProcess(PROCESS_TERMINATE, FALSE, pid));
            if (hProcess.IsValid()) {
                if (TerminateProcess(hProcess.Get(), 1)) {
                    killedCount++;
                    OwLog::Debug(std::format(L"Killed process PID: {}", pid), L"KillUserProcesses");
                } else {
                    OwLog::Warn(std::format(L"Failed to kill process PID: {} (error: {})", 
                        pid, GetLastError()), L"KillUserProcesses");
                }
            }
        }

        if (killedCount > 0) {
            OwLog::Success(std::format(L"Killed {} process(es)", killedCount), L"KillUserProcesses");
            // Wait for processes cleanup
            Sleep(PROCESS_CLEANUP_WAIT_MS);
        }

        return killedCount;
    }

    /// <summary>
    /// Takes ownership recursively (required before deletion)
    /// </summary>
    bool TakeOwnershipRecursive(const std::wstring& path) {
        OwLog::Debug(L"Taking ownership: " + path, L"TakeOwnershipRecursive");

        // Enable SE_TAKE_OWNERSHIP_NAME privilege
        if (!EnablePrivilege(SE_TAKE_OWNERSHIP_NAME)) {
            OwLog::Warn(L"Failed to enable take ownership privilege", L"TakeOwnershipRecursive");
            return false;
        }

        // Get current user SID
        DWORD sidSize = 0;
        auto pTokenUser = GetCurrentUserSid(sidSize);
        if (!pTokenUser) {
            return false;
        }

        auto* pUser = reinterpret_cast<PTOKEN_USER>(pTokenUser.get());
        
        // Set owner for the path
        DWORD result = SetNamedSecurityInfoW(
            const_cast<LPWSTR>(path.c_str()),
            SE_FILE_OBJECT,
            OWNER_SECURITY_INFORMATION,
            pUser->User.Sid,
            nullptr,
            nullptr,
            nullptr
        );
        
        return (result == ERROR_SUCCESS);
    }

    /// <summary>
    /// Grant full control recursively to current user
    /// </summary>
    bool GrantFullControlRecursive(const std::wstring& path) {
        OwLog::Debug(L"Granting full control: " + path, L"GrantFullControlRecursive");

        // Get current user SID
        DWORD sidSize = 0;
        auto pTokenUser = GetCurrentUserSid(sidSize);
        if (!pTokenUser) {
            return false;
        }

        auto* pUser = reinterpret_cast<PTOKEN_USER>(pTokenUser.get());

        EXPLICIT_ACCESSW ea = {};
        ea.grfAccessPermissions = GENERIC_ALL;
        ea.grfAccessMode = SET_ACCESS;
        ea.grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
        ea.Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea.Trustee.TrusteeType = TRUSTEE_IS_USER;
        ea.Trustee.ptstrName = reinterpret_cast<LPWSTR>(pUser->User.Sid);

        PACL pNewDacl = nullptr;
        bool success = false;
        
        if (SetEntriesInAclW(1, &ea, nullptr, &pNewDacl) == ERROR_SUCCESS) {
            DWORD result = SetNamedSecurityInfoW(
                const_cast<LPWSTR>(path.c_str()),
                SE_FILE_OBJECT,
                DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                nullptr,
                nullptr,
                pNewDacl,
                nullptr
            );
            
            success = (result == ERROR_SUCCESS);
            
            if (pNewDacl) {
                LocalFree(pNewDacl);
            }
        }

        return success;
    }

} // namespace MigrationTool

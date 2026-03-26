// ============================================================================
// UserManifest.cpp - User Profile Manifest Implementation
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "../include/UserManifest.hpp"
#include "../include/UserAccountManager.hpp"
#include "../include/Logging.hpp"
#include "../include/OperationLogger.hpp"
#include <Windows.h>
#include <lm.h>
#include <Sddl.h>
#include <wincrypt.h>
#include <userenv.h>
#include <VersionHelpers.h>
#include <algorithm>
#include <ranges>
#include <filesystem>
#include <locale>
#include <codecvt>
#include <iomanip>
#include <set>
#include <functional>
#include <memory>

#pragma comment(lib, "netapi32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "userenv.lib")

namespace MigrationTool {

    // =========================================================================
    // RAII Wrappers for Resource Management
    // =========================================================================
    
    // RAII wrapper for NetApi buffers
    template<typename T>
    class NetApiBuffer {
    public:
        NetApiBuffer() : ptr_(nullptr) {}
        explicit NetApiBuffer(T* ptr) : ptr_(ptr) {}
        ~NetApiBuffer() { if (ptr_) NetApiBufferFree(ptr_); }
        
        NetApiBuffer(const NetApiBuffer&) = delete;
        NetApiBuffer& operator=(const NetApiBuffer&) = delete;
        NetApiBuffer(NetApiBuffer&& other) noexcept : ptr_(other.ptr_) { other.ptr_ = nullptr; }
        
        T* get() const { return ptr_; }
        T** addressof() { return &ptr_; }
        T* operator->() const { return ptr_; }
        explicit operator bool() const { return ptr_ != nullptr; }
        void reset(T* ptr = nullptr) { if (ptr_) NetApiBufferFree(ptr_); ptr_ = ptr; }
        
    private:
        T* ptr_;
    };
    
    // RAII wrapper for Windows handles
    class ScopedHandle {
    public:
        explicit ScopedHandle(HANDLE h = INVALID_HANDLE_VALUE) : handle_(h) {}
        ~ScopedHandle() { if (handle_ != INVALID_HANDLE_VALUE && handle_ != nullptr) CloseHandle(handle_); }
        
        ScopedHandle(const ScopedHandle&) = delete;
        ScopedHandle& operator=(const ScopedHandle&) = delete;
        
        HANDLE get() const { return handle_; }
        explicit operator bool() const { return handle_ != INVALID_HANDLE_VALUE && handle_ != nullptr; }
        void reset(HANDLE h = INVALID_HANDLE_VALUE) { 
            if (handle_ != INVALID_HANDLE_VALUE && handle_ != nullptr) CloseHandle(handle_);
            handle_ = h;
        }
        HANDLE release() { HANDLE h = handle_; handle_ = INVALID_HANDLE_VALUE; return h; }
        
    private:
        HANDLE handle_;
    };
    
    // RAII wrapper for crypto context
    class ScopedCryptContext {
    public:
        ScopedCryptContext() : hProv_(0), hHash_(0) {}
        ~ScopedCryptContext() {
            if (hHash_) CryptDestroyHash(hHash_);
            if (hProv_) CryptReleaseContext(hProv_, 0);
        }
        
        bool acquire() {
            return CryptAcquireContextW(&hProv_, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT) != FALSE;
        }
        
        bool createHash() {
            return hProv_ && CryptCreateHash(hProv_, CALG_SHA_256, 0, 0, &hHash_) != FALSE;
        }
        
        bool hashData(const BYTE* data, DWORD len) {
            return hHash_ && CryptHashData(hHash_, data, len, 0) != FALSE;
        }
        
        std::wstring getHashString() {
            if (!hHash_) return L"";
            
            BYTE hash[32];
            DWORD hashLen = 32;
            if (!CryptGetHashParam(hHash_, HP_HASHVAL, hash, &hashLen, 0)) return L"";
            
            std::wstringstream ss;
            for (DWORD i = 0; i < hashLen; i++) {
                ss << std::hex << std::setfill(L'0') << std::setw(2) << hash[i];
            }
            return ss.str();
        }
        
    private:
        HCRYPTPROV hProv_;
        HCRYPTHASH hHash_;
    };

    // =========================================================================
    // IntegrityVerifier Implementation (OPTIMIZED with native Win32 API)
    // =========================================================================

    // Fast recursive file count using Win32 API
    static uint64_t FastCountFiles(const std::wstring& path) {
        uint64_t count = 0;
        
        WIN32_FIND_DATAW findData;
        std::wstring searchPath = path + L"\\*";
        
        HANDLE hFind = FindFirstFileExW(
            searchPath.c_str(),
            FindExInfoBasic,
            &findData,
            FindExSearchNameMatch,
            nullptr,
            FIND_FIRST_EX_LARGE_FETCH);
        
        if (hFind == INVALID_HANDLE_VALUE) return 0;
        
        std::vector<std::wstring> subdirs;
        subdirs.reserve(32);
        
        do {
            if (findData.cFileName[0] == L'.') {
                if (findData.cFileName[1] == L'\0') continue;
                if (findData.cFileName[1] == L'.' && findData.cFileName[2] == L'\0') continue;
            }
            
            if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                    subdirs.push_back(path + L"\\" + findData.cFileName);
                }
            } else {
                count++;
            }
        } while (FindNextFileW(hFind, &findData));
        
        FindClose(hFind);
        
        for (const auto& subdir : subdirs) {
            count += FastCountFiles(subdir);
        }
        
        return count;
    }

    // Fast recursive directory count using Win32 API
    static uint64_t FastCountDirectories(const std::wstring& path) {
        uint64_t count = 0;
        
        WIN32_FIND_DATAW findData;
        std::wstring searchPath = path + L"\\*";
        
        HANDLE hFind = FindFirstFileExW(
            searchPath.c_str(),
            FindExInfoBasic,
            &findData,
            FindExSearchNameMatch,
            nullptr,
            FIND_FIRST_EX_LARGE_FETCH);
        
        if (hFind == INVALID_HANDLE_VALUE) return 0;
        
        std::vector<std::wstring> subdirs;
        subdirs.reserve(32);
        
        do {
            if (findData.cFileName[0] == L'.') {
                if (findData.cFileName[1] == L'\0') continue;
                if (findData.cFileName[1] == L'.' && findData.cFileName[2] == L'\0') continue;
            }
            
            if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                    count++;
                    subdirs.push_back(path + L"\\" + findData.cFileName);
                }
            }
        } while (FindNextFileW(hFind, &findData));
        
        FindClose(hFind);
        
        for (const auto& subdir : subdirs) {
            count += FastCountDirectories(subdir);
        }
        
        return count;
    }

    // Fast recursive directory size using Win32 API
    static uint64_t FastGetDirectorySize(const std::wstring& path) {
        uint64_t totalSize = 0;
        
        WIN32_FIND_DATAW findData;
        std::wstring searchPath = path + L"\\*";
        
        HANDLE hFind = FindFirstFileExW(
            searchPath.c_str(),
            FindExInfoBasic,
            &findData,
            FindExSearchNameMatch,
            nullptr,
            FIND_FIRST_EX_LARGE_FETCH);
        
        if (hFind == INVALID_HANDLE_VALUE) return 0;
        
        std::vector<std::wstring> subdirs;
        subdirs.reserve(32);
        
        do {
            if (findData.cFileName[0] == L'.') {
                if (findData.cFileName[1] == L'\0') continue;
                if (findData.cFileName[1] == L'.' && findData.cFileName[2] == L'\0') continue;
            }
            
            if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                    subdirs.push_back(path + L"\\" + findData.cFileName);
                }
            } else {
                totalSize += (static_cast<uint64_t>(findData.nFileSizeHigh) << 32) | 
                            findData.nFileSizeLow;
            }
        } while (FindNextFileW(hFind, &findData));
        
        FindClose(hFind);
        
        for (const auto& subdir : subdirs) {
            totalSize += FastGetDirectorySize(subdir);
        }
        
        return totalSize;
    }

    std::wstring IntegrityVerifier::CalculateFileChecksum(const std::wstring& filePath) {
        ScopedHandle hFile(CreateFileW(filePath.c_str(), GENERIC_READ, FILE_SHARE_READ,
            nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
        
        if (!hFile) return L"";

        ScopedCryptContext crypto;
        if (!crypto.acquire() || !crypto.createHash()) return L"";

        // Use heap allocation to avoid C6262 warning (65KB stack)
        constexpr size_t BUFFER_SIZE = 65536;
        auto buffer = std::make_unique<BYTE[]>(BUFFER_SIZE);
        DWORD bytesRead;
        
        while (ReadFile(hFile.get(), buffer.get(), static_cast<DWORD>(BUFFER_SIZE), &bytesRead, nullptr) && bytesRead > 0) {
            crypto.hashData(buffer.get(), bytesRead);
        }

        return crypto.getHashString();
    }

    std::wstring IntegrityVerifier::CalculateDirectoryChecksum(const std::wstring& directoryPath) {
        DWORD attrs = GetFileAttributesW(directoryPath.c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES) return L"";

        ScopedCryptContext crypto;
        if (!crypto.acquire() || !crypto.createHash()) return L"";

        // Use native API to collect files
        std::vector<std::wstring> files;
        files.reserve(1000);
        
        std::function<void(const std::wstring&)> collectFiles = [&](const std::wstring& path) {
            WIN32_FIND_DATAW findData;
            HANDLE hFind = FindFirstFileExW((path + L"\\*").c_str(), FindExInfoBasic, &findData,
                FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
            
            if (hFind == INVALID_HANDLE_VALUE) return;
            
            std::vector<std::wstring> subdirs;
            
            do {
                if (findData.cFileName[0] == L'.') {
                    if (findData.cFileName[1] == L'\0') continue;
                    if (findData.cFileName[1] == L'.' && findData.cFileName[2] == L'\0') continue;
                }
                
                std::wstring fullPath = path + L"\\" + findData.cFileName;
                
                if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                    if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                        subdirs.push_back(fullPath);
                    }
                } else {
                    files.push_back(fullPath);
                }
            } while (FindNextFileW(hFind, &findData));
            
            FindClose(hFind);
            
            for (const auto& subdir : subdirs) {
                collectFiles(subdir);
            }
        };
        
        collectFiles(directoryPath);
        std::sort(files.begin(), files.end());

        for (const auto& filePath : files) {
            // Hash relative path
            std::wstring relativePath = filePath.substr(directoryPath.length());
            crypto.hashData(reinterpret_cast<const BYTE*>(relativePath.c_str()),
                static_cast<DWORD>(relativePath.length() * sizeof(wchar_t)));

            // Hash file size using WIN32 API
            WIN32_FILE_ATTRIBUTE_DATA attrData;
            if (GetFileAttributesExW(filePath.c_str(), GetFileExInfoStandard, &attrData)) {
                uint64_t fileSize = (static_cast<uint64_t>(attrData.nFileSizeHigh) << 32) | 
                                   attrData.nFileSizeLow;
                crypto.hashData(reinterpret_cast<const BYTE*>(&fileSize), sizeof(fileSize));
            }

            // Hash first 64KB of content
            ScopedHandle hFile(CreateFileW(filePath.c_str(), GENERIC_READ, FILE_SHARE_READ,
                nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
            if (hFile) {
                BYTE buffer[65536];
                DWORD bytesRead;
                if (ReadFile(hFile.get(), buffer, sizeof(buffer), &bytesRead, nullptr)) {
                    crypto.hashData(buffer, bytesRead);
                }
            }
        }

        return crypto.getHashString();
    }

    uint64_t IntegrityVerifier::GetDirectorySize(const std::wstring& directoryPath) {
        return FastGetDirectorySize(directoryPath);
    }

    uint64_t IntegrityVerifier::CountFiles(const std::wstring& directoryPath) {
        return FastCountFiles(directoryPath);
    }

    uint64_t IntegrityVerifier::CountDirectories(const std::wstring& directoryPath) {
        return FastCountDirectories(directoryPath);
    }

    FolderIntegrityInfo IntegrityVerifier::CalculateFolderIntegrity(
        const std::wstring& folderPath,
        const std::wstring& folderName)
    {
        FolderIntegrityInfo info;
        info.folderName = folderName;
        info.relativePath = folderPath;
        info.included = std::filesystem::exists(folderPath);
        
        if (info.included) {
            info.uncompressedSize = GetDirectorySize(folderPath);
            info.fileCount = CountFiles(folderPath);
            info.directoryCount = CountDirectories(folderPath);
            info.checksum = CalculateDirectoryChecksum(folderPath);
            info.verified = true;
        }
        
        return info;
    }

    bool IntegrityVerifier::VerifyFolderIntegrity(
        const std::wstring& folderPath,
        const FolderIntegrityInfo& expected,
        std::wstring& errorMessage)
    {
        if (!expected.included) {
            return true; // Folder was not included in export
        }

        if (!std::filesystem::exists(folderPath)) {
            errorMessage = L"Folder missing: " + expected.folderName;
            return false;
        }

        uint64_t actualSize = GetDirectorySize(folderPath);
        uint64_t actualFiles = CountFiles(folderPath);

        // Check size (allow 1% tolerance for metadata)
        if (actualSize < expected.uncompressedSize * 0.99) {
            errorMessage = L"Size mismatch for " + expected.folderName + 
                L": Expected " + std::to_wstring(expected.uncompressedSize) +
                L" bytes, got " + std::to_wstring(actualSize) + L" bytes";
            return false;
        }

        // Check file count
        if (actualFiles < expected.fileCount) {
            errorMessage = L"File count mismatch for " + expected.folderName +
                L": Expected " + std::to_wstring(expected.fileCount) +
                L" files, got " + std::to_wstring(actualFiles) + L" files";
            return false;
        }

        // Checksum verification (optional, slower)
        if (!expected.checksum.empty()) {
            std::wstring actualChecksum = CalculateDirectoryChecksum(folderPath);
            if (actualChecksum != expected.checksum) {
                errorMessage = L"Checksum mismatch for " + expected.folderName;
                return false;
            }
        }

        return true;
    }

    bool IntegrityVerifier::CompareDirectories(
        const std::wstring& source,
        const std::wstring& target,
        std::vector<std::wstring>& differences)
    {
        differences.clear();
        
        try {
            // Build set of source files
            std::set<std::wstring> sourceFiles;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(
                source, std::filesystem::directory_options::skip_permission_denied)) {
                if (entry.is_regular_file()) {
                    std::wstring relativePath = entry.path().wstring().substr(source.length());
                    sourceFiles.insert(relativePath);
                }
            }

            // Check target files
            std::set<std::wstring> targetFiles;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(
                target, std::filesystem::directory_options::skip_permission_denied)) {
                if (entry.is_regular_file()) {
                    std::wstring relativePath = entry.path().wstring().substr(target.length());
                    targetFiles.insert(relativePath);
                }
            }

            // Find missing files
            for (const auto& file : sourceFiles) {
                if (targetFiles.find(file) == targetFiles.end()) {
                    differences.push_back(L"MISSING: " + file);
                }
            }

            // Find extra files
            for (const auto& file : targetFiles) {
                if (sourceFiles.find(file) == sourceFiles.end()) {
                    differences.push_back(L"EXTRA: " + file);
                }
            }

            return differences.empty();
        }
        catch (...) {
            differences.push_back(L"ERROR: Failed to compare directories");
            return false;
        }
    }

    // =========================================================================
    // ForceCreateUser Implementation - ENHANCED with detailed logging
    // =========================================================================

    // Default complex password for password policy compliance (used only if no password provided)
    static const wchar_t* DEFAULT_COMPLEX_PASSWORD = L"TempP@ss123!";

    ForceCreateUserResult ForceCreateUser(
        const std::wstring& username,
        bool makeAdmin,
        const std::wstring& description,
        const std::wstring& accountPassword)
    {
        ForceCreateUserResult result;
        result.username = username;

        // Get operation logger for detailed logging
        auto* logger = OpLogger::UserAccount();
        OperationScope scope(logger, L"ForceCreateUser", L"UserManifest");

        if (username.empty()) {
            result.errorMessage = L"Username cannot be empty";
            logger->Error(result.errorMessage, L"ForceCreateUser");
            return result;
        }

        auto EnablePrivilege = [&](LPCWSTR privName) -> bool {
            HANDLE hToken = nullptr;
            if (!OpenProcessToken(GetCurrentProcess(),
                TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
                logger->Debug(L"Could not open process token for privilege: " + std::wstring(privName), L"ForceCreateUser");
                return false;
            }

            TOKEN_PRIVILEGES tp = {};
            tp.PrivilegeCount = 1;
            tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

            if (!LookupPrivilegeValueW(nullptr, privName, &tp.Privileges[0].Luid)) {
                CloseHandle(hToken);
                logger->Debug(L"Could not resolve privilege: " + std::wstring(privName), L"ForceCreateUser");
                return false;
            }

            bool ok = AdjustTokenPrivileges(hToken, FALSE, &tp, 0, nullptr, nullptr)
                      && GetLastError() == ERROR_SUCCESS;
            CloseHandle(hToken);

            if (!ok) {
                logger->Debug(L"Could not enable privilege: " + std::wstring(privName), L"ForceCreateUser");
            }
            return ok;
        };

        EnablePrivilege(SE_RESTORE_NAME);
        EnablePrivilege(SE_BACKUP_NAME);
        EnablePrivilege(SE_TAKE_OWNERSHIP_NAME);

        // Determine which password to use
        const std::wstring passwordToUse = accountPassword;
        bool usingProvidedPassword = !passwordToUse.empty();

        // Safe lambda to add user to a group via SID (Local or Domain)
        auto AddUserToLocalGroup = [&](const std::wstring& targetSidStr, const std::wstring& nameFallback, LPCWSTR groupName) -> NET_API_STATUS {
            PSID pSid = nullptr;
            bool hasSid = !targetSidStr.empty() && ConvertStringSidToSidW(targetSidStr.c_str(), &pSid);

            NET_API_STATUS execStatus;
            if (hasSid) {
                LOCALGROUP_MEMBERS_INFO_0 member0 = {};
                member0.lgrmi0_sid = pSid;
                execStatus = NetLocalGroupAddMembers(nullptr, groupName, 0, reinterpret_cast<LPBYTE>(&member0), 1);
                LocalFree(pSid);
            } else {
                LOCALGROUP_MEMBERS_INFO_3 member3 = {};
                member3.lgrmi3_domainandname = const_cast<LPWSTR>(nameFallback.c_str());
                execStatus = NetLocalGroupAddMembers(nullptr, groupName, 3, reinterpret_cast<LPBYTE>(&member3), 1);
            }
            return execStatus;
        };

        auto applyProvidedPasswordIfNeeded = [&]() -> bool {
            if (!usingProvidedPassword) {
                return true;
            }

            logger->Info(L"Applying provided Windows session password to local account...", L"ForceCreateUser");
            auto passwordResult = UserAccountManager::SetTargetAccountPassword(username, passwordToUse);
            if (!passwordResult.success) {
                result.success = false;
                result.errorMessage = L"Failed to apply provided account password: " + passwordResult.error.message;
                logger->Error(result.errorMessage, L"ForceCreateUser");
                OwLog::Error(result.errorMessage, L"UserManifest");
                return false;
            }

            result.passwordUsed = passwordToUse;
            logger->Success(L"Provided account password applied successfully", L"ForceCreateUser");
            return true;
        };

        auto tryAdoptExistingDomainAccount = [&]() -> bool {
            auto sidInfo = UserAccountManager::GetUserSid(username);
            if (!sidInfo.valid || sidInfo.sidString.empty() || sidInfo.sidType != SidTypeUser) {
                return false;
            }

            wchar_t localComputer[MAX_COMPUTERNAME_LENGTH + 1] = {};
            DWORD localComputerSize = MAX_COMPUTERNAME_LENGTH + 1;
            bool isLocalComputerDomain = ::GetComputerNameW(localComputer, &localComputerSize) != FALSE &&
                _wcsicmp(sidInfo.domainName.c_str(), localComputer) == 0;

            bool isBuiltinDomain = _wcsicmp(sidInfo.domainName.c_str(), L"BUILTIN") == 0 ||
                                   _wcsicmp(sidInfo.domainName.c_str(), L"NT AUTHORITY") == 0;

            if (sidInfo.domainName.empty() || isLocalComputerDomain || isBuiltinDomain) {
                return false;
            }

            result.userExisted = true;
            result.success = true;
            result.sid = sidInfo.sidString;
            result.profilePath = GetOrCreateProfilePath(username, result.sid);

            logger->Warn(L"Domain account detected; skipping local account creation.", L"ForceCreateUser");
            logger->Info(L"Resolved domain account: " + sidInfo.domainName + L"\\" + username, L"ForceCreateUser");
            logger->Info(L"Resolved SID: " + result.sid, L"ForceCreateUser");
            logger->Info(L"Profile path: " + result.profilePath, L"ForceCreateUser");

            if (usingProvidedPassword) {
                logger->Warn(L"Provided account password ignored for domain-managed account.", L"ForceCreateUser");
            }

            // Since it's a domain account, we can optionally add it to Administrators if requested
            if (makeAdmin) {
                logger->Info(L"Adding existing domain user to local Administrators group via SID...", L"ForceCreateUser");
                std::wstring fullDomainUsername = sidInfo.domainName + L"\\" + username;
                NET_API_STATUS groupStatus = AddUserToLocalGroup(result.sid, fullDomainUsername, L"Administrators");

                if (groupStatus == NERR_Success) {
                    logger->Success(L"Domain user added to Administrators group", L"ForceCreateUser");
                } else if (groupStatus == ERROR_MEMBER_IN_ALIAS) {
                    logger->Info(L"Domain user already in Administrators group", L"ForceCreateUser");
                } else {
                    logger->LogNetApiError(L"NetLocalGroupAddMembers (Administrators)", groupStatus, L"ForceCreateUser");
                }
            }

            logger->Info(L"Initializing domain user profile via CreateProfile()...", L"ForceCreateUser");
            if (result.sid.empty()) {
                logger->Warn(L"Skipping CreateProfile() for domain account - SID is empty", L"ForceCreateUser");
            } else {
                wchar_t tempProfilePath[MAX_PATH] = {};
                DWORD tempProfilePathLen = MAX_PATH;

                HRESULT hr = CreateProfile(
                    result.sid.c_str(),
                    username.c_str(),
                    tempProfilePath,
                    tempProfilePathLen);

                if (SUCCEEDED(hr) || hr == HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS)) {
                    if (tempProfilePath[0] != L'\0') {
                        result.profilePath = tempProfilePath;
                    }

                    if (hr == HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS)) {
                        logger->Info(L"CreateProfile() reported existing domain profile", L"ForceCreateUser");
                    } else {
                        logger->Success(L"Domain profile initialized via CreateProfile()", L"ForceCreateUser");
                        OwLog::Success(L"Natively initialized Domain Profile with ACLs", L"UserManifest");
                    }
                } else {
                    std::wstringstream hrHex;
                    hrHex << std::uppercase << std::hex << static_cast<uint32_t>(hr);
                    logger->Error(L"CreateProfile() for domain account failed with HRESULT=0x" + hrHex.str(), L"ForceCreateUser");
                }
            }

            scope.SetSuccess(true);
            scope.AddDetail(L"Domain account detected, SID=" + result.sid);
            return true;
        };
        
        logger->Info(L"Attempting to create/verify user: " + username, L"ForceCreateUser");
        logger->Debug(L"makeAdmin=" + std::wstring(makeAdmin ? L"true" : L"false") + 
            L", description=" + description + 
            L", passwordProvided=" + std::wstring(usingProvidedPassword ? L"true" : L"false"), L"ForceCreateUser");
        OwLog::Info(L"ForceCreateUser: Attempting to create/verify user: " + username, L"UserManifest");

        // Step 1: Check if user already exists
        logger->Info(L"Step 1: Checking if user exists via NetUserGetInfo...", L"ForceCreateUser");
        
        USER_INFO_0* pUserInfo = nullptr;
        NET_API_STATUS status = NetUserGetInfo(nullptr, username.c_str(), 0,
            reinterpret_cast<LPBYTE*>(&pUserInfo));

        logger->Debug(L"NetUserGetInfo returned status: " + std::to_wstring(status), L"ForceCreateUser");

        if (status == NERR_Success) {
            // User already exists
            NetApiBufferFree(pUserInfo);
            result.userExisted = true;
            result.success = true;
            
            logger->Info(L"User already exists: " + username, L"ForceCreateUser");
            OwLog::Info(L"User already exists: " + username, L"UserManifest");

            // Get existing user's SID
            logger->Debug(L"Getting existing user SID...", L"ForceCreateUser");
            result.sid = GetExistingUserSid(username);
            logger->Info(L"Existing user SID: " + result.sid, L"ForceCreateUser");
            
            logger->Debug(L"Getting/creating profile path...", L"ForceCreateUser");
            result.profilePath = GetOrCreateProfilePath(username, result.sid);
            logger->Info(L"Profile path: " + result.profilePath, L"ForceCreateUser");

            // Add to Administrators if requested and not already
            if (makeAdmin) {
                logger->Info(L"Adding existing user to Administrators group via SID...", L"ForceCreateUser");
                NET_API_STATUS groupStatus = AddUserToLocalGroup(result.sid, username, L"Administrators");

                if (groupStatus == NERR_Success) {
                    logger->Success(L"User added to Administrators group", L"ForceCreateUser");
                } else if (groupStatus == ERROR_MEMBER_IN_ALIAS) {
                    logger->Info(L"User already in Administrators group", L"ForceCreateUser");
                } else {
                    logger->LogNetApiError(L"NetLocalGroupAddMembers (Administrators)", groupStatus, L"ForceCreateUser");
                }

                OwLog::Success(L"User is/was added to Administrators", L"UserManifest");
            }

            if (!applyProvidedPasswordIfNeeded()) {
                return result;
            }

            scope.SetSuccess(true);
            scope.AddDetail(L"User existed, SID=" + result.sid);
            return result;
        }

        // IMPORTANT: if username resolves to a domain user, do not create a local account.
        if (status == NERR_UserNotFound && tryAdoptExistingDomainAccount()) {
            return result;
        }

        // Step 2: User doesn't exist - create with provided password or try empty first
        logger->Info(L"Step 2: Creating new user account...", L"ForceCreateUser");
        OwLog::Info(L"Creating new user account: " + username, L"UserManifest");

        USER_INFO_1 userInfo = {};
        userInfo.usri1_name = const_cast<LPWSTR>(username.c_str());
        userInfo.usri1_priv = USER_PRIV_USER;
        userInfo.usri1_home_dir = nullptr;
        userInfo.usri1_comment = const_cast<LPWSTR>(
            description.empty() ? L"Created by OpenWizz" : description.c_str());
        userInfo.usri1_script_path = nullptr;
        
        // If account password was provided, use it directly
        if (usingProvidedPassword) {
            userInfo.usri1_password = const_cast<LPWSTR>(passwordToUse.c_str());
            userInfo.usri1_flags = UF_SCRIPT | UF_DONT_EXPIRE_PASSWD;  // Password provided, don't require change
            logger->Info(L"Using provided account password", L"ForceCreateUser");
        } else {
            userInfo.usri1_password = const_cast<LPWSTR>(L"");  // Try empty password first
            userInfo.usri1_flags = UF_SCRIPT | UF_DONT_EXPIRE_PASSWD | UF_PASSWD_NOTREQD;
            logger->Debug(L"Calling NetUserAdd with empty password...", L"ForceCreateUser");
        }
        
        logger->Debug(L"  usri1_name=" + std::wstring(userInfo.usri1_name), L"ForceCreateUser");
        logger->Debug(L"  usri1_flags=0x" + std::to_wstring(userInfo.usri1_flags), L"ForceCreateUser");

        DWORD paramErr = 0;
        status = NetUserAdd(nullptr, 1, reinterpret_cast<LPBYTE>(&userInfo), &paramErr);
        
        result.netApiStatus = status;
        result.lastError = GetLastError();

        logger->Debug(L"NetUserAdd result: status=" + std::to_wstring(status) + 
            L", paramErr=" + std::to_wstring(paramErr) + 
            L", GetLastError=" + std::to_wstring(result.lastError), L"ForceCreateUser");
        
        // If provided password worked, we're done with password handling
        if (usingProvidedPassword && status == NERR_Success) {
            result.passwordUsed = passwordToUse;
            logger->Success(L"User created with provided password", L"ForceCreateUser");
        }

        // Step 3: Handle password policy failure - RETRY with provided or default complex password
        if (status == NERR_PasswordTooShort || status == NERR_PasswordTooRecent ||
            status == NERR_PasswordHistConflict) {
            
            logger->Warn(L"Password policy violation (status=" + std::to_wstring(status) + 
                L") - retrying with complex password...", L"ForceCreateUser");
            OwLog::Warn(L"Password policy violation - retrying with complex password...", L"UserManifest");
            
            // Use provided password if available, otherwise use default complex password
            const wchar_t* retryPassword = usingProvidedPassword ? passwordToUse.c_str() : DEFAULT_COMPLEX_PASSWORD;
            userInfo.usri1_password = const_cast<LPWSTR>(retryPassword);
            userInfo.usri1_flags = UF_SCRIPT;  // Remove UF_PASSWD_NOTREQD since we're setting a password
            
            logger->Debug(L"Retrying NetUserAdd with complex password...", L"ForceCreateUser");
            status = NetUserAdd(nullptr, 1, reinterpret_cast<LPBYTE>(&userInfo), &paramErr);
            result.netApiStatus = status;
            result.lastError = GetLastError();
            
            logger->Debug(L"NetUserAdd retry result: status=" + std::to_wstring(status), L"ForceCreateUser");
            
            if (status == NERR_Success) {
                if (usingProvidedPassword) {
                    result.passwordUsed = passwordToUse;
                    logger->Success(L"User created with provided password", L"ForceCreateUser");
                } else {
                    result.passwordReset = true;
                    result.passwordIsTemporary = true;
                    result.passwordUsed = DEFAULT_COMPLEX_PASSWORD;
                    logger->Info(L"User created with temporary password [REDACTED]", L"ForceCreateUser");
                
                    // Set password to expire so user must change it on first login
                    logger->Debug(L"Setting password to expire on first login...", L"ForceCreateUser");
                    USER_INFO_4* pUserInfo4 = nullptr;
                    NET_API_STATUS getStatus = NetUserGetInfo(nullptr, username.c_str(), 4,
                        reinterpret_cast<LPBYTE*>(&pUserInfo4));
                        
                    if (getStatus == NERR_Success && pUserInfo4) {
                        pUserInfo4->usri4_password_expired = TRUE;
                        
                        NET_API_STATUS setStatus = NetUserSetInfo(
                            nullptr, username.c_str(), 4,
                            reinterpret_cast<LPBYTE>(pUserInfo4), nullptr);
                        
                        if (setStatus == NERR_Success) {
                            result.mustChangePassword = true;
                            logger->Success(L"Password set to expire - user must change at login", L"ForceCreateUser");
                            OwLog::Info(L"Password set to expire - user must change at login", L"UserManifest");
                        } else {
                            logger->LogNetApiError(L"NetUserSetInfo (password_expired)", setStatus, L"ForceCreateUser");
                        }
                        
                        NetApiBufferFree(pUserInfo4);
                    } else {
                        logger->LogNetApiError(L"NetUserGetInfo (level 4)", getStatus, L"ForceCreateUser");
                    }
                    
                    OwLog::Success(L"User created with temporary password: " + username, L"UserManifest");
                }
            }
        }

        if (status == NERR_Success) {
            result.success = true;
            result.userCreated = true;
            
            logger->Success(L"User created successfully: " + username, L"ForceCreateUser");
            OwLog::Success(L"User created successfully: " + username, L"UserManifest");

            // Get the new user's SID via polling
            logger->Debug(L"Getting new user SID...", L"ForceCreateUser");
            for (int i = 0; i < 10; ++i) {
                result.sid = GetExistingUserSid(username);
                if (!result.sid.empty()) break;
                Sleep(300);
            }
            
            if (result.sid.empty()) {
                logger->Warn(L"Could not retrieve SID after multiple retries", L"ForceCreateUser");
                OwLog::Warn(L"Could not retrieve SID for new user", L"UserManifest");
            } else {
                logger->Info(L"New user SID: " + result.sid, L"ForceCreateUser");
                OwLog::Info(L"New user SID: " + result.sid, L"UserManifest");
            }

            // Add to Users group
            logger->Debug(L"Adding user to Users group via SID...", L"ForceCreateUser");
            NET_API_STATUS usersGroupStatus = AddUserToLocalGroup(result.sid, username, L"Users");
            
            if (usersGroupStatus == NERR_Success || usersGroupStatus == ERROR_MEMBER_IN_ALIAS) {
                logger->Success(L"User added to Users group", L"ForceCreateUser");
            } else {
                logger->LogNetApiError(L"NetLocalGroupAddMembers (Users)", usersGroupStatus, L"ForceCreateUser");
            }

            // Add to Administrators if requested
            if (makeAdmin) {
                logger->Info(L"Adding user to Administrators group via SID...", L"ForceCreateUser");
                NET_API_STATUS groupStatus = AddUserToLocalGroup(result.sid, username, L"Administrators");
                
                if (groupStatus == NERR_Success) {
                    logger->Success(L"User added to Administrators group", L"ForceCreateUser");
                    OwLog::Success(L"User added to Administrators group", L"UserManifest");
                } else if (groupStatus == ERROR_MEMBER_IN_ALIAS) {
                    logger->Info(L"User already in Administrators group", L"ForceCreateUser");
                    OwLog::Info(L"User already in Administrators group", L"UserManifest");
                } else {
                    logger->LogNetApiError(L"NetLocalGroupAddMembers (Administrators)", groupStatus, L"ForceCreateUser");
                    OwLog::Warn(L"Failed to add to Administrators: " + std::to_wstring(groupStatus), L"UserManifest");
                }
            }

            // Initialize profile immediately
            logger->Info(L"Initializing user profile via CreateProfile()...", L"ForceCreateUser");
            if (result.sid.empty()) {
                logger->Warn(L"Skipping CreateProfile() - SID is empty", L"ForceCreateUser");
            } else {
                wchar_t tempProfilePath[MAX_PATH] = {};
                DWORD tempProfilePathLen = MAX_PATH;

                HRESULT hr = CreateProfile(
                    result.sid.c_str(),
                    username.c_str(),
                    tempProfilePath,
                    tempProfilePathLen);

                if (SUCCEEDED(hr) || hr == HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS)) {
                    if (tempProfilePath[0] != L'\0') {
                        result.profilePath = tempProfilePath;
                    }

                    if (hr == HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS)) {
                        logger->Info(L"CreateProfile() reported existing profile", L"ForceCreateUser");
                    } else {
                        logger->Success(L"Profile initialized via CreateProfile()", L"ForceCreateUser");
                        OwLog::Success(L"Natively initialized Local Profile with ACLs", L"UserManifest");
                    }
                } else {
                    std::wstringstream hrHex;
                    hrHex << std::uppercase << std::hex << static_cast<uint32_t>(hr);
                    logger->Error(L"CreateProfile() failed with HRESULT=0x" + hrHex.str(), L"ForceCreateUser");
                }
            }

            // Fallback if CreateProfile didn't set result.profilePath
            if (result.profilePath.empty()) {
                logger->Debug(L"Getting/creating profile path...", L"ForceCreateUser");
                result.profilePath = GetOrCreateProfilePath(username, result.sid);
            }
            logger->Info(L"Final Profile path: " + result.profilePath, L"ForceCreateUser");

            scope.SetSuccess(true);
            scope.AddDetail(L"User created, SID=" + result.sid);
            return result;
        }

        // Step 4: NetUserAdd failed - detailed error reporting
        result.success = false;
        logger->Error(L"NetUserAdd FAILED! Status=" + std::to_wstring(status), L"ForceCreateUser");
        logger->LogNetApiError(L"NetUserAdd", status, L"ForceCreateUser");
        
        switch (status) {
            case NERR_UserExists:
                // Race condition - user was created between our check and create
                result.errorMessage = L"User already exists (race condition)";
                logger->Warn(result.errorMessage, L"ForceCreateUser");
                result.userExisted = true;
                result.success = true;
                result.sid = GetExistingUserSid(username);
                result.profilePath = GetOrCreateProfilePath(username, result.sid);

                if (!applyProvidedPasswordIfNeeded()) {
                    break;
                }

                scope.SetSuccess(true);
                scope.AddDetail(L"Race condition - user already existed");
                break;
                
            case ERROR_ACCESS_DENIED:
                result.errorMessage = L"Access denied (error 5). Run as Administrator!\n"
                    L"Right-click on OpenWizz and select 'Run as administrator'.";
                logger->Critical(result.errorMessage, L"ForceCreateUser");
                logger->LogWinError(L"NetUserAdd", ERROR_ACCESS_DENIED, L"ForceCreateUser");
                OwLog::Error(result.errorMessage, L"UserManifest");
                break;
                
            case NERR_PasswordTooShort:
                result.errorMessage = L"Password policy violation (error 2245).\n"
                    L"The password policy on this machine is too strict.\n"
                    L"Both empty password and complex password were rejected.\n"
                    L"Please manually create the user account or adjust password policy.";
                logger->Critical(result.errorMessage, L"ForceCreateUser");
                OwLog::Error(result.errorMessage, L"UserManifest");
                break;
                
            case NERR_BadUsername:
                result.errorMessage = L"Invalid username format (error 2202).\n"
                    L"Username '" + username + L"' contains invalid characters or is too long.";
                logger->Critical(result.errorMessage, L"ForceCreateUser");
                OwLog::Error(result.errorMessage, L"UserManifest");
                break;
                
            case NERR_NotPrimary:
                result.errorMessage = L"Cannot create local users on a domain controller (error 2226).\n"
                    L"Please create the user in Active Directory.";
                logger->Critical(result.errorMessage, L"ForceCreateUser");
                OwLog::Error(result.errorMessage, L"UserManifest");
                break;
                
            case NERR_GroupExists:
                result.errorMessage = L"A group with name '" + username + L"' already exists (error 2223).";
                logger->Critical(result.errorMessage, L"ForceCreateUser");
                OwLog::Error(result.errorMessage, L"UserManifest");
                break;
                
            case NERR_InvalidComputer:
                result.errorMessage = L"Invalid computer name (error 2351).";
                logger->Critical(result.errorMessage, L"ForceCreateUser");
                OwLog::Error(result.errorMessage, L"UserManifest");
                break;
                
            default:
                result.errorMessage = L"NetUserAdd failed with error " + 
                    std::to_wstring(status) + L" (GetLastError: " + 
                    std::to_wstring(result.lastError) + L")\n"
                    L"See: https://docs.microsoft.com/en-us/windows/win32/netmgmt/network-management-error-codes";
                logger->Critical(result.errorMessage, L"ForceCreateUser");
                OwLog::Error(result.errorMessage, L"UserManifest");
                break;
        }

        scope.AddDetail(L"NetAPI error " + std::to_wstring(status));
        return result;
    }

    std::wstring GetExistingUserSid(const std::wstring& username) {
        // First try via UserAccountManager
        auto sidInfo = UserAccountManager::GetUserSid(username);
        if (sidInfo.valid && !sidInfo.sidString.empty()) {
            return sidInfo.sidString;
        }
        
        // Fallback: Direct LookupAccountName
        BYTE sidBuffer[SECURITY_MAX_SID_SIZE];
        DWORD sidSize = sizeof(sidBuffer);
        wchar_t domainName[256];
        DWORD domainSize = 256;
        SID_NAME_USE sidType;
        
        if (LookupAccountNameW(nullptr, username.c_str(),
            sidBuffer, &sidSize, domainName, &domainSize, &sidType)) {
            
            LPWSTR sidString = nullptr;
            if (ConvertSidToStringSidW(reinterpret_cast<PSID>(sidBuffer), &sidString)) {
                std::wstring result = sidString;
                LocalFree(sidString);
                return result;
            }
        }
        
        OwLog::Warn(L"Could not get SID for user: " + username, L"UserManifest");
        return L"";
    }

    std::wstring GetOrCreateProfilePath(const std::wstring& username, const std::wstring& sid) {
        auto tryReadProfileImagePath = [](HKEY key, std::wstring& pathOut) -> bool {
            wchar_t profilePath[MAX_PATH] = {0};
            DWORD pathLen = sizeof(profilePath);
            DWORD pathType = 0;

            if (RegQueryValueExW(key, L"ProfileImagePath", nullptr, &pathType,
                reinterpret_cast<LPBYTE>(profilePath), &pathLen) != ERROR_SUCCESS) {
                return false;
            }

            if (pathType == REG_EXPAND_SZ) {
                wchar_t expandedPath[MAX_PATH] = {0};
                DWORD expandResult = ExpandEnvironmentStringsW(profilePath, expandedPath, MAX_PATH);
                if (expandResult > 0 && expandResult <= MAX_PATH) {
                    pathOut = expandedPath;
                } else {
                    pathOut = profilePath;
                }
            } else {
                pathOut = profilePath;
            }

            return !pathOut.empty();
        };

        // Check registry for existing profile path
        HKEY hKey;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList",
            0, KEY_READ, &hKey) == ERROR_SUCCESS) {

            if (!sid.empty()) {
                HKEY hSidKey;
                if (RegOpenKeyExW(hKey, sid.c_str(), 0, KEY_READ, &hSidKey) == ERROR_SUCCESS) {
                    std::wstring pathStr;
                    if (tryReadProfileImagePath(hSidKey, pathStr)) {
                        RegCloseKey(hSidKey);
                        RegCloseKey(hKey);
                        OwLog::Info(L"Found existing profile path in registry by SID: " + pathStr, L"GetOrCreateProfilePath");
                        return pathStr;
                    }
                    RegCloseKey(hSidKey);
                }
            }

            DWORD index = 0;
            wchar_t subkeyName[256];
            DWORD subkeyLen;

            while (true) {
                subkeyLen = _countof(subkeyName);
                if (RegEnumKeyExW(hKey, index++, subkeyName, &subkeyLen,
                    nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;

                if (wcsncmp(subkeyName, L"S-1-5-21-", 9) != 0) continue;

                HKEY hSubKey;
                if (RegOpenKeyExW(hKey, subkeyName, 0, KEY_READ, &hSubKey) == ERROR_SUCCESS) {
                    std::wstring pathStr;
                    if (tryReadProfileImagePath(hSubKey, pathStr)) {
                        // Check if this is our user
                        size_t lastSlash = pathStr.find_last_of(L"\\/");
                        if (lastSlash != std::wstring::npos) {
                            std::wstring pathUsername = pathStr.substr(lastSlash + 1);
                            if (_wcsicmp(pathUsername.c_str(), username.c_str()) == 0) {
                                RegCloseKey(hSubKey);
                                RegCloseKey(hKey);
                                OwLog::Info(L"Found existing profile path in registry: " + pathStr, L"GetOrCreateProfilePath");
                                return pathStr;
                            }
                        }
                    }
                    RegCloseKey(hSubKey);
                }
            }
            RegCloseKey(hKey);
        }

        // CRITICAL FIX: Return default path WITHOUT creating directories
        // Let Windows create the profile properly to avoid duplicates (test! vs test!.COMPUTERNAME)
        std::wstring defaultPath;
        wchar_t profilesDir[MAX_PATH] = {};
        DWORD profilesDirLen = MAX_PATH;
        if (GetProfilesDirectoryW(profilesDir, &profilesDirLen)) {
            defaultPath = std::wstring(profilesDir) + L"\\" + username;
        } else {
            wchar_t systemDrive[8] = {};
            if (GetEnvironmentVariableW(L"SystemDrive", systemDrive, _countof(systemDrive)) > 0) {
                defaultPath = std::wstring(systemDrive) + L"\\Users\\" + username;
            } else {
                defaultPath = L"C:\\Users\\" + username;
            }
            OwLog::Warn(L"GetProfilesDirectory failed, using fallback: " + defaultPath, L"GetOrCreateProfilePath");
        }
        OwLog::Info(L"Profile not in registry yet, returning default path (not creating): " + defaultPath, L"GetOrCreateProfilePath");

        return defaultPath;
    }

    // =========================================================================
    // RegisterProfileInRegistry - CRITICAL FIX for profile path registration
    // =========================================================================
    
    /// <summary>
    /// Registers a user profile in Windows ProfileList registry
    /// This prevents Windows from creating .COMPUTERNAME suffixed directories
    /// when the user first logs in.
    /// 
    /// MUST be called BEFORE copying any files to the profile directory.
    /// </summary>
    bool RegisterProfileInRegistry(
        const std::wstring& username,
        const std::wstring& sid,
        const std::wstring& profilePath)
    {
        auto* logger = OpLogger::UserAccount();
        logger->Info(L"Registering profile in registry: " + username, L"RegisterProfileInRegistry");
        logger->Debug(L"  SID: " + sid, L"RegisterProfileInRegistry");
        logger->Debug(L"  Path: " + profilePath, L"RegisterProfileInRegistry");
        
        if (sid.empty() || profilePath.empty()) {
            logger->Error(L"Cannot register profile: SID or path is empty", L"RegisterProfileInRegistry");
            return false;
        }
        
        // Ensure SID is a valid user SID (S-1-5-21-...)
        if (sid.length() < 9 || sid.substr(0, 9) != L"S-1-5-21-") {
            logger->Error(L"Invalid SID format: " + sid, L"RegisterProfileInRegistry");
            return false;
        }
        
        // Open ProfileList registry key
        HKEY hProfileList = nullptr;
        LONG result = RegOpenKeyExW(
            HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList",
            0,
            KEY_READ | KEY_WRITE,
            &hProfileList);
        
        if (result != ERROR_SUCCESS) {
            logger->LogWinError(L"RegOpenKeyEx (ProfileList)", result, L"RegisterProfileInRegistry");
            OwLog::Error(L"Failed to open ProfileList registry key: " + std::to_wstring(result), L"RegisterProfileInRegistry");
            return false;
        }
        
        // RAII cleanup
        struct KeyGuard {
            HKEY key;
            ~KeyGuard() { if (key) RegCloseKey(key); }
        } guard{ hProfileList };
        
        // Create or open the SID subkey
        HKEY hUserProfile = nullptr;
        DWORD disposition = 0;
        result = RegCreateKeyExW(
            hProfileList,
            sid.c_str(),
            0,
            nullptr,
            REG_OPTION_NON_VOLATILE,
            KEY_WRITE,
            nullptr,
            &hUserProfile,
            &disposition);
        
        if (result != ERROR_SUCCESS) {
            logger->LogWinError(L"RegCreateKeyEx (User SID)", result, L"RegisterProfileInRegistry");
            OwLog::Error(L"Failed to create/open user profile key: " + std::to_wstring(result), L"RegisterProfileInRegistry");
            return false;
        }
        
        KeyGuard userGuard{ hUserProfile };
        
        if (disposition == REG_CREATED_NEW_KEY) {
            logger->Success(L"Created new profile registry key for SID: " + sid, L"RegisterProfileInRegistry");
        } else {
            logger->Info(L"Opened existing profile registry key for SID: " + sid, L"RegisterProfileInRegistry");
        }
        
        // Set ProfileImagePath (REG_EXPAND_SZ to support %SystemDrive% etc.)
        result = RegSetValueExW(
            hUserProfile,
            L"ProfileImagePath",
            0,
            REG_EXPAND_SZ,
            reinterpret_cast<const BYTE*>(profilePath.c_str()),
            static_cast<DWORD>((profilePath.length() + 1) * sizeof(wchar_t)));
        
        if (result != ERROR_SUCCESS) {
            logger->LogWinError(L"RegSetValueEx (ProfileImagePath)", result, L"RegisterProfileInRegistry");
            OwLog::Error(L"Failed to set ProfileImagePath: " + std::to_wstring(result), L"RegisterProfileInRegistry");
            return false;
        }
        
        logger->Success(L"Set ProfileImagePath: " + profilePath, L"RegisterProfileInRegistry");
        
        // Set State = 0 (profile is valid and loaded)
        DWORD state = 0;
        result = RegSetValueExW(
            hUserProfile,
            L"State",
            0,
            REG_DWORD,
            reinterpret_cast<const BYTE*>(&state),
            sizeof(DWORD));
        
        if (result == ERROR_SUCCESS) {
            logger->Debug(L"Set State = 0", L"RegisterProfileInRegistry");
        }
        
        // Set RefCount = 0 (profile is not currently in use)
        DWORD refCount = 0;
        result = RegSetValueExW(
            hUserProfile,
            L"RefCount",
            0,
            REG_DWORD,
            reinterpret_cast<const BYTE*>(&refCount),
            sizeof(DWORD));
        
        if (result == ERROR_SUCCESS) {
            logger->Debug(L"Set RefCount = 0", L"RegisterProfileInRegistry");
        }
        
        // Set Flags = 0 (normal profile)
        DWORD flags = 0;
        result = RegSetValueExW(
            hUserProfile,
            L"Flags",
            0,
            REG_DWORD,
            reinterpret_cast<const BYTE*>(&flags),
            sizeof(DWORD));
        
        if (result == ERROR_SUCCESS) {
            logger->Debug(L"Set Flags = 0", L"RegisterProfileInRegistry");
        }

        // Set FullProfile = 1
        // Windows ProfSvc requires this to be 1 to treat the entry as a
        // fully-initialised profile.  Without it, ProfSvc marks the profile
        // as temporary (State = 0x8000) the first time the user logs in.
        DWORD fullProfile = 1;
        RegSetValueExW(
            hUserProfile,
            L"FullProfile",
            0,
            REG_DWORD,
            reinterpret_cast<const BYTE*>(&fullProfile),
            sizeof(DWORD));
        logger->Debug(L"Set FullProfile = 1", L"RegisterProfileInRegistry");

        // Write the binary Sid value.
        // ProfSvc reads this for fast SID lookup; without it the service falls
        // back to parsing the key name which can fail and trigger a temp profile.
        PSID pSid = nullptr;
        if (ConvertStringSidToSidW(sid.c_str(), &pSid) && pSid) {
            DWORD sidLen = GetLengthSid(pSid);
            RegSetValueExW(
                hUserProfile,
                L"Sid",
                0,
                REG_BINARY,
                reinterpret_cast<const BYTE*>(pSid),
                sidLen);
            LocalFree(pSid);
            logger->Debug(L"Set Sid (binary)", L"RegisterProfileInRegistry");
        } else {
            logger->Warn(L"Could not convert SID string to binary", L"RegisterProfileInRegistry");
        }

        // Zero-out the timestamp fields so ProfSvc fills them on first login.
        DWORD zero = 0;
        RegSetValueExW(hUserProfile, L"LocalProfileLoadTimeLow",  0, REG_DWORD, reinterpret_cast<const BYTE*>(&zero), sizeof(DWORD));
        RegSetValueExW(hUserProfile, L"LocalProfileLoadTimeHigh", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&zero), sizeof(DWORD));
        RegSetValueExW(hUserProfile, L"ProfileLoadTimeLow",       0, REG_DWORD, reinterpret_cast<const BYTE*>(&zero), sizeof(DWORD));
        RegSetValueExW(hUserProfile, L"ProfileLoadTimeHigh",      0, REG_DWORD, reinterpret_cast<const BYTE*>(&zero), sizeof(DWORD));
        logger->Debug(L"Initialised profile timestamp values to 0", L"RegisterProfileInRegistry");

        OwLog::Success(L"Profile registered in registry: " + username + L" -> " + profilePath, L"RegisterProfileInRegistry");
        logger->Success(L"Profile registration complete", L"RegisterProfileInRegistry");

        return true;
    }

    // =========================================================================
    // CleanupConflictingProfileEntries - Remove orphaned SID entries
    // =========================================================================

    /// <summary>
    /// Scans ProfileList for SID entries (other than targetSid) whose
    /// ProfileImagePath points to the same folder as targetProfilePath.
    /// Removes those orphaned entries so ProfSvc won't see a conflict
    /// and create a .COMPUTERNAME suffixed directory.
    /// </summary>
    bool CleanupConflictingProfileEntries(
        const std::wstring& targetSid,
        const std::wstring& targetProfilePath)
    {
        auto* logger = OpLogger::UserAccount();
        logger->Info(L"Scanning for conflicting ProfileList entries...", L"CleanupConflicting");
        logger->Debug(L"  Target SID: " + targetSid, L"CleanupConflicting");
        logger->Debug(L"  Target path: " + targetProfilePath, L"CleanupConflicting");

        HKEY hProfileList = nullptr;
        LONG result = RegOpenKeyExW(
            HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList",
            0,
            KEY_READ | KEY_WRITE,
            &hProfileList);

        if (result != ERROR_SUCCESS) {
            logger->Error(L"Failed to open ProfileList key: " + std::to_wstring(result), L"CleanupConflicting");
            return false;
        }

        struct KeyGuard {
            HKEY key;
            ~KeyGuard() { if (key) RegCloseKey(key); }
        } guard{ hProfileList };

        // Normalise target path for comparison (lowercase, no trailing slash)
        std::wstring targetLower = targetProfilePath;
        std::ranges::transform(targetLower, targetLower.begin(), ::towlower);
        while (!targetLower.empty() && (targetLower.back() == L'\\' || targetLower.back() == L'/'))
            targetLower.pop_back();

        std::vector<std::wstring> conflictingSids;

        DWORD index = 0;
        wchar_t sidName[256];

        while (true) {
            DWORD sidNameLen = _countof(sidName);
            if (RegEnumKeyExW(hProfileList, index++, sidName, &sidNameLen,
                nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;

            // Only check user SIDs
            if (wcsncmp(sidName, L"S-1-5-21-", 9) != 0) continue;

            // Skip our own SID
            if (_wcsicmp(sidName, targetSid.c_str()) == 0) continue;

            HKEY hSubKey = nullptr;
            if (RegOpenKeyExW(hProfileList, sidName, 0, KEY_READ, &hSubKey) != ERROR_SUCCESS)
                continue;

            wchar_t pathBuf[MAX_PATH] = {};
            DWORD pathLen = sizeof(pathBuf);
            DWORD pathType = 0;

            if (RegQueryValueExW(hSubKey, L"ProfileImagePath", nullptr, &pathType,
                reinterpret_cast<LPBYTE>(pathBuf), &pathLen) == ERROR_SUCCESS) {

                std::wstring pathStr;
                if (pathType == REG_EXPAND_SZ) {
                    wchar_t expanded[MAX_PATH] = {};
                    if (ExpandEnvironmentStringsW(pathBuf, expanded, MAX_PATH) > 0)
                        pathStr = expanded;
                    else
                        pathStr = pathBuf;
                } else {
                    pathStr = pathBuf;
                }

                // Normalise for comparison
                std::wstring pathLower = pathStr;
                std::ranges::transform(pathLower, pathLower.begin(), ::towlower);
                while (!pathLower.empty() && (pathLower.back() == L'\\' || pathLower.back() == L'/'))
                    pathLower.pop_back();

                if (pathLower == targetLower) {
                    conflictingSids.emplace_back(sidName);
                    logger->Warn(L"Found conflicting SID: " + std::wstring(sidName)
                        + L" -> " + pathStr, L"CleanupConflicting");
                }
            }

            RegCloseKey(hSubKey);
        }

        if (conflictingSids.empty()) {
            logger->Info(L"No conflicting ProfileList entries found", L"CleanupConflicting");
            return true;
        }

        // Delete conflicting entries
        int removed = 0;
        for (const auto& sid : conflictingSids) {
            LONG delResult = RegDeleteTreeW(hProfileList, sid.c_str());
            if (delResult == ERROR_SUCCESS) {
                removed++;
                logger->Success(L"Removed conflicting entry: " + sid, L"CleanupConflicting");
                OwLog::Success(L"Removed orphaned ProfileList entry: " + sid, L"CleanupConflicting");
            } else {
                logger->Error(L"Failed to remove conflicting entry " + sid
                    + L": " + std::to_wstring(delResult), L"CleanupConflicting");
            }
        }

        logger->Info(L"Cleanup complete: removed " + std::to_wstring(removed) + L"/"
            + std::to_wstring(conflictingSids.size()) + L" conflicting entries", L"CleanupConflicting");

        return removed == static_cast<int>(conflictingSids.size());
    }

    // =========================================================================
    // VerifyAndFixProfilePath - Detect and repair .SUFFIX folders
    // =========================================================================

    /// <summary>
    /// After profile registration, verifies that Windows did not create a
    /// .COMPUTERNAME (e.g. .MDORLY) suffixed folder.  If it did, renames the
    /// suffixed folder to the intended path and updates the registry.
    /// </summary>
    bool VerifyAndFixProfilePath(
        const std::wstring& targetSid,
        const std::wstring& expectedProfilePath)
    {
        auto* logger = OpLogger::UserAccount();
        logger->Info(L"Verifying profile path for SID: " + targetSid, L"VerifyAndFixProfilePath");

        auto containsNtUserDat = [](const std::wstring& path) -> bool {
            if (path.empty()) return false;
            std::wstring lower = path;
            std::ranges::transform(lower, lower.begin(), ::towlower);
            return lower.find(L"ntuser.dat") != std::wstring::npos;
        };

        auto narrowToWide = [](const std::string& text) -> std::wstring {
            return std::wstring(text.begin(), text.end());
        };

        auto logFilesystemError = [&](const std::wstring& operation, const std::filesystem::filesystem_error& fe) {
            const std::wstring path1 = fe.path1().empty() ? L"<none>" : fe.path1().wstring();
            const std::wstring path2 = fe.path2().empty() ? L"<none>" : fe.path2().wstring();
            const std::wstring message = narrowToWide(fe.what());

            logger->Error(operation + L" failed. code=" + std::to_wstring(fe.code().value())
                + L", path1=" + path1 + L", path2=" + path2 + L", error=" + message,
                L"VerifyAndFixProfilePath");

            if (containsNtUserDat(path1) || containsNtUserDat(path2) || containsNtUserDat(message)) {
                logger->Warn(L"Potential lock on NTUSER.DAT detected during profile path repair.", L"VerifyAndFixProfilePath");
                OwLog::Warn(L"Potential NTUSER.DAT lock while repairing profile path", L"VerifyAndFixProfilePath");
            }

            OwLog::Error(operation + L" failed for profile path repair", L"VerifyAndFixProfilePath");
        };

        // 1. Read the actual ProfileImagePath from the registry for our SID
        std::wstring keyPath = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList\\" + targetSid;
        HKEY hKey = nullptr;
        LONG result = RegOpenKeyExW(HKEY_LOCAL_MACHINE, keyPath.c_str(), 0, KEY_READ | KEY_WRITE, &hKey);
        if (result != ERROR_SUCCESS) {
            logger->Warn(L"Cannot open ProfileList entry for verification", L"VerifyAndFixProfilePath");
            return false;
        }

        struct KeyGuard {
            HKEY key;
            ~KeyGuard() { if (key) RegCloseKey(key); }
        } guard{ hKey };

        wchar_t actualPathBuf[MAX_PATH] = {};
        DWORD pathLen = sizeof(actualPathBuf);
        DWORD pathType = 0;

        if (RegQueryValueExW(hKey, L"ProfileImagePath", nullptr, &pathType,
            reinterpret_cast<LPBYTE>(actualPathBuf), &pathLen) != ERROR_SUCCESS) {
            logger->Warn(L"Cannot read ProfileImagePath for verification", L"VerifyAndFixProfilePath");
            return false;
        }

        std::wstring actualPath;
        if (pathType == REG_EXPAND_SZ) {
            wchar_t expanded[MAX_PATH] = {};
            if (ExpandEnvironmentStringsW(actualPathBuf, expanded, MAX_PATH) > 0)
                actualPath = expanded;
            else
                actualPath = actualPathBuf;
        } else {
            actualPath = actualPathBuf;
        }

        // 2. Check if the actual path matches the expected path (case-insensitive)
        if (_wcsicmp(actualPath.c_str(), expectedProfilePath.c_str()) == 0) {
            logger->Success(L"Profile path matches expected: " + actualPath, L"VerifyAndFixProfilePath");
            return true;
        }

        // 3. Mismatch detected - likely a .SUFFIX folder was created
        logger->Warn(L"PROFILE PATH MISMATCH DETECTED!", L"VerifyAndFixProfilePath");
        logger->Warn(L"  Expected: " + expectedProfilePath, L"VerifyAndFixProfilePath");
        logger->Warn(L"  Actual:   " + actualPath, L"VerifyAndFixProfilePath");
        OwLog::Warn(L"Profile path mismatch: expected " + expectedProfilePath
            + L" but got " + actualPath, L"VerifyAndFixProfilePath");

        // 4. Also scan disk for .SUFFIX folders even if registry looks fine
        std::filesystem::path expectedDir(expectedProfilePath);
        std::wstring baseName = expectedDir.filename().wstring();
        std::filesystem::path parentDir = expectedDir.parent_path();

        std::wstring suffixedPath;
        try {
            for (const auto& entry : std::filesystem::directory_iterator(parentDir)) {
                if (!entry.is_directory()) continue;
                std::wstring folderName = entry.path().filename().wstring();

                // Match folders like "username.MACHINENAME" or "username.DOMAIN"
                if (folderName.length() > baseName.length() &&
                    _wcsnicmp(folderName.c_str(), baseName.c_str(), baseName.length()) == 0 &&
                    folderName[baseName.length()] == L'.') {
                    suffixedPath = entry.path().wstring();
                    logger->Warn(L"Found suffixed folder on disk: " + suffixedPath, L"VerifyAndFixProfilePath");
                    break;
                }
            }
        } catch (const std::filesystem::filesystem_error& fe) {
            logFilesystemError(L"Scan for suffixed folders", fe);
        } catch (const std::exception& e) {
            logger->Error(L"Error scanning for suffixed folders: " + narrowToWide(e.what()), L"VerifyAndFixProfilePath");
            OwLog::Error(L"Error scanning for suffixed folders", L"VerifyAndFixProfilePath");
        }

        // 5. Attempt repair: rename the suffixed folder to the intended name
        std::wstring folderToRename = suffixedPath.empty() ? actualPath : suffixedPath;

        if (!std::filesystem::exists(folderToRename)) {
            logger->Error(L"Suffixed folder does not exist: " + folderToRename, L"VerifyAndFixProfilePath");
            return false;
        }

        if (std::filesystem::exists(expectedProfilePath)) {
            // Expected path already exists - merge recursively then remove source
            logger->Info(L"Expected path exists, merging suffixed folder contents...", L"VerifyAndFixProfilePath");
            try {
                std::filesystem::copy(
                    folderToRename,
                    expectedProfilePath,
                    std::filesystem::copy_options::recursive |
                    std::filesystem::copy_options::skip_existing);

                std::filesystem::remove_all(folderToRename);
                logger->Success(L"Merged suffixed folder into expected path (recursive)", L"VerifyAndFixProfilePath");
            } catch (const std::filesystem::filesystem_error& fe) {
                logFilesystemError(L"Merge suffixed folder", fe);
                return false;
            } catch (const std::exception& e) {
                logger->Error(L"Failed to merge suffixed folder: " + narrowToWide(e.what()), L"VerifyAndFixProfilePath");
                OwLog::Error(L"Failed to merge suffixed folder", L"VerifyAndFixProfilePath");
                return false;
            }
        } else {
            // Simple rename
            try {
                std::filesystem::rename(folderToRename, expectedProfilePath);
                logger->Success(L"Renamed " + folderToRename + L" -> " + expectedProfilePath, L"VerifyAndFixProfilePath");
                OwLog::Success(L"Fixed suffixed folder: " + folderToRename + L" -> " + expectedProfilePath, L"VerifyAndFixProfilePath");
            } catch (const std::filesystem::filesystem_error& fe) {
                logFilesystemError(L"Rename suffixed folder", fe);

                // Rename failed - try MoveFileExW with write-through flag
                if (!MoveFileExW(folderToRename.c_str(), expectedProfilePath.c_str(), MOVEFILE_WRITE_THROUGH)) {
                    const DWORD lastError = GetLastError();
                    logger->Error(L"MoveFileExW fallback failed: " + std::to_wstring(lastError), L"VerifyAndFixProfilePath");
                    OwLog::Error(L"MoveFileExW fallback failed: " + std::to_wstring(lastError), L"VerifyAndFixProfilePath");
                    return false;
                }
                logger->Success(L"MoveFileExW fallback succeeded: " + folderToRename + L" -> " + expectedProfilePath, L"VerifyAndFixProfilePath");
                OwLog::Success(L"MoveFileExW fallback succeeded for profile path repair", L"VerifyAndFixProfilePath");
            } catch (const std::exception& e) {
                logger->Error(L"Rename failed with unexpected error: " + narrowToWide(e.what()), L"VerifyAndFixProfilePath");
                OwLog::Error(L"Rename failed with unexpected error", L"VerifyAndFixProfilePath");
                return false;
            }
        }

        // 6. Update registry to point to the correct path
        result = RegSetValueExW(
            hKey,
            L"ProfileImagePath",
            0,
            REG_EXPAND_SZ,
            reinterpret_cast<const BYTE*>(expectedProfilePath.c_str()),
            static_cast<DWORD>((expectedProfilePath.length() + 1) * sizeof(wchar_t)));

        if (result == ERROR_SUCCESS) {
            logger->Success(L"Registry updated to correct path: " + expectedProfilePath, L"VerifyAndFixProfilePath");
        } else {
            logger->Error(L"Failed to update registry: " + std::to_wstring(result), L"VerifyAndFixProfilePath");
            return false;
        }

        return true;
    }

} // namespace MigrationTool

// ============================================================================
// UserManifest.cpp - User Profile Manifest Implementation
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "../header/UserManifest.hpp"
#include "../header/UserAccountManager.hpp"
#include "../header/Logging.hpp"
#include "../header/OperationLogger.hpp"
#include <Windows.h>
#include <lm.h>
#include <Sddl.h>
#include <wincrypt.h>
#include <VersionHelpers.h>
#include <algorithm>
#include <locale>
#include <codecvt>
#include <iomanip>
#include <set>
#include <functional>
#include <memory>

#pragma comment(lib, "netapi32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "crypt32.lib")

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

        // Determine which password to use
        const std::wstring& passwordToUse = accountPassword.empty() ? L"" : accountPassword;
        bool usingProvidedPassword = !accountPassword.empty();
        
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
            result.profilePath = GetOrCreateProfilePath(username);
            logger->Info(L"Profile path: " + result.profilePath, L"ForceCreateUser");

            // Add to Administrators if requested and not already
            if (makeAdmin) {
                logger->Info(L"Adding existing user to Administrators group...", L"ForceCreateUser");
                LOCALGROUP_MEMBERS_INFO_3 member = {};
                member.lgrmi3_domainandname = const_cast<LPWSTR>(username.c_str());
                
                NET_API_STATUS groupStatus = NetLocalGroupAddMembers(
                    nullptr, L"Administrators", 3,
                    reinterpret_cast<LPBYTE>(&member), 1);
                
                if (groupStatus == NERR_Success) {
                    logger->Success(L"User added to Administrators group", L"ForceCreateUser");
                } else if (groupStatus == ERROR_MEMBER_IN_ALIAS) {
                    logger->Info(L"User already in Administrators group", L"ForceCreateUser");
                } else {
                    logger->LogNetApiError(L"NetLocalGroupAddMembers (Administrators)", groupStatus, L"ForceCreateUser");
                }
                
                OwLog::Success(L"User is/was added to Administrators", L"UserManifest");
            }

            scope.SetSuccess(true);
            scope.AddDetail(L"User existed, SID=" + result.sid);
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
                    result.passwordUsed = DEFAULT_COMPLEX_PASSWORD;
                    logger->Info(L"User created with temporary password", L"ForceCreateUser");
                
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

            // Get the new user's SID immediately via LookupAccountName
            logger->Debug(L"Getting new user SID...", L"ForceCreateUser");
            result.sid = GetExistingUserSid(username);
            
            if (result.sid.empty()) {
                logger->Warn(L"Could not retrieve SID immediately - waiting 1 second for SAM update...", L"ForceCreateUser");
                OwLog::Warn(L"Could not retrieve SID for new user - will retry", L"UserManifest");
                Sleep(1000);  // Wait for SAM to update
                result.sid = GetExistingUserSid(username);
            }
            
            logger->Info(L"New user SID: " + result.sid, L"ForceCreateUser");
            OwLog::Info(L"New user SID: " + result.sid, L"UserManifest");

            // Add to Users group
            logger->Debug(L"Adding user to Users group...", L"ForceCreateUser");
            LOCALGROUP_MEMBERS_INFO_3 member = {};
            member.lgrmi3_domainandname = const_cast<LPWSTR>(username.c_str());
            NET_API_STATUS usersGroupStatus = NetLocalGroupAddMembers(nullptr, L"Users", 3,
                reinterpret_cast<LPBYTE>(&member), 1);
            
            if (usersGroupStatus == NERR_Success || usersGroupStatus == ERROR_MEMBER_IN_ALIAS) {
                logger->Success(L"User added to Users group", L"ForceCreateUser");
            } else {
                logger->LogNetApiError(L"NetLocalGroupAddMembers (Users)", usersGroupStatus, L"ForceCreateUser");
            }

            // Add to Administrators if requested
            if (makeAdmin) {
                logger->Info(L"Adding user to Administrators group...", L"ForceCreateUser");
                NET_API_STATUS groupStatus = NetLocalGroupAddMembers(
                    nullptr, L"Administrators", 3,
                    reinterpret_cast<LPBYTE>(&member), 1);
                
                if (groupStatus == NERR_Success) {
                    logger->Success(L"User added to Administrators group", L"ForceCreateUser");
                    OwLog::Success(L"User added to Administrators group", L"UserManifest");
                } else if (groupStatus == ERROR_MEMBER_IN_ALIAS) {
                    logger->Info(L"User already in Administrators group", L"ForceCreateUser");
                    OwLog::Info(L"User already in Administrators group", L"UserManifest");
                } else {
                    logger->LogNetApiError(L"NetLocalGroupAddMembers (Administrators)", groupStatus, L"ForceCreateUser");
                    OwLog::Warn(L"Failed to add to Administrators: " + 
                        std::to_wstring(groupStatus), L"UserManifest");
                }
            }

            // Wait for profile to be created
            logger->Info(L"Waiting 2 seconds for profile initialization...", L"ForceCreateUser");
            OwLog::Info(L"Waiting for profile initialization...", L"UserManifest");
            Sleep(2000);
            
            logger->Debug(L"Getting/creating profile path...", L"ForceCreateUser");
            result.profilePath = GetOrCreateProfilePath(username);
            logger->Info(L"Profile path: " + result.profilePath, L"ForceCreateUser");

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
                result.profilePath = GetOrCreateProfilePath(username);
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

    std::wstring GetOrCreateProfilePath(const std::wstring& username) {
        // Check registry for existing profile path
        HKEY hKey;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList",
            0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            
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
                    wchar_t profilePath[MAX_PATH] = {0};
                    DWORD pathLen = sizeof(profilePath);
                    DWORD pathType = 0;
                    
                    if (RegQueryValueExW(hSubKey, L"ProfileImagePath", nullptr, &pathType,
                        reinterpret_cast<LPBYTE>(profilePath), &pathLen) == ERROR_SUCCESS) {
                        
                        // Handle REG_EXPAND_SZ (environment variables like %SystemDrive%)
                        std::wstring pathStr;
                        if (pathType == REG_EXPAND_SZ) {
                            wchar_t expandedPath[MAX_PATH] = {0};
                            DWORD expandResult = ExpandEnvironmentStringsW(profilePath, expandedPath, MAX_PATH);
                            if (expandResult > 0 && expandResult <= MAX_PATH) {
                                pathStr = expandedPath;
                            } else {
                                pathStr = profilePath;
                            }
                        } else {
                            pathStr = profilePath;
                        }
                        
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
        std::wstring defaultPath = L"C:\\Users\\" + username;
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
        
        OwLog::Success(L"Profile registered in registry: " + username + L" -> " + profilePath, L"RegisterProfileInRegistry");
        logger->Success(L"Profile registration complete", L"RegisterProfileInRegistry");
        
        return true;
    }

    // =========================================================================
    // Enhanced Manifest Functions
    // =========================================================================

    UserManifest UserManifestManager::CreateFromUserWithIntegrity(
        const std::wstring& username,
        const std::wstring& stagingPath,
        const ExportSettings& settings)
    {
        // Start with basic manifest
        UserManifest manifest = CreateFromUser(username);
        manifest.settings = settings;
        
        // Calculate integrity for each folder
        std::wstring filesPath = stagingPath;
        if (!filesPath.empty() && filesPath.back() != L'\\') {
            filesPath += L'\\';
        }
        filesPath += L"Files\\";

        const std::vector<std::pair<std::wstring, bool>> folders = {
            {L"Documents", settings.includeDocuments},
            {L"Desktop", settings.includeDesktop},
            {L"Downloads", settings.includeDownloads},
            {L"Pictures", settings.includePictures},
            {L"Videos", settings.includeVideos},
            {L"Music", settings.includeMusic},
            {L"AppData\\Roaming", settings.includeAppDataRoaming},
            {L"AppData\\Local", settings.includeAppDataLocal},
            {L"AppData\\LocalLow", settings.includeAppDataLocalLow},
            {L"Favorites", settings.includeFavorites},
            {L"Contacts", settings.includeContacts},
            {L"Saved Games", settings.includeSavedGames},
            {L"Links", settings.includeLinks},
            {L"Searches", settings.includeSearches}
        };

        uint64_t totalSize = 0;
        uint64_t totalFiles = 0;
        uint64_t totalDirs = 0;

        for (const auto& [folderName, included] : folders) {
            if (!included) continue;

            std::wstring folderPath = filesPath + folderName;
            if (std::filesystem::exists(folderPath)) {
                FolderIntegrityInfo info = IntegrityVerifier::CalculateFolderIntegrity(
                    folderPath, folderName);
                info.relativePath = L"Files\\" + folderName;
                info.included = true;

                manifest.integrity.folders[folderName] = info;

                totalSize += info.uncompressedSize;
                totalFiles += info.fileCount;
                totalDirs += info.directoryCount;

                OwLog::Debug(L"Integrity: " + folderName + 
                    L" - " + std::to_wstring(info.fileCount) + L" files, " +
                    std::to_wstring(info.uncompressedSize / 1024 / 1024) + L" MB",
                    L"UserManifest");
            }
        }

        // Set totals
        manifest.integrity.totalUncompressedSize = totalSize;
        manifest.integrity.totalFileCount = totalFiles;
        manifest.integrity.totalDirectoryCount = totalDirs;
        manifest.profileSizeBytes = totalSize;
        manifest.fileCount = totalFiles;

        // Calculate global checksum
        manifest.integrity.globalChecksum = IntegrityVerifier::CalculateDirectoryChecksum(filesPath);

        OwLog::Success(L"Integrity manifest created: " +
            std::to_wstring(totalFiles) + L" files, " +
            std::to_wstring(totalSize / 1024 / 1024) + L" MB total",
            L"UserManifest");

        return manifest;
    }

    OwResult UserManifestManager::ValidateIntegrity(
        const UserManifest& manifest,
        const std::wstring& restoredPath,
        ImportResult& result)
    {
        OwLog::Info(L"Validating import integrity...", L"UserManifest");

        result.expectedSize = manifest.integrity.totalUncompressedSize;
        result.actualSize = IntegrityVerifier::GetDirectorySize(restoredPath);
        result.sizeDifference = static_cast<int64_t>(result.actualSize) - 
            static_cast<int64_t>(result.expectedSize);

        // Size check (allow 1% tolerance for metadata differences)
        double tolerance = 0.01;
        double sizeDiff = std::abs(static_cast<double>(result.sizeDifference)) / 
            static_cast<double>(result.expectedSize);

        if (sizeDiff > tolerance && result.expectedSize > 0) {
            std::wstring error = L"SIZE MISMATCH! Expected: " +
                std::to_wstring(result.expectedSize / 1024 / 1024) + L" MB, Got: " +
                std::to_wstring(result.actualSize / 1024 / 1024) + L" MB (Diff: " +
                std::to_wstring(result.sizeDifference / 1024 / 1024) + L" MB)";
            
            OwLog::Error(error, L"UserManifest");
            result.warnings.push_back(error);
            result.integrityPassed = false;

            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE, error, L"UserManifest") };
        }

        // Verify each folder
        for (const auto& [folderName, expected] : manifest.integrity.folders) {
            if (!expected.included) continue;

            std::wstring folderPath = restoredPath + L"\\" + folderName;
            std::wstring errorMsg;

            if (!IntegrityVerifier::VerifyFolderIntegrity(folderPath, expected, errorMsg)) {
                result.warnings.push_back(errorMsg);
                OwLog::Warn(errorMsg, L"UserManifest");
            }
        }

        // File count check
        uint64_t actualFiles = IntegrityVerifier::CountFiles(restoredPath);
        if (actualFiles < manifest.integrity.totalFileCount) {
            std::wstring warning = L"File count mismatch: Expected " +
                std::to_wstring(manifest.integrity.totalFileCount) +
                L", Got " + std::to_wstring(actualFiles);
            result.warnings.push_back(warning);
            OwLog::Warn(warning, L"UserManifest");
        }

        result.filesRestored = actualFiles;
        result.bytesRestored = result.actualSize;
        result.integrityPassed = result.warnings.empty();

        if (result.integrityPassed) {
            OwLog::Success(L"Integrity verification PASSED: " +
                std::to_wstring(actualFiles) + L" files, " +
                std::to_wstring(result.actualSize / 1024 / 1024) + L" MB",
                L"UserManifest");
        } else {
            OwLog::Warn(L"Integrity verification completed with " +
                std::to_wstring(result.warnings.size()) + L" warnings",
                L"UserManifest");
        }

        return { true, {} };
    }

    OwResult UserManifestManager::WriteIntegrityData(
        const IntegrityManifest& integrity,
        const std::wstring& directoryPath)
    {
        std::wstring filePath = directoryPath;
        if (!filePath.empty() && filePath.back() != L'\\') {
            filePath += L'\\';
        }
        filePath += INTEGRITY_FILENAME;

        try {
            std::wofstream file(filePath, std::ios::out | std::ios::trunc);
            if (!file.is_open()) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::GENERIC_FAILURE,
                    L"Cannot create integrity file",
                    L"UserManifest") };
            }

            file << L"; OpenWizz Integrity Data\n";
            file << L"[Global]\n";
            file << L"TotalUncompressedSize=" << integrity.totalUncompressedSize << L"\n";
            file << L"TotalCompressedSize=" << integrity.totalCompressedSize << L"\n";
            file << L"TotalFileCount=" << integrity.totalFileCount << L"\n";
            file << L"TotalDirectoryCount=" << integrity.totalDirectoryCount << L"\n";
            file << L"GlobalChecksum=" << integrity.globalChecksum << L"\n";

            file << L"\n[Folders]\n";
            file << L"Count=" << integrity.folders.size() << L"\n";

            int idx = 0;
            for (const auto& [name, info] : integrity.folders) {
                file << L"\n[Folder" << idx << L"]\n";
                file << L"Name=" << info.folderName << L"\n";
                file << L"RelativePath=" << info.relativePath << L"\n";
                file << L"Size=" << info.uncompressedSize << L"\n";
                file << L"FileCount=" << info.fileCount << L"\n";
                file << L"DirectoryCount=" << info.directoryCount << L"\n";
                file << L"Checksum=" << info.checksum << L"\n";
                file << L"Included=" << (info.included ? L"1" : L"0") << L"\n";
                idx++;
            }

            file.close();
            return { true, {} };
        }
        catch (const std::exception& e) {
            std::string what = e.what();
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                std::wstring(what.begin(), what.end()),
                L"UserManifest") };
        }
    }

    OwResult UserManifestManager::ReadIntegrityData(
        const std::wstring& filePath,
        IntegrityManifest& integrity)
    {
        try {
            std::wifstream file(filePath);
            if (!file.is_open()) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::PATH_INVALID,
                    L"Integrity file not found",
                    L"UserManifest") };
            }

            std::wstringstream buffer;
            buffer << file.rdbuf();
            std::wstring content = buffer.str();
            file.close();

            integrity.totalUncompressedSize = _wtoi64(
                ReadINIValue(content, L"Global", L"TotalUncompressedSize", L"0").c_str());
            integrity.totalCompressedSize = _wtoi64(
                ReadINIValue(content, L"Global", L"TotalCompressedSize", L"0").c_str());
            integrity.totalFileCount = _wtoi64(
                ReadINIValue(content, L"Global", L"TotalFileCount", L"0").c_str());
            integrity.totalDirectoryCount = _wtoi64(
                ReadINIValue(content, L"Global", L"TotalDirectoryCount", L"0").c_str());
            integrity.globalChecksum = ReadINIValue(content, L"Global", L"GlobalChecksum");

            int folderCount = _wtoi(ReadINIValue(content, L"Folders", L"Count", L"0").c_str());

            for (int i = 0; i < folderCount; i++) {
                std::wstring section = L"Folder" + std::to_wstring(i);
                FolderIntegrityInfo info;
                
                info.folderName = ReadINIValue(content, section, L"Name");
                info.relativePath = ReadINIValue(content, section, L"RelativePath");
                info.uncompressedSize = _wtoi64(ReadINIValue(content, section, L"Size", L"0").c_str());
                info.fileCount = _wtoi64(ReadINIValue(content, section, L"FileCount", L"0").c_str());
                info.directoryCount = _wtoi64(ReadINIValue(content, section, L"DirectoryCount", L"0").c_str());
                info.checksum = ReadINIValue(content, section, L"Checksum");
                info.included = ParseBool(ReadINIValue(content, section, L"Included", L"0"));

                if (!info.folderName.empty()) {
                    integrity.folders[info.folderName] = info;
                }
            }

            return { true, {} };
        }
        catch (const std::exception& e) {
            std::string what = e.what();
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                std::wstring(what.begin(), what.end()),
                L"UserManifest") };
        }
    }

    // =========================================================================
    // Existing Implementation (unchanged)
    // =========================================================================

    UserManifest UserManifestManager::CreateFromUser(const std::wstring& username) {
        UserManifest manifest;
        
        manifest.username = username;
        manifest.exportTimestamp = std::time(nullptr);
        manifest.exportVersion = L"2.5.0";
        manifest.sourceComputerName = GetComputerName();
        manifest.sourceWindowsVersion = GetWindowsVersion();
        manifest.isLocalAccount = true;
        
        // Get user info from Windows API
        USER_INFO_2* pUserInfo = nullptr;
        NET_API_STATUS status = NetUserGetInfo(
            nullptr,
            username.c_str(),
            2,
            reinterpret_cast<LPBYTE*>(&pUserInfo)
        );
        
        if (status == NERR_Success && pUserInfo) {
            manifest.fullName = pUserInfo->usri2_full_name ? pUserInfo->usri2_full_name : L"";
            manifest.description = pUserInfo->usri2_comment ? pUserInfo->usri2_comment : L"";
            NetApiBufferFree(pUserInfo);
        }
        
        // Get SID
        auto sidInfo = UserAccountManager::GetUserSid(username);
        if (sidInfo.valid) {
            manifest.originalSid = sidInfo.sidString;
            manifest.domainName = sidInfo.domainName;
        }
        
        // Get group memberships
        manifest.groups = GetUserGroups(username);
        manifest.isAdmin = IsUserAdmin(username);
        
        // Set account type based on groups
        if (manifest.isAdmin) {
            manifest.accountType = UserAccountType::Administrator;
        } else {
            manifest.accountType = UserAccountType::Standard;
        }
        
        // Check for other special groups
        for (const auto& group : manifest.groups) {
            if (_wcsicmp(group.c_str(), L"Power Users") == 0) {
                manifest.isPowerUser = true;
            }
        }
        
        OwLog::Info(L"Created manifest for user: " + username + 
            L" (Admin: " + (manifest.isAdmin ? L"Yes" : L"No") + L")", 
            L"UserManifest");
        
        return manifest;
    }

    std::vector<std::wstring> UserManifestManager::GetUserGroups(const std::wstring& username) {
        std::vector<std::wstring> groups;
        
        LPLOCALGROUP_USERS_INFO_0 pBuf = nullptr;
        DWORD entriesRead = 0;
        DWORD totalEntries = 0;
        
        NET_API_STATUS status = NetUserGetLocalGroups(
            nullptr,                       // Local computer
            username.c_str(),
            0,                              // Level 0
            LG_INCLUDE_INDIRECT,            // Include indirect memberships
            reinterpret_cast<LPBYTE*>(&pBuf),
            MAX_PREFERRED_LENGTH,
            &entriesRead,
            &totalEntries
        );
        
        if (status == NERR_Success && pBuf) {
            for (DWORD i = 0; i < entriesRead; i++) {
                if (pBuf[i].lgrui0_name) {
                    groups.push_back(pBuf[i].lgrui0_name);
                }
            }
            NetApiBufferFree(pBuf);
        }
        
        return groups;
    }

    bool UserManifestManager::IsUserAdmin(const std::wstring& username) {
        auto groups = GetUserGroups(username);
        
        for (const auto& group : groups) {
            if (_wcsicmp(group.c_str(), L"Administrators") == 0 ||
                _wcsicmp(group.c_str(), L"Administrateurs") == 0) {  // French
                return true;
            }
        }
        
        return false;
    }

    std::wstring UserManifestManager::GetComputerName() {
        wchar_t buffer[MAX_COMPUTERNAME_LENGTH + 1] = {0};
        DWORD size = MAX_COMPUTERNAME_LENGTH + 1;
        
        if (::GetComputerNameW(buffer, &size)) {
            return buffer;
        }
        return L"Unknown";
    }

    std::wstring UserManifestManager::GetWindowsVersion() {
        std::wstring version = L"Windows ";
        
        if (IsWindows10OrGreater()) {
            // Could be Windows 10 or 11
            OSVERSIONINFOEXW osvi = { sizeof(osvi) };
            
            // Try to get build number for Win10 vs Win11 distinction
            HKEY hKey;
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
                0, KEY_READ, &hKey) == ERROR_SUCCESS) {
                
                wchar_t buildStr[256] = {0};
                DWORD size = sizeof(buildStr);
                if (RegQueryValueExW(hKey, L"CurrentBuild", nullptr, nullptr,
                    reinterpret_cast<LPBYTE>(buildStr), &size) == ERROR_SUCCESS) {
                    
                    int build = _wtoi(buildStr);
                    if (build >= 22000) {
                        version += L"11";
                    } else {
                        version += L"10";
                    }
                    version += L" (Build " + std::wstring(buildStr) + L")";
                }
                RegCloseKey(hKey);
            }
        } else if (IsWindows8Point1OrGreater()) {
            version += L"8.1";
        } else if (IsWindows8OrGreater()) {
            version += L"8";
        } else if (IsWindows7OrGreater()) {
            version += L"7";
        } else {
            version += L"Unknown";
        }
        
        return version;
    }

    // =========================================================================
    // INI File Format
    // =========================================================================

    void UserManifestManager::WriteINISection(std::wofstream& file, const std::wstring& section) {
        file << L"\n[" << section << L"]\n";
    }

    void UserManifestManager::WriteINIValue(std::wofstream& file, 
        const std::wstring& key, const std::wstring& value) {
        file << key << L"=" << value << L"\n";
    }

    OwResult UserManifestManager::WriteManifestINI(
        const UserManifest& manifest,
        const std::wstring& directoryPath)
    {
        std::wstring filePath = directoryPath;
        if (!filePath.empty() && filePath.back() != L'\\') {
            filePath += L'\\';
        }
        filePath += MANIFEST_FILENAME;
        
        try {
            // Use standard wofstream - it writes UTF-8 on Windows by default
            std::wofstream file(filePath, std::ios::out | std::ios::trunc);
            if (!file.is_open()) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::GENERIC_FAILURE,
                    L"Cannot create manifest file: " + filePath,
                    L"UserManifest") };
            }
            
            // Don't write BOM - wofstream converts to UTF-8 anyway
            // The BOM we were writing was being converted to UTF-8 BOM (EF BB BF)
            
            // === Header ===
            file << L"; OpenWizz User Profile Manifest\n";
            file << L"; DO NOT MODIFY THIS FILE - Required for import\n";
            file << L"; Generated: " << manifest.exportTimestamp << L"\n";
            
            // === [Identity] Section ===
            WriteINISection(file, L"Identity");
            WriteINIValue(file, L"Username", manifest.username);
            WriteINIValue(file, L"FullName", manifest.fullName);
            WriteINIValue(file, L"Description", manifest.description);
            WriteINIValue(file, L"OriginalSID", manifest.originalSid);
            
            // === [AccountType] Section ===
            WriteINISection(file, L"AccountType");
            WriteINIValue(file, L"Type", std::to_wstring(static_cast<int>(manifest.accountType)));
            WriteINIValue(file, L"IsAdmin", manifest.isAdmin ? L"1" : L"0");
            WriteINIValue(file, L"IsPowerUser", manifest.isPowerUser ? L"1" : L"0");
            WriteINIValue(file, L"IsLocalAccount", manifest.isLocalAccount ? L"1" : L"0");
            WriteINIValue(file, L"DomainName", manifest.domainName);
            
            // === [Groups] Section ===
            WriteINISection(file, L"Groups");
            WriteINIValue(file, L"Count", std::to_wstring(manifest.groups.size()));
            for (size_t i = 0; i < manifest.groups.size(); i++) {
                WriteINIValue(file, L"Group" + std::to_wstring(i), manifest.groups[i]);
            }
            
            // === [Profile] Section ===
            WriteINISection(file, L"Profile");
            WriteINIValue(file, L"OriginalPath", manifest.originalProfilePath);
            WriteINIValue(file, L"SizeBytes", std::to_wstring(manifest.profileSizeBytes));
            WriteINIValue(file, L"FileCount", std::to_wstring(manifest.fileCount));
            
            // === [Export] Section ===
            WriteINISection(file, L"Export");
            WriteINIValue(file, L"Version", manifest.exportVersion);
            WriteINIValue(file, L"SourceComputer", manifest.sourceComputerName);
            WriteINIValue(file, L"SourceWindows", manifest.sourceWindowsVersion);
            WriteINIValue(file, L"Timestamp", std::to_wstring(manifest.exportTimestamp));
            
            // === [Content] Section ===
            WriteINISection(file, L"Content");
            WriteINIValue(file, L"HasWifiProfiles", manifest.hasWifiProfiles ? L"1" : L"0");
            WriteINIValue(file, L"HasRegistry", manifest.hasRegistry ? L"1" : L"0");
            WriteINIValue(file, L"HasDocuments", manifest.hasDocuments ? L"1" : L"0");
            WriteINIValue(file, L"HasDesktop", manifest.hasDesktop ? L"1" : L"0");
            WriteINIValue(file, L"HasDownloads", manifest.hasDownloads ? L"1" : L"0");
            WriteINIValue(file, L"HasAppData", manifest.hasAppData ? L"1" : L"0");
            WriteINIValue(file, L"HasPictures", manifest.hasPictures ? L"1" : L"0");
            WriteINIValue(file, L"HasVideos", manifest.hasVideos ? L"1" : L"0");
            WriteINIValue(file, L"HasMusic", manifest.hasMusic ? L"1" : L"0");
            
            // === [Checksums] Section ===
            WriteINISection(file, L"Checksums");
            WriteINIValue(file, L"ManifestChecksum", manifest.manifestChecksum);
            WriteINIValue(file, L"ArchiveChecksum", manifest.archiveChecksum);
            
            file.close();
            
            OwLog::Success(L"Manifest written: " + filePath, L"UserManifest");
            return { true, {} };
        }
        catch (const std::exception& e) {
            std::string what = e.what();
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                std::wstring(what.begin(), what.end()),
                L"UserManifest") };
        }
    }

    std::wstring UserManifestManager::ReadINIValue(
        const std::wstring& content,
        const std::wstring& section,
        const std::wstring& key,
        const std::wstring& defaultValue)
    {
        // Find section
        std::wstring sectionHeader = L"[" + section + L"]";
        size_t sectionPos = content.find(sectionHeader);
        if (sectionPos == std::wstring::npos) {
            return defaultValue;
        }
        
        // Find next section or end
        size_t nextSection = content.find(L"\n[", sectionPos + 1);
        std::wstring sectionContent = content.substr(
            sectionPos,
            nextSection == std::wstring::npos ? std::wstring::npos : nextSection - sectionPos
        );
        
        // Find key
        std::wstring keyPattern = L"\n" + key + L"=";
        size_t keyPos = sectionContent.find(keyPattern);
        if (keyPos == std::wstring::npos) {
            // Try without newline (might be first in section)
            keyPattern = key + L"=";
            keyPos = sectionContent.find(keyPattern);
            if (keyPos == std::wstring::npos) {
                return defaultValue;
            }
        } else {
            keyPos += 1; // Skip the newline
        }
        
        // Extract value
        size_t valueStart = keyPos + key.length() + 1; // +1 for '='
        size_t valueEnd = sectionContent.find(L"\n", valueStart);
        if (valueEnd == std::wstring::npos) {
            valueEnd = sectionContent.length();
        }
        
        std::wstring value = sectionContent.substr(valueStart, valueEnd - valueStart);
        
        // Trim carriage return if present
        if (!value.empty() && value.back() == L'\r') {
            value.pop_back();
        }
        
        return value;
    }

    bool UserManifestManager::ParseBool(const std::wstring& value) {
        return value == L"1" || 
               _wcsicmp(value.c_str(), L"true") == 0 ||
               _wcsicmp(value.c_str(), L"yes") == 0;
    }

    OwResult UserManifestManager::ReadManifestINI(
        const std::wstring& filePath,
        UserManifest& manifest)
    {
        try {
            // Validate manifest file size to prevent DoS
            constexpr uint64_t MAX_MANIFEST_SIZE = 50ULL * 1024 * 1024; // 50 MB
            std::error_code ec;
            auto fileSize = std::filesystem::file_size(filePath, ec);
            if (!ec && fileSize > MAX_MANIFEST_SIZE) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::INTERNAL_EXCEPTION,
                    L"Manifest file is too large (" + std::to_wstring(fileSize / 1024 / 1024) + L" MB). Maximum: 50 MB",
                    L"UserManifest") };
            }

            // Read file using standard wifstream - matches how wofstream writes
            std::wifstream file(filePath);
            if (!file.is_open()) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::PATH_INVALID,
                    L"Manifest file not found: " + filePath,
                    L"UserManifest") };
            }
            
            std::wstringstream buffer;
            buffer << file.rdbuf();
            std::wstring content = buffer.str();
            file.close();
            
            // Skip BOM if present (UTF-8 BOM would have been converted to single char)
            if (!content.empty() && (content[0] == L'\xFEFF' || content[0] == L'\xEF')) {
                content = content.substr(1);
            }
            
            // Parse [Identity]
            manifest.username = ReadINIValue(content, L"Identity", L"Username");
            manifest.fullName = ReadINIValue(content, L"Identity", L"FullName");
            manifest.description = ReadINIValue(content, L"Identity", L"Description");
            manifest.originalSid = ReadINIValue(content, L"Identity", L"OriginalSID");
            
            // Parse [AccountType]
            int typeInt = _wtoi(ReadINIValue(content, L"AccountType", L"Type", L"0").c_str());
            manifest.accountType = static_cast<UserAccountType>(typeInt);
            manifest.isAdmin = ParseBool(ReadINIValue(content, L"AccountType", L"IsAdmin", L"0"));
            manifest.isPowerUser = ParseBool(ReadINIValue(content, L"AccountType", L"IsPowerUser", L"0"));
            manifest.isLocalAccount = ParseBool(ReadINIValue(content, L"AccountType", L"IsLocalAccount", L"1"));
            manifest.domainName = ReadINIValue(content, L"AccountType", L"DomainName");
            
            // Parse [Groups]
            int groupCount = _wtoi(ReadINIValue(content, L"Groups", L"Count", L"0").c_str());
            if (groupCount < 0 || groupCount > 1000) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::INTERNAL_EXCEPTION,
                    L"Invalid group count in manifest: " + std::to_wstring(groupCount),
                    L"UserManifest") };
            }
            manifest.groups.clear();
            for (int i = 0; i < groupCount; i++) {
                std::wstring group = ReadINIValue(content, L"Groups", L"Group" + std::to_wstring(i));
                if (!group.empty()) {
                    manifest.groups.push_back(group);
                }
            }
            
            // Parse [Profile]
            manifest.originalProfilePath = ReadINIValue(content, L"Profile", L"OriginalPath");
            manifest.profileSizeBytes = _wtoi64(ReadINIValue(content, L"Profile", L"SizeBytes", L"0").c_str());
            manifest.fileCount = _wtoi64(ReadINIValue(content, L"Profile", L"FileCount", L"0").c_str());
            
            // Parse [Export]
            manifest.exportVersion = ReadINIValue(content, L"Export", L"Version");
            manifest.sourceComputerName = ReadINIValue(content, L"Export", L"SourceComputer");
            manifest.sourceWindowsVersion = ReadINIValue(content, L"Export", L"SourceWindows");
            manifest.exportTimestamp = _wtoi64(ReadINIValue(content, L"Export", L"Timestamp", L"0").c_str());
            
            // Parse [Content]
            manifest.hasWifiProfiles = ParseBool(ReadINIValue(content, L"Content", L"HasWifiProfiles", L"0"));
            manifest.hasRegistry = ParseBool(ReadINIValue(content, L"Content", L"HasRegistry", L"0"));
            manifest.hasDocuments = ParseBool(ReadINIValue(content, L"Content", L"HasDocuments", L"0"));
            manifest.hasDesktop = ParseBool(ReadINIValue(content, L"Content", L"HasDesktop", L"0"));
            manifest.hasDownloads = ParseBool(ReadINIValue(content, L"Content", L"HasDownloads", L"0"));
            manifest.hasAppData = ParseBool(ReadINIValue(content, L"Content", L"HasAppData", L"0"));
            manifest.hasPictures = ParseBool(ReadINIValue(content, L"Content", L"HasPictures", L"0"));
            manifest.hasVideos = ParseBool(ReadINIValue(content, L"Content", L"HasVideos", L"0"));
            manifest.hasMusic = ParseBool(ReadINIValue(content, L"Content", L"HasMusic", L"0"));
            
            // Parse [Checksums]
            manifest.manifestChecksum = ReadINIValue(content, L"Checksums", L"ManifestChecksum");
            manifest.archiveChecksum = ReadINIValue(content, L"Checksums", L"ArchiveChecksum");
            
            OwLog::Success(L"Manifest read: " + manifest.username + 
                L" (Admin: " + (manifest.isAdmin ? L"Yes" : L"No") + L")", L"UserManifest");
            
            return { true, {} };
        }
        catch (const std::exception& e) {
            std::string what = e.what();
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                std::wstring(what.begin(), what.end()),
                L"UserManifest") };
        }
    }

    OwResult UserManifestManager::ReadManifestAuto(
        const std::wstring& directoryPath,
        UserManifest& manifest)
    {
        std::wstring basePath = directoryPath;
        if (!basePath.empty() && basePath.back() != L'\\') {
            basePath += L'\\';
        }
        
        // Try INI format first (preferred)
        std::wstring iniPath = basePath + MANIFEST_FILENAME;
        if (std::filesystem::exists(iniPath)) {
            return ReadManifestINI(iniPath, manifest);
        }
        
        // Try XML format
        std::wstring xmlPath = basePath + MANIFEST_XML_FILENAME;
        if (std::filesystem::exists(xmlPath)) {
            return ReadManifestXML(xmlPath, manifest);
        }
        
        // Try legacy metadata.xml
        std::wstring legacyPath = basePath + L"metadata.xml";
        if (std::filesystem::exists(legacyPath)) {
            // Parse legacy format minimally
            manifest.username = L"";  // Will need to be provided by user
            manifest.isAdmin = false;
            manifest.accountType = UserAccountType::Standard;
            
            OwLog::Warn(L"Legacy metadata.xml found - user info may be incomplete", L"UserManifest");
            return { true, {} };
        }
        
        return { false, ErrorHandling::MakeError(
            OwErrorCode::PATH_INVALID,
            L"No manifest file found in: " + directoryPath,
            L"UserManifest") };
    }

    OwResult UserManifestManager::ValidateManifest(const UserManifest& manifest) {
        std::wstring errors;
        
        if (manifest.username.empty()) {
            errors += L"Username is required. ";
        }
        
        // Check for invalid characters in username
        const std::wstring invalidChars = L"\\/:*?\"<>|";
        for (wchar_t c : manifest.username) {
            if (invalidChars.find(c) != std::wstring::npos) {
                errors += L"Username contains invalid character: " + std::wstring(1, c) + L". ";
                break;
            }
        }
        
        // Check username length
        if (manifest.username.length() > 20) {
            errors += L"Username is too long (max 20 characters). ";
        }
        
        if (!errors.empty()) {
            return { false, ErrorHandling::MakeError(
                OwErrorCode::GENERIC_FAILURE,
                errors,
                L"UserManifest") };
        }
        
        return { true, {} };
    }

    // =========================================================================
    // XML Format (Alternative)
    // =========================================================================

    std::wstring UserManifestManager::EscapeXML(const std::wstring& input) {
        std::wstring output;
        output.reserve(static_cast<size_t>(input.size() * 1.1));
        
        for (wchar_t c : input) {
            switch (c) {
                case L'&': output += L"&amp;"; break;
                case L'<': output += L"&lt;"; break;
                case L'>': output += L"&gt;"; break;
                case L'"': output += L"&quot;"; break;
                case L'\'': output += L"&apos;"; break;
                default: output += c;
            }
        }
        
        return output;
    }

    OwResult UserManifestManager::WriteManifestXML(
        const UserManifest& manifest,
        const std::wstring& directoryPath)
    {
        std::wstring filePath = directoryPath;
        if (!filePath.empty() && filePath.back() != L'\\') {
            filePath += L'\\';
        }
        filePath += MANIFEST_XML_FILENAME;
        
        try {
            std::wofstream file(filePath, std::ios::out | std::ios::trunc);
            if (!file.is_open()) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::GENERIC_FAILURE,
                    L"Cannot create manifest file: " + filePath,
                    L"UserManifest") };
            }
            
            file << L"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
            file << L"<OpenWizzManifest version=\"2.4\">\n";
            
            // Identity
            file << L"  <Identity>\n";
            file << L"    <Username>" << EscapeXML(manifest.username) << L"</Username>\n";
            file << L"    <FullName>" << EscapeXML(manifest.fullName) << L"</FullName>\n";
            file << L"    <Description>" << EscapeXML(manifest.description) << L"</Description>\n";
            file << L"    <OriginalSID>" << EscapeXML(manifest.originalSid) << L"</OriginalSID>\n";
            file << L"  </Identity>\n";
            
            // Account Type
            file << L"  <AccountType>\n";
            file << L"    <Type>" << static_cast<int>(manifest.accountType) << L"</Type>\n";
            file << L"    <IsAdmin>" << (manifest.isAdmin ? L"true" : L"false") << L"</IsAdmin>\n";
            file << L"    <IsPowerUser>" << (manifest.isPowerUser ? L"true" : L"false") << L"</IsPowerUser>\n";
            file << L"    <IsLocalAccount>" << (manifest.isLocalAccount ? L"true" : L"false") << L"</IsLocalAccount>\n";
            file << L"    <DomainName>" << EscapeXML(manifest.domainName) << L"</DomainName>\n";
            file << L"  </AccountType>\n";
            
            // Groups
            file << L"  <Groups>\n";
            for (const auto& group : manifest.groups) {
                file << L"    <Group>" << EscapeXML(group) << L"</Group>\n";
            }
            file << L"  </Groups>\n";
            
            // Export Info
            file << L"  <Export>\n";
            file << L"    <Version>" << EscapeXML(manifest.exportVersion) << L"</Version>\n";
            file << L"    <SourceComputer>" << EscapeXML(manifest.sourceComputerName) << L"</SourceComputer>\n";
            file << L"    <SourceWindows>" << EscapeXML(manifest.sourceWindowsVersion) << L"</SourceWindows>\n";
            file << L"    <Timestamp>" << manifest.exportTimestamp << L"</Timestamp>\n";
            file << L"  </Export>\n";
            
            // Content
            file << L"  <Content>\n";
            file << L"    <WiFiProfiles>" << (manifest.hasWifiProfiles ? L"true" : L"false") << L"</WiFiProfiles>\n";
            file << L"    <Registry>" << (manifest.hasRegistry ? L"true" : L"false") << L"</Registry>\n";
            file << L"    <Documents>" << (manifest.hasDocuments ? L"true" : L"false") << L"</Documents>\n";
            file << L"    <Desktop>" << (manifest.hasDesktop ? L"true" : L"false") << L"</Desktop>\n";
            file << L"    <Downloads>" << (manifest.hasDownloads ? L"true" : L"false") << L"</Downloads>\n";
            file << L"    <AppData>" << (manifest.hasAppData ? L"true" : L"false") << L"</AppData>\n";
            file << L"    <Pictures>" << (manifest.hasPictures ? L"true" : L"false") << L"</Pictures>\n";
            file << L"    <Videos>" << (manifest.hasVideos ? L"true" : L"false") << L"</Videos>\n";
            file << L"    <Music>" << (manifest.hasMusic ? L"true" : L"false") << L"</Music>\n";
            file << L"  </Content>\n";
            
            file << L"</OpenWizzManifest>\n";
            file.close();
            
            OwLog::Success(L"XML Manifest written: " + filePath, L"UserManifest");
            return { true, {} };
        }
        catch (const std::exception& e) {
            std::string what = e.what();
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                std::wstring(what.begin(), what.end()),
                L"UserManifest") };
        }
    }

    OwResult UserManifestManager::ReadManifestXML(
        const std::wstring& filePath,
        UserManifest& manifest)
    {
        // Simple XML parsing (for basic cases)
        // For production, consider using a proper XML library

        try {
            // Validate manifest file size to prevent DoS
            constexpr uint64_t MAX_MANIFEST_SIZE = 50ULL * 1024 * 1024; // 50 MB
            std::error_code ec;
            auto fileSize = std::filesystem::file_size(filePath, ec);
            if (!ec && fileSize > MAX_MANIFEST_SIZE) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::INTERNAL_EXCEPTION,
                    L"Manifest XML file is too large (" + std::to_wstring(fileSize / 1024 / 1024) + L" MB). Maximum: 50 MB",
                    L"UserManifest") };
            }

            std::wifstream file(filePath);
            if (!file.is_open()) {
                return { false, ErrorHandling::MakeError(
                    OwErrorCode::PATH_INVALID,
                    L"Manifest file not found: " + filePath,
                    L"UserManifest") };
            }
            
            std::wstringstream buffer;
            buffer << file.rdbuf();
            std::wstring content = buffer.str();
            file.close();
            
            // Simple tag extraction helper
            auto extractTag = [&content](const std::wstring& tag) -> std::wstring {
                std::wstring openTag = L"<" + tag + L">";
                std::wstring closeTag = L"</" + tag + L">";
                
                size_t start = content.find(openTag);
                if (start == std::wstring::npos) return L"";
                start += openTag.length();
                
                size_t end = content.find(closeTag, start);
                if (end == std::wstring::npos) return L"";
                
                return content.substr(start, end - start);
            };
            
            manifest.username = extractTag(L"Username");
            manifest.fullName = extractTag(L"FullName");
            manifest.description = extractTag(L"Description");
            manifest.originalSid = extractTag(L"OriginalSID");
            
            manifest.isAdmin = extractTag(L"IsAdmin") == L"true";
            manifest.isPowerUser = extractTag(L"IsPowerUser") == L"true";
            manifest.isLocalAccount = extractTag(L"IsLocalAccount") == L"true";
            manifest.domainName = extractTag(L"DomainName");
            
            int typeInt = _wtoi(extractTag(L"Type").c_str());
            manifest.accountType = static_cast<UserAccountType>(typeInt);
            
            manifest.exportVersion = extractTag(L"Version");
            manifest.sourceComputerName = extractTag(L"SourceComputer");
            manifest.sourceWindowsVersion = extractTag(L"SourceWindows");
            
            manifest.hasWifiProfiles = extractTag(L"WiFiProfiles") == L"true";
            manifest.hasRegistry = extractTag(L"Registry") == L"true";
            manifest.hasDocuments = extractTag(L"Documents") == L"true";
            manifest.hasDesktop = extractTag(L"Desktop") == L"true";
            manifest.hasDownloads = extractTag(L"Downloads") == L"true";
            manifest.hasAppData = extractTag(L"AppData") == L"true";
            manifest.hasPictures = extractTag(L"Pictures") == L"true";
            manifest.hasVideos = extractTag(L"Videos") == L"true";
            manifest.hasMusic = extractTag(L"Music") == L"true";
            
            // Extract groups
            manifest.groups.clear();
            size_t pos = 0;
            while ((pos = content.find(L"<Group>", pos)) != std::wstring::npos) {
                size_t start = pos + 7;
                size_t end = content.find(L"</Group>", start);
                if (end != std::wstring::npos) {
                    manifest.groups.push_back(content.substr(start, end - start));
                }
                pos = end;
            }
            
            OwLog::Success(L"XML Manifest read: " + manifest.username, L"UserManifest");
            return { true, {} };
        }
        catch (const std::exception& e) {
            std::string what = e.what();
            return { false, ErrorHandling::MakeError(
                OwErrorCode::INTERNAL_EXCEPTION,
                std::wstring(what.begin(), what.end()),
                L"UserManifest") };
        }
    }

} // namespace MigrationTool

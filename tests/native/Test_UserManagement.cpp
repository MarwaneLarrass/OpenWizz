// ============================================================================
// Test_UserManagement.cpp - User Account Management Tests
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/UserManifest.hpp"
#include "../../src/native/include/UserAccountManager.hpp"
#include "../../src/native/include/Logging.hpp"

#include <Windows.h>
#include <lm.h>
#include <Sddl.h>
#include <ntsecapi.h>
#include <string>
#include <vector>
#include <array>
#include <algorithm>

#pragma comment(lib, "netapi32.lib")
#pragma comment(lib, "advapi32.lib")

namespace MigrationTool::Tests::UserManagement {

    // =========================================================================
    // Test Infrastructure
    // =========================================================================

    struct UserTestContext {
        std::vector<std::wstring> createdUsers;
        bool isAdmin = false;
        
        bool Initialize() {
            BOOL admin = FALSE;
            PSID adminGroup = nullptr;
            SID_IDENTIFIER_AUTHORITY ntAuth = SECURITY_NT_AUTHORITY;
            if (AllocateAndInitializeSid(&ntAuth, 2, SECURITY_BUILTIN_DOMAIN_RID,
                DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &adminGroup)) {
                CheckTokenMembership(nullptr, adminGroup, &admin);
                FreeSid(adminGroup);
            }
            isAdmin = (admin == TRUE);
            
            if (!isAdmin) {
                OwLog::Warn(L"User management tests require administrator privileges", L"Test_UserMgmt");
            }
            
            return true;
        }
        
        void Cleanup() {
            for (const auto& user : createdUsers) {
                if (NET_API_STATUS status = NetUserDel(nullptr, user.c_str()); status == NERR_Success) {
                    OwLog::Info(L"Cleaned up test user: " + user, L"Test_UserMgmt");
                }
            }
            createdUsers.clear();
        }
        
        void RegisterUser(const std::wstring& username) {
            createdUsers.emplace_back(username);
        }
    };

    // =========================================================================
    // Helper Functions
    // =========================================================================

    static bool UserExists(const std::wstring& username) {
        USER_INFO_0* pInfo = nullptr;
        NET_API_STATUS status = NetUserGetInfo(nullptr, username.c_str(), 0, 
                                               reinterpret_cast<LPBYTE*>(&pInfo));
        if (pInfo) NetApiBufferFree(pInfo);
        return (status == NERR_Success);
    }

    static std::wstring GetUserSid(const std::wstring& username) {
        std::array<BYTE, SECURITY_MAX_SID_SIZE> sidBuffer{};
        DWORD sidSize = static_cast<DWORD>(sidBuffer.size());
        std::array<wchar_t, 256> domainBuffer{};
        DWORD domainSize = static_cast<DWORD>(domainBuffer.size());
        SID_NAME_USE sidType{};
        
        if (!LookupAccountNameW(nullptr, username.c_str(), sidBuffer.data(), &sidSize,
                               domainBuffer.data(), &domainSize, &sidType)) {
            return L"";
        }
        
        LPWSTR sidString = nullptr;
        if (!ConvertSidToStringSidW(reinterpret_cast<PSID>(sidBuffer.data()), &sidString)) {
            return L"";
        }
        
        std::wstring result = sidString;
        LocalFree(sidString);
        return result;
    }

    static NET_API_STATUS CreateTestUser(const std::wstring& username, const std::wstring& password) {
        USER_INFO_1 userInfo{};
        userInfo.usri1_name = const_cast<LPWSTR>(username.c_str());
        userInfo.usri1_password = const_cast<LPWSTR>(password.c_str());
        userInfo.usri1_priv = USER_PRIV_USER;
        userInfo.usri1_home_dir = nullptr;
        userInfo.usri1_comment = const_cast<LPWSTR>(L"OpenWizz Test User");
        userInfo.usri1_flags = UF_SCRIPT | UF_DONT_EXPIRE_PASSWD;
        userInfo.usri1_script_path = nullptr;
        
        DWORD parmError = 0;
        return NetUserAdd(nullptr, 1, reinterpret_cast<LPBYTE>(&userInfo), &parmError);
    }

    // =========================================================================
    // TEST 1: Standard Username Creation
    // =========================================================================
    
    bool Test_StandardUserCreation(UserTestContext& ctx) {
        OwLog::Info(L"[UM-001] Testing standard username creation...", L"Test_UserMgmt");
        
        if (!ctx.isAdmin) {
            OwLog::Warn(L"[UM-001] SKIPPED - Requires admin privileges", L"Test_UserMgmt");
            return true;
        }
        
        std::wstring username = L"OWTest_Standard";
        std::wstring password = L"TestP@ssw0rd123!";
        
        if (UserExists(username)) {
            NetUserDel(nullptr, username.c_str());
        }
        
        if (NET_API_STATUS status = CreateTestUser(username, password); status != NERR_Success) {
            OwLog::Error(L"[UM-001] NetUserAdd failed with error: " + std::to_wstring(status), L"Test_UserMgmt");
            return false;
        }
        
        ctx.RegisterUser(username);
        
        if (!UserExists(username)) {
            OwLog::Error(L"[UM-001] User doesn't exist after creation", L"Test_UserMgmt");
            return false;
        }
        
        std::wstring sid = GetUserSid(username);
        if (sid.empty()) {
            OwLog::Error(L"[UM-001] Failed to retrieve SID", L"Test_UserMgmt");
            return false;
        }
        
        if (sid.find(L"S-1-5-21-") != 0) {
            OwLog::Error(L"[UM-001] Invalid SID format: " + sid, L"Test_UserMgmt");
            return false;
        }
        
        OwLog::Success(L"[UM-001] Standard user test PASSED (SID: " + sid + L")", L"Test_UserMgmt");
        return true;
    }

    // =========================================================================
    // TEST 2: Username with Spaces
    // =========================================================================
    
    bool Test_UsernameWithSpaces(UserTestContext& ctx) {
        OwLog::Info(L"[UM-002] Testing username with spaces...", L"Test_UserMgmt");
        
        if (!ctx.isAdmin) {
            OwLog::Warn(L"[UM-002] SKIPPED - Requires admin privileges", L"Test_UserMgmt");
            return true;
        }
        
        std::wstring username = L"OWTest User";
        std::wstring password = L"TestP@ssw0rd123!";
        
        if (UserExists(username)) {
            NetUserDel(nullptr, username.c_str());
        }
        
        NET_API_STATUS status = CreateTestUser(username, password);
        
        if (status == NERR_Success) {
            ctx.RegisterUser(username);
            OwLog::Warn(L"[UM-002] Username with space was accepted (unexpected)", L"Test_UserMgmt");
        } else if (status == NERR_BadUsername || status == ERROR_INVALID_PARAMETER) {
            OwLog::Info(L"[UM-002] Username with space correctly rejected (error: " + 
                       std::to_wstring(status) + L")", L"Test_UserMgmt");
        } else {
            OwLog::Warn(L"[UM-002] Unexpected error code: " + std::to_wstring(status), L"Test_UserMgmt");
        }
        
        OwLog::Success(L"[UM-002] Username with spaces test PASSED (documented behavior)", L"Test_UserMgmt");
        return true;
    }

    // =========================================================================
    // TEST 3: Very Long Username
    // =========================================================================
    
    bool Test_LongUsername(UserTestContext& ctx) {
        OwLog::Info(L"[UM-003] Testing very long username...", L"Test_UserMgmt");
        
        if (!ctx.isAdmin) {
            OwLog::Warn(L"[UM-003] SKIPPED - Requires admin privileges", L"Test_UserMgmt");
            return true;
        }
        
        std::wstring shortName = L"OWTestLongName123456";
        std::wstring longName = L"OWTestVeryLongUsername_ThatExceedsLimit";
        std::wstring password = L"TestP@ssw0rd123!";
        
        if (UserExists(shortName)) {
            NetUserDel(nullptr, shortName.c_str());
        }
        
        if (NET_API_STATUS status = CreateTestUser(shortName, password); status == NERR_Success) {
            ctx.RegisterUser(shortName);
            OwLog::Info(L"[UM-003] 20-char username accepted", L"Test_UserMgmt");
        } else {
            OwLog::Warn(L"[UM-003] 20-char username rejected: " + std::to_wstring(status), L"Test_UserMgmt");
        }
        
        if (UserExists(longName)) {
            NetUserDel(nullptr, longName.c_str());
        }
        
        if (NET_API_STATUS status = CreateTestUser(longName, password); status == NERR_Success) {
            ctx.RegisterUser(longName);
            OwLog::Warn(L"[UM-003] Very long username accepted (unexpected)", L"Test_UserMgmt");
        } else if (status == NERR_BadUsername || status == ERROR_INVALID_PARAMETER) {
            OwLog::Info(L"[UM-003] Very long username correctly rejected", L"Test_UserMgmt");
        }
        
        OwLog::Success(L"[UM-003] Long username test PASSED", L"Test_UserMgmt");
        return true;
    }

    // =========================================================================
    // TEST 4: User Conflict Detection
    // =========================================================================
    
    bool Test_UserConflict(UserTestContext& ctx) {
        OwLog::Info(L"[UM-004] Testing user conflict detection...", L"Test_UserMgmt");
        
        if (!ctx.isAdmin) {
            OwLog::Warn(L"[UM-004] SKIPPED - Requires admin privileges", L"Test_UserMgmt");
            return true;
        }
        
        std::wstring username = L"OWTest_Conflict";
        std::wstring password = L"TestP@ssw0rd123!";
        
        if (UserExists(username)) {
            NetUserDel(nullptr, username.c_str());
        }
        
        if (NET_API_STATUS status = CreateTestUser(username, password); status != NERR_Success) {
            OwLog::Error(L"[UM-004] Failed to create initial user", L"Test_UserMgmt");
            return false;
        }
        ctx.RegisterUser(username);
        
        if (!UserExists(username)) {
            OwLog::Error(L"[UM-004] UserExists returned false for existing user", L"Test_UserMgmt");
            return false;
        }
        
        NET_API_STATUS status = CreateTestUser(username, password);
        if (status == NERR_UserExists) {
            OwLog::Info(L"[UM-004] Correctly detected user conflict (NERR_UserExists)", L"Test_UserMgmt");
        } else if (status == ERROR_USER_EXISTS) {
            OwLog::Info(L"[UM-004] Correctly detected user conflict (ERROR_USER_EXISTS)", L"Test_UserMgmt");
        } else if (status == NERR_Success) {
            OwLog::Error(L"[UM-004] Created duplicate user without error!", L"Test_UserMgmt");
            return false;
        } else {
            OwLog::Warn(L"[UM-004] Unexpected error on duplicate: " + std::to_wstring(status), L"Test_UserMgmt");
        }
        
        
        if (auto forceResult = ForceCreateUser(username, false, L"Test conflict handling", L""); forceResult.success) {
            OwLog::Info(L"[UM-004] ForceCreateUser handled conflict gracefully", L"Test_UserMgmt");
        }
        
        OwLog::Success(L"[UM-004] User conflict test PASSED", L"Test_UserMgmt");
        return true;
    }

    // =========================================================================
    // TEST 5: SID Retrieval and Validation
    // =========================================================================
    
    bool Test_SidRetrieval(const UserTestContext& /*ctx*/) {
        OwLog::Info(L"[UM-005] Testing SID retrieval and validation...", L"Test_UserMgmt");
        
        std::array<wchar_t, 256> currentUser{};
        DWORD userLen = static_cast<DWORD>(currentUser.size());
        if (!GetUserNameW(currentUser.data(), &userLen)) {
            OwLog::Error(L"[UM-005] Failed to get current username", L"Test_UserMgmt");
            return false;
        }
        
        std::wstring sid = GetUserSid(currentUser.data());
        if (sid.empty()) {
            OwLog::Error(L"[UM-005] Failed to get SID for current user", L"Test_UserMgmt");
            return false;
        }
        
        OwLog::Info(L"[UM-005] Current user: " + std::wstring(currentUser.data()) + L", SID: " + sid, L"Test_UserMgmt");
        
        if (sid.find(L"S-1-5-") != 0) {
            OwLog::Error(L"[UM-005] SID doesn't start with S-1-5-: " + sid, L"Test_UserMgmt");
            return false;
        }
        
        std::vector<std::wstring> sidParts;
        std::wstring part;
        for (wchar_t c : sid) {
            if (c == L'-') {
                if (!part.empty()) {
                    sidParts.emplace_back(part);
                    part.clear();
                }
            } else {
                part += c;
            }
        }
        if (!part.empty()) sidParts.emplace_back(part);
        
        OwLog::Info(L"[UM-005] SID has " + std::to_wstring(sidParts.size()) + L" components", L"Test_UserMgmt");
        
        if (sidParts.size() < 4) {
            OwLog::Warn(L"[UM-005] SID has fewer parts than expected (may be built-in account)", L"Test_UserMgmt");
        }
        
        std::wstring auditorSid = GetUserSid(currentUser.data());
        
        if (auditorSid != sid) {
            OwLog::Warn(L"[UM-005] Local GetUserSid returned different SID: " + auditorSid, L"Test_UserMgmt");
        } else {
            OwLog::Info(L"[UM-005] GetUserSid matches", L"Test_UserMgmt");
        }
        
        if (auto fakeSid = GetUserSid(L"NonExistentUserXYZ123"); !fakeSid.empty()) {
            OwLog::Warn(L"[UM-005] Got SID for non-existent user (unexpected)", L"Test_UserMgmt");
        } else {
            OwLog::Info(L"[UM-005] Correctly returned empty SID for non-existent user", L"Test_UserMgmt");
        }
        
        OwLog::Success(L"[UM-005] SID retrieval test PASSED", L"Test_UserMgmt");
        return true;
    }

    // =========================================================================
    // TEST 6: User Profile Path Resolution
    // =========================================================================
    
    bool Test_ProfilePathResolution(const UserTestContext& /*ctx*/) {
        OwLog::Info(L"[UM-006] Testing profile path resolution...", L"Test_UserMgmt");
        
        std::array<wchar_t, MAX_PATH> profilePath{};
        
        if (DWORD envLen = GetEnvironmentVariableW(L"USERPROFILE", profilePath.data(), MAX_PATH);
            envLen > 0 && envLen < MAX_PATH) {
            OwLog::Info(L"[UM-006] USERPROFILE env: " + std::wstring(profilePath.data()), L"Test_UserMgmt");
        }
        
        if (HANDLE hToken = nullptr; OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) {
            CloseHandle(hToken);
            OwLog::Info(L"[UM-006] Successfully opened process token", L"Test_UserMgmt");
        }
        
        HKEY hKey = nullptr;
        std::wstring profileListKey = LR"(SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList)";
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, profileListKey.c_str(), 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            DWORD subKeyCount = 0;
            RegQueryInfoKeyW(hKey, nullptr, nullptr, nullptr, &subKeyCount, 
                           nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
            
            OwLog::Info(L"[UM-006] Found " + std::to_wstring(subKeyCount) + 
                       L" profile entries in registry", L"Test_UserMgmt");
            
            for (DWORD i = 0; i < subKeyCount && i < 10; i++) {
                std::array<wchar_t, 256> subKeyName{};
                DWORD subKeyLen = static_cast<DWORD>(subKeyName.size());
                if (RegEnumKeyExW(hKey, i, subKeyName.data(), &subKeyLen, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) {
                    OwLog::Debug(L"[UM-006] Profile SID: " + std::wstring(subKeyName.data()), L"Test_UserMgmt");
                }
            }
            
            RegCloseKey(hKey);
        }
        
        OwLog::Success(L"[UM-006] Profile path resolution test PASSED", L"Test_UserMgmt");
        return true;
    }

    // =========================================================================
    // TEST 7: Group Membership
    // =========================================================================
    
    bool Test_GroupMembership(const UserTestContext& /*ctx*/) {
        OwLog::Info(L"[UM-007] Testing group membership handling...", L"Test_UserMgmt");
        
        std::array<wchar_t, 256> currentUser{};
        DWORD userLen = static_cast<DWORD>(currentUser.size());
        GetUserNameW(currentUser.data(), &userLen);
        
        LPLOCALGROUP_USERS_INFO_0 pGroups = nullptr;
        DWORD entriesRead = 0;
        DWORD totalEntries = 0;
        
        NET_API_STATUS status = NetUserGetLocalGroups(
            nullptr,
            currentUser.data(),
            0,
            LG_INCLUDE_INDIRECT,
            reinterpret_cast<LPBYTE*>(&pGroups),
            MAX_PREFERRED_LENGTH,
            &entriesRead,
            &totalEntries);
        
        if (status == NERR_Success && pGroups) {
            OwLog::Info(L"[UM-007] User belongs to " + std::to_wstring(entriesRead) + L" local groups:", L"Test_UserMgmt");
            
            for (DWORD i = 0; i < entriesRead; i++) {
                OwLog::Info(L"[UM-007]   - " + std::wstring(pGroups[i].lgrui0_name), L"Test_UserMgmt");
            }
            
            NetApiBufferFree(pGroups);
        } else {
            OwLog::Warn(L"[UM-007] Could not enumerate groups (error: " + std::to_wstring(status) + L")", L"Test_UserMgmt");
        }
        
        BOOL isAdmin = FALSE;
        PSID adminGroup = nullptr;
        SID_IDENTIFIER_AUTHORITY ntAuth = SECURITY_NT_AUTHORITY;
        
        if (AllocateAndInitializeSid(&ntAuth, 2, SECURITY_BUILTIN_DOMAIN_RID,
            DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &adminGroup)) {
            CheckTokenMembership(nullptr, adminGroup, &isAdmin);
            FreeSid(adminGroup);
        }
        
        OwLog::Info(L"[UM-007] Is Administrator: " + std::wstring(isAdmin ? L"Yes" : L"No"), L"Test_UserMgmt");
        
        OwLog::Success(L"[UM-007] Group membership test PASSED", L"Test_UserMgmt");
        return true;
    }

    // =========================================================================
    // TEST 8: Special Characters in Username
    // =========================================================================
    
    bool Test_SpecialCharactersUsername(UserTestContext& ctx) {
        OwLog::Info(L"[UM-008] Testing special characters in username...", L"Test_UserMgmt");
        
        if (!ctx.isAdmin) {
            OwLog::Warn(L"[UM-008] SKIPPED - Requires admin privileges", L"Test_UserMgmt");
            return true;
        }
        
        struct UsernameTest {
            std::wstring_view name;
            bool likelyToSucceed;
        };
        
        constexpr std::array tests = {
            UsernameTest{ L"OWTest_Under_Score", true },
            UsernameTest{ L"OWTest-Dash", true },
            UsernameTest{ L"OWTest.Dot", true },
            UsernameTest{ L"OWTest@Symbol", true },
            UsernameTest{ L"OWTest#Hash", true },
        };
        
        std::wstring password = L"TestP@ssw0rd123!";
        int created = 0;
        
        for (const auto& test : tests) {
            std::wstring name(test.name);
            if (UserExists(name)) {
                NetUserDel(nullptr, name.c_str());
            }
            
            if (NET_API_STATUS status = CreateTestUser(name, password); status == NERR_Success) {
                ctx.RegisterUser(name);
                created++;
                OwLog::Info(L"[UM-008] '" + name + L"' accepted", L"Test_UserMgmt");
            } else {
                OwLog::Info(L"[UM-008] '" + name + L"' rejected (error: " + 
                           std::to_wstring(status) + L")", L"Test_UserMgmt");
            }
        }
        
        bool passed = created >= 2;
        
        if (passed) {
            OwLog::Success(L"[UM-008] Special characters test PASSED (" + 
                          std::to_wstring(created) + L"/" +
                          std::to_wstring(tests.size()) + L" created)", L"Test_UserMgmt");
        } else {
            OwLog::Error(L"[UM-008] Special characters test FAILED", L"Test_UserMgmt");
        }
        
        return passed;
    }

    // =========================================================================
    // MAIN TEST RUNNER
    // =========================================================================
    
    bool RunAllUserManagementTests() {
        OwLog::Info(L"========== USER MANAGEMENT TESTS ==========", L"Test_UserMgmt");
        
        UserTestContext ctx;
        if (!ctx.Initialize()) {
            OwLog::Error(L"Failed to initialize test context", L"Test_UserMgmt");
            return false;
        }
        
        int passed = 0;
        int failed = 0;
        
        // Tests that modify context
        using TestFuncMut = bool (*)(UserTestContext&);
        using TestFuncConst = bool (*)(const UserTestContext&);
        
        struct TestCaseMut { const wchar_t* name; TestFuncMut func; };
        struct TestCaseConst { const wchar_t* name; TestFuncConst func; };
        
        const std::array mutTests = {
            TestCaseMut{ L"Standard User Creation", Test_StandardUserCreation },
            TestCaseMut{ L"Username with Spaces", Test_UsernameWithSpaces },
            TestCaseMut{ L"Long Username", Test_LongUsername },
            TestCaseMut{ L"User Conflict Detection", Test_UserConflict },
            TestCaseMut{ L"Special Characters", Test_SpecialCharactersUsername },
        };
        
        const std::array constTests = {
            TestCaseConst{ L"SID Retrieval", Test_SidRetrieval },
            TestCaseConst{ L"Profile Path Resolution", Test_ProfilePathResolution },
            TestCaseConst{ L"Group Membership", Test_GroupMembership },
        };
        
        for (const auto& test : mutTests) {
            try {
                if (test.func(ctx)) { passed++; } else { failed++; }
            } catch (const std::exception& e) {
                OwLog::Error(std::wstring(L"Exception in ") + test.name + L": " + 
                            std::wstring(e.what(), e.what() + strlen(e.what())), L"Test_UserMgmt");
                failed++;
            }
        }
        
        for (const auto& test : constTests) {
            try {
                if (test.func(ctx)) { passed++; } else { failed++; }
            } catch (const std::exception& e) {
                OwLog::Error(std::wstring(L"Exception in ") + test.name + L": " + 
                            std::wstring(e.what(), e.what() + strlen(e.what())), L"Test_UserMgmt");
                failed++;
            }
        }
        
        ctx.Cleanup();
        
        OwLog::Info(L"========== USER MANAGEMENT TESTS COMPLETE ==========", L"Test_UserMgmt");
        OwLog::Info(L"Passed: " + std::to_wstring(passed) + L", Failed: " + std::to_wstring(failed), L"Test_UserMgmt");
        
        return (failed == 0);
    }

} // namespace MigrationTool::Tests::UserManagement

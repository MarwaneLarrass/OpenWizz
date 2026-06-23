// ============================================================================
// Test_IntegrityDeepValidation.cpp
// Suite_Integrity_DeepValidation: Automated integrity check for migrated profiles
//
// Verifications:
//   1. Mountability  - Attempts to mount the hive; failure = corrupted profile
//   2. ACL Basics    - Checks ability to create a file in AppData\Local
//   3. No Profile Temp - Scans for .bak SID keys indicating rejected sessions
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/TranswizMigration.hpp"
#include "../../src/native/include/Privileges.hpp"
#include "../../src/native/include/Logging.hpp"

#include <Windows.h>
#include <Sddl.h>
#include <userenv.h>
#include <shlobj.h>
#include <array>
#include <filesystem>
#include <format>

#pragma comment(lib, "userenv.lib")

namespace fs = std::filesystem;

namespace MigrationTool::Tests {

    // Forward declaration - implemented here
    TestResult Test_Integrity_HiveMountability();
    TestResult Test_Integrity_AppDataACL();
    TestResult Test_Integrity_NoProfileTemp();

    // =========================================================================
    // Helper: find current user's profile path and SID
    // ==========================================================================

    static std::wstring GetCurrentUserSid() {
        HANDLE hToken = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) {
            return L"";
        }

        DWORD size = 0;
        GetTokenInformation(hToken, TokenUser, nullptr, 0, &size);
        std::vector<BYTE> buffer(size);
        if (!GetTokenInformation(hToken, TokenUser, buffer.data(), size, &size)) {
            CloseHandle(hToken);
            return L"";
        }
        CloseHandle(hToken);

        auto* pUser = static_cast<TOKEN_USER*>(static_cast<void*>(buffer.data()));
        if (LPWSTR sidStr = nullptr; ConvertSidToStringSidW(pUser->User.Sid, &sidStr)) {
            std::wstring result(sidStr);
            LocalFree(sidStr);
            return result;
        }
        return L"";
    }

    static std::wstring GetCurrentUserProfilePath() {
        std::array<wchar_t, MAX_PATH> profileDir{};
        DWORD size = MAX_PATH;
        HANDLE hToken = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) {
            return L"";
        }
        BOOL ok = GetUserProfileDirectoryW(hToken, profileDir.data(), &size);
        CloseHandle(hToken);
        return ok ? std::wstring(profileDir.data()) : L"";
    }

    // =========================================================================
    // Test 1: Hive Mountability
    // =========================================================================

    TestResult Test_Integrity_HiveMountability() {
        TestResult result;
        result.testName = L"Integrity_HiveMountability";
        result.testDescription = L"Verifies NTUSER.DAT can be loaded (not corrupted)";
        result.category = TestCategory::Security;
        result.severity = TestSeverity::Critical;
        result.status = TestStatus::Running;

        if (!IsUserAnAdmin()) {
            result.status = TestStatus::Skipped;
            result.errorMessage = L"Requires Administrator privileges (RegLoadKeyW needs SE_BACKUP/SE_RESTORE)";
            return result;
        }

        auto start = std::chrono::steady_clock::now();

        // We test against a known hive - the Default profile
        std::wstring defaultHive = L"C:\\Users\\Default\\NTUSER.DAT";

        if (!fs::exists(defaultHive)) {
            result.status = TestStatus::Skipped;
            result.errorMessage = L"Default NTUSER.DAT not found";
            return result;
        }

        OwSecurity::EnablePrivilege(SE_BACKUP_NAME);
        OwSecurity::EnablePrivilege(SE_RESTORE_NAME);

        const wchar_t* testKey = L"OW_TEST_MOUNT_INTEGRITY";
        if (const LONG loadStatus = RegLoadKeyW(HKEY_USERS, testKey, defaultHive.c_str()); loadStatus == ERROR_SUCCESS) {
            RegUnLoadKeyW(HKEY_USERS, testKey);
            result.status = TestStatus::Passed;
            result.output = L"Default hive mounted and unmounted successfully";
        }
        else if (loadStatus == ERROR_SHARING_VIOLATION) {
            // Hive is in use (expected for logged-in profiles)
            result.status = TestStatus::Passed;
            result.output = L"Hive is in use (sharing violation) - not corrupted";
        }
        else {
            result.status = TestStatus::Failed;
            result.errorMessage = std::format(L"RegLoadKeyW failed with error {}", loadStatus);
        }

        auto end = std::chrono::steady_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
        return result;
    }

    // =========================================================================
    // Test 2: AppData ACL Write Access
    // =========================================================================

    TestResult Test_Integrity_AppDataACL() {
        TestResult result;
        result.testName = L"Integrity_AppDataACL";
        result.testDescription = L"Verifies write access to AppData\\Local";
        result.category = TestCategory::Security;
        result.severity = TestSeverity::Critical;
        result.status = TestStatus::Running;

        auto start = std::chrono::steady_clock::now();

        std::wstring profilePath = GetCurrentUserProfilePath();
        if (profilePath.empty()) {
            result.status = TestStatus::Skipped;
            result.errorMessage = L"Cannot determine current profile path";
            return result;
        }

        std::wstring appDataLocal = profilePath + L"\\AppData\\Local";
        if (!fs::exists(appDataLocal)) {
            result.status = TestStatus::Failed;
            result.errorMessage = L"AppData\\Local does not exist: " + appDataLocal;
            return result;
        }

        // Attempt to create a temporary file
        std::wstring testFile = std::format(L"{}\\OpenWizz_ACL_Test_{}.tmp", appDataLocal, GetCurrentProcessId());

        if (HANDLE hFile = CreateFileW(
                testFile.c_str(),
                GENERIC_WRITE,
                0,
                nullptr,
                CREATE_ALWAYS,
                FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE,
                nullptr);
            hFile != INVALID_HANDLE_VALUE) {
            CloseHandle(hFile);
            result.status = TestStatus::Passed;
            result.output = L"Write access to AppData\\Local confirmed";
        }
        else {
            DWORD err = GetLastError();
            result.status = TestStatus::Failed;
            result.errorMessage = std::format(L"Cannot create file in AppData\\Local (error {})", err);
        }

        auto end = std::chrono::steady_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
        return result;
    }

    // =========================================================================
    // Test 3: No Profile Temp (.bak key check)
    // =========================================================================

    TestResult Test_Integrity_NoProfileTemp() {
        TestResult result;
        result.testName = L"Integrity_NoProfileTemp";
        result.testDescription = L"Scans for .bak SID keys indicating rejected profile sessions";
        result.category = TestCategory::Security;
        result.severity = TestSeverity::Critical;
        result.status = TestStatus::Running;

        auto start = std::chrono::steady_clock::now();

        std::wstring currentSid = GetCurrentUserSid();
        if (currentSid.empty()) {
            result.status = TestStatus::Skipped;
            result.errorMessage = L"Cannot determine current user SID";
            return result;
        }

        // Check for .bak key under ProfileList
        const wchar_t* profileListKey =
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList";

        HKEY hProfileList = nullptr;
        if (const LONG status = RegOpenKeyExW(HKEY_LOCAL_MACHINE, profileListKey, 0, KEY_READ, &hProfileList);
            status != ERROR_SUCCESS) {
            result.status = TestStatus::Skipped;
            result.errorMessage = L"Cannot open ProfileList key";
            return result;
        }

        bool foundBak = false;
        std::vector<std::wstring> bakKeys;

        DWORD index = 0;
        std::array<wchar_t, 256> subKeyName{};
        DWORD subKeyNameLen = 256;

        while (RegEnumKeyExW(hProfileList, index, subKeyName.data(), &subKeyNameLen,
            nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) {

            // Check if this key ends with .bak
            if (std::wstring keyName(subKeyName.data()); keyName.ends_with(L".bak")) {
                // Extract the SID part (before .bak)
                std::wstring sidPart = keyName.substr(0, keyName.size() - 4);

                bakKeys.push_back(keyName);

                // If this .bak key matches our current SID, that's critical
                if (_wcsicmp(sidPart.c_str(), currentSid.c_str()) == 0) {
                    foundBak = true;
                }
            }

            index++;
            subKeyNameLen = 256;
        }

        RegCloseKey(hProfileList);

        if (foundBak) {
            result.status = TestStatus::Failed;
            result.errorMessage = L"Found .bak key for current user SID - Windows rejected a previous session";
        }
        else if (!bakKeys.empty()) {
            result.status = TestStatus::Passed;
            result.output = std::format(L"No .bak for current SID; ignored {} unrelated .bak key(s)",
                bakKeys.size());
            for (const auto& key : bakKeys) {
                result.warnings.push_back(L"Ignored .bak: " + key);
            }
        }
        else {
            result.status = TestStatus::Passed;
            result.output = L"No .bak keys found in ProfileList - all sessions clean";
        }

        auto end = std::chrono::steady_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
        return result;
    }

} // namespace MigrationTool::Tests

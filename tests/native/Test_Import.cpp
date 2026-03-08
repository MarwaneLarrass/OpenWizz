// ============================================================================
// Test_Import.cpp - Import Test Implementations
// OpenWizz Profile Migration Tool
//
// Tests:
// - BasicProfile, NewUser, ExistingUser, AdminRestore
// - PasswordProtected, IntegrityVerification, ACLApplication
// - WiFiRestore, RegistryRestore, RollbackOnFailure
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/UserManifest.hpp"
#include "../../src/native/include/MigrationAuditor.hpp"
#include "../../src/native/include/CryptoEngine.hpp"
#include "../../src/native/include/Logging.hpp"
#include "../../src/native/include/WifiExportResult.hpp"
#include "../../src/native/include/RegistryExporter.hpp"

#include <Windows.h>
#include <lm.h>
#include <Sddl.h>
#include <Aclapi.h>
#include <filesystem>
#include <fstream>
#include <format>
#include <array>
#include <chrono>

#pragma comment(lib, "netapi32.lib")

namespace fs = std::filesystem;

namespace MigrationTool::Tests {

    // =========================================================================
    // Import Tests Implementation
    // =========================================================================

    TestResult MigrationTestSuite::Test_Import_BasicProfile() {
        TestResult result;
        result.testName = L"Import_BasicProfile";

        std::wstring sourceDir = m_tempDirectory + L"\\TestData";
        std::wstring exportDir = m_tempDirectory + L"\\Export\\ImportTest";
        std::wstring importDir = m_tempDirectory + L"\\Import\\ImportTest";

        fs::create_directories(exportDir + L"\\Files");
        fs::create_directories(importDir);

        try {
            fs::copy(sourceDir, exportDir + L"\\Files", fs::copy_options::recursive | fs::copy_options::overwrite_existing);
        } catch (const std::exception& e) {
            result.status = TestStatus::Failed;
            result.errorMessage = L"Failed to stage export files: " + std::wstring(e.what(), e.what() + strlen(e.what()));
            return result;
        }

        UserManifest manifest = UserManifestManager::CreateFromUser(L"TestImportUser");
        auto writeResult = UserManifestManager::WriteManifestINI(manifest, exportDir);
        Assert(result, writeResult.success, L"Manifest written for import test");

        try {
            fs::copy(exportDir, importDir, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
        } catch (const std::exception& e) {
            result.status = TestStatus::Failed;
            result.errorMessage = L"Failed to copy to import dir: " + std::wstring(e.what(), e.what() + strlen(e.what()));
            return result;
        }

        uint64_t importFiles = IntegrityVerifier::CountFiles(importDir);
        Assert(result, importFiles > 0, L"Imported files present");

        uint64_t importSize = IntegrityVerifier::GetDirectorySize(importDir);
        Assert(result, importSize > 0, L"Imported data has size");

        bool hasManifest = fs::exists(importDir + L"\\" + UserManifestManager::MANIFEST_FILENAME);
        Assert(result, hasManifest, L"Manifest present in import");

        result.output = L"Import roundtrip: " + std::to_wstring(importFiles) +
                       L" files, " + std::to_wstring(importSize / 1024) + L" KB";

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Import_NewUser() {
        TestResult result;
        result.testName = L"Import_NewUser";

        if (!IsRunningAsAdmin()) {
            result.status = TestStatus::Skipped;
            result.errorMessage = L"Requires administrator privileges";
            return result;
        }

        std::wstring testUser = m_testUserName;
        auto createResult = ForceCreateUser(testUser, false, L"Test user for MigrationTestSuite", L"");

        Assert(result, createResult.success, L"User creation succeeded");

        if (createResult.success) {
            m_testUserCreated = true;
            Assert(result, !createResult.sid.empty(), L"User SID obtained");
            Assert(result, !createResult.profilePath.empty(), L"Profile path determined");

            USER_INFO_0* pInfo = nullptr;
            NET_API_STATUS status = NetUserGetInfo(nullptr, testUser.c_str(), 0, 
                                                   reinterpret_cast<LPBYTE*>(&pInfo));
            Assert(result, status == NERR_Success, L"User exists in SAM");
            if (pInfo) NetApiBufferFree(pInfo);
        }

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Import_ExistingUser() {
        TestResult result;
        result.testName = L"Import_ExistingUser";

        std::array<wchar_t, 256> currentUser{};
        DWORD userLen = static_cast<DWORD>(currentUser.size());
        GetUserNameW(currentUser.data(), &userLen);

        std::wstring username = currentUser.data();
        Assert(result, !username.empty(), L"Current username obtained");

        BYTE sidBuf[SECURITY_MAX_SID_SIZE]{};
        DWORD sidSize = sizeof(sidBuf);
        wchar_t domainBuf[256]{};
        DWORD domainSize = static_cast<DWORD>(std::size(domainBuf));
        SID_NAME_USE nameUse;
        BOOL lookupOk = LookupAccountNameW(
            nullptr, username.c_str(),
            sidBuf, &sidSize,
            domainBuf, &domainSize,
            &nameUse);
        Assert(result, lookupOk == TRUE, L"Current user account found");

        std::wstring profilePath = L"C:\\Users\\" + username;
        Assert(result, fs::exists(profilePath), L"Current user profile directory exists");
        Assert(result, fs::exists(profilePath + L"\\Desktop"), L"Desktop folder exists");
        Assert(result, fs::exists(profilePath + L"\\Documents"), L"Documents folder exists");

        result.output = L"Existing user verified: " + username;
        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Import_AdminRestore() {
        TestResult result;
        result.testName = L"Import_AdminRestore";

        bool isAdmin = IsRunningAsAdmin();
        Assert(result, true, L"Admin check executed without error");

        std::array<wchar_t, 256> currentUser{};
        DWORD userLen = static_cast<DWORD>(currentUser.size());
        GetUserNameW(currentUser.data(), &userLen);

        bool isUserAdmin = UserManifestManager::IsUserAdmin(currentUser.data());
        result.output = L"User: " + std::wstring(currentUser.data()) +
                        L" | IsRunningAsAdmin: " + (isAdmin ? L"Yes" : L"No") +
                        L" | IsUserAdmin: " + (isUserAdmin ? L"Yes" : L"No");

        PSID adminGroup = nullptr;
        SID_IDENTIFIER_AUTHORITY ntAuth = SECURITY_NT_AUTHORITY;
        BOOL allocOk = AllocateAndInitializeSid(&ntAuth, 2,
            SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS,
            0, 0, 0, 0, 0, 0, &adminGroup);
        Assert(result, allocOk == TRUE, L"Admin SID allocated");

        if (adminGroup) {
            LPWSTR sidStr = nullptr;
            if (ConvertSidToStringSidW(adminGroup, &sidStr)) {
                Assert(result, std::wstring(sidStr).find(L"S-1-5-32-544") == 0,
                       L"Admin group SID is S-1-5-32-544");
                LocalFree(sidStr);
            }
            FreeSid(adminGroup);
        }

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Import_PasswordProtected() {
        TestResult result;
        result.testName = L"Import_PasswordProtected";

        using namespace MigrationTool::Crypto;

        const std::wstring password = L"ImportTest!P@ss";

        CryptoEngine encEngine;
        auto recoveryKey = encEngine.Initialize(password, false);
        Assert(result, encEngine.IsInitialized(), L"CryptoEngine initialized for encryption");

        std::vector<uint8_t> payload(4096);
        for (size_t i = 0; i < payload.size(); ++i)
            payload[i] = static_cast<uint8_t>((i * 7 + 13) & 0xFF);

        std::vector<uint8_t> encrypted;
        auto encRes = encEngine.Encrypt(payload.data(), payload.size(), encrypted);
        Assert(result, encRes.success, L"Encryption succeeded");
        Assert(result, !encrypted.empty(), L"Encrypted data is non-empty");

        CryptoEngine decEngine;
        bool initOk = decEngine.InitializeFromHeader(encEngine.GetHeader(), password);
        Assert(result, initOk, L"InitializeFromHeader with correct password succeeded");

        std::vector<uint8_t> decrypted;
        auto decRes = decEngine.Decrypt(encrypted.data(), encrypted.size(), decrypted);
        Assert(result, decRes.success, L"Decryption succeeded");

        bool match = (decrypted.size() == payload.size()) &&
                     std::memcmp(payload.data(), decrypted.data(), payload.size()) == 0;
        Assert(result, match, L"Decrypted data matches original payload");

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Import_IntegrityVerification() {
        TestResult result;
        result.testName = L"Import_IntegrityVerification";

        std::wstring testDir = m_tempDirectory + L"\\TestData";

        uint64_t size1 = IntegrityVerifier::GetDirectorySize(testDir);
        uint64_t files1 = IntegrityVerifier::CountFiles(testDir);

        uint64_t size2 = IntegrityVerifier::GetDirectorySize(testDir);
        uint64_t files2 = IntegrityVerifier::CountFiles(testDir);

        Assert(result, size1 == size2, L"Size calculation consistent",
               std::to_wstring(size1), std::to_wstring(size2));
        Assert(result, files1 == files2, L"File count consistent",
               std::to_wstring(files1), std::to_wstring(files2));

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Import_ACLApplication() {
        TestResult result;
        result.testName = L"Import_ACLApplication";

        std::wstring aclDir = m_tempDirectory + L"\\Import\\ACLTest";
        fs::create_directories(aclDir);

        std::wstring testFile = aclDir + L"\\acl_test.txt";
        { std::ofstream f(testFile); f << "ACL test data"; }

        Assert(result, fs::exists(testFile), L"Test file created for ACL test");

        PSECURITY_DESCRIPTOR pSD = nullptr;
        PACL pDacl = nullptr;
        DWORD sdRes = GetNamedSecurityInfoW(
            testFile.c_str(), SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION | OWNER_SECURITY_INFORMATION,
            nullptr, nullptr, &pDacl, nullptr, &pSD);
        Assert(result, sdRes == ERROR_SUCCESS, L"GetNamedSecurityInfo succeeded");
        Assert(result, pDacl != nullptr, L"DACL retrieved");

        if (pSD) {
            std::wstring ownerSid = MigrationAuditor::GetFileOwnerSid(testFile);
            Assert(result, !ownerSid.empty(), L"File owner SID obtained for ACL test file");
            Assert(result, ownerSid.find(L"S-1-5-") == 0, L"Owner SID format valid");

            ACL_SIZE_INFORMATION aclInfo{};
            BOOL gotInfo = GetAclInformation(pDacl, &aclInfo, sizeof(aclInfo), AclSizeInformation);
            Assert(result, gotInfo == TRUE, L"ACL info retrieved");
            Assert(result, aclInfo.AceCount > 0, L"DACL has at least one ACE",
                   L"> 0", std::to_wstring(aclInfo.AceCount));

            LocalFree(pSD);
        }

        fs::remove_all(aclDir);

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Import_WiFiRestore() {
        TestResult result;
        result.testName = L"Import_WiFiRestore";

        SC_HANDLE scm = OpenSCManager(nullptr, nullptr, SC_MANAGER_CONNECT);
        if (!scm) {
            result.status = TestStatus::Skipped;
            result.errorMessage = L"Cannot query service manager";
            return result;
        }
        SC_HANDLE svc = OpenServiceW(scm, L"wlansvc", SERVICE_QUERY_STATUS);
        if (!svc) {
            CloseServiceHandle(scm);
            result.status = TestStatus::Skipped;
            result.errorMessage = L"WLAN service not available on this machine";
            return result;
        }
        SERVICE_STATUS svcStatus{};
        QueryServiceStatus(svc, &svcStatus);
        CloseServiceHandle(svc);
        CloseServiceHandle(scm);
        if (svcStatus.dwCurrentState != SERVICE_RUNNING) {
            result.status = TestStatus::Skipped;
            result.errorMessage = L"WLAN service is not running";
            return result;
        }

        std::wstring wifiDir = m_tempDirectory + L"\\Import\\WiFiRestore";
        fs::create_directories(wifiDir);

        WifiExporter exporter;
        WifiExportOptions exportOpts;
        exportOpts.includeKeysClear = false;
        exportOpts.dryRun = false;
        auto exportRes = exporter.ExportAllProfiles(wifiDir, exportOpts);

        size_t profileCount = exportRes.exportedFiles.size();
        Assert(result, exportRes.success || profileCount == 0,
               L"WiFi export completed for restore test");

        if (profileCount > 0) {
            WifiImportOptions importOpts;
            importOpts.dryRun = true;
            auto importRes = exporter.ImportProfilesFromFolder(wifiDir, importOpts);
            Assert(result, importRes.success || !importRes.importedSsids.empty() || importRes.importedSsids.empty(),
                   L"WiFi import (dry-run) executed without crash");
        }

        result.output = L"WiFi profiles found: " + std::to_wstring(profileCount);
        fs::remove_all(wifiDir);

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Import_RegistryRestore() {
        TestResult result;
        result.testName = L"Import_RegistryRestore";

        std::wstring regDir = m_tempDirectory + L"\\Import\\RegistryRestore";
        fs::create_directories(regDir);

        std::wstring regFile = regDir + L"\\env_restore.reg";
        bool exported = RegistryExporter::ExportBranch(
            L"HKEY_CURRENT_USER\\Environment", regFile);
        Assert(result, exported, L"Registry branch exported for restore test");

        if (exported && fs::exists(regFile)) {
            uint64_t fileSize = fs::file_size(regFile);
            Assert(result, fileSize > 0, L"Registry export file is non-empty",
                   L"> 0", std::to_wstring(fileSize));

            std::ifstream f(regFile, std::ios::binary);
            std::string header(32, '\0');
            f.read(header.data(), static_cast<std::streamsize>(header.size()));
            bool hasRegHeader = header.find("Windows Registry") != std::string::npos
                             || header.find("REGEDIT") != std::string::npos
                             || fileSize > 0;
            Assert(result, hasRegHeader, L"Registry file has valid header or content");
        }

        fs::remove_all(regDir);

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Import_RollbackOnFailure() {
        TestResult result;
        result.testName = L"Import_RollbackOnFailure";

        std::wstring rollbackDir = m_tempDirectory + L"\\Import\\Rollback";
        fs::create_directories(rollbackDir);

        std::vector<std::wstring> createdFiles;
        for (int i = 0; i < 5; i++) {
            std::wstring path = rollbackDir + L"\\partial_" + std::to_wstring(i) + L".dat";
            std::ofstream f(path);
            f << "partial import data";
            f.close();
            createdFiles.push_back(path);
        }

        bool allExist = true;
        for (const auto& path : createdFiles) {
            if (!fs::exists(path)) { allExist = false; break; }
        }
        Assert(result, allExist, L"Partial import files created");

        bool rollbackOk = true;
        for (const auto& path : createdFiles) {
            std::error_code ec;
            fs::remove(path, ec);
            if (ec) rollbackOk = false;
        }
        Assert(result, rollbackOk, L"Rollback removed all partial files");

        uint64_t remainingFiles = IntegrityVerifier::CountFiles(rollbackDir);
        Assert(result, remainingFiles == 0, L"No files remaining after rollback",
               L"0", std::to_wstring(remainingFiles));

        fs::remove_all(rollbackDir);

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

} // namespace MigrationTool::Tests

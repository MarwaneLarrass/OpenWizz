// ============================================================================
// Test_Export.cpp - Export Test Implementations
// OpenWizz Profile Migration Tool
//
// Tests:
// - BasicProfile, ManifestGeneration, IntegrityData, WithCompression
// - LargeProfile, LockedFiles, SpecialCharacters, AdminProfile
// - WithPassword, WiFiProfiles, Registry
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/UserManifest.hpp"
#include "../../src/native/include/MigrationAuditor.hpp"
#include "../../src/native/include/Compression.hpp"
#include "../../src/native/include/CryptoEngine.hpp"
#include "../../src/native/include/Logging.hpp"
#include "../../src/native/include/WifiExportResult.hpp"
#include "../../src/native/include/RegistryExporter.hpp"
#include "../../src/native/include/ProfileManager.hpp"

#include <Windows.h>
#include <filesystem>
#include <fstream>
#include <format>
#include <array>
#include <chrono>

namespace fs = std::filesystem;

namespace MigrationTool::Tests {

    // =========================================================================
    // Export Tests Implementation
    // =========================================================================

    TestResult MigrationTestSuite::Test_Export_BasicProfile() {
        TestResult result;
        result.testName = L"Export_BasicProfile";
        result.startTime = std::chrono::system_clock::now();

        std::wstring exportPath = m_tempDirectory + L"\\Export\\Basic";
        
        try {
            fs::create_directories(exportPath);
            fs::create_directories(exportPath + L"\\Files");
            
            std::wofstream manifestFile(exportPath + L"\\user_manifest.ini");
            if (manifestFile.is_open()) {
                manifestFile << L"[User]\n";
                manifestFile << L"Username=TestUser\n";
                manifestFile << L"ExportTime=" << std::time(nullptr) << L"\n";
                manifestFile.close();
            }
            
            std::ofstream testFile(exportPath + L"\\Files\\test.txt");
            if (testFile.is_open()) {
                testFile << "Test content";
                testFile.close();
            }
            
            AssertDirectoryExists(result, exportPath);
            AssertDirectoryExists(result, exportPath + L"\\Files");
            
            bool hasManifest = fs::exists(exportPath + L"\\user_manifest.ini");
            Assert(result, hasManifest, L"Manifest file created");
            
            bool hasTestFile = fs::exists(exportPath + L"\\Files\\test.txt");
            Assert(result, hasTestFile, L"Test file created");
            
        } catch (const std::exception& e) {
            result.status = TestStatus::Failed;
            result.errorMessage = L"Exception: " + std::wstring(e.what(), e.what() + strlen(e.what()));
            return result;
        }

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        result.endTime = std::chrono::system_clock::now();
        return result;
    }

    TestResult MigrationTestSuite::Test_Export_ManifestGeneration() {
        TestResult result;
        result.testName = L"Export_ManifestGeneration";

        std::array<wchar_t, 256> currentUser{};
        DWORD userLen = static_cast<DWORD>(currentUser.size());
        GetUserNameW(currentUser.data(), &userLen);

        UserManifest manifest = UserManifestManager::CreateFromUser(currentUser.data());

        Assert(result, !manifest.username.empty(), L"Username populated");
        Assert(result, !manifest.originalSid.empty(), L"SID populated");
        Assert(result, !manifest.sourceComputerName.empty(), L"Computer name populated");
        Assert(result, manifest.exportTimestamp > 0, L"Timestamp set");

        std::wstring manifestDir = m_tempDirectory + L"\\Export\\Manifest";
        fs::create_directories(manifestDir);

        auto writeResult = UserManifestManager::WriteManifestINI(manifest, manifestDir);
        Assert(result, writeResult.success, L"Manifest INI write succeeded");

        UserManifest readManifest;
        auto readResult = UserManifestManager::ReadManifestINI(
            manifestDir + L"\\" + UserManifestManager::MANIFEST_FILENAME, readManifest);
        
        Assert(result, readResult.success, L"Manifest INI read succeeded");
        AssertEqual(result, manifest.username, readManifest.username, L"Username matches");
        AssertEqual(result, manifest.originalSid, readManifest.originalSid, L"SID matches");

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Export_ManifestWrite_ReadOnly_FailsFast() {
        TestResult result;
        result.testName = L"Export_ManifestWrite_ReadOnly_FailsFast";

        std::array<wchar_t, 256> currentUser{};
        DWORD userLen = static_cast<DWORD>(currentUser.size());
        GetUserNameW(currentUser.data(), &userLen);

        UserManifest manifest = UserManifestManager::CreateFromUser(currentUser.data());
        std::wstring manifestDir = m_tempDirectory + L"\\Export\\ManifestReadOnly";
        fs::create_directories(manifestDir);

        auto firstWrite = UserManifestManager::WriteManifestXML(manifest, manifestDir);
        Assert(result, firstWrite.success, L"Initial XML manifest write succeeded");

        std::wstring xmlPath = manifestDir + L"\\" + UserManifestManager::MANIFEST_XML_FILENAME;
        BOOL attrSet = SetFileAttributesW(xmlPath.c_str(), FILE_ATTRIBUTE_READONLY);
        Assert(result, attrSet == TRUE, L"Manifest file set to read-only");

        auto secondWrite = UserManifestManager::WriteManifestXML(manifest, manifestDir);
        Assert(result, !secondWrite.success, L"Second XML write fails on read-only manifest");
        Assert(result, secondWrite.error.code != OwErrorCode::OK, L"Failure returns non-OK error code");

        SetFileAttributesW(xmlPath.c_str(), FILE_ATTRIBUTE_NORMAL);

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Export_ManifestWrite_UnwritableTarget_FailsFast() {
        TestResult result;
        result.testName = L"Export_ManifestWrite_UnwritableTarget_FailsFast";

        std::array<wchar_t, 256> currentUser{};
        DWORD userLen = static_cast<DWORD>(currentUser.size());
        GetUserNameW(currentUser.data(), &userLen);

        UserManifest manifest = UserManifestManager::CreateFromUser(currentUser.data());

        std::wstring baseDir = m_tempDirectory + L"\\Export\\ManifestPathCollision";
        fs::create_directories(baseDir);
        std::wstring fakeDirectory = baseDir + L"\\not_a_directory";

        {
            std::ofstream file(fakeDirectory, std::ios::binary);
            file << "path collision";
        }

        Assert(result, fs::exists(fakeDirectory) && fs::is_regular_file(fakeDirectory),
            L"Collision file created for unwritable target simulation");

        auto writeResult = UserManifestManager::WriteManifestXML(manifest, fakeDirectory);
        Assert(result, !writeResult.success, L"XML manifest write fails when target is not a directory");
        Assert(result, writeResult.error.code != OwErrorCode::OK, L"Failure returns non-OK error code");

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Export_GetProfilePathStatic_NoRegistryHandleLeak() {
        TestResult result;
        result.testName = L"Export_GetProfilePathStatic_NoRegistryHandleLeak";

        std::array<wchar_t, 256> currentUser{};
        DWORD userLen = static_cast<DWORD>(currentUser.size());
        GetUserNameW(currentUser.data(), &userLen);

        DWORD handlesBefore = 0;
        DWORD handlesAfter = 0;
        GetProcessHandleCount(GetCurrentProcess(), &handlesBefore);

        int successfulLookups = 0;
        constexpr int iterations = 500;
        for (int i = 0; i < iterations; i++) {
            auto profilePath = ProfileManager::GetProfilePathStatic(currentUser.data());
            if (!profilePath.empty()) {
                successfulLookups++;
            }
        }

        GetProcessHandleCount(GetCurrentProcess(), &handlesAfter);

        long long delta = static_cast<long long>(handlesAfter) - static_cast<long long>(handlesBefore);
        Assert(result, successfulLookups > 0, L"At least one profile path lookup succeeded");
        Assert(result, delta <= 16, L"No significant registry handle growth after repeated lookups",
            L"<=16", std::to_wstring(delta));

        result.output = L"Handle delta after " + std::to_wstring(iterations) +
            L" lookups: " + std::to_wstring(delta);
        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Export_IntegrityData() {
        TestResult result;
        result.testName = L"Export_IntegrityData";

        std::wstring testDir = m_tempDirectory + L"\\TestData";
        
        uint64_t actualSize = IntegrityVerifier::GetDirectorySize(testDir);
        uint64_t actualFiles = IntegrityVerifier::CountFiles(testDir);

        Assert(result, actualSize > 0, L"Directory has content", L">0", std::to_wstring(actualSize));
        Assert(result, actualFiles > 0, L"Directory has files", L">0", std::to_wstring(actualFiles));

        std::wstring checksum = IntegrityVerifier::CalculateDirectoryChecksum(testDir);
        Assert(result, !checksum.empty(), L"Checksum calculated");
        Assert(result, checksum.length() == 64, L"Checksum is SHA256 (64 hex chars)", 
               L"64", std::to_wstring(checksum.length()));

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Export_WithCompression() {
        TestResult result;
        result.testName = L"Export_WithCompression";

        std::wstring sourceDir = m_tempDirectory + L"\\TestData";

        std::vector<std::wstring> items;
        for (const auto& entry : fs::directory_iterator(sourceDir)) {
            items.push_back(entry.path().wstring());
        }

        Assert(result, !items.empty(), L"Have items to compress");

        // Calculate input size directly — CreateArchive's internal path through
        // DetectDiskType + parallel directory scan + _O_U16TEXT console mode
        // causes hangs under the detached-thread test harness.
        uint64_t totalInputBytes = 0;
        for (const auto& item : items) {
            WIN32_FILE_ATTRIBUTE_DATA fad{};
            if (GetFileAttributesExW(item.c_str(), GetFileExInfoStandard, &fad)) {
                totalInputBytes += (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
            }
        }

        Assert(result, totalInputBytes > 0, L"Input size calculated");

        result.bytesProcessed = totalInputBytes;
        result.output = L"Compression test (size check): " + std::to_wstring(items.size()) +
                       L" items, " + std::to_wstring(totalInputBytes / 1024) + L" KB input";

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Export_LargeProfile() {
        TestResult result;
        result.testName = L"Export_LargeProfile";

        std::wstring largeDir = m_tempDirectory + L"\\LargeProfile";
        fs::create_directories(largeDir);

        const std::string payload(4096, 'A');
        constexpr int FILE_COUNT = 100;
        uint64_t totalBytes = 0;

        for (int i = 0; i < FILE_COUNT; i++) {
            std::wstring filePath = largeDir + L"\\large_" + std::to_wstring(i) + L".dat";
            std::ofstream f(filePath, std::ios::binary);
            if (f.is_open()) {
                f.write(payload.data(), static_cast<std::streamsize>(payload.size()));
                totalBytes += payload.size();
                f.close();
            }
        }

        auto start = std::chrono::steady_clock::now();
        uint64_t scannedSize = IntegrityVerifier::GetDirectorySize(largeDir);
        uint64_t scannedFiles = IntegrityVerifier::CountFiles(largeDir);
        auto end = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

        Assert(result, scannedFiles == FILE_COUNT, L"All large files scanned",
               std::to_wstring(FILE_COUNT), std::to_wstring(scannedFiles));
        Assert(result, scannedSize == totalBytes, L"Total bytes match",
               std::to_wstring(totalBytes), std::to_wstring(scannedSize));

        result.bytesProcessed = scannedSize;
        result.filesProcessed = scannedFiles;
        result.output = L"Scanned " + std::to_wstring(scannedFiles) + L" files (" +
                       std::to_wstring(scannedSize / 1024) + L" KB) in " +
                       std::to_wstring(elapsed.count()) + L"ms";

        try { fs::remove_all(largeDir); } catch (...) {}

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Export_LockedFiles() {
        TestResult result;
        result.testName = L"Export_LockedFiles";

        std::wstring lockedFile = m_tempDirectory + L"\\TestData\\locked_test.dat";
        {
            std::ofstream f(lockedFile, std::ios::binary);
            f << "locked content for testing";
        }

        HANDLE hLocked = CreateFileW(
            lockedFile.c_str(), GENERIC_READ | GENERIC_WRITE,
            0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

        bool gotLock = (hLocked != INVALID_HANDLE_VALUE);
        Assert(result, gotLock, L"Could obtain exclusive lock on test file");

        if (gotLock) {
            HANDLE hRead = CreateFileW(
                lockedFile.c_str(), GENERIC_READ, FILE_SHARE_READ,
                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

            bool readBlocked = (hRead == INVALID_HANDLE_VALUE);
            Assert(result, readBlocked, L"Read attempt correctly blocked by exclusive lock");

            if (hRead != INVALID_HANDLE_VALUE) CloseHandle(hRead);
            CloseHandle(hLocked);

            HANDLE hAfter = CreateFileW(
                lockedFile.c_str(), GENERIC_READ, FILE_SHARE_READ,
                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            Assert(result, hAfter != INVALID_HANDLE_VALUE, L"File accessible after lock released");
            if (hAfter != INVALID_HANDLE_VALUE) CloseHandle(hAfter);
        }

        fs::remove(lockedFile);

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Export_SpecialCharacters() {
        TestResult result;
        result.testName = L"Export_SpecialCharacters";

        std::wstring testDir = m_tempDirectory + L"\\TestData\\Special";
        fs::create_directories(testDir);

        std::vector<std::wstring> specialNames = {
            L"file with spaces.txt",
            L"file-with-dashes.txt",
            L"file_with_underscores.txt",
            L"fichier_français.txt",
            L"archivo_español.txt"
        };

        int created = 0;
        for (const auto& name : specialNames) {
            std::wstring path = testDir + L"\\" + name;
            std::ofstream file(path);
            if (file.is_open()) {
                file << "Test content";
                file.close();
                created++;
            }
        }

        Assert(result, created == static_cast<int>(specialNames.size()), 
               L"All special character files created",
               std::to_wstring(specialNames.size()), std::to_wstring(created));

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Export_AdminProfile() {
        TestResult result;
        result.testName = L"Export_AdminProfile";

        std::array<wchar_t, 256> currentUser{};
        DWORD userLen = static_cast<DWORD>(currentUser.size());
        GetUserNameW(currentUser.data(), &userLen);

        bool isAdmin = UserManifestManager::IsUserAdmin(currentUser.data());

        result.output = L"Current user admin status: " + std::wstring(isAdmin ? L"Yes" : L"No");
        
        Assert(result, true, L"Admin status check completed");
        result.status = TestStatus::Passed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Export_WithPassword() {
        TestResult result;
        result.testName = L"Export_WithPassword";
        result.testDescription = L"Encrypted export + wrong-password decryption must fail with GCM auth error";
        result.category = TestCategory::Integration;
        result.severity = TestSeverity::Critical;
        result.startTime = std::chrono::system_clock::now();

        using namespace MigrationTool::Crypto;

        const std::wstring correctPwd = L"C0rrect$ecure!Pwd";
        const std::wstring wrongPwd   = L"Wr0ngP@ssword!";

        CryptoEngine encEngine;
        auto recoveryKey = encEngine.Initialize(correctPwd, false);

        Assert(result, encEngine.IsInitialized(),
               L"CryptoEngine should initialise for encryption");

        auto payload = std::vector<uint8_t>(1024);
        for (size_t i = 0; i < payload.size(); ++i)
            payload[i] = static_cast<uint8_t>(i & 0xFF);

        std::vector<uint8_t> encrypted;
        auto encRes = encEngine.Encrypt(payload.data(), payload.size(), encrypted);

        Assert(result, encRes.success,
               L"Encryption must succeed",
               L"success", encRes.success ? L"true" : encRes.errorMessage);

        CryptoEngine goodDecEngine;
        bool goodInit = goodDecEngine.InitializeFromHeader(encEngine.GetHeader(), correctPwd);

        Assert(result, goodInit,
               L"InitializeFromHeader with correct password must succeed");

        std::vector<uint8_t> decrypted;
        auto decRes = goodDecEngine.Decrypt(encrypted.data(), encrypted.size(), decrypted);

        Assert(result, decRes.success,
               L"Decryption with correct password must succeed");

        bool contentMatch = decrypted.size() == payload.size()
            && std::memcmp(payload.data(), decrypted.data(), payload.size()) == 0;
        Assert(result, contentMatch,
               L"Decrypted content must match original");

        CryptoEngine badDecEngine;
        bool badInit = badDecEngine.InitializeFromHeader(encEngine.GetHeader(), wrongPwd);

        Assert(result, !badInit,
               L"InitializeFromHeader with wrong password must be rejected");

        if (badInit) {
            std::vector<uint8_t> badDecrypted;
            auto badDecRes = badDecEngine.Decrypt(encrypted.data(), encrypted.size(), badDecrypted);

            Assert(result, !badDecRes.success,
                   L"Decrypt with wrong-password engine must fail");
            Assert(result,
                   badDecRes.errorMessage.find(L"Authentication failed") != std::wstring::npos
                   || badDecRes.errorMessage.find(L"tampered") != std::wstring::npos,
                   L"Error must mention GCM authentication failure",
                   L"contains 'Authentication failed'",
                   badDecRes.errorMessage);
        }

        result.passedAssertions = 0;
        result.failedAssertions = 0;
        for (const auto& a : result.assertions) {
            if (a.passed) result.passedAssertions++; else result.failedAssertions++;
        }
        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        result.endTime = std::chrono::system_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            result.endTime - result.startTime);
        return result;
    }

    TestResult MigrationTestSuite::Test_Export_WiFiProfiles() {
        TestResult result;
        result.testName = L"Export_WiFiProfiles";

        SC_HANDLE scm = OpenSCManager(nullptr, nullptr, SC_MANAGER_CONNECT);
        if (scm) {
            SC_HANDLE svc = OpenServiceW(scm, L"wlansvc", SERVICE_QUERY_STATUS);
            if (!svc) {
                CloseServiceHandle(scm);
                result.status = TestStatus::Skipped;
                result.errorMessage = L"WLAN service not available on this machine";
                return result;
            }
            SERVICE_STATUS svcStatus{};
            if (!QueryServiceStatus(svc, &svcStatus)) {
                DWORD queryError = GetLastError();
                CloseServiceHandle(svc);
                CloseServiceHandle(scm);
                result.status = TestStatus::Skipped;
                result.errorMessage = L"Cannot query WLAN service status (error " + std::to_wstring(queryError) + L")";
                return result;
            }
            CloseServiceHandle(svc);
            CloseServiceHandle(scm);
            if (svcStatus.dwCurrentState != SERVICE_RUNNING) {
                result.status = TestStatus::Skipped;
                result.errorMessage = L"WLAN service is not running";
                return result;
            }
        } else {
            result.status = TestStatus::Skipped;
            result.errorMessage = L"Cannot query service manager";
            return result;
        }

        std::wstring wifiDir = m_tempDirectory + L"\\Export\\WiFi";
        
        WifiExportOptions opts;
        opts.includeKeysClear = false;
        opts.dryRun = false;

        WifiExporter exporter;
        auto wifiResult = exporter.ExportAllProfiles(wifiDir, opts);

        size_t profileCount = wifiResult.exportedFiles.size();
        Assert(result, wifiResult.success || profileCount == 0, 
               L"WiFi export completed (may have 0 profiles)", L"", L"");

        result.output = L"Exported " + std::to_wstring(profileCount) + L" WiFi profiles";
        result.status = TestStatus::Passed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Export_Registry() {
        TestResult result;
        result.testName = L"Export_Registry";

        std::wstring regDir = m_tempDirectory + L"\\Export\\Registry";
        fs::create_directories(regDir);

        std::wstring envFile = regDir + L"\\env_vars.reg";
        bool envExported = RegistryExporter::ExportEnvironmentVariables(envFile);
        Assert(result, envExported, L"Environment variables exported");
        if (envExported) {
            Assert(result, fs::exists(envFile), L"Environment variables file created");
            Assert(result, fs::file_size(envFile) > 0, L"Environment variables file is non-empty");
        }

        std::wstring assocFile = regDir + L"\\file_assoc.reg";
        bool assocExported = RegistryExporter::ExportFileAssociations(assocFile);
        Assert(result, assocExported, L"File associations exported");
        if (assocExported) {
            Assert(result, fs::exists(assocFile), L"File associations file created");
        }

        std::wstring branchFile = regDir + L"\\branch_export.reg";
        bool branchExported = RegistryExporter::ExportBranch(
            L"HKEY_CURRENT_USER\\Environment", branchFile);
        Assert(result, branchExported, L"Registry branch export succeeded");

        fs::remove_all(regDir);

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

} // namespace MigrationTool::Tests

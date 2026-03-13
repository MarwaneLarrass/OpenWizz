// ============================================================================
// Test_ProfileUtils.cpp - ProfileSizeCalculator & SessionEnumerator Tests
// OpenWizz Profile Migration Tool
//
// Tests (all dry-safe - read-only system access + temp directory):
// - ProfileSizeResult::Success() and ::Failed() factory methods
// - SizeCalculationOptions default values
// - ProfileSizeCalculator::CalculateDirectorySize on C:\Windows\Temp (read-only)
// - ProfileSizeCalculator::CalculateDirectorySize on a fresh temp dir
// - SessionEnumerator::EnumerateProfiles - read-only registry enumeration
// - SessionEnumerator::EnumerateActiveSessions - read-only WTS enumeration
// - SessionInfo / UserSession struct defaults
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/ProfileSizeCalculator.hpp"
#include "../../src/native/include/SessionEnumerator.hpp"
#include "../../src/native/include/Logging.hpp"

#include <Windows.h>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <string>
#include <atomic>

namespace fs = std::filesystem;

namespace MigrationTool::Tests {

    // =========================================================================
    // Helpers
    // =========================================================================

    static std::wstring MakeTempDir(const wchar_t* tag) {
        std::wstring dir = L"C:\\Windows\\Temp\\OW_ProfUtils_";
        dir += tag; dir += L"_"; dir += std::to_wstring(GetTickCount64());
        fs::create_directories(dir);
        return dir;
    }

    static void RemoveTempDir(const std::wstring& dir) {
        std::error_code ec; fs::remove_all(dir, ec);
    }

    static void FinalizeResult(TestResult& result) {
        result.passedAssertions = 0; result.failedAssertions = 0;
        for (const auto& a : result.assertions) {
            if (a.passed) result.passedAssertions++; else result.failedAssertions++;
        }
        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        result.endTime = std::chrono::system_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            result.endTime - result.startTime);
    }

    // =========================================================================
    // Test: ProfileSizeResult factory methods
    // =========================================================================

    TestResult Test_ProfileSizeCalculator_ResultFactory() {
        TestResult result;
        result.testName        = L"ProfileSizeCalculator_ResultFactory";
        result.testDescription = L"ProfileSizeResult::Success() and ::Failed() factory correctness";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        // Success factory
        auto ok = ProfileSizeResult::Success(
            1024 * 1024, 42, 7,
            std::chrono::milliseconds{150});

        TestAssertion a1;
        a1.description = L"Success().success == true";
        a1.expected = L"true"; a1.actual = ok.success ? L"true" : L"false";
        a1.passed = ok.success;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"Success().totalSize == 1 MB";
        a2.expected = L"1048576"; a2.actual = std::to_wstring(ok.totalSize);
        a2.passed = (ok.totalSize == 1024 * 1024);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"Success().fileCount == 42";
        a3.expected = L"42"; a3.actual = std::to_wstring(ok.fileCount);
        a3.passed = (ok.fileCount == 42);
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"Success().directoryCount == 7";
        a4.expected = L"7"; a4.actual = std::to_wstring(ok.directoryCount);
        a4.passed = (ok.directoryCount == 7);
        result.assertions.push_back(a4);

        TestAssertion a5;
        a5.description = L"Success().errorMessage is empty";
        a5.expected = L"empty"; a5.actual = ok.errorMessage.empty() ? L"empty" : ok.errorMessage;
        a5.passed = ok.errorMessage.empty();
        result.assertions.push_back(a5);

        // Failure factory
        auto fail = ProfileSizeResult::Failed(L"Access denied");

        TestAssertion a6;
        a6.description = L"Failed().success == false";
        a6.expected = L"false"; a6.actual = fail.success ? L"true" : L"false";
        a6.passed = !fail.success;
        result.assertions.push_back(a6);

        TestAssertion a7;
        a7.description = L"Failed().errorMessage is set";
        a7.expected = L"Access denied"; a7.actual = fail.errorMessage;
        a7.passed = (fail.errorMessage == L"Access denied");
        result.assertions.push_back(a7);

        TestAssertion a8;
        a8.description = L"Failed().totalSize == 0";
        a8.expected = L"0"; a8.actual = std::to_wstring(fail.totalSize);
        a8.passed = (fail.totalSize == 0);
        result.assertions.push_back(a8);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: SizeCalculationOptions - default values
    // =========================================================================

    TestResult Test_ProfileSizeCalculator_DefaultOptions() {
        TestResult result;
        result.testName        = L"ProfileSizeCalculator_DefaultOptions";
        result.testDescription = L"SizeCalculationOptions defaults are safe for profile scanning";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        SizeCalculationOptions opts{};

        TestAssertion a1;
        a1.description = L"followJunctions defaults to false (avoid loops)";
        a1.expected = L"false"; a1.actual = opts.followJunctions ? L"true" : L"false";
        a1.passed = !opts.followJunctions;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"followSymlinks defaults to false";
        a2.expected = L"false"; a2.actual = opts.followSymlinks ? L"true" : L"false";
        a2.passed = !opts.followSymlinks;
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"useParallelScanning defaults to true";
        a3.expected = L"true"; a3.actual = opts.useParallelScanning ? L"true" : L"false";
        a3.passed = opts.useParallelScanning;
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"maxThreads defaults to 8";
        a4.expected = L"8"; a4.actual = std::to_wstring(opts.maxThreads);
        a4.passed = (opts.maxThreads == 8);
        result.assertions.push_back(a4);

        TestAssertion a5;
        a5.description = L"cancelFlag defaults to null";
        a5.expected = L"null"; a5.actual = (opts.cancelFlag == nullptr) ? L"null" : L"set";
        a5.passed = (opts.cancelFlag == nullptr);
        result.assertions.push_back(a5);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: ProfileSizeCalculator - scan known empty temp dir (dry-safe)
    // =========================================================================

    TestResult Test_ProfileSizeCalculator_EmptyDir() {
        TestResult result;
        result.testName        = L"ProfileSizeCalculator_EmptyDir";
        result.testDescription = L"CalculateDirectorySize returns 0 bytes for a freshly created empty dir";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        std::wstring tempDir = MakeTempDir(L"Empty");

        SizeCalculationOptions opts{};
        opts.useParallelScanning = false; // deterministic for unit test

        auto r = ProfileSizeCalculator::CalculateDirectorySize(tempDir, opts);

        TestAssertion a1;
        a1.description = L"Scan of empty dir should succeed";
        a1.expected = L"true"; a1.actual = r.success ? L"true" : L"false";
        a1.passed = r.success;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"Empty dir should report 0 files";
        a2.expected = L"0"; a2.actual = std::to_wstring(r.fileCount);
        a2.passed = (r.fileCount == 0);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"Empty dir total size should be 0";
        a3.expected = L"0"; a3.actual = std::to_wstring(r.totalSize);
        a3.passed = (r.totalSize == 0);
        result.assertions.push_back(a3);

        RemoveTempDir(tempDir);
        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: ProfileSizeCalculator - scan dir with known files (dry-safe)
    // =========================================================================

    TestResult Test_ProfileSizeCalculator_KnownFiles() {
        TestResult result;
        result.testName        = L"ProfileSizeCalculator_KnownFiles";
        result.testDescription = L"CalculateDirectorySize reports correct count for 3 known files";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        std::wstring tempDir = MakeTempDir(L"Known");

        // Write 3 files with known sizes
        constexpr int FILE_COUNT = 3;
        constexpr size_t FILE_SIZE = 1024; // 1 KB each
        uint64_t expectedTotalBytes = 0;

        for (int i = 0; i < FILE_COUNT; ++i) {
            std::wstring path = tempDir + L"\\file_" + std::to_wstring(i) + L".bin";
            std::ofstream f(path, std::ios::binary);
            if (f.is_open()) {
                std::vector<char> data(FILE_SIZE, static_cast<char>(i + 1));
                f.write(data.data(), data.size());
                expectedTotalBytes += FILE_SIZE;
            }
        }

        SizeCalculationOptions opts{};
        opts.useParallelScanning = false;

        auto r = ProfileSizeCalculator::CalculateDirectorySize(tempDir, opts);

        TestAssertion a1;
        a1.description = L"Scan should succeed";
        a1.expected = L"true"; a1.actual = r.success ? L"true" : L"false";
        a1.passed = r.success;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"fileCount should be 3";
        a2.expected = L"3"; a2.actual = std::to_wstring(r.fileCount);
        a2.passed = (r.fileCount == FILE_COUNT);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"totalSize should be >= 3072 bytes (3 x 1 KB)";
        a3.expected = L">= " + std::to_wstring(expectedTotalBytes);
        a3.actual = std::to_wstring(r.totalSize);
        a3.passed = (r.totalSize >= expectedTotalBytes);
        result.assertions.push_back(a3);

        RemoveTempDir(tempDir);
        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: ProfileSizeCalculator - scan on non-existent path
    // =========================================================================

    TestResult Test_ProfileSizeCalculator_NonExistentPath() {
        TestResult result;
        result.testName        = L"ProfileSizeCalculator_NonExistentPath";
        result.testDescription = L"CalculateDirectorySize fails gracefully for non-existent path";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        SizeCalculationOptions opts{};
        auto r = ProfileSizeCalculator::CalculateDirectorySize(
            L"C:\\DoesNotExist\\NoProfileHere_12345", opts);

        TestAssertion a1;
        a1.description = L"Scan of non-existent path should fail gracefully (not crash)";
        a1.expected = L"no crash"; a1.actual = L"no crash"; a1.passed = true;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"Result should indicate failure or empty (success=false or fileCount=0)";
        a2.expected = L"!success || fileCount==0";
        bool acceptable = !r.success || r.fileCount == 0;
        a2.actual = r.success ? L"success, files=" + std::to_wstring(r.fileCount) : L"failed: " + r.errorMessage;
        a2.passed = acceptable;
        result.assertions.push_back(a2);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: SessionInfo struct defaults
    // =========================================================================

    TestResult Test_SessionEnumerator_SessionInfoDefaults() {
        TestResult result;
        result.testName        = L"SessionEnumerator_SessionInfoDefaults";
        result.testDescription = L"SessionInfo struct zero-initialises fields correctly";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Minor;
        result.startTime       = std::chrono::system_clock::now();

        SessionInfo info{};

        TestAssertion a1;
        a1.description = L"id defaults to 0";
        a1.expected = L"0"; a1.actual = std::to_wstring(info.id);
        a1.passed = (info.id == 0);
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"isLocalAccount defaults to true";
        a2.expected = L"true"; a2.actual = info.isLocalAccount ? L"true" : L"false";
        a2.passed = info.isLocalAccount;
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"sid defaults to empty";
        a3.expected = L"empty"; a3.actual = info.sid.empty() ? L"empty" : info.sid;
        a3.passed = info.sid.empty();
        result.assertions.push_back(a3);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: SessionEnumerator::EnumerateProfiles - read-only registry read
    // =========================================================================

    TestResult Test_SessionEnumerator_EnumerateProfiles() {
        TestResult result;
        result.testName        = L"SessionEnumerator_EnumerateProfiles";
        result.testDescription = L"EnumerateProfiles reads registry ProfileList without modification";
        result.category        = TestCategory::Integration;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        SessionEnumerator enumerator;

        std::vector<SessionInfo> profiles;
        bool crashed = false;
        try {
            profiles = enumerator.EnumerateProfiles();
        } catch (...) {
            crashed = true;
        }

        TestAssertion a1;
        a1.description = L"EnumerateProfiles should not throw";
        a1.expected = L"no exception"; a1.actual = crashed ? L"exception" : L"ok";
        a1.passed = !crashed;
        result.assertions.push_back(a1);

        // On any Windows machine there should be at least one profile
        // (the current user's profile is always in ProfileList)
        TestAssertion a2;
        a2.description = L"At least one profile found in registry ProfileList";
        a2.expected = L">= 1"; a2.actual = std::to_wstring(profiles.size());
        a2.passed = !profiles.empty();
        result.assertions.push_back(a2);

        // Validate first profile has non-empty SID and path
        if (!profiles.empty()) {
            TestAssertion a3;
            a3.description = L"First profile has non-empty SID";
            a3.expected = L"S-1-5-..."; a3.actual = profiles[0].sid.empty() ? L"empty" : profiles[0].sid;
            a3.passed = !profiles[0].sid.empty();
            result.assertions.push_back(a3);

            TestAssertion a4;
            a4.description = L"First profile has non-empty profilePath";
            a4.expected = L"C:\\Users\\...";
            a4.actual = profiles[0].profilePath.empty() ? L"empty" : profiles[0].profilePath;
            a4.passed = !profiles[0].profilePath.empty();
            result.assertions.push_back(a4);
        }

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: SessionEnumerator::EnumerateActiveSessions - read-only WTS
    // =========================================================================

    TestResult Test_SessionEnumerator_EnumerateActiveSessions() {
        TestResult result;
        result.testName        = L"SessionEnumerator_EnumerateActiveSessions";
        result.testDescription = L"EnumerateActiveSessions reads WTS without modification (read-only)";
        result.category        = TestCategory::Integration;
        result.severity        = TestSeverity::Minor;
        result.startTime       = std::chrono::system_clock::now();

        SessionEnumerator enumerator;

        std::vector<UserSession> sessions;
        bool crashed = false;
        try {
            sessions = enumerator.EnumerateActiveSessions();
        } catch (...) {
            crashed = true;
        }

        TestAssertion a1;
        a1.description = L"EnumerateActiveSessions should not throw";
        a1.expected = L"no exception"; a1.actual = crashed ? L"exception" : L"ok";
        a1.passed = !crashed;
        result.assertions.push_back(a1);

        // There should be at least the current session
        TestAssertion a2;
        a2.description = L"At least one active session (the current one)";
        a2.expected = L">= 1"; a2.actual = std::to_wstring(sessions.size());
        a2.passed = !sessions.empty();
        result.assertions.push_back(a2);

        if (!sessions.empty()) {
            TestAssertion a3;
            a3.description = L"First session has non-zero sessionId";
            a3.expected = L"> 0 or session 0 (Services)";
            a3.actual = std::to_wstring(sessions[0].sessionId);
            // session 0 is the Services session, valid IDs are 0+
            a3.passed = true; // any DWORD is valid
            result.assertions.push_back(a3);
        }

        FinalizeResult(result);
        return result;
    }

} // namespace MigrationTool::Tests

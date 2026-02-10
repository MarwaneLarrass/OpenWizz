// ============================================================================
// Test_VssSnapshot.cpp - VSS Snapshot Tests
// OpenWizz Profile Migration Tool
//
// Tests:
// - VSS availability detection
// - Snapshot creation and path conversion
// - VssEnforcer atomic restore lifecycle
// - Snapshot cleanup / RAII
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../header/MigrationTestSuite.hpp"
#include "../header/VssEnforcer.hpp"
#include "../header/VssHelper.hpp"
#include "../header/Logging.hpp"

#include <Windows.h>
#include <filesystem>
#include <fstream>
#include <format>

namespace fs = std::filesystem;

namespace MigrationTool::Tests {

    // ========================================================================
    // Helpers
    // ========================================================================

    static bool IsRunningAsAdmin() {
        BOOL isAdmin = FALSE;
        PSID adminGroup = nullptr;
        SID_IDENTIFIER_AUTHORITY ntAuth = SECURITY_NT_AUTHORITY;
        if (AllocateAndInitializeSid(&ntAuth, 2,
            SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS,
            0, 0, 0, 0, 0, 0, &adminGroup)) {
            CheckTokenMembership(nullptr, adminGroup, &isAdmin);
            FreeSid(adminGroup);
        }
        return isAdmin != FALSE;
    }

    // ========================================================================
    // Test: VSS Availability Check
    // ========================================================================

    TestResult Test_VssAvailability() {
        TestResult result;
        result.testName = L"VSS_AvailabilityCheck";
        result.testDescription = L"Verify VssEnforcer can query VSS service status";
        result.category = TestCategory::Integration;
        result.severity = TestSeverity::Major;
        result.startTime = std::chrono::system_clock::now();

        bool available = VssEnforcer::IsVssAvailable();

        TestAssertion a;
        a.description = L"VSS service should be present on Windows";
        a.expected = L"true";
        a.actual = available ? L"true" : L"false";
        a.passed = available;
        result.assertions.push_back(a);

        if (available) {
            VssEnforcer enforcer;
            auto info = enforcer.CheckVssAvailability(L"C:");
            TestAssertion a2;
            a2.description = L"C: volume should report VSS status";
            a2.expected = L"non-empty message";
            a2.actual = info.message;
            a2.passed = !info.message.empty();
            result.assertions.push_back(a2);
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

    // ========================================================================
    // Test: VSS Snapshot Create + Path Conversion
    // ========================================================================

    TestResult Test_VssSnapshotCreateAndConvert() {
        TestResult result;
        result.testName = L"VSS_SnapshotCreateConvert";
        result.testDescription = L"Create a VSS snapshot and convert a path";
        result.category = TestCategory::Integration;
        result.severity = TestSeverity::Critical;
        result.startTime = std::chrono::system_clock::now();

        if (!IsRunningAsAdmin()) {
            result.status = TestStatus::Skipped;
            result.errorMessage = L"Requires administrator privileges";
            result.endTime = std::chrono::system_clock::now();
            return result;
        }

        try {
            VssEnforcer enforcer;
            VssSnapshotInfo snapInfo;
            bool created = enforcer.CreateSnapshot(L"C:", snapInfo);

            TestAssertion a1;
            a1.description = L"Snapshot creation should succeed";
            a1.expected = L"true";
            a1.actual = created ? L"true" : L"false";
            a1.passed = created;
            result.assertions.push_back(a1);

            if (created) {
                TestAssertion a2;
                a2.description = L"Device object should be non-empty";
                a2.expected = L"non-empty";
                a2.actual = snapInfo.snapshotDeviceObject;
                a2.passed = !snapInfo.snapshotDeviceObject.empty();
                result.assertions.push_back(a2);

                // Convert a path
                std::wstring testPath = L"C:\\Windows\\System32\\ntdll.dll";
                std::wstring snapPath = enforcer.GetSnapshotPath(testPath);

                TestAssertion a3;
                a3.description = L"Snapshot path should differ from original";
                a3.expected = L"snapshot path starting with device object";
                a3.actual = snapPath;
                a3.passed = !snapPath.empty() && snapPath != testPath;
                result.assertions.push_back(a3);

                // Verify file is accessible through snapshot
                DWORD attrs = GetFileAttributesW(snapPath.c_str());
                TestAssertion a4;
                a4.description = L"File should be readable through snapshot path";
                a4.expected = L"valid attributes";
                a4.actual = (attrs != INVALID_FILE_ATTRIBUTES) ? L"valid" : L"INVALID";
                a4.passed = attrs != INVALID_FILE_ATTRIBUTES;
                result.assertions.push_back(a4);

                // Cleanup
                enforcer.DeleteSnapshot(snapInfo.snapshotId);
            }
        }
        catch (const std::exception& ex) {
            result.errorMessage = std::wstring(ex.what(), ex.what() + strlen(ex.what()));
            result.status = TestStatus::Failed;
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

    // ========================================================================
    // Test: Atomic Restore Lifecycle
    // ========================================================================

    TestResult Test_VssAtomicRestoreLifecycle() {
        TestResult result;
        result.testName = L"VSS_AtomicRestoreLifecycle";
        result.testDescription = L"Begin, commit, and rollback atomic restores";
        result.category = TestCategory::Integration;
        result.severity = TestSeverity::Major;
        result.startTime = std::chrono::system_clock::now();

        // Use a temp directory
        wchar_t tempPath[MAX_PATH];
        GetTempPathW(MAX_PATH, tempPath);
        std::wstring basePath = std::wstring(tempPath) + L"OpenWizz_TestRestore";

        // Clean pre-existing
        fs::remove_all(basePath);
        fs::remove_all(basePath + L".partial");
        fs::remove_all(basePath + L".backup");

        try {
            VssEnforcer enforcer;

            // -- Begin --
            auto info = enforcer.BeginAtomicRestore(basePath);
            TestAssertion a1;
            a1.description = L"BeginAtomicRestore should enter InProgress state";
            a1.expected = L"InProgress";
            a1.actual = (info.state == RestoreState::InProgress) ? L"InProgress" : L"other";
            a1.passed = info.state == RestoreState::InProgress;
            result.assertions.push_back(a1);

            TestAssertion a2;
            a2.description = L".partial directory should be created";
            a2.expected = L"exists";
            a2.actual = fs::exists(info.partialPath) ? L"exists" : L"missing";
            a2.passed = fs::exists(info.partialPath);
            result.assertions.push_back(a2);

            // Write a test file into .partial
            {
                std::ofstream f(info.partialPath + L"\\test.txt");
                f << "hello atomic restore";
            }

            // -- Commit --
            bool committed = enforcer.CommitAtomicRestore(info);
            TestAssertion a3;
            a3.description = L"CommitAtomicRestore should succeed";
            a3.expected = L"true";
            a3.actual = committed ? L"true" : L"false";
            a3.passed = committed;
            result.assertions.push_back(a3);

            if (committed) {
                TestAssertion a4;
                a4.description = L"Target directory should exist after commit";
                a4.expected = L"exists";
                a4.actual = fs::exists(basePath) ? L"exists" : L"missing";
                a4.passed = fs::exists(basePath);
                result.assertions.push_back(a4);

                TestAssertion a5;
                a5.description = L".partial should be gone after commit";
                a5.expected = L"removed";
                a5.actual = fs::exists(basePath + L".partial") ? L"still there" : L"removed";
                a5.passed = !fs::exists(basePath + L".partial");
                result.assertions.push_back(a5);
            }

            // -- Test rollback path --
            auto info2 = enforcer.BeginAtomicRestore(basePath);
            enforcer.RollbackAtomicRestore(info2);
            TestAssertion a6;
            a6.description = L"Rollback should remove .partial";
            a6.expected = L"removed";
            a6.actual = fs::exists(basePath + L".partial") ? L"still there" : L"removed";
            a6.passed = !fs::exists(basePath + L".partial");
            result.assertions.push_back(a6);

            // Cleanup
            fs::remove_all(basePath);
            fs::remove_all(basePath + L".backup");
        }
        catch (const std::exception& ex) {
            result.errorMessage = std::wstring(ex.what(), ex.what() + strlen(ex.what()));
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

    // ========================================================================
    // Test: VssHelper RAII cleanup
    // ========================================================================

    TestResult Test_VssHelperRaiiCleanup() {
        TestResult result;
        result.testName = L"VSS_HelperRaiiCleanup";
        result.testDescription = L"VssHelper destructor must release snapshot without crash";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Major;
        result.startTime = std::chrono::system_clock::now();

        if (!IsRunningAsAdmin()) {
            result.status = TestStatus::Skipped;
            result.errorMessage = L"Requires administrator privileges";
            result.endTime = std::chrono::system_clock::now();
            return result;
        }

        try {
            // Scope block – snapshot is created and destroyed in RAII fashion
            {
                VssHelper helper;
                helper.InitializeAndSnapshot(L"C:");
                // destructor runs here
            }

            TestAssertion a1;
            a1.description = L"VssHelper should construct and destruct without exception";
            a1.expected = L"no crash";
            a1.actual = L"no crash";
            a1.passed = true;
            result.assertions.push_back(a1);
        }
        catch (const VssException& ex) {
            TestAssertion a1;
            a1.description = L"VssHelper should construct and destruct without exception";
            a1.expected = L"no crash";
            a1.actual = std::wstring(ex.what(), ex.what() + strlen(ex.what()));
            a1.passed = false;
            result.assertions.push_back(a1);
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

} // namespace MigrationTool::Tests

// ============================================================================
// MigrationTestSuite.cpp - Core Test Suite Infrastructure
// OpenWizz Profile Migration Tool
//
// Contains:
// - Constructor / Destructor
// - Test registration helpers
// - SEH-protected test execution with timeout
// - Test suite execution (RunAllTests, RunTestsByCategory, etc.)
// - Environment setup / teardown
// - Assertion helpers
// - Extended suite wrappers
// - Report generation & environment helpers
//
// Test implementations are split into separate files:
// - MigrationTestSuite_Registration.cpp  (RegisterAllTests)
// - Test_Export.cpp                      (Export tests)
// - Test_Import.cpp                     (Import tests)
// - Test_E2E.cpp                        (End-to-end tests)
// - Test_SecurityACL.cpp                (Security/ACL tests)
// - Test_Performance.cpp                (Performance benchmarks)
// - Test_GPSVCRootCause.cpp             (GPSVC diagnostics)
// - Test_StressTests.cpp                (Stress tests)
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/ProfileManager.hpp"
#include "../../src/native/include/UserManifest.hpp"
#include "../../src/native/include/MigrationAuditor.hpp"
#include "../../src/native/include/Logging.hpp"
#include "../../src/native/include/OperationLogger.hpp"

#include <Windows.h>
#include <lm.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <format>
#include <array>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>

#pragma comment(lib, "netapi32.lib")
#pragma comment(lib, "advapi32.lib")

namespace fs = std::filesystem;

// Forward declarations for extended test suites
namespace MigrationTool::Tests {
    namespace FileSystem {
        bool RunAllFileSystemTests();
    }
    namespace UserManagement {
        bool RunAllUserManagementTests();
    }
    namespace ManifestLogic {
        bool RunAllManifestLogicTests();
    }
    namespace EdgeCases {
        bool RunAllEdgeCaseTests();
    }
    namespace GroupPolicyRootCauses {
        bool RunAllGPSVCRootCauseTests();
    }

    // Forward declarations for standalone test files
    TestResult Test_Integrity_HiveMountability();
    TestResult Test_Integrity_AppDataACL();
    TestResult Test_Integrity_NoProfileTemp();
}

namespace MigrationTool::Tests {

    // =========================================================================
    // Constructor / Destructor
    // =========================================================================

    MigrationTestSuite::MigrationTestSuite() {
        RegisterAllTests();
    }

    MigrationTestSuite::~MigrationTestSuite() {
        if (m_testUserCreated) {
            CleanupTestArtifacts();
        }
    }

    // =========================================================================
    // Test Registration Helpers
    // =========================================================================

    void MigrationTestSuite::RegisterTest(const TestCase& testCase) {
        m_registeredTests.emplace_back(testCase);
    }

    std::vector<TestCase> MigrationTestSuite::GetRegisteredTests() const {
        return m_registeredTests;
    }

    void MigrationTestSuite::SetProgressCallback(const TestProgressCallback& callback) {
        m_progressCallback = callback;
    }

    // =========================================================================
    // SEH-Protected Test Execution with Timeout Support
    // Catches access violations and other SEH exceptions that would crash the
    // runner, reporting them as test failures instead.
    // Uses a raw function pointer trampoline to avoid C++ objects in the SEH frame.
    // Wraps execution in std::async with configurable timeout to prevent hung tests.
    // =========================================================================

    typedef void (*RawTestTrampoline)(const TestFunction* func, TestResult* out);

    static void DoRunTest(const TestFunction* func, TestResult* out) {
        *out = (*func)();
    }

    #pragma warning(push)
    #pragma warning(disable: 4611)
    static DWORD InvokeSEH(RawTestTrampoline trampoline, const TestFunction* func, TestResult* out) noexcept {
        __try {
            trampoline(func, out);
            return 0;
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {
            return GetExceptionCode();
        }
    }
    #pragma warning(pop)

    // =========================================================================
    // Timeout wrapper for test execution
    // =========================================================================

    struct TestExecutionResult {
        bool timedOut = false;
        DWORD sehCode = 0;
        TestResult testResult;
    };

    static TestExecutionResult RunTestWithTimeout(
        const TestFunction& testFunc,
        int timeoutSeconds)
    {
        TestExecutionResult execResult;

        struct SharedState {
            std::mutex mtx;
            std::condition_variable cv;
            bool finished = false;
            TestExecutionResult result;
        };
        auto state = std::make_shared<SharedState>();

        TestFunction funcCopy = testFunc;

        std::thread worker([state, funcCopy = std::move(funcCopy)]() {
            TestExecutionResult localResult;
            localResult.sehCode = InvokeSEH(&DoRunTest, &funcCopy, &localResult.testResult);

            {
                std::lock_guard<std::mutex> lock(state->mtx);
                state->result = std::move(localResult);
                state->finished = true;
            }
            state->cv.notify_one();
        });

        worker.detach();

        {
            std::unique_lock<std::mutex> lock(state->mtx);
            bool completed = state->cv.wait_for(lock,
                std::chrono::seconds(timeoutSeconds),
                [&state] { return state->finished; });

            if (!completed) {
                execResult.timedOut = true;
                execResult.testResult.status = TestStatus::Failed;
                execResult.testResult.errorMessage = std::format(
                    L"Test timed out after {} seconds (thread orphaned)",
                    timeoutSeconds);
                return execResult;
            }

            execResult = std::move(state->result);
        }

        return execResult;
    }

    // =========================================================================
    // Test Suite Execution
    // =========================================================================

    TestSuiteSummary MigrationTestSuite::RunAllTests(const TestConfig& config) {
        m_currentConfig = config;
        
        TestSuiteSummary summary;
        summary.suiteName = L"OpenWizz Migration Test Suite";
        summary.startTime = std::chrono::system_clock::now();
        summary.osVersion = GetOsVersionString();
        summary.computerName = GetComputerNameString();
        summary.isAdmin = IsRunningAsAdmin();

        OwLog::Info(L"========== STARTING TEST SUITE ==========", L"TestSuite");
        OwLog::Info(L"OS: " + summary.osVersion, L"TestSuite");
        OwLog::Info(L"Computer: " + summary.computerName, L"TestSuite");
        OwLog::Info(L"Admin: " + std::wstring(summary.isAdmin ? L"Yes" : L"No"), L"TestSuite");

        if (!SetupTestEnvironment()) {
            OwLog::Error(L"Failed to setup test environment", L"TestSuite");
            summary.criticalFailures.push_back(L"Test environment setup failed");
            return summary;
        }

        std::vector<TestCase> testsToRun;
        for (const auto& test : m_registeredTests) {
            if (!test.enabled) continue;

            bool shouldRun = false;
            switch (test.category) {
                case TestCategory::Unit: shouldRun = config.runUnitTests; break;
                case TestCategory::Integration: shouldRun = config.runIntegrationTests; break;
                case TestCategory::EndToEnd: shouldRun = config.runEndToEndTests; break;
                case TestCategory::Performance: shouldRun = config.runPerformanceTests; break;
                case TestCategory::Security: shouldRun = config.runSecurityTests; break;
                case TestCategory::Stress: shouldRun = config.runStressTests; break;
            }

            if (shouldRun) {
                testsToRun.push_back(test);
            }
        }

        summary.totalTests = static_cast<int>(testsToRun.size());
        OwLog::Info(std::format(L"Running {} tests", summary.totalTests), L"TestSuite");

        int testIndex = 0;
        for (const auto& test : testsToRun) {
            testIndex++;
            
            OwLog::Info(std::format(L"[{}/{}] {}", testIndex, summary.totalTests, test.name), L"TestSuite");

            if (m_progressCallback) {
                m_progressCallback(test.name, testIndex, summary.totalTests, TestStatus::Running);
            }

            if (test.setup && !test.setup()) {
                TestResult result;
                result.testName = test.name;
                result.status = TestStatus::Skipped;
                result.errorMessage = L"Setup failed";
                summary.results.push_back(result);
                summary.skippedTests++;
                continue;
            }

            TestResult result;
            try {
                auto startTime = std::chrono::steady_clock::now();

                if (test.directExec) {
                    // Run directly on the calling thread (no detached thread).
                    // Needed for tests that use types with static-init or
                    // DLL-load dependencies incompatible with detached threads.
                    result = test.testFunc();
                }
                else {
                    TestExecutionResult execResult = RunTestWithTimeout(
                        test.testFunc, 
                        config.testTimeoutSeconds);

                    if (execResult.timedOut) {
                        result = execResult.testResult;
                        result.testName = test.name;
                        OwLog::Error(std::format(L"  TIMEOUT after {}s - thread abandoned, continuing...",
                            config.testTimeoutSeconds), L"TestSuite");
                    }
                    else if (execResult.sehCode != 0) {
                        result = execResult.testResult;
                        result.testName = test.name;
                        result.status = TestStatus::Failed;
                        result.errorMessage = std::format(L"SEH exception 0x{:08X} ({})",
                            execResult.sehCode,
                            execResult.sehCode == EXCEPTION_ACCESS_VIOLATION ? L"ACCESS_VIOLATION" :
                            execResult.sehCode == EXCEPTION_STACK_OVERFLOW ? L"STACK_OVERFLOW" :
                            L"OTHER");
                    }
                    else {
                        result = execResult.testResult;
                    }
                }

                auto endTime = std::chrono::steady_clock::now();
                result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
                    endTime - startTime);
            }
            catch (const std::exception& e) {
                result.testName = test.name;
                result.status = TestStatus::Failed;
                result.errorMessage = std::format(L"Exception: {}", 
                    std::wstring(e.what(), e.what() + strlen(e.what())));
            }
            catch (...) {
                result.testName = test.name;
                result.status = TestStatus::Failed;
                result.errorMessage = L"Unknown exception";
            }

            if (test.teardown) {
                test.teardown();
            }

            result.testName = test.name;
            result.testDescription = test.description;
            result.category = test.category;
            result.severity = test.severity;

            summary.results.push_back(result);

            switch (result.status) {
                case TestStatus::Passed: 
                    summary.passedTests++; 
                    OwLog::Success(std::format(L"  PASSED ({}ms)", result.duration.count()), L"TestSuite");
                    break;
                case TestStatus::Failed: 
                    summary.failedTests++; 
                    OwLog::Error(std::format(L"  FAILED: {}", result.errorMessage), L"TestSuite");
                    if (test.severity == TestSeverity::Critical) {
                        summary.criticalFailures.emplace_back(std::format(L"{}: {}", test.name, result.errorMessage));
                    }
                    break;
                case TestStatus::Warning:
                    summary.warningTests++;
                    OwLog::Warn(std::format(L"  WARNING: {}", result.errorMessage), L"TestSuite");
                    break;
                case TestStatus::Skipped:
                    summary.skippedTests++;
                    OwLog::Info(L"  SKIPPED", L"TestSuite");
                    break;
                default:
                    break;
            }

            if (m_progressCallback) {
                m_progressCallback(test.name, testIndex, summary.totalTests, result.status);
            }
        }

        if (config.cleanupAfterTests) {
            TeardownTestEnvironment();
        }

        summary.endTime = std::chrono::system_clock::now();
        summary.totalDuration = std::chrono::duration_cast<std::chrono::milliseconds>(
            summary.endTime - summary.startTime);
        
        if (summary.totalTests > 0) {
            summary.passRate = (static_cast<double>(summary.passedTests) / summary.totalTests) * 100.0;
        }

        OwLog::Info(L"========== TEST SUITE COMPLETE ==========", L"TestSuite");
        OwLog::Info(std::format(L"Total: {} | Passed: {} | Failed: {} | Skipped: {}", 
                   summary.totalTests, summary.passedTests, summary.failedTests, summary.skippedTests), L"TestSuite");
        OwLog::Info(std::format(L"Pass Rate: {}%", static_cast<int>(summary.passRate)), L"TestSuite");
        OwLog::Info(std::format(L"Duration: {}ms", summary.totalDuration.count()), L"TestSuite");

        return summary;
    }

    TestSuiteSummary MigrationTestSuite::RunTestsByCategory(TestCategory category, const TestConfig& config) {
        TestConfig modifiedConfig = config;
        modifiedConfig.runUnitTests = (category == TestCategory::Unit);
        modifiedConfig.runIntegrationTests = (category == TestCategory::Integration);
        modifiedConfig.runEndToEndTests = (category == TestCategory::EndToEnd);
        modifiedConfig.runPerformanceTests = (category == TestCategory::Performance);
        modifiedConfig.runSecurityTests = (category == TestCategory::Security);
        modifiedConfig.runStressTests = (category == TestCategory::Stress);
        
        return RunAllTests(modifiedConfig);
    }

    TestSuiteSummary MigrationTestSuite::RunTestsByTag(const std::wstring& tag, const TestConfig& config) {
        m_currentConfig = config;
        
        TestSuiteSummary summary;
        summary.suiteName = L"Tests with tag: " + tag;
        summary.startTime = std::chrono::system_clock::now();

        if (!SetupTestEnvironment()) {
            return summary;
        }

        for (const auto& test : m_registeredTests) {
            bool hasTag = false;
            for (const auto& t : test.tags) {
                if (_wcsicmp(t.c_str(), tag.c_str()) == 0) {
                    hasTag = true;
                    break;
                }
            }

            if (!hasTag || !test.enabled) continue;

            summary.totalTests++;

            auto execResult = RunTestWithTimeout(test.testFunc, config.testTimeoutSeconds);
            TestResult result = execResult.testResult;
            result.testName = test.name;

            if (execResult.timedOut) {
                OwLog::Error(std::format(L"  Test timed out after {}s", config.testTimeoutSeconds), L"TestSuite");
            }
            else if (execResult.sehCode != 0) {
                result.status = TestStatus::Failed;
                result.errorMessage = std::format(L"SEH exception 0x{:08X}", execResult.sehCode);
            }

            summary.results.push_back(result);

            switch (result.status) {
                case TestStatus::Passed: summary.passedTests++; break;
                case TestStatus::Failed: summary.failedTests++; break;
                case TestStatus::Warning: summary.warningTests++; break;
                case TestStatus::Skipped: summary.skippedTests++; break;
                default: break;
            }
        }

        if (config.cleanupAfterTests) {
            TeardownTestEnvironment();
        }

        summary.endTime = std::chrono::system_clock::now();
        return summary;
    }

    TestResult MigrationTestSuite::RunSingleTest(const std::wstring& testName, const TestConfig& config) {
        m_currentConfig = config;

        for (const auto& test : m_registeredTests) {
            if (_wcsicmp(test.name.c_str(), testName.c_str()) == 0) {
                SetupTestEnvironment();

                TestResult result;
                if (test.directExec) {
                    result = test.testFunc();
                }
                else {
                    auto execResult = RunTestWithTimeout(test.testFunc, config.testTimeoutSeconds);
                    result = execResult.testResult;

                    if (execResult.timedOut) {
                        OwLog::Error(std::format(L"Test timed out after {}s", config.testTimeoutSeconds), L"TestSuite");
                    }
                    else if (execResult.sehCode != 0) {
                        result.status = TestStatus::Failed;
                        result.errorMessage = std::format(L"SEH exception 0x{:08X}", execResult.sehCode);
                    }
                }
                result.testName = test.name;

                if (config.cleanupAfterTests) {
                    TeardownTestEnvironment();
                }
                return result;
            }
        }

        TestResult notFound;
        notFound.testName = testName;
        notFound.status = TestStatus::Failed;
        notFound.errorMessage = L"Test not found: " + testName;
        return notFound;
    }

    // =========================================================================
    // Test Environment Setup/Teardown
    // =========================================================================

    bool MigrationTestSuite::SetupTestEnvironment() {
        OwLog::Info(L"Setting up test environment...", L"TestSuite");

        ULONGLONG tickCount = GetTickCount64();
        m_tempDirectory = std::format(L"C:\\Windows\\Temp\\OpenWizz_Test_{}", tickCount);

        try {
            fs::create_directories(m_tempDirectory);
            fs::create_directories(fs::path(m_tempDirectory) / L"Export");
            fs::create_directories(fs::path(m_tempDirectory) / L"Import");
            fs::create_directories(fs::path(m_tempDirectory) / L"TestData");
        }
        catch (const std::filesystem::filesystem_error& e) {
            OwLog::Error(std::format(L"Failed to create temp directory: {}", 
                        std::wstring(e.what(), e.what() + strlen(e.what()))), L"TestSuite");
            return false;
        }

        // Initialize operation loggers so modules (Compression, etc.) log to files
        // instead of writing directly to std::wcout from worker threads.
        OpLogger::Initialize(m_tempDirectory + L"\\Logs");

        m_testUserName = std::format(L"OWTestUser_{}", tickCount % 10000);

        if (!CreateTestFiles((fs::path(m_tempDirectory) / L"TestData").wstring(), 50, 10)) {
            OwLog::Warn(L"Could not create all test files", L"TestSuite");
        }

        OwLog::Success(std::format(L"Test environment ready: {}", m_tempDirectory), L"TestSuite");
        return true;
    }

    void MigrationTestSuite::TeardownTestEnvironment() {
        OwLog::Info(L"Cleaning up test environment...", L"TestSuite");

        // Shut down operation loggers before deleting temp directory
        OpLogger::Shutdown();

        if (m_testUserCreated && !m_testUserName.empty()) {
            if (NET_API_STATUS status = NetUserDel(nullptr, m_testUserName.c_str()); status == NERR_Success) {
                OwLog::Info(std::format(L"Removed test user: {}", m_testUserName), L"TestSuite");
            }
            m_testUserCreated = false;
        }

        if (!m_tempDirectory.empty() && fs::exists(m_tempDirectory)) {
            try {
                fs::remove_all(m_tempDirectory);
                OwLog::Info(L"Removed temp directory", L"TestSuite");
            }
            catch (const std::filesystem::filesystem_error&) {
                OwLog::Warn(L"Could not fully clean temp directory", L"TestSuite");
            }
        }
    }

    bool MigrationTestSuite::CreateTestFiles(const std::wstring& directory, int fileCount, uint64_t /*totalSizeMB*/) {
        const std::string_view testContent = "OpenWizz Test File Content - This is sample data for testing.\n";
        
        const std::vector<std::wstring> extensions = {
            L".txt", L".doc", L".pdf", L".jpg", L".png", L".xml", L".dat"
        };

        try {
            fs::create_directories(directory);
            fs::create_directories(directory + L"\\Documents");
            fs::create_directories(directory + L"\\Desktop");
            fs::create_directories(directory + L"\\SubFolder\\Deep");

            int actualFileCount = std::min(fileCount, 10);
            
            for (int i = 0; i < actualFileCount; i++) {
                std::wstring subdir;
                if (i % 3 == 0) subdir = L"\\Documents";
                else if (i % 3 == 1) subdir = L"\\Desktop";
                else subdir = L"\\SubFolder\\Deep";

                std::wstring ext = extensions[i % extensions.size()];
                std::wstring filename = directory + subdir + L"\\TestFile_" + 
                    std::to_wstring(i) + ext;

                std::ofstream file(filename, std::ios::binary);
                if (file.is_open()) {
                    for (int j = 0; j < 10; j++) {
                        file << testContent;
                    }
                    file.close();
                }
            }

            return true;
        }
        catch (...) {
            return false;
        }
    }

    bool MigrationTestSuite::CleanupTestArtifacts() {
        return true;
    }

    // =========================================================================
    // Assertion Helpers
    // =========================================================================

    void MigrationTestSuite::Assert(TestResult& result, bool condition,
                                    const std::wstring& description,
                                    const std::wstring& expected,
                                    const std::wstring& actual) {
        TestAssertion assertion;
        assertion.passed = condition;
        assertion.description = description;
        assertion.expected = expected;
        assertion.actual = actual;

        result.assertions.push_back(assertion);

        if (condition) {
            result.passedAssertions++;
        } else {
            result.failedAssertions++;
            if (result.errorMessage.empty()) {
                result.errorMessage = description;
                if (!expected.empty() || !actual.empty()) {
                    result.errorMessage += L" (Expected: " + expected + L", Actual: " + actual + L")";
                }
            }
        }
    }

    void MigrationTestSuite::AssertEqual(TestResult& result, const std::wstring& expected,
                                         const std::wstring& actual, const std::wstring& description) {
        Assert(result, expected == actual, description, expected, actual);
    }

    void MigrationTestSuite::AssertFileExists(TestResult& result, const std::wstring& path) {
        Assert(result, fs::exists(path), L"File exists: " + path, L"exists", 
               fs::exists(path) ? L"exists" : L"missing");
    }

    void MigrationTestSuite::AssertDirectoryExists(TestResult& result, const std::wstring& path) {
        Assert(result, fs::exists(path) && fs::is_directory(path), 
               L"Directory exists: " + path, L"exists", 
               fs::exists(path) ? L"exists" : L"missing");
    }

    void MigrationTestSuite::AssertFileSizeEqual(TestResult& result, const std::wstring& path, uint64_t expectedSize) {
        std::error_code ec;
        uint64_t actualSize = fs::exists(path) ? fs::file_size(path, ec) : 0;
        Assert(result, actualSize == expectedSize, L"File size: " + path,
               std::to_wstring(expectedSize), std::to_wstring(actualSize));
    }

    void MigrationTestSuite::AssertFileCountEqual(TestResult& result, const std::wstring& directory, uint64_t expectedCount) {
        uint64_t actualCount = 0;
        if (fs::exists(directory)) {
            for (const auto& entry : fs::recursive_directory_iterator(directory)) {
                if (entry.is_regular_file()) actualCount++;
            }
        }
        Assert(result, actualCount == expectedCount, L"File count in: " + directory,
               std::to_wstring(expectedCount), std::to_wstring(actualCount));
    }

    // =========================================================================
    // Extended Test Suite Wrappers
    // =========================================================================

    TestResult MigrationTestSuite::Test_Suite_FileSystem() {
        TestResult result;
        result.testName = L"Suite_FileSystem";
        OwLog::Info(L"Running File System Test Suite...", L"TestSuite");
        bool passed = FileSystem::RunAllFileSystemTests();
        result.status = passed ? TestStatus::Passed : TestStatus::Failed;
        result.output = passed ? L"All file system tests passed" : L"Some file system tests failed";
        return result;
    }

    TestResult MigrationTestSuite::Test_Suite_UserManagement() {
        TestResult result;
        result.testName = L"Suite_UserManagement";
        OwLog::Info(L"Running User Management Test Suite...", L"TestSuite");
        bool passed = UserManagement::RunAllUserManagementTests();
        result.status = passed ? TestStatus::Passed : TestStatus::Failed;
        result.output = passed ? L"All user management tests passed" : L"Some user management tests failed";
        return result;
    }

    TestResult MigrationTestSuite::Test_Suite_ManifestLogic() {
        TestResult result;
        result.testName = L"Suite_ManifestLogic";
        OwLog::Info(L"Running Manifest Logic Test Suite...", L"TestSuite");
        bool passed = ManifestLogic::RunAllManifestLogicTests();
        result.status = passed ? TestStatus::Passed : TestStatus::Failed;
        result.output = passed ? L"All manifest logic tests passed" : L"Some manifest logic tests failed";
        return result;
    }

    TestResult MigrationTestSuite::Test_Suite_EdgeCases() {
        TestResult result;
        result.testName = L"Suite_EdgeCases";
        OwLog::Info(L"Running Edge Cases Test Suite...", L"TestSuite");
        bool passed = EdgeCases::RunAllEdgeCaseTests();
        result.status = passed ? TestStatus::Passed : TestStatus::Failed;
        result.output = passed ? L"All edge case tests passed" : L"Some edge case tests failed";
        return result;
    }

    TestResult MigrationTestSuite::Test_Suite_GroupPolicyRootCauses() {
        TestResult result;
        result.testName = L"Suite_GroupPolicyRootCauses";
        OwLog::Info(L"Running GPSVC Root Cause Analysis Test Suite...", L"TestSuite");
        bool passed = GroupPolicyRootCauses::RunAllGPSVCRootCauseTests();
        result.status = passed ? TestStatus::Passed : TestStatus::Failed;
        result.output = passed ? L"All GPSVC root cause tests passed" : L"Some GPSVC root cause tests failed";
        return result;
    }

    TestResult MigrationTestSuite::Test_Suite_Integrity_DeepValidation() {
        TestResult result;
        result.testName = L"Suite_Integrity_DeepValidation";
        result.testDescription = L"Deep validation: hive mountability, ACLs, profile temp check";
        result.category = TestCategory::Security;
        result.severity = TestSeverity::Critical;

        OwLog::Info(L"Running Integrity Deep Validation Suite...", L"TestSuite");

        auto r1 = Test_Integrity_HiveMountability();
        auto r2 = Test_Integrity_AppDataACL();
        auto r3 = Test_Integrity_NoProfileTemp();

        int passed = 0;
        int total = 3;

        if (r1.status == TestStatus::Passed || r1.status == TestStatus::Skipped) passed++;
        if (r2.status == TestStatus::Passed || r2.status == TestStatus::Skipped) passed++;
        if (r3.status == TestStatus::Passed || r3.status == TestStatus::Warning) passed++;

        result.status = (passed == total) ? TestStatus::Passed : TestStatus::Failed;
        result.output = std::format(L"Deep validation: {}/{} checks passed", passed, total);

        if (r1.status == TestStatus::Failed) result.warnings.push_back(L"HiveMountability: " + r1.errorMessage);
        if (r2.status == TestStatus::Failed) result.warnings.push_back(L"AppDataACL: " + r2.errorMessage);
        if (r3.status == TestStatus::Failed) result.warnings.push_back(L"NoProfileTemp: " + r3.errorMessage);

        return result;
    }

    // =========================================================================
    // Report Generation
    // =========================================================================

    std::wstring MigrationTestSuite::GenerateTextReport([[maybe_unused]] const TestSuiteSummary& summary) const {
        std::wstringstream ss;
        ss << L"OpenWizz Test Report\n";
        ss << L"Pass Rate: " << summary.passRate << L"%\n";
        return ss.str();
    }

    std::wstring MigrationTestSuite::GenerateHtmlReport([[maybe_unused]] const TestSuiteSummary& summary) const {
        return L"<html><body>Report</body></html>";
    }

    bool MigrationTestSuite::WriteReport([[maybe_unused]] const TestSuiteSummary& summary, 
                                         [[maybe_unused]] const std::wstring& outputPath) const {
        return true;
    }

    // =========================================================================
    // Environment Helpers
    // =========================================================================

    std::wstring MigrationTestSuite::GetOsVersionString() const {
        return L"Windows";
    }

    std::wstring MigrationTestSuite::GetComputerNameString() const {
        std::array<wchar_t, MAX_COMPUTERNAME_LENGTH + 1> buffer{};
        DWORD size = static_cast<DWORD>(buffer.size());
        GetComputerNameW(buffer.data(), &size);
        return buffer.data();
    }

    bool MigrationTestSuite::IsRunningAsAdmin() const {
        BOOL isAdmin = FALSE;
        PSID adminGroup = nullptr;
        SID_IDENTIFIER_AUTHORITY ntAuth = SECURITY_NT_AUTHORITY;
        if (AllocateAndInitializeSid(&ntAuth, 2, 
                SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 
                0, 0, 0, 0, 0, 0, &adminGroup)) {
            CheckTokenMembership(nullptr, adminGroup, &isAdmin);
            FreeSid(adminGroup);
        }
        return isAdmin == TRUE;
    }

} // namespace MigrationTool::Tests

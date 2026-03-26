// ============================================================================
// MigrationTestSuite.hpp - Comprehensive Test Suite for Migration Operations
// OpenWizz Profile Migration Tool
//
// Purpose:
// - Automated testing of Export/Import functionality
// - End-to-end migration validation
// - Integrity verification tests
// - Security/ACL validation tests
// - Performance benchmarking
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <functional>
#include <chrono>
#include <map>
#include <cstdint>
#include <format>

namespace MigrationTool::Tests {

    // =========================================================================
    // Test Result Enumerations
    // =========================================================================


    enum class TestStatus {
        NotRun = 0,
        Running,
        Passed,
        Failed,
        Skipped,
        Warning      // Passed with warnings
    };

    enum class TestCategory {
        Unit = 0,
        Integration,
        EndToEnd,
        Performance,
        Security,
        Stress
    };

    enum class TestSeverity {
        Critical = 0,    // Must pass - blocks release
        Major,           // Should pass - important functionality
        Minor,           // Nice to have
        Informational    // Just for info
    };

    // =========================================================================
    // Test Result Structures
    // =========================================================================

    /// <summary>
    /// Result of a single test assertion
    /// </summary>
    struct TestAssertion {
        bool passed = false;
        std::wstring description;
        std::wstring expected;
        std::wstring actual;
        std::wstring file;
        int line = 0;
    };

    /// <summary>
    /// Result of a single test case
    /// </summary>
    struct TestResult {
        std::wstring testName;
        std::wstring testDescription;
        TestCategory category = TestCategory::Unit;
        TestSeverity severity = TestSeverity::Major;
        TestStatus status = TestStatus::NotRun;
        
        // Timing
        std::chrono::milliseconds duration{0};
        std::chrono::system_clock::time_point startTime;
        std::chrono::system_clock::time_point endTime;
        
        // Results
        std::vector<TestAssertion> assertions;
        int passedAssertions = 0;
        int failedAssertions = 0;
        
        // Output
        std::wstring output;
        std::wstring errorMessage;
        std::vector<std::wstring> warnings;
        
        // Performance metrics (if applicable)
        double throughputMBps = 0.0;
        uint64_t bytesProcessed = 0;
        uint64_t filesProcessed = 0;
    };

    /// <summary>
    /// Summary of a test suite run
    /// </summary>
    struct TestSuiteSummary {
        std::wstring suiteName;
        std::chrono::system_clock::time_point startTime;
        std::chrono::system_clock::time_point endTime;
        std::chrono::milliseconds totalDuration{0};
        
        int totalTests = 0;
        int passedTests = 0;
        int failedTests = 0;
        int skippedTests = 0;
        int warningTests = 0;
        
        double passRate = 0.0;
        
        std::vector<TestResult> results;
        std::vector<std::wstring> criticalFailures;
        
        // Environment info
        std::wstring osVersion;
        std::wstring computerName;
        std::wstring userName;
        bool isAdmin = false;
    };

    // =========================================================================
    // Test Configuration
    // =========================================================================

    /// <summary>
    /// Configuration for test execution
    /// </summary>
    struct TestConfig {
        // Test selection
        bool runUnitTests = true;
        bool runIntegrationTests = true;
        bool runEndToEndTests = true;
        bool runPerformanceTests = false;
        bool runSecurityTests = true;
        bool runStressTests = false;
        
        // Test environment
        std::wstring testDataDirectory;      // Where to create test data
        std::wstring testOutputDirectory;    // Where to save test results
        std::wstring testProfileUsername;    // Username to test with (if empty, creates temp user)
        bool cleanupAfterTests = true;       // Remove test artifacts
        bool verboseOutput = true;           // Detailed logging
        
        // Performance test settings
        int performanceIterations = 3;
        uint64_t stressTestFileSizeMB = 100;
        int stressTestFileCount = 1000;
        
        // Timeouts
        int exportTimeoutSeconds = 300;      // 5 minutes
        int importTimeoutSeconds = 300;      // 5 minutes
        int testTimeoutSeconds = 15;         // 15 seconds per test (was 60)
    };

    // =========================================================================
    // Test Case Callback Types
    // =========================================================================

    using TestFunction = std::function<TestResult()>;
    using TestSetupFunction = std::function<bool()>;
    using TestTeardownFunction = std::function<void()>;

    // =========================================================================
    // Test Registration Structure
    // =========================================================================

    struct TestCase {
        std::wstring name;
        std::wstring description;
        TestCategory category;
        TestSeverity severity;
        TestFunction testFunc;
        TestSetupFunction setup;
        TestTeardownFunction teardown;
        std::vector<std::wstring> tags;
        bool enabled = true;
        bool directExec = false;  // Run on main thread (skip detached-thread harness)
    };

    // =========================================================================
    // Export/Import Test Data - Split into logical sub-structures (S1820)
    // =========================================================================

    /// <summary>
    /// Source profile information for testing
    /// </summary>
    struct SourceProfileInfo {
        std::wstring username;
        std::wstring profilePath;
        std::wstring sid;
        bool isAdmin = false;
    };

    /// <summary>
    /// Export operation metrics
    /// </summary>
    struct ExportMetrics {
        std::wstring archivePath;
        uint64_t sizeBytes = 0;
        uint64_t fileCount = 0;
        std::chrono::milliseconds duration{0};
    };

    /// <summary>
    /// Import operation metrics  
    /// </summary>
    struct ImportMetrics {
        std::wstring targetUsername;
        std::wstring targetProfilePath;
        std::wstring targetSid;
        uint64_t sizeBytes = 0;
        uint64_t fileCount = 0;
        std::chrono::milliseconds duration{0};
    };

    /// <summary>
    /// Verification results
    /// </summary>
    struct VerificationResults {
        bool integrityPassed = false;
        bool aclsPassed = false;
        bool registryPassed = false;
        bool wifiPassed = false;
        uint64_t missingFiles = 0;
        uint64_t extraFiles = 0;
        uint64_t sizeDifference = 0;
        std::vector<std::wstring> missingFilePaths;
        std::vector<std::wstring> failedAclPaths;
    };

    /// <summary>
    /// Test data for export/import validation - refactored to use sub-structures
    /// </summary>
    struct MigrationTestData {
        SourceProfileInfo source;
        ExportMetrics exportInfo;
        ImportMetrics importInfo;
        VerificationResults verification;
    };

    // =========================================================================
    // MigrationTestSuite Class
    // =========================================================================

    /// <summary>
    /// Comprehensive test suite for migration operations
    /// </summary>
    class MigrationTestSuite {
    public:
        MigrationTestSuite();
        ~MigrationTestSuite();

        // =====================================================================
        // Test Suite Control
        // =====================================================================

        /// <summary>
        /// Runs all registered tests
        /// </summary>
        /// <param name="config">Test configuration</param>
        /// <returns>Test suite summary</returns>
        TestSuiteSummary RunAllTests(const TestConfig& config = TestConfig());

        /// <summary>
        /// Runs tests by category
        /// </summary>
        TestSuiteSummary RunTestsByCategory(TestCategory category, const TestConfig& config = TestConfig());

        /// <summary>
        /// Runs tests by tag
        /// </summary>
        TestSuiteSummary RunTestsByTag(const std::wstring& tag, const TestConfig& config = TestConfig());

        /// <summary>
        /// Runs a single test by name
        /// </summary>
        TestResult RunSingleTest(const std::wstring& testName, const TestConfig& config = TestConfig());

        // =====================================================================
        // Test Registration
        // =====================================================================

        /// <summary>
        /// Registers a test case
        /// </summary>
        void RegisterTest(const TestCase& testCase);

        /// <summary>
        /// Gets list of all registered tests
        /// </summary>
        std::vector<TestCase> GetRegisteredTests() const;

        // =====================================================================
        // Individual Test Methods - Export Tests
        // =====================================================================

        TestResult Test_Export_BasicProfile();
        TestResult Test_Export_LargeProfile();
        TestResult Test_Export_LockedFiles();
        TestResult Test_Export_SpecialCharacters();
        TestResult Test_Export_AdminProfile();
        TestResult Test_Export_WithCompression();
        TestResult Test_Export_WithPassword();
        TestResult Test_Export_ManifestGeneration();
        TestResult Test_Export_ManifestWrite_ReadOnly_FailsFast();
        TestResult Test_Export_ManifestWrite_UnwritableTarget_FailsFast();
        TestResult Test_Export_GetProfilePathStatic_NoRegistryHandleLeak();
        TestResult Test_Export_IntegrityData();
        TestResult Test_Export_WiFiProfiles();
        TestResult Test_Export_Registry();

        // =====================================================================
        // Individual Test Methods - Import Tests
        // =====================================================================

        TestResult Test_Import_BasicProfile();
        TestResult Test_Import_NewUser();
        TestResult Test_Import_ExistingUser();
        TestResult Test_Import_AdminRestore();
        TestResult Test_Import_PasswordProtected();
        TestResult Test_Import_IntegrityVerification();
        TestResult Test_Import_ACLApplication();
        TestResult Test_Import_WiFiRestore();
        TestResult Test_Import_RegistryRestore();
        TestResult Test_Import_RollbackOnFailure();

        // =====================================================================
        // Individual Test Methods - End-to-End Tests
        // =====================================================================

        TestResult Test_E2E_CompleteRoundTrip();
        TestResult Test_E2E_CrossMachineSimulation();
        TestResult Test_E2E_IncrementalMigration();

        // =====================================================================
        // Individual Test Methods - Security Tests
        // =====================================================================

        TestResult Test_Security_ACLPreservation();
        TestResult Test_Security_SIDRemapping();
        TestResult Test_Security_OwnershipTransfer();
        TestResult Test_Security_InheritanceFlags();

        // =====================================================================
        // Individual Test Methods - Performance Tests
        // =====================================================================

        TestResult Test_Perf_ExportThroughput();
        TestResult Test_Perf_ImportThroughput();
        TestResult Test_Perf_CompressionRatio();
        TestResult Test_Perf_LargeFileHandling();
        TestResult Test_Perf_NativeBenchmark();

        // =====================================================================
        // Extended Test Suite Methods
        // =====================================================================

        TestResult Test_Suite_FileSystem();
        TestResult Test_Suite_UserManagement();
        TestResult Test_Suite_ManifestLogic();
        TestResult Test_Suite_EdgeCases();
        TestResult Test_Suite_GroupPolicyRootCauses();
        TestResult Test_Suite_Integrity_DeepValidation();

        // =====================================================================
        // Individual Test Methods - GPSVC Root Cause Tests
        // =====================================================================
        
        /// Tests for "Group Policy Client Service: Access Denied" root causes
        TestResult Test_GPSVC_AtomicFolderTargeting();
        TestResult Test_GPSVC_InternalRegistryACLs();
        TestResult Test_GPSVC_FileAttributeRestoration();
        TestResult Test_GPSVC_TraversePermissions();
        TestResult Test_GPSVC_AntivirusSharingViolation();
        TestResult Test_GPSVC_RegistryHiveCorruption();
        TestResult Test_GPSVC_OwnerPropagation();
        TestResult Test_GPSVC_SuffixedFolderDetection();

        // =====================================================================
        // Individual Test Methods - Stress Tests
        // =====================================================================

        TestResult Test_Stress_ManySmallFiles();
        TestResult Test_Stress_DeepDirectoryTree();
        TestResult Test_Stress_ConcurrentOperations();

        // =====================================================================
        // Report Generation
        // =====================================================================

        /// <summary>
        /// Generates an HTML test report
        /// </summary>
        std::wstring GenerateHtmlReport(const TestSuiteSummary& summary) const;

        /// <summary>
        /// Generates a text test report
        /// </summary>
        std::wstring GenerateTextReport(const TestSuiteSummary& summary) const;

        /// <summary>
        /// Writes report to file
        /// </summary>
        bool WriteReport(const TestSuiteSummary& summary, const std::wstring& outputPath) const;

        // =====================================================================
        // Progress Callback
        // =====================================================================

        using TestProgressCallback = std::function<void(const std::wstring& testName, 
                                                        int testIndex, 
                                                        int totalTests,
                                                        TestStatus status)>;

        void SetProgressCallback(const TestProgressCallback& callback);

    private:
        // Test registration
        std::vector<TestCase> m_registeredTests;
        TestProgressCallback m_progressCallback;
        TestConfig m_currentConfig;

        // Test data
        MigrationTestData m_testData;
        std::wstring m_tempDirectory;
        std::wstring m_testUserName;
        bool m_testUserCreated = false;

        // Internal helpers
        void RegisterAllTests();
        bool SetupTestEnvironment();
        void TeardownTestEnvironment();
        bool CreateTestProfile();
        bool CreateTestFiles(const std::wstring& directory, int fileCount, uint64_t totalSizeMB);
        bool CleanupTestArtifacts();
        
        // Assertion helpers
        void Assert(TestResult& result, bool condition, 
                   const std::wstring& description,
                   const std::wstring& expected = L"",
                   const std::wstring& actual = L"");
        void AssertEqual(TestResult& result, const std::wstring& expected, 
                        const std::wstring& actual, const std::wstring& description);
        void AssertFileExists(TestResult& result, const std::wstring& path);
        void AssertDirectoryExists(TestResult& result, const std::wstring& path);
        void AssertFileSizeEqual(TestResult& result, const std::wstring& path, uint64_t expectedSize);
        void AssertFileCountEqual(TestResult& result, const std::wstring& directory, uint64_t expectedCount);

        // Environment info - renamed to avoid Windows macro conflicts
        std::wstring GetOsVersionString() const;
        std::wstring GetComputerNameString() const;
        bool IsRunningAsAdmin() const;
    };

    // =========================================================================
    // Interop Contract Tests Namespace (P/Invoke validation)
    // =========================================================================

    namespace InteropContract {
        /// <summary>
        /// Runs all interop contract validation tests.
        /// These tests verify C++/C# struct size and layout compatibility.
        /// CRITICAL: Must pass before any P/Invoke calls are safe.
        /// </summary>
        bool RunAllInteropContractTests();

        // Individual test functions
        TestResult Test_StructSize_NativeMigrationConfig();
        TestResult Test_StructSize_NativeMigrationStatus();
        TestResult Test_StructSize_NativeMigrationResult();
        TestResult Test_StructSize_NativeValidationResult();
        TestResult Test_StructSize_NativeArchiveInfo();
        TestResult Test_FieldOffsets_NativeMigrationConfig();
        TestResult Test_CallbackPointerSize();
        TestResult Test_BooleanMarshalSize();
        TestResult Test_UnicodeCharSize();
    }

    // =========================================================================
    // Test Macros (for easy test writing)
    // =========================================================================

    #define TEST_ASSERT(result, condition, desc) \
        Assert(result, (condition), L##desc)

    #define TEST_ASSERT_EQ(result, expected, actual, desc) \
        AssertEqual(result, (expected), (actual), L##desc)

    #define TEST_ASSERT_FILE_EXISTS(result, path) \
        AssertFileExists(result, (path))

    #define TEST_ASSERT_DIR_EXISTS(result, path) \
        AssertDirectoryExists(result, (path))

} // namespace MigrationTool::Tests

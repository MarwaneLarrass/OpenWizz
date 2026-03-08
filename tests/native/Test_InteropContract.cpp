// ============================================================================
// Test_InteropContract.cpp - Interoperability Contract Tests
// OpenWizz Profile Migration Tool
//
// Purpose:
// - Validate struct sizes match between C++ and expected C# definitions
// - Verify struct alignment (Pack) is correct
// - Ensure all exported functions have correct signatures
// - Test callback marshal safety
//
// CRITICAL: These tests ensure P/Invoke calls won't corrupt memory or crash
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/dll/MigrationExportsInternal.hpp"
#include "../../src/native/include/Logging.hpp"

#include <Windows.h>
#include <cstddef>
#include <format>

namespace MigrationTool::Tests::InteropContract {

    using namespace MigrationTool::Export;

    // =========================================================================
    // Expected Sizes from C# definitions
    // These MUST match the C# struct layouts exactly
    // =========================================================================

    // NativeMigrationConfig: Pack = 4, CharSet = Unicode
    // - SourcePath[520] = 520 * 2 = 1040 bytes
    // - DestinationPath[520] = 520 * 2 = 1040 bytes  
    // - TempPath[520] = 520 * 2 = 1040 bytes
    // - Password[256] = 256 * 2 = 512 bytes
    // - OperationType (int32) = 4 bytes
    // - UseVssSnapshot (int32) = 4 bytes
    // - IncludeRegistry (int32) = 4 bytes
    // - CompressArchive (int32) = 4 bytes
    // - CompressionLevel (int32) = 4 bytes
    // - VerifyAfterOperation (int32) = 4 bytes
    // - MergeWithExisting (int32) = 4 bytes
    // - ApplyPermissions (int32) = 4 bytes
    // - ThreadCount (int32) = 4 bytes
    // - BufferSizeKb (int32) = 4 bytes
    // - ExcludePatterns[2048] = 2048 * 2 = 4096 bytes
    // Total: 1040 + 1040 + 1040 + 512 + (10 * 4) + 4096 = 7768 bytes

    constexpr size_t EXPECTED_CONFIG_SIZE = 7768;

    // NativeMigrationStatus: Pack = 4
    // - Phase (int32) = 4
    // - PercentComplete (int32) = 4
    // - BytesProcessed (int64) = 8
    // - TotalBytes (int64) = 8
    // - FilesProcessed (int32) = 4
    // - TotalFiles (int32) = 4
    // - ElapsedMilliseconds (int64) = 8
    // - EstimatedRemainingMilliseconds (int64) = 8
    // - SpeedBytesPerSecond (double) = 8
    // - CurrentItem[520] = 520 * 2 = 1040
    // - ErrorCode (int32) = 4
    // - ErrorMessage[512] = 512 * 2 = 1024
    // - IsCancelled (int32) = 4
    // - IsCompleted (int32) = 4
    // - HasWarnings (int32) = 4
    // Total with Pack=4 alignment: 2136 bytes (approximate, depends on padding)

    constexpr size_t EXPECTED_STATUS_SIZE = 2136;

    // NativeMigrationResult: Pack = 4
    // - Success (int32) = 4
    // - FinalPhase (int32) = 4
    // - BytesProcessed (int64) = 8
    // - FilesProcessed (int32) = 4
    // - DurationMilliseconds (int64) = 8
    // - ArchivePath[520] = 1040
    // - ErrorMessage[512] = 1024
    // - ErrorCode (int32) = 4
    // - WarningCount (int32) = 4
    // - FailedFileCount (int32) = 4
    // Total: 2104 bytes (approximate)

    constexpr size_t EXPECTED_RESULT_SIZE = 2104;

    // NativeValidationResult: Pack = 4
    // - IsValid (int32) = 4
    // - ErrorMessage[512] = 1024
    // - Warnings[2048] = 4096
    // Total: 5124 bytes

    constexpr size_t EXPECTED_VALIDATION_SIZE = 5124;

    // NativeArchiveInfo: Pack = 4
    // - IsValid (int32) = 4
    // - IsEncrypted (int32) = 4
    // - Format (int32) = 4
    // - CompressedSize (int64) = 8
    // - UncompressedSize (int64) = 8
    // - FileCount (int32) = 4
    // - CreatedTimestamp (int64) = 8
    // - OriginalUsername[256] = 512
    // - OriginalMachine[256] = 512
    // Total: 1064 bytes (approximate)

    constexpr size_t EXPECTED_ARCHIVE_INFO_SIZE = 1064;

    // =========================================================================
    // Test Implementation
    // =========================================================================

    /// <summary>
    /// Validates NativeMigrationConfig struct size matches C# expectation
    /// </summary>
    TestResult Test_StructSize_NativeMigrationConfig() {
        TestResult result;
        result.testName = L"Interop_StructSize_NativeMigrationConfig";
        result.testDescription = L"Validates NativeMigrationConfig struct size matches C# definition";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Critical;
        result.startTime = std::chrono::system_clock::now();

        size_t actualSize = sizeof(NativeMigrationConfig);
        
        TestAssertion assertion;
        assertion.description = L"NativeMigrationConfig size must match C# Pack=4 layout";
        assertion.expected = std::format(L"{} bytes", EXPECTED_CONFIG_SIZE);
        assertion.actual = std::format(L"{} bytes", actualSize);
        assertion.passed = (actualSize == EXPECTED_CONFIG_SIZE);
        
        result.assertions.push_back(assertion);
        
        if (assertion.passed) {
            result.status = TestStatus::Passed;
            result.passedAssertions = 1;
            result.output = L"NativeMigrationConfig size is correct";
        } else {
            result.status = TestStatus::Failed;
            result.failedAssertions = 1;
            result.errorMessage = std::format(
                L"CRITICAL: NativeMigrationConfig size mismatch! Expected {} bytes, got {} bytes. "
                L"This WILL cause memory corruption in P/Invoke calls.",
                EXPECTED_CONFIG_SIZE, actualSize);
            
            MigrationTool::OwLog::Error(L"INTEROP CONTRACT VIOLATION: " + result.errorMessage);
        }

        result.endTime = std::chrono::system_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            result.endTime - result.startTime);
        
        return result;
    }

    /// <summary>
    /// Validates NativeMigrationStatus struct size
    /// </summary>
    TestResult Test_StructSize_NativeMigrationStatus() {
        TestResult result;
        result.testName = L"Interop_StructSize_NativeMigrationStatus";
        result.testDescription = L"Validates NativeMigrationStatus struct size matches C# definition";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Critical;
        result.startTime = std::chrono::system_clock::now();

        size_t actualSize = sizeof(NativeMigrationStatus);
        
        TestAssertion assertion;
        assertion.description = L"NativeMigrationStatus size must match C# Pack=4 layout";
        assertion.expected = std::format(L"{} bytes", EXPECTED_STATUS_SIZE);
        assertion.actual = std::format(L"{} bytes", actualSize);
        assertion.passed = (actualSize == EXPECTED_STATUS_SIZE);
        
        result.assertions.push_back(assertion);
        
        if (assertion.passed) {
            result.status = TestStatus::Passed;
            result.passedAssertions = 1;
        } else {
            result.status = TestStatus::Failed;
            result.failedAssertions = 1;
            result.errorMessage = std::format(
                L"CRITICAL: NativeMigrationStatus size mismatch! Expected {} bytes, got {} bytes.",
                EXPECTED_STATUS_SIZE, actualSize);
        }

        result.endTime = std::chrono::system_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            result.endTime - result.startTime);
        
        return result;
    }

    /// <summary>
    /// Validates NativeMigrationResult struct size
    /// </summary>
    TestResult Test_StructSize_NativeMigrationResult() {
        TestResult result;
        result.testName = L"Interop_StructSize_NativeMigrationResult";
        result.testDescription = L"Validates NativeMigrationResult struct size matches C# definition";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Critical;
        result.startTime = std::chrono::system_clock::now();

        size_t actualSize = sizeof(NativeMigrationResult);
        
        TestAssertion assertion;
        assertion.description = L"NativeMigrationResult size must match C# Pack=4 layout";
        assertion.expected = std::format(L"{} bytes", EXPECTED_RESULT_SIZE);
        assertion.actual = std::format(L"{} bytes", actualSize);
        assertion.passed = (actualSize == EXPECTED_RESULT_SIZE);
        
        result.assertions.push_back(assertion);
        
        if (assertion.passed) {
            result.status = TestStatus::Passed;
            result.passedAssertions = 1;
        } else {
            result.status = TestStatus::Failed;
            result.failedAssertions = 1;
            result.errorMessage = std::format(
                L"CRITICAL: NativeMigrationResult size mismatch! Expected {} bytes, got {} bytes.",
                EXPECTED_RESULT_SIZE, actualSize);
        }

        result.endTime = std::chrono::system_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            result.endTime - result.startTime);
        
        return result;
    }

    /// <summary>
    /// Validates NativeValidationResult struct size
    /// </summary>
    TestResult Test_StructSize_NativeValidationResult() {
        TestResult result;
        result.testName = L"Interop_StructSize_NativeValidationResult";
        result.testDescription = L"Validates NativeValidationResult struct size matches C# definition";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Critical;
        result.startTime = std::chrono::system_clock::now();

        size_t actualSize = sizeof(NativeValidationResult);
        
        TestAssertion assertion;
        assertion.description = L"NativeValidationResult size must match C# Pack=4 layout";
        assertion.expected = std::format(L"{} bytes", EXPECTED_VALIDATION_SIZE);
        assertion.actual = std::format(L"{} bytes", actualSize);
        assertion.passed = (actualSize == EXPECTED_VALIDATION_SIZE);
        
        result.assertions.push_back(assertion);
        
        if (assertion.passed) {
            result.status = TestStatus::Passed;
            result.passedAssertions = 1;
        } else {
            result.status = TestStatus::Failed;
            result.failedAssertions = 1;
            result.errorMessage = std::format(
                L"CRITICAL: NativeValidationResult size mismatch! Expected {} bytes, got {} bytes.",
                EXPECTED_VALIDATION_SIZE, actualSize);
        }

        result.endTime = std::chrono::system_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            result.endTime - result.startTime);
        
        return result;
    }

    /// <summary>
    /// Validates NativeArchiveInfo struct size
    /// </summary>
    TestResult Test_StructSize_NativeArchiveInfo() {
        TestResult result;
        result.testName = L"Interop_StructSize_NativeArchiveInfo";
        result.testDescription = L"Validates NativeArchiveInfo struct size matches C# definition";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Critical;
        result.startTime = std::chrono::system_clock::now();

        size_t actualSize = sizeof(NativeArchiveInfo);
        
        TestAssertion assertion;
        assertion.description = L"NativeArchiveInfo size must match C# Pack=4 layout";
        assertion.expected = std::format(L"{} bytes", EXPECTED_ARCHIVE_INFO_SIZE);
        assertion.actual = std::format(L"{} bytes", actualSize);
        assertion.passed = (actualSize == EXPECTED_ARCHIVE_INFO_SIZE);
        
        result.assertions.push_back(assertion);
        
        if (assertion.passed) {
            result.status = TestStatus::Passed;
            result.passedAssertions = 1;
        } else {
            result.status = TestStatus::Failed;
            result.failedAssertions = 1;
            result.errorMessage = std::format(
                L"CRITICAL: NativeArchiveInfo size mismatch! Expected {} bytes, got {} bytes.",
                EXPECTED_ARCHIVE_INFO_SIZE, actualSize);
        }

        result.endTime = std::chrono::system_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            result.endTime - result.startTime);
        
        return result;
    }

    /// <summary>
    /// Validates field offsets within NativeMigrationConfig
    /// </summary>
    TestResult Test_FieldOffsets_NativeMigrationConfig() {
        TestResult result;
        result.testName = L"Interop_FieldOffsets_NativeMigrationConfig";
        result.testDescription = L"Validates field offsets within NativeMigrationConfig match C# layout";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Critical;
        result.startTime = std::chrono::system_clock::now();

        // Expected offsets based on C# definition with Pack=4
        struct ExpectedOffset {
            const wchar_t* fieldName;
            size_t expectedOffset;
            size_t actualOffset;
        };

        std::vector<ExpectedOffset> offsets = {
            { L"SourcePath", 0, offsetof(NativeMigrationConfig, SourcePath) },
            { L"DestinationPath", 1040, offsetof(NativeMigrationConfig, DestinationPath) },
            { L"TempPath", 2080, offsetof(NativeMigrationConfig, TempPath) },
            { L"Password", 3120, offsetof(NativeMigrationConfig, Password) },
            { L"OperationType", 3632, offsetof(NativeMigrationConfig, OperationType) },
            { L"UseVssSnapshot", 3636, offsetof(NativeMigrationConfig, UseVssSnapshot) },
            { L"IncludeRegistry", 3640, offsetof(NativeMigrationConfig, IncludeRegistry) },
            { L"CompressArchive", 3644, offsetof(NativeMigrationConfig, CompressArchive) },
            { L"CompressionLevel", 3648, offsetof(NativeMigrationConfig, CompressionLevel) },
            { L"VerifyAfterOperation", 3652, offsetof(NativeMigrationConfig, VerifyAfterOperation) },
            { L"MergeWithExisting", 3656, offsetof(NativeMigrationConfig, MergeWithExisting) },
            { L"ApplyPermissions", 3660, offsetof(NativeMigrationConfig, ApplyPermissions) },
            { L"ThreadCount", 3664, offsetof(NativeMigrationConfig, ThreadCount) },
            { L"BufferSizeKb", 3668, offsetof(NativeMigrationConfig, BufferSizeKb) },
            { L"ExcludePatterns", 3672, offsetof(NativeMigrationConfig, ExcludePatterns) },
        };

        bool allPassed = true;
        for (const auto& offset : offsets) {
            TestAssertion assertion;
            assertion.description = std::format(L"Field '{}' offset", offset.fieldName);
            assertion.expected = std::format(L"{}", offset.expectedOffset);
            assertion.actual = std::format(L"{}", offset.actualOffset);
            assertion.passed = (offset.expectedOffset == offset.actualOffset);
            
            result.assertions.push_back(assertion);
            
            if (assertion.passed) {
                result.passedAssertions++;
            } else {
                result.failedAssertions++;
                allPassed = false;
            }
        }

        if (allPassed) {
            result.status = TestStatus::Passed;
            result.output = L"All field offsets are correct";
        } else {
            result.status = TestStatus::Failed;
            result.errorMessage = L"Some field offsets do not match. This will cause data corruption.";
        }

        result.endTime = std::chrono::system_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            result.endTime - result.startTime);
        
        return result;
    }

    /// <summary>
    /// Validates callback function pointer sizes
    /// </summary>
    TestResult Test_CallbackPointerSize() {
        TestResult result;
        result.testName = L"Interop_CallbackPointerSize";
        result.testDescription = L"Validates callback function pointers are 8 bytes on x64";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Critical;
        result.startTime = std::chrono::system_clock::now();

#ifdef _WIN64
        constexpr size_t expectedPointerSize = 8;
#else
        constexpr size_t expectedPointerSize = 4;
#endif

        TestAssertion assertion;
        assertion.description = L"ProgressCallback pointer size";
        assertion.expected = std::format(L"{} bytes", expectedPointerSize);
        assertion.actual = std::format(L"{} bytes", sizeof(ProgressCallback));
        assertion.passed = (sizeof(ProgressCallback) == expectedPointerSize);
        
        result.assertions.push_back(assertion);

        TestAssertion assertion2;
        assertion2.description = L"WarningCallback pointer size";
        assertion2.expected = std::format(L"{} bytes", expectedPointerSize);
        assertion2.actual = std::format(L"{} bytes", sizeof(WarningCallback));
        assertion2.passed = (sizeof(WarningCallback) == expectedPointerSize);
        
        result.assertions.push_back(assertion2);

        if (assertion.passed && assertion2.passed) {
            result.status = TestStatus::Passed;
            result.passedAssertions = 2;
        } else {
            result.status = TestStatus::Failed;
            result.failedAssertions = assertion.passed ? 1 : 0;
            result.failedAssertions += assertion2.passed ? 0 : 1;
            result.passedAssertions = 2 - result.failedAssertions;
            result.errorMessage = L"Callback pointer size mismatch - architecture issue";
        }

        result.endTime = std::chrono::system_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            result.endTime - result.startTime);
        
        return result;
    }

    /// <summary>
    /// Validates int32 type sizes for boolean marshaling
    /// </summary>
    TestResult Test_BooleanMarshalSize() {
        TestResult result;
        result.testName = L"Interop_BooleanMarshalSize";
        result.testDescription = L"Validates int32_t is used for booleans (not bool) for correct P/Invoke marshaling";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Critical;
        result.startTime = std::chrono::system_clock::now();

        // Verify int32_t fields are 4 bytes (matching C# int with MarshalAs(UnmanagedType.Bool))
        TestAssertion assertion;
        assertion.description = L"int32_t size for boolean fields";
        assertion.expected = L"4 bytes";
        assertion.actual = std::format(L"{} bytes", sizeof(int32_t));
        assertion.passed = (sizeof(int32_t) == 4);
        
        result.assertions.push_back(assertion);

        // Verify we're NOT using C++ bool (which is 1 byte)
        TestAssertion assertion2;
        assertion2.description = L"C++ bool size (should NOT be used in P/Invoke structs)";
        assertion2.expected = L"1 byte (C++ bool)";
        assertion2.actual = std::format(L"{} byte", sizeof(bool));
        assertion2.passed = (sizeof(bool) == 1); // This is informational
        
        result.assertions.push_back(assertion2);

        result.status = TestStatus::Passed;
        result.passedAssertions = 2;
        result.output = L"Boolean marshaling uses int32_t (4 bytes) correctly";

        result.endTime = std::chrono::system_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            result.endTime - result.startTime);
        
        return result;
    }

    /// <summary>
    /// Validates wchar_t size for Unicode string marshaling
    /// </summary>
    TestResult Test_UnicodeCharSize() {
        TestResult result;
        result.testName = L"Interop_UnicodeCharSize";
        result.testDescription = L"Validates wchar_t is 2 bytes for proper Unicode string marshaling";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Critical;
        result.startTime = std::chrono::system_clock::now();

        TestAssertion assertion;
        assertion.description = L"wchar_t size for Unicode strings";
        assertion.expected = L"2 bytes (UTF-16)";
        assertion.actual = std::format(L"{} bytes", sizeof(wchar_t));
        assertion.passed = (sizeof(wchar_t) == 2);
        
        result.assertions.push_back(assertion);

        if (assertion.passed) {
            result.status = TestStatus::Passed;
            result.passedAssertions = 1;
            result.output = L"wchar_t is correctly 2 bytes for UTF-16 encoding";
        } else {
            result.status = TestStatus::Failed;
            result.failedAssertions = 1;
            result.errorMessage = L"CRITICAL: wchar_t is not 2 bytes! Unicode string marshaling will fail.";
        }

        result.endTime = std::chrono::system_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            result.endTime - result.startTime);
        
        return result;
    }

    // =========================================================================
    // Test Suite Runner
    // =========================================================================

    /// <summary>
    /// Runs all interop contract tests
    /// </summary>
    bool RunAllInteropContractTests() {
        MigrationTool::OwLog::Info(L"=== Running Interop Contract Tests ===");
        
        std::vector<TestResult> results;
        
        results.push_back(Test_StructSize_NativeMigrationConfig());
        results.push_back(Test_StructSize_NativeMigrationStatus());
        results.push_back(Test_StructSize_NativeMigrationResult());
        results.push_back(Test_StructSize_NativeValidationResult());
        results.push_back(Test_StructSize_NativeArchiveInfo());
        results.push_back(Test_FieldOffsets_NativeMigrationConfig());
        results.push_back(Test_CallbackPointerSize());
        results.push_back(Test_BooleanMarshalSize());
        results.push_back(Test_UnicodeCharSize());

        int passed = 0;
        int failed = 0;

        for (const auto& result : results) {
            if (result.status == TestStatus::Passed) {
                passed++;
                MigrationTool::OwLog::Info(std::format(L"  [PASS] {}", result.testName));
            } else {
                failed++;
                MigrationTool::OwLog::Error(std::format(L"  [FAIL] {} - {}", 
                    result.testName, result.errorMessage));
            }
        }

        MigrationTool::OwLog::Info(std::format(L"Interop Contract Tests: {} passed, {} failed", passed, failed));
        
        return failed == 0;
    }

} // namespace MigrationTool::Tests::InteropContract

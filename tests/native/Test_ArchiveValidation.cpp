// ============================================================================
// Test_ArchiveValidation.cpp - Archive Validation & Verification Tests
// OpenWizz Profile Migration Tool
//
// Tests (all dry-safe - read-only or temp-file based):
// - DetectArchiveFormat: extension-based format detection (no disk I/O)
// - ValidateArchiveIntegrity: non-existent path returns false gracefully
// - ValidateArchiveIntegrity: directory path returns true
// - ArchiveVerifyResult: HasErrors() / ErrorCount() logic (in-memory)
// - ArchiveVerifyResult: default values after construction
// - FileVerifyResult: default status is OK
// - ValidateZipArchive / Validate7zArchive on temp files with correct magic
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/ArchiveValidation.hpp"
#include "../../src/native/include/ArchiveVerification.hpp"
#include "../../src/native/include/Logging.hpp"

#include <Windows.h>
#include <filesystem>
#include <fstream>
#include <vector>
#include <chrono>
#include <array>

namespace fs = std::filesystem;

namespace MigrationTool::Tests {

    // =========================================================================
    // Dry-safe temp dir helper
    // =========================================================================

    static std::wstring MakeTempDir(const wchar_t* suffix) {
        std::wstring dir = L"C:\\Windows\\Temp\\OW_AVTest_";
        dir += suffix;
        dir += L"_";
        dir += std::to_wstring(GetTickCount64());
        fs::create_directories(dir);
        return dir;
    }

    static void RemoveTempDir(const std::wstring& dir) {
        std::error_code ec;
        fs::remove_all(dir, ec);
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
    // Test: DetectArchiveFormat - .wizz.zst → WizzSecure
    // =========================================================================

    TestResult Test_ArchiveValidation_DetectFormat_WizzZst() {
        TestResult result;
        result.testName        = L"ArchiveValidation_DetectFormat_WizzZst";
        result.testDescription = L"DetectArchiveFormat returns WizzSecure for .wizz.zst extension";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Critical;
        result.startTime       = std::chrono::system_clock::now();

        // Pure string-based detection - no file needed
        auto fmt = DetectArchiveFormat(L"C:\\Temp\\profile_export.wizz.zst");

        TestAssertion a;
        a.description = L"'.wizz.zst' should detect as WizzSecure";
        a.expected    = L"WizzSecure(1)";
        a.actual      = std::to_wstring(static_cast<int>(fmt));
        a.passed      = (fmt == OwCompressionFormat::WizzSecure);
        result.assertions.push_back(a);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: DetectArchiveFormat - .zst → WizzSecure
    // =========================================================================

    TestResult Test_ArchiveValidation_DetectFormat_Zst() {
        TestResult result;
        result.testName        = L"ArchiveValidation_DetectFormat_Zst";
        result.testDescription = L"DetectArchiveFormat returns WizzSecure for plain .zst extension";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        auto fmt = DetectArchiveFormat(L"D:\\backups\\export.zst");

        TestAssertion a;
        a.description = L"'.zst' should detect as WizzSecure";
        a.expected    = L"WizzSecure(1)";
        a.actual      = std::to_wstring(static_cast<int>(fmt));
        a.passed      = (fmt == OwCompressionFormat::WizzSecure);
        result.assertions.push_back(a);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: DetectArchiveFormat - unknown extension → WizzFolder
    // =========================================================================

    TestResult Test_ArchiveValidation_DetectFormat_UnknownFallback() {
        TestResult result;
        result.testName        = L"ArchiveValidation_DetectFormat_UnknownFallback";
        result.testDescription = L"DetectArchiveFormat defaults to WizzFolder for unknown extensions";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        // .zip and .7z are legacy formats - should fall back to WizzFolder
        auto fmtZip = DetectArchiveFormat(L"backup.zip");
        auto fmtSz  = DetectArchiveFormat(L"backup.7z");
        auto fmtBin = DetectArchiveFormat(L"profile.bin");

        TestAssertion a1;
        a1.description = L".zip should fallback to WizzFolder";
        a1.expected = L"WizzFolder(0)"; a1.actual = std::to_wstring(static_cast<int>(fmtZip));
        a1.passed = (fmtZip == OwCompressionFormat::WizzFolder);
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L".7z should fallback to WizzFolder";
        a2.expected = L"WizzFolder(0)"; a2.actual = std::to_wstring(static_cast<int>(fmtSz));
        a2.passed = (fmtSz == OwCompressionFormat::WizzFolder);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L".bin should fallback to WizzFolder";
        a3.expected = L"WizzFolder(0)"; a3.actual = std::to_wstring(static_cast<int>(fmtBin));
        a3.passed = (fmtBin == OwCompressionFormat::WizzFolder);
        result.assertions.push_back(a3);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: ValidateArchiveIntegrity - non-existent path returns false
    // =========================================================================

    TestResult Test_ArchiveValidation_Integrity_NonExistent() {
        TestResult result;
        result.testName        = L"ArchiveValidation_Integrity_NonExistent";
        result.testDescription = L"ValidateArchiveIntegrity returns false for non-existent path";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Critical;
        result.startTime       = std::chrono::system_clock::now();

        std::wstring errorMessage;
        bool valid = ValidateArchiveIntegrity(
            L"C:\\DoesNotExist\\no_archive_here.wizz.zst",
            OwCompressionFormat::WizzSecure,
            errorMessage);

        TestAssertion a1;
        a1.description = L"Non-existent archive should fail validation";
        a1.expected = L"false"; a1.actual = valid ? L"true" : L"false";
        a1.passed = !valid;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"Error message should be non-empty";
        a2.expected = L"non-empty"; a2.actual = errorMessage.empty() ? L"empty" : errorMessage;
        a2.passed = !errorMessage.empty();
        result.assertions.push_back(a2);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: ValidateArchiveIntegrity - temp directory returns true
    // =========================================================================

    TestResult Test_ArchiveValidation_Integrity_Directory() {
        TestResult result;
        result.testName        = L"ArchiveValidation_Integrity_Directory";
        result.testDescription = L"ValidateArchiveIntegrity returns true for a real directory (.wizz folder)";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Critical;
        result.startTime       = std::chrono::system_clock::now();

        std::wstring tempDir = MakeTempDir(L"IntegDir");

        std::wstring errorMessage;
        bool valid = ValidateArchiveIntegrity(
            tempDir,
            OwCompressionFormat::WizzFolder,
            errorMessage);

        TestAssertion a;
        a.description = L"Existing directory should pass validation";
        a.expected = L"true"; a.actual = valid ? L"true" : L"false";
        a.passed = valid;
        result.assertions.push_back(a);

        RemoveTempDir(tempDir);
        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: ArchiveVerifyResult - HasErrors() / ErrorCount() logic
    // =========================================================================

    TestResult Test_ArchiveVerifier_HasErrors_Logic() {
        TestResult result;
        result.testName        = L"ArchiveVerifier_HasErrors_Logic";
        result.testDescription = L"ArchiveVerifyResult::HasErrors() and ErrorCount() logic verification";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        // Clean result - no errors
        ArchiveVerifyResult clean{};
        clean.success = true;

        TestAssertion a1;
        a1.description = L"Clean result should have no errors";
        a1.expected = L"false"; a1.actual = clean.HasErrors() ? L"true" : L"false";
        a1.passed = !clean.HasErrors();
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"Clean result ErrorCount should be 0";
        a2.expected = L"0"; a2.actual = std::to_wstring(clean.ErrorCount());
        a2.passed = (clean.ErrorCount() == 0);
        result.assertions.push_back(a2);

        // Result with a missing file
        ArchiveVerifyResult withMissing{};
        withMissing.missing = 2;
        withMissing.corrupted = 0;
        withMissing.checksumMismatch = 0;
        withMissing.sizeMismatch = 1;

        TestAssertion a3;
        a3.description = L"Result with missing/size-mismatch should HasErrors()";
        a3.expected = L"true"; a3.actual = withMissing.HasErrors() ? L"true" : L"false";
        a3.passed = withMissing.HasErrors();
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"ErrorCount should sum missing + corrupted + checksumMismatch + sizeMismatch";
        a4.expected = L"3"; a4.actual = std::to_wstring(withMissing.ErrorCount());
        a4.passed = (withMissing.ErrorCount() == 3);  // 2 missing + 1 size
        result.assertions.push_back(a4);

        // Result with only checksum mismatch
        ArchiveVerifyResult withChecksum{};
        withChecksum.checksumMismatch = 5;

        TestAssertion a5;
        a5.description = L"Checksum mismatch should be counted in ErrorCount";
        a5.expected = L"5"; a5.actual = std::to_wstring(withChecksum.ErrorCount());
        a5.passed = (withChecksum.ErrorCount() == 5);
        result.assertions.push_back(a5);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: ArchiveVerifyResult - default values
    // =========================================================================

    TestResult Test_ArchiveVerifier_DefaultResult() {
        TestResult result;
        result.testName        = L"ArchiveVerifier_DefaultResult";
        result.testDescription = L"ArchiveVerifyResult default-constructs with all counters at zero";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Minor;
        result.startTime       = std::chrono::system_clock::now();

        ArchiveVerifyResult r{};

        TestAssertion a1;
        a1.description = L"success defaults to false";
        a1.expected = L"false"; a1.actual = r.success ? L"true" : L"false";
        a1.passed = !r.success;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"totalFiles defaults to 0";
        a2.expected = L"0"; a2.actual = std::to_wstring(r.totalFiles);
        a2.passed = (r.totalFiles == 0);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"compressionRatio defaults to 0.0";
        a3.expected = L"0.0"; a3.actual = std::to_wstring(r.compressionRatio);
        a3.passed = (r.compressionRatio == 0.0);
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"fileResults list defaults to empty";
        a4.expected = L"empty"; a4.actual = r.fileResults.empty() ? L"empty" : L"non-empty";
        a4.passed = r.fileResults.empty();
        result.assertions.push_back(a4);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: FileVerifyResult - default status is OK
    // =========================================================================

    TestResult Test_ArchiveVerifier_FileVerifyResult_Defaults() {
        TestResult result;
        result.testName        = L"ArchiveVerifier_FileVerifyResult_Defaults";
        result.testDescription = L"FileVerifyResult default status is OK and sizes are zero";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Minor;
        result.startTime       = std::chrono::system_clock::now();

        FileVerifyResult fvr{};

        TestAssertion a1;
        a1.description = L"Default status should be OK";
        a1.expected = L"OK(0)"; a1.actual = std::to_wstring(static_cast<int>(fvr.status));
        a1.passed = (fvr.status == FileVerifyStatus::OK);
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"expectedSize defaults to 0";
        a2.expected = L"0"; a2.actual = std::to_wstring(fvr.expectedSize);
        a2.passed = (fvr.expectedSize == 0);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"actualSize defaults to 0";
        a3.expected = L"0"; a3.actual = std::to_wstring(fvr.actualSize);
        a3.passed = (fvr.actualSize == 0);
        result.assertions.push_back(a3);

        FinalizeResult(result);
        return result;
    }

} // namespace MigrationTool::Tests

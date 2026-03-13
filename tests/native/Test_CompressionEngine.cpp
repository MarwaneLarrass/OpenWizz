// ============================================================================
// Test_CompressionEngine.cpp - CompressionEngine Type & Contract Tests
// OpenWizz Profile Migration Tool
//
// Tests (all dry-safe - no real archive created):
// - CompressionOptions default values
// - ExtractionOptions default values
// - CompressionResult::Success() and ::Failed() factory methods
// - ArchiveEntry default values
// - CompressionProgress default values
// - CompressionLevel / CompressionMethod / ArchiveFormat enum coverage
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include <Windows.h>
#include "../../src/native/include/CompressionEngine.hpp"
#include "../../src/native/include/Logging.hpp"

#include <atomic>
#include <chrono>

namespace MigrationTool::Tests {

    // =========================================================================
    // Helper
    // =========================================================================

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
    // Test: CompressionOptions sane defaults
    // =========================================================================

    TestResult Test_CompressionEngine_DefaultOptions() {
        TestResult result;
        result.testName        = L"CompressionEngine_DefaultOptions";
        result.testDescription = L"CompressionOptions default field values match documented spec";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        CompressionOptions opts{};

        TestAssertion a1;
        a1.description = L"Default level should be Normal";
        a1.expected = L"Normal(5)";
        a1.actual = std::to_wstring(static_cast<int>(opts.level));
        a1.passed = (opts.level == CompressionLevel::Normal);
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"Default method should be LZMA2";
        a2.expected = L"LZMA2(0)";
        a2.actual = std::to_wstring(static_cast<int>(opts.method));
        a2.passed = (opts.method == CompressionMethod::LZMA2);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"Default format should be SevenZip";
        a3.expected = L"SevenZip(0)";
        a3.actual = std::to_wstring(static_cast<int>(opts.format));
        a3.passed = (opts.format == ArchiveFormat::SevenZip);
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"AES-256 should be enabled by default";
        a4.expected = L"true";
        a4.actual = opts.useAES256 ? L"true" : L"false";
        a4.passed = opts.useAES256;
        result.assertions.push_back(a4);

        TestAssertion a5;
        a5.description = L"threadCount should be 0 (auto-detect) by default";
        a5.expected = L"0";
        a5.actual = std::to_wstring(opts.threadCount);
        a5.passed = (opts.threadCount == 0);
        result.assertions.push_back(a5);

        TestAssertion a6;
        a6.description = L"volumeSize should be 0 (no splitting) by default";
        a6.expected = L"0";
        a6.actual = std::to_wstring(opts.volumeSize);
        a6.passed = (opts.volumeSize == 0);
        result.assertions.push_back(a6);

        TestAssertion a7;
        a7.description = L"cancelFlag should be null by default";
        a7.expected = L"null";
        a7.actual = (opts.cancelFlag == nullptr) ? L"null" : L"non-null";
        a7.passed = (opts.cancelFlag == nullptr);
        result.assertions.push_back(a7);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: CompressionResult::Success() factory
    // =========================================================================

    TestResult Test_CompressionEngine_ResultFactory_Success() {
        TestResult result;
        result.testName        = L"CompressionEngine_ResultFactory_Success";
        result.testDescription = L"CompressionResult::Success() fills all fields correctly";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        const uint64_t origSize  = 1024 * 1024;  // 1 MB
        const uint64_t compSize  = 512 * 1024;   // 512 KB
        const uint64_t files     = 42;
        const std::wstring path  = L"C:\\Temp\\archive.7z";

        auto r = CompressionResult::Success(origSize, compSize, files, path);

        TestAssertion a1;
        a1.description = L"success should be true";
        a1.expected = L"true"; a1.actual = r.success ? L"true" : L"false";
        a1.passed = r.success;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"originalSize set correctly";
        a2.expected = std::to_wstring(origSize); a2.actual = std::to_wstring(r.originalSize);
        a2.passed = (r.originalSize == origSize);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"compressedSize set correctly";
        a3.expected = std::to_wstring(compSize); a3.actual = std::to_wstring(r.compressedSize);
        a3.passed = (r.compressedSize == compSize);
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"filesCount set correctly";
        a4.expected = std::to_wstring(files); a4.actual = std::to_wstring(r.filesCount);
        a4.passed = (r.filesCount == files);
        result.assertions.push_back(a4);

        TestAssertion a5;
        a5.description = L"archivePath set correctly";
        a5.expected = path; a5.actual = r.archivePath;
        a5.passed = (r.archivePath == path);
        result.assertions.push_back(a5);

        TestAssertion a6;
        a6.description = L"compressionRatio = compSize / origSize = 0.5";
        double expectedRatio = static_cast<double>(compSize) / origSize;
        a6.expected = std::to_wstring(expectedRatio);
        a6.actual = std::to_wstring(r.compressionRatio);
        a6.passed = (r.compressionRatio > 0.49 && r.compressionRatio < 0.51);
        result.assertions.push_back(a6);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: CompressionResult::Failed() factory
    // =========================================================================

    TestResult Test_CompressionEngine_ResultFactory_Failed() {
        TestResult result;
        result.testName        = L"CompressionEngine_ResultFactory_Failed";
        result.testDescription = L"CompressionResult::Failed() fills errorMessage and sets success=false";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        const std::wstring errMsg = L"Source directory not found";
        auto r = CompressionResult::Failed(errMsg);

        TestAssertion a1;
        a1.description = L"success should be false";
        a1.expected = L"false"; a1.actual = r.success ? L"true" : L"false";
        a1.passed = !r.success;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"errorMessage should match";
        a2.expected = errMsg; a2.actual = r.errorMessage;
        a2.passed = (r.errorMessage == errMsg);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"originalSize should be 0 for a failure";
        a3.expected = L"0"; a3.actual = std::to_wstring(r.originalSize);
        a3.passed = (r.originalSize == 0);
        result.assertions.push_back(a3);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: ArchiveEntry default values
    // =========================================================================

    TestResult Test_CompressionEngine_ArchiveEntry_Defaults() {
        TestResult result;
        result.testName        = L"CompressionEngine_ArchiveEntry_Defaults";
        result.testDescription = L"ArchiveEntry zero-initialises sizes and flags correctly";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Minor;
        result.startTime       = std::chrono::system_clock::now();

        ArchiveEntry entry{};

        TestAssertion a1;
        a1.description = L"compressedSize default 0";
        a1.expected = L"0"; a1.actual = std::to_wstring(entry.compressedSize);
        a1.passed = (entry.compressedSize == 0);
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"uncompressedSize default 0";
        a2.expected = L"0"; a2.actual = std::to_wstring(entry.uncompressedSize);
        a2.passed = (entry.uncompressedSize == 0);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"isDirectory default false";
        a3.expected = L"false"; a3.actual = entry.isDirectory ? L"true" : L"false";
        a3.passed = !entry.isDirectory;
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"isEncrypted default false";
        a4.expected = L"false"; a4.actual = entry.isEncrypted ? L"true" : L"false";
        a4.passed = !entry.isEncrypted;
        result.assertions.push_back(a4);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: CompressionProgress default values
    // =========================================================================

    TestResult Test_CompressionEngine_Progress_Defaults() {
        TestResult result;
        result.testName        = L"CompressionEngine_Progress_Defaults";
        result.testDescription = L"CompressionProgress zero-initialises counters correctly";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Minor;
        result.startTime       = std::chrono::system_clock::now();

        CompressionProgress p{};

        TestAssertion a1;
        a1.description = L"totalBytes default 0";
        a1.expected = L"0"; a1.actual = std::to_wstring(p.totalBytes);
        a1.passed = (p.totalBytes == 0);
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"percentComplete default 0";
        a2.expected = L"0"; a2.actual = std::to_wstring(p.percentComplete);
        a2.passed = (p.percentComplete == 0);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"speedMBps default 0.0";
        a3.expected = L"0.0"; a3.actual = std::to_wstring(p.speedMBps);
        a3.passed = (p.speedMBps == 0.0);
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"compressionRatio default 0.0";
        a4.expected = L"0.0"; a4.actual = std::to_wstring(p.compressionRatio);
        a4.passed = (p.compressionRatio == 0.0);
        result.assertions.push_back(a4);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: CompressionResult::Success() with zero original size
    // =========================================================================

    TestResult Test_CompressionEngine_ResultFactory_ZeroRatio() {
        TestResult result;
        result.testName        = L"CompressionEngine_ResultFactory_ZeroRatio";
        result.testDescription = L"CompressionResult::Success() with origSize=0 does not divide by zero";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Minor;
        result.startTime       = std::chrono::system_clock::now();

        bool crashed = false;
        CompressionResult r;
        try {
            r = CompressionResult::Success(0, 0, 0, L"test.7z");
        } catch (...) {
            crashed = true;
        }

        TestAssertion a1;
        a1.description = L"Should not throw on zero originalSize";
        a1.expected = L"no exception"; a1.actual = crashed ? L"exception" : L"ok";
        a1.passed = !crashed;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"compressionRatio should be 0.0 when origSize=0";
        a2.expected = L"0.0"; a2.actual = std::to_wstring(r.compressionRatio);
        a2.passed = (r.compressionRatio == 0.0);
        result.assertions.push_back(a2);

        FinalizeResult(result);
        return result;
    }

} // namespace MigrationTool::Tests

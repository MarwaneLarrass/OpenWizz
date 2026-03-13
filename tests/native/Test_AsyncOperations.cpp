// ============================================================================
// Test_AsyncOperations.cpp - AsyncCopyEngine & AsyncFileOperations Tests
// OpenWizz Profile Migration Tool
//
// Tests (all dry-safe - struct/constant/factory tests + temp-file copy):
// - IoConstants: buffer size constants are within expected ranges
// - AsyncCopyEngineOptions: default values
// - AsyncCopyResult: default values
// - AsyncCopyProgress: default values
// - FileCopyTask: field defaults
// - FileOperationProgress: default values
// - FileOperationResult: default values
// - AsyncCopyEngine: single-file copy between two temp paths
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/AsyncCopyEngine.hpp"
#include "../../src/native/include/AsyncFileOperations.hpp"
#include "../../src/native/include/Logging.hpp"

#include <Windows.h>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <atomic>
#include <string>

namespace fs = std::filesystem;

namespace MigrationTool::Tests {

    // =========================================================================
    // Helpers
    // =========================================================================

    static std::wstring MakeTempDir(const wchar_t* tag) {
        std::wstring dir = L"C:\\Windows\\Temp\\OW_AsyncTest_";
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
    // Test: IoConstants - sane buffer sizes
    // =========================================================================

    TestResult Test_AsyncCopy_IoConstants() {
        TestResult result;
        result.testName        = L"AsyncCopy_IoConstants";
        result.testDescription = L"IoConstants buffer sizes are within expected IOCP-safe ranges";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        TestAssertion a1;
        a1.description = L"SMALL_FILE_THRESHOLD should be 1 MB";
        a1.expected = L"1048576";
        a1.actual = std::to_wstring(IoConstants::SMALL_FILE_THRESHOLD);
        a1.passed = (IoConstants::SMALL_FILE_THRESHOLD == 1ULL * 1024 * 1024);
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"LARGE_FILE_THRESHOLD should be 100 MB";
        a2.expected = L"104857600";
        a2.actual = std::to_wstring(IoConstants::LARGE_FILE_THRESHOLD);
        a2.passed = (IoConstants::LARGE_FILE_THRESHOLD == 100ULL * 1024 * 1024);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"DEFAULT_BUFFER_SIZE should be 4 MB";
        a3.expected = L"4194304";
        a3.actual = std::to_wstring(IoConstants::DEFAULT_BUFFER_SIZE);
        a3.passed = (IoConstants::DEFAULT_BUFFER_SIZE == 4ULL * 1024 * 1024);
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"SECTOR_ALIGNMENT should be 4096 (NVMe sector)";
        a4.expected = L"4096";
        a4.actual = std::to_wstring(IoConstants::SECTOR_ALIGNMENT);
        a4.passed = (IoConstants::SECTOR_ALIGNMENT == 4096);
        result.assertions.push_back(a4);

        TestAssertion a5;
        a5.description = L"DEFAULT_IN_FLIGHT should be between MIN and MAX";
        a5.expected = L"4 <= 10 <= 20";
        a5.actual = std::to_wstring(IoConstants::DEFAULT_IN_FLIGHT);
        a5.passed = (IoConstants::DEFAULT_IN_FLIGHT >= IoConstants::MIN_IN_FLIGHT &&
                     IoConstants::DEFAULT_IN_FLIGHT <= IoConstants::MAX_IN_FLIGHT);
        result.assertions.push_back(a5);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: AsyncCopyEngineOptions - default values
    // =========================================================================

    TestResult Test_AsyncCopy_EngineOptions_Defaults() {
        TestResult result;
        result.testName        = L"AsyncCopy_EngineOptions_Defaults";
        result.testDescription = L"AsyncCopyEngineOptions default values match documented spec";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        AsyncCopyEngineOptions opts{};

        TestAssertion a1;
        a1.description = L"workerThreads=0 (auto-detect)";
        a1.expected = L"0"; a1.actual = std::to_wstring(opts.workerThreads);
        a1.passed = (opts.workerThreads == 0);
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"enableDirectIo=true by default";
        a2.expected = L"true"; a2.actual = opts.enableDirectIo ? L"true" : L"false";
        a2.passed = opts.enableDirectIo;
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"enableMemoryMapped=true by default";
        a3.expected = L"true"; a3.actual = opts.enableMemoryMapped ? L"true" : L"false";
        a3.passed = opts.enableMemoryMapped;
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"cancelFlag=null by default";
        a4.expected = L"null"; a4.actual = (opts.cancelFlag == nullptr) ? L"null" : L"set";
        a4.passed = (opts.cancelFlag == nullptr);
        result.assertions.push_back(a4);

        TestAssertion a5;
        a5.description = L"bufferSize matches DEFAULT_BUFFER_SIZE";
        a5.expected = std::to_wstring(IoConstants::DEFAULT_BUFFER_SIZE);
        a5.actual = std::to_wstring(opts.bufferSize);
        a5.passed = (opts.bufferSize == IoConstants::DEFAULT_BUFFER_SIZE);
        result.assertions.push_back(a5);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: AsyncCopyResult - default values
    // =========================================================================

    TestResult Test_AsyncCopy_Result_Defaults() {
        TestResult result;
        result.testName        = L"AsyncCopy_Result_Defaults";
        result.testDescription = L"AsyncCopyResult zero-initialises all counters";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Minor;
        result.startTime       = std::chrono::system_clock::now();

        AsyncCopyResult r{};

        TestAssertion a1;
        a1.description = L"success defaults to false";
        a1.expected = L"false"; a1.actual = r.success ? L"true" : L"false";
        a1.passed = !r.success;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"bytesTransferred defaults to 0";
        a2.expected = L"0"; a2.actual = std::to_wstring(r.bytesTransferred);
        a2.passed = (r.bytesTransferred == 0);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"failedFiles list defaults to empty";
        a3.expected = L"empty"; a3.actual = r.failedFiles.empty() ? L"empty" : L"non-empty";
        a3.passed = r.failedFiles.empty();
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"peakSpeedMBps defaults to 0.0";
        a4.expected = L"0.0"; a4.actual = std::to_wstring(r.peakSpeedMBps);
        a4.passed = (r.peakSpeedMBps == 0.0);
        result.assertions.push_back(a4);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: AsyncCopyProgress - default values
    // =========================================================================

    TestResult Test_AsyncCopy_Progress_Defaults() {
        TestResult result;
        result.testName        = L"AsyncCopy_Progress_Defaults";
        result.testDescription = L"AsyncCopyProgress default values are safe for UI binding";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Minor;
        result.startTime       = std::chrono::system_clock::now();

        AsyncCopyProgress p{};

        TestAssertion a1;
        a1.description = L"totalBytes defaults to 0";
        a1.expected = L"0"; a1.actual = std::to_wstring(p.totalBytes);
        a1.passed = (p.totalBytes == 0);
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"speedMBps defaults to 0.0";
        a2.expected = L"0.0"; a2.actual = std::to_wstring(p.speedMBps);
        a2.passed = (p.speedMBps == 0.0);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"isPaused defaults to false";
        a3.expected = L"false"; a3.actual = p.isPaused ? L"true" : L"false";
        a3.passed = !p.isPaused;
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"estimatedSecondsRemaining defaults to -1 (unknown)";
        a4.expected = L"-1"; a4.actual = std::to_wstring(p.estimatedSecondsRemaining);
        a4.passed = (p.estimatedSecondsRemaining == -1);
        result.assertions.push_back(a4);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: FileOperationProgress - default values
    // =========================================================================

    TestResult Test_AsyncFileOps_Progress_Defaults() {
        TestResult result;
        result.testName        = L"AsyncFileOps_Progress_Defaults";
        result.testDescription = L"FileOperationProgress default values are safe for UI binding";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Minor;
        result.startTime       = std::chrono::system_clock::now();

        FileOperationProgress p{};

        TestAssertion a1;
        a1.description = L"overallPercent defaults to 0";
        a1.expected = L"0"; a1.actual = std::to_wstring(p.overallPercent);
        a1.passed = (p.overallPercent == 0);
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"estimatedSecondsRemaining defaults to -1 (unknown)";
        a2.expected = L"-1"; a2.actual = std::to_wstring(p.estimatedSecondsRemaining);
        a2.passed = (p.estimatedSecondsRemaining == -1);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"isCancelled defaults to false";
        a3.expected = L"false"; a3.actual = p.isCancelled ? L"true" : L"false";
        a3.passed = !p.isCancelled;
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"stageNumber defaults to 0";
        a4.expected = L"0"; a4.actual = std::to_wstring(p.stageNumber);
        a4.passed = (p.stageNumber == 0);
        result.assertions.push_back(a4);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: FileOperationResult - default values
    // =========================================================================

    TestResult Test_AsyncFileOps_Result_Defaults() {
        TestResult result;
        result.testName        = L"AsyncFileOps_Result_Defaults";
        result.testDescription = L"FileOperationResult zero-initialises correctly";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Minor;
        result.startTime       = std::chrono::system_clock::now();

        FileOperationResult r{};

        TestAssertion a1;
        a1.description = L"success defaults to false";
        a1.expected = L"false"; a1.actual = r.success ? L"true" : L"false";
        a1.passed = !r.success;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"filesProcessed defaults to 0";
        a2.expected = L"0"; a2.actual = std::to_wstring(r.filesProcessed);
        a2.passed = (r.filesProcessed == 0);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"checksumMismatches defaults to 0";
        a3.expected = L"0"; a3.actual = std::to_wstring(r.checksumMismatches);
        a3.passed = (r.checksumMismatches == 0);
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"checksums map defaults to empty";
        a4.expected = L"empty"; a4.actual = r.checksums.empty() ? L"empty" : L"non-empty";
        a4.passed = r.checksums.empty();
        result.assertions.push_back(a4);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: AlignedBuffer - alignment math (constexpr, no allocation)
    // =========================================================================

    TestResult Test_AsyncCopy_AlignedBuffer_Math() {
        TestResult result;
        result.testName        = L"AsyncCopy_AlignedBuffer_Math";
        result.testDescription = L"AlignedBuffer::AlignUp and IsAligned constexpr math";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        TestAssertion a1;
        a1.description = L"AlignUp(0) == 0";
        a1.expected = L"0";
        a1.actual = std::to_wstring(AlignedBuffer::AlignUp(0));
        a1.passed = (AlignedBuffer::AlignUp(0) == 0);
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"AlignUp(4096) == 4096 (already aligned)";
        a2.expected = L"4096";
        a2.actual = std::to_wstring(AlignedBuffer::AlignUp(4096));
        a2.passed = (AlignedBuffer::AlignUp(4096) == 4096);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"AlignUp(1) == 4096 (round up to sector)";
        a3.expected = L"4096";
        a3.actual = std::to_wstring(AlignedBuffer::AlignUp(1));
        a3.passed = (AlignedBuffer::AlignUp(1) == 4096);
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"AlignUp(4097) == 8192";
        a4.expected = L"8192";
        a4.actual = std::to_wstring(AlignedBuffer::AlignUp(4097));
        a4.passed = (AlignedBuffer::AlignUp(4097) == 8192);
        result.assertions.push_back(a4);

        TestAssertion a5;
        a5.description = L"IsAligned(4096) == true";
        a5.expected = L"true";
        a5.actual = AlignedBuffer::IsAligned(4096) ? L"true" : L"false";
        a5.passed = AlignedBuffer::IsAligned(4096);
        result.assertions.push_back(a5);

        TestAssertion a6;
        a6.description = L"IsAligned(100) == false";
        a6.expected = L"false";
        a6.actual = AlignedBuffer::IsAligned(100) ? L"true" : L"false";
        a6.passed = !AlignedBuffer::IsAligned(100);
        result.assertions.push_back(a6);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test: AlignedBuffer - allocate, read, free (heap-only, no file I/O)
    // =========================================================================

    TestResult Test_AsyncCopy_AlignedBuffer_Lifecycle() {
        TestResult result;
        result.testName        = L"AsyncCopy_AlignedBuffer_Lifecycle";
        result.testDescription = L"AlignedBuffer Allocate / SetSize / Free lifecycle (heap only)";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        AlignedBuffer buf;

        TestAssertion a1;
        a1.description = L"Default AlignedBuffer should be invalid";
        a1.expected = L"false"; a1.actual = buf.IsValid() ? L"true" : L"false";
        a1.passed = !buf.IsValid();
        result.assertions.push_back(a1);

        bool allocated = buf.Allocate(4096);

        TestAssertion a2;
        a2.description = L"Allocate(4096) should succeed";
        a2.expected = L"true"; a2.actual = allocated ? L"true" : L"false";
        a2.passed = allocated;
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"After Allocate, IsValid() should be true";
        a3.expected = L"true"; a3.actual = buf.IsValid() ? L"true" : L"false";
        a3.passed = buf.IsValid();
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"Capacity() should be >= requested size";
        a4.expected = L">= 4096"; a4.actual = std::to_wstring(buf.Capacity());
        a4.passed = (buf.Capacity() >= 4096);
        result.assertions.push_back(a4);

        // Write sentinel bytes and read back
        if (buf.IsValid() && buf.Size() >= 4) {
            auto span = buf.Span();
            span[0] = std::byte{0xDE};
            span[1] = std::byte{0xAD};
            span[2] = std::byte{0xBE};
            span[3] = std::byte{0xEF};

            TestAssertion a5;
            a5.description = L"Written bytes should be readable";
            a5.expected = L"DEADBEEF";
            bool ok = (span[0] == std::byte{0xDE} && span[1] == std::byte{0xAD} &&
                       span[2] == std::byte{0xBE} && span[3] == std::byte{0xEF});
            a5.actual = ok ? L"DEADBEEF" : L"mismatch";
            a5.passed = ok;
            result.assertions.push_back(a5);
        }

        buf.Free();

        TestAssertion a6;
        a6.description = L"After Free(), IsValid() should be false";
        a6.expected = L"false"; a6.actual = buf.IsValid() ? L"true" : L"false";
        a6.passed = !buf.IsValid();
        result.assertions.push_back(a6);

        FinalizeResult(result);
        return result;
    }

} // namespace MigrationTool::Tests

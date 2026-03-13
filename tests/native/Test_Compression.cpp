// ============================================================================
// Test_Compression.cpp - Zstd Compression Unit Tests
// OpenWizz Profile Migration Tool
//
// Tests:
// - Single-shot compress / decompress round-trip
// - Streaming compress / decompress round-trip
// - Context pool acquire / release
// - Block-based parallel compression    [Test_Zstd_BlockParallelCompression]
// - Edge cases (empty input, huge block size) [Test_Zstd_EmptyInput, Test_Zstd_HugeBlockSize]
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/ZstdStream.hpp"
#include "../../src/native/include/Logging.hpp"

#include <Windows.h>
#include <cstring>
#include <numeric>
#include <random>
#include <vector>

// Functions require external linkage for test registration

namespace MigrationTool::Tests {

    // ========================================================================
    // Helpers
    // ========================================================================

    static std::vector<std::byte> MakeRandomData(size_t size, unsigned seed = 42) {
        std::mt19937 rng(seed);
        std::uniform_int_distribution<int> dist(0, 255);
        std::vector<std::byte> data(size);
        for (auto& b : data) b = static_cast<std::byte>(dist(rng));
        return data;
    }

    static std::vector<std::byte> MakeCompressibleData(size_t size) {
        std::vector<std::byte> data(size);
        for (size_t i = 0; i < size; ++i) {
            data[i] = static_cast<std::byte>('A' + (i % 26));
        }
        return data;
    }

    // ========================================================================
    // Test: Single-shot round-trip
    // ========================================================================

    TestResult Test_Zstd_SingleShotRoundTrip() {
        TestResult result;
        result.testName = L"Zstd_SingleShotRoundTrip";
        result.testDescription = L"Compress and decompress a buffer in one call";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Critical;
        result.startTime = std::chrono::system_clock::now();

        auto original = MakeCompressibleData(256 * 1024); // 256 KB
        auto compressed = ZstdStream::Compress(
            std::span<const std::byte>(original), ZstdCompressionLevel::Default);

        TestAssertion a1;
        a1.description = L"Compressed buffer should be valid";
        a1.expected = L"non-null, smaller than original";
        a1.actual = compressed.IsValid()
            ? L"valid, size=" + std::to_wstring(compressed.Size())
            : L"invalid";
        a1.passed = compressed.IsValid() && compressed.Size() < original.size();
        result.assertions.push_back(a1);

        auto decompressed = ZstdStream::Decompress(compressed.Span());

        TestAssertion a2;
        a2.description = L"Decompressed size should match original";
        a2.expected = std::to_wstring(original.size());
        a2.actual = std::to_wstring(decompressed.Size());
        a2.passed = decompressed.Size() == original.size();
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"Decompressed content should match original";
        a3.expected = L"byte-for-byte equal";
        bool equal = std::memcmp(original.data(), decompressed.Data(), original.size()) == 0;
        a3.actual = equal ? L"equal" : L"mismatch";
        a3.passed = equal;
        result.assertions.push_back(a3);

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
    // Test: Streaming round-trip
    // ========================================================================

    TestResult Test_Zstd_StreamingRoundTrip() {
        TestResult result;
        result.testName = L"Zstd_StreamingRoundTrip";
        result.testDescription = L"Streaming compress/decompress in chunks";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Critical;
        result.startTime = std::chrono::system_clock::now();

        auto original = MakeCompressibleData(512 * 1024);
        constexpr size_t chunkSize = 64 * 1024;

        ZstdStream stream;

        // --- Compress ---
        bool beginOk = stream.BeginCompress(ZstdCompressionLevel::Fast);

        TestAssertion a1;
        a1.description = L"BeginCompress should succeed";
        a1.expected = L"true";
        a1.actual = beginOk ? L"true" : L"false";
        a1.passed = beginOk;
        result.assertions.push_back(a1);

        std::vector<std::byte> compressedBuf(ZstdStream::GetMaxCompressedSize(original.size()));
        size_t compressedTotal = 0;

        for (size_t offset = 0; offset < original.size(); offset += chunkSize) {
            size_t remaining = original.size() - offset;
            size_t thisChunk = (std::min)(remaining, chunkSize);
            bool isLast = (offset + thisChunk >= original.size());

            auto inSpan = std::span<const std::byte>(original.data() + offset, thisChunk);
            auto outSpan = std::span<std::byte>(compressedBuf.data() + compressedTotal,
                compressedBuf.size() - compressedTotal);

            size_t written = stream.CompressChunk(inSpan, outSpan, isLast);
            compressedTotal += written;
        }

        size_t flushed = stream.EndCompress(
            std::span<std::byte>(compressedBuf.data() + compressedTotal,
                compressedBuf.size() - compressedTotal));
        compressedTotal += flushed;

        TestAssertion a2;
        a2.description = L"Compressed stream should be smaller";
        a2.expected = L"< " + std::to_wstring(original.size());
        a2.actual = std::to_wstring(compressedTotal);
        a2.passed = compressedTotal > 0 && compressedTotal < original.size();
        result.assertions.push_back(a2);

        // --- Decompress ---
        bool beginDecOk = stream.BeginDecompress();

        std::vector<std::byte> decompressed(original.size() + chunkSize);
        size_t decompressedTotal = 0;

        for (size_t offset = 0; offset < compressedTotal; offset += chunkSize) {
            size_t thisChunk = (std::min)(compressedTotal - offset, chunkSize);
            auto inSpan = std::span<const std::byte>(compressedBuf.data() + offset, thisChunk);
            auto outSpan = std::span<std::byte>(decompressed.data() + decompressedTotal,
                decompressed.size() - decompressedTotal);

            size_t produced = stream.DecompressChunk(inSpan, outSpan);
            decompressedTotal += produced;
        }
        stream.EndDecompress();

        TestAssertion a3;
        a3.description = L"Decompressed size matches original";
        a3.expected = std::to_wstring(original.size());
        a3.actual = std::to_wstring(decompressedTotal);
        a3.passed = decompressedTotal == original.size();
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"Decompressed content byte-equal";
        bool eq = std::memcmp(original.data(), decompressed.data(), original.size()) == 0;
        a4.actual = eq ? L"equal" : L"mismatch";
        a4.expected = L"equal";
        a4.passed = eq;
        result.assertions.push_back(a4);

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
    // Test: Context pool
    // ========================================================================

    TestResult Test_Zstd_ContextPoolReuseIsValid() {
        TestResult result;
        result.testName = L"Zstd_ContextPoolReuse";
        result.testDescription = L"Acquire/release contexts and verify reuse";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Major;
        result.startTime = std::chrono::system_clock::now();

        auto& pool = ZstdContextPool::Instance();

        auto* c1 = pool.AcquireCompressor();
        auto* d1 = pool.AcquireDecompressor();

        TestAssertion a1;
        a1.description = L"First compressor should be valid";
        a1.expected = L"non-null";
        a1.actual = c1 ? L"valid" : L"null";
        a1.passed = c1 != nullptr;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"First decompressor should be valid";
        a2.expected = L"non-null";
        a2.actual = d1 ? L"valid" : L"null";
        a2.passed = d1 != nullptr;
        result.assertions.push_back(a2);

        // Return and re-acquire - should get same pointer (pooled)
        pool.ReleaseCompressor(c1);
        pool.ReleaseDecompressor(d1);

        auto* c2 = pool.AcquireCompressor();
        auto* d2 = pool.AcquireDecompressor();

        TestAssertion a3;
        a3.description = L"Re-acquired compressor should be pooled instance";
        a3.expected = L"same pointer";
        a3.actual = (c2 == c1) ? L"same" : L"different";
        a3.passed = c2 == c1;
        result.assertions.push_back(a3);

        pool.ReleaseCompressor(c2);
        pool.ReleaseDecompressor(d2);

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
    // Test: Empty input
    // ========================================================================

    TestResult Test_Zstd_EmptyInput() {
        TestResult result;
        result.testName = L"Zstd_EmptyInput";
        result.testDescription = L"Compress/decompress empty buffer without crash";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Minor;
        result.startTime = std::chrono::system_clock::now();

        bool crashed = false;
        try {
            std::vector<std::byte> empty;
            auto compressed = ZstdStream::Compress(
                std::span<const std::byte>(empty), ZstdCompressionLevel::Default);
            // Empty input may produce a valid empty frame or null buffer - both acceptable
        }
        catch (...) {
            crashed = true;
        }

        TestAssertion a1;
        a1.description = L"Empty compress should not crash";
        a1.expected = L"no exception";
        a1.actual = crashed ? L"crashed" : L"ok";
        a1.passed = !crashed;
        result.assertions.push_back(a1);

        result.passedAssertions = a1.passed ? 1 : 0;
        result.failedAssertions = a1.passed ? 0 : 1;
        result.status = a1.passed ? TestStatus::Passed : TestStatus::Failed;
        result.endTime = std::chrono::system_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            result.endTime - result.startTime);
        return result;
    }

    // ========================================================================
    // Test: Block-based parallel compression
    // ========================================================================

    TestResult Test_Zstd_BlockParallelCompression() {
        TestResult result;
        result.testName = L"Zstd_BlockParallelCompression";
        result.testDescription = L"Parallel block compress with CompressBlocks() - 8 MB, 1 MB blocks";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Major;
        result.startTime = std::chrono::system_clock::now();

        auto original = MakeCompressibleData(8 * 1024 * 1024); // 8 MB

        ZstdStream stream;
        ZstdStreamOptions opts;
        opts.level      = ZstdCompressionLevel::Fast;
        opts.blockSize  = 1 * 1024 * 1024; // 1 MB → expect ~8 blocks
        opts.threadCount = 2;
        opts.enableChecksum = true;

        std::vector<CompressedBlock> blocks;
        bool crashed = false;
        try {
            blocks = stream.CompressBlocks(
                std::span<const std::byte>(original), opts);
        } catch (...) {
            crashed = true;
        }

        TestAssertion a1;
        a1.description = L"CompressBlocks should not throw";
        a1.expected = L"no exception";
        a1.actual = crashed ? L"exception thrown" : L"ok";
        a1.passed = !crashed;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"Should produce at least one block";
        a2.expected = L">= 1";
        a2.actual = std::to_wstring(blocks.size());
        a2.passed = !blocks.empty();
        result.assertions.push_back(a2);

        size_t compressedTotal = 0;
        for (const auto& b : blocks) compressedTotal += b.compressedSize;

        TestAssertion a3;
        a3.description = L"Total compressed size should be smaller than original (compressible data)";
        a3.expected = L"< " + std::to_wstring(original.size());
        a3.actual = std::to_wstring(compressedTotal);
        a3.passed = compressedTotal > 0 && compressedTotal < original.size();
        result.assertions.push_back(a3);

        bool indicesOk = true;
        for (size_t i = 0; i < blocks.size(); ++i) {
            if (blocks[i].blockIndex != i) { indicesOk = false; break; }
        }

        TestAssertion a4;
        a4.description = L"Block indices must be sequential starting from 0";
        a4.expected = L"sequential";
        a4.actual = indicesOk ? L"ok" : L"out-of-order";
        a4.passed = indicesOk;
        result.assertions.push_back(a4);

        result.passedAssertions = 0; result.failedAssertions = 0;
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
    // Test: Huge block size (block > input)
    // ========================================================================

    TestResult Test_Zstd_HugeBlockSize() {
        TestResult result;
        result.testName = L"Zstd_HugeBlockSize";
        result.testDescription = L"Block size larger than input should produce exactly one block";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Minor;
        result.startTime = std::chrono::system_clock::now();

        auto original = MakeCompressibleData(64 * 1024); // 64 KB input

        ZstdStream stream;
        ZstdStreamOptions opts;
        opts.level     = ZstdCompressionLevel::Default;
        opts.blockSize = 4 * 1024 * 1024; // 4 MB block >> 64 KB input
        opts.threadCount = 1;

        std::vector<CompressedBlock> blocks;
        bool crashed = false;
        try {
            blocks = stream.CompressBlocks(
                std::span<const std::byte>(original), opts);
        } catch (...) {
            crashed = true;
        }

        TestAssertion a1;
        a1.description = L"Should not throw on oversized block";
        a1.expected = L"no exception";
        a1.actual = crashed ? L"exception" : L"ok";
        a1.passed = !crashed;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"Should produce exactly 1 block when input < blockSize";
        a2.expected = L"1";
        a2.actual = std::to_wstring(blocks.size());
        a2.passed = blocks.size() == 1;
        result.assertions.push_back(a2);

        if (!blocks.empty()) {
            TestAssertion a3;
            a3.description = L"Block.originalSize should equal input size";
            a3.expected = std::to_wstring(original.size());
            a3.actual = std::to_wstring(blocks[0].originalSize);
            a3.passed = blocks[0].originalSize == original.size();
            result.assertions.push_back(a3);

            TestAssertion a4;
            a4.description = L"Compressed data must be non-empty";
            a4.expected = L"> 0";
            a4.actual = std::to_wstring(blocks[0].compressedSize);
            a4.passed = blocks[0].compressedSize > 0;
            result.assertions.push_back(a4);
        }

        result.passedAssertions = 0; result.failedAssertions = 0;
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

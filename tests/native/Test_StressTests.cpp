// ============================================================================
// Test_StressTests.cpp - Stress Test Implementations
// OpenWizz Profile Migration Tool
//
// Tests:
// - ManySmallFiles, DeepDirectoryTree, ConcurrentOperations
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/MigrationAuditor.hpp"
#include "../../src/native/include/UserManifest.hpp"
#include "../../src/native/include/Logging.hpp"

#include <Windows.h>
#include <filesystem>
#include <fstream>
#include <format>
#include <thread>
#include <atomic>
#include <chrono>

namespace fs = std::filesystem;

namespace MigrationTool::Tests {

    // =========================================================================
    // Stress Tests Implementation
    // =========================================================================

    TestResult MigrationTestSuite::Test_Stress_ManySmallFiles() {
        TestResult result;
        result.testName = L"Stress_ManySmallFiles";

        std::wstring stressDir = m_tempDirectory + L"\\Stress_SmallFiles";
        fs::create_directories(stressDir);

        constexpr int TARGET_FILES = 1000;
        const std::string content = "small file content\n";

        auto createStart = std::chrono::steady_clock::now();
        int created = 0;
        for (int i = 0; i < TARGET_FILES; i++) {
            std::wstring path = stressDir + L"\\file_" + std::to_wstring(i) + L".txt";
            std::ofstream f(path, std::ios::binary);
            if (f.is_open()) {
                f << content;
                created++;
            }
        }
        auto createEnd = std::chrono::steady_clock::now();
        auto createMs = std::chrono::duration_cast<std::chrono::milliseconds>(createEnd - createStart);

        Assert(result, created == TARGET_FILES, L"All small files created",
               std::to_wstring(TARGET_FILES), std::to_wstring(created));

        auto scanStart = std::chrono::steady_clock::now();
        uint64_t fileCount = IntegrityVerifier::CountFiles(stressDir);
        uint64_t totalSize = IntegrityVerifier::GetDirectorySize(stressDir);
        auto scanEnd = std::chrono::steady_clock::now();
        auto scanMs = std::chrono::duration_cast<std::chrono::milliseconds>(scanEnd - scanStart);

        Assert(result, fileCount == TARGET_FILES, L"Scan found all files",
               std::to_wstring(TARGET_FILES), std::to_wstring(fileCount));
        Assert(result, totalSize > 0, L"Total size > 0");

        auto checksumStart = std::chrono::steady_clock::now();
        std::wstring checksum = IntegrityVerifier::CalculateDirectoryChecksum(stressDir);
        auto checksumEnd = std::chrono::steady_clock::now();
        auto checksumMs = std::chrono::duration_cast<std::chrono::milliseconds>(checksumEnd - checksumStart);

        Assert(result, !checksum.empty(), L"Directory checksum computed");

        result.output = L"Create: " + std::to_wstring(createMs.count()) + L"ms, " +
                       L"Scan: " + std::to_wstring(scanMs.count()) + L"ms, " +
                       L"Checksum: " + std::to_wstring(checksumMs.count()) + L"ms, " +
                       L"Files: " + std::to_wstring(fileCount);
        result.filesProcessed = fileCount;
        result.bytesProcessed = totalSize;

        try { fs::remove_all(stressDir); } catch (...) {}

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Stress_DeepDirectoryTree() {
        TestResult result;
        result.testName = L"Stress_DeepDirectoryTree";

        std::wstring deepDir = m_tempDirectory + L"\\Stress_DeepTree";
        constexpr int MAX_DEPTH = 50;

        std::wstring currentPath = deepDir;
        int actualDepth = 0;

        for (int i = 0; i < MAX_DEPTH; i++) {
            currentPath += L"\\d" + std::to_wstring(i);
            std::error_code ec;
            fs::create_directories(currentPath, ec);
            if (ec) break;
            actualDepth++;

            std::ofstream f(currentPath + L"\\level.txt");
            if (f.is_open()) {
                f << "depth " << i;
                f.close();
            }
        }

        Assert(result, actualDepth >= 30, L"Created sufficiently deep tree",
               L">=30", std::to_wstring(actualDepth));

        auto start = std::chrono::steady_clock::now();
        uint64_t fileCount = IntegrityVerifier::CountFiles(deepDir);
        uint64_t dirCount = IntegrityVerifier::CountDirectories(deepDir);
        auto end = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

        Assert(result, fileCount == static_cast<uint64_t>(actualDepth), L"Found file at each depth level",
               std::to_wstring(actualDepth), std::to_wstring(fileCount));
        Assert(result, dirCount >= static_cast<uint64_t>(actualDepth), L"Directory count matches depth");

        result.output = L"Depth: " + std::to_wstring(actualDepth) +
                       L", Files: " + std::to_wstring(fileCount) +
                       L", Dirs: " + std::to_wstring(dirCount) +
                       L", Scan: " + std::to_wstring(elapsed.count()) + L"ms";
        result.filesProcessed = fileCount;

        try { fs::remove_all(deepDir); } catch (...) {}

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Stress_ConcurrentOperations() {
        TestResult result;
        result.testName = L"Stress_ConcurrentOperations";

        std::wstring concurrentDir = m_tempDirectory + L"\\Stress_Concurrent";
        fs::create_directories(concurrentDir);

        constexpr int THREAD_COUNT = 4;
        constexpr int FILES_PER_THREAD = 50;
        std::atomic<int> totalCreated{0};
        std::atomic<int> totalErrors{0};

        auto workerFunc = [&](int threadId) {
            for (int i = 0; i < FILES_PER_THREAD; i++) {
                std::wstring path = concurrentDir + L"\\t" +
                    std::to_wstring(threadId) + L"_f" + std::to_wstring(i) + L".dat";
                std::ofstream f(path, std::ios::binary);
                if (f.is_open()) {
                    f << "thread " << threadId << " file " << i;
                    f.close();
                    totalCreated++;
                } else {
                    totalErrors++;
                }
            }
        };

        auto start = std::chrono::steady_clock::now();

        std::vector<std::thread> threads;
        threads.reserve(THREAD_COUNT);
        for (int t = 0; t < THREAD_COUNT; t++) {
            threads.emplace_back(workerFunc, t);
        }
        for (auto& t : threads) {
            t.join();
        }

        auto end = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

        int expected = THREAD_COUNT * FILES_PER_THREAD;
        Assert(result, totalCreated.load() == expected, L"All concurrent files created",
               std::to_wstring(expected), std::to_wstring(totalCreated.load()));
        Assert(result, totalErrors.load() == 0, L"No errors during concurrent writes",
               L"0", std::to_wstring(totalErrors.load()));

        uint64_t actualFiles = IntegrityVerifier::CountFiles(concurrentDir);
        Assert(result, actualFiles == static_cast<uint64_t>(expected), L"Scan found all concurrent files",
               std::to_wstring(expected), std::to_wstring(actualFiles));

        result.output = L"Threads: " + std::to_wstring(THREAD_COUNT) +
                       L", Files: " + std::to_wstring(totalCreated.load()) +
                       L", Errors: " + std::to_wstring(totalErrors.load()) +
                       L", Time: " + std::to_wstring(elapsed.count()) + L"ms";
        result.filesProcessed = actualFiles;

        try { fs::remove_all(concurrentDir); } catch (...) {}

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

} // namespace MigrationTool::Tests

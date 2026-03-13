// ============================================================================
// Test_ParallelOperations.cpp - ParallelOperations, ConflictResolution,
//                               IncrementalBackup Tests
// OpenWizz Profile Migration Tool
//
// Tests (all dry-safe - struct/logic only, temp dirs for conflict scan):
// -- ParallelOperations --
// - ParallelOperation struct defaults and priority operator<
// - QueueStats defaults
// - ParallelConfig defaults
// - ParallelOperationsManager init / get-stats / shutdown lifecycle
//
// -- ConflictResolution --
// - FileConflict helper methods (IsSourceNewer, IsSourceLarger, IsSameSize)
// - ConflictSummary defaults
// - ConflictResolutionResult defaults
// - ConflictResolver::ScanForConflicts on two temp dirs (no modification)
//
// -- IncrementalBackup --
// - GenerateBackupId uniqueness (static, no I/O)
// - BackupManifest AddEntry / HasFile / GetEntry (in-memory)
// - DiffResult::TotalChanges() and DeltaBytes() arithmetic
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/ParallelOperations.hpp"
#include "../../src/native/include/ConflictResolution.hpp"
#include "../../src/native/include/IncrementalBackup.hpp"
#include "../../src/native/include/Logging.hpp"

#include <Windows.h>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <set>
#include <string>

namespace fs = std::filesystem;

namespace MigrationTool::Tests {

    // =========================================================================
    // Helpers
    // =========================================================================

    static std::wstring MakeTempDir(const wchar_t* tag) {
        std::wstring dir = L"C:\\Windows\\Temp\\OW_ParOps_";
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
    // ---- PARALLEL OPERATIONS ----
    // =========================================================================

    // Test: ParallelOperation struct defaults and priority comparison
    TestResult Test_ParallelOps_OperationDefaults() {
        TestResult result;
        result.testName        = L"ParallelOps_OperationDefaults";
        result.testDescription = L"ParallelOperation default fields and priority operator<";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        ParallelOperation op{};

        TestAssertion a1;
        a1.description = L"status defaults to Queued";
        a1.expected = L"Queued(0)"; a1.actual = std::to_wstring(static_cast<int>(op.status));
        a1.passed = (op.status == ParallelOpStatus::Queued);
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"priority defaults to Normal";
        a2.expected = L"Normal(1)"; a2.actual = std::to_wstring(static_cast<int>(op.priority));
        a2.passed = (op.priority == OpPriority::Normal);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"percentComplete defaults to 0";
        a3.expected = L"0"; a3.actual = std::to_wstring(op.percentComplete);
        a3.passed = (op.percentComplete == 0);
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"success defaults to false";
        a4.expected = L"false"; a4.actual = op.success ? L"true" : L"false";
        a4.passed = !op.success;
        result.assertions.push_back(a4);

        // Priority ordering: Low < Normal < High < Critical
        ParallelOperation low, normal, high, critical;
        low.priority = OpPriority::Low;
        normal.priority = OpPriority::Normal;
        high.priority = OpPriority::High;
        critical.priority = OpPriority::Critical;

        TestAssertion a5;
        a5.description = L"Low < Normal (priority queue ordering)";
        a5.expected = L"true"; a5.actual = (low < normal) ? L"true" : L"false";
        a5.passed = (low < normal);
        result.assertions.push_back(a5);

        TestAssertion a6;
        a6.description = L"Normal < High";
        a6.expected = L"true"; a6.actual = (normal < high) ? L"true" : L"false";
        a6.passed = (normal < high);
        result.assertions.push_back(a6);

        TestAssertion a7;
        a7.description = L"High < Critical";
        a7.expected = L"true"; a7.actual = (high < critical) ? L"true" : L"false";
        a7.passed = (high < critical);
        result.assertions.push_back(a7);

        FinalizeResult(result);
        return result;
    }

    // Test: QueueStats defaults
    TestResult Test_ParallelOps_QueueStatsDefaults() {
        TestResult result;
        result.testName        = L"ParallelOps_QueueStatsDefaults";
        result.testDescription = L"QueueStats zero-initialises all counters";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Minor;
        result.startTime       = std::chrono::system_clock::now();

        QueueStats s{};

        TestAssertion a1;
        a1.description = L"totalQueued defaults to 0";
        a1.expected = L"0"; a1.actual = std::to_wstring(s.totalQueued);
        a1.passed = (s.totalQueued == 0);
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"averageSpeedMBps defaults to 0.0";
        a2.expected = L"0.0"; a2.actual = std::to_wstring(s.averageSpeedMBps);
        a2.passed = (s.averageSpeedMBps == 0.0);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"totalBytesProcessed defaults to 0";
        a3.expected = L"0"; a3.actual = std::to_wstring(s.totalBytesProcessed);
        a3.passed = (s.totalBytesProcessed == 0);
        result.assertions.push_back(a3);

        FinalizeResult(result);
        return result;
    }

    // Test: ParallelConfig defaults
    TestResult Test_ParallelOps_ConfigDefaults() {
        TestResult result;
        result.testName        = L"ParallelOps_ConfigDefaults";
        result.testDescription = L"ParallelConfig default values match documented spec";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        ParallelConfig cfg{};

        TestAssertion a1;
        a1.description = L"maxConcurrentOps defaults to 2";
        a1.expected = L"2"; a1.actual = std::to_wstring(cfg.maxConcurrentOps);
        a1.passed = (cfg.maxConcurrentOps == 2);
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"maxQueueSize defaults to 100";
        a2.expected = L"100"; a2.actual = std::to_wstring(cfg.maxQueueSize);
        a2.passed = (cfg.maxQueueSize == 100);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"autoRetry defaults to true";
        a3.expected = L"true"; a3.actual = cfg.autoRetry ? L"true" : L"false";
        a3.passed = cfg.autoRetry;
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"maxRetries defaults to 3";
        a4.expected = L"3"; a4.actual = std::to_wstring(cfg.maxRetries);
        a4.passed = (cfg.maxRetries == 3);
        result.assertions.push_back(a4);

        FinalizeResult(result);
        return result;
    }

    // Test: ParallelOperationsManager init + empty stats + shutdown
    TestResult Test_ParallelOps_Manager_Lifecycle() {
        TestResult result;
        result.testName        = L"ParallelOps_Manager_Lifecycle";
        result.testDescription = L"ParallelOperationsManager Init / GetStats / Shutdown lifecycle (no real ops)";
        result.category        = TestCategory::Integration;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        bool crashed = false;
        try {
            ParallelOperationsManager mgr;

            ParallelConfig cfg;
            cfg.maxConcurrentOps = 1;
            cfg.maxQueueSize = 10;
            bool initOk = mgr.Initialize(cfg);

            TestAssertion a1;
            a1.description = L"Initialize should succeed";
            a1.expected = L"true"; a1.actual = initOk ? L"true" : L"false";
            a1.passed = initOk;
            result.assertions.push_back(a1);

            auto stats = mgr.GetStats();

            TestAssertion a2;
            a2.description = L"Fresh manager: totalQueued == 0";
            a2.expected = L"0"; a2.actual = std::to_wstring(stats.totalQueued);
            a2.passed = (stats.totalQueued == 0);
            result.assertions.push_back(a2);

            TestAssertion a3;
            a3.description = L"Fresh manager: running == 0";
            a3.expected = L"0"; a3.actual = std::to_wstring(stats.running);
            a3.passed = (stats.running == 0);
            result.assertions.push_back(a3);

            auto ops = mgr.GetAllOperations();

            TestAssertion a4;
            a4.description = L"Fresh manager: GetAllOperations returns empty list";
            a4.expected = L"empty"; a4.actual = ops.empty() ? L"empty" : L"non-empty";
            a4.passed = ops.empty();
            result.assertions.push_back(a4);

            // Shutdown without waiting (no ops queued, instant)
            mgr.Shutdown(false);

            TestAssertion a5;
            a5.description = L"Shutdown should not crash";
            a5.expected = L"no crash"; a5.actual = L"no crash"; a5.passed = true;
            result.assertions.push_back(a5);

        } catch (...) {
            crashed = true;
        }

        if (crashed) {
            TestAssertion aCrash;
            aCrash.description = L"Manager lifecycle should not throw";
            aCrash.expected = L"no exception"; aCrash.actual = L"exception";
            aCrash.passed = false;
            result.assertions.push_back(aCrash);
        }

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // ---- CONFLICT RESOLUTION ----
    // =========================================================================

    // Test: FileConflict helper methods
    TestResult Test_ConflictResolution_FileConflictHelpers() {
        TestResult result;
        result.testName        = L"ConflictResolution_FileConflictHelpers";
        result.testDescription = L"FileConflict::IsSourceNewer, IsSourceLarger, IsSameSize helpers";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        FileConflict c{};
        c.sourceSize = 2048;
        c.destSize   = 1024;
        c.sourceModifiedTime = 1000;
        c.destModifiedTime   = 500;

        TestAssertion a1;
        a1.description = L"IsSourceNewer when sourceTime > destTime";
        a1.expected = L"true"; a1.actual = c.IsSourceNewer() ? L"true" : L"false";
        a1.passed = c.IsSourceNewer();
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"IsSourceLarger when sourceSize > destSize";
        a2.expected = L"true"; a2.actual = c.IsSourceLarger() ? L"true" : L"false";
        a2.passed = c.IsSourceLarger();
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"IsSameSize when sizes differ → false";
        a3.expected = L"false"; a3.actual = c.IsSameSize() ? L"true" : L"false";
        a3.passed = !c.IsSameSize();
        result.assertions.push_back(a3);

        // Invert scenario
        FileConflict c2{};
        c2.sourceSize = 512; c2.destSize = 512;
        c2.sourceModifiedTime = 100; c2.destModifiedTime = 200;

        TestAssertion a4;
        a4.description = L"IsSourceNewer when sourceTime < destTime → false";
        a4.expected = L"false"; a4.actual = c2.IsSourceNewer() ? L"true" : L"false";
        a4.passed = !c2.IsSourceNewer();
        result.assertions.push_back(a4);

        TestAssertion a5;
        a5.description = L"IsSameSize when sizes equal → true";
        a5.expected = L"true"; a5.actual = c2.IsSameSize() ? L"true" : L"false";
        a5.passed = c2.IsSameSize();
        result.assertions.push_back(a5);

        // Default action should be Undefined
        TestAssertion a6;
        a6.description = L"Default ConflictAction is Undefined";
        a6.expected = L"Undefined";
        FileConflict cDef{};
        a6.actual = std::to_wstring(static_cast<int>(cDef.action));
        a6.passed = (cDef.action == ConflictAction::Undefined);
        result.assertions.push_back(a6);

        FinalizeResult(result);
        return result;
    }

    // Test: ConflictResolutionResult defaults
    TestResult Test_ConflictResolution_ResolutionResultDefaults() {
        TestResult result;
        result.testName        = L"ConflictResolution_ResolutionResultDefaults";
        result.testDescription = L"ConflictResolutionResult zero-initialises all counters";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Minor;
        result.startTime       = std::chrono::system_clock::now();

        ConflictResolutionResult r{};

        TestAssertion a1;
        a1.description = L"success defaults to false";
        a1.expected = L"false"; a1.actual = r.success ? L"true" : L"false";
        a1.passed = !r.success;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"filesSkipped defaults to 0";
        a2.expected = L"0"; a2.actual = std::to_wstring(r.filesSkipped);
        a2.passed = (r.filesSkipped == 0);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"filesOverwritten defaults to 0";
        a3.expected = L"0"; a3.actual = std::to_wstring(r.filesOverwritten);
        a3.passed = (r.filesOverwritten == 0);
        result.assertions.push_back(a3);

        TestAssertion a4;
        a4.description = L"errors defaults to 0";
        a4.expected = L"0"; a4.actual = std::to_wstring(r.errors);
        a4.passed = (r.errors == 0);
        result.assertions.push_back(a4);

        FinalizeResult(result);
        return result;
    }

    // Test: ConflictResolver scan on two disjoint temp dirs (no conflict expected)
    TestResult Test_ConflictResolution_ScanNoConflicts() {
        TestResult result;
        result.testName        = L"ConflictResolution_ScanNoConflicts";
        result.testDescription = L"ConflictResolver::ScanForConflicts on disjoint dirs returns 0 conflicts";
        result.category        = TestCategory::Integration;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        std::wstring srcDir = MakeTempDir(L"Src");
        std::wstring dstDir = MakeTempDir(L"Dst");

        // Write unique files in source only
        { std::ofstream f(srcDir + L"\\source_only.txt"); f << "source data"; }
        // Destination is empty

        ConflictResolver resolver;
        ConflictSummary summary;
        bool crashed = false;
        try {
            summary = resolver.ScanForConflicts(srcDir, dstDir);
        } catch (...) {
            crashed = true;
        }

        TestAssertion a1;
        a1.description = L"ScanForConflicts should not throw";
        a1.expected = L"no exception"; a1.actual = crashed ? L"exception" : L"ok";
        a1.passed = !crashed;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"No conflicts when destination is empty";
        a2.expected = L"0"; a2.actual = std::to_wstring(summary.totalConflicts);
        a2.passed = (summary.totalConflicts == 0);
        result.assertions.push_back(a2);

        RemoveTempDir(srcDir); RemoveTempDir(dstDir);
        FinalizeResult(result);
        return result;
    }

    // Test: ConflictResolver scan with overlapping file (conflict expected)
    TestResult Test_ConflictResolution_ScanDetectsConflict() {
        TestResult result;
        result.testName        = L"ConflictResolution_ScanDetectsConflict";
        result.testDescription = L"ConflictResolver detects a conflict when the same file exists in both dirs";
        result.category        = TestCategory::Integration;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        std::wstring srcDir = MakeTempDir(L"CSrc");
        std::wstring dstDir = MakeTempDir(L"CDst");

        // Same filename in both dirs
        { std::ofstream f(srcDir + L"\\shared.txt"); f << "source version"; }
        { std::ofstream f(dstDir + L"\\shared.txt"); f << "dest version";   }

        ConflictResolver resolver;
        ConflictSummary summary;
        bool crashed = false;
        try {
            summary = resolver.ScanForConflicts(srcDir, dstDir);
        } catch (...) {
            crashed = true;
        }

        TestAssertion a1;
        a1.description = L"ScanForConflicts should not throw";
        a1.expected = L"no exception"; a1.actual = crashed ? L"exception" : L"ok";
        a1.passed = !crashed;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"At least 1 conflict detected for shared.txt";
        a2.expected = L">= 1"; a2.actual = std::to_wstring(summary.totalConflicts);
        a2.passed = (summary.totalConflicts >= 1);
        result.assertions.push_back(a2);

        RemoveTempDir(srcDir); RemoveTempDir(dstDir);
        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // ---- INCREMENTAL BACKUP ----
    // =========================================================================

    // Test: GenerateBackupId uniqueness
    TestResult Test_IncrementalBackup_GenerateBackupId_Unique() {
        TestResult result;
        result.testName        = L"IncrementalBackup_GenerateBackupId_Unique";
        result.testDescription = L"GenerateBackupId returns non-empty unique IDs across 10 calls";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        std::set<std::wstring> ids;
        bool crashed = false;
        try {
            for (int i = 0; i < 10; ++i)
                ids.insert(IncrementalBackupManager::GenerateBackupId());
        } catch (...) {
            crashed = true;
        }

        TestAssertion a1;
        a1.description = L"GenerateBackupId should not throw";
        a1.expected = L"no exception"; a1.actual = crashed ? L"exception" : L"ok";
        a1.passed = !crashed;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"10 IDs should all be unique";
        a2.expected = L"10"; a2.actual = std::to_wstring(ids.size());
        a2.passed = (ids.size() == 10);
        result.assertions.push_back(a2);

        if (!ids.empty()) {
            TestAssertion a3;
            a3.description = L"Each ID is non-empty";
            a3.expected = L"non-empty"; a3.actual = ids.begin()->empty() ? L"empty" : L"non-empty";
            a3.passed = !ids.begin()->empty();
            result.assertions.push_back(a3);
        }

        FinalizeResult(result);
        return result;
    }

    // Test: BackupManifest in-memory operations
    TestResult Test_IncrementalBackup_BackupManifest_InMemory() {
        TestResult result;
        result.testName        = L"IncrementalBackup_BackupManifest_InMemory";
        result.testDescription = L"BackupManifest AddEntry / HasFile / GetEntry in-memory (no disk I/O)";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        BackupManifest manifest;
        manifest.profileName = L"TestProfile";
        manifest.isIncremental = false;

        // Empty manifest
        TestAssertion a1;
        a1.description = L"Empty manifest: HasFile returns false";
        a1.expected = L"false"; a1.actual = manifest.HasFile(L"AppData\\test.txt") ? L"true" : L"false";
        a1.passed = !manifest.HasFile(L"AppData\\test.txt");
        result.assertions.push_back(a1);

        // Add one entry
        ManifestEntry entry;
        entry.relativePath = L"AppData\\test.txt";
        entry.size = 1024;
        entry.checksum = L"abc123";
        entry.changeType = FileChangeType::Added;
        manifest.AddEntry(entry);
        manifest.BuildIndex();

        TestAssertion a2;
        a2.description = L"HasFile returns true after AddEntry";
        a2.expected = L"true"; a2.actual = manifest.HasFile(L"AppData\\test.txt") ? L"true" : L"false";
        a2.passed = manifest.HasFile(L"AppData\\test.txt");
        result.assertions.push_back(a2);

        const ManifestEntry* found = manifest.GetEntry(L"AppData\\test.txt");

        TestAssertion a3;
        a3.description = L"GetEntry returns non-null for added entry";
        a3.expected = L"non-null"; a3.actual = found ? L"found" : L"null";
        a3.passed = (found != nullptr);
        result.assertions.push_back(a3);

        if (found) {
            TestAssertion a4;
            a4.description = L"GetEntry returns correct size";
            a4.expected = L"1024"; a4.actual = std::to_wstring(found->size);
            a4.passed = (found->size == 1024);
            result.assertions.push_back(a4);

            TestAssertion a5;
            a5.description = L"GetEntry returns correct checksum";
            a5.expected = L"abc123"; a5.actual = found->checksum;
            a5.passed = (found->checksum == L"abc123");
            result.assertions.push_back(a5);
        }

        // Unknown file
        TestAssertion a6;
        a6.description = L"GetEntry returns null for unknown path";
        a6.expected = L"null"; a6.actual = manifest.GetEntry(L"NoSuchFile.exe") ? L"non-null" : L"null";
        a6.passed = (manifest.GetEntry(L"NoSuchFile.exe") == nullptr);
        result.assertions.push_back(a6);

        FinalizeResult(result);
        return result;
    }

    // Test: DiffResult arithmetic
    TestResult Test_IncrementalBackup_DiffResult_Arithmetic() {
        TestResult result;
        result.testName        = L"IncrementalBackup_DiffResult_Arithmetic";
        result.testDescription = L"DiffResult::TotalChanges() and DeltaBytes() arithmetic";
        result.category        = TestCategory::Unit;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        DiffResult diff{};

        // 2 added, 3 modified, 1 deleted, 5 unchanged
        for (int i = 0; i < 2; ++i) {
            ManifestEntry e; e.size = 100; diff.added.push_back(e); diff.addedBytes += 100;
        }
        for (int i = 0; i < 3; ++i) {
            ManifestEntry e; e.size = 200; diff.modified.push_back(e); diff.modifiedBytes += 200;
        }
        for (int i = 0; i < 1; ++i) {
            ManifestEntry e; e.size = 50; diff.deleted.push_back(e); diff.deletedBytes += 50;
        }
        for (int i = 0; i < 5; ++i) {
            ManifestEntry e; e.size = 512; diff.unchanged.push_back(e); diff.unchangedBytes += 512;
        }

        TestAssertion a1;
        a1.description = L"TotalChanges() = added + modified + deleted = 6";
        a1.expected = L"6"; a1.actual = std::to_wstring(diff.TotalChanges());
        a1.passed = (diff.TotalChanges() == 6);
        result.assertions.push_back(a1);

        // DeltaBytes = addedBytes + modifiedBytes = 2*100 + 3*200 = 800
        TestAssertion a2;
        a2.description = L"DeltaBytes() = addedBytes + modifiedBytes = 800";
        a2.expected = L"800"; a2.actual = std::to_wstring(diff.DeltaBytes());
        a2.passed = (diff.DeltaBytes() == 800);
        result.assertions.push_back(a2);

        TestAssertion a3;
        a3.description = L"deletedBytes = 50";
        a3.expected = L"50"; a3.actual = std::to_wstring(diff.deletedBytes);
        a3.passed = (diff.deletedBytes == 50);
        result.assertions.push_back(a3);

        // Empty diff
        DiffResult emptyDiff{};
        TestAssertion a4;
        a4.description = L"Empty DiffResult: TotalChanges() == 0";
        a4.expected = L"0"; a4.actual = std::to_wstring(emptyDiff.TotalChanges());
        a4.passed = (emptyDiff.TotalChanges() == 0);
        result.assertions.push_back(a4);

        FinalizeResult(result);
        return result;
    }

} // namespace MigrationTool::Tests

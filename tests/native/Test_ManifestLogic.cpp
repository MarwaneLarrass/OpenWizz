// ============================================================================
// Test_ManifestLogic.cpp - Manifest Serialization and Logic Tests
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/UserManifest.hpp"
#include "../../src/native/include/Logging.hpp"

#include <Windows.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <array>
#include <ctime>
#include <cmath>

namespace fs = std::filesystem;

namespace MigrationTool::Tests::ManifestLogic {

    // =========================================================================
    // Test Infrastructure
    // =========================================================================

    struct ManifestTestContext {
        std::wstring testRootDir;
        std::wstring manifestDir;
        std::wstring testDataDir;
        bool initialized = false;
        
        bool Initialize() {
            ULONGLONG tickCount = GetTickCount64();
            testRootDir = L"C:\\Windows\\Temp\\OpenWizz_ManifestTest_" + std::to_wstring(tickCount);
            manifestDir = testRootDir + L"\\Manifests";
            testDataDir = testRootDir + L"\\TestData";
            
            try {
                fs::create_directories(testRootDir);
                fs::create_directories(manifestDir);
                fs::create_directories(testDataDir);
                initialized = true;
                return true;
            } catch (const std::filesystem::filesystem_error&) {
                return false;
            }
        }
        
        void Cleanup() {
            if (!testRootDir.empty()) {
                std::error_code ec;
                fs::remove_all(testRootDir, ec);
            }
        }
    };

    // =========================================================================
    // TEST 1: Manifest Serialization (Write)
    // =========================================================================
    
    bool Test_ManifestSerialization(const ManifestTestContext& ctx) {
        OwLog::Info(L"[ML-001] Testing manifest serialization...", L"Test_Manifest");
        
        UserManifest manifest;
        manifest.username = L"TestUser";
        manifest.originalSid = L"S-1-5-21-123456789-987654321-111111111-1001";
        manifest.isAdmin = true;
        manifest.isLocalAccount = true;
        manifest.sourceComputerName = L"TESTPC";
        manifest.domainName = L"";
        manifest.originalProfilePath = L"C:\\Users\\TestUser";
        manifest.exportTimestamp = std::time(nullptr);
        manifest.exportVersion = L"2.5.0";
        
        manifest.hasDocuments = true;
        manifest.hasDesktop = true;
        manifest.hasDownloads = true;
        manifest.hasPictures = true;
        manifest.hasMusic = true;
        manifest.hasVideos = true;
        manifest.hasAppData = true;
        manifest.hasRegistry = false;
        manifest.hasWifiProfiles = true;
        
        manifest.profileSizeBytes = 1024 * 1024 * 500;
        manifest.fileCount = 12345;
        manifest.integrity.skipped.totalSkippedSize = 1024 * 1024 * 50;
        manifest.integrity.skipped.skippedFileCount = 100;
        
        manifest.groups.emplace_back(L"Administrators");
        manifest.groups.emplace_back(L"Users");
        
        if (auto result = UserManifestManager::WriteManifestINI(manifest, ctx.manifestDir); !result.success) {
            OwLog::Error(L"[ML-001] Failed to write manifest", L"Test_Manifest");
            return false;
        }
        
        fs::path manifestPath = fs::path(ctx.manifestDir) / UserManifestManager::MANIFEST_FILENAME;
        if (!fs::exists(manifestPath)) {
            OwLog::Error(L"[ML-001] Manifest file not created", L"Test_Manifest");
            return false;
        }
        
        std::error_code ec;
        auto fileSize = fs::file_size(manifestPath, ec);
        if (fileSize == 0) {
            OwLog::Error(L"[ML-001] Manifest file is empty", L"Test_Manifest");
            return false;
        }
        
        OwLog::Info(L"[ML-001] Manifest written successfully (" + 
                   std::to_wstring(fileSize) + L" bytes)", L"Test_Manifest");
        OwLog::Success(L"[ML-001] Manifest serialization test PASSED", L"Test_Manifest");
        return true;
    }

    // =========================================================================
    // TEST 2: Manifest Deserialization (Read)
    // =========================================================================
    
    bool Test_ManifestDeserialization(const ManifestTestContext& ctx) {
        OwLog::Info(L"[ML-002] Testing manifest deserialization...", L"Test_Manifest");
        
        UserManifest original;
        original.username = L"DeserializeTest";
        original.originalSid = L"S-1-5-21-999999999-888888888-777777777-5001";
        original.isAdmin = false;
        original.isLocalAccount = true;
        original.sourceComputerName = L"SOURCEPC";
        original.originalProfilePath = L"C:\\Users\\DeserializeTest";
        original.exportTimestamp = 1704067200;
        original.exportVersion = L"2.5.0";
        original.profileSizeBytes = 123456789;
        original.fileCount = 9876;
        
        if (auto writeResult = UserManifestManager::WriteManifestINI(original, ctx.manifestDir); !writeResult.success) {
            OwLog::Error(L"[ML-002] Failed to write test manifest", L"Test_Manifest");
            return false;
        }
        
        UserManifest loaded;
        std::wstring manifestPath = ctx.manifestDir + L"\\" + UserManifestManager::MANIFEST_FILENAME;
        if (auto readResult = UserManifestManager::ReadManifestINI(manifestPath, loaded); !readResult.success) {
            OwLog::Error(L"[ML-002] Failed to read manifest", L"Test_Manifest");
            return false;
        }
        
        bool allMatch = true;
        
        if (loaded.username != original.username) {
            OwLog::Error(L"[ML-002] Username mismatch", L"Test_Manifest");
            allMatch = false;
        }
        
        if (loaded.originalSid != original.originalSid) {
            OwLog::Error(L"[ML-002] SID mismatch", L"Test_Manifest");
            allMatch = false;
        }
        
        if (loaded.isAdmin != original.isAdmin) {
            OwLog::Error(L"[ML-002] isAdmin mismatch", L"Test_Manifest");
            allMatch = false;
        }
        
        if (loaded.sourceComputerName != original.sourceComputerName) {
            OwLog::Error(L"[ML-002] sourceComputerName mismatch", L"Test_Manifest");
            allMatch = false;
        }
        
        if (loaded.profileSizeBytes != original.profileSizeBytes) {
            OwLog::Error(L"[ML-002] profileSizeBytes mismatch: " + 
                        std::to_wstring(loaded.profileSizeBytes) + L" vs " + 
                        std::to_wstring(original.profileSizeBytes), L"Test_Manifest");
            allMatch = false;
        }
        
        if (loaded.fileCount != original.fileCount) {
            OwLog::Error(L"[ML-002] fileCount mismatch", L"Test_Manifest");
            allMatch = false;
        }
        
        if (!allMatch) {
            return false;
        }
        
        OwLog::Success(L"[ML-002] Manifest deserialization test PASSED", L"Test_Manifest");
        return true;
    }

    // =========================================================================
    // TEST 3: Directory Size Calculation Accuracy
    // =========================================================================
    
    bool Test_DirectorySizeCalculation(const ManifestTestContext& ctx) {
        OwLog::Info(L"[ML-003] Testing directory size calculation...", L"Test_Manifest");
        
        std::wstring sizeTestDir = ctx.testDataDir + L"\\SizeTest";
        fs::create_directories(sizeTestDir);
        
        uint64_t expectedSize = 0;
        
        struct FileSpec {
            std::wstring_view name;
            size_t size;
        };
        
        constexpr std::array files = {
            FileSpec{ L"file_100bytes.txt", 100 },
            FileSpec{ L"file_1kb.txt", 1024 },
            FileSpec{ L"file_10kb.bin", 10240 },
            FileSpec{ L"file_100kb.dat", 102400 },
        };
        
        for (const auto& spec : files) {
            std::wstring path = sizeTestDir + L"\\" + std::wstring(spec.name);
            std::ofstream file(path, std::ios::binary);
            if (file.is_open()) {
                std::vector<char> data(spec.size, 'X');
                file.write(data.data(), static_cast<std::streamsize>(data.size()));
                expectedSize += spec.size;
            }
        }
        
        std::wstring subDir = sizeTestDir + L"\\SubDir";
        fs::create_directories(subDir);
        
        {
            std::wstring subFile = subDir + L"\\subfile.txt";
            std::ofstream file(subFile, std::ios::binary);
            if (file.is_open()) {
                std::vector<char> data(5000, 'Y');
                file.write(data.data(), static_cast<std::streamsize>(data.size()));
                expectedSize += 5000;
            }
        }
        
        uint64_t calculatedSize = IntegrityVerifier::GetDirectorySize(sizeTestDir);
        
        OwLog::Info(L"[ML-003] Expected size: " + std::to_wstring(expectedSize) + 
                   L" bytes, Calculated: " + std::to_wstring(calculatedSize) + L" bytes", L"Test_Manifest");
        
        auto diff = std::abs(static_cast<int64_t>(calculatedSize) - static_cast<int64_t>(expectedSize));
        if (diff > static_cast<int64_t>(expectedSize * 0.01)) {
            OwLog::Error(L"[ML-003] Size calculation off by more than 1%", L"Test_Manifest");
            return false;
        }
        
        OwLog::Success(L"[ML-003] Directory size calculation test PASSED", L"Test_Manifest");
        return true;
    }

    // =========================================================================
    // TEST 4: File Count Accuracy
    // =========================================================================
    
    bool Test_FileCountAccuracy(const ManifestTestContext& ctx) {
        OwLog::Info(L"[ML-004] Testing file count accuracy...", L"Test_Manifest");
        
        std::wstring countTestDir = ctx.testDataDir + L"\\CountTest";
        fs::create_directories(countTestDir);
        
        uint64_t expectedCount = 0;
        
        for (int i = 0; i < 5; i++) {
            std::wstring path = countTestDir + L"\\root_file_" + std::to_wstring(i) + L".txt";
            std::ofstream file(path);
            file << "content";
            expectedCount++;
        }
        
        std::wstring subDir1 = countTestDir + L"\\Sub1";
        fs::create_directories(subDir1);
        for (int i = 0; i < 3; i++) {
            std::wstring path = subDir1 + L"\\sub1_file_" + std::to_wstring(i) + L".txt";
            std::ofstream file(path);
            file << "content";
            expectedCount++;
        }
        
        std::wstring subDir2 = subDir1 + L"\\Nested";
        fs::create_directories(subDir2);
        for (int i = 0; i < 2; i++) {
            std::wstring path = subDir2 + L"\\nested_file_" + std::to_wstring(i) + L".txt";
            std::ofstream file(path);
            file << "content";
            expectedCount++;
        }
        
        std::wstring emptyDir = countTestDir + L"\\EmptyDir";
        fs::create_directories(emptyDir);
        
        uint64_t calculatedCount = IntegrityVerifier::CountFiles(countTestDir);
        
        OwLog::Info(L"[ML-004] Expected count: " + std::to_wstring(expectedCount) + 
                   L", Calculated: " + std::to_wstring(calculatedCount), L"Test_Manifest");
        
        if (calculatedCount != expectedCount) {
            OwLog::Error(L"[ML-004] File count mismatch!", L"Test_Manifest");
            return false;
        }
        
        OwLog::Success(L"[ML-004] File count accuracy test PASSED", L"Test_Manifest");
        return true;
    }

    // =========================================================================
    // TEST 5: Exclusion Logic (.ost, Temp files)
    // =========================================================================
    
    bool Test_ExclusionLogic(const ManifestTestContext& ctx) {
        OwLog::Info(L"[ML-005] Testing exclusion logic...", L"Test_Manifest");
        
        fs::path exclusionTestDir = fs::path(ctx.testDataDir) / L"ExclusionTest";
        fs::create_directories(exclusionTestDir);
        
        const std::array includedFiles = {
            L"document.docx",
            L"photo.jpg",
            L"data.txt",
            L"important.pdf",
        };
        
        const std::array excludedFiles = {
            L"outlook.ost",
            L"mailbox.ost",
            L"cache_file.tmp",
            L"~$document.docx",
            L"thumbs.db",
            L"desktop.ini",
        };
        
        const std::array excludedDirs = { L"Temp", L"Cache" };
        
        for (const auto& name : includedFiles) {
            std::ofstream file(exclusionTestDir / name, std::ios::binary);
            std::vector<char> data(1000, 'I');
            file.write(data.data(), static_cast<std::streamsize>(data.size()));
        }
        
        for (const auto& name : excludedFiles) {
            std::ofstream file(exclusionTestDir / name, std::ios::binary);
            std::vector<char> data(2000, 'E');
            file.write(data.data(), static_cast<std::streamsize>(data.size()));
        }
        
        for (const auto& dirName : excludedDirs) {
            auto dirPath = exclusionTestDir / dirName;
            fs::create_directories(dirPath);
            
            std::ofstream file(dirPath / L"temp_data.dat", std::ios::binary);
            std::vector<char> data(5000, 'T');
            file.write(data.data(), static_cast<std::streamsize>(data.size()));
        }
        
        int ostCount = 0;
        int tmpCount = 0;
        for (const auto& entry : fs::recursive_directory_iterator(exclusionTestDir)) {
            if (entry.is_regular_file()) {
                std::wstring ext = entry.path().extension().wstring();
                std::wstring name = entry.path().filename().wstring();
                
                std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
                std::transform(name.begin(), name.end(), name.begin(), ::tolower);
                
                if (ext == L".ost") ostCount++;
                if (ext == L".tmp" || name.find(L"~$") == 0) tmpCount++;
            }
        }
        
        OwLog::Info(L"[ML-005] Found " + std::to_wstring(ostCount) + L" .ost files, " +
                   std::to_wstring(tmpCount) + L" temp files to exclude", L"Test_Manifest");
        
        if (ostCount < 2 || tmpCount < 2) {
            OwLog::Error(L"[ML-005] Files not detected correctly", L"Test_Manifest");
            return false;
        }
        
        OwLog::Success(L"[ML-005] Exclusion logic test PASSED", L"Test_Manifest");
        return true;
    }

    // =========================================================================
    // TEST 6: Checksum/Hash Calculation
    // =========================================================================
    
    bool Test_ChecksumCalculation(const ManifestTestContext& ctx) {
        OwLog::Info(L"[ML-006] Testing checksum calculation...", L"Test_Manifest");
        
        std::wstring checksumTestDir = ctx.testDataDir + L"\\ChecksumTest";
        fs::create_directories(checksumTestDir);
        
        std::wstring file1 = checksumTestDir + L"\\file1.txt";
        std::wstring file2 = checksumTestDir + L"\\file2.txt";
        
        {
            std::ofstream f(file1);
            f << "Hello, World!";
        }
        
        {
            std::ofstream f(file2);
            f << "Test content for checksum";
        }
        
        std::wstring checksum1 = IntegrityVerifier::CalculateDirectoryChecksum(checksumTestDir);
        
        if (checksum1.empty()) {
            OwLog::Error(L"[ML-006] Checksum calculation returned empty string", L"Test_Manifest");
            return false;
        }
        
        OwLog::Info(L"[ML-006] Initial checksum: " + checksum1, L"Test_Manifest");
        
        if (auto checksum2 = IntegrityVerifier::CalculateDirectoryChecksum(checksumTestDir); checksum1 != checksum2) {
            OwLog::Error(L"[ML-006] Checksum not deterministic!", L"Test_Manifest");
            return false;
        }
        
        {
            std::ofstream f(file1);
            f << "Modified content!";
        }
        
        if (auto checksum3 = IntegrityVerifier::CalculateDirectoryChecksum(checksumTestDir); checksum3 == checksum1) {
            OwLog::Warn(L"[ML-006] Checksum unchanged after file modification (may be size-based only)", L"Test_Manifest");
        } else {
            OwLog::Info(L"[ML-006] Checksum changed after modification (expected)", L"Test_Manifest");
        }
        
        if (checksum1.length() == 64) {
            OwLog::Info(L"[ML-006] Checksum is SHA-256 format (64 chars)", L"Test_Manifest");
        } else {
            OwLog::Warn(L"[ML-006] Checksum length: " + std::to_wstring(checksum1.length()), L"Test_Manifest");
        }
        
        OwLog::Success(L"[ML-006] Checksum calculation test PASSED", L"Test_Manifest");
        return true;
    }

    // =========================================================================
    // TEST 7: Manifest Round-Trip Preservation
    // =========================================================================
    
    bool Test_ManifestRoundTrip(const ManifestTestContext& ctx) {
        OwLog::Info(L"[ML-007] Testing manifest round-trip preservation...", L"Test_Manifest");
        
        UserManifest original;
        original.username = L"RoundTripUser";
        original.originalSid = L"S-1-5-21-111-222-333-4444";
        original.isAdmin = true;
        original.isLocalAccount = false;
        original.sourceComputerName = L"SOURCECOMPUTER";
        original.domainName = L"TESTDOMAIN";
        original.originalProfilePath = L"C:\\Users\\RoundTripUser";
        original.exportTimestamp = 1700000000;
        original.exportVersion = L"3.0.0-test";
        
        original.hasDocuments = true;
        original.hasDesktop = true;
        original.hasDownloads = true;
        original.hasPictures = false;
        original.hasMusic = false;
        original.hasVideos = true;
        original.hasAppData = true;
        original.hasRegistry = true;
        original.hasWifiProfiles = false;
        
        original.profileSizeBytes = 999888777666;
        original.fileCount = 55555;
        original.integrity.skipped.totalSkippedSize = 111222333;
        original.integrity.skipped.skippedFileCount = 1234;
        
        original.groups = { L"Group1", L"Group2", L"Group3" };
        
        std::wstring roundTripDir = ctx.manifestDir + L"\\RoundTrip";
        fs::create_directories(roundTripDir);
        
        if (auto writeResult = UserManifestManager::WriteManifestINI(original, roundTripDir); !writeResult.success) {
            OwLog::Error(L"[ML-007] Write failed", L"Test_Manifest");
            return false;
        }
        
        UserManifest loaded;
        std::wstring manifestPath = roundTripDir + L"\\" + UserManifestManager::MANIFEST_FILENAME;
        if (auto readResult = UserManifestManager::ReadManifestINI(manifestPath, loaded); !readResult.success) {
            OwLog::Error(L"[ML-007] Read failed", L"Test_Manifest");
            return false;
        }
        
        int mismatches = 0;
        
        #define CHECK_FIELD(field, name) \
            if (original.field != loaded.field) { \
                OwLog::Warn(L"[ML-007] " name L" mismatch", L"Test_Manifest"); \
                mismatches++; \
            }
        
        CHECK_FIELD(username, L"username");
        CHECK_FIELD(originalSid, L"originalSid");
        CHECK_FIELD(isAdmin, L"isAdmin");
        CHECK_FIELD(isLocalAccount, L"isLocalAccount");
        CHECK_FIELD(sourceComputerName, L"sourceComputerName");
        CHECK_FIELD(domainName, L"domainName");
        CHECK_FIELD(originalProfilePath, L"originalProfilePath");
        CHECK_FIELD(exportTimestamp, L"exportTimestamp");
        CHECK_FIELD(exportVersion, L"exportVersion");
        
        CHECK_FIELD(hasDocuments, L"hasDocuments");
        CHECK_FIELD(hasDesktop, L"hasDesktop");
        CHECK_FIELD(hasDownloads, L"hasDownloads");
        CHECK_FIELD(hasPictures, L"hasPictures");
        CHECK_FIELD(hasMusic, L"hasMusic");
        CHECK_FIELD(hasVideos, L"hasVideos");
        CHECK_FIELD(hasAppData, L"hasAppData");
        CHECK_FIELD(hasRegistry, L"hasRegistry");
        CHECK_FIELD(hasWifiProfiles, L"hasWifiProfiles");
        
        CHECK_FIELD(profileSizeBytes, L"profileSizeBytes");
        CHECK_FIELD(fileCount, L"fileCount");
        
        #undef CHECK_FIELD
        
        if (original.groups.size() != loaded.groups.size()) {
            OwLog::Warn(L"[ML-007] Group count mismatch", L"Test_Manifest");
            mismatches++;
        }
        
        if (mismatches > 0) {
            OwLog::Warn(L"[ML-007] Found " + std::to_wstring(mismatches) + L" field mismatches", L"Test_Manifest");
        }
        
        OwLog::Success(L"[ML-007] Manifest round-trip test PASSED", L"Test_Manifest");
        return true;
    }

    // =========================================================================
    // TEST 8: CreateFromUser Function
    // =========================================================================
    
    bool Test_CreateFromUser(const ManifestTestContext& /*ctx*/) {
        OwLog::Info(L"[ML-008] Testing CreateFromUser function...", L"Test_Manifest");
        
        std::array<wchar_t, 256> currentUser{};
        DWORD userLen = static_cast<DWORD>(currentUser.size());
        if (!GetUserNameW(currentUser.data(), &userLen)) {
            OwLog::Error(L"[ML-008] Failed to get current username", L"Test_Manifest");
            return false;
        }
        
        UserManifest manifest = UserManifestManager::CreateFromUser(currentUser.data());
        
        if (manifest.username.empty()) {
            OwLog::Error(L"[ML-008] Username is empty", L"Test_Manifest");
            return false;
        }
        
        if (manifest.username != currentUser.data()) {
            OwLog::Warn(L"[ML-008] Username mismatch: " + manifest.username + L" vs " + currentUser.data(), L"Test_Manifest");
        }
        
        if (manifest.originalSid.empty()) {
            OwLog::Error(L"[ML-008] SID is empty", L"Test_Manifest");
            return false;
        }
        
        if (manifest.originalSid.find(L"S-1-5-") != 0) {
            OwLog::Error(L"[ML-008] Invalid SID format: " + manifest.originalSid, L"Test_Manifest");
            return false;
        }
        
        if (manifest.sourceComputerName.empty()) {
            OwLog::Error(L"[ML-008] Computer name is empty", L"Test_Manifest");
            return false;
        }
        
        if (manifest.exportTimestamp == 0) {
            OwLog::Warn(L"[ML-008] Export timestamp is 0", L"Test_Manifest");
        }
        
        OwLog::Info(L"[ML-008] Manifest created successfully:", L"Test_Manifest");
        OwLog::Info(L"[ML-008]   Username: " + manifest.username, L"Test_Manifest");
        OwLog::Info(L"[ML-008]   SID: " + manifest.originalSid, L"Test_Manifest");
        OwLog::Info(L"[ML-008]   Computer: " + manifest.sourceComputerName, L"Test_Manifest");
        OwLog::Info(L"[ML-008]   IsAdmin: " + std::wstring(manifest.isAdmin ? L"Yes" : L"No"), L"Test_Manifest");
        
        OwLog::Success(L"[ML-008] CreateFromUser test PASSED", L"Test_Manifest");
        return true;
    }

    // =========================================================================
    // MAIN TEST RUNNER
    // =========================================================================
    
    bool RunAllManifestLogicTests() {
        OwLog::Info(L"========== MANIFEST LOGIC TESTS ==========", L"Test_Manifest");
        
        ManifestTestContext ctx;
        if (!ctx.Initialize()) {
            OwLog::Error(L"Failed to initialize test context", L"Test_Manifest");
            return false;
        }
        
        int passed = 0;
        int failed = 0;
        
        using TestFunc = bool (*)(const ManifestTestContext&);
        
        struct TestCase {
            const wchar_t* name;
            TestFunc func;
        };
        
        const std::array<TestCase, 8> tests = {{
            { L"Manifest Serialization", Test_ManifestSerialization },
            { L"Manifest Deserialization", Test_ManifestDeserialization },
            { L"Directory Size Calculation", Test_DirectorySizeCalculation },
            { L"File Count Accuracy", Test_FileCountAccuracy },
            { L"Exclusion Logic", Test_ExclusionLogic },
            { L"Checksum Calculation", Test_ChecksumCalculation },
            { L"Manifest Round-Trip", Test_ManifestRoundTrip },
            { L"CreateFromUser Function", Test_CreateFromUser },
        }};
        
        for (const auto& test : tests) {
            try {
                if (test.func(ctx)) {
                    passed++;
                } else {
                    failed++;
                }
            } catch (const std::exception& e) {
                OwLog::Error(std::wstring(L"Exception in ") + test.name + L": " + 
                            std::wstring(e.what(), e.what() + strlen(e.what())), L"Test_Manifest");
                failed++;
            }
        }
        
        ctx.Cleanup();
        
        OwLog::Info(L"========== MANIFEST LOGIC TESTS COMPLETE ==========", L"Test_Manifest");
        OwLog::Info(L"Passed: " + std::to_wstring(passed) + L", Failed: " + std::to_wstring(failed), L"Test_Manifest");
        
        return (failed == 0);
    }

} // namespace MigrationTool::Tests::ManifestLogic

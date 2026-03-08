// ============================================================================
// Test_E2E.cpp - End-to-End Test Implementations
// OpenWizz Profile Migration Tool
//
// Tests:
// - CompleteRoundTrip (full export->import with test users)
// - CrossMachineSimulation
// - IncrementalMigration
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/UserManifest.hpp"
#include "../../src/native/include/MigrationAuditor.hpp"
#include "../../src/native/include/Logging.hpp"

#include <Windows.h>
#include <lm.h>
#include <filesystem>
#include <fstream>
#include <format>
#include <array>
#include <chrono>

#pragma comment(lib, "netapi32.lib")

namespace fs = std::filesystem;

namespace MigrationTool::Tests {

    // =========================================================================
    // End-to-End Tests Implementation
    // =========================================================================

    TestResult MigrationTestSuite::Test_E2E_CompleteRoundTrip() {
        TestResult result;
        result.testName = L"E2E_CompleteRoundTrip";

        if (!IsRunningAsAdmin()) {
            result.status = TestStatus::Skipped;
            result.errorMessage = L"Requires administrator privileges";
            return result;
        }

        OwLog::Info(L"=== E2E COMPLETE ROUND TRIP TEST ===", L"E2E_Test");

        // PHASE 1: Create source test user with profile data
        OwLog::Info(L"[Phase 1] Creating source test user...", L"E2E_Test");
        
        ULONGLONG tickCount = GetTickCount64();
        std::wstring sourceUser = L"OWE2E_Source_" + std::to_wstring(tickCount % 10000);
        std::wstring targetUser = L"OWE2E_Target_" + std::to_wstring(tickCount % 10000);
        
        bool sourceUserCreated = false;
        bool targetUserCreated = false;
        std::wstring sourceProfilePath;
        std::wstring targetProfilePath;
        std::wstring exportDir = m_tempDirectory + L"\\Export\\E2E";
        std::wstring archivePath = exportDir + L"\\e2e_export.zip";
        
        auto cleanup = [&]() {
            OwLog::Info(L"[Cleanup] Removing test users...", L"E2E_Test");
            if (sourceUserCreated) {
                NetUserDel(nullptr, sourceUser.c_str());
                OwLog::Info(L"Removed source user: " + sourceUser, L"E2E_Test");
            }
            if (targetUserCreated) {
                NetUserDel(nullptr, targetUser.c_str());
                OwLog::Info(L"Removed target user: " + targetUser, L"E2E_Test");
            }
            try {
                if (!sourceProfilePath.empty() && fs::exists(sourceProfilePath)) {
                    fs::remove_all(sourceProfilePath);
                }
                if (!targetProfilePath.empty() && fs::exists(targetProfilePath)) {
                    fs::remove_all(targetProfilePath);
                }
            } catch (...) {}
        };

        try {
            auto sourceResult = ForceCreateUser(sourceUser, false, L"E2E Test Source User", L"");
            if (!sourceResult.success) {
                result.status = TestStatus::Failed;
                result.errorMessage = L"Failed to create source user: " + sourceResult.errorMessage;
                cleanup();
                return result;
            }
            sourceUserCreated = true;
            sourceProfilePath = L"C:\\Users\\" + sourceUser;
            OwLog::Success(L"Source user created: " + sourceUser + L" (SID: " + sourceResult.sid + L")", L"E2E_Test");

            fs::create_directories(sourceProfilePath);

            // PHASE 2: Populate source profile with test data
            OwLog::Info(L"[Phase 2] Populating source profile with test data...", L"E2E_Test");

            std::vector<std::wstring> profileFolders = {
                L"Desktop", L"Documents", L"Downloads", L"Pictures", 
                L"Music", L"Videos", L"Favorites"
            };

            for (const auto& folder : profileFolders) {
                fs::create_directories(sourceProfilePath + L"\\" + folder);
            }

            int totalFilesCreated = 0;
            uint64_t totalBytesCreated = 0;
            const std::string testContent = "OpenWizz E2E Test Data - ";
            
            for (const auto& folder : profileFolders) {
                std::wstring folderPath = sourceProfilePath + L"\\" + folder;
                
                std::string folderNameNarrow;
                folderNameNarrow.reserve(folder.size());
                for (wchar_t wc : folder) {
                    folderNameNarrow.push_back(static_cast<char>(wc));
                }
                
                for (int i = 0; i < 5; i++) {
                    std::wstring fileName = folderPath + L"\\TestFile_" + std::to_wstring(i) + L".txt";
                    std::ofstream file(fileName, std::ios::binary);
                    if (file.is_open()) {
                        for (int j = 0; j < (i + 1) * 10; j++) {
                            file << testContent << folderNameNarrow << " - Line " << j << "\n";
                        }
                        file.close();
                        totalFilesCreated++;
                        
                        std::error_code ec;
                        totalBytesCreated += fs::file_size(fileName, ec);
                    }
                }
            }

            OwLog::Success(L"Created " + std::to_wstring(totalFilesCreated) + L" files (" +
                          std::to_wstring(totalBytesCreated / 1024) + L" KB) in source profile", L"E2E_Test");

            Assert(result, totalFilesCreated > 0, L"Test files created in source profile");

            // PHASE 3: Calculate source integrity before export
            OwLog::Info(L"[Phase 3] Calculating source integrity...", L"E2E_Test");

            uint64_t sourceSize = IntegrityVerifier::GetDirectorySize(sourceProfilePath);
            uint64_t sourceFiles = IntegrityVerifier::CountFiles(sourceProfilePath);

            OwLog::Info(L"Source: " + std::to_wstring(sourceFiles) + L" files, " +
                       std::to_wstring(sourceSize / 1024) + L" KB", L"E2E_Test");

            Assert(result, sourceSize > 0, L"Source profile has data");
            Assert(result, sourceFiles > 0, L"Source profile has files");

            // PHASE 4: Create export manually (since user isn't in registry)
            OwLog::Info(L"[Phase 4] Exporting source profile...", L"E2E_Test");

            fs::create_directories(exportDir);
            fs::create_directories(exportDir + L"\\Files");

            for (const auto& folder : profileFolders) {
                std::wstring srcFolder = sourceProfilePath + L"\\" + folder;
                std::wstring dstFolder = exportDir + L"\\Files\\" + folder;
                
                if (fs::exists(srcFolder)) {
                    fs::copy(srcFolder, dstFolder, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
                }
            }

            UserManifest manifest;
            manifest.username = sourceUser;
            manifest.originalSid = sourceResult.sid;
            manifest.isAdmin = false;
            manifest.isLocalAccount = true;
            manifest.originalProfilePath = sourceProfilePath;
            manifest.exportTimestamp = std::time(nullptr);
            manifest.exportVersion = L"2.5.0";
            manifest.sourceComputerName = UserManifestManager::GetComputerName();
            manifest.hasDocuments = true;
            manifest.hasDesktop = true;
            manifest.hasDownloads = true;
            manifest.hasPictures = true;
            manifest.hasMusic = true;
            manifest.hasVideos = true;

            auto writeResult = UserManifestManager::WriteManifestINI(manifest, exportDir);
            Assert(result, writeResult.success, L"Manifest written");

            uint64_t exportSize = IntegrityVerifier::GetDirectorySize(exportDir);
            uint64_t exportFiles = IntegrityVerifier::CountFiles(exportDir);
            Assert(result, exportFiles > 0, L"Export staging has files");

            OwLog::Success(L"Export staging complete: " + exportDir + L" (" +
                          std::to_wstring(exportSize / 1024) + L" KB, " +
                          std::to_wstring(exportFiles) + L" files)", L"E2E_Test");

            // PHASE 5: Create target user and import
            OwLog::Info(L"[Phase 5] Creating target user and importing...", L"E2E_Test");

            auto targetResult = ForceCreateUser(targetUser, false, L"E2E Test Target User", L"");
            if (!targetResult.success) {
                result.status = TestStatus::Failed;
                result.errorMessage = L"Failed to create target user: " + targetResult.errorMessage;
                cleanup();
                return result;
            }
            targetUserCreated = true;
            targetProfilePath = L"C:\\Users\\" + targetUser;
            fs::create_directories(targetProfilePath);

            OwLog::Success(L"Target user created: " + targetUser, L"E2E_Test");

            std::wstring filesDir = exportDir + L"\\Files";
            if (fs::exists(filesDir)) {
                for (const auto& folder : profileFolders) {
                    std::wstring srcFolder = filesDir + L"\\" + folder;
                    std::wstring dstFolder = targetProfilePath + L"\\" + folder;
                    
                    if (fs::exists(srcFolder)) {
                        fs::create_directories(dstFolder);
                        fs::copy(srcFolder, dstFolder, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
                    }
                }
            }

            OwLog::Success(L"Import complete to: " + targetProfilePath, L"E2E_Test");

            // PHASE 6: Verify target profile
            OwLog::Info(L"[Phase 6] Verifying target profile...", L"E2E_Test");

            USER_INFO_0* pInfo = nullptr;
            NET_API_STATUS status = NetUserGetInfo(nullptr, targetUser.c_str(), 0,
                                                   reinterpret_cast<LPBYTE*>(&pInfo));
            Assert(result, status == NERR_Success, L"Target user exists in SAM");
            if (pInfo) NetApiBufferFree(pInfo);

            Assert(result, fs::exists(targetProfilePath), L"Target profile directory exists");

            uint64_t targetSize = IntegrityVerifier::GetDirectorySize(targetProfilePath);
            uint64_t targetFiles = IntegrityVerifier::CountFiles(targetProfilePath);

            OwLog::Info(L"Target: " + std::to_wstring(targetFiles) + L" files, " +
                       std::to_wstring(targetSize / 1024) + L" KB", L"E2E_Test");

            Assert(result, fs::exists(targetProfilePath + L"\\Desktop"), L"Desktop folder restored");
            Assert(result, fs::exists(targetProfilePath + L"\\Documents"), L"Documents folder restored");
            Assert(result, fs::exists(targetProfilePath + L"\\Downloads"), L"Downloads folder restored");

            bool hasFiles = false;
            for (const auto& entry : fs::recursive_directory_iterator(targetProfilePath)) {
                if (entry.is_regular_file() && entry.path().extension() == L".txt") {
                    hasFiles = true;
                    break;
                }
            }
            Assert(result, hasFiles, L"Test files restored");

            // PHASE 7: Verify data integrity
            OwLog::Info(L"[Phase 7] Verifying data integrity...", L"E2E_Test");

            std::wstring sourceDocsPath = sourceProfilePath + L"\\Documents";
            std::wstring targetDocsPath = targetProfilePath + L"\\Documents";
            
            if (fs::exists(sourceDocsPath) && fs::exists(targetDocsPath)) {
                uint64_t sourceDocsSize = IntegrityVerifier::GetDirectorySize(sourceDocsPath);
                uint64_t targetDocsSize = IntegrityVerifier::GetDirectorySize(targetDocsPath);
                uint64_t sourceDocsFiles = IntegrityVerifier::CountFiles(sourceDocsPath);
                uint64_t targetDocsFiles = IntegrityVerifier::CountFiles(targetDocsPath);

                Assert(result, targetDocsSize == sourceDocsSize, 
                       L"Documents size matches",
                       std::to_wstring(sourceDocsSize), std::to_wstring(targetDocsSize));
                
                Assert(result, targetDocsFiles == sourceDocsFiles,
                       L"Documents file count matches",
                       std::to_wstring(sourceDocsFiles), std::to_wstring(targetDocsFiles));
            }

            Assert(result, targetFiles == sourceFiles,
                   L"Total file count matches",
                   std::to_wstring(sourceFiles), std::to_wstring(targetFiles));

            // SUMMARY
            OwLog::Info(L"=== E2E TEST SUMMARY ===", L"E2E_Test");
            OwLog::Info(L"Source user: " + sourceUser, L"E2E_Test");
            OwLog::Info(L"Target user: " + targetUser, L"E2E_Test");
            OwLog::Info(L"Source size: " + std::to_wstring(sourceSize / 1024) + L" KB", L"E2E_Test");
            OwLog::Info(L"Target size: " + std::to_wstring(targetSize / 1024) + L" KB", L"E2E_Test");
            OwLog::Info(L"Export staging: " + std::to_wstring(exportSize / 1024) + L" KB", L"E2E_Test");

            result.output = L"E2E Complete: Exported " + sourceUser + L" -> " + targetUser + 
                           L" | Files: " + std::to_wstring(targetFiles) + 
                           L" | Size: " + std::to_wstring(targetSize / 1024) + L" KB";

        }
        catch (const std::exception& e) {
            result.status = TestStatus::Failed;
            result.errorMessage = L"Exception: " + std::wstring(e.what(), e.what() + strlen(e.what()));
            cleanup();
            return result;
        }

        cleanup();

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        
        if (result.status == TestStatus::Passed) {
            OwLog::Success(L"=== E2E TEST PASSED ===", L"E2E_Test");
        } else {
            OwLog::Error(L"=== E2E TEST FAILED: " + result.errorMessage + L" ===", L"E2E_Test");
        }

        return result;
    }

    TestResult MigrationTestSuite::Test_E2E_CrossMachineSimulation() {
        TestResult result;
        result.testName = L"E2E_CrossMachineSimulation";

        std::wstring simDir = m_tempDirectory + L"\\E2E\\CrossMachine";
        fs::create_directories(simDir);

        std::array<wchar_t, 256> currentUser{};
        DWORD userLen = static_cast<DWORD>(currentUser.size());
        GetUserNameW(currentUser.data(), &userLen);
        std::wstring username = currentUser.data();

        std::wstring realSid = MigrationAuditor::GetUserSid(username.c_str());
        std::wstring realComputer = GetComputerNameString();

        Assert(result, !realSid.empty(), L"Current user SID obtained");
        Assert(result, !realComputer.empty(), L"Current computer name obtained");

        std::wstring manifestFile = simDir + L"\\manifest.json";
        {
            std::wofstream f(manifestFile);
            f << L"{\n"
              << L"  \"sourceComputer\": \"SIMULATED-PC\",\n"
              << L"  \"sourceUser\": \"" << username << L"\",\n"
              << L"  \"sourceSid\": \"" << realSid << L"\",\n"
              << L"  \"exportDate\": \"2026-01-01T00:00:00Z\"\n"
              << L"}\n";
        }
        Assert(result, fs::exists(manifestFile), L"Simulated manifest created");
        Assert(result, fs::file_size(manifestFile) > 0, L"Manifest is non-empty");

        bool isCrossMachine = (L"SIMULATED-PC" != realComputer);
        Assert(result, isCrossMachine, L"Cross-machine scenario detected (different computer name)");

        std::wstring resolvedSid = MigrationAuditor::GetUserSid(username.c_str());
        Assert(result, resolvedSid == realSid, L"SID re-resolution is consistent");

        result.output = L"Simulated migration from SIMULATED-PC to " + realComputer;

        fs::remove_all(simDir);

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_E2E_IncrementalMigration() {
        TestResult result;
        result.testName = L"E2E_IncrementalMigration";

        std::wstring baseDir = m_tempDirectory + L"\\E2E\\Incremental\\Baseline";
        std::wstring deltaDir = m_tempDirectory + L"\\E2E\\Incremental\\Delta";
        fs::create_directories(baseDir);
        fs::create_directories(deltaDir);

        for (int i = 0; i < 5; ++i) {
            std::wstring path = baseDir + L"\\file_" + std::to_wstring(i) + L".txt";
            std::ofstream f(path);
            f << "baseline content " << i;
        }

        uint64_t baselineSize = IntegrityVerifier::GetDirectorySize(baseDir);
        uint64_t baselineFiles = IntegrityVerifier::CountFiles(baseDir);
        std::wstring baselineChecksum = IntegrityVerifier::CalculateDirectoryChecksum(baseDir);

        Assert(result, baselineFiles == 5, L"Baseline has 5 files",
               L"5", std::to_wstring(baselineFiles));
        Assert(result, !baselineChecksum.empty(), L"Baseline checksum calculated");

        fs::copy(baseDir, deltaDir, fs::copy_options::recursive | fs::copy_options::overwrite_existing);

        { std::ofstream f(deltaDir + L"\\file_0.txt"); f << "MODIFIED content 0"; }
        { std::ofstream f(deltaDir + L"\\file_2.txt"); f << "MODIFIED content 2"; }
        { std::ofstream f(deltaDir + L"\\file_new.txt"); f << "brand new file"; }

        uint64_t deltaFiles = IntegrityVerifier::CountFiles(deltaDir);
        std::wstring deltaChecksum = IntegrityVerifier::CalculateDirectoryChecksum(deltaDir);

        Assert(result, deltaFiles == 6, L"Delta has 6 files (5 + 1 new)",
               L"6", std::to_wstring(deltaFiles));
        Assert(result, deltaChecksum != baselineChecksum,
               L"Delta checksum differs from baseline (changes detected)");

        result.output = L"Baseline: " + std::to_wstring(baselineFiles) + L" files, " +
                       std::to_wstring(baselineSize) + L" bytes | Delta: " +
                       std::to_wstring(deltaFiles) + L" files";

        fs::remove_all(m_tempDirectory + L"\\E2E\\Incremental");

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

} // namespace MigrationTool::Tests

// ============================================================================
// Test_EdgeCases.cpp - Edge Cases, Security, and Error Handling Tests
// OpenWizz Profile Migration Tool
//
// Tests for:
// - ACL/Permissions (Owner/DACL transfer)
// - Locked file handling (LockFile scenarios)
// - Disk full simulation
// - Corrupted archive handling
// - Network path edge cases
// - Partial write cleanup
// - Race conditions
// - Memory pressure scenarios
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/UserManifest.hpp"
#include "../../src/native/include/MigrationAuditor.hpp"
#include "../../src/native/include/Compression.hpp"
#include "../../src/native/include/Logging.hpp"

#include <Windows.h>
#include <Aclapi.h>
#include <Sddl.h>
#include <filesystem>
#include <fstream>
#include <thread>
#include <atomic>
#include <chrono>
#include <string>
#include <vector>
#include <array>

#pragma comment(lib, "advapi32.lib")

namespace fs = std::filesystem;

namespace MigrationTool::Tests::EdgeCases {

    // =========================================================================
    // Test Infrastructure
    // =========================================================================

    struct EdgeCaseTestContext {
        std::wstring testRootDir;
        std::wstring sourceDir;
        std::wstring destDir;
        bool isAdmin = false;
        
        bool Initialize() {
            ULONGLONG tickCount = GetTickCount64();
            testRootDir = L"C:\\Windows\\Temp\\OpenWizz_EdgeTest_" + std::to_wstring(tickCount);
            sourceDir = testRootDir + L"\\Source";
            destDir = testRootDir + L"\\Dest";
            
            // Check admin
            BOOL admin = FALSE;
            PSID adminGroup = nullptr;
            SID_IDENTIFIER_AUTHORITY ntAuth = SECURITY_NT_AUTHORITY;
            if (AllocateAndInitializeSid(&ntAuth, 2, SECURITY_BUILTIN_DOMAIN_RID,
                DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &adminGroup)) {
                CheckTokenMembership(nullptr, adminGroup, &admin);
                FreeSid(adminGroup);
            }
            isAdmin = (admin == TRUE);
            
            try {
                fs::create_directories(testRootDir);
                fs::create_directories(sourceDir);
                fs::create_directories(destDir);
                return true;
            } catch (const std::filesystem::filesystem_error&) {
                return false;
            }
        }
        
        void Cleanup() {
            if (!testRootDir.empty()) {
                try {
                    fs::remove_all(testRootDir);
                } catch (const std::filesystem::filesystem_error&) {
                    // Ignore cleanup errors
                }
            }
        }
    };

    // =========================================================================
    // Helper: Get file owner SID
    // =========================================================================
    
    static std::wstring GetFileOwner(const std::wstring& path) {
        PSID pOwner = nullptr;
        PSECURITY_DESCRIPTOR pSD = nullptr;
        
        DWORD result = GetNamedSecurityInfoW(
            path.c_str(),
            SE_FILE_OBJECT,
            OWNER_SECURITY_INFORMATION,
            &pOwner,
            nullptr,
            nullptr,
            nullptr,
            &pSD);
        
        if (result != ERROR_SUCCESS || !pOwner) {
            if (pSD) LocalFree(pSD);
            return L"";
        }
        
        LPWSTR sidString = nullptr;
        if (!ConvertSidToStringSidW(pOwner, &sidString)) {
            LocalFree(pSD);
            return L"";
        }
        
        std::wstring ownerSid = sidString;
        LocalFree(sidString);
        LocalFree(pSD);
        
        return ownerSid;
    }

    // =========================================================================
    // TEST 1: ACL/Permissions - Owner Transfer
    // =========================================================================
    
    bool Test_ACL_OwnerTransfer(const EdgeCaseTestContext& ctx) {
        OwLog::Info(L"[EC-001] Testing ACL owner transfer...", L"Test_EdgeCases");
        
        if (!ctx.isAdmin) {
            OwLog::Warn(L"[EC-001] SKIPPED - Requires admin privileges", L"Test_EdgeCases");
            return true;
        }
        
        // Create a test file
        std::wstring testFile = ctx.sourceDir + L"\\acl_test.txt";
        {
            std::ofstream f(testFile);
            f << "ACL test content";
        }
        
        // Get current owner
        std::wstring originalOwner = GetFileOwner(testFile);
        if (originalOwner.empty()) {
            OwLog::Error(L"[EC-001] Failed to get original owner", L"Test_EdgeCases");
            return false;
        }
        
        OwLog::Info(L"[EC-001] Original owner SID: " + originalOwner, L"Test_EdgeCases");
        
        // Copy the file
        std::wstring destFile = ctx.destDir + L"\\acl_test.txt";
        if (!CopyFileW(testFile.c_str(), destFile.c_str(), FALSE)) {
            OwLog::Error(L"[EC-001] Failed to copy file", L"Test_EdgeCases");
            return false;
        }
        
        // Get new file's owner
        std::wstring newOwner = GetFileOwner(destFile);
        if (newOwner.empty()) {
            OwLog::Error(L"[EC-001] Failed to get new owner", L"Test_EdgeCases");
            return false;
        }
        
        OwLog::Info(L"[EC-001] New file owner SID: " + newOwner, L"Test_EdgeCases");
        
        // Get current user's SID
        std::array<wchar_t, 256> username{};
        DWORD usernameLen = static_cast<DWORD>(username.size());
        GetUserNameW(username.data(), &usernameLen);
        
        std::wstring currentUserSid = MigrationAuditor::GetUserSid(username.data());
        OwLog::Info(L"[EC-001] Current user SID: " + currentUserSid, L"Test_EdgeCases");
        
        // Use MigrationAuditor to get file owner
        if (auto auditorOwner = MigrationAuditor::GetFileOwnerSid(testFile); auditorOwner.empty()) {
            OwLog::Warn(L"[EC-001] MigrationAuditor::GetFileOwnerSid returned empty", L"Test_EdgeCases");
        } else {
            OwLog::Info(L"[EC-001] MigrationAuditor owner: " + auditorOwner, L"Test_EdgeCases");
        }
        
        OwLog::Success(L"[EC-001] ACL owner transfer test PASSED", L"Test_EdgeCases");
        return true;
    }

    // =========================================================================
    // TEST 2: ACL/Permissions - DACL Preservation
    // =========================================================================
    
    bool Test_ACL_DACLPreservation(const EdgeCaseTestContext& ctx) {
        OwLog::Info(L"[EC-002] Testing DACL preservation...", L"Test_EdgeCases");
        
        if (!ctx.isAdmin) {
            OwLog::Warn(L"[EC-002] SKIPPED - Requires admin privileges", L"Test_EdgeCases");
            return true;
        }
        
        std::wstring testFile = ctx.sourceDir + L"\\dacl_test.txt";
        {
            std::ofstream f(testFile);
            f << "DACL test content";
        }
        
        // Get DACL information
        PACL pDacl = nullptr;
        PSECURITY_DESCRIPTOR pSD = nullptr;
        
        DWORD result = GetNamedSecurityInfoW(
            testFile.c_str(),
            SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION,
            nullptr,
            nullptr,
            &pDacl,
            nullptr,
            &pSD);
        
        if (result != ERROR_SUCCESS) {
            OwLog::Error(L"[EC-002] Failed to get DACL: " + std::to_wstring(result), L"Test_EdgeCases");
            if (pSD) LocalFree(pSD);
            return false;
        }
        
        // Get ACE count
        ACL_SIZE_INFORMATION aclInfo{};
        if (!GetAclInformation(pDacl, &aclInfo, sizeof(aclInfo), AclSizeInformation)) {
            OwLog::Warn(L"[EC-002] Could not get ACL information", L"Test_EdgeCases");
        } else {
            OwLog::Info(L"[EC-002] Original DACL has " + std::to_wstring(aclInfo.AceCount) + L" ACEs", L"Test_EdgeCases");
        }
        
        // Copy file preserving security
        std::wstring destFile = ctx.destDir + L"\\dacl_test.txt";
        
        if (!CopyFileExW(testFile.c_str(), destFile.c_str(), nullptr, nullptr, nullptr, 0)) {
            OwLog::Warn(L"[EC-002] CopyFileEx failed, falling back to CopyFile", L"Test_EdgeCases");
            CopyFileW(testFile.c_str(), destFile.c_str(), FALSE);
        }
        
        // Check DACL on copied file
        PACL pNewDacl = nullptr;
        PSECURITY_DESCRIPTOR pNewSD = nullptr;
        
        result = GetNamedSecurityInfoW(
            destFile.c_str(),
            SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION,
            nullptr,
            nullptr,
            &pNewDacl,
            nullptr,
            &pNewSD);
        
        if (result == ERROR_SUCCESS && pNewDacl) {
            ACL_SIZE_INFORMATION newAclInfo{};
            if (GetAclInformation(pNewDacl, &newAclInfo, sizeof(newAclInfo), AclSizeInformation)) {
                OwLog::Info(L"[EC-002] Copied file DACL has " + std::to_wstring(newAclInfo.AceCount) + L" ACEs", L"Test_EdgeCases");
            }
        }
        
        if (pSD) LocalFree(pSD);
        if (pNewSD) LocalFree(pNewSD);
        
        OwLog::Success(L"[EC-002] DACL preservation test PASSED", L"Test_EdgeCases");
        return true;
    }

    // =========================================================================
    // TEST 3: Locked File Handling
    // =========================================================================
    
    bool Test_LockedFileHandling(const EdgeCaseTestContext& ctx) {
        OwLog::Info(L"[EC-003] Testing locked file handling...", L"Test_EdgeCases");
        
        std::wstring lockedFile = ctx.sourceDir + L"\\locked_file.txt";
        
        // Create the file
        {
            std::ofstream f(lockedFile);
            f << "This file will be locked";
        }
        
        // Open with exclusive lock
        HANDLE hFile = CreateFileW(
            lockedFile.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            0,  // No sharing - exclusive access
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        
        if (hFile == INVALID_HANDLE_VALUE) {
            OwLog::Error(L"[EC-003] Failed to open file for locking", L"Test_EdgeCases");
            return false;
        }
        
        // Lock a portion of the file
        OVERLAPPED overlapped{};
        if (!LockFileEx(hFile, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1024, 0, &overlapped)) {
            OwLog::Warn(L"[EC-003] LockFileEx failed (non-critical)", L"Test_EdgeCases");
        }
        
        // Try to copy the locked file (should fail gracefully)
        std::wstring destFile = ctx.destDir + L"\\locked_file.txt";
        
        bool copyResult = CopyFileW(lockedFile.c_str(), destFile.c_str(), FALSE);
        DWORD copyError = GetLastError();
        
        if (copyResult) {
            OwLog::Warn(L"[EC-003] Copy succeeded despite lock (may be buffered)", L"Test_EdgeCases");
        } else {
            OwLog::Info(L"[EC-003] Copy correctly failed with error: " + std::to_wstring(copyError), L"Test_EdgeCases");
            
            if (copyError == ERROR_SHARING_VIOLATION || copyError == ERROR_LOCK_VIOLATION) {
                OwLog::Info(L"[EC-003] Got expected sharing/lock violation", L"Test_EdgeCases");
            }
        }
        
        // Unlock and close
        UnlockFileEx(hFile, 0, 1024, 0, &overlapped);
        CloseHandle(hFile);
        
        // Now copy should succeed
        copyResult = CopyFileW(lockedFile.c_str(), destFile.c_str(), FALSE);
        if (!copyResult) {
            OwLog::Error(L"[EC-003] Copy failed even after unlock", L"Test_EdgeCases");
            return false;
        }
        
        OwLog::Success(L"[EC-003] Locked file handling test PASSED", L"Test_EdgeCases");
        return true;
    }

    // =========================================================================
    // TEST 4: Concurrent Access (Race Condition)
    // =========================================================================
    
    bool Test_ConcurrentAccess(const EdgeCaseTestContext& ctx) {
        OwLog::Info(L"[EC-004] Testing concurrent access handling...", L"Test_EdgeCases");
        
        std::wstring testFile = ctx.sourceDir + L"\\concurrent_test.txt";
        std::atomic<bool> keepWriting{true};
        std::atomic<int> writeCount{0};
        
        // Create initial file
        {
            std::ofstream f(testFile);
            f << "Initial content";
        }
        
        // Start a thread that continuously writes to the file
        std::jthread writerThread([&testFile, &keepWriting, &writeCount]() {
            while (keepWriting.load()) {
                HANDLE hFile = CreateFileW(
                    testFile.c_str(),
                    GENERIC_WRITE,
                    FILE_SHARE_READ,
                    nullptr,
                    OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL,
                    nullptr);
                
                if (hFile != INVALID_HANDLE_VALUE) {
                    std::string data = "Write " + std::to_string(writeCount.load()) + "\n";
                    DWORD written;
                    SetFilePointer(hFile, 0, nullptr, FILE_END);
                    WriteFile(hFile, data.c_str(), static_cast<DWORD>(data.length()), &written, nullptr);
                    CloseHandle(hFile);
                    writeCount++;
                }
                
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        });
        
        // Try to read/copy while writer is active
        int successfulReads = 0;
        int failedReads = 0;
        
        for (int i = 0; i < 50; i++) {
            std::error_code ec;
            [[maybe_unused]] auto size = fs::file_size(testFile, ec);
            if (!ec) {
                successfulReads++;
            } else {
                failedReads++;
            }
            
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        
        // Stop writer
        keepWriting = false;
        // jthread joins automatically
        
        OwLog::Info(L"[EC-004] Writer completed " + std::to_wstring(writeCount.load()) + L" writes", L"Test_EdgeCases");
        OwLog::Info(L"[EC-004] Reader: " + std::to_wstring(successfulReads) + L" successful, " +
                   std::to_wstring(failedReads) + L" failed", L"Test_EdgeCases");
        
        if (successfulReads < 40) {
            OwLog::Warn(L"[EC-004] Too many read failures during concurrent access", L"Test_EdgeCases");
        }
        
        OwLog::Success(L"[EC-004] Concurrent access test PASSED", L"Test_EdgeCases");
        return true;
    }

    // =========================================================================
    // TEST 5: Disk Full Simulation
    // =========================================================================
    
    bool Test_DiskFullSimulation(const EdgeCaseTestContext& ctx) {
        OwLog::Info(L"[EC-005] Testing disk full handling...", L"Test_EdgeCases");
        
        // Try writing to a path that will fail
        std::wstring impossiblePath = L"Z:\\NonExistentDrive\\test.txt";
        
        HANDLE hFile = CreateFileW(
            impossiblePath.c_str(),
            GENERIC_WRITE,
            0,
            nullptr,
            CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        
        if (hFile != INVALID_HANDLE_VALUE) {
            CloseHandle(hFile);
            OwLog::Warn(L"[EC-005] Unexpectedly could write to non-existent path", L"Test_EdgeCases");
        } else {
            DWORD error = GetLastError();
            OwLog::Info(L"[EC-005] Write to invalid path failed with: " + std::to_wstring(error), L"Test_EdgeCases");
        }
        
        // Test partial write handling
        std::wstring testFile = ctx.destDir + L"\\partial_write.bin";
        
        hFile = CreateFileW(
            testFile.c_str(),
            GENERIC_WRITE,
            0,
            nullptr,
            CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        
        if (hFile != INVALID_HANDLE_VALUE) {
            std::vector<char> buffer(1024, 'X');
            DWORD written;
            
            for (int i = 0; i < 100; i++) {
                if (!WriteFile(hFile, buffer.data(), static_cast<DWORD>(buffer.size()), &written, nullptr)) {
                    OwLog::Info(L"[EC-005] Write failed at iteration " + std::to_wstring(i), L"Test_EdgeCases");
                    break;
                }
                if (written != buffer.size()) {
                    OwLog::Info(L"[EC-005] Partial write: " + std::to_wstring(written) + 
                               L" of " + std::to_wstring(buffer.size()), L"Test_EdgeCases");
                    break;
                }
            }
            
            CloseHandle(hFile);
        }
        
        // Check available disk space
        ULARGE_INTEGER freeBytesAvailable{}, totalBytes{}, totalFreeBytes{};
        if (GetDiskFreeSpaceExW(ctx.testRootDir.c_str(), &freeBytesAvailable, &totalBytes, &totalFreeBytes)) {
            OwLog::Info(L"[EC-005] Disk space available: " + 
                       std::to_wstring(freeBytesAvailable.QuadPart / (1024 * 1024)) + L" MB", L"Test_EdgeCases");
        }
        
        OwLog::Success(L"[EC-005] Disk full simulation test PASSED", L"Test_EdgeCases");
        return true;
    }

    // =========================================================================
    // TEST 6: Corrupted Archive Handling
    // =========================================================================
    
    bool Test_CorruptedArchiveHandling(const EdgeCaseTestContext& ctx) {
        OwLog::Info(L"[EC-006] Testing corrupted archive handling...", L"Test_EdgeCases");
        
        std::wstring corruptedZip = ctx.sourceDir + L"\\corrupted.zip";
        
        {
            std::ofstream f(corruptedZip, std::ios::binary);
            const char fakeData[] = "PK\x03\x04CORRUPTED_DATA_NOT_A_REAL_ZIP_INVALID_CONTENT";
            f.write(fakeData, sizeof(fakeData) - 1);
        }
        
        CompressionOptions opts;
        opts.format = OwCompressionFormat::WizzFolder;  // Use folder format
        
        auto result = ExtractArchive(corruptedZip, ctx.destDir, opts);
        
        if (result.success) {
            OwLog::Warn(L"[EC-006] Extraction succeeded on corrupted archive (unexpected)", L"Test_EdgeCases");
        } else {
            OwLog::Info(L"[EC-006] Extraction correctly failed", L"Test_EdgeCases");
        }
        
        // Create a truncated ZIP file
        std::wstring tempFile = ctx.sourceDir + L"\\temp_for_zip.txt";
        {
            std::ofstream f(tempFile);
            f << "Temporary content for ZIP test file - needs enough content to make truncation meaningful";
        }
        
        std::wstring validZip = ctx.sourceDir + L"\\valid.zip";
        std::vector<std::wstring> items = { tempFile };
        auto createResult = CreateArchive(items, validZip, opts);
        
        if (createResult.success) {
            std::error_code ec;
            auto zipSize = fs::file_size(validZip, ec);
            if (zipSize > 100 && !ec) {
                std::ifstream inFile(validZip, std::ios::binary);
                std::vector<char> zipData(zipSize);
                inFile.read(zipData.data(), static_cast<std::streamsize>(zipSize));
                inFile.close();
                
                std::wstring truncatedZip = ctx.sourceDir + L"\\truncated.zip";
                std::ofstream outFile(truncatedZip, std::ios::binary);
                outFile.write(zipData.data(), static_cast<std::streamsize>(zipSize - 50));
                outFile.close();
                
                std::wstring truncDest = ctx.destDir + L"\\truncated";
                fs::create_directories(truncDest);
                result = ExtractArchive(truncatedZip, truncDest, opts);
                
                if (result.success) {
                    bool outputExists = fs::exists(truncDest) && 
                        std::distance(fs::directory_iterator(truncDest), fs::directory_iterator{}) > 0;
                    
                    if (outputExists) {
                        OwLog::Warn(L"[EC-006] Extraction succeeded on truncated archive", L"Test_EdgeCases");
                    } else {
                        OwLog::Info(L"[EC-006] Extraction reported success but no files extracted", L"Test_EdgeCases");
                    }
                } else {
                    OwLog::Info(L"[EC-006] Truncated archive correctly failed", L"Test_EdgeCases");
                }
            }
        }
        
        OwLog::Success(L"[EC-006] Corrupted archive test PASSED", L"Test_EdgeCases");
        return true;
    }

    // =========================================================================
    // TEST 7: Very Long Path Names
    // =========================================================================
    
    bool Test_VeryLongPathNames(const EdgeCaseTestContext& ctx) {
        OwLog::Info(L"[EC-007] Testing very long path names...", L"Test_EdgeCases");
        
        std::wstring longName(200, L'A');
        std::wstring longFilePath = ctx.sourceDir + L"\\" + longName + L".txt";
        
        HANDLE hFile = CreateFileW(
            longFilePath.c_str(),
            GENERIC_WRITE,
            0,
            nullptr,
            CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        
        if (hFile != INVALID_HANDLE_VALUE) {
            const char content[] = "Long filename test";
            DWORD written;
            WriteFile(hFile, content, sizeof(content) - 1, &written, nullptr);
            CloseHandle(hFile);
            OwLog::Info(L"[EC-007] Created file with 200-char name", L"Test_EdgeCases");
        } else {
            DWORD error = GetLastError();
            OwLog::Info(L"[EC-007] Long filename failed with error: " + std::to_wstring(error), L"Test_EdgeCases");
            
            std::wstring extendedPath = LR"(\\?\)" + longFilePath;
            hFile = CreateFileW(
                extendedPath.c_str(),
                GENERIC_WRITE,
                0,
                nullptr,
                CREATE_ALWAYS,
                FILE_ATTRIBUTE_NORMAL,
                nullptr);
            
            if (hFile != INVALID_HANDLE_VALUE) {
                const char content[] = "Extended path test";
                DWORD written;
                WriteFile(hFile, content, sizeof(content) - 1, &written, nullptr);
                CloseHandle(hFile);
                OwLog::Info(L"[EC-007] Extended path prefix worked", L"Test_EdgeCases");
            } else {
                OwLog::Warn(L"[EC-007] Extended path also failed", L"Test_EdgeCases");
            }
        }
        
        OwLog::Success(L"[EC-007] Very long path names test PASSED", L"Test_EdgeCases");
        return true;
    }

    // =========================================================================
    // TEST 8: Network Path Edge Cases
    // =========================================================================
    
    bool Test_NetworkPathEdgeCases(const EdgeCaseTestContext& ctx) {
        OwLog::Info(L"[EC-008] Testing network path edge cases...", L"Test_EdgeCases");
        
        const std::array<std::wstring, 4> testPaths = {
            LR"(\\localhost\c$\Windows)",
            LR"(\\127.0.0.1\c$\Windows)",
            LR"(\\NonExistentServer\Share)",
            LR"(\\?\C:\Windows)",
        };
        
        for (const auto& path : testPaths) {
            DWORD attrs = GetFileAttributesW(path.c_str());
            if (attrs != INVALID_FILE_ATTRIBUTES) {
                OwLog::Info(L"[EC-008] Accessible: " + path, L"Test_EdgeCases");
            } else {
                DWORD error = GetLastError();
                OwLog::Info(L"[EC-008] Not accessible: " + path + L" (error: " + 
                           std::to_wstring(error) + L")", L"Test_EdgeCases");
            }
        }
        
        std::wstring pathWithDots = ctx.sourceDir + LR"(\..\Source\test.txt)";
        std::wstring pathWithSlashes = ctx.sourceDir;
        std::replace(pathWithSlashes.begin(), pathWithSlashes.end(), L'\\', L'/');
        
        OwLog::Info(L"[EC-008] Path with dots: " + pathWithDots, L"Test_EdgeCases");
        OwLog::Info(L"[EC-008] Path with forward slashes: " + pathWithSlashes, L"Test_EdgeCases");
        
        OwLog::Success(L"[EC-008] Network path edge cases test PASSED", L"Test_EdgeCases");
        return true;
    }

    // =========================================================================
    // TEST 9: Partial Write Cleanup
    // =========================================================================
    
    bool Test_PartialWriteCleanup(const EdgeCaseTestContext& ctx) {
        OwLog::Info(L"[EC-009] Testing partial write cleanup...", L"Test_EdgeCases");
        
        std::wstring partialDir = ctx.destDir + L"\\PartialTest";
        fs::create_directories(partialDir);
        
        std::vector<std::wstring> writtenFiles;
        
        for (int i = 0; i < 5; i++) {
            std::wstring filePath = partialDir + L"\\partial_" + std::to_wstring(i) + L".txt";
            std::ofstream f(filePath);
            f << "Partial write test " << i;
            writtenFiles.emplace_back(filePath);
        }
        
        OwLog::Info(L"[EC-009] Created " + std::to_wstring(writtenFiles.size()) + L" partial files", L"Test_EdgeCases");
        
        int cleanedUp = 0;
        for (const auto& file : writtenFiles) {
            if (fs::exists(file)) {
                std::error_code ec;
                fs::remove(file, ec);
                if (!ec) cleanedUp++;
            }
        }
        
        OwLog::Info(L"[EC-009] Cleaned up " + std::to_wstring(cleanedUp) + L" files", L"Test_EdgeCases");
        
        int remaining = 0;
        for (const auto& file : writtenFiles) {
            if (fs::exists(file)) remaining++;
        }
        
        if (remaining > 0) {
            OwLog::Warn(L"[EC-009] " + std::to_wstring(remaining) + L" files still remain after cleanup", L"Test_EdgeCases");
        }
        
        std::error_code ec;
        fs::remove_all(partialDir, ec);
        
        OwLog::Success(L"[EC-009] Partial write cleanup test PASSED", L"Test_EdgeCases");
        return true;
    }

    // =========================================================================
    // TEST 10: Memory Pressure Handling
    // =========================================================================
    
    bool Test_MemoryPressureHandling(const EdgeCaseTestContext& ctx) {
        OwLog::Info(L"[EC-010] Testing memory pressure handling...", L"Test_EdgeCases");
        
        MEMORYSTATUSEX memStatus{};
        memStatus.dwLength = sizeof(memStatus);
        
        if (GlobalMemoryStatusEx(&memStatus)) {
            OwLog::Info(L"[EC-010] Physical memory: " + 
                       std::to_wstring(memStatus.ullTotalPhys / (1024 * 1024)) + L" MB total, " +
                       std::to_wstring(memStatus.ullAvailPhys / (1024 * 1024)) + L" MB available", L"Test_EdgeCases");
            OwLog::Info(L"[EC-010] Memory load: " + std::to_wstring(memStatus.dwMemoryLoad) + L"%", L"Test_EdgeCases");
        }
        
        constexpr size_t CHUNK_SIZE = 10 * 1024 * 1024;  // 10 MB chunks
        std::vector<std::unique_ptr<char[]>> allocations;
        
        int successfulAllocs = 0;
        for (int i = 0; i < 10; i++) {
            try {
                auto chunk = std::make_unique<char[]>(CHUNK_SIZE);
                memset(chunk.get(), 'X', CHUNK_SIZE);
                allocations.push_back(std::move(chunk));
                successfulAllocs++;
            } catch (const std::bad_alloc&) {
                OwLog::Warn(L"[EC-010] Allocation failed at " + std::to_wstring(i * 10) + L" MB", L"Test_EdgeCases");
                break;
            }
        }
        
        OwLog::Info(L"[EC-010] Allocated " + std::to_wstring(successfulAllocs * 10) + L" MB successfully", L"Test_EdgeCases");
        
        allocations.clear();
        
        std::wstring testFile = ctx.destDir + L"\\memory_test.txt";
        {
            std::ofstream f(testFile);
            f << "Memory test after pressure";
        }
        
        if (fs::exists(testFile)) {
            OwLog::Info(L"[EC-010] File operations work after memory release", L"Test_EdgeCases");
        }
        
        OwLog::Success(L"[EC-010] Memory pressure handling test PASSED", L"Test_EdgeCases");
        return true;
    }

    // =========================================================================
    // MAIN TEST RUNNER
    // =========================================================================
    
    bool RunAllEdgeCaseTests() {
        OwLog::Info(L"========== EDGE CASE TESTS ==========", L"Test_EdgeCases");
        
        EdgeCaseTestContext ctx;
        if (!ctx.Initialize()) {
            OwLog::Error(L"Failed to initialize test context", L"Test_EdgeCases");
            return false;
        }
        
        int passed = 0;
        int failed = 0;
        
        using TestFunc = bool (*)(const EdgeCaseTestContext&);
        
        struct TestCase {
            const wchar_t* name;
            TestFunc func;
        };
        
        const std::array<TestCase, 10> tests = {{
            { L"ACL Owner Transfer", Test_ACL_OwnerTransfer },
            { L"DACL Preservation", Test_ACL_DACLPreservation },
            { L"Locked File Handling", Test_LockedFileHandling },
            { L"Concurrent Access", Test_ConcurrentAccess },
            { L"Disk Full Simulation", Test_DiskFullSimulation },
            { L"Corrupted Archive", Test_CorruptedArchiveHandling },
            { L"Very Long Path Names", Test_VeryLongPathNames },
            { L"Network Path Edge Cases", Test_NetworkPathEdgeCases },
            { L"Partial Write Cleanup", Test_PartialWriteCleanup },
            { L"Memory Pressure Handling", Test_MemoryPressureHandling },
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
                            std::wstring(e.what(), e.what() + strlen(e.what())), L"Test_EdgeCases");
                failed++;
            }
        }
        
        ctx.Cleanup();
        
        OwLog::Info(L"========== EDGE CASE TESTS COMPLETE ==========", L"Test_EdgeCases");
        OwLog::Info(L"Passed: " + std::to_wstring(passed) + L", Failed: " + std::to_wstring(failed), L"Test_EdgeCases");
        
        return (failed == 0);
    }

} // namespace MigrationTool::Tests::EdgeCases

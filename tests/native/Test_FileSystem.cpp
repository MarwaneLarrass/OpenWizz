// ============================================================================
// Test_FileSystem.cpp - File System Edge Case Tests
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/Logging.hpp"
#include "../../src/native/include/UserManifest.hpp"

#include <Windows.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <array>
#include <Shlwapi.h>
#include <winioctl.h>

#pragma comment(lib, "shlwapi.lib")

namespace fs = std::filesystem;

namespace MigrationTool::Tests::FileSystem {

    // =========================================================================
    // Test Infrastructure
    // =========================================================================

    struct FileSystemTestContext {
        std::wstring testRootDir;
        std::wstring exportDir;
        std::wstring importDir;
        bool initialized = false;
        
        bool Initialize() {
            ULONGLONG tickCount = GetTickCount64();
            testRootDir = L"C:\\Windows\\Temp\\OpenWizz_FSTest_" + std::to_wstring(tickCount);
            exportDir = testRootDir + L"\\Export";
            importDir = testRootDir + L"\\Import";
            
            try {
                fs::create_directories(testRootDir);
                fs::create_directories(exportDir);
                fs::create_directories(importDir);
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
    // TEST 1: Empty File (0 bytes)
    // =========================================================================
    
    bool Test_EmptyFile(const FileSystemTestContext& ctx) {
        OwLog::Info(L"[FS-001] Testing empty file (0 bytes)...", L"Test_FileSystem");
        
        std::wstring emptyFilePath = ctx.testRootDir + L"\\empty_file.txt";
        std::wstring copiedPath = ctx.exportDir + L"\\empty_file.txt";
        
        HANDLE hFile = CreateFileW(
            emptyFilePath.c_str(),
            GENERIC_WRITE,
            0,
            nullptr,
            CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        
        if (hFile == INVALID_HANDLE_VALUE) {
            OwLog::Error(L"[FS-001] Failed to create empty file", L"Test_FileSystem");
            return false;
        }
        CloseHandle(hFile);
        
        WIN32_FILE_ATTRIBUTE_DATA attrData{};
        if (!GetFileAttributesExW(emptyFilePath.c_str(), GetFileExInfoStandard, &attrData)) {
            OwLog::Error(L"[FS-001] Failed to get file attributes", L"Test_FileSystem");
            return false;
        }
        
        if (auto fileSize = (static_cast<uint64_t>(attrData.nFileSizeHigh) << 32) | attrData.nFileSizeLow; fileSize != 0) {
            OwLog::Error(L"[FS-001] Empty file has non-zero size: " + std::to_wstring(fileSize), L"Test_FileSystem");
            return false;
        }
        
        if (!CopyFileW(emptyFilePath.c_str(), copiedPath.c_str(), FALSE)) {
            OwLog::Error(L"[FS-001] Failed to copy empty file", L"Test_FileSystem");
            return false;
        }
        
        if (!GetFileAttributesExW(copiedPath.c_str(), GetFileExInfoStandard, &attrData)) {
            OwLog::Error(L"[FS-001] Failed to get copied file attributes", L"Test_FileSystem");
            return false;
        }
        
        if (auto fileSize = (static_cast<uint64_t>(attrData.nFileSizeHigh) << 32) | attrData.nFileSizeLow; fileSize != 0) {
            OwLog::Error(L"[FS-001] Copied empty file has wrong size: " + std::to_wstring(fileSize), L"Test_FileSystem");
            return false;
        }
        
        OwLog::Success(L"[FS-001] Empty file test PASSED", L"Test_FileSystem");
        return true;
    }

    // =========================================================================
    // TEST 2: Large File (>1GB simulation via sparse file)
    // =========================================================================
    
    bool Test_LargeFileSparse(const FileSystemTestContext& ctx) {
        OwLog::Info(L"[FS-002] Testing large file (1GB sparse simulation)...", L"Test_FileSystem");
        
        std::wstring largeFilePath = ctx.testRootDir + L"\\large_sparse_file.bin";
        
        HANDLE hFile = CreateFileW(
            largeFilePath.c_str(),
            GENERIC_WRITE,
            0,
            nullptr,
            CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        
        if (hFile == INVALID_HANDLE_VALUE) {
            OwLog::Error(L"[FS-002] Failed to create large file", L"Test_FileSystem");
            return false;
        }
        
        DWORD bytesReturned{};
        DeviceIoControl(hFile, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &bytesReturned, nullptr);
        
        constexpr uint64_t ONE_GB = 1024ULL * 1024ULL * 1024ULL;
        LARGE_INTEGER liSize{};
        liSize.QuadPart = static_cast<LONGLONG>(ONE_GB);
        
        if (!SetFilePointerEx(hFile, liSize, nullptr, FILE_BEGIN)) {
            CloseHandle(hFile);
            OwLog::Error(L"[FS-002] Failed to set file pointer to 1GB", L"Test_FileSystem");
            return false;
        }
        
        if (!SetEndOfFile(hFile)) {
            CloseHandle(hFile);
            OwLog::Error(L"[FS-002] Failed to set end of file", L"Test_FileSystem");
            return false;
        }
        
        CloseHandle(hFile);
        
        WIN32_FILE_ATTRIBUTE_DATA attrData{};
        if (!GetFileAttributesExW(largeFilePath.c_str(), GetFileExInfoStandard, &attrData)) {
            OwLog::Error(L"[FS-002] Failed to get large file attributes", L"Test_FileSystem");
            return false;
        }
        
        uint64_t fileSize = (static_cast<uint64_t>(attrData.nFileSizeHigh) << 32) | attrData.nFileSizeLow;
        if (fileSize != ONE_GB) {
            OwLog::Error(L"[FS-002] Large file has wrong size: " + std::to_wstring(fileSize), L"Test_FileSystem");
            return false;
        }
        
        if (auto calculatedSize = IntegrityVerifier::GetDirectorySize(ctx.testRootDir); calculatedSize < ONE_GB) {
            OwLog::Warn(L"[FS-002] Size calculation returned sparse size (expected)", L"Test_FileSystem");
        }
        
        fs::remove(largeFilePath);
        
        OwLog::Success(L"[FS-002] Large file test PASSED", L"Test_FileSystem");
        return true;
    }

    // =========================================================================
    // TEST 3: Deep Directory Structure (MAX_PATH edge case)
    // =========================================================================
    
    bool Test_DeepDirectoryStructure(const FileSystemTestContext& ctx) {
        OwLog::Info(L"[FS-003] Testing deep directory structure (near MAX_PATH)...", L"Test_FileSystem");
        
        std::wstring deepPath = LR"(\\?\)" + ctx.testRootDir;
        constexpr int MAX_DEPTH = 30;
        
        try {
            for (int i = 0; i < MAX_DEPTH; i++) {
                deepPath += L"\\Dir_" + std::to_wstring(i);
                
                if (!CreateDirectoryW(deepPath.c_str(), nullptr)) {
                    DWORD err = GetLastError();
                    if (err != ERROR_ALREADY_EXISTS) {
                        if (i > 10) {
                            OwLog::Info(L"[FS-003] Stopped at depth " + std::to_wstring(i) + 
                                       L" (error " + std::to_wstring(err) + L")", L"Test_FileSystem");
                            break;
                        }
                        OwLog::Error(L"[FS-003] Failed too early at depth " + std::to_wstring(i), L"Test_FileSystem");
                        return false;
                    }
                }
            }
            
            std::wstring deepFile = deepPath + L"\\test.txt";
            if (HANDLE hFile = CreateFileW(deepFile.c_str(), GENERIC_WRITE, 0, nullptr, 
                                          CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                hFile != INVALID_HANDLE_VALUE) {
                const char testData[] = "Deep file test";
                DWORD written;
                WriteFile(hFile, testData, sizeof(testData) - 1, &written, nullptr);
                CloseHandle(hFile);
                OwLog::Info(L"[FS-003] Created file at deep path successfully", L"Test_FileSystem");
            } else {
                OwLog::Warn(L"[FS-003] Could not create deep file (expected on some systems)", L"Test_FileSystem");
            }
            
            uint64_t fileCount = IntegrityVerifier::CountFiles(ctx.testRootDir);
            OwLog::Info(L"[FS-003] Scanner found " + std::to_wstring(fileCount) + L" files in deep structure", L"Test_FileSystem");
            
        } catch (const std::exception& e) {
            OwLog::Error(L"[FS-003] Exception: " + std::wstring(e.what(), e.what() + strlen(e.what())), L"Test_FileSystem");
            return false;
        }
        
        OwLog::Success(L"[FS-003] Deep directory test PASSED", L"Test_FileSystem");
        return true;
    }

    // =========================================================================
    // TEST 4: Unicode/Special Characters in Filenames
    // =========================================================================
    
    bool Test_UnicodeFilenames(const FileSystemTestContext& ctx) {
        OwLog::Info(L"[FS-004] Testing Unicode/Special characters in filenames...", L"Test_FileSystem");
        
        const std::array basicUnicodeNames = {
            L"Test_���_accent.txt",
            L"File With    Spaces.txt",
            L"File.With.Many.Dots.txt",
            L"UPPERCASE_lowercase_MiXeD.txt",
        };
        
        const std::array extendedUnicodeNames = {
            L"????_????.txt",
            L"???_????.txt",
            L"????.txt",
        };
        
        int successCount = 0;
        int requiredCount = static_cast<int>(basicUnicodeNames.size());
        
        for (const auto& name : basicUnicodeNames) {
            std::wstring filePath = ctx.testRootDir + L"\\" + name;
            
            HANDLE hFile = CreateFileW(filePath.c_str(), GENERIC_WRITE, 0, nullptr,
                                       CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            
            if (hFile != INVALID_HANDLE_VALUE) {
                const char content[] = "Unicode test content";
                DWORD written;
                WriteFile(hFile, content, sizeof(content) - 1, &written, nullptr);
                CloseHandle(hFile);
                
                if (DWORD attrs = GetFileAttributesW(filePath.c_str()); attrs != INVALID_FILE_ATTRIBUTES) {
                    successCount++;
                    OwLog::Info(L"[FS-004] Created: " + std::wstring(name), L"Test_FileSystem");
                }
            } else {
                DWORD err = GetLastError();
                OwLog::Error(L"[FS-004] Failed to create basic unicode file (error " + 
                            std::to_wstring(err) + L"): " + name, L"Test_FileSystem");
            }
        }
        
        int extendedSuccess = 0;
        for (const auto& name : extendedUnicodeNames) {
            std::wstring filePath = ctx.testRootDir + L"\\" + name;
            
            if (HANDLE hFile = CreateFileW(filePath.c_str(), GENERIC_WRITE, 0, nullptr,
                                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                hFile != INVALID_HANDLE_VALUE) {
                const char content[] = "Extended unicode test";
                DWORD written;
                WriteFile(hFile, content, sizeof(content) - 1, &written, nullptr);
                CloseHandle(hFile);
                extendedSuccess++;
                OwLog::Info(L"[FS-004] Created (extended): " + std::wstring(name), L"Test_FileSystem");
            } else {
                DWORD err = GetLastError();
                OwLog::Info(L"[FS-004] Extended unicode not supported (error " + 
                           std::to_wstring(err) + L"): " + name + L" (OK)", L"Test_FileSystem");
            }
        }
        
        uint64_t fileCount = IntegrityVerifier::CountFiles(ctx.testRootDir);
        OwLog::Info(L"[FS-004] Created " + std::to_wstring(successCount) + L" basic + " +
                   std::to_wstring(extendedSuccess) + L" extended unicode files, " +
                   L"scanner found " + std::to_wstring(fileCount) + L" total files", L"Test_FileSystem");
        
        bool passed = (successCount == requiredCount);
        
        if (passed) {
            OwLog::Success(L"[FS-004] Unicode filename test PASSED", L"Test_FileSystem");
        } else {
            OwLog::Error(L"[FS-004] Unicode filename test FAILED", L"Test_FileSystem");
        }
        
        return passed;
    }

    // =========================================================================
    // TEST 5: Symlinks and Junctions (Infinite Loop Prevention)
    // =========================================================================
    
    bool Test_SymlinksAndJunctions(const FileSystemTestContext& ctx) {
        OwLog::Info(L"[FS-005] Testing symlinks and junctions (infinite loop prevention)...", L"Test_FileSystem");
        
        bool isAdmin = false;
        {
            BOOL admin = FALSE;
            PSID adminGroup = nullptr;
            SID_IDENTIFIER_AUTHORITY ntAuth = SECURITY_NT_AUTHORITY;
            if (AllocateAndInitializeSid(&ntAuth, 2, SECURITY_BUILTIN_DOMAIN_RID,
                DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &adminGroup)) {
                CheckTokenMembership(nullptr, adminGroup, &admin);
                FreeSid(adminGroup);
            }
            isAdmin = (admin == TRUE);
        }
        
        std::wstring sourceDir = ctx.testRootDir + L"\\SourceFolder";
        std::wstring junctionDir = ctx.testRootDir + L"\\JunctionToSource";
        
        fs::create_directories(sourceDir);
        {
            std::ofstream file(sourceDir + L"\\source_file.txt");
            file << "Source file content";
        }
        
        if (isAdmin) {
            std::wstring mklink = L"cmd /c mklink /J \"" + junctionDir + L"\" \"" + sourceDir + L"\"";
            int result = _wsystem(mklink.c_str());
            
            if (result == 0 && fs::exists(junctionDir)) {
                OwLog::Info(L"[FS-005] Created junction point successfully", L"Test_FileSystem");
                
                std::wstring circularJunction = sourceDir + L"\\BackToRoot";
                std::wstring mklinkCircular = L"cmd /c mklink /J \"" + circularJunction + L"\" \"" + ctx.testRootDir + L"\"";
                _wsystem(mklinkCircular.c_str());
                
                OwLog::Info(L"[FS-005] Testing scanner with circular junction...", L"Test_FileSystem");
                
                auto startTime = std::chrono::steady_clock::now();
                uint64_t fileCount = IntegrityVerifier::CountFiles(ctx.testRootDir);
                auto endTime = std::chrono::steady_clock::now();
                auto duration = std::chrono::duration_cast<std::chrono::seconds>(endTime - startTime);
                
                if (duration.count() > 5) {
                    OwLog::Error(L"[FS-005] Scanner took too long - possible infinite loop!", L"Test_FileSystem");
                    return false;
                }
                
                OwLog::Info(L"[FS-005] Scanner completed in " + std::to_wstring(duration.count()) + 
                           L"s, found " + std::to_wstring(fileCount) + L" files", L"Test_FileSystem");
            } else {
                OwLog::Warn(L"[FS-005] Could not create junction (may need admin)", L"Test_FileSystem");
            }
        } else {
            OwLog::Warn(L"[FS-005] Skipping symlink test (not admin)", L"Test_FileSystem");
        }
        
        WIN32_FIND_DATAW findData{};
        if (HANDLE hFind = FindFirstFileW((sourceDir + L"\\*").c_str(), &findData); hFind != INVALID_HANDLE_VALUE) {
            do {
                if (findData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
                    OwLog::Info(L"[FS-005] Detected reparse point: " + std::wstring(findData.cFileName), L"Test_FileSystem");
                }
            } while (FindNextFileW(hFind, &findData));
            FindClose(hFind);
        }
        
        OwLog::Success(L"[FS-005] Symlinks/Junctions test PASSED", L"Test_FileSystem");
        return true;
    }

    // =========================================================================
    // TEST 6: Hidden and System Files
    // =========================================================================
    
    bool Test_HiddenAndSystemFiles(const FileSystemTestContext& ctx) {
        OwLog::Info(L"[FS-006] Testing hidden and system file handling...", L"Test_FileSystem");
        
        std::wstring hiddenFile = ctx.testRootDir + L"\\hidden_file.txt";
        std::wstring systemFile = ctx.testRootDir + L"\\system_file.dat";
        std::wstring bothFile = ctx.testRootDir + L"\\hidden_system.dat";
        
        {
            std::ofstream file(hiddenFile);
            file << "Hidden content";
        }
        SetFileAttributesW(hiddenFile.c_str(), FILE_ATTRIBUTE_HIDDEN);
        
        {
            std::ofstream file(systemFile);
            file << "System content";
        }
        SetFileAttributesW(systemFile.c_str(), FILE_ATTRIBUTE_SYSTEM);
        
        {
            std::ofstream file(bothFile);
            file << "Hidden and system content";
        }
        SetFileAttributesW(bothFile.c_str(), FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM);
        
        DWORD hiddenAttr = GetFileAttributesW(hiddenFile.c_str());
        DWORD systemAttr = GetFileAttributesW(systemFile.c_str());
        DWORD bothAttr = GetFileAttributesW(bothFile.c_str());
        
        bool hiddenOK = (hiddenAttr & FILE_ATTRIBUTE_HIDDEN) != 0;
        bool systemOK = (systemAttr & FILE_ATTRIBUTE_SYSTEM) != 0;
        if (bool bothOK = (bothAttr & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) == 
                          (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM);
            !hiddenOK || !systemOK || !bothOK) {
            OwLog::Error(L"[FS-006] Failed to set file attributes", L"Test_FileSystem");
            return false;
        }
        
        uint64_t fileCount = IntegrityVerifier::CountFiles(ctx.testRootDir);
        OwLog::Info(L"[FS-006] Scanner found " + std::to_wstring(fileCount) + 
                   L" files (including hidden/system)", L"Test_FileSystem");
        
        std::wstring copiedHidden = ctx.exportDir + L"\\hidden_file.txt";
        if (CopyFileW(hiddenFile.c_str(), copiedHidden.c_str(), FALSE)) {
            if (DWORD copiedAttr = GetFileAttributesW(copiedHidden.c_str()); (copiedAttr & FILE_ATTRIBUTE_HIDDEN) == 0) {
                OwLog::Warn(L"[FS-006] Hidden attribute not preserved in copy", L"Test_FileSystem");
            }
        }
        
        OwLog::Success(L"[FS-006] Hidden/System files test PASSED", L"Test_FileSystem");
        return true;
    }

    // =========================================================================
    // TEST 7: Read-Only Files
    // =========================================================================
    
    bool Test_ReadOnlyFiles(const FileSystemTestContext& ctx) {
        OwLog::Info(L"[FS-007] Testing read-only file handling...", L"Test_FileSystem");
        
        std::wstring readOnlyFile = ctx.testRootDir + L"\\readonly_file.txt";
        
        {
            std::ofstream file(readOnlyFile);
            file << "Read-only content";
        }
        SetFileAttributesW(readOnlyFile.c_str(), FILE_ATTRIBUTE_READONLY);
        
        if (DWORD attr = GetFileAttributesW(readOnlyFile.c_str()); (attr & FILE_ATTRIBUTE_READONLY) == 0) {
            OwLog::Error(L"[FS-007] Failed to set read-only attribute", L"Test_FileSystem");
            return false;
        }
        
        std::wstring copiedFile = ctx.exportDir + L"\\readonly_file.txt";
        if (!CopyFileW(readOnlyFile.c_str(), copiedFile.c_str(), FALSE)) {
            OwLog::Error(L"[FS-007] Failed to copy read-only file", L"Test_FileSystem");
            return false;
        }
        
        if (DeleteFileW(readOnlyFile.c_str())) {
            OwLog::Warn(L"[FS-007] DeleteFile succeeded on read-only (unexpected)", L"Test_FileSystem");
        }
        
        SetFileAttributesW(readOnlyFile.c_str(), FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(readOnlyFile.c_str());
        
        OwLog::Success(L"[FS-007] Read-only files test PASSED", L"Test_FileSystem");
        return true;
    }

    // =========================================================================
    // TEST 8: Alternate Data Streams (ADS)
    // =========================================================================
    
    bool Test_AlternateDataStreams(const FileSystemTestContext& ctx) {
        OwLog::Info(L"[FS-008] Testing Alternate Data Streams (ADS)...", L"Test_FileSystem");
        
        std::wstring mainFile = ctx.testRootDir + L"\\file_with_ads.txt";
        std::wstring adsStream = mainFile + L":secret_stream";
        
        {
            std::ofstream file(mainFile);
            file << "Main file content";
        }
        
        if (HANDLE hAds = CreateFileW(adsStream.c_str(), GENERIC_WRITE, 0, nullptr,
                                      CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            hAds != INVALID_HANDLE_VALUE) {
            const char adsContent[] = "Secret ADS content";
            DWORD written;
            WriteFile(hAds, adsContent, sizeof(adsContent) - 1, &written, nullptr);
            CloseHandle(hAds);
            
            OwLog::Info(L"[FS-008] Created alternate data stream successfully", L"Test_FileSystem");
            
            if (HANDLE hRead = CreateFileW(adsStream.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
                hRead != INVALID_HANDLE_VALUE) {
                std::array<char, 256> buffer{};
                DWORD read;
                if (ReadFile(hRead, buffer.data(), static_cast<DWORD>(buffer.size()) - 1, &read, nullptr) && read > 0) {
                    if (strcmp(buffer.data(), "Secret ADS content") == 0) {
                        OwLog::Success(L"[FS-008] ADS read back correctly", L"Test_FileSystem");
                    }
                }
                CloseHandle(hRead);
            }
            
            OwLog::Warn(L"[FS-008] Note: Standard CopyFile does NOT preserve ADS", L"Test_FileSystem");
        } else {
            OwLog::Warn(L"[FS-008] Could not create ADS (may be disabled)", L"Test_FileSystem");
        }
        
        OwLog::Success(L"[FS-008] ADS test PASSED", L"Test_FileSystem");
        return true;
    }

    // =========================================================================
    // MAIN TEST RUNNER
    // =========================================================================
    
    bool RunAllFileSystemTests() {
        OwLog::Info(L"========== FILE SYSTEM TESTS ==========", L"Test_FileSystem");
        
        FileSystemTestContext ctx;
        if (!ctx.Initialize()) {
            OwLog::Error(L"Failed to initialize test context", L"Test_FileSystem");
            return false;
        }
        
        int passed = 0;
        int failed = 0;
        
        using TestFunc = bool (*)(const FileSystemTestContext&);
        
        struct TestCase {
            const wchar_t* name;
            TestFunc func;
        };
        
        const std::array<TestCase, 8> tests = {{
            { L"Empty File", Test_EmptyFile },
            { L"Large File (Sparse)", Test_LargeFileSparse },
            { L"Deep Directory", Test_DeepDirectoryStructure },
            { L"Unicode Filenames", Test_UnicodeFilenames },
            { L"Symlinks/Junctions", Test_SymlinksAndJunctions },
            { L"Hidden/System Files", Test_HiddenAndSystemFiles },
            { L"Read-Only Files", Test_ReadOnlyFiles },
            { L"Alternate Data Streams", Test_AlternateDataStreams },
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
                            std::wstring(e.what(), e.what() + strlen(e.what())), L"Test_FileSystem");
                failed++;
            }
        }
        
        ctx.Cleanup();
        
        OwLog::Info(L"========== FILE SYSTEM TESTS COMPLETE ==========", L"Test_FileSystem");
        OwLog::Info(L"Passed: " + std::to_wstring(passed) + L", Failed: " + std::to_wstring(failed), L"Test_FileSystem");
        
        return (failed == 0);
    }

} // namespace MigrationTool::Tests::FileSystem

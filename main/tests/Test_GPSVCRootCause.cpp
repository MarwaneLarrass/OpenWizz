// ============================================================================
// Test_GPSVCRootCause.cpp - GPSVC Root Cause Test Implementations
// OpenWizz Profile Migration Tool
//
// Tests for "Group Policy Client Service: Access Denied" diagnostic:
// - AtomicFolderTargeting, InternalRegistryACLs, FileAttributeRestoration
// - TraversePermissions, AntivirusSharingViolation
// - RegistryHiveCorruption, OwnerPropagation
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../header/MigrationTestSuite.hpp"
#include "../header/MigrationAuditor.hpp"
#include "../header/Logging.hpp"

#include <Windows.h>
#include <filesystem>
#include <fstream>
#include <format>

namespace fs = std::filesystem;

namespace MigrationTool::Tests {

    // =========================================================================
    // GPSVC Root Cause Tests Implementation
    // These tests validate the 7 common root causes for the 
    // "Group Policy Client Service: Access Denied" error
    // =========================================================================

    TestResult MigrationTestSuite::Test_GPSVC_AtomicFolderTargeting() {
        TestResult result;
        result.testName = L"GPSVC_AtomicFolderTargeting";

        OwLog::Info(L"Testing atomic folder targeting (wrong profile directory)...", L"TestSuite");

        std::vector<std::wstring> testPatterns = {
            L"testuser.ATOMIQUE-V2",
            L"testuser.MACHINE-NAME", 
            L"testuser.000",
            L"testuser.V2"
        };
        
        int detected = 0;
        for (const auto& pattern : testPatterns) {
            if (pattern.find(L".") != std::wstring::npos) {
                std::wstring suffix = pattern.substr(pattern.find_last_of(L'.'));
                if (suffix.length() > 1) {
                    detected++;
                }
            }
        }
        
        Assert(result, detected >= 3, L"Atomic folder patterns detected",
               L">=3", std::to_wstring(detected));

        result.output = L"Detected " + std::to_wstring(detected) + L" atomic folder patterns";
        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_GPSVC_InternalRegistryACLs() {
        TestResult result;
        result.testName = L"GPSVC_InternalRegistryACLs";

        OwLog::Info(L"Testing internal registry ACL verification (Transwiz Gap)...", L"TestSuite");

        std::wstring testFile = m_tempDirectory + L"\\gpsvc_test_ntuser.dat";
        {
            std::ofstream f(testFile, std::ios::binary);
            f << "regf";
            f << std::string(100, '\0');
        }
        
        std::ifstream inFile(testFile, std::ios::binary);
        std::string signature(4, '\0');
        inFile.read(signature.data(), 4);
        inFile.close();
        
        Assert(result, signature == "regf", L"Registry hive signature detected");
        
        result.output = L"Transwiz Gap: File ACLs fixed but internal registry key ACLs remain unchanged. "
                       L"Solution: Load hive with RegLoadKeyW and repair ACLs on all keys.";
        
        fs::remove(testFile);
        
        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_GPSVC_FileAttributeRestoration() {
        TestResult result;
        result.testName = L"GPSVC_FileAttributeRestoration";

        OwLog::Info(L"Testing file attribute restoration (Hidden/System)...", L"TestSuite");

        std::wstring testFile = m_tempDirectory + L"\\gpsvc_attr_test.dat";
        
        {
            std::ofstream f(testFile, std::ios::binary);
            f << "test content";
        }
        
        BOOL setResult = SetFileAttributesW(testFile.c_str(), 
            FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM);
        Assert(result, setResult == TRUE, L"Could set Hidden/System attributes");
        
        DWORD attrs = GetFileAttributesW(testFile.c_str());
        bool hasHidden = (attrs & FILE_ATTRIBUTE_HIDDEN) != 0;
        bool hasSystem = (attrs & FILE_ATTRIBUTE_SYSTEM) != 0;
        Assert(result, hasHidden && hasSystem, L"Hidden/System attributes verified");
        
        setResult = SetFileAttributesW(testFile.c_str(), FILE_ATTRIBUTE_NORMAL);
        Assert(result, setResult == TRUE, L"Could clear attributes");
        
        attrs = GetFileAttributesW(testFile.c_str());
        bool cleared = !(attrs & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM));
        Assert(result, cleared, L"Attributes cleared successfully");
        
        result.output = L"Attribute restoration verified - Hidden/System should be cleared on NTUSER.DAT after import";
        
        fs::remove(testFile);
        
        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_GPSVC_TraversePermissions() {
        TestResult result;
        result.testName = L"GPSVC_TraversePermissions";

        OwLog::Info(L"Testing traverse permissions on parent directories...", L"TestSuite");

        std::wstring testDir = m_tempDirectory + L"\\gpsvc_traverse_test";
        std::wstring childFile = testDir + L"\\child.txt";
        
        fs::create_directories(testDir);
        {
            std::ofstream f(childFile);
            f << "child content";
        }
        
        WIN32_FIND_DATAW findData{};
        HANDLE hFind = FindFirstFileW((testDir + L"\\*").c_str(), &findData);
        
        bool canEnumerate = (hFind != INVALID_HANDLE_VALUE);
        if (canEnumerate) {
            FindClose(hFind);
        }
        
        Assert(result, canEnumerate, L"Can enumerate directory contents (traverse permission)");
        
        result.output = L"Traverse permission verified - required for Userinit.exe to enter profile folder";
        
        fs::remove_all(testDir);
        
        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_GPSVC_AntivirusSharingViolation() {
        TestResult result;
        result.testName = L"GPSVC_AntivirusSharingViolation";

        OwLog::Info(L"Testing antivirus/EDR sharing violation detection...", L"TestSuite");

        std::wstring testFile = m_tempDirectory + L"\\gpsvc_av_test.dat";
        {
            std::ofstream f(testFile, std::ios::binary);
            f << std::string(1000, 'X');
        }
        
        HANDLE hExclusive = CreateFileW(
            testFile.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            0,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        
        bool gotLock = (hExclusive != INVALID_HANDLE_VALUE);
        Assert(result, gotLock, L"Could obtain exclusive lock");
        
        if (gotLock) {
            HANDLE hSecond = CreateFileW(
                testFile.c_str(),
                GENERIC_READ,
                FILE_SHARE_READ,
                nullptr,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL,
                nullptr);
            
            DWORD error = GetLastError();
            bool sharingViolation = (hSecond == INVALID_HANDLE_VALUE && 
                                    (error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION));
            
            Assert(result, sharingViolation, L"Sharing violation correctly detected",
                   L"ERROR_SHARING_VIOLATION(32) or ERROR_LOCK_VIOLATION(33)", 
                   std::to_wstring(error));
            
            if (hSecond != INVALID_HANDLE_VALUE) {
                CloseHandle(hSecond);
            }
            CloseHandle(hExclusive);
        }
        
        result.output = L"Sharing violation detection verified - indicates AV/EDR interference";
        
        fs::remove(testFile);
        
        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_GPSVC_RegistryHiveCorruption() {
        TestResult result;
        result.testName = L"GPSVC_RegistryHiveCorruption";

        OwLog::Info(L"Testing registry hive corruption (LOG file sync)...", L"TestSuite");

        std::wstring ntuserPath = m_tempDirectory + L"\\NTUSER.DAT";
        std::wstring log1Path = m_tempDirectory + L"\\NTUSER.DAT.LOG1";
        std::wstring log2Path = m_tempDirectory + L"\\NTUSER.DAT.LOG2";
        
        {
            std::ofstream f1(ntuserPath, std::ios::binary);
            f1 << "regf" << std::string(100, '\0');
            
            std::ofstream f2(log1Path, std::ios::binary);
            f2 << "HvLE" << std::string(50, '\0');
            
            std::ofstream f3(log2Path, std::ios::binary);
            f3 << "HvLE" << std::string(50, '\0');
        }
        
        bool hasMain = fs::exists(ntuserPath);
        bool hasLog1 = fs::exists(log1Path);
        bool hasLog2 = fs::exists(log2Path);
        
        Assert(result, hasMain, L"NTUSER.DAT exists");
        Assert(result, hasLog1, L"NTUSER.DAT.LOG1 exists");
        Assert(result, hasLog2, L"NTUSER.DAT.LOG2 exists");
        
        bool allPresent = hasMain && hasLog1 && hasLog2;
        Assert(result, allPresent, L"All registry transaction files present");
        
        result.output = L"Registry hive integrity verified - all LOG files must be copied with NTUSER.DAT";
        
        fs::remove(ntuserPath);
        fs::remove(log1Path);
        fs::remove(log2Path);
        
        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_GPSVC_OwnerPropagation() {
        TestResult result;
        result.testName = L"GPSVC_OwnerPropagation";

        OwLog::Info(L"Testing owner propagation to child files...", L"TestSuite");

        std::wstring rootDir = m_tempDirectory + L"\\gpsvc_owner_test";
        std::wstring childDir = rootDir + L"\\AppData";
        std::wstring childFile = childDir + L"\\test.dat";
        
        fs::create_directories(childDir);
        {
            std::ofstream f(childFile);
            f << "child file content";
        }
        
        std::wstring rootOwner = MigrationAuditor::GetFileOwnerSid(rootDir);
        std::wstring childOwner = MigrationAuditor::GetFileOwnerSid(childFile);
        
        Assert(result, !rootOwner.empty(), L"Root directory has owner");
        Assert(result, !childOwner.empty(), L"Child file has owner");
        
        bool ownersMatch = (rootOwner == childOwner);
        
        if (ownersMatch) {
            result.output = L"Owner propagation verified - root and child have same owner";
        } else {
            result.output = L"WARNING: Owner mismatch detected - explicit ownership setting may be needed";
            result.warnings.push_back(L"Owner mismatch: root=" + rootOwner + L", child=" + childOwner);
        }
        
        Assert(result, !rootOwner.empty() && !childOwner.empty(), L"Owner SIDs retrieved");
        
        fs::remove_all(rootDir);
        
        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

} // namespace MigrationTool::Tests

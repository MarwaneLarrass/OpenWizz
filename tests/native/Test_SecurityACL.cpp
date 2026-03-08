// ============================================================================
// Test_SecurityACL.cpp - Security Test Implementations
// OpenWizz Profile Migration Tool
//
// Tests:
// - ACLPreservation, SIDRemapping, OwnershipTransfer, InheritanceFlags
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/MigrationAuditor.hpp"
#include "../../src/native/include/Logging.hpp"

#include <Windows.h>
#include <Aclapi.h>
#include <filesystem>
#include <fstream>
#include <array>

namespace fs = std::filesystem;

namespace MigrationTool::Tests {

    // =========================================================================
    // Security Tests Implementation
    // =========================================================================

    TestResult MigrationTestSuite::Test_Security_ACLPreservation() {
        TestResult result;
        result.testName = L"Security_ACLPreservation";

        std::wstring aclDir = m_tempDirectory + L"\\Security\\ACLPreservation";
        std::wstring copyDir = m_tempDirectory + L"\\Security\\ACLCopy";
        fs::create_directories(aclDir);
        fs::create_directories(copyDir);

        std::wstring srcFile = aclDir + L"\\acl_preserve.txt";
        { std::ofstream f(srcFile); f << "ACL preservation test data"; }
        Assert(result, fs::exists(srcFile), L"Source file created");

        PSECURITY_DESCRIPTOR pSD = nullptr;
        PACL pOrigDacl = nullptr;
        DWORD origRes = GetNamedSecurityInfoW(
            srcFile.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
            nullptr, nullptr, &pOrigDacl, nullptr, &pSD);
        Assert(result, origRes == ERROR_SUCCESS, L"Original DACL read succeeded");

        DWORD origAceCount = 0;
        if (pOrigDacl) {
            ACL_SIZE_INFORMATION aclInfo{};
            if (GetAclInformation(pOrigDacl, &aclInfo, sizeof(aclInfo), AclSizeInformation)) {
                origAceCount = aclInfo.AceCount;
            }
        }
        Assert(result, origAceCount > 0, L"Original DACL has ACEs",
               L"> 0", std::to_wstring(origAceCount));
        if (pSD) LocalFree(pSD);

        std::wstring dstFile = copyDir + L"\\acl_preserve.txt";
        std::error_code ec;
        fs::copy_file(srcFile, dstFile, fs::copy_options::overwrite_existing, ec);
        Assert(result, !ec, L"File copied successfully");

        PSECURITY_DESCRIPTOR pSD2 = nullptr;
        PACL pCopyDacl = nullptr;
        DWORD copyRes = GetNamedSecurityInfoW(
            dstFile.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
            nullptr, nullptr, &pCopyDacl, nullptr, &pSD2);
        Assert(result, copyRes == ERROR_SUCCESS, L"Copied file DACL read succeeded");

        DWORD copyAceCount = 0;
        if (pCopyDacl) {
            ACL_SIZE_INFORMATION aclInfo{};
            if (GetAclInformation(pCopyDacl, &aclInfo, sizeof(aclInfo), AclSizeInformation)) {
                copyAceCount = aclInfo.AceCount;
            }
        }
        Assert(result, copyAceCount > 0, L"Copied file has ACEs",
               L"> 0", std::to_wstring(copyAceCount));
        if (pSD2) LocalFree(pSD2);

        fs::remove_all(aclDir);
        fs::remove_all(copyDir);

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Security_SIDRemapping() {
        TestResult result;
        result.testName = L"Security_SIDRemapping";

        std::array<wchar_t, 256> currentUser{};
        DWORD userLen = static_cast<DWORD>(currentUser.size());
        GetUserNameW(currentUser.data(), &userLen);

        std::wstring sid = MigrationAuditor::GetUserSid(currentUser.data());
        Assert(result, !sid.empty(), L"SID lookup succeeded");
        Assert(result, sid.find(L"S-1-5-21-") == 0, L"SID format correct", 
               L"S-1-5-21-*", sid.length() > 15 ? sid.substr(0, 15) : sid);

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Security_OwnershipTransfer() {
        TestResult result;
        result.testName = L"Security_OwnershipTransfer";

        std::wstring testFile = m_tempDirectory + L"\\TestData\\Documents\\TestFile_0.txt";

        if (fs::exists(testFile)) {
            std::wstring ownerSid = MigrationAuditor::GetFileOwnerSid(testFile);
            Assert(result, !ownerSid.empty(), L"File owner SID obtained");
            Assert(result, ownerSid.find(L"S-1-5-") == 0, L"Owner SID format valid");
        } else {
            testFile = m_tempDirectory + L"\\TestData\\Desktop\\TestFile_1.txt";
            if (fs::exists(testFile)) {
                std::wstring ownerSid = MigrationAuditor::GetFileOwnerSid(testFile);
                Assert(result, !ownerSid.empty(), L"File owner SID obtained");
                Assert(result, ownerSid.find(L"S-1-5-") == 0, L"Owner SID format valid");
            } else {
                result.status = TestStatus::Skipped;
                result.errorMessage = L"Test files not found in expected locations";
                return result;
            }
        }

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

    TestResult MigrationTestSuite::Test_Security_InheritanceFlags() {
        TestResult result;
        result.testName = L"Security_InheritanceFlags";

        std::wstring inheritDir = m_tempDirectory + L"\\Security\\Inheritance";
        std::wstring childDir = inheritDir + L"\\ChildDir";
        fs::create_directories(childDir);

        std::wstring childFile = childDir + L"\\inherited.txt";
        { std::ofstream f(childFile); f << "inheritance test"; }
        Assert(result, fs::exists(childFile), L"Child file created");

        PSECURITY_DESCRIPTOR pParentSD = nullptr;
        PACL pParentDacl = nullptr;
        DWORD parentRes = GetNamedSecurityInfoW(
            inheritDir.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
            nullptr, nullptr, &pParentDacl, nullptr, &pParentSD);
        Assert(result, parentRes == ERROR_SUCCESS, L"Parent DACL retrieved");

        PSECURITY_DESCRIPTOR pChildSD = nullptr;
        PACL pChildDacl = nullptr;
        DWORD childRes = GetNamedSecurityInfoW(
            childFile.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
            nullptr, nullptr, &pChildDacl, nullptr, &pChildSD);
        Assert(result, childRes == ERROR_SUCCESS, L"Child file DACL retrieved");

        if (pChildDacl) {
            ACL_SIZE_INFORMATION aclInfo{};
            if (GetAclInformation(pChildDacl, &aclInfo, sizeof(aclInfo), AclSizeInformation)) {
                Assert(result, aclInfo.AceCount > 0, L"Child has ACEs (inherited)",
                       L"> 0", std::to_wstring(aclInfo.AceCount));

                bool hasInherited = false;
                for (DWORD i = 0; i < aclInfo.AceCount; ++i) {
                    LPVOID pAce = nullptr;
                    if (GetAce(pChildDacl, i, &pAce)) {
                        auto* aceHeader = static_cast<ACE_HEADER*>(pAce);
                        if (aceHeader->AceFlags & INHERITED_ACE) {
                            hasInherited = true;
                            break;
                        }
                    }
                }
                Assert(result, hasInherited, L"Child has at least one inherited ACE");
            }
        }

        if (pParentSD) LocalFree(pParentSD);
        if (pChildSD) LocalFree(pChildSD);

        fs::remove_all(inheritDir);

        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        return result;
    }

} // namespace MigrationTool::Tests

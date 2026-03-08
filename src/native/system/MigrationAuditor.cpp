// ============================================================================
// MigrationAuditor.cpp - Post-Migration Audit Implementation
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../include/MigrationAuditor.hpp"
#include "../include/UserManifest.hpp"
#include "../include/Logging.hpp"
#include "../include/ErrorHandling.hpp"

#include <Windows.h>
#include <lm.h>
#include <Sddl.h>
#include <AclAPI.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <ctime>
#include <algorithm>
#include <random>

#pragma comment(lib, "netapi32.lib")
#pragma comment(lib, "advapi32.lib")

namespace fs = std::filesystem;

namespace MigrationTool {

    // =========================================================================
    // Constructor / Destructor
    // =========================================================================

    MigrationAuditor::MigrationAuditor(
        const std::wstring& profilePath,
        const std::wstring& username,
        const std::wstring& manifestPath)
        : m_profilePath(profilePath)
        , m_username(username)
        , m_manifestPath(manifestPath)
        , m_manifest(nullptr)
    {
        // Normalize paths
        if (!m_profilePath.empty() && m_profilePath.back() == L'\\') {
            m_profilePath.pop_back();
        }

        // Get user SID early
        m_userSid = GetUserSid(username);

        OwLog::Info(L"MigrationAuditor initialized for user: " + username, L"MigrationAuditor");
        OwLog::Debug(L"Profile path: " + profilePath, L"MigrationAuditor");
        OwLog::Debug(L"Manifest path: " + manifestPath, L"MigrationAuditor");
    }

    MigrationAuditor::~MigrationAuditor() {
        if (m_manifest) {
            delete m_manifest;
            m_manifest = nullptr;
        }
    }

    // =========================================================================
    // Manifest Loading
    // =========================================================================

    bool MigrationAuditor::LoadManifest() {
        if (m_manifestLoaded) {
            return m_manifest != nullptr;
        }

        m_manifestLoaded = true;

        if (m_manifestPath.empty()) {
            OwLog::Warn(L"No manifest path provided - some audits will be limited", L"MigrationAuditor");
            return false;
        }

        m_manifest = new UserManifest();

        // Check if path is a directory or file
        fs::path manifestFsPath(m_manifestPath);
        std::error_code ec;

        std::wstring actualFilePath;

        if (fs::is_directory(manifestFsPath, ec)) {
            // Try to find manifest in directory
            actualFilePath = m_manifestPath;
            if (actualFilePath.back() != L'\\') actualFilePath += L'\\';
            
            if (fs::exists(actualFilePath + UserManifestManager::MANIFEST_FILENAME, ec)) {
                actualFilePath += UserManifestManager::MANIFEST_FILENAME;
            } else if (fs::exists(actualFilePath + UserManifestManager::MANIFEST_XML_FILENAME, ec)) {
                actualFilePath += UserManifestManager::MANIFEST_XML_FILENAME;
            } else if (fs::exists(actualFilePath + L"user_manifest.ini", ec)) {
                actualFilePath += L"user_manifest.ini";
            } else {
                OwLog::Warn(L"No manifest file found in directory: " + m_manifestPath, L"MigrationAuditor");
                delete m_manifest;
                m_manifest = nullptr;
                return false;
            }
        } else if (fs::exists(manifestFsPath, ec)) {
            actualFilePath = m_manifestPath;
        } else {
            OwLog::Warn(L"Manifest path does not exist: " + m_manifestPath, L"MigrationAuditor");
            delete m_manifest;
            m_manifest = nullptr;
            return false;
        }

        // Read manifest
        OwResult result;
        if (actualFilePath.find(L".xml") != std::wstring::npos) {
            result = UserManifestManager::ReadManifestXML(actualFilePath, *m_manifest);
        } else {
            result = UserManifestManager::ReadManifestINI(actualFilePath, *m_manifest);
        }

        if (!result.success) {
            OwLog::Warn(L"Failed to read manifest: " + result.error.message, L"MigrationAuditor");
            delete m_manifest;
            m_manifest = nullptr;
            return false;
        }

        // Also try to load integrity data if available
        fs::path integrityPath = fs::path(actualFilePath).parent_path() / UserManifestManager::INTEGRITY_FILENAME;
        if (fs::exists(integrityPath, ec)) {
            UserManifestManager::ReadIntegrityData(integrityPath.wstring(), m_manifest->integrity);
        }

        OwLog::Success(L"Manifest loaded successfully", L"MigrationAuditor");
        return true;
    }

    // =========================================================================
    // Full Audit
    // =========================================================================

    MigrationAuditReport MigrationAuditor::PerformFullAudit(const AuditOptions& options) {
        OwLog::Info(L"========== STARTING MIGRATION AUDIT ==========", L"MigrationAuditor");
        
        MigrationAuditReport report;
        report.profilePath = m_profilePath;
        report.username = m_username;
        report.manifestPath = m_manifestPath;
        report.auditTimestamp = static_cast<int64_t>(std::time(nullptr));

        // Load manifest first
        LoadManifest();

        // Stage 1: Identity Audit
        if (options.performIdentityAudit) {
            OwLog::Info(L"[Stage 1/4] Identity Audit...", L"MigrationAuditor");
            report.identityAudit = AuditIdentity();
            report.totalChecks++;
            
            switch (report.identityAudit.status) {
                case AuditStatus::OK: report.passedChecks++; break;
                case AuditStatus::WARNING: report.warningChecks++; break;
                case AuditStatus::FAIL: report.failedChecks++; break;
                case AuditStatus::SKIPPED: report.skippedChecks++; break;
            }
        }

        // Stage 2: Registry Audit
        if (options.performRegistryAudit) {
            OwLog::Info(L"[Stage 2/4] Registry Audit...", L"MigrationAuditor");
            report.registryAudit = AuditRegistry();
            report.totalChecks++;
            
            switch (report.registryAudit.status) {
                case AuditStatus::OK: report.passedChecks++; break;
                case AuditStatus::WARNING: report.warningChecks++; break;
                case AuditStatus::FAIL: report.failedChecks++; break;
                case AuditStatus::SKIPPED: report.skippedChecks++; break;
            }
        }

        // Stage 3: Integrity Audit
        if (options.performIntegrityAudit) {
            OwLog::Info(L"[Stage 3/4] Data Integrity Audit...", L"MigrationAuditor");
            report.integrityAudit = AuditIntegrity(options.sizeTolerance);
            report.totalChecks++;
            
            switch (report.integrityAudit.status) {
                case AuditStatus::OK: report.passedChecks++; break;
                case AuditStatus::WARNING: report.warningChecks++; break;
                case AuditStatus::FAIL: report.failedChecks++; break;
                case AuditStatus::SKIPPED: report.skippedChecks++; break;
            }
        }

        // Stage 4: Security Audit
        if (options.performSecurityAudit) {
            OwLog::Info(L"[Stage 4/4] Security Audit...", L"MigrationAuditor");
            report.securityAudit = AuditSecurity(options.securitySampleCount);
            report.totalChecks++;
            
            switch (report.securityAudit.status) {
                case AuditStatus::OK: report.passedChecks++; break;
                case AuditStatus::WARNING: report.warningChecks++; break;
                case AuditStatus::FAIL: report.failedChecks++; break;
                case AuditStatus::SKIPPED: report.skippedChecks++; break;
            }
        }

        // Determine overall status
        if (report.failedChecks > 0) {
            report.overallStatus = AuditStatus::FAIL;
        } else if (report.warningChecks > 0) {
            report.overallStatus = AuditStatus::WARNING;
        } else if (report.passedChecks > 0) {
            report.overallStatus = AuditStatus::OK;
        } else {
            report.overallStatus = AuditStatus::SKIPPED;
        }

        // Generate report if requested
        if (options.generateReport) {
            std::wstring reportDir = options.reportDirectory;
            if (reportDir.empty()) {
                reportDir = m_profilePath;
            }
            
            std::wstring reportPath;
            if (options.appendTimestamp) {
                auto now = std::time(nullptr);
                std::tm tm;
                localtime_s(&tm, &now);
                std::wstringstream ss;
                ss << L"AuditReport_" << std::put_time(&tm, L"%Y%m%d_%H%M%S") << L".txt";
                reportPath = reportDir + L"\\" + ss.str();
            } else {
                reportPath = reportDir + L"\\AuditReport.txt";
            }

            report.reportFilePath = GenerateReport(report, reportPath, options.verboseReport);
            report.reportGenerated = !report.reportFilePath.empty();
        }

        OwLog::Info(L"========== AUDIT COMPLETE ==========", L"MigrationAuditor");
        OwLog::Info(L"Results: " + std::to_wstring(report.passedChecks) + L" OK, " +
                   std::to_wstring(report.warningChecks) + L" Warning, " +
                   std::to_wstring(report.failedChecks) + L" Failed", L"MigrationAuditor");

        return report;
    }

    // =========================================================================
    // Stage 1: Identity Audit
    // =========================================================================

    IdentityAuditResult MigrationAuditor::AuditIdentity() {
        IdentityAuditResult result;
        result.accountName = m_username;

        OwLog::Debug(L"Auditing identity for: " + m_username, L"MigrationAuditor");

        // Check if account exists using NetUserGetInfo
        USER_INFO_2* pUserInfo = nullptr;
        NET_API_STATUS status = NetUserGetInfo(
            nullptr,                    // Local computer
            m_username.c_str(),
            2,                          // Level 2 for detailed info
            reinterpret_cast<LPBYTE*>(&pUserInfo)
        );

        result.netApiStatus = status;
        result.lastError = GetLastError();

        if (status != NERR_Success) {
            result.status = AuditStatus::FAIL;
            result.accountExists = false;
            
            switch (status) {
                case NERR_UserNotFound:
                    result.errorMessage = L"Account does not exist in SAM database";
                    break;
                case ERROR_ACCESS_DENIED:
                    result.errorMessage = L"Access denied - run as Administrator";
                    break;
                default:
                    result.errorMessage = L"NetUserGetInfo failed with error " + std::to_wstring(status);
                    break;
            }

            OwLog::Error(L"Identity audit FAILED: " + result.errorMessage, L"MigrationAuditor");
            return result;
        }

        // Account exists!
        result.accountExists = true;
        
        if (pUserInfo) {
            result.fullName = pUserInfo->usri2_full_name ? pUserInfo->usri2_full_name : L"";
            
            // Check account flags
            DWORD flags = pUserInfo->usri2_flags;
            
            result.accountActive = !(flags & UF_ACCOUNTDISABLE);
            result.accountNotLocked = !(flags & UF_LOCKOUT);
            result.passwordNeverExpires = (flags & UF_DONT_EXPIRE_PASSWD) != 0;
            // Note: usri2_password_expired doesn't exist in USER_INFO_2
            // Use UF_PASSWORD_EXPIRED flag instead if available, or check password age
            result.mustChangePassword = (flags & UF_PASSWD_NOTREQD) == 0 && 
                                        pUserInfo->usri2_password_age == 0;

            NetApiBufferFree(pUserInfo);
        }

        // Get SID
        result.newSid = m_userSid;
        if (m_manifest) {
            result.expectedOldSid = m_manifest->originalSid;
        }

        // Check group memberships
        LPLOCALGROUP_USERS_INFO_0 pGroups = nullptr;
        DWORD entriesRead = 0;
        DWORD totalEntries = 0;

        status = NetUserGetLocalGroups(
            nullptr,
            m_username.c_str(),
            0,
            LG_INCLUDE_INDIRECT,
            reinterpret_cast<LPBYTE*>(&pGroups),
            MAX_PREFERRED_LENGTH,
            &entriesRead,
            &totalEntries
        );

        if (status == NERR_Success && pGroups) {
            for (DWORD i = 0; i < entriesRead; i++) {
                if (pGroups[i].lgrui0_name) {
                    result.actualGroups.push_back(pGroups[i].lgrui0_name);
                    
                    // Check for Administrator group (multiple languages)
                    std::wstring groupName = pGroups[i].lgrui0_name;
                    if (_wcsicmp(groupName.c_str(), L"Administrators") == 0 ||
                        _wcsicmp(groupName.c_str(), L"Administrateurs") == 0 ||
                        _wcsicmp(groupName.c_str(), L"Administradores") == 0) {
                        result.isAdminAsExpected = true;
                    }
                }
            }
            NetApiBufferFree(pGroups);
        }

        // Compare with manifest if available
        if (m_manifest) {
            // Check if admin status matches
            if (m_manifest->isAdmin && !result.isAdminAsExpected) {
                result.missingGroups.push_back(L"Administrators");
            }

            // Check for other expected groups
            for (const auto& expectedGroup : m_manifest->groups) {
                bool found = false;
                for (const auto& actualGroup : result.actualGroups) {
                    if (_wcsicmp(expectedGroup.c_str(), actualGroup.c_str()) == 0) {
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    result.missingGroups.push_back(expectedGroup);
                }
            }

            result.isInExpectedGroups = result.missingGroups.empty();
        } else {
            // No manifest - just verify account exists and is usable
            result.isInExpectedGroups = true;
        }

        // Determine overall status
        if (!result.accountActive) {
            result.status = AuditStatus::FAIL;
            result.errorMessage = L"Account is disabled";
        } else if (!result.accountNotLocked) {
            result.status = AuditStatus::FAIL;
            result.errorMessage = L"Account is locked out";
        } else if (m_manifest && m_manifest->isAdmin && !result.isAdminAsExpected) {
            result.status = AuditStatus::FAIL;
            result.errorMessage = L"Account should be Administrator but is not in Administrators group";
        } else if (!result.missingGroups.empty()) {
            result.status = AuditStatus::WARNING;
            result.errorMessage = L"Missing some expected group memberships";
        } else {
            result.status = AuditStatus::OK;
        }

        OwLog::Info(L"Identity audit " + StatusToString(result.status) + 
                   L": Account " + (result.accountExists ? L"exists" : L"missing") +
                   L", Active: " + (result.accountActive ? L"Yes" : L"No") +
                   L", Admin: " + (result.isAdminAsExpected ? L"Yes" : L"No"),
                   L"MigrationAuditor");

        return result;
    }

    // =========================================================================
    // Stage 2: Registry Audit
    // =========================================================================

    RegistryAuditResult MigrationAuditor::AuditRegistry() {
        RegistryAuditResult result;
        result.expectedProfilePath = m_profilePath;

        OwLog::Debug(L"Auditing registry for user: " + m_username, L"MigrationAuditor");

        // Find the SID in ProfileList
        std::wstring userSid = m_userSid;
        if (userSid.empty()) {
            userSid = FindSidInProfileList(m_username);
        }

        if (userSid.empty()) {
            result.status = AuditStatus::FAIL;
            result.errorMessage = L"Could not find SID for user in ProfileList";
            result.lastError = GetLastError();
            OwLog::Error(L"Registry audit FAILED: " + result.errorMessage, L"MigrationAuditor");
            return result;
        }

        // Build registry path
        // Use KEY_WOW64_64KEY to avoid WOW64 redirection on x86 builds
        std::wstring profileListPath = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList\\" + userSid;
        result.profileListKeyPath = L"HKLM\\" + profileListPath;

        HKEY hKey = nullptr;
        REGSAM samDesired = KEY_READ | KEY_WOW64_64KEY;

        LSTATUS regStatus = RegOpenKeyExW(
            HKEY_LOCAL_MACHINE,
            profileListPath.c_str(),
            0,
            samDesired,
            &hKey
        );

        if (regStatus != ERROR_SUCCESS) {
            result.status = AuditStatus::FAIL;
            result.profileKeyExists = false;
            result.lastError = static_cast<DWORD>(regStatus);
            result.errorMessage = L"ProfileList key not found for SID: " + userSid;
            OwLog::Error(L"Registry audit FAILED: " + result.errorMessage, L"MigrationAuditor");
            return result;
        }

        result.profileKeyExists = true;

        // Read ProfileImagePath value
        wchar_t profilePath[MAX_PATH * 2] = {0};
        DWORD pathLen = sizeof(profilePath);
        DWORD valueType = 0;

        regStatus = RegQueryValueExW(
            hKey,
            L"ProfileImagePath",
            nullptr,
            &valueType,
            reinterpret_cast<LPBYTE>(profilePath),
            &pathLen
        );

        if (regStatus != ERROR_SUCCESS) {
            RegCloseKey(hKey);
            result.status = AuditStatus::FAIL;
            result.lastError = static_cast<DWORD>(regStatus);
            result.errorMessage = L"ProfileImagePath value not found";
            OwLog::Error(L"Registry audit FAILED: " + result.errorMessage, L"MigrationAuditor");
            return result;
        }

        // Expand environment variables if present (REG_EXPAND_SZ)
        if (valueType == REG_EXPAND_SZ) {
            wchar_t expandedPath[MAX_PATH * 2] = {0};
            ExpandEnvironmentStringsW(profilePath, expandedPath, _countof(expandedPath));
            result.profileImagePath = expandedPath;
        } else {
            result.profileImagePath = profilePath;
        }

        // Read State value (optional)
        DWORD stateValue = 0;
        DWORD stateLen = sizeof(stateValue);
        if (RegQueryValueExW(hKey, L"State", nullptr, nullptr,
            reinterpret_cast<LPBYTE>(&stateValue), &stateLen) == ERROR_SUCCESS) {
            result.profileState = stateValue;
            // State flags interpretation:
            // 0x0001 = Mandatory profile
            // 0x0002 = Profile update required
            // 0x0004 = New local profile
            // 0x0008 = New central profile
            result.isTemporaryProfile = (stateValue & 0x0800) != 0; // Temp profile flag
        }

        RegCloseKey(hKey);

        // Normalize paths for comparison
        std::wstring normalizedActual = result.profileImagePath;
        std::wstring normalizedExpected = m_profilePath;

        // Remove trailing slashes
        while (!normalizedActual.empty() && 
               (normalizedActual.back() == L'\\' || normalizedActual.back() == L'/')) {
            normalizedActual.pop_back();
        }
        while (!normalizedExpected.empty() && 
               (normalizedExpected.back() == L'\\' || normalizedExpected.back() == L'/')) {
            normalizedExpected.pop_back();
        }

        // Case-insensitive comparison
        result.pathMatchesExactly = _wcsicmp(normalizedActual.c_str(), normalizedExpected.c_str()) == 0;

        // Check if .bak suffix (backup/temporary profile)
        result.isBackupProfile = normalizedActual.length() > 4 && 
            _wcsicmp(normalizedActual.substr(normalizedActual.length() - 4).c_str(), L".bak") == 0;

        // Check if path exists on disk
        std::error_code ec;
        result.pathExistsOnDisk = fs::exists(result.profileImagePath, ec);

        // Determine status
        if (!result.pathMatchesExactly) {
            result.status = AuditStatus::FAIL;
            result.errorMessage = L"ProfileImagePath does not match expected profile path!\n"
                                 L"Expected: " + normalizedExpected + L"\n"
                                 L"Actual: " + normalizedActual;
            OwLog::Error(L"Registry audit FAILED: Path mismatch", L"MigrationAuditor");
        } else if (result.isTemporaryProfile) {
            result.status = AuditStatus::WARNING;
            result.errorMessage = L"Profile is marked as temporary";
        } else if (result.isBackupProfile) {
            result.status = AuditStatus::WARNING;
            result.errorMessage = L"Profile path has .bak suffix (backup profile)";
        } else if (!result.pathExistsOnDisk) {
            result.status = AuditStatus::FAIL;
            result.errorMessage = L"Profile path exists in registry but not on disk";
        } else {
            result.status = AuditStatus::OK;
        }

        OwLog::Info(L"Registry audit " + StatusToString(result.status) + 
                   L": " + result.profileImagePath, L"MigrationAuditor");

        return result;
    }

    // =========================================================================
    // Stage 3: Data Integrity Audit
    // =========================================================================

    IntegrityAuditResult MigrationAuditor::AuditIntegrity(double sizeTolerance) {
        IntegrityAuditResult result;

        OwLog::Debug(L"Auditing data integrity for: " + m_profilePath, L"MigrationAuditor");

        // Check if profile directory exists
        std::error_code ec;
        if (!fs::exists(m_profilePath, ec)) {
            result.status = AuditStatus::FAIL;
            result.errorMessage = L"Profile directory does not exist: " + m_profilePath;
            OwLog::Error(L"Integrity audit FAILED: " + result.errorMessage, L"MigrationAuditor");
            return result;
        }

        // Get actual size and file count
        result.actualSize = GetDirectorySize(m_profilePath);
        result.actualFileCount = CountFilesInDirectory(m_profilePath);
        result.actualDirCount = CountDirectoriesInDirectory(m_profilePath);

        // Get expected values from manifest
        if (m_manifest) {
            result.expectedSize = m_manifest->integrity.totalUncompressedSize;
            result.expectedFileCount = m_manifest->integrity.totalFileCount;
            result.expectedDirCount = m_manifest->integrity.totalDirectoryCount;
            result.skippedSizeFromManifest = m_manifest->integrity.skipped.totalSkippedSize;
        }

        // Calculate differences
        result.sizeDifference = static_cast<int64_t>(result.actualSize) - 
                               static_cast<int64_t>(result.expectedSize);
        result.fileCountDifference = static_cast<int64_t>(result.actualFileCount) - 
                                    static_cast<int64_t>(result.expectedFileCount);

        if (result.expectedSize > 0) {
            result.sizeDifferencePercent = 
                (static_cast<double>(std::abs(result.sizeDifference)) / 
                 static_cast<double>(result.expectedSize)) * 100.0;
        }

        // Smart check: If size differs, check if it's explained by skipped files
        if (result.sizeDifference < 0 && result.skippedSizeFromManifest > 0) {
            // We have less data than original - this could be due to exclusions
            // Check if ActualSize + SkippedSize ? OriginalSize
            if (m_manifest && m_manifest->integrity.originalProfileSize > 0) {
                int64_t originalSize = static_cast<int64_t>(m_manifest->integrity.originalProfileSize);
                int64_t restoredPlusSkipped = static_cast<int64_t>(result.actualSize) + 
                                              static_cast<int64_t>(result.skippedSizeFromManifest);
                int64_t diff = std::abs(originalSize - restoredPlusSkipped);
                double diffPercent = (static_cast<double>(diff) / static_cast<double>(originalSize)) * 100.0;
                
                if (diffPercent < 5.0) {  // Within 5% tolerance
                    result.sizeDifferenceExplained = true;
                    result.sizeExplanation = L"Size difference explained by " + 
                        std::to_wstring(result.skippedSizeFromManifest / 1024 / 1024) + 
                        L" MB of excluded files (cache, temp, etc.)";
                }
            }
        }

        // Critical files spot check
        std::vector<std::pair<std::wstring, std::wstring*>> criticalFiles = {
            {L"NTUSER.DAT", nullptr},
            {L"AppData\\Roaming", nullptr},
            {L"Desktop", nullptr},
            {L"Documents", nullptr}
        };

        result.ntuserDatExists = fs::exists(m_profilePath + L"\\NTUSER.DAT", ec);
        result.appDataRoamingExists = fs::exists(m_profilePath + L"\\AppData\\Roaming", ec);
        result.desktopExists = fs::exists(m_profilePath + L"\\Desktop", ec);

        if (result.ntuserDatExists) {
            result.verifiedCriticalFiles.push_back(L"NTUSER.DAT");
        } else {
            result.missingCriticalFiles.push_back(L"NTUSER.DAT");
        }

        if (result.appDataRoamingExists) {
            result.verifiedCriticalFiles.push_back(L"AppData\\Roaming");
        } else {
            result.missingCriticalFiles.push_back(L"AppData\\Roaming");
        }

        if (result.desktopExists) {
            result.verifiedCriticalFiles.push_back(L"Desktop");
        } else {
            result.missingCriticalFiles.push_back(L"Desktop");
        }

        // Determine status
        bool hasCriticalMissing = !result.ntuserDatExists || !result.desktopExists;
        bool sizeOk = (result.expectedSize == 0) || 
                      (result.sizeDifferencePercent <= (sizeTolerance * 100.0)) ||
                      result.sizeDifferenceExplained;

        if (hasCriticalMissing) {
            result.status = AuditStatus::FAIL;
            result.errorMessage = L"Critical files missing: ";
            for (const auto& f : result.missingCriticalFiles) {
                result.errorMessage += f + L" ";
            }
        } else if (!sizeOk && !result.sizeDifferenceExplained) {
            result.status = AuditStatus::FAIL;
            result.errorMessage = L"Size mismatch exceeds tolerance: " +
                std::to_wstring(result.sizeDifferencePercent) + L"% difference";
        } else if (result.sizeDifferenceExplained) {
            result.status = AuditStatus::WARNING;
            result.errorMessage = result.sizeExplanation;
        } else {
            result.status = AuditStatus::OK;
        }

        OwLog::Info(L"Integrity audit " + StatusToString(result.status) + 
                   L": " + std::to_wstring(result.actualFileCount) + L" files, " +
                   std::to_wstring(result.actualSize / 1024 / 1024) + L" MB", L"MigrationAuditor");

        return result;
    }

    // =========================================================================
    // Stage 4: Security Audit
    // =========================================================================

    SecurityAuditResult MigrationAuditor::AuditSecurity(int sampleCount) {
        SecurityAuditResult result;
        result.expectedOwnerSid = m_userSid;

        OwLog::Debug(L"Auditing security/ACLs for: " + m_profilePath, L"MigrationAuditor");

        if (m_userSid.empty()) {
            result.status = AuditStatus::FAIL;
            result.errorMessage = L"Could not determine SID for new user";
            OwLog::Error(L"Security audit FAILED: " + result.errorMessage, L"MigrationAuditor");
            return result;
        }

        // Find sample files from Documents folder
        std::wstring documentsPath = m_profilePath + L"\\Documents";
        std::error_code ec;
        
        if (!fs::exists(documentsPath, ec)) {
            // Try Desktop if Documents doesn't exist
            documentsPath = m_profilePath + L"\\Desktop";
        }

        if (!fs::exists(documentsPath, ec)) {
            // Use profile root
            documentsPath = m_profilePath;
        }

        // Get list of regular files to sample
        std::vector<std::wstring> filesToCheck;
        try {
            for (const auto& entry : fs::recursive_directory_iterator(
                    documentsPath, fs::directory_options::skip_permission_denied)) {
                if (entry.is_regular_file()) {
                    filesToCheck.push_back(entry.path().wstring());
                    if (filesToCheck.size() >= 100) break;  // Limit search
                }
            }
        } catch (...) {
            // Ignore enumeration errors
        }

        if (filesToCheck.empty()) {
            // No files to check - look at profile root
            result.status = AuditStatus::WARNING;
            result.errorMessage = L"No files found to verify ownership";
            OwLog::Warn(L"Security audit WARNING: " + result.errorMessage, L"MigrationAuditor");
            return result;
        }

        // Randomly sample files
        std::random_device rd;
        std::mt19937 gen(rd());
        std::shuffle(filesToCheck.begin(), filesToCheck.end(), gen);

        int filesToSample = (std::min)(sampleCount, static_cast<int>(filesToCheck.size()));

        // Old SID from manifest (to detect if files still belong to old user)
        std::wstring oldSid;
        if (m_manifest) {
            oldSid = m_manifest->originalSid;
        }

        for (int i = 0; i < filesToSample; i++) {
            const std::wstring& filePath = filesToCheck[i];
            std::wstring ownerSid = GetFileOwnerSid(filePath);

            result.filesChecked++;

            if (ownerSid.empty()) {
                continue;  // Could not get owner
            }

            // Store first file as sample
            if (result.sampleFilePath.empty()) {
                result.sampleFilePath = filePath;
                result.ownerSid = ownerSid;
                result.ownerAccountName = ResolveAccountName(ownerSid);
            }

            // Compare owner
            if (_wcsicmp(ownerSid.c_str(), m_userSid.c_str()) == 0) {
                result.filesWithCorrectOwner++;
                result.ownerIsNewUser = true;
            } else if (!oldSid.empty() && _wcsicmp(ownerSid.c_str(), oldSid.c_str()) == 0) {
                result.filesWithOldOwner++;
                result.ownerIsOldUser = true;
            } else if (ownerSid.find(L"S-1-5-18") != std::wstring::npos) {
                // SYSTEM
                result.filesWithOtherOwner++;
                result.ownerIsSystem = true;
            } else if (ownerSid.find(L"S-1-5-32-544") != std::wstring::npos) {
                // Administrators
                result.filesWithOtherOwner++;
                result.ownerIsAdmin = true;
            } else {
                result.filesWithOtherOwner++;
            }
        }

        // Check DACL presence on sample file
        if (!result.sampleFilePath.empty()) {
            PSECURITY_DESCRIPTOR pSD = nullptr;
            DWORD sdResult = GetNamedSecurityInfoW(
                result.sampleFilePath.c_str(),
                SE_FILE_OBJECT,
                DACL_SECURITY_INFORMATION | OWNER_SECURITY_INFORMATION,
                nullptr, nullptr, nullptr, nullptr, &pSD
            );

            if (sdResult == ERROR_SUCCESS && pSD) {
                BOOL daclPresent = FALSE;
                BOOL daclDefaulted = FALSE;
                PACL pDacl = nullptr;
                
                if (GetSecurityDescriptorDacl(pSD, &daclPresent, &pDacl, &daclDefaulted)) {
                    result.daclPresent = (daclPresent == TRUE);
                }
                LocalFree(pSD);
            }
        }

        // Determine status
        if (result.filesChecked == 0) {
            result.status = AuditStatus::WARNING;
            result.errorMessage = L"Could not check file ownership";
        } else if (result.filesWithOldOwner > 0) {
            result.status = AuditStatus::FAIL;
            result.errorMessage = L"CRITICAL: Files still owned by old user SID! (" +
                std::to_wstring(result.filesWithOldOwner) + L"/" + 
                std::to_wstring(result.filesChecked) + L" files)\n"
                L"The ACL remapping may have failed. User may not have access to their files.";
            OwLog::Error(L"Security audit FAILED: " + result.errorMessage, L"MigrationAuditor");
        } else if (result.filesWithCorrectOwner == 0 && result.filesWithOtherOwner > 0) {
            result.status = AuditStatus::WARNING;
            result.errorMessage = L"Files owned by SYSTEM or Administrators, not the new user. "
                L"This may be acceptable but verify user can access their files.";
        } else {
            result.status = AuditStatus::OK;
            result.newUserHasAccess = true;
        }

        OwLog::Info(L"Security audit " + StatusToString(result.status) + 
                   L": " + std::to_wstring(result.filesWithCorrectOwner) + L"/" +
                   std::to_wstring(result.filesChecked) + L" files with correct owner",
                   L"MigrationAuditor");

        return result;
    }

    // =========================================================================
    // Report Generation
    // =========================================================================

    std::wstring MigrationAuditor::GenerateReport(
        const MigrationAuditReport& report,
        const std::wstring& outputPath,
        bool verbose)
    {
        std::wstring finalPath = outputPath;
        if (finalPath.empty()) {
            auto now = std::time(nullptr);
            std::tm tm;
            localtime_s(&tm, &now);
            std::wstringstream ss;
            ss << m_profilePath << L"\\AuditReport_" 
               << std::put_time(&tm, L"%Y%m%d_%H%M%S") << L".txt";
            finalPath = ss.str();
        }

        OwLog::Info(L"Generating audit report: " + finalPath, L"MigrationAuditor");

        try {
            std::wofstream file(finalPath, std::ios::out | std::ios::trunc);
            if (!file.is_open()) {
                OwLog::Error(L"Cannot create report file: " + finalPath, L"MigrationAuditor");
                return L"";
            }

            // Write BOM for Unicode
            file << L'\xFEFF';

            // Header
            file << L"================================================================================\n";
            file << L"                    OPENWIZZ MIGRATION AUDIT REPORT\n";
            file << L"================================================================================\n\n";

            // Timestamp
            auto now = std::time(nullptr);
            std::tm tm;
            localtime_s(&tm, &now);
            file << L"Generated: " << std::put_time(&tm, L"%Y-%m-%d %H:%M:%S") << L"\n";
            file << L"Profile: " << report.profilePath << L"\n";
            file << L"Username: " << report.username << L"\n";
            file << L"Manifest: " << report.manifestPath << L"\n\n";

            // Overall Summary
            file << L"--------------------------------------------------------------------------------\n";
            file << L"                              SUMMARY\n";
            file << L"--------------------------------------------------------------------------------\n\n";
            
            file << L"Overall Status: " << StatusToPrefix(report.overallStatus) << L"\n\n";
            file << L"Total Checks: " << report.totalChecks << L"\n";
            file << L"  - Passed:   " << report.passedChecks << L"\n";
            file << L"  - Warnings: " << report.warningChecks << L"\n";
            file << L"  - Failed:   " << report.failedChecks << L"\n";
            file << L"  - Skipped:  " << report.skippedChecks << L"\n\n";

            // Stage 1: Identity Audit
            file << L"--------------------------------------------------------------------------------\n";
            file << L"[1/4] IDENTITY AUDIT (SAM Database)\n";
            file << L"--------------------------------------------------------------------------------\n\n";
            
            file << StatusToPrefix(report.identityAudit.status) << L" Account verification\n";
            
            if (verbose || report.identityAudit.status != AuditStatus::OK) {
                file << L"    Account Name: " << report.identityAudit.accountName << L"\n";
                file << L"    Account Exists: " << (report.identityAudit.accountExists ? L"Yes" : L"No") << L"\n";
                file << L"    Account Active: " << (report.identityAudit.accountActive ? L"Yes" : L"No") << L"\n";
                file << L"    Account Not Locked: " << (report.identityAudit.accountNotLocked ? L"Yes" : L"No") << L"\n";
                file << L"    Is Administrator: " << (report.identityAudit.isAdminAsExpected ? L"Yes" : L"No") << L"\n";
                file << L"    New SID: " << report.identityAudit.newSid << L"\n";
                
                if (!report.identityAudit.actualGroups.empty()) {
                    file << L"    Groups: ";
                    for (size_t i = 0; i < report.identityAudit.actualGroups.size(); i++) {
                        if (i > 0) file << L", ";
                        file << report.identityAudit.actualGroups[i];
                    }
                    file << L"\n";
                }
                
                if (!report.identityAudit.errorMessage.empty()) {
                    file << L"    Note: " << report.identityAudit.errorMessage << L"\n";
                }
            }
            file << L"\n";

            // Stage 2: Registry Audit
            file << L"--------------------------------------------------------------------------------\n";
            file << L"[2/4] REGISTRY AUDIT (ProfileList)\n";
            file << L"--------------------------------------------------------------------------------\n\n";
            
            file << StatusToPrefix(report.registryAudit.status) << L" Profile registry key verification\n";
            
            if (verbose || report.registryAudit.status != AuditStatus::OK) {
                file << L"    Registry Key: " << report.registryAudit.profileListKeyPath << L"\n";
                file << L"    Key Exists: " << (report.registryAudit.profileKeyExists ? L"Yes" : L"No") << L"\n";
                file << L"    ProfileImagePath: " << report.registryAudit.profileImagePath << L"\n";
                file << L"    Expected Path: " << report.registryAudit.expectedProfilePath << L"\n";
                file << L"    Paths Match: " << (report.registryAudit.pathMatchesExactly ? L"Yes" : L"NO!") << L"\n";
                file << L"    Path Exists on Disk: " << (report.registryAudit.pathExistsOnDisk ? L"Yes" : L"No") << L"\n";
                
                if (report.registryAudit.isTemporaryProfile) {
                    file << L"    WARNING: Profile marked as temporary!\n";
                }
                if (report.registryAudit.isBackupProfile) {
                    file << L"    WARNING: Profile path has .bak suffix (backup profile)\n";
                }
                
                if (!report.registryAudit.errorMessage.empty()) {
                    file << L"    Note: " << report.registryAudit.errorMessage << L"\n";
                }
            }
            file << L"\n";

            // Stage 3: Data Integrity Audit
            file << L"--------------------------------------------------------------------------------\n";
            file << L"[3/4] DATA INTEGRITY AUDIT (Filesystem)\n";
            file << L"--------------------------------------------------------------------------------\n\n";
            
            file << StatusToPrefix(report.integrityAudit.status) << L" Data integrity verification\n";
            
            if (verbose || report.integrityAudit.status != AuditStatus::OK) {
                file << L"    Expected Size: " << (report.integrityAudit.expectedSize / 1024 / 1024) << L" MB\n";
                file << L"    Actual Size: " << (report.integrityAudit.actualSize / 1024 / 1024) << L" MB\n";
                file << L"    Size Difference: " << (report.integrityAudit.sizeDifference / 1024 / 1024) << L" MB ";
                file << L"(" << std::fixed << std::setprecision(1) << report.integrityAudit.sizeDifferencePercent << L"%)\n";
                
                if (report.integrityAudit.sizeDifferenceExplained) {
                    file << L"    " << report.integrityAudit.sizeExplanation << L"\n";
                }
                
                file << L"    Expected Files: " << report.integrityAudit.expectedFileCount << L"\n";
                file << L"    Actual Files: " << report.integrityAudit.actualFileCount << L"\n";
                
                file << L"\n    Critical Files Check:\n";
                file << L"      " << (report.integrityAudit.ntuserDatExists ? L"[OK]" : L"[MISSING]") << L" NTUSER.DAT\n";
                file << L"      " << (report.integrityAudit.appDataRoamingExists ? L"[OK]" : L"[MISSING]") << L" AppData\\Roaming\n";
                file << L"      " << (report.integrityAudit.desktopExists ? L"[OK]" : L"[MISSING]") << L" Desktop\n";
                
                if (!report.integrityAudit.errorMessage.empty()) {
                    file << L"    Note: " << report.integrityAudit.errorMessage << L"\n";
                }
            }
            file << L"\n";

            // Stage 4: Security Audit
            file << L"--------------------------------------------------------------------------------\n";
            file << L"[4/4] SECURITY AUDIT (ACLs / File Ownership)\n";
            file << L"--------------------------------------------------------------------------------\n\n";
            
            file << StatusToPrefix(report.securityAudit.status) << L" File ownership verification\n";
            
            if (verbose || report.securityAudit.status != AuditStatus::OK) {
                file << L"    Expected Owner SID: " << report.securityAudit.expectedOwnerSid << L"\n";
                file << L"    Sample File: " << report.securityAudit.sampleFilePath << L"\n";
                file << L"    Sample Owner: " << report.securityAudit.ownerAccountName;
                file << L" (" << report.securityAudit.ownerSid << L")\n";
                
                file << L"\n    Ownership Statistics (" << report.securityAudit.filesChecked << L" files sampled):\n";
                file << L"      - Correct Owner (new user): " << report.securityAudit.filesWithCorrectOwner << L"\n";
                file << L"      - Old Owner (migration issue!): " << report.securityAudit.filesWithOldOwner << L"\n";
                file << L"      - Other Owner (SYSTEM/Admin): " << report.securityAudit.filesWithOtherOwner << L"\n";
                
                if (report.securityAudit.filesWithOldOwner > 0) {
                    file << L"\n    *** CRITICAL: Files still belong to old user SID! ***\n";
                    file << L"    *** The new user may not have access to their files! ***\n";
                    file << L"    *** Run ACL remapping tool or take ownership manually. ***\n";
                }
                
                if (!report.securityAudit.errorMessage.empty()) {
                    file << L"    Note: " << report.securityAudit.errorMessage << L"\n";
                }
            }
            file << L"\n";

            // Footer
            file << L"================================================================================\n";
            file << L"                           END OF REPORT\n";
            file << L"================================================================================\n";

            file.close();

            OwLog::Success(L"Audit report generated: " + finalPath, L"MigrationAuditor");
            return finalPath;

        } catch (const std::exception& e) {
            OwLog::Error(L"Exception generating report: " + 
                        std::wstring(e.what(), e.what() + strlen(e.what())), L"MigrationAuditor");
            return L"";
        }
    }

    // =========================================================================
    // Utility Methods
    // =========================================================================

    std::wstring MigrationAuditor::GetUserSid(const std::wstring& username) {
        if (username.empty()) {
            return L"";
        }

        BYTE sidBuffer[SECURITY_MAX_SID_SIZE];
        DWORD sidSize = sizeof(sidBuffer);
        wchar_t domainName[256];
        DWORD domainSize = 256;
        SID_NAME_USE sidType;

        if (!LookupAccountNameW(nullptr, username.c_str(),
            sidBuffer, &sidSize, domainName, &domainSize, &sidType)) {
            return L"";
        }

        LPWSTR sidString = nullptr;
        if (!ConvertSidToStringSidW(reinterpret_cast<PSID>(sidBuffer), &sidString)) {
            return L"";
        }

        std::wstring result = sidString;
        LocalFree(sidString);
        return result;
    }

    std::wstring MigrationAuditor::GetFileOwnerSid(const std::wstring& filePath) {
        PSID pOwnerSid = nullptr;
        PSECURITY_DESCRIPTOR pSD = nullptr;

        DWORD result = GetNamedSecurityInfoW(
            filePath.c_str(),
            SE_FILE_OBJECT,
            OWNER_SECURITY_INFORMATION,
            &pOwnerSid,
            nullptr, nullptr, nullptr,
            &pSD
        );

        if (result != ERROR_SUCCESS || !pOwnerSid) {
            if (pSD) LocalFree(pSD);
            return L"";
        }

        LPWSTR sidString = nullptr;
        if (!ConvertSidToStringSidW(pOwnerSid, &sidString)) {
            LocalFree(pSD);
            return L"";
        }

        std::wstring ownerSid = sidString;
        LocalFree(sidString);
        LocalFree(pSD);

        return ownerSid;
    }

    std::wstring MigrationAuditor::StatusToString(AuditStatus status) {
        switch (status) {
            case AuditStatus::OK: return L"OK";
            case AuditStatus::WARNING: return L"WARNING";
            case AuditStatus::FAIL: return L"FAILED";
            case AuditStatus::SKIPPED: return L"SKIPPED";
            default: return L"UNKNOWN";
        }
    }

    std::wstring MigrationAuditor::StatusToPrefix(AuditStatus status) {
        switch (status) {
            case AuditStatus::OK: return L"[OK]";
            case AuditStatus::WARNING: return L"[WARNING]";
            case AuditStatus::FAIL: return L"[FAIL]";
            case AuditStatus::SKIPPED: return L"[SKIPPED]";
            default: return L"[???]";
        }
    }

    std::wstring MigrationAuditor::FindSidInProfileList(const std::wstring& username) {
        // Use KEY_WOW64_64KEY to avoid WOW64 redirection
        HKEY hKey;
        REGSAM samDesired = KEY_READ | KEY_WOW64_64KEY;

        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList",
            0, samDesired, &hKey) != ERROR_SUCCESS) {
            return L"";
        }

        std::wstring foundSid;
        DWORD index = 0;
        wchar_t subkeyName[256];
        DWORD subkeyLen;

        while (true) {
            subkeyLen = _countof(subkeyName);
            if (RegEnumKeyExW(hKey, index++, subkeyName, &subkeyLen,
                nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) {
                break;
            }

            // Skip non-user SIDs
            if (wcsncmp(subkeyName, L"S-1-5-21-", 9) != 0) {
                continue;
            }

            // Open subkey to check ProfileImagePath
            HKEY hSubKey;
            if (RegOpenKeyExW(hKey, subkeyName, 0, samDesired, &hSubKey) == ERROR_SUCCESS) {
                wchar_t profilePath[MAX_PATH * 2] = {0};
                DWORD pathLen = sizeof(profilePath);

                if (RegQueryValueExW(hSubKey, L"ProfileImagePath", nullptr, nullptr,
                    reinterpret_cast<LPBYTE>(profilePath), &pathLen) == ERROR_SUCCESS) {
                    
                    // Extract username from path
                    std::wstring pathStr = profilePath;
                    size_t lastSlash = pathStr.find_last_of(L"\\/");
                    if (lastSlash != std::wstring::npos) {
                        std::wstring pathUsername = pathStr.substr(lastSlash + 1);
                        if (_wcsicmp(pathUsername.c_str(), username.c_str()) == 0) {
                            foundSid = subkeyName;
                            RegCloseKey(hSubKey);
                            break;
                        }
                    }
                }
                RegCloseKey(hSubKey);
            }
        }

        RegCloseKey(hKey);
        return foundSid;
    }

    uint64_t MigrationAuditor::GetDirectorySize(const std::wstring& directory) {
        uint64_t totalSize = 0;

        try {
            for (const auto& entry : fs::recursive_directory_iterator(
                    directory, fs::directory_options::skip_permission_denied)) {
                if (entry.is_regular_file()) {
                    std::error_code ec;
                    auto fileSize = entry.file_size(ec);
                    if (!ec) {
                        totalSize += fileSize;
                    }
                }
            }
        } catch (...) {
            // Ignore errors
        }

        return totalSize;
    }

    uint64_t MigrationAuditor::CountFilesInDirectory(const std::wstring& directory) {
        uint64_t count = 0;

        try {
            for (const auto& entry : fs::recursive_directory_iterator(
                    directory, fs::directory_options::skip_permission_denied)) {
                if (entry.is_regular_file()) {
                    count++;
                }
            }
        } catch (...) {
            // Ignore errors
        }

        return count;
    }

    uint64_t MigrationAuditor::CountDirectoriesInDirectory(const std::wstring& directory) {
        uint64_t count = 0;

        try {
            for (const auto& entry : fs::recursive_directory_iterator(
                    directory, fs::directory_options::skip_permission_denied)) {
                if (entry.is_directory()) {
                    count++;
                }
            }
        } catch (...) {
            // Ignore errors
        }

        return count;
    }

    std::vector<std::wstring> MigrationAuditor::GetFilesInDirectory(
        const std::wstring& directory,
        bool recursive,
        int maxFiles)
    {
        std::vector<std::wstring> files;

        try {
            if (recursive) {
                for (const auto& entry : fs::recursive_directory_iterator(
                        directory, fs::directory_options::skip_permission_denied)) {
                    if (entry.is_regular_file()) {
                        files.push_back(entry.path().wstring());
                        if (maxFiles > 0 && static_cast<int>(files.size()) >= maxFiles) {
                            break;
                        }
                    }
                }
            } else {
                for (const auto& entry : fs::directory_iterator(directory)) {
                    if (entry.is_regular_file()) {
                        files.push_back(entry.path().wstring());
                        if (maxFiles > 0 && static_cast<int>(files.size()) >= maxFiles) {
                            break;
                        }
                    }
                }
            }
        } catch (...) {
            // Ignore errors
        }

        return files;
    }

    std::wstring MigrationAuditor::ResolveAccountName(const std::wstring& sidString) {
        if (sidString.empty()) {
            return L"<unknown>";
        }

        PSID pSid = nullptr;
        if (!ConvertStringSidToSidW(sidString.c_str(), &pSid)) {
            return sidString;  // Return SID string if conversion fails
        }

        wchar_t accountName[256] = {0};
        wchar_t domainName[256] = {0};
        DWORD accountLen = 256;
        DWORD domainLen = 256;
        SID_NAME_USE sidType;

        if (!LookupAccountSidW(nullptr, pSid, 
            accountName, &accountLen, 
            domainName, &domainLen, &sidType)) {
            LocalFree(pSid);
            return sidString;  // Return SID string if lookup fails
        }

        LocalFree(pSid);

        std::wstring result;
        if (domainName[0] != L'\0') {
            result = std::wstring(domainName) + L"\\" + accountName;
        } else {
            result = accountName;
        }

        return result;
    }

} // namespace MigrationTool

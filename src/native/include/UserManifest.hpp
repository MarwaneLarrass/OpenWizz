// ============================================================================
// UserManifest.hpp - User Profile Manifest for Export/Import
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY, without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <map>
#include <ctime>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <Windows.h>
#include <lm.h>
#include "ErrorHandling.hpp"

namespace MigrationTool {

    // =========================================================================
    // Enumerations
    // =========================================================================
    
    enum class UserAccountType {
        Standard = 0,
        Administrator = 1,
        Guest = 2
    };

    enum class ExclusionReason {
        None = 0,
        CacheFile,
        TempFile,
        OutlookOST,
        RecycleBin,
        SystemFile,
        JunctionPoint,
        LargeFile,
        ExtensionExcluded,
        FolderExcluded,
        AccessDenied,
        UserExcluded
    };

    // =========================================================================
    // Skipped File Structures
    // =========================================================================
    
    struct SkippedFileInfo {
        std::wstring filePath;
        uint64_t sizeBytes = 0;
        ExclusionReason reason = ExclusionReason::None;
        std::wstring reasonDescription;
    };

    struct SkippedData {
        uint64_t totalSkippedSize = 0;
        uint64_t skippedFileCount = 0;
        uint64_t skippedFolderCount = 0;
        
        uint64_t cacheFilesSize = 0;
        uint64_t cacheFilesCount = 0;
        uint64_t tempFilesSize = 0;
        uint64_t tempFilesCount = 0;
        uint64_t outlookOstSize = 0;
        uint64_t outlookOstCount = 0;
        uint64_t recycleBinSize = 0;
        uint64_t recycleBinCount = 0;
        uint64_t largeFilesSize = 0;
        uint64_t largeFilesCount = 0;
        uint64_t accessDeniedSize = 0;
        uint64_t accessDeniedCount = 0;
        uint64_t otherExcludedSize = 0;
        uint64_t otherExcludedCount = 0;
        
        std::vector<SkippedFileInfo> skippedFiles;
        bool detailedListTruncated = false;
        size_t maxDetailedEntries = 1000;
        
        void AddSkipped(const std::wstring& path, uint64_t size, ExclusionReason reason);
        std::wstring GetSummaryString() const;
    };

    // =========================================================================
    // Export/Import Settings
    // =========================================================================
    
    struct ExportSettings {
        bool includeDocuments = true;
        bool includeDesktop = true;
        bool includeDownloads = true;
        bool includePictures = true;
        bool includeVideos = true;
        bool includeMusic = true;
        bool includeAppDataRoaming = true;
        bool includeAppDataLocal = false;
        bool includeAppDataLocalLow = false;
        bool includeFavorites = true;
        bool includeContacts = false;
        bool includeSavedGames = false;
        bool includeLinks = false;
        bool includeSearches = false;
        bool includeOneDrive = false;
        bool includeRegistry = true;
        bool includeWiFi = true;
        
        bool enableSmartFilter = true;
        bool excludeOutlookOst = true;
        bool excludeTempFiles = true;
        bool excludeRecycleBin = true;
        bool excludeBrowserCache = true;
        uint64_t maxFileSizeBytes = 0;
        bool trackSkippedDetails = true;
    };

    struct ImportSettings {
        bool restoreDocuments = true;
        bool restoreDesktop = true;
        bool restoreDownloads = true;
        bool restorePictures = true;
        bool restoreVideos = true;
        bool restoreMusic = true;
        bool restoreAppDataRoaming = true;
        bool restoreAppDataLocal = false;
        bool restoreAppDataLocalLow = false;
        bool restoreFavorites = true;
        bool restoreContacts = false;
        bool restoreSavedGames = false;
        bool restoreLinks = false;
        bool restoreSearches = false;
        bool restoreOneDrive = false;
        bool restoreRegistry = false;
        bool restoreWiFi = true;
        
        bool overwriteExisting = true;
        bool verifyIntegrity = true;
        bool forceCreateUser = true;
        bool makeAdminIfWasAdmin = true;
        bool generateReport = true;
    };

    // =========================================================================
    // Integrity Structures
    // =========================================================================
    
    struct FolderIntegrityInfo {
        std::wstring folderName;
        std::wstring relativePath;
        uint64_t uncompressedSize = 0;
        uint64_t fileCount = 0;
        uint64_t directoryCount = 0;
        std::wstring checksum;
        bool included = false;
        bool verified = false;
    };

    struct IntegrityManifest {
        uint64_t totalUncompressedSize = 0;
        uint64_t totalCompressedSize = 0;
        uint64_t totalFileCount = 0;
        uint64_t totalDirectoryCount = 0;
        
        SkippedData skipped;
        uint64_t originalProfileSize = 0;
        uint64_t originalFileCount = 0;
        
        std::wstring globalChecksum;
        std::wstring manifestChecksum;
        
        std::map<std::wstring, FolderIntegrityInfo> folders;
        
        uint64_t wifiProfileCount = 0;
        uint64_t registryKeysExported = 0;
        std::wstring registryChecksum;
        
        bool integrityVerified = false;
        std::wstring verificationError;
        
        std::wstring GetSizeDifferenceExplanation() const;
    };

    // =========================================================================
    // User Manifest Structure
    // =========================================================================
    
    struct UserManifest {
        // Identity
        std::wstring username;
        std::wstring fullName;
        std::wstring description;
        std::wstring originalSid;
        
        // Account Type
        UserAccountType accountType = UserAccountType::Standard;
        bool isLocalAccount = true;
        std::wstring domainName;
        
        // Groups
        std::vector<std::wstring> groups;
        bool isAdmin = false;
        bool isPowerUser = false;
        
        // Profile
        std::wstring originalProfilePath;
        uint64_t profileSizeBytes = 0;
        uint64_t fileCount = 0;
        
        // Export Info
        std::wstring exportVersion;
        std::wstring sourceComputerName;
        std::wstring sourceWindowsVersion;
        time_t exportTimestamp = 0;
        
        // Settings
        ExportSettings settings;
        IntegrityManifest integrity;
        
        // Content Flags
        bool hasWifiProfiles = false;
        bool hasRegistry = false;
        bool hasDocuments = false;
        bool hasDesktop = false;
        bool hasDownloads = false;
        bool hasAppData = false;
        bool hasPictures = false;
        bool hasVideos = false;
        bool hasMusic = false;
        
        // Checksums
        std::wstring manifestChecksum;
        std::wstring archiveChecksum;
    };

    // =========================================================================
    // Import Result
    // =========================================================================
    
    struct ImportResult {
        bool success = false;
        bool userCreated = false;
        bool userExisted = false;
        std::wstring targetUsername;
        std::wstring targetSid;
        std::wstring profilePath;
        
        bool passwordWasReset = false;
        std::wstring defaultPasswordUsed;
        bool passwordExpireSet = false;
        
        uint64_t bytesRestored = 0;
        uint64_t filesRestored = 0;
        uint64_t filesFailed = 0;
        bool integrityPassed = false;
        
        uint64_t expectedSize = 0;
        uint64_t actualSize = 0;
        int64_t sizeDifference = 0;
        
        uint64_t originalProfileSize = 0;
        uint64_t skippedSize = 0;
        std::wstring skippedExplanation;
        
        std::wstring errorMessage;
        std::vector<std::wstring> warnings;
        std::vector<std::wstring> failedFiles;
        std::vector<std::wstring> lockedFiles;
        
        std::wstring reportPath;
    };

    // =========================================================================
    // User Manifest Manager
    // =========================================================================
    
    class UserManifestManager {
    public:
        static constexpr const wchar_t* MANIFEST_FILENAME = L"user_manifest.ini";
        static constexpr const wchar_t* MANIFEST_XML_FILENAME = L"user_manifest.xml";
        static constexpr const wchar_t* INTEGRITY_FILENAME = L"integrity.dat";

        static UserManifest CreateFromUser(const std::wstring& username);
        static UserManifest CreateFromUserWithIntegrity(
            const std::wstring& username,
            const std::wstring& stagingPath,
            const ExportSettings& settings);

        static OwResult WriteManifestINI(const UserManifest& manifest, const std::wstring& directoryPath);
        static OwResult WriteManifestXML(const UserManifest& manifest, const std::wstring& directoryPath);
        static OwResult WriteIntegrityData(const IntegrityManifest& integrity, const std::wstring& directoryPath);

        static OwResult ReadManifestINI(const std::wstring& filePath, UserManifest& manifest);
        static OwResult ReadManifestXML(const std::wstring& filePath, UserManifest& manifest);
        static OwResult ReadIntegrityData(const std::wstring& filePath, IntegrityManifest& integrity);
        static OwResult ReadManifestAuto(const std::wstring& directoryPath, UserManifest& manifest);

        static OwResult ValidateManifest(const UserManifest& manifest);
        static OwResult ValidateIntegrity(const UserManifest& manifest, const std::wstring& restoredPath, ImportResult& result);

        static std::vector<std::wstring> GetUserGroups(const std::wstring& username);
        static bool IsUserAdmin(const std::wstring& username);
        static std::wstring GetComputerName();
        static std::wstring GetWindowsVersion();

    private:
        static void WriteINISection(std::wofstream& file, const std::wstring& section);
        static void WriteINIValue(std::wofstream& file, const std::wstring& key, const std::wstring& value);
        static std::wstring ReadINIValue(const std::wstring& content, const std::wstring& section, 
            const std::wstring& key, const std::wstring& defaultValue = L"");
        static bool ParseBool(const std::wstring& value);
        static std::wstring EscapeXML(const std::wstring& input);
    };

    // =========================================================================
    // Integrity Verifier
    // =========================================================================
    
    class IntegrityVerifier {
    public:
        static std::wstring CalculateFileChecksum(const std::wstring& filePath);
        static std::wstring CalculateDirectoryChecksum(const std::wstring& directoryPath);
        static uint64_t GetDirectorySize(const std::wstring& directoryPath);
        static uint64_t CountFiles(const std::wstring& directoryPath);
        static uint64_t CountDirectories(const std::wstring& directoryPath);
        static FolderIntegrityInfo CalculateFolderIntegrity(const std::wstring& folderPath, const std::wstring& folderName);
        static bool VerifyFolderIntegrity(const std::wstring& folderPath, const FolderIntegrityInfo& expected, std::wstring& errorMessage);
        static bool CompareDirectories(const std::wstring& source, const std::wstring& target, std::vector<std::wstring>& differences);
    };

    // =========================================================================
    // Force User Creation
    // =========================================================================
    
    struct ForceCreateUserResult {
        bool success = false;
        bool userCreated = false;
        bool userExisted = false;
        std::wstring username;
        std::wstring sid;
        std::wstring profilePath;
        DWORD lastError = 0;
        NET_API_STATUS netApiStatus = 0;
        std::wstring errorMessage;
        
        bool passwordReset = false;
        std::wstring passwordUsed;
        bool passwordIsTemporary = false;
        bool mustChangePassword = false;
    };

    ForceCreateUserResult ForceCreateUser(
        const std::wstring& username,
        bool makeAdmin = false,
        const std::wstring& description = L"",
        const std::wstring& accountPassword = L"");

    std::wstring GetExistingUserSid(const std::wstring& username);
    std::wstring GetOrCreateProfilePath(const std::wstring& username, const std::wstring& sid = L"");
    
    /// <summary>
    /// Registers a user profile path in Windows ProfileList registry
    /// This is CRITICAL to prevent Windows from creating .COMPUTERNAME suffixed directories
    /// </summary>
    /// <param name="username">Username</param>
    /// <param name="sid">User SID (must be valid)</param>
    /// <param name="profilePath">Full path to profile directory (e.g., C:\Users\username)</param>
    /// <returns>True if registration succeeded</returns>
    bool RegisterProfileInRegistry(
        const std::wstring& username,
        const std::wstring& sid,
        const std::wstring& profilePath);

    /// <summary>
    /// Removes orphaned ProfileList entries (from other SIDs) that point to
    /// the same profile folder as targetProfilePath.  Must be called BEFORE
    /// RegisterProfileInRegistry to prevent ProfSvc .COMPUTERNAME conflicts.
    /// </summary>
    bool CleanupConflictingProfileEntries(
        const std::wstring& targetSid,
        const std::wstring& targetProfilePath);

    /// <summary>
    /// After profile registration, verifies that Windows did not create a
    /// .COMPUTERNAME suffixed folder (e.g., user.MDORLY).  If it did, renames
    /// the folder to the expected path and updates the registry entry.
    /// </summary>
    bool VerifyAndFixProfilePath(
        const std::wstring& targetSid,
        const std::wstring& expectedProfilePath);

    // =========================================================================
    // Helper Function
    // =========================================================================
    
    inline std::wstring GetExclusionReasonDescription(ExclusionReason reason) {
        switch (reason) {
            case ExclusionReason::CacheFile: return L"Cache file";
            case ExclusionReason::TempFile: return L"Temporary file";
            case ExclusionReason::OutlookOST: return L"Outlook OST";
            case ExclusionReason::RecycleBin: return L"Recycle Bin";
            case ExclusionReason::SystemFile: return L"System file";
            case ExclusionReason::JunctionPoint: return L"Junction point";
            case ExclusionReason::LargeFile: return L"Large file";
            case ExclusionReason::ExtensionExcluded: return L"Extension excluded";
            case ExclusionReason::FolderExcluded: return L"Folder excluded";
            case ExclusionReason::AccessDenied: return L"Access denied";
            case ExclusionReason::UserExcluded: return L"User excluded";
            default: return L"Unknown";
        }
    }

} // namespace MigrationTool

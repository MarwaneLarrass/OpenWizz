// ============================================================================
// SmartFilter.hpp - Smart Filtering Module for Profile Export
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
#include <functional>
#include <cstdint>
#include <map>
#include <Windows.h>

namespace MigrationTool {

    // Forward declarations
    enum class ExclusionReason;
    struct SkippedData;

    // =========================================================================
    // Folder/File Info Structures
    // =========================================================================

    struct FolderInfo {
        std::wstring name;
        std::wstring fullPath;
        std::wstring relativePath;
        uint64_t sizeBytes = 0;
        uint64_t fileCount = 0;
        bool isSelected = true;
        bool isExpanded = false;
        bool isAccessible = true;
        bool isJunction = false;
        std::vector<FolderInfo> children;
    };

    // =========================================================================
    // Exclusion Tracking
    // =========================================================================

    struct DetailedExclusionInfo {
        std::wstring relativePath;
        std::wstring fullPath;
        uint64_t sizeBytes = 0;
        int reason = 0;
        std::wstring reasonDescription;
        std::wstring category;
    };

    struct ExclusionStatistics {
        uint64_t totalExcludedSize = 0;
        uint64_t totalExcludedCount = 0;
        
        uint64_t browserCacheSize = 0;
        uint64_t browserCacheCount = 0;
        uint64_t tempFilesSize = 0;
        uint64_t tempFilesCount = 0;
        uint64_t outlookOstSize = 0;
        uint64_t outlookOstCount = 0;
        uint64_t recycleBinSize = 0;
        uint64_t recycleBinCount = 0;
        uint64_t windowsCacheSize = 0;
        uint64_t windowsCacheCount = 0;
        uint64_t largeFilesSize = 0;
        uint64_t largeFilesCount = 0;
        uint64_t otherExcludedSize = 0;
        uint64_t otherExcludedCount = 0;
        
        std::vector<DetailedExclusionInfo> topExcludedBySize;
        std::vector<DetailedExclusionInfo> allExclusions;
        bool trackAllExclusions = false;
        size_t maxExclusionEntries = 5000;
        
        void AddExclusion(const std::wstring& relativePath, const std::wstring& fullPath,
                         uint64_t size, int reason, const std::wstring& category);
        std::wstring GetSummaryString() const;
        std::wstring GetHumanReadableSize(uint64_t bytes) const;
    };

    // =========================================================================
    // Filter Profile
    // =========================================================================

    struct FilterProfile {
        std::wstring name;
        std::wstring description;
        std::vector<std::wstring> excludedFolders;
        std::vector<std::wstring> excludedExtensions;
        uint64_t maxFileSizeBytes = 0;
        
        bool excludeOutlookOst = true;
        bool excludeTempFiles = true;
        bool excludeRecycleBin = true;
        bool excludeBrowserCache = true;
        bool excludeWindowsCache = true;
        bool excludeGamingCache = true;
        bool trackExclusionDetails = true;
    };

    struct ScanResult {
        uint64_t totalSizeBytes = 0;
        uint64_t selectedSizeBytes = 0;
        uint64_t fileCount = 0;
        uint64_t selectedFileCount = 0;
        uint64_t folderCount = 0;
        uint64_t excludedCount = 0;
    };

    // =========================================================================
    // Smart Filter Class
    // =========================================================================

    class SmartFilter {
    public:
        SmartFilter();
        ~SmartFilter() = default;

        // Scanning
        FolderInfo ScanProfile(const std::wstring& profilePath);
        void ScanFolderRecursive(FolderInfo& folder, int maxDepth = 10);
        ScanResult CalculateSelectedSize(const FolderInfo& root);

        // Filtering
        void ApplyFilter(FolderInfo& root, const FilterProfile& profile);
        void ExcludeFolder(FolderInfo& root, const std::wstring& relativePath);
        void ExcludeLargeFiles(FolderInfo& root, uint64_t maxSizeBytes);
        void SelectAll(FolderInfo& root, bool selected);

        // Filter Profiles
        static FilterProfile GetMinimalProfile();
        static FilterProfile GetStandardProfile();
        static FilterProfile GetCompleteProfile();
        static FilterProfile GetNoCacheProfile();
        static FilterProfile GetSmartExclusionProfile();

        // Path collection
        std::vector<std::wstring> GetSelectedPaths(const FolderInfo& root);
        std::vector<std::wstring> GetExcludedPaths(const FolderInfo& root);

        // Progress callback
        using ScanProgressCallback = std::function<void(const std::wstring& currentPath, int percent)>;
        void SetScanProgressCallback(ScanProgressCallback callback);
        
        // Exclusion tracking
        void EnableExclusionTracking(bool enable = true);
        const ExclusionStatistics& GetExclusionStatistics() const { return m_exclusionStats; }
        void ResetExclusionStatistics();
        
        FolderInfo ScanProfileWithExclusions(
            const std::wstring& profilePath,
            const FilterProfile& profile,
            ExclusionStatistics& outStats);
        
        bool ShouldExclude(
            const std::wstring& fullPath,
            const std::wstring& relativePath,
            uint64_t fileSize,
            const FilterProfile& profile,
            int& outReason,
            std::wstring& outCategory);
        
        void PopulateSkippedData(SkippedData& skipped) const;

    private:
        ScanProgressCallback m_progressCallback;
        uint64_t m_totalScanned = 0;
        uint64_t m_estimatedTotal = 0;
        bool m_trackExclusions = true;
        ExclusionStatistics m_exclusionStats;
        std::wstring m_profileBasePath;

        bool IsJunctionPoint(const std::wstring& path);
        void ApplyFilterRecursive(FolderInfo& folder, const FilterProfile& profile);
        void CollectSelectedPaths(const FolderInfo& folder, std::vector<std::wstring>& paths);
        void CollectExcludedPaths(const FolderInfo& folder, std::vector<std::wstring>& paths);
        
        bool IsOutlookOstFile(const std::wstring& path);
        bool IsTempFile(const std::wstring& path);
        bool IsBrowserCache(const std::wstring& path);
        bool IsWindowsCache(const std::wstring& path);
        bool IsRecycleBin(const std::wstring& path);
        bool IsGamingCache(const std::wstring& path);
        std::wstring GetFileExtension(const std::wstring& path);
        
        void ScanFolderWithExclusions(FolderInfo& folder, const FilterProfile& profile, int maxDepth);
    };

    // =========================================================================
    // Exclusion Patterns
    // =========================================================================
    
    namespace ExclusionPatterns {
        const std::vector<std::wstring> OutlookOstExtensions = { L".ost", L".nst" };
        
        const std::vector<std::wstring> TempExtensions = {
            L".tmp", L".temp", L".~", L".bak", L".old", L".log", L".dmp", L".crash", L".etl"
        };
        
        const std::vector<std::wstring> TempFolders = {
            L"Temp", L"tmp", L"TEMP", L"TMP", L"Temporary Internet Files", L"CrashDumps"
        };
        
        const std::vector<std::wstring> BrowserCacheFolders = {
            L"Google\\Chrome\\User Data\\Default\\Cache",
            L"Google\\Chrome\\User Data\\Default\\Code Cache",
            L"Microsoft\\Edge\\User Data\\Default\\Cache",
            L"Mozilla\\Firefox\\Profiles",
            L"BraveSoftware\\Brave-Browser\\User Data\\Default\\Cache"
        };
        
        const std::vector<std::wstring> WindowsCacheFolders = {
            L"AppData\\Local\\Microsoft\\Windows\\INetCache",
            L"AppData\\Local\\Microsoft\\Windows\\WebCache",
            L"AppData\\Local\\Microsoft\\Windows\\Caches",
            L"AppData\\Local\\Packages\\*\\AC\\*Cache*"
        };
        
        const std::vector<std::wstring> GamingCacheFolders = {
            L"Steam\\steamapps", L"Epic Games", L"GOG Galaxy"
        };
        
        const std::vector<std::wstring> RecycleBinPatterns = {
            L"$Recycle.Bin", L"$RECYCLE.BIN", L"RECYCLER"
        };
    }

} // namespace MigrationTool

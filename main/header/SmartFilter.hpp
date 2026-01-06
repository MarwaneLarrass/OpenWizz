// ============================================================================
// SmartFilter.hpp - Smart Filtering Module for Profile Export
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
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
#include <Windows.h>

namespace MigrationTool {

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

    struct FileInfo {
        std::wstring name;
        std::wstring fullPath;
        std::wstring extension;
        uint64_t sizeBytes = 0;
        bool isSelected = true;
        bool isHidden = false;
        bool isSystem = false;
    };

    struct FilterProfile {
        std::wstring name;
        std::wstring description;
        std::vector<std::wstring> excludedFolders;
        std::vector<std::wstring> excludedExtensions;
        uint64_t maxFileSizeBytes = 0;  // 0 = no limit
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
        void ExcludeExtension(FolderInfo& root, const std::wstring& extension);
        void ExcludeLargeFiles(FolderInfo& root, uint64_t maxSizeBytes);
        void SelectAll(FolderInfo& root, bool selected);

        // Built-in Filter Profiles
        static FilterProfile GetMinimalProfile();
        static FilterProfile GetStandardProfile();
        static FilterProfile GetCompleteProfile();
        static FilterProfile GetNoCacheProfile();

        // Export selected paths
        std::vector<std::wstring> GetSelectedPaths(const FolderInfo& root);
        std::vector<std::wstring> GetExcludedPaths(const FolderInfo& root);

        // Progress callback
        using ScanProgressCallback = std::function<void(const std::wstring& currentPath, int percent)>;
        void SetScanProgressCallback(ScanProgressCallback callback);

    private:
        ScanProgressCallback m_progressCallback;
        uint64_t m_totalScanned = 0;
        uint64_t m_estimatedTotal = 0;

        bool IsJunctionPoint(const std::wstring& path);
        bool IsHiddenOrSystem(const std::wstring& path);
        uint64_t GetFileSize(const std::wstring& path);
        std::wstring GetRelativePath(const std::wstring& fullPath, const std::wstring& basePath);
        void ApplyFilterRecursive(FolderInfo& folder, const FilterProfile& profile);
        void CollectSelectedPaths(const FolderInfo& folder, std::vector<std::wstring>& paths);
        void CollectExcludedPaths(const FolderInfo& folder, std::vector<std::wstring>& paths);
    };

    // =========================================================================
    // Export Options with Smart Filtering
    // =========================================================================

    struct SmartExportOptions {
        // Basic options
        bool compressOutput = true;
        std::wstring password;
        
        // Smart filtering
        bool useSmartFilter = false;
        FilterProfile filterProfile;
        std::vector<std::wstring> customExcludedPaths;
        std::vector<std::wstring> customExcludedExtensions;
        uint64_t maxFileSizeBytes = 0;
        
        // System essentials
        bool includeDrivers = false;
        bool includeProductKeys = true;
        bool includeWiFiProfiles = true;
        
        // Post-import options
        bool repairAppX = true;
    };

} // namespace MigrationTool

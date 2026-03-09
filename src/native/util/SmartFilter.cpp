// ============================================================================
// SmartFilter.cpp - Smart Filtering Implementation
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

#include "../include/SmartFilter.hpp"
#include "../include/UserManifest.hpp"
#include "../include/Logging.hpp"
#include <filesystem>
#include <algorithm>
#include <iomanip>
#include <sstream>

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

namespace fs = std::filesystem;

namespace MigrationTool {

// ============================================================================
// ExclusionStatistics Implementation
// ============================================================================

void ExclusionStatistics::AddExclusion(
    const std::wstring& relativePath,
    const std::wstring& fullPath,
    uint64_t size,
    int reason,
    const std::wstring& category)
{
    totalExcludedSize += size;
    totalExcludedCount++;
    
    if (category == L"BrowserCache") {
        browserCacheSize += size;
        browserCacheCount++;
    } else if (category == L"TempFiles") {
        tempFilesSize += size;
        tempFilesCount++;
    } else if (category == L"OutlookOST") {
        outlookOstSize += size;
        outlookOstCount++;
    } else if (category == L"RecycleBin") {
        recycleBinSize += size;
        recycleBinCount++;
    } else if (category == L"WindowsCache") {
        windowsCacheSize += size;
        windowsCacheCount++;
    } else if (category == L"LargeFile") {
        largeFilesSize += size;
        largeFilesCount++;
    } else {
        otherExcludedSize += size;
        otherExcludedCount++;
    }
    
    if (trackAllExclusions && allExclusions.size() < maxExclusionEntries) {
        DetailedExclusionInfo info;
        info.relativePath = relativePath;
        info.fullPath = fullPath;
        info.sizeBytes = size;
        info.reason = reason;
        info.category = category;
        info.reasonDescription = GetExclusionReasonDescription(static_cast<ExclusionReason>(reason));
        allExclusions.push_back(info);
    }
    
    if (size > 1024 * 1024) {
        DetailedExclusionInfo info;
        info.relativePath = relativePath;
        info.fullPath = fullPath;
        info.sizeBytes = size;
        info.reason = reason;
        info.category = category;
        info.reasonDescription = GetExclusionReasonDescription(static_cast<ExclusionReason>(reason));
        
        topExcludedBySize.push_back(info);
        std::sort(topExcludedBySize.begin(), topExcludedBySize.end(),
            [](const DetailedExclusionInfo& a, const DetailedExclusionInfo& b) {
                return a.sizeBytes > b.sizeBytes;
            });
        
        if (topExcludedBySize.size() > 10) {
            topExcludedBySize.resize(10);
        }
    }
}

std::wstring ExclusionStatistics::GetHumanReadableSize(uint64_t bytes) const {
    std::wstringstream ss;
    ss << std::fixed << std::setprecision(1);
    
    if (bytes >= 1024ULL * 1024 * 1024)
        ss << (static_cast<double>(bytes) / (1024.0 * 1024 * 1024)) << L" GB";
    else if (bytes >= 1024ULL * 1024)
        ss << (static_cast<double>(bytes) / (1024.0 * 1024)) << L" MB";
    else if (bytes >= 1024)
        ss << (static_cast<double>(bytes) / 1024.0) << L" KB";
    else
        ss << bytes << L" bytes";
    
    return ss.str();
}

std::wstring ExclusionStatistics::GetSummaryString() const {
    std::wstringstream ss;
    
    ss << L"Total excluded: " << GetHumanReadableSize(totalExcludedSize) 
       << L" (" << totalExcludedCount << L" files)\n\n";
    
    if (browserCacheCount > 0)
        ss << L"  - Browser cache: " << GetHumanReadableSize(browserCacheSize) << L" (" << browserCacheCount << L")\n";
    if (tempFilesCount > 0)
        ss << L"  - Temp files: " << GetHumanReadableSize(tempFilesSize) << L" (" << tempFilesCount << L")\n";
    if (outlookOstCount > 0)
        ss << L"  - Outlook OST: " << GetHumanReadableSize(outlookOstSize) << L" (" << outlookOstCount << L")\n";
    if (recycleBinCount > 0)
        ss << L"  - Recycle Bin: " << GetHumanReadableSize(recycleBinSize) << L" (" << recycleBinCount << L")\n";
    if (windowsCacheCount > 0)
        ss << L"  - Windows cache: " << GetHumanReadableSize(windowsCacheSize) << L" (" << windowsCacheCount << L")\n";
    if (largeFilesCount > 0)
        ss << L"  - Large files: " << GetHumanReadableSize(largeFilesSize) << L" (" << largeFilesCount << L")\n";
    if (otherExcludedCount > 0)
        ss << L"  - Other: " << GetHumanReadableSize(otherExcludedSize) << L" (" << otherExcludedCount << L")\n";
    
    if (!topExcludedBySize.empty()) {
        ss << L"\nTop excluded:\n";
        int count = 0;
        for (const auto& item : topExcludedBySize) {
            if (count++ >= 5) break;
            ss << L"  " << GetHumanReadableSize(item.sizeBytes) << L" - " 
               << item.relativePath << L" (" << item.category << L")\n";
        }
    }
    
    return ss.str();
}

// ============================================================================
// Constructor
// ============================================================================

SmartFilter::SmartFilter() 
    : m_progressCallback(nullptr), m_totalScanned(0), m_estimatedTotal(0), m_trackExclusions(true) {}

void SmartFilter::SetScanProgressCallback(ScanProgressCallback callback) {
    m_progressCallback = callback;
}

void SmartFilter::EnableExclusionTracking(bool enable) {
    m_trackExclusions = enable;
    m_exclusionStats.trackAllExclusions = enable;
}

void SmartFilter::ResetExclusionStatistics() {
    m_exclusionStats = ExclusionStatistics();
}

// ============================================================================
// Smart Exclusion Checks
// ============================================================================

bool SmartFilter::IsOutlookOstFile(const std::wstring& path) {
    std::wstring ext = GetFileExtension(path);
    for (const auto& ostExt : ExclusionPatterns::OutlookOstExtensions) {
        if (_wcsicmp(ext.c_str(), ostExt.c_str()) == 0) return true;
    }
    return false;
}

bool SmartFilter::IsTempFile(const std::wstring& path) {
    std::wstring ext = GetFileExtension(path);
    for (const auto& tempExt : ExclusionPatterns::TempExtensions) {
        if (_wcsicmp(ext.c_str(), tempExt.c_str()) == 0) return true;
    }
    
    std::wstring lowerPath = path;
    std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);
    
    for (const auto& tempFolder : ExclusionPatterns::TempFolders) {
        std::wstring lowerFolder = tempFolder;
        std::transform(lowerFolder.begin(), lowerFolder.end(), lowerFolder.begin(), ::towlower);
        if (lowerPath.find(lowerFolder) != std::wstring::npos) return true;
    }
    
    return false;
}

bool SmartFilter::IsBrowserCache(const std::wstring& path) {
    std::wstring lowerPath = path;
    std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);
    
    for (const auto& cacheFolder : ExclusionPatterns::BrowserCacheFolders) {
        std::wstring lowerCache = cacheFolder;
        std::transform(lowerCache.begin(), lowerCache.end(), lowerCache.begin(), ::towlower);
        if (lowerPath.find(lowerCache) != std::wstring::npos) return true;
    }
    
    return lowerPath.find(L"\\cache\\") != std::wstring::npos ||
           lowerPath.find(L"\\cache2\\") != std::wstring::npos ||
           lowerPath.find(L"\\gpucache\\") != std::wstring::npos ||
           lowerPath.find(L"\\code cache\\") != std::wstring::npos;
}

bool SmartFilter::IsWindowsCache(const std::wstring& path) {
    std::wstring lowerPath = path;
    std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);
    
    for (const auto& winCache : ExclusionPatterns::WindowsCacheFolders) {
        std::wstring lowerCache = winCache;
        std::transform(lowerCache.begin(), lowerCache.end(), lowerCache.begin(), ::towlower);
        
        if (lowerCache.find(L'*') != std::wstring::npos) {
            std::wstring prefix = lowerCache.substr(0, lowerCache.find(L'*'));
            if (lowerPath.find(prefix) != std::wstring::npos) return true;
        } else if (lowerPath.find(lowerCache) != std::wstring::npos) {
            return true;
        }
    }
    
    return lowerPath.find(L"\\inetcache\\") != std::wstring::npos ||
           lowerPath.find(L"\\webcache\\") != std::wstring::npos ||
           lowerPath.find(L"\\thumbcache") != std::wstring::npos;
}

bool SmartFilter::IsRecycleBin(const std::wstring& path) {
    std::wstring lowerPath = path;
    std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);
    
    for (const auto& pattern : ExclusionPatterns::RecycleBinPatterns) {
        std::wstring lowerPattern = pattern;
        std::transform(lowerPattern.begin(), lowerPattern.end(), lowerPattern.begin(), ::towlower);
        if (lowerPath.find(lowerPattern) != std::wstring::npos) return true;
    }
    return false;
}

bool SmartFilter::IsGamingCache(const std::wstring& path) {
    std::wstring lowerPath = path;
    std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);
    
    for (const auto& gameFolder : ExclusionPatterns::GamingCacheFolders) {
        std::wstring lowerGame = gameFolder;
        std::transform(lowerGame.begin(), lowerGame.end(), lowerGame.begin(), ::towlower);
        if (lowerPath.find(lowerGame) != std::wstring::npos) return true;
    }
    return false;
}

std::wstring SmartFilter::GetFileExtension(const std::wstring& path) {
    size_t pos = path.rfind(L'.');
    if (pos == std::wstring::npos || pos == path.length() - 1) return L"";
    return path.substr(pos);
}

bool SmartFilter::ShouldExclude(
    const std::wstring& fullPath,
    const std::wstring& relativePath,
    uint64_t fileSize,
    const FilterProfile& profile,
    int& outReason,
    std::wstring& outCategory)
{
    outReason = 0;
    outCategory = L"Other";
    
    if (profile.excludeRecycleBin && IsRecycleBin(fullPath)) {
        outReason = static_cast<int>(ExclusionReason::RecycleBin);
        outCategory = L"RecycleBin";
        return true;
    }
    
    if (profile.excludeOutlookOst && IsOutlookOstFile(fullPath)) {
        outReason = static_cast<int>(ExclusionReason::OutlookOST);
        outCategory = L"OutlookOST";
        return true;
    }
    
    if (profile.excludeBrowserCache && IsBrowserCache(fullPath)) {
        outReason = static_cast<int>(ExclusionReason::CacheFile);
        outCategory = L"BrowserCache";
        return true;
    }
    
    if (profile.excludeWindowsCache && IsWindowsCache(fullPath)) {
        outReason = static_cast<int>(ExclusionReason::CacheFile);
        outCategory = L"WindowsCache";
        return true;
    }
    
    if (profile.excludeTempFiles && IsTempFile(fullPath)) {
        outReason = static_cast<int>(ExclusionReason::TempFile);
        outCategory = L"TempFiles";
        return true;
    }
    
    if (profile.excludeGamingCache && IsGamingCache(fullPath)) {
        outReason = static_cast<int>(ExclusionReason::FolderExcluded);
        outCategory = L"GamingCache";
        return true;
    }
    
    if (profile.maxFileSizeBytes > 0 && fileSize > profile.maxFileSizeBytes) {
        outReason = static_cast<int>(ExclusionReason::LargeFile);
        outCategory = L"LargeFile";
        return true;
    }
    
    std::wstring ext = GetFileExtension(fullPath);
    for (const auto& excludedExt : profile.excludedExtensions) {
        if (_wcsicmp(ext.c_str(), excludedExt.c_str()) == 0) {
            outReason = static_cast<int>(ExclusionReason::ExtensionExcluded);
            outCategory = L"ExtensionExcluded";
            return true;
        }
    }
    
    std::wstring lowerPath = relativePath;
    std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);
    
    for (const auto& excludedFolder : profile.excludedFolders) {
        std::wstring lowerFolder = excludedFolder;
        std::transform(lowerFolder.begin(), lowerFolder.end(), lowerFolder.begin(), ::towlower);
        if (lowerPath.find(lowerFolder) != std::wstring::npos) {
            outReason = static_cast<int>(ExclusionReason::FolderExcluded);
            outCategory = L"FolderExcluded";
            return true;
        }
    }
    
    return false;
}

// ============================================================================
// Scanning with Exclusions
// ============================================================================

FolderInfo SmartFilter::ScanProfileWithExclusions(
    const std::wstring& profilePath,
    const FilterProfile& profile,
    ExclusionStatistics& outStats)
{
    OwLog::Info(L"Scanning profile: " + profilePath, L"SmartFilter");
    
    m_profileBasePath = profilePath;
    ResetExclusionStatistics();
    m_exclusionStats.trackAllExclusions = profile.trackExclusionDetails;
    
    FolderInfo root;
    root.name = fs::path(profilePath).filename().wstring();
    root.fullPath = profilePath;
    root.relativePath = L"";
    root.isSelected = true;
    root.isExpanded = true;
    
    if (!fs::exists(profilePath)) {
        OwLog::Error(L"Path does not exist: " + profilePath, L"SmartFilter");
        root.isAccessible = false;
        return root;
    }
    
    m_estimatedTotal = 100;
    m_totalScanned = 0;
    
    ScanFolderWithExclusions(root, profile, 10);
    outStats = m_exclusionStats;
    
    OwLog::Success(L"Scan: " + std::to_wstring(root.sizeBytes / 1024 / 1024) + L" MB, excluded " +
                   std::to_wstring(m_exclusionStats.totalExcludedSize / 1024 / 1024) + L" MB", L"SmartFilter");
    
    return root;
}

void SmartFilter::ScanFolderWithExclusions(FolderInfo& folder, const FilterProfile& profile, int maxDepth) {
    if (maxDepth <= 0 || !fs::exists(folder.fullPath)) return;
    
    if (IsJunctionPoint(folder.fullPath)) {
        folder.isJunction = true;
        folder.isSelected = false;
        if (m_trackExclusions) {
            m_exclusionStats.AddExclusion(folder.relativePath, folder.fullPath, 0,
                static_cast<int>(ExclusionReason::JunctionPoint), L"JunctionPoint");
        }
        return;
    }
    
    int reason = 0;
    std::wstring category;
    if (ShouldExclude(folder.fullPath, folder.relativePath, 0, profile, reason, category)) {
        folder.isSelected = false;
        
        uint64_t folderSize = 0;
        try {
            for (const auto& entry : fs::recursive_directory_iterator(folder.fullPath,
                fs::directory_options::skip_permission_denied)) {
                if (entry.is_regular_file()) {
                    try { folderSize += entry.file_size(); } catch (...) {}
                }
            }
        } catch (...) {}
        
        if (m_trackExclusions) {
            m_exclusionStats.AddExclusion(folder.relativePath, folder.fullPath, folderSize, reason, category);
        }
        return;
    }
    
    m_totalScanned++;
    if (m_progressCallback) {
        int percent = static_cast<int>((m_totalScanned * 100) / (std::max)(m_estimatedTotal, m_totalScanned + 1));
        m_progressCallback(folder.fullPath, (std::min)(percent, 99));
    }
    
    try {
        for (const auto& entry : fs::directory_iterator(folder.fullPath, fs::directory_options::skip_permission_denied)) {
            try {
                std::wstring entryRelPath = folder.relativePath.empty() ? 
                    entry.path().filename().wstring() : 
                    folder.relativePath + L"\\" + entry.path().filename().wstring();
                
                if (entry.is_directory()) {
                    FolderInfo child;
                    child.name = entry.path().filename().wstring();
                    child.fullPath = entry.path().wstring();
                    child.relativePath = entryRelPath;
                    child.isSelected = true;
                    child.isAccessible = true;
                    
                    ScanFolderWithExclusions(child, profile, maxDepth - 1);
                    
                    if (child.isSelected) {
                        folder.sizeBytes += child.sizeBytes;
                        folder.fileCount += child.fileCount;
                    }
                    folder.children.push_back(child);
                }
                else if (entry.is_regular_file()) {
                    uint64_t fileSize = 0;
                    try { fileSize = entry.file_size(); } catch (...) {}
                    
                    int fileReason = 0;
                    std::wstring fileCategory;
                    if (ShouldExclude(entry.path().wstring(), entryRelPath, fileSize, profile, fileReason, fileCategory)) {
                        if (m_trackExclusions) {
                            m_exclusionStats.AddExclusion(entryRelPath, entry.path().wstring(), fileSize, fileReason, fileCategory);
                        }
                    } else {
                        folder.sizeBytes += fileSize;
                        folder.fileCount++;
                    }
                }
            }
            catch (const std::exception&) {
                if (m_trackExclusions) {
                    m_exclusionStats.AddExclusion(entry.path().wstring(), entry.path().wstring(), 0,
                        static_cast<int>(ExclusionReason::AccessDenied), L"AccessDenied");
                }
            }
        }
    }
    catch (const std::exception&) {
        folder.isAccessible = false;
    }
}

void SmartFilter::PopulateSkippedData(SkippedData& skipped) const {
    skipped.totalSkippedSize = m_exclusionStats.totalExcludedSize;
    skipped.skippedFileCount = m_exclusionStats.totalExcludedCount;
    
    skipped.cacheFilesSize = m_exclusionStats.browserCacheSize + m_exclusionStats.windowsCacheSize;
    skipped.cacheFilesCount = m_exclusionStats.browserCacheCount + m_exclusionStats.windowsCacheCount;
    skipped.tempFilesSize = m_exclusionStats.tempFilesSize;
    skipped.tempFilesCount = m_exclusionStats.tempFilesCount;
    skipped.outlookOstSize = m_exclusionStats.outlookOstSize;
    skipped.outlookOstCount = m_exclusionStats.outlookOstCount;
    skipped.recycleBinSize = m_exclusionStats.recycleBinSize;
    skipped.recycleBinCount = m_exclusionStats.recycleBinCount;
    skipped.largeFilesSize = m_exclusionStats.largeFilesSize;
    skipped.largeFilesCount = m_exclusionStats.largeFilesCount;
    skipped.otherExcludedSize = m_exclusionStats.otherExcludedSize;
    skipped.otherExcludedCount = m_exclusionStats.otherExcludedCount;
    
    for (const auto& detail : m_exclusionStats.allExclusions) {
        if (skipped.skippedFiles.size() >= skipped.maxDetailedEntries) {
            skipped.detailedListTruncated = true;
            break;
        }
        
        SkippedFileInfo info;
        info.filePath = detail.relativePath;
        info.sizeBytes = detail.sizeBytes;
        info.reason = static_cast<ExclusionReason>(detail.reason);
        info.reasonDescription = detail.reasonDescription;
        skipped.skippedFiles.push_back(info);
    }
}

// ============================================================================
// Basic Scanning
// ============================================================================

FolderInfo SmartFilter::ScanProfile(const std::wstring& profilePath) {
    FolderInfo root;
    root.name = fs::path(profilePath).filename().wstring();
    root.fullPath = profilePath;
    root.relativePath = L"";
    root.isSelected = true;
    root.isExpanded = true;
    
    if (!fs::exists(profilePath)) {
        root.isAccessible = false;
        return root;
    }
    
    m_estimatedTotal = 100;
    m_totalScanned = 0;
    
    ScanFolderRecursive(root, 10);
    return root;
}

void SmartFilter::ScanFolderRecursive(FolderInfo& folder, int maxDepth) {
    if (maxDepth <= 0 || !fs::exists(folder.fullPath)) return;
    
    if (IsJunctionPoint(folder.fullPath)) {
        folder.isJunction = true;
        folder.isSelected = false;
        return;
    }
    
    m_totalScanned++;
    if (m_progressCallback) {
        int percent = static_cast<int>((m_totalScanned * 100) / (std::max)(m_estimatedTotal, m_totalScanned + 1));
        m_progressCallback(folder.fullPath, (std::min)(percent, 99));
    }
    
    try {
        for (const auto& entry : fs::directory_iterator(folder.fullPath, fs::directory_options::skip_permission_denied)) {
            try {
                if (entry.is_directory()) {
                    FolderInfo child;
                    child.name = entry.path().filename().wstring();
                    child.fullPath = entry.path().wstring();
                    child.relativePath = folder.relativePath.empty() ? child.name : folder.relativePath + L"\\" + child.name;
                    child.isSelected = true;
                    child.isAccessible = true;
                    
                    ScanFolderRecursive(child, maxDepth - 1);
                    
                    folder.sizeBytes += child.sizeBytes;
                    folder.fileCount += child.fileCount;
                    folder.children.push_back(child);
                }
                else if (entry.is_regular_file()) {
                    uint64_t fileSize = 0;
                    try { fileSize = entry.file_size(); } catch (...) {}
                    folder.sizeBytes += fileSize;
                    folder.fileCount++;
                }
            }
            catch (const std::exception&) {}
        }
    }
    catch (const std::exception&) {
        folder.isAccessible = false;
    }
}

ScanResult SmartFilter::CalculateSelectedSize(const FolderInfo& root) {
    ScanResult result;
    
    std::function<void(const FolderInfo&)> calculate = [&](const FolderInfo& folder) {
        result.folderCount++;
        result.totalSizeBytes += folder.sizeBytes;
        result.fileCount += folder.fileCount;
        
        if (folder.isSelected && !folder.isJunction) {
            result.selectedSizeBytes += folder.sizeBytes;
            result.selectedFileCount += folder.fileCount;
        } else {
            result.excludedCount++;
        }
        
        for (const auto& child : folder.children) calculate(child);
    };
    
    calculate(root);
    return result;
}

// ============================================================================
// Filtering
// ============================================================================

void SmartFilter::ApplyFilter(FolderInfo& root, const FilterProfile& profile) {
    ApplyFilterRecursive(root, profile);
}

void SmartFilter::ApplyFilterRecursive(FolderInfo& folder, const FilterProfile& profile) {
    for (const auto& excluded : profile.excludedFolders) {
        if (_wcsicmp(folder.name.c_str(), excluded.c_str()) == 0 ||
            folder.relativePath.find(excluded) != std::wstring::npos) {
            folder.isSelected = false;
        }
    }
    
    if (profile.maxFileSizeBytes > 0 && folder.fileCount == 1 && folder.sizeBytes > profile.maxFileSizeBytes) {
        folder.isSelected = false;
    }
    
    for (auto& child : folder.children) ApplyFilterRecursive(child, profile);
}

void SmartFilter::ExcludeFolder(FolderInfo& root, const std::wstring& relativePath) {
    std::function<void(FolderInfo&)> excludeRecursive = [&](FolderInfo& folder) {
        if (_wcsicmp(folder.relativePath.c_str(), relativePath.c_str()) == 0 ||
            _wcsicmp(folder.name.c_str(), relativePath.c_str()) == 0) {
            folder.isSelected = false;
        }
        for (auto& child : folder.children) excludeRecursive(child);
    };
    excludeRecursive(root);
}

void SmartFilter::ExcludeLargeFiles(FolderInfo& root, uint64_t maxSizeBytes) {
    std::function<void(FolderInfo&)> excludeRecursive = [&](FolderInfo& folder) {
        if (folder.sizeBytes > maxSizeBytes && folder.fileCount < 10) {
            folder.isSelected = false;
        }
        for (auto& child : folder.children) excludeRecursive(child);
    };
    excludeRecursive(root);
}

void SmartFilter::SelectAll(FolderInfo& root, bool selected) {
    std::function<void(FolderInfo&)> setSelected = [&](FolderInfo& folder) {
        if (!folder.isJunction) folder.isSelected = selected;
        for (auto& child : folder.children) setSelected(child);
    };
    setSelected(root);
}

// ============================================================================
// Filter Profiles
// ============================================================================

FilterProfile SmartFilter::GetMinimalProfile() {
    FilterProfile profile;
    profile.name = L"Minimal";
    profile.description = L"Documents and essential settings only";
    profile.excludedFolders = { L"Downloads", L"Videos", L"Music", L"Pictures" };
    profile.excludedExtensions = { L".mp4", L".mkv", L".avi", L".mov", L".wmv", L".iso", L".vhd", L".vhdx", L".zip", L".7z", L".rar" };
    profile.maxFileSizeBytes = 500ULL * 1024 * 1024;
    profile.excludeOutlookOst = true;
    profile.excludeTempFiles = true;
    profile.excludeRecycleBin = true;
    profile.excludeBrowserCache = true;
    profile.excludeWindowsCache = true;
    profile.excludeGamingCache = true;
    return profile;
}

FilterProfile SmartFilter::GetStandardProfile() {
    FilterProfile profile;
    profile.name = L"Standard";
    profile.description = L"All documents, settings, no large media";
    profile.excludedFolders = { L"Videos" };
    profile.excludedExtensions = { L".iso", L".vhd", L".vhdx" };
    profile.maxFileSizeBytes = 2ULL * 1024 * 1024 * 1024;
    profile.excludeOutlookOst = true;
    profile.excludeTempFiles = true;
    profile.excludeRecycleBin = true;
    profile.excludeBrowserCache = true;
    profile.excludeWindowsCache = true;
    profile.excludeGamingCache = true;
    return profile;
}

FilterProfile SmartFilter::GetCompleteProfile() {
    FilterProfile profile;
    profile.name = L"Complete";
    profile.description = L"Everything except caches";
    profile.excludeOutlookOst = true;
    profile.excludeTempFiles = true;
    profile.excludeRecycleBin = true;
    profile.excludeBrowserCache = true;
    profile.excludeWindowsCache = true;
    profile.excludeGamingCache = true;
    return profile;
}

FilterProfile SmartFilter::GetNoCacheProfile() {
    FilterProfile profile;
    profile.name = L"No Cache";
    profile.description = L"Everything except cache files";
    profile.excludeOutlookOst = true;
    profile.excludeTempFiles = true;
    profile.excludeRecycleBin = true;
    profile.excludeBrowserCache = true;
    profile.excludeWindowsCache = true;
    profile.excludeGamingCache = false;
    return profile;
}

FilterProfile SmartFilter::GetSmartExclusionProfile() {
    FilterProfile profile;
    profile.name = L"Smart";
    profile.description = L"Intelligent exclusion";
    profile.excludedExtensions = { L".tmp", L".temp", L".log", L".dmp", L".etl" };
    profile.excludeOutlookOst = true;
    profile.excludeTempFiles = true;
    profile.excludeRecycleBin = true;
    profile.excludeBrowserCache = true;
    profile.excludeWindowsCache = true;
    profile.excludeGamingCache = false;
    profile.trackExclusionDetails = true;
    return profile;
}

// ============================================================================
// Path Collection
// ============================================================================

std::vector<std::wstring> SmartFilter::GetSelectedPaths(const FolderInfo& root) {
    std::vector<std::wstring> paths;
    CollectSelectedPaths(root, paths);
    return paths;
}

std::vector<std::wstring> SmartFilter::GetExcludedPaths(const FolderInfo& root) {
    std::vector<std::wstring> paths;
    CollectExcludedPaths(root, paths);
    return paths;
}

void SmartFilter::CollectSelectedPaths(const FolderInfo& folder, std::vector<std::wstring>& paths) {
    if (folder.isSelected && !folder.isJunction) paths.push_back(folder.fullPath);
    for (const auto& child : folder.children) CollectSelectedPaths(child, paths);
}

void SmartFilter::CollectExcludedPaths(const FolderInfo& folder, std::vector<std::wstring>& paths) {
    if (!folder.isSelected || folder.isJunction) paths.push_back(folder.fullPath);
    for (const auto& child : folder.children) CollectExcludedPaths(child, paths);
}

// ============================================================================
// Helpers
// ============================================================================

bool SmartFilter::IsJunctionPoint(const std::wstring& path) {
    DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

} // namespace MigrationTool

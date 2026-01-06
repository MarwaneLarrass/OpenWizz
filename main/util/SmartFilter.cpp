// ============================================================================
// SmartFilter.cpp - Smart Filtering Implementation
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

#include "../header/SmartFilter.hpp"
#include "../header/Logging.hpp"
#include <filesystem>
#include <algorithm>
#include <shlwapi.h>

// Prevent Windows macro conflicts
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

#pragma comment(lib, "shlwapi.lib")

namespace fs = std::filesystem;

namespace MigrationTool {

// ============================================================================
// Constructor
// ============================================================================

SmartFilter::SmartFilter() 
    : m_progressCallback(nullptr), m_totalScanned(0), m_estimatedTotal(0) {
}

void SmartFilter::SetScanProgressCallback(ScanProgressCallback callback) {
    m_progressCallback = callback;
}

// ============================================================================
// Scanning
// ============================================================================

FolderInfo SmartFilter::ScanProfile(const std::wstring& profilePath) {
    OwLog::Info(L"Scanning profile: " + profilePath, L"SmartFilter");
    
    FolderInfo root;
    root.name = fs::path(profilePath).filename().wstring();
    root.fullPath = profilePath;
    root.relativePath = L"";
    root.isSelected = true;
    root.isExpanded = true;
    
    if (!fs::exists(profilePath)) {
        OwLog::Error(L"Profile path does not exist: " + profilePath, L"SmartFilter");
        root.isAccessible = false;
        return root;
    }
    
    // Estimate total folders for progress
    m_estimatedTotal = 100;  // Will be refined as we scan
    m_totalScanned = 0;
    
    ScanFolderRecursive(root, 10);
    
    OwLog::Success(L"Scan complete: " + std::to_wstring(root.sizeBytes / 1024 / 1024) + L" MB", L"SmartFilter");
    
    return root;
}

void SmartFilter::ScanFolderRecursive(FolderInfo& folder, int maxDepth) {
    if (maxDepth <= 0) return;
    if (!fs::exists(folder.fullPath)) return;
    
    // Check if junction point
    if (IsJunctionPoint(folder.fullPath)) {
        folder.isJunction = true;
        folder.isSelected = false;
        OwLog::Debug(L"Junction point detected: " + folder.fullPath, L"SmartFilter");
        return;
    }
    
    // Report progress
    m_totalScanned++;
    if (m_progressCallback) {
        // Use parentheses to avoid macro conflict
        int percent = static_cast<int>((m_totalScanned * 100) / (std::max)(m_estimatedTotal, m_totalScanned + 1));
        m_progressCallback(folder.fullPath, (std::min)(percent, 99));
    }
    
    try {
        for (const auto& entry : fs::directory_iterator(folder.fullPath, 
            fs::directory_options::skip_permission_denied)) {
            
            try {
                if (entry.is_directory()) {
                    FolderInfo child;
                    child.name = entry.path().filename().wstring();
                    child.fullPath = entry.path().wstring();
                    child.relativePath = folder.relativePath.empty() ? 
                        child.name : folder.relativePath + L"\\" + child.name;
                    child.isSelected = true;
                    child.isAccessible = true;
                    
                    // Recursive scan
                    ScanFolderRecursive(child, maxDepth - 1);
                    
                    folder.sizeBytes += child.sizeBytes;
                    folder.fileCount += child.fileCount;
                    folder.children.push_back(child);
                }
                else if (entry.is_regular_file()) {
                    uint64_t fileSize = 0;
                    try {
                        fileSize = entry.file_size();
                    } catch (...) {
                        fileSize = 0;
                    }
                    
                    folder.sizeBytes += fileSize;
                    folder.fileCount++;
                }
            }
            catch (const std::exception&) {
                // Skip inaccessible entries
            }
        }
    }
    catch (const std::exception& e) {
        folder.isAccessible = false;
        OwLog::Warn(L"Cannot access folder: " + folder.fullPath, L"SmartFilter");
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
        
        for (const auto& child : folder.children) {
            calculate(child);
        }
    };
    
    calculate(root);
    return result;
}

// ============================================================================
// Filtering
// ============================================================================

void SmartFilter::ApplyFilter(FolderInfo& root, const FilterProfile& profile) {
    OwLog::Info(L"Applying filter profile: " + profile.name, L"SmartFilter");
    ApplyFilterRecursive(root, profile);
}

void SmartFilter::ApplyFilterRecursive(FolderInfo& folder, const FilterProfile& profile) {
    // Check excluded folders
    for (const auto& excluded : profile.excludedFolders) {
        if (_wcsicmp(folder.name.c_str(), excluded.c_str()) == 0 ||
            folder.relativePath.find(excluded) != std::wstring::npos) {
            folder.isSelected = false;
            OwLog::Debug(L"Excluded folder: " + folder.relativePath, L"SmartFilter");
        }
    }
    
    // Check max file size (exclude entire folders if they contain only large files)
    if (profile.maxFileSizeBytes > 0 && folder.fileCount == 1 && 
        folder.sizeBytes > profile.maxFileSizeBytes) {
        folder.isSelected = false;
    }
    
    // Recurse
    for (auto& child : folder.children) {
        ApplyFilterRecursive(child, profile);
    }
}

void SmartFilter::ExcludeFolder(FolderInfo& root, const std::wstring& relativePath) {
    std::function<void(FolderInfo&)> excludeRecursive = [&](FolderInfo& folder) {
        if (_wcsicmp(folder.relativePath.c_str(), relativePath.c_str()) == 0 ||
            _wcsicmp(folder.name.c_str(), relativePath.c_str()) == 0) {
            folder.isSelected = false;
        }
        
        for (auto& child : folder.children) {
            excludeRecursive(child);
        }
    };
    
    excludeRecursive(root);
}

void SmartFilter::ExcludeExtension(FolderInfo& root, const std::wstring& extension) {
    // This would need file-level tracking, simplified version
    OwLog::Info(L"Extension exclusion: " + extension, L"SmartFilter");
}

void SmartFilter::ExcludeLargeFiles(FolderInfo& root, uint64_t maxSizeBytes) {
    std::function<void(FolderInfo&)> excludeRecursive = [&](FolderInfo& folder) {
        // Simple heuristic: if folder is larger than threshold and has few files, likely large files
        if (folder.sizeBytes > maxSizeBytes && folder.fileCount < 10) {
            folder.isSelected = false;
            OwLog::Debug(L"Excluded large folder: " + folder.relativePath + 
                        L" (" + std::to_wstring(folder.sizeBytes / 1024 / 1024) + L" MB)", L"SmartFilter");
        }
        
        for (auto& child : folder.children) {
            excludeRecursive(child);
        }
    };
    
    excludeRecursive(root);
}

void SmartFilter::SelectAll(FolderInfo& root, bool selected) {
    std::function<void(FolderInfo&)> setSelected = [&](FolderInfo& folder) {
        if (!folder.isJunction) {
            folder.isSelected = selected;
        }
        for (auto& child : folder.children) {
            setSelected(child);
        }
    };
    
    setSelected(root);
}

// ============================================================================
// Built-in Filter Profiles
// ============================================================================

FilterProfile SmartFilter::GetMinimalProfile() {
    FilterProfile profile;
    profile.name = L"Minimal";
    profile.description = L"Documents and essential settings only";
    profile.excludedFolders = {
        L"Downloads",
        L"Videos",
        L"Music",
        L"Pictures",
        L"AppData\\Local\\Temp",
        L"AppData\\Local\\Microsoft\\Windows\\INetCache",
        L"AppData\\Local\\Google\\Chrome\\User Data\\Default\\Cache",
        L"AppData\\Local\\Microsoft\\Edge\\User Data\\Default\\Cache"
    };
    profile.excludedExtensions = {
        L".mp4", L".mkv", L".avi", L".mov", L".wmv",
        L".iso", L".vhd", L".vhdx",
        L".zip", L".7z", L".rar"
    };
    profile.maxFileSizeBytes = 500ULL * 1024 * 1024;  // 500 MB
    return profile;
}

FilterProfile SmartFilter::GetStandardProfile() {
    FilterProfile profile;
    profile.name = L"Standard";
    profile.description = L"All documents, settings, no large media";
    profile.excludedFolders = {
        L"Videos",
        L"AppData\\Local\\Temp",
        L"AppData\\Local\\Microsoft\\Windows\\INetCache",
        L"AppData\\Local\\Google\\Chrome\\User Data\\Default\\Cache",
        L"AppData\\Local\\Google\\Chrome\\User Data\\Default\\Code Cache",
        L"AppData\\Local\\Google\\Chrome\\User Data\\Default\\GPUCache",
        L"AppData\\Local\\Microsoft\\Edge\\User Data\\Default\\Cache",
        L"AppData\\Local\\Microsoft\\Edge\\User Data\\Default\\Code Cache",
        L"Steam\\steamapps",
        L"Epic Games"
    };
    profile.excludedExtensions = {
        L".iso", L".vhd", L".vhdx"
    };
    profile.maxFileSizeBytes = 2ULL * 1024 * 1024 * 1024;  // 2 GB
    return profile;
}

FilterProfile SmartFilter::GetCompleteProfile() {
    FilterProfile profile;
    profile.name = L"Complete";
    profile.description = L"Everything except caches and games";
    profile.excludedFolders = {
        L"AppData\\Local\\Temp",
        L"AppData\\Local\\Microsoft\\Windows\\INetCache",
        L"AppData\\Local\\Google\\Chrome\\User Data\\Default\\Cache",
        L"AppData\\Local\\Microsoft\\Edge\\User Data\\Default\\Cache",
        L"Steam\\steamapps\\common",
        L"Epic Games\\Games"
    };
    profile.maxFileSizeBytes = 0;  // No limit
    return profile;
}

FilterProfile SmartFilter::GetNoCacheProfile() {
    FilterProfile profile;
    profile.name = L"No Cache";
    profile.description = L"Everything except temporary and cache files";
    profile.excludedFolders = {
        L"Temp",
        L"Cache",
        L"INetCache",
        L"Code Cache",
        L"GPUCache",
        L"CrashDumps",
        L"WebCache"
    };
    profile.maxFileSizeBytes = 0;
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
    if (folder.isSelected && !folder.isJunction) {
        paths.push_back(folder.fullPath);
    }
    
    for (const auto& child : folder.children) {
        CollectSelectedPaths(child, paths);
    }
}

void SmartFilter::CollectExcludedPaths(const FolderInfo& folder, std::vector<std::wstring>& paths) {
    if (!folder.isSelected || folder.isJunction) {
        paths.push_back(folder.fullPath);
    }
    
    for (const auto& child : folder.children) {
        CollectExcludedPaths(child, paths);
    }
}

// ============================================================================
// Helper Functions
// ============================================================================

bool SmartFilter::IsJunctionPoint(const std::wstring& path) {
    DWORD attrs = GetFileAttributesW(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        return false;
    }
    return (attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

bool SmartFilter::IsHiddenOrSystem(const std::wstring& path) {
    DWORD attrs = GetFileAttributesW(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        return false;
    }
    return (attrs & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0;
}

uint64_t SmartFilter::GetFileSize(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA fileInfo;
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fileInfo)) {
        LARGE_INTEGER size;
        size.HighPart = fileInfo.nFileSizeHigh;
        size.LowPart = fileInfo.nFileSizeLow;
        return static_cast<uint64_t>(size.QuadPart);
    }
    return 0;
}

std::wstring SmartFilter::GetRelativePath(const std::wstring& fullPath, const std::wstring& basePath) {
    if (fullPath.length() <= basePath.length()) {
        return L"";
    }
    
    std::wstring relative = fullPath.substr(basePath.length());
    if (!relative.empty() && relative[0] == L'\\') {
        relative = relative.substr(1);
    }
    return relative;
}

} // namespace MigrationTool

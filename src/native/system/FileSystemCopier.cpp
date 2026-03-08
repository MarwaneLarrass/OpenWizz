// ============================================================================
// FileSystemCopier.cpp - OpenWizz component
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
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================
#include "../include/FileSystemCopier.hpp"
#include "../include/AsyncCopyEngine.hpp"
#include "../include/ZstdStream.hpp"
#include "../include/CompressionEngine.hpp"
#include "../include/Common.hpp"
#include "../include/VssHelper.hpp"
#include "../include/Logging.hpp"
#include <iostream>
#include <thread>
#include <chrono>
#include <mutex>
#include <atomic>
#include <memory>
#include <sstream>
#include <functional>
#include <format>
#include <algorithm>
#include <ranges>
#include <array>
#include <cstring>
#include <windows.h>
#include <winioctl.h>

namespace fs = std::filesystem;

namespace MigrationTool {

// ============================================================================
// Custom Exceptions
// ============================================================================

class FileCopyException : public std::runtime_error {
public:
    explicit FileCopyException(const std::string& message) : std::runtime_error(message) {}
};

class FileOpenException : public FileCopyException {
public:
    explicit FileOpenException(const std::string& message) : FileCopyException(message) {}
};

class FileWriteException : public FileCopyException {
public:
    explicit FileWriteException(const std::string& message) : FileCopyException(message) {}
};

// ============================================================================
// Exclusion Patterns for Smart Filtering
// ============================================================================

static const std::vector<std::wstring> kExcludePatterns = {
    // Windows temp and cache
    L"\\Temp\\",
    L"\\INetCache\\",
    L"\\Temporary Internet Files\\",
    L"\\CrashDumps\\",
    L"\\AC\\Temp\\",
    L"\\AC\\INetCache\\",
    L"\\WebCache\\",
    
    // Browser caches (huge and unnecessary)
    L"\\Google\\Chrome\\User Data\\Default\\Cache\\",
    L"\\Google\\Chrome\\User Data\\Default\\Code Cache\\",
    L"\\Google\\Chrome\\User Data\\Default\\GPUCache\\",
    L"\\Microsoft\\Edge\\User Data\\Default\\Cache\\",
    L"\\Microsoft\\Edge\\User Data\\Default\\Code Cache\\",
    L"\\Microsoft\\Edge\\User Data\\Default\\GPUCache\\",
    L"\\Mozilla\\Firefox\\Profiles\\*.default\\cache2\\",
    
    // Windows Search index
    L"\\Microsoft\\Search\\Data\\",
    
    // Large unnecessary files
    L"\\Packages\\",
    L"\\Microsoft\\Windows\\Explorer\\thumbcache"
};

static const std::vector<std::wstring> kExcludeExtensions = {
    L".tmp",
    L".temp",
    L".log",
    L".dmp",
    L".etl",
    L".blf",
    L".regtrans-ms"
};

static const std::vector<std::wstring> kExcludeFileNames = {
    L"thumbs.db",
    L"Thumbs.db",
    L"desktop.ini",
    L"Desktop.ini"
};

// ============================================================================
// Helper: Check if path is a junction point or symbolic link
// ============================================================================
static bool IsJunctionOrSymlink(const std::wstring& path) noexcept {
    const DWORD attrs = GetFileAttributesW(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        return false;
    }
    
    // Check for reparse point attribute
    return (attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

// ============================================================================
// Helper: Check if file is OneDrive placeholder
// ============================================================================
static bool IsOneDrivePlaceholder(const std::wstring& path) noexcept {
    const DWORD attrs = GetFileAttributesW(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        return false;
    }
    
    // OneDrive placeholders have these attributes:
    // FILE_ATTRIBUTE_OFFLINE or FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS
    return (attrs & FILE_ATTRIBUTE_OFFLINE) || 
           (attrs & FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS);
}

// ============================================================================
// Helper: Check if file is sparse
// ============================================================================
static bool IsSparseFile(HANDLE hFile) noexcept {
    BY_HANDLE_FILE_INFORMATION fileInfo;
    if (!GetFileInformationByHandle(hFile, &fileInfo)) {
        return false;
    }
    
    return (fileInfo.dwFileAttributes & FILE_ATTRIBUTE_SPARSE_FILE) != 0;
}

// ============================================================================
// PHASE 1 OPTIMIZATION: Adaptive Buffer Size Based on Disk Type
// Local enum to avoid conflicts with PerformanceBenchmarks.cpp
// ============================================================================

enum class FsDiskType {
    Unknown = 0,
    HDD = 1,      // Rotational - use smaller buffers (1-2MB)
    SSD = 2,      // Solid state - use medium buffers (4-8MB)
    NVMe = 3,     // NVMe - use large buffers (8-16MB)
    Network = 4,  // Network - use medium buffers (2-4MB)
    Removable = 5 // USB - use adaptive (2-4MB)
};

/// <summary>
/// Detect disk type for adaptive performance
/// Returns conservative default if detection fails
/// </summary>
static FsDiskType DetectDiskType(const std::wstring& path) noexcept {
    if (path.empty()) return FsDiskType::SSD; // Safe default
    
    // Handle UNC paths (network)
    if (path.length() >= 2 && path[0] == L'\\' && path[1] == L'\\') {
        return FsDiskType::Network;
    }
    
    // Get drive letter
    if (path.length() < 2 || path[1] != L':') {
        return FsDiskType::SSD; // Safe default for relative paths
    }
    
    std::wstring volumePath = std::wstring(1, path[0]) + L":\\" ;
    
    // Check drive type first (fast)
    using enum FsDiskType;
    switch (const UINT driveType = GetDriveTypeW(volumePath.c_str())) {
        case DRIVE_REMOTE:
            return Network;
        case DRIVE_REMOVABLE:
            return Removable;
        case DRIVE_CDROM:
        case DRIVE_NO_ROOT_DIR:
        case DRIVE_UNKNOWN:
            return SSD; // Safe default
        case DRIVE_FIXED:
        case DRIVE_RAMDISK:
            break; // Continue with detailed detection
        default:
            return SSD; // Safe fallback for unknown drive types
    }
    
    // Try to detect rotational vs solid-state
    std::wstring physicalDrive = std::format(LR"(\\.\{}:)", path[0]);
    
    HANDLE hDevice = CreateFileW(
        physicalDrive.c_str(),
        0, // No access needed for query
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        0,
        nullptr);
    
    if (hDevice == INVALID_HANDLE_VALUE) {
        return FsDiskType::SSD; // Safe default if can't open device
    }
    
    // Query seek penalty property (HDD has seek penalty, SSD doesn't)
    STORAGE_PROPERTY_QUERY query{};
    query.PropertyId = StorageDeviceSeekPenaltyProperty;
    query.QueryType = PropertyStandardQuery;
    
    DEVICE_SEEK_PENALTY_DESCRIPTOR seekPenalty{};
    DWORD bytesReturned = 0;
    
    BOOL result = DeviceIoControl(
        hDevice,
        IOCTL_STORAGE_QUERY_PROPERTY,
        &query,
        sizeof(query),
        &seekPenalty,
        sizeof(seekPenalty),
        &bytesReturned,
        nullptr);
    
    CloseHandle(hDevice);
    
    if (result && bytesReturned >= sizeof(DEVICE_SEEK_PENALTY_DESCRIPTOR)) {
        return seekPenalty.IncursSeekPenalty ? FsDiskType::HDD : FsDiskType::SSD;
    }
    
    // Default to SSD (most common on modern systems, safe performance choice)
    return FsDiskType::SSD;
}

/// <summary>
/// Get optimal buffer size based on disk type
/// Returns size in bytes
/// </summary>
static DWORD GetOptimalBufferSize(FsDiskType diskType, int manualSizeMB) noexcept {
    // If manual override specified, use it
    if (manualSizeMB > 0) {
        return static_cast<DWORD>(manualSizeMB) * 1024 * 1024;
    }
    
    // Adaptive sizing based on disk type
    using enum FsDiskType;
    switch (diskType) {
        case HDD:
            return 1 * 1024 * 1024;  // 1 MB - avoid seek thrashing on HDDs
        
        case Network:
            return 2 * 1024 * 1024;  // 2 MB - balance latency and throughput
        
        case Removable:
            return 2 * 1024 * 1024;  // 2 MB - USB varies, conservative choice
        
        case SSD:
            return 4 * 1024 * 1024;  // 4 MB - good balance for SSDs
        
        case NVMe:
            return 8 * 1024 * 1024;  // 8 MB - maximize NVMe throughput
        
        case Unknown:
            return 2 * 1024 * 1024;  // 2 MB - safe default for unknown hardware
        
        default:
            return 2 * 1024 * 1024;  // Fallback for any future disk types
    }
}

/// <summary>
/// Get recommended thread count for parallel copy
/// </summary>
static int GetRecommendedThreadCount(FsDiskType diskType) noexcept {
    auto hwThreads = static_cast<int>(std::thread::hardware_concurrency());
    if (hwThreads == 0) hwThreads = 4; // Fallback for older systems
    
    using enum FsDiskType;
    switch (diskType) {
        case HDD:
            return 1; // CRITICAL: HDDs are SLOWER with parallel I/O (seek thrashing)
        
        case Network:
            return std::min(2, hwThreads); // Limited parallelism for network
        
        case Removable:
            return std::min(2, hwThreads); // USB varies
        
        case SSD:
            return std::min(4, std::max(2, hwThreads / 2)); // 2-4 threads
        
        case NVMe:
            return std::min(8, hwThreads); // Max parallelism for NVMe
        
        case Unknown:
        default:
            return std::min(2, hwThreads); // Conservative for older systems
    }
}

// ============================================================================
// Helper: Get file size (including sparse files)
// ============================================================================
static uint64_t GetFileSize(HANDLE hFile) noexcept {
    LARGE_INTEGER size;
    if (!GetFileSizeEx(hFile, &size)) {
        return 0;
    }
    return static_cast<uint64_t>(size.QuadPart);
}

// ============================================================================
// Helper: Simple xxHash-like hash for integrity checking
// ============================================================================
static uint64_t SimpleHash64(const std::byte* data, const size_t length) noexcept {
    constexpr uint64_t prime = 0x9E3779B185EBCA87ULL;
    uint64_t hash = 0;

    // Process 8 bytes at a time for better throughput
    size_t i = 0;
    const size_t aligned = length & ~size_t(7);
    for (; i < aligned; i += 8) {
        uint64_t block;
        std::memcpy(&block, data + i, sizeof(block));
        hash = (hash ^ block) * prime;
    }

    // Handle remaining bytes
    for (; i < length; i++) {
        hash = (hash ^ static_cast<uint8_t>(data[i])) * prime;
    }

    return hash;
}

// ============================================================================
// Helper: Check if path should be excluded from copy
// Now respects skipExclusions option for full copy mode
// ============================================================================
[[nodiscard]] static bool ShouldExcludePath(const std::wstring& path, const bool skipExclusions) noexcept {
    // If skipExclusions is true (full copy mode), don't exclude anything
    if (skipExclusions) {
        return false;
    }

    // Check path patterns
    if (std::ranges::any_of(kExcludePatterns, [&path](const auto& pattern) {
        return path.find(pattern) != std::wstring::npos;
    })) {
        return true;
    }

    // Check file extensions using ends_with (no allocation)
    for (const auto& ext : kExcludeExtensions) {
        if (path.ends_with(ext)) {
            return true;
        }
    }

    // Extract filename without constructing fs::path (avoids heap allocation)
    auto lastSep = path.find_last_of(L"\\/");
    std::wstring_view fileName = (lastSep != std::wstring::npos) 
        ? std::wstring_view(path).substr(lastSep + 1) 
        : std::wstring_view(path);
    for (const auto& excludeName : kExcludeFileNames) {
        if (_wcsnicmp(fileName.data(), excludeName.c_str(), 
                      (std::max)(fileName.size(), excludeName.size())) == 0) {
            return true;
        }
    }

    return false;
}

// ============================================================================
// FileSystemCopier Implementation
// ============================================================================

FileSystemCopier::FileSystemCopier() = default;
FileSystemCopier::~FileSystemCopier() = default;

void FileSystemCopier::LogError(const std::wstring& msg) const {
    OwLog::Error(msg, L"FileSystemCopier");
}

void FileSystemCopier::LogInfo(const std::wstring& msg) const {
    OwLog::Info(msg, L"FileSystemCopier");
}

void FileSystemCopier::LogVerbose(const std::wstring& msg) const {
    OwLog::Debug(msg, L"FileSystemCopier");
}

[[nodiscard]] std::wstring FileSystemCopier::GetErrorMessage(const DWORD errorCode) const noexcept {
    return std::format(L"Error: {}", errorCode);
}

// ============================================================================
// Long Path Support: Add \\?\ prefix for paths > 260 characters
// C++20: Using starts_with for cleaner code
// ============================================================================
[[nodiscard]] std::wstring FileSystemCopier::EnsureLongPathPrefix(const std::wstring& path) const noexcept {
    // C++20: starts_with (S3628: raw string for readability)
    if (path.starts_with(LR"(\\?\)")) {
        return path;
    }
    
    // UNC path: \\server\share -> \\?\UNC\server\share (S3628)
    if (path.starts_with(LR"(\\)")) {
        return std::format(LR"(\\?\UNC\{})", path.substr(2));
    }
    
    // Regular path: C:\path -> \\?\C:\path (S3628)
    if (path.length() >= 2 && path[1] == L':') {
        return std::format(LR"(\\?\{})", path);
    }
    
    // Already absolute
    return path;
}

void FileSystemCopier::CreateDirRecursive(const std::wstring& path) const noexcept {
    try {
        fs::create_directories(path);
    } catch (const fs::filesystem_error&) {
    }
}

[[nodiscard]] bool FileSystemCopier::IsFileLocked(const DWORD errorCode) const noexcept {
    return (errorCode == ERROR_SHARING_VIOLATION || errorCode == ERROR_LOCK_VIOLATION);
}

[[nodiscard]] bool FileSystemCopier::IsAccessDenied(const DWORD errorCode) const noexcept {
    return (errorCode == ERROR_ACCESS_DENIED || errorCode == ERROR_PRIVILEGE_NOT_HELD);
}

// ============================================================================
// Helper: RAII Handle wrapper for Win32 file handles
// ============================================================================
class ScopedHandle {
public:
    constexpr explicit ScopedHandle(HANDLE h = INVALID_HANDLE_VALUE) noexcept : m_handle(h) {}
    ~ScopedHandle() { Close(); }
    
    ScopedHandle(const ScopedHandle&) = delete;
    ScopedHandle& operator=(const ScopedHandle&) = delete;
    
    constexpr ScopedHandle(ScopedHandle&& other) noexcept : m_handle(other.m_handle) {
        other.m_handle = INVALID_HANDLE_VALUE;
    }
    
    void Close() noexcept {
        if (m_handle != INVALID_HANDLE_VALUE) {
            CloseHandle(m_handle);
            m_handle = INVALID_HANDLE_VALUE;
        }
    }
    
    [[nodiscard]] constexpr HANDLE Get() const noexcept { return m_handle; }
    void Reset(HANDLE h) noexcept { Close(); m_handle = h; }
    [[nodiscard]] constexpr bool IsValid() const noexcept { return m_handle != INVALID_HANDLE_VALUE; }

private:
    HANDLE m_handle;
};

// ============================================================================
// Helper: Open source file with VSS fallback for locked files
// ============================================================================
static HANDLE OpenSourceFileWithVssFallback(
    const std::wstring& srcLongPath,
    const std::wstring& entryPath,
    VssHelper* vssHelper,
    bool useVss,
    std::function<void(const std::wstring&)> logInfo) {
    
    HANDLE hSource = CreateFileW(
        srcLongPath.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );
    
    if (hSource == INVALID_HANDLE_VALUE) {
        DWORD err = GetLastError();
        
        // VSS fallback for locked files
        if ((err == ERROR_SHARING_VIOLATION || err == ERROR_LOCK_VIOLATION) 
            && vssHelper && useVss && vssHelper->IsSnapshotActive()) {
                std::wstring vssPath = vssHelper->ConvertToSnapshotPath(entryPath);
                logInfo(L"File locked, using VSS: " + entryPath);
                
                hSource = CreateFileW(
                    vssPath.c_str(),
                    GENERIC_READ,
                    FILE_SHARE_READ | FILE_SHARE_WRITE,
                    nullptr,
                    OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL,
                    nullptr
                );
        }
    }
    
    return hSource;
}

// ============================================================================
// Helper: Copy file data with integrity hash calculation
// PHASE 1: Now uses adaptive buffer size and optional verification
// ============================================================================
struct FileCopyResult {
    bool success = false;
    uint64_t srcHash = 0;
    uint64_t bytesWritten = 0;
};

static FileCopyResult CopyFileDataWithHash(
    HANDLE hSource, 
    HANDLE hDest, 
    DWORD bufferSize,
    bool calculateHash) 
{
    FileCopyResult result;
    
    // OPTIMIZATION: Use stack buffer for small files, heap for large
    // Avoid repeated heap allocations for small transfers
    constexpr DWORD STACK_BUFFER_SIZE = 64 * 1024; // 64KB on stack
    std::array<BYTE, STACK_BUFFER_SIZE> stackBuffer{};
    std::vector<BYTE> heapBuffer;
    
    BYTE* buffer;
    if (bufferSize <= STACK_BUFFER_SIZE) [[likely]] {
        buffer = stackBuffer.data();
    } else {
        heapBuffer.resize(bufferSize);
        buffer = heapBuffer.data();
    }
    
    DWORD bytesRead = 0;
    DWORD bytesWritten = 0;
    
    while (ReadFile(hSource, buffer, bufferSize, &bytesRead, nullptr) && bytesRead > 0) {
        // Calculate source hash only if verification enabled
        if (calculateHash) [[unlikely]] {
            result.srcHash ^= SimpleHash64(reinterpret_cast<const std::byte*>(buffer), bytesRead);
        }
        
        // Write to destination
        if (!WriteFile(hDest, buffer, bytesRead, &bytesWritten, nullptr) || bytesWritten != bytesRead) [[unlikely]] {
            return result; // failure
        }
        
        result.bytesWritten += bytesRead;
    }
    
    result.success = true;
    return result;
}

// ============================================================================
// Helper: Verify copied file integrity by reading back and hashing
// OPTIMIZATION: Reuse buffer between reads
// ============================================================================
static bool VerifyFileCopyIntegrity(const std::wstring& dstPath, uint64_t expectedHash) {
    ScopedHandle hDest(CreateFileW(
        dstPath.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
        nullptr
    ));
    
    if (!hDest.IsValid()) [[unlikely]] {
        return false;
    }
    
    // OPTIMIZATION: Use stack buffer to avoid heap allocation
    constexpr DWORD bufferSize = 128 * 1024; // 128KB on stack is reasonable
    std::array<BYTE, bufferSize> buffer{};
    DWORD bytesRead;
    uint64_t dstHash = 0;
    
    while (ReadFile(hDest.Get(), buffer.data(), bufferSize, &bytesRead, nullptr) && bytesRead > 0) {
        dstHash ^= SimpleHash64(reinterpret_cast<const std::byte*>(buffer.data()), bytesRead);
    }
    
    return expectedHash == dstHash;
}

// ============================================================================
// Helper: Retry file copy with standard filesystem API
// ============================================================================
static bool RetryFileCopyWithFallback(
    const fs::path& sourcePath,
    const fs::path& targetPath,
    int maxRetries,
    int retryDelayMs,
    std::function<void(const std::wstring&)> logInfo,
    std::function<void(const std::wstring&)> logError) {
    
    for (int retry = 0; retry < maxRetries; retry++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(retryDelayMs));
        try {
            fs::copy_file(sourcePath, targetPath, fs::copy_options::overwrite_existing);
            logInfo(L"Retry succeeded: " + sourcePath.wstring());
            return true;
        }
        catch (const fs::filesystem_error&) {
            if (retry == maxRetries - 1) {
                logError(L"All retries failed: " + sourcePath.wstring());
            }
        }
    }
    return false;
}

// ============================================================================
// Helper structures for reducing parameter count
// ============================================================================

struct CopyCallbacks {
    const std::function<void(const std::wstring&)>& logInfo;
    const std::function<void(const std::wstring&)>& logError;
    const std::function<void(const std::wstring&)>& logVerbose;
};

struct FileCopyContext {
    const std::wstring& srcLongPath;
    const std::wstring& dstLongPath;
    const std::wstring& entryPath;
    VssHelper* vssHelper;
    const FsCopyOptions& options;
    FsCopyStats& outStats;
    FsDiskType diskType;
    const CopyCallbacks& callbacks;
};

// ============================================================================
// Helper: Copy single file with integrity checking
// PHASE 1: Now uses adaptive buffer size and optional verification
// ============================================================================
static bool CopyFileWithIntegrity(const FileCopyContext& ctx) {
    
    // PHASE 1: Get optimal buffer size based on disk type
    DWORD bufferSize = ctx.options.adaptiveBufferSize 
        ? GetOptimalBufferSize(ctx.diskType, ctx.options.manualBufferSizeMB)
        : 1024 * 1024;
    
    // Open source file with VSS fallback
    ScopedHandle hSource(OpenSourceFileWithVssFallback(
        ctx.srcLongPath, ctx.entryPath, ctx.vssHelper, ctx.options.useVss, ctx.callbacks.logInfo));
    
    if (!hSource.IsValid()) {
        throw FileOpenException("Cannot open source file");
    }
    
    // Check if sparse file
    bool isSparse = IsSparseFile(hSource.Get());
    uint64_t fileSize = GetFileSize(hSource.Get());
    
    // Open destination file
    ScopedHandle hDest(CreateFileW(
        ctx.dstLongPath.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL | (isSparse ? FILE_ATTRIBUTE_SPARSE_FILE : 0),
        nullptr
    ));
    
    if (!hDest.IsValid()) {
        throw FileOpenException("Cannot create destination file");
    }
    
    // Copy data with optional hash calculation (PHASE 1: can disable for performance)
    bool calculateHash = ctx.options.enableIntegrityVerification;
    auto copyResult = CopyFileDataWithHash(hSource.Get(), hDest.Get(), bufferSize, calculateHash);
    if (!copyResult.success) {
        throw FileWriteException("Write failed");
    }
    
    // Close handles before verification
    hSource.Close();
    hDest.Close();
    
    // PHASE 1: Only verify if integrity verification enabled
    if (calculateHash && ctx.options.enableIntegrityVerification) {
        ScopedHandle hVerify(CreateFileW(
            ctx.dstLongPath.c_str(),
            GENERIC_READ,
            FILE_SHARE_READ,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr
        ));
        
        if (hVerify.IsValid()) {
            std::vector<BYTE> buffer(bufferSize);
            DWORD bytesRead;
            uint64_t dstHash = 0;
            
            while (ReadFile(hVerify.Get(), buffer.data(), bufferSize, &bytesRead, nullptr) && bytesRead > 0) {
                dstHash ^= SimpleHash64(reinterpret_cast<const std::byte*>(buffer.data()), bytesRead);
            }
            hVerify.Close();
            
            if (copyResult.srcHash != dstHash) {
                ctx.callbacks.logError(L"Integrity check failed: " + ctx.entryPath);
                DeleteFileW(ctx.dstLongPath.c_str());
                ctx.outStats.filesFailed++;
                return false;
            }
        }
    }
    
    ctx.outStats.filesCopied++;
    ctx.outStats.bytesCopied += fileSize;
    ctx.callbacks.logVerbose(L"Copied: " + ctx.entryPath + L" (" + std::to_wstring(fileSize / 1024) + L" KB)");
    
    return true;
}

// ============================================================================
// Helper: Check if entry should be skipped based on junction/symlink rules
// Returns: true if should skip, false if should process
// ============================================================================
static bool ShouldSkipJunctionOrSymlink(
    const std::wstring& entryPath,
    const FsCopyOptions& options,
    const std::function<void(const std::wstring&)>& logInfo,
    const std::function<void(const std::wstring&)>& logVerbose) {
    
    if (!IsJunctionOrSymlink(entryPath)) {
        return false; // Not a junction/symlink, don't skip
    }
    
    if (options.copyJunctions) {
        logInfo(L"Copying junction target: " + entryPath);
        return false; // Copy junction targets
    }
    
    if (!options.followJunctions) {
        logVerbose(L"Skipping junction/symlink: " + entryPath);
        return true; // Skip junctions
    }
    
    logInfo(L"Junction point detected (skipped): " + entryPath);
    return true; // Skip by default
}

// ============================================================================
// Helper: Process single file entry (extracted to reduce complexity)
// ============================================================================
static void ProcessFileEntry(
    const fs::directory_entry& entry,
    const std::wstring& sourceRoot,
    const std::wstring& targetRoot,
    const FsCopyOptions& options,
    VssHelper* vssHelper,
    FsCopyStats& outStats,
    FsDiskType diskType,
    const std::function<void(const std::wstring&)>& logInfo,
    const std::function<void(const std::wstring&)>& logError,
    const std::function<void(const std::wstring&)>& logVerbose) {
    
    outStats.filesTotal++;
    
    const std::wstring entryPath = entry.path().wstring();
    
    // Skip OneDrive placeholders
    if (IsOneDrivePlaceholder(entryPath)) {
        logInfo(std::format(L"OneDrive placeholder (skipped): {}", entryPath));
        outStats.filesTotal--;
        return;
    }
    
    // Calculate paths
    const fs::path relativePath = fs::relative(entry.path(), sourceRoot);
    const fs::path targetPath = fs::path(targetRoot) / relativePath;
    const std::wstring srcLongPath = targetPath.wstring().starts_with(LR"(\\?\)") 
        ? entryPath : (LR"(\\?\)" + entryPath);
    const std::wstring dstLongPath = targetPath.wstring().starts_with(LR"(\\?\)") 
        ? targetPath.wstring() : (LR"(\\?\)" + targetPath.wstring());
    
    // Create parent directory
    if (targetPath.has_parent_path()) {
        fs::create_directories(targetPath.parent_path());
    }
    
    if (options.dryRun) {
        outStats.filesCopied++;
        return;
    }
    
    // Try to copy file
    try {
        CopyCallbacks callbacks{ logInfo, logError, logVerbose };
        FileCopyContext ctx{ srcLongPath, dstLongPath, entryPath, vssHelper, 
                             options, outStats, diskType, callbacks };
        
        bool copied = CopyFileWithIntegrity(ctx);
        if (copied) return; // Success
    }
    catch (const FileCopyException& e) {
        outStats.filesFailed++;
        logError(std::format(L"Failed to copy: {} - {}", 
            entryPath, std::wstring(e.what(), e.what() + strlen(e.what()))));
        
        // Retry logic
        if (options.maxRetries > 0) {
            bool retrySuccess = RetryFileCopyWithFallback(
                entry.path(), targetPath,
                options.maxRetries, options.retryDelayMs,
                logInfo, logError);
            
            if (retrySuccess) {
                outStats.filesCopied++;
                outStats.filesFailed--;
                outStats.bytesCopied += entry.file_size();
            }
        }
    }
}

// ============================================================================
// Helper: Process directory or file entry based on type
// ============================================================================
static void ProcessDirectoryEntry(
    const fs::directory_entry& entry,
    const fs::path& sourceRoot,
    const fs::path& targetRoot,
    const FsCopyOptions& options,
    VssHelper* vssHelper,
    FsCopyStats& outStats,
    FsDiskType diskType,
    const CopyCallbacks& callbacks) {
    
    if (entry.is_directory()) {
        fs::create_directories(fs::path(targetRoot) / fs::relative(entry.path(), sourceRoot));
    }
    else if (entry.is_regular_file()) {
        ProcessFileEntry(entry, sourceRoot.wstring(), targetRoot.wstring(), 
                        options, vssHelper, outStats, diskType,
                        callbacks.logInfo, callbacks.logError, callbacks.logVerbose);
    }
}

// ============================================================================
// Helper: Detect and log disk type information
// ============================================================================
static FsDiskType DetectAndLogDiskType(
    const fs::path& targetRoot,
    const FsCopyOptions& options,
    const std::function<void(const std::wstring&)>& logInfo) {
    
    if (!options.adaptiveBufferSize && !options.enableParallelCopy) {
        return FsDiskType::SSD; // Safe default when adaptive features disabled
    }
    
    FsDiskType diskType = DetectDiskType(targetRoot.wstring());
    
    // Log disk type for diagnostics
    const wchar_t* diskTypeStr = [diskType]() {
        using enum FsDiskType;
        switch (diskType) {
            case HDD: return L"HDD (Rotational)";
            case SSD: return L"SSD";
            case NVMe: return L"NVMe";
            case Network: return L"Network";
            case Removable: return L"Removable";
            case Unknown:
            default: return L"Unknown";
        }
    }();
    
    DWORD bufferSize = GetOptimalBufferSize(diskType, options.manualBufferSizeMB);
    logInfo(std::format(L"Detected disk type: {} (buffer: {} MB)", 
        diskTypeStr, bufferSize / 1024 / 1024));
    
    return diskType;
}

// ============================================================================
// Main CopyDirectoryTree Implementation
// PHASE 1: Now with adaptive buffer sizing and disk-aware performance
// PHASE 2: Uses AsyncCopyEngine for high-performance I/O when enabled
// ============================================================================
bool FileSystemCopier::CopyDirectoryTree(
const fs::path& sourceRoot,
const fs::path& targetRoot,
const FsCopyOptions& options,
VssHelper* vssHelper,
FsCopyStats& outStats,
[[maybe_unused]] FsProgressCallback progressCb) {
    
    if (!fs::exists(sourceRoot)) {
        LogError(L"Source directory does not exist: " + sourceRoot.wstring());
        return false;
    }
    
    if (!fs::is_directory(sourceRoot)) {
        LogError(L"Source is not a directory: " + sourceRoot.wstring());
        return false;
    }
    
    // PHASE 2: Use async engine for high-performance I/O if enabled
    if (options.useAsyncEngine && !options.dryRun) {
        LogInfo(L"Using high-performance async copy engine");
        return CopyDirectoryTreeAsync(sourceRoot, targetRoot, options, outStats, progressCb);
    }
    
    // Legacy synchronous copy path
    LogInfo(L"Using legacy synchronous copy (useAsyncEngine=false)");

    try {
        // Create target root directory
        fs::create_directories(targetRoot);
        
        LogInfo(L"Copying from: " + sourceRoot.wstring());
        LogInfo(L"Copying to: " + targetRoot.wstring());
        
        // Create callbacks once for the entire operation
        auto logInfoFn = [this](const std::wstring& msg) { LogInfo(msg); };
        auto logErrorFn = [this](const std::wstring& msg) { LogError(msg); };
        auto logVerboseFn = [this](const std::wstring& msg) { LogVerbose(msg); };
        CopyCallbacks callbacks{ logInfoFn, logErrorFn, logVerboseFn };
        
        // PHASE 1: Detect disk type for adaptive performance
        FsDiskType diskType = DetectAndLogDiskType(targetRoot, options, callbacks.logInfo);

        // Iterate through all files and directories
        for (const auto& entry : fs::recursive_directory_iterator(
            sourceRoot, 
            fs::directory_options::skip_permission_denied)) {
            
            try {
                std::wstring entryPath = entry.path().wstring();
                
                // Skip junction points to avoid infinite loops
                if (ShouldSkipJunctionOrSymlink(entryPath, options, callbacks.logInfo, callbacks.logVerbose)) {
                    continue;
                }
                
                // Skip excluded paths (respects skipExclusions option)
                if (ShouldExcludePath(entryPath, options.skipExclusions)) {
                    LogVerbose(L"Excluded: " + entryPath);
                    continue;
                }

                // Process directory or file based on type
                ProcessDirectoryEntry(entry, sourceRoot, targetRoot, options, 
                                     vssHelper, outStats, diskType, callbacks);
            }
            catch (const fs::filesystem_error&) {
                outStats.filesFailed++;
                LogError(L"Error processing entry: " + entry.path().wstring());
            }
        }

        LogInfo(std::format(L"Copy complete: {} files copied, {} failed",
               outStats.filesCopied, outStats.filesFailed));
        
        LogInfo(std::format(L"Data copied: {} MB", outStats.bytesCopied / 1024 / 1024));
        
        return outStats.filesFailed == 0;
    }
    catch (const fs::filesystem_error& e) {
        LogError(L"Filesystem error: " + std::wstring(e.what(), e.what() + strlen(e.what())));
        return false;
    }
    catch (const std::exception& e) {
        LogError(L"Unexpected error: " + std::wstring(e.what(), e.what() + strlen(e.what())));
        return false;
    }
}

bool FileSystemCopier::CopySingleFile(
const std::wstring& sourceFile,
const std::wstring& targetFile,
const FsCopyOptions& options,
[[maybe_unused]] VssHelper* vssHelper,
[[maybe_unused]] FsCopyStats& currentStats,
[[maybe_unused]] FsProgressCallback progressCb,
[[maybe_unused]] std::mutex& statsMutex) {
    
    if (options.dryRun) return true;
    try {
        fs::copy_file(sourceFile, targetFile, fs::copy_options::overwrite_existing);
        return true;
    } catch (...) {
        return false;
    }
}

bool FileSystemCopier::CopyViaRobocopy(const std::wstring& src, const std::wstring& dest) {
    try {
        fs::copy_file(src, dest, fs::copy_options::overwrite_existing);
        return true;
    } catch (...) {
        return false;
    }
}

// ============================================================================
// Async Engine Initialization
// ============================================================================

bool FileSystemCopier::InitializeAsyncEngine(const FsCopyOptions& options) {
    if (m_asyncEngine) {
        m_asyncEngine->Shutdown();
        m_asyncEngine.reset();
    }
    
    m_asyncEngine = std::make_unique<AsyncCopyEngine>();
    
    AsyncCopyEngineOptions engineOptions;
    engineOptions.workerThreads = options.maxParallelThreads > 0 
        ? static_cast<size_t>(options.maxParallelThreads) : 0;
    engineOptions.maxInFlightOps = options.maxInFlightOps;
    engineOptions.enableDirectIo = options.useDirectIo;
    engineOptions.enableMemoryMapped = options.useMemoryMapped;
    engineOptions.enableWriteThrough = true;
    engineOptions.cancelFlag = options.cancelFlag;
    engineOptions.pauseFlag = options.pauseFlag;
    
    return m_asyncEngine->Initialize(engineOptions);
}

// ============================================================================
// High-Performance Async Copy
// ============================================================================

bool FileSystemCopier::CopyDirectoryTreeAsync(
    const fs::path& sourceRoot,
    const fs::path& targetRoot,
    const FsCopyOptions& options,
    FsCopyStats& outStats,
    [[maybe_unused]] FsProgressCallback progressCb) {
    
    if (!fs::exists(sourceRoot)) {
        LogError(L"Source directory does not exist: " + sourceRoot.wstring());
        return false;
    }
    
    LogInfo(L"=== High-Performance Async Copy Engine ===");
    LogInfo(L"Source: " + sourceRoot.wstring());
    LogInfo(L"Target: " + targetRoot.wstring());
    LogInfo(std::format(L"Options: DirectIO={}, MemoryMapped={}, MaxInFlight={}, Compression={}",
        options.useDirectIo ? L"Yes" : L"No",
        options.useMemoryMapped ? L"Yes" : L"No",
        options.maxInFlightOps,
        options.enableCompression ? L"Yes" : L"No"));
    
    // Initialize async engine
    if (!InitializeAsyncEngine(options)) {
        LogError(L"Failed to initialize async copy engine");
        return false;
    }
    
    // Set up progress callback if provided
    if (progressCb) {
        AsyncCopyEngineOptions engineOptions;
        engineOptions.progressCallback = [&progressCb](const AsyncCopyProgress& progress) {
            progressCb(progress.currentFile, progress.bytesTransferred, progress.totalBytes);
        };
    }
    
    // Execute copy
    auto startTime = std::chrono::steady_clock::now();
    AsyncCopyResult result = m_asyncEngine->CopyDirectory(
        sourceRoot.wstring(), 
        targetRoot.wstring());
    auto endTime = std::chrono::steady_clock::now();
    
    // Populate stats
    outStats.filesCopied = result.filesCompleted;
    outStats.filesFailed = result.filesFailed;
    outStats.bytesCopied = result.bytesTransferred;
    outStats.totalTimeSeconds = result.totalTimeSeconds;
    outStats.averageSpeedMBps = result.averageSpeedMBps;
    outStats.peakSpeedMBps = result.peakSpeedMBps;
    
    LogInfo(std::format(L"Copy complete: {} files, {:.2f} MB in {:.2f}s ({:.2f} MB/s)",
        outStats.filesCopied,
        outStats.bytesCopied / (1024.0 * 1024.0),
        outStats.totalTimeSeconds,
        outStats.averageSpeedMBps));
    
    if (outStats.filesFailed > 0) {
        LogError(std::format(L"Failed files: {}", outStats.filesFailed));
        for (const auto& [path, error] : result.failedFiles) {
            LogError(std::format(L"  {} - {}", path, error));
        }
    }
    
    // Post-copy compression if enabled
    if (result.success && options.enableCompression) {
        LogInfo(L"Starting post-copy compression...");
        
        // Map compression level to Zstd level
        ZstdCompressionLevel zstdLevel;
        switch (options.compressionLevel) {
            case 1: zstdLevel = ZstdCompressionLevel::Fastest; break;
            case 3: zstdLevel = ZstdCompressionLevel::Fast; break;
            case 6: zstdLevel = ZstdCompressionLevel::Default; break;
            case 9: zstdLevel = ZstdCompressionLevel::Better; break;
            case 15: zstdLevel = ZstdCompressionLevel::Best; break;
            case 19: zstdLevel = ZstdCompressionLevel::Ultra; break;
            case 22: zstdLevel = ZstdCompressionLevel::Maximum; break;
            default: zstdLevel = ZstdCompressionLevel::Fast; break;
        }
        
        auto compressStart = std::chrono::steady_clock::now();
        size_t filesCompressed = 0;
        size_t compressFailed = 0;
        uint64_t totalCompressedSize = 0;
        
        // Compress all files in target directory
        try {
            for (const auto& entry : fs::recursive_directory_iterator(
                targetRoot, 
                fs::directory_options::skip_permission_denied)) {
                
                // Check cancellation
                if (options.cancelFlag && options.cancelFlag->load()) {
                    LogInfo(L"Compression cancelled by user");
                    break;
                }
                
                if (entry.is_regular_file()) {
                    std::wstring filePath = entry.path().wstring();
                    std::wstring compressedPath = filePath + L".zst";
                    
                    // Skip if already compressed
                    if (filePath.ends_with(L".zst")) continue;
                    
                    // Compress file
                    auto compressResult = ZstdCompressor::CompressFile(
                        filePath,
                        compressedPath,
                        zstdLevel,
                        nullptr,  // No progress callback for individual files
                        options.cancelFlag
                    );
                    
                    if (compressResult.success) {
                        // Delete original file
                        fs::remove(filePath);
                        filesCompressed++;
                        totalCompressedSize += compressResult.compressedSize;
                        
                        LogVerbose(std::format(L"Compressed: {} ({:.1f}% reduction)",
                            entry.path().filename().wstring(),
                            (1.0 - compressResult.compressionRatio) * 100.0));
                    } else {
                        compressFailed++;
                        LogError(std::format(L"Compression failed: {} - {}",
                            filePath, compressResult.errorMessage));
                    }
                }
            }
        } catch (const fs::filesystem_error& e) {
            LogError(std::format(L"Error during compression: {}",
                std::wstring(e.what(), e.what() + strlen(e.what()))));
        }
        
        auto compressEnd = std::chrono::steady_clock::now();
        double compressTime = std::chrono::duration<double>(compressEnd - compressStart).count();
        double compressSpeedMBps = compressTime > 0 
            ? (outStats.bytesCopied / (1024.0 * 1024.0)) / compressTime 
            : 0.0;
        
        LogInfo(std::format(L"Compression complete: {} files compressed, {} failed in {:.2f}s ({:.2f} MB/s)",
            filesCompressed, compressFailed, compressTime, compressSpeedMBps));
        
        // Update total time
        outStats.totalTimeSeconds += compressTime;
    }
    
    // Cleanup
    m_asyncEngine->Shutdown();
    m_asyncEngine.reset();
    
    return result.success;
}

bool FileSystemCopier::CopyFromVssSnapshot(
    const std::wstring& vssPath,
    const fs::path& targetRoot,
    const FsCopyOptions& options,
    FsCopyStats& outStats,
    [[maybe_unused]] FsProgressCallback progressCb) {
    
    LogInfo(L"=== VSS Snapshot Copy with Async Engine ===");
    LogInfo(L"VSS Path: " + vssPath);
    LogInfo(L"Target: " + targetRoot.wstring());
    
    // Initialize async engine
    if (!InitializeAsyncEngine(options)) {
        LogError(L"Failed to initialize async copy engine");
        return false;
    }
    
    // Execute copy from VSS
    AsyncCopyResult result = m_asyncEngine->CopyFromVssSnapshot(
        vssPath, 
        targetRoot.wstring());
    
    // Populate stats
    outStats.filesCopied = result.filesCompleted;
    outStats.filesFailed = result.filesFailed;
    outStats.bytesCopied = result.bytesTransferred;
    outStats.totalTimeSeconds = result.totalTimeSeconds;
    outStats.averageSpeedMBps = result.averageSpeedMBps;
    
    LogInfo(std::format(L"VSS Copy complete: {} files, {:.2f} MB ({:.2f} MB/s)",
        outStats.filesCopied,
        outStats.bytesCopied / (1024.0 * 1024.0),
        outStats.averageSpeedMBps));
    
    // Cleanup
    m_asyncEngine->Shutdown();
    m_asyncEngine.reset();
    
    return result.success;
}

} // namespace MigrationTool

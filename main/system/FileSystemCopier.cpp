#include "../header/FileSystemCopier.hpp"
#include "../header/Common.hpp"
#include "../header/VssHelper.hpp"
#include "../header/Logging.hpp"
#include <iostream>
#include <thread>
#include <chrono>
#include <mutex>
#include <atomic>
#include <memory>
#include <sstream>
#include <functional>
#include <format>
#include <windows.h>
#include <winioctl.h>

namespace fs = std::filesystem;

namespace MigrationTool {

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
static uint64_t SimpleHash64(const void* data, const size_t length) noexcept {
    constexpr uint64_t prime = 0x9E3779B185EBCA87ULL;
    const auto* bytes = static_cast<const uint8_t*>(data);
    uint64_t hash = 0;
    
    for (size_t i = 0; i < length; i++) {
        hash = (hash ^ bytes[i]) * prime;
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
    for (const auto& pattern : kExcludePatterns) {
        if (path.find(pattern) != std::wstring::npos) {
            return true;
        }
    }
    
    // C++20: Check file extensions using ends_with
    for (const auto& ext : kExcludeExtensions) {
        if (path.ends_with(ext)) {
            return true;
        }
    }
    
    // C++20: Use std::filesystem::path for filename extraction (S6185)
    const fs::path filePath(path);
    const std::wstring fileName = filePath.filename().wstring();
    for (const auto& excludeName : kExcludeFileNames) {
        if (_wcsicmp(fileName.c_str(), excludeName.c_str()) == 0) {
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
    } catch (...) {
        // Ignore errors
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
            && vssHelper && useVss) {
            if (vssHelper->IsSnapshotActive()) {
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
    }
    
    return hSource;
}

// ============================================================================
// Helper: Copy file data with integrity hash calculation
// ============================================================================
struct FileCopyResult {
    bool success = false;
    uint64_t srcHash = 0;
    uint64_t bytesWritten = 0;
};

static FileCopyResult CopyFileDataWithHash(HANDLE hSource, HANDLE hDest) {
    FileCopyResult result;
    
    const DWORD bufferSize = 1024 * 1024; // 1 MB buffer
    std::vector<BYTE> buffer(bufferSize);
    DWORD bytesRead, bytesWritten;
    
    while (ReadFile(hSource, buffer.data(), bufferSize, &bytesRead, nullptr) && bytesRead > 0) {
        // Calculate source hash
        result.srcHash ^= SimpleHash64(buffer.data(), bytesRead);
        
        // Write to destination
        if (!WriteFile(hDest, buffer.data(), bytesRead, &bytesWritten, nullptr) || bytesWritten != bytesRead) {
            return result; // failure
        }
        
        result.bytesWritten += bytesRead;
    }
    
    result.success = true;
    return result;
}

// ============================================================================
// Helper: Verify copied file integrity by reading back and hashing
// ============================================================================
static bool VerifyFileCopyIntegrity(const std::wstring& dstPath, uint64_t expectedHash) {
    ScopedHandle hDest(CreateFileW(
        dstPath.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    ));
    
    if (!hDest.IsValid()) {
        return false;
    }
    
    const DWORD bufferSize = 1024 * 1024;
    std::vector<BYTE> buffer(bufferSize);
    DWORD bytesRead;
    uint64_t dstHash = 0;
    
    while (ReadFile(hDest.Get(), buffer.data(), bufferSize, &bytesRead, nullptr) && bytesRead > 0) {
        dstHash ^= SimpleHash64(buffer.data(), bytesRead);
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
        catch (...) {
            if (retry == maxRetries - 1) {
                logError(L"All retries failed: " + sourcePath.wstring());
            }
        }
    }
    return false;
}

// ============================================================================
// Helper: Copy single file with integrity checking
// ============================================================================
static bool CopyFileWithIntegrity(
    const std::wstring& srcLongPath,
    const std::wstring& dstLongPath,
    const std::wstring& entryPath,
    VssHelper* vssHelper,
    const FsCopyOptions& options,
    FsCopyStats& outStats,
    std::function<void(const std::wstring&)> logInfo,
    std::function<void(const std::wstring&)> logError,
    std::function<void(const std::wstring&)> logVerbose) {
    
    // Open source file with VSS fallback
    ScopedHandle hSource(OpenSourceFileWithVssFallback(
        srcLongPath, entryPath, vssHelper, options.useVss, logInfo));
    
    if (!hSource.IsValid()) {
        throw std::runtime_error("Cannot open source file");
    }
    
    // Check if sparse file
    bool isSparse = IsSparseFile(hSource.Get());
    uint64_t fileSize = GetFileSize(hSource.Get());
    
    // Open destination file
    ScopedHandle hDest(CreateFileW(
        dstLongPath.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL | (isSparse ? FILE_ATTRIBUTE_SPARSE_FILE : 0),
        nullptr
    ));
    
    if (!hDest.IsValid()) {
        throw std::runtime_error("Cannot create destination file");
    }
    
    // Copy data with hash calculation
    auto copyResult = CopyFileDataWithHash(hSource.Get(), hDest.Get());
    if (!copyResult.success) {
        throw std::runtime_error("Write failed");
    }
    
    // Close handles before verification
    hSource.Close();
    hDest.Close();
    
    // Verify copy integrity
    ScopedHandle hVerify(CreateFileW(
        dstLongPath.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    ));
    
    if (hVerify.IsValid()) {
        const DWORD bufferSize = 1024 * 1024;
        std::vector<BYTE> buffer(bufferSize);
        DWORD bytesRead;
        uint64_t dstHash = 0;
        
        while (ReadFile(hVerify.Get(), buffer.data(), bufferSize, &bytesRead, nullptr) && bytesRead > 0) {
            dstHash ^= SimpleHash64(buffer.data(), bytesRead);
        }
        hVerify.Close();
        
        if (copyResult.srcHash != dstHash) {
            logError(L"Integrity check failed: " + entryPath);
            DeleteFileW(dstLongPath.c_str());
            outStats.filesFailed++;
            return false;
        }
    }
    
    outStats.filesCopied++;
    outStats.bytesCopied += fileSize;
    logVerbose(L"Copied: " + entryPath + L" (" + std::to_wstring(fileSize / 1024) + L" KB)");
    
    return true;
}

// ============================================================================
// Main CopyDirectoryTree Implementation
// ============================================================================
bool FileSystemCopier::CopyDirectoryTree(
    const std::wstring& sourceRoot,
    const std::wstring& targetRoot,
    const FsCopyOptions& options,
    VssHelper* vssHelper,
    FsCopyStats& outStats,
    FsProgressCallback progressCb) {
    
    if (!fs::exists(sourceRoot)) {
        LogError(L"Source directory does not exist: " + sourceRoot);
        return false;
    }
    
    if (!fs::is_directory(sourceRoot)) {
        LogError(L"Source is not a directory: " + sourceRoot);
        return false;
    }

    try {
        // Create target root directory
        fs::create_directories(targetRoot);
        
        LogInfo(L"Copying from: " + sourceRoot);
        LogInfo(L"Copying to: " + targetRoot);

        // Iterate through all files and directories
        for (const auto& entry : fs::recursive_directory_iterator(
            sourceRoot, 
            fs::directory_options::skip_permission_denied)) {
            
            try {
                std::wstring entryPath = entry.path().wstring();
                
                // Skip junction points to avoid infinite loops
                if (IsJunctionOrSymlink(entryPath)) {
                    if (options.copyJunctions) {
                        LogInfo(L"Copying junction target: " + entryPath);
                        // Allow copying, don't skip
                    } else if (!options.followJunctions) {
                        LogVerbose(L"Skipping junction/symlink: " + entryPath);
                        continue;
                    } else {
                        LogInfo(L"Junction point detected (skipped): " + entryPath);
                        continue;
                    }
                }
                
                // Skip excluded paths (respects skipExclusions option)
                if (ShouldExcludePath(entryPath, options.skipExclusions)) {
                    LogVerbose(L"Excluded: " + entryPath);
                    continue;
                }

                // Calculate relative path
                fs::path relativePath = fs::relative(entry.path(), sourceRoot);
                fs::path targetPath = fs::path(targetRoot) / relativePath;

                // Long path support
                std::wstring srcLongPath = EnsureLongPathPrefix(entryPath);
                std::wstring dstLongPath = EnsureLongPathPrefix(targetPath.wstring());

                if (entry.is_directory()) {
                    fs::create_directories(targetPath);
                }
                else if (entry.is_regular_file()) {
                    outStats.filesTotal++;
                    
                    // Skip OneDrive placeholders
                    if (IsOneDrivePlaceholder(entryPath)) {
                        LogInfo(L"OneDrive placeholder (skipped): " + entryPath);
                        outStats.filesTotal--;
                        continue;
                    }
                    
                    // Create parent directory if needed
                    if (targetPath.has_parent_path()) {
                        fs::create_directories(targetPath.parent_path());
                    }

                    // Copy file
                    if (!options.dryRun) {
                        try {
                            bool copied = CopyFileWithIntegrity(
                                srcLongPath, dstLongPath, entryPath,
                                vssHelper, options, outStats,
                                [this](const std::wstring& msg) { LogInfo(msg); },
                                [this](const std::wstring& msg) { LogError(msg); },
                                [this](const std::wstring& msg) { LogVerbose(msg); }
                            );
                            
                            if (!copied) continue; // Already counted as failed
                        }
                        catch (const std::exception& e) {
                            outStats.filesFailed++;
                            LogError(L"Failed to copy: " + entryPath + 
                                   L" - " + std::wstring(e.what(), e.what() + strlen(e.what())));
                            
                            // Retry logic if configured
                            if (options.maxRetries > 0) {
                                bool retrySuccess = RetryFileCopyWithFallback(
                                    entry.path(), targetPath,
                                    options.maxRetries, options.retryDelayMs,
                                    [this](const std::wstring& msg) { LogInfo(msg); },
                                    [this](const std::wstring& msg) { LogError(msg); }
                                );
                                
                                if (retrySuccess) {
                                    outStats.filesCopied++;
                                    outStats.filesFailed--;
                                    outStats.bytesCopied += entry.file_size();
                                }
                            }
                        }
                    }
                    else {
                        outStats.filesCopied++;  // Dry run counts as success
                    }
                }
            }
            catch (const std::exception& /*e*/) {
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

} // namespace MigrationTool
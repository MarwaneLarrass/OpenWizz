// ============================================================================
// FileOperations.cpp
// Native Windows file operations implementation
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "../include/FileOperations.hpp"
#include "../include/ErrorHandling.hpp"
#include <filesystem>
#include <thread>
#include <algorithm>
#include <format>

namespace fs = std::filesystem;

namespace MigrationTool {

// ============================================================================
// Internal Progress Tracking Structure
// ============================================================================

struct CopyContext {
    FileCopyOptions options;
    FileCopyProgress progress;
    std::wstring currentFile;
};

// ============================================================================
// CopyFileEx Callback Implementation
// Note: This function signature is mandated by Windows CopyFileEx API
// and cannot be changed to reduce parameter count (S107 suppression justified)
// ============================================================================

DWORD CALLBACK FileOperations::CopyProgressRoutine( // NOSONAR S107 - Required by CopyFileEx callback signature (Windows API)
LARGE_INTEGER TotalFileSize,
LARGE_INTEGER TotalBytesTransferred,
LARGE_INTEGER StreamSize [[maybe_unused]],
LARGE_INTEGER StreamBytesTransferred [[maybe_unused]],
DWORD dwStreamNumber [[maybe_unused]],
DWORD dwCallbackReason [[maybe_unused]],
HANDLE hSourceFile [[maybe_unused]],
HANDLE hDestinationFile [[maybe_unused]],
LPVOID lpData)
{
    auto* context = static_cast<CopyContext*>(lpData);
    if (!context)
        return PROGRESS_CONTINUE;
    
    // Check for cancellation
    if (IsCancelled(context->options.cancelFlag))
        return PROGRESS_CANCEL;
    
    // Update progress
    context->progress.totalBytes = TotalFileSize.QuadPart;
    context->progress.bytesTransferred = TotalBytesTransferred.QuadPart;
    context->progress.currentFile = context->currentFile;
    
    if (TotalFileSize.QuadPart > 0)
    {
        context->progress.percentComplete = 
            static_cast<int>((TotalBytesTransferred.QuadPart * 100) / TotalFileSize.QuadPart);
    }
    
    // Call user callback if provided
    if (context->options.progressCallback)
    {
        context->options.progressCallback(context->progress);
    }
    
    return PROGRESS_CONTINUE;
}

// ============================================================================
// Single File Copy
// ============================================================================

FileCopyResult FileOperations::CopyFileNative(
    const std::wstring& sourcePath,
    const std::wstring& destPath,
    const FileCopyOptions& options)
{
    if (sourcePath.empty() || destPath.empty())
    {
        return FileCopyResult::Failed(L"Source or destination path is empty");
    }
    
    if (!PathExists(sourcePath))
    {
        return FileCopyResult::Failed(L"Source file does not exist: " + sourcePath);
    }
    
    // Check if source is a junction point
    if (IsJunctionPoint(sourcePath) && !options.copyJunctions)
    {
        // Skip junction points
        return FileCopyResult::Success(0, 0);
    }
    
    // Prepare context for progress callback
    CopyContext context;
    context.options = options;
    context.currentFile = sourcePath;
    
    // Determine copy flags
    DWORD copyFlags = 0;
    if (options.failIfExists)
        copyFlags |= COPY_FILE_FAIL_IF_EXISTS;
    if (!options.useBufferedIO)
        copyFlags |= COPY_FILE_NO_BUFFERING;
    
    // Perform the copy
    if (BOOL result = ::CopyFileExW(
        sourcePath.c_str(),
        destPath.c_str(),
        options.progressCallback ? &CopyProgressRoutine : nullptr,
        options.progressCallback ? &context : nullptr,
        nullptr,
        copyFlags); !result)
    {
        DWORD error = ::GetLastError();
        if (error == ERROR_REQUEST_ABORTED)
        {
            return FileCopyResult::Failed(L"Operation cancelled by user", error);
        }
        return FileCopyResult::Failed(GetLastErrorString(error), error);
    }
    
    // Preserve timestamps if requested
    if (options.preserveTimestamps)
    {
        WIN32_FILE_ATTRIBUTE_DATA srcAttribs{};
        if (::GetFileAttributesExW(sourcePath.c_str(), GetFileExInfoStandard, &srcAttribs))
        {
            if (HANDLE hDest = ::CreateFileW(
                destPath.c_str(),
                FILE_WRITE_ATTRIBUTES,
                0,
                nullptr,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL,
                nullptr); hDest != INVALID_HANDLE_VALUE)
            {
                ::SetFileTime(hDest, &srcAttribs.ftCreationTime, 
                             &srcAttribs.ftLastAccessTime, &srcAttribs.ftLastWriteTime);
                ::CloseHandle(hDest);
            }
        }
    }
    
    // Get file size
    uint64_t fileSize = 0;
    if (WIN32_FILE_ATTRIBUTE_DATA fileInfo{}; 
        ::GetFileAttributesExW(destPath.c_str(), GetFileExInfoStandard, &fileInfo))
    {
        LARGE_INTEGER li{};  // Zero-initialize to avoid undefined behavior
        li.HighPart = fileInfo.nFileSizeHigh;
        li.LowPart = fileInfo.nFileSizeLow;
        fileSize = li.QuadPart;
    }
    
    return FileCopyResult::Success(fileSize, 1);
}

// ============================================================================
// Move File
// ============================================================================

bool FileOperations::MoveFileNative(
    const std::wstring& sourcePath,
    const std::wstring& destPath,
    bool replaceExisting)
{
    DWORD flags = MOVEFILE_COPY_ALLOWED | MOVEFILE_WRITE_THROUGH;
    if (replaceExisting)
        flags |= MOVEFILE_REPLACE_EXISTING;
    
    return ::MoveFileExW(sourcePath.c_str(), destPath.c_str(), flags) != 0;
}

// ============================================================================
// Delete File with Retry
// ============================================================================

bool FileOperations::DeleteFileWithRetry(
    const std::wstring& filePath,
    int maxRetries)
{
    for (int i = 0; i < maxRetries; ++i)
    {
        if (::DeleteFileW(filePath.c_str()))
            return true;
        
        DWORD error = ::GetLastError();
        if (error == ERROR_FILE_NOT_FOUND)
            return true;  // Already deleted
        
        if (error == ERROR_ACCESS_DENIED || error == ERROR_SHARING_VIOLATION)
        {
            // Wait and retry
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }
        
        return false;
    }
    
    return false;
}

// ============================================================================
// Copy Directory Tree
// ============================================================================

FileCopyResult FileOperations::CopyDirectoryTree( // NOSONAR S6010 - std::wstring required for WinAPI interop
    const std::wstring& sourcePath,
    const std::wstring& destPath,
    const FileCopyOptions& options)
{
    if (!PathExists(sourcePath))
    {
        return FileCopyResult::Failed(L"Source directory does not exist: " + sourcePath);
    }
    
    // Create destination directory
    if (!CreateDirectoryRecursive(destPath))
    {
        return FileCopyResult::Failed(L"Failed to create destination directory: " + destPath);
    }
    
    uint64_t totalBytes = 0;
    uint64_t totalFiles = 0;
    
    try
    {
        // Pre-compute source path length for fast relative path calculation
        // Avoids expensive fs::relative() call per entry (which internally calls canonical())
        const auto sourceLen = fs::path(sourcePath).native().length();

        for (const auto& entry : fs::recursive_directory_iterator(
            sourcePath, 
            fs::directory_options::skip_permission_denied))
        {
            // Check for cancellation
            if (IsCancelled(options.cancelFlag))
            {
                return FileCopyResult::Failed(L"Operation cancelled");
            }

            const auto& path = entry.path();
            // Fast relative path: strip sourceLen prefix instead of calling fs::relative()
            auto pathStr = path.native();
            std::wstring_view relativeView(pathStr);
            if (relativeView.length() > sourceLen)
            {
                relativeView.remove_prefix(sourceLen);
                if (!relativeView.empty() && (relativeView.front() == L'\\' || relativeView.front() == L'/'))
                    relativeView.remove_prefix(1);
            }
            auto targetPath = fs::path(destPath) / relativeView;
            
            if (entry.is_directory())
            {
                (void)CreateDirectoryRecursive(targetPath.wstring());
            }
            else if (entry.is_regular_file())
            {
                // Check for junction points
                if (IsJunctionPoint(path.wstring()) && !options.copyJunctions)
                    continue;
                
                auto result = CopyFileNative(path.wstring(), targetPath.wstring(), options);
                if (result.success)
                {
                    totalBytes += result.bytesCopied;
                    totalFiles += result.filesCount;
                }
            }
        }
    }
    catch (const fs::filesystem_error& ex)
    {
        // Safe conversion from narrow (char*) to wide string
        std::string narrow = ex.what();
        std::wstring wide(narrow.begin(), narrow.end());
        return FileCopyResult::Failed(wide);
    }
    
    return FileCopyResult::Success(totalBytes, totalFiles);
}

// ============================================================================
// Delete Directory Recursive
// ============================================================================

bool FileOperations::DeleteDirectoryRecursive(
    const std::wstring& dirPath,
    bool deleteJunctions)
{
    if (!PathExists(dirPath))
        return true;  // Already deleted
    
    try
    {
        for (const auto& entry : fs::recursive_directory_iterator(
            dirPath,
            fs::directory_options::skip_permission_denied))
        {
            const auto& path = entry.path();
            
            // Handle junction points specially
            if (IsJunctionPoint(path.wstring()))
            {
                if (deleteJunctions)
                {
                    ::RemoveDirectoryW(path.wstring().c_str());
                }
                continue;
            }
            
            if (entry.is_directory())
            {
                ::RemoveDirectoryW(path.wstring().c_str());
            }
            else
            {
                (void)DeleteFileWithRetry(path.wstring());
            }
        }
        
        // Delete root directory
        return ::RemoveDirectoryW(dirPath.c_str()) != 0;
    }
    catch (const fs::filesystem_error&)
    {
        return false;
    }
}

// ============================================================================
// Create Directory Recursive
// ============================================================================

bool FileOperations::CreateDirectoryRecursive(const std::wstring& dirPath)
{
    try
    {
        fs::create_directories(dirPath);
        return true;
    }
    catch (const std::filesystem::filesystem_error&)
    {
        return false;
    }
}

// ============================================================================
// Junction Point Detection
// ============================================================================

bool FileOperations::IsJunctionPoint(const std::wstring& path)
{
    DWORD attrs = ::GetFileAttributesW(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES)
        return false;
    
    return (attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

// ============================================================================
// Symbolic Link Detection
// ============================================================================

bool FileOperations::IsSymbolicLink(const std::wstring& path)
{
    try
    {
        return fs::is_symlink(path);
    }
    catch (const std::filesystem::filesystem_error&)
    {
        return false;
    }
}

// ============================================================================
// Get Reparse Point Target
// ============================================================================

std::optional<std::wstring> FileOperations::GetReparsePointTarget(
    const std::wstring& path)
{
    try
    {
        auto target = fs::read_symlink(path);
        return target.wstring();
    }
    catch (const std::filesystem::filesystem_error&)
    {
        return std::nullopt;
    }
}

// ============================================================================
// Get File Attributes
// ============================================================================

DWORD FileOperations::GetFileAttributesNative(const std::wstring& path)
{
    return ::GetFileAttributesW(path.c_str());
}

// ============================================================================
// Path Exists
// ============================================================================

bool FileOperations::PathExists(const std::wstring& path)
{
    return ::GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// ============================================================================
// Copy Multiple Files
// ============================================================================

FileCopyResult FileOperations::CopyMultipleFiles(
    const std::vector<std::pair<std::wstring, std::wstring>>& filePairs,
    const FileCopyOptions& options)
{
    uint64_t totalBytes = 0;
    uint64_t totalFiles = 0;
    
    for (const auto& [src, dest] : filePairs)
    {
        if (IsCancelled(options.cancelFlag))
        {
            return FileCopyResult::Failed(L"Operation cancelled");
        }
        
        auto result = CopyFileNative(src, dest, options);
        if (result.success)
        {
            totalBytes += result.bytesCopied;
            totalFiles += result.filesCount;
        }
        else
        {
            return result;  // Return first error
        }
    }
    
    return FileCopyResult::Success(totalBytes, totalFiles);
}

// ============================================================================
// Get Last Error String
// ============================================================================

std::wstring FileOperations::GetLastErrorString(DWORD errorCode)
{
    if (errorCode == 0)
        errorCode = ::GetLastError();
    
    wchar_t* msgBuf = nullptr;
    DWORD size = ::FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr,
        errorCode,
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPWSTR>(&msgBuf), // NOSONAR S3630 - Required by FormatMessageW API with FORMAT_MESSAGE_ALLOCATE_BUFFER
        0,
        nullptr);
    
    std::wstring message;
    if (size > 0)
    {
        message = msgBuf;
        ::LocalFree(msgBuf);
    }
    else
    {
        message = std::format(L"Error code: {}", errorCode);
    }
    
    return message;
}

// ============================================================================
// Mark for Deletion on Reboot
// ============================================================================

bool FileOperations::MarkForDeletionOnReboot(const std::wstring& path)
{
    return ::MoveFileExW(path.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT) != 0;
}

// ============================================================================
// Helper: Check Cancellation
// ============================================================================

bool FileOperations::IsCancelled(const std::atomic<bool>* cancelFlag)
{
    return cancelFlag && cancelFlag->load();
}

} // namespace MigrationTool

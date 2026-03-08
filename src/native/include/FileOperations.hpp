// ============================================================================
// FileOperations.hpp
// Native Windows file operations with optimized performance
//
// Purpose:
// - High-performance file copying using CopyFileEx
// - Directory scanning with parallel processing
// - Junction point and symbolic link handling
// - Progress tracking for large operations
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include "Common.hpp"
#include "ProgressTracking.hpp"
#include <string>
#include <filesystem>
#include <functional>
#include <atomic>
#include <optional>

namespace MigrationTool {

// ============================================================================
// File Copy Progress Callback
// ============================================================================

struct FileCopyProgress {
    uint64_t totalBytes = 0;
    uint64_t bytesTransferred = 0;
    std::wstring currentFile;
    int percentComplete = 0;
};

using FileCopyProgressCallback = std::function<void(const FileCopyProgress&)>;

// ============================================================================
// File Copy Options
// ============================================================================

struct FileCopyOptions {
    bool failIfExists = false;
    bool preserveTimestamps = true;
    bool preserveAttributes = true;
    bool copyJunctions = false;
    bool useBufferedIO = false;
    FileCopyProgressCallback progressCallback = nullptr;
    std::atomic<bool>* cancelFlag = nullptr;
};

// ============================================================================
// File Operations Results
// ============================================================================

struct FileCopyResult {
    bool success = false;
    uint64_t bytesCopied = 0;
    uint64_t filesCount = 0;
    std::wstring errorMessage;
    DWORD lastError = 0;
    
    [[nodiscard]] static FileCopyResult Success(uint64_t bytes, uint64_t files) noexcept {
        FileCopyResult result;
        result.success = true;
        result.bytesCopied = bytes;
        result.filesCount = files;
        return result;
    }
    
    [[nodiscard]] static FileCopyResult Failed(const std::wstring& error, DWORD errorCode = 0) noexcept {
        FileCopyResult result;
        result.success = false;
        result.errorMessage = error;
        result.lastError = errorCode;
        return result;
    }
};

// ============================================================================
// FileOperations Class
// Native Windows file operations wrapper
// ============================================================================

class FileOperations {
public:
    // ========================================================================
    // Single File Operations
    // ========================================================================
    
    /// <summary>
    /// Copy single file using native CopyFileEx for maximum performance
    /// </summary>
    [[nodiscard]] static FileCopyResult CopyFileNative(
        const std::wstring& sourcePath,
        const std::wstring& destPath,
        const FileCopyOptions& options = FileCopyOptions{});
    
    /// <summary>
    /// Move file with native MoveFileEx
    /// </summary>
    [[nodiscard]] static bool MoveFileNative(
        const std::wstring& sourcePath,
        const std::wstring& destPath,
        bool replaceExisting = false);
    
    /// <summary>
    /// Delete file with retry logic for locked files
    /// </summary>
    [[nodiscard]] static bool DeleteFileWithRetry(
        const std::wstring& filePath,
        int maxRetries = 3);
    
    // ========================================================================
    // Directory Operations
    // ========================================================================
    
    /// <summary>
    /// Copy entire directory tree with parallel processing
    /// </summary>
    [[nodiscard]] static FileCopyResult CopyDirectoryTree(
        const std::wstring& sourcePath,
        const std::wstring& destPath,
        const FileCopyOptions& options = FileCopyOptions{});
    
    /// <summary>
    /// Recursively delete directory with junction point handling
    /// </summary>
    [[nodiscard]] static bool DeleteDirectoryRecursive(
        const std::wstring& dirPath,
        bool deleteJunctions = false);
    
    /// <summary>
    /// Create directory with all parent directories
    /// </summary>
    [[nodiscard]] static bool CreateDirectoryRecursive(
        const std::wstring& dirPath);
    
    // ========================================================================
    // File System Queries
    // ========================================================================
    
    /// <summary>
    /// Check if path is a junction point
    /// </summary>
    [[nodiscard]] static bool IsJunctionPoint(const std::wstring& path);
    
    /// <summary>
    /// Check if path is a symbolic link
    /// </summary>
    [[nodiscard]] static bool IsSymbolicLink(const std::wstring& path);
    
    /// <summary>
    /// Get target path of junction or symbolic link
    /// </summary>
    [[nodiscard]] static std::optional<std::wstring> GetReparsePointTarget(
        const std::wstring& path);
    
    /// <summary>
    /// Get file attributes efficiently
    /// </summary>
    [[nodiscard]] static DWORD GetFileAttributesNative(
        const std::wstring& path);
    
    /// <summary>
    /// Check if file or directory exists (optimized)
    /// </summary>
    [[nodiscard]] static bool PathExists(const std::wstring& path);
    
    // ========================================================================
    // Batch Operations
    // ========================================================================
    
    /// <summary>
    /// Copy multiple files in parallel with progress tracking
    /// </summary>
    [[nodiscard]] static FileCopyResult CopyMultipleFiles(
        const std::vector<std::pair<std::wstring, std::wstring>>& filePairs,
        const FileCopyOptions& options = FileCopyOptions{});
    
    // ========================================================================
    // Utility Functions
    // ========================================================================
    
    /// <summary>
    /// Get last error as formatted string
    /// </summary>
    [[nodiscard]] static std::wstring GetLastErrorString(DWORD errorCode = 0);
    
    /// <summary>
    /// Mark file for deletion on next reboot
    /// </summary>
    [[nodiscard]] static bool MarkForDeletionOnReboot(const std::wstring& path);

private:
    // Internal callback for CopyFileEx
    static DWORD CALLBACK CopyProgressRoutine(
        LARGE_INTEGER TotalFileSize,
        LARGE_INTEGER TotalBytesTransferred,
        LARGE_INTEGER StreamSize,
        LARGE_INTEGER StreamBytesTransferred,
        DWORD dwStreamNumber,
        DWORD dwCallbackReason,
        HANDLE hSourceFile,
        HANDLE hDestinationFile,
        LPVOID lpData);
    
    // Helper to check if operation should be cancelled
    static bool IsCancelled(const std::atomic<bool>* cancelFlag);
};

} // namespace MigrationTool

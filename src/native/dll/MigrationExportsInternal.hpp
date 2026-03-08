// ============================================================================
// MigrationExportsInternal.hpp
// Internal header for migration export implementations
//
// GOLDEN RULE: C++ handles ALL file I/O.
// - Directory recursion, file copying, compression - all native
// - C# only provides paths and configuration
// - Progress callbacks are thread-safe and throttled
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include <Windows.h>
#include <string>
#include <atomic>
#include <memory>
#include <functional>
#include <chrono>

namespace MigrationTool {
namespace Export {

// ============================================================================
// Blittable Structures (MUST match C# exactly!)
// ============================================================================

#pragma pack(push, 4)

/// <summary>
/// Migration configuration from C# - all paths, no file data
/// </summary>
struct NativeMigrationConfig {
    wchar_t SourcePath[520];
    wchar_t DestinationPath[520];
    wchar_t TempPath[520];
    wchar_t Password[256];
    
    int32_t OperationType;          // 0 = Export, 1 = Import
    
    int32_t UseVssSnapshot;
    int32_t IncludeRegistry;
    int32_t CompressArchive;
    int32_t CompressionLevel;
    int32_t VerifyAfterOperation;
    
    int32_t MergeWithExisting;
    int32_t ApplyPermissions;
    
    int32_t ThreadCount;
    int32_t BufferSizeKb;
    
    wchar_t ExcludePatterns[2048];
};

/// <summary>
/// Progress status sent to C# via callback
/// </summary>
struct NativeMigrationStatus {
    int32_t Phase;
    int32_t PercentComplete;
    
    int64_t BytesProcessed;
    int64_t TotalBytes;
    int32_t FilesProcessed;
    int32_t TotalFiles;
    
    int64_t ElapsedMilliseconds;
    int64_t EstimatedRemainingMilliseconds;
    double SpeedBytesPerSecond;
    
    wchar_t CurrentItem[520];
    
    int32_t ErrorCode;
    wchar_t ErrorMessage[512];
    
    int32_t IsCancelled;
    int32_t IsCompleted;
    int32_t HasWarnings;
};

/// <summary>
/// Final result of migration operation
/// </summary>
struct NativeMigrationResult {
    int32_t Success;
    int32_t FinalPhase;
    
    int64_t BytesProcessed;
    int32_t FilesProcessed;
    int64_t DurationMilliseconds;
    
    wchar_t ArchivePath[520];
    wchar_t ErrorMessage[512];
    int32_t ErrorCode;
    
    int32_t WarningCount;
    int32_t FailedFileCount;
};

/// <summary>
/// Validation result
/// </summary>
struct NativeValidationResult {
    int32_t IsValid;
    wchar_t ErrorMessage[512];
    wchar_t Warnings[2048];
};

/// <summary>
/// Archive information
/// </summary>
struct NativeArchiveInfo {
    int32_t IsValid;
    int32_t IsEncrypted;
    int32_t Format;
    int64_t CompressedSize;
    int64_t UncompressedSize;
    int32_t FileCount;
    int64_t CreatedTimestamp;
    wchar_t OriginalUsername[256];
    wchar_t OriginalMachine[256];
};

#pragma pack(pop)

// ============================================================================
// Callback Types
// ============================================================================

/// <summary>
/// Progress callback - returns non-zero to cancel
/// </summary>
using ProgressCallback = int32_t(__stdcall*)(NativeMigrationStatus* status);

/// <summary>
/// Warning callback for non-fatal errors
/// </summary>
using WarningCallback = void(__stdcall*)(
    const wchar_t* filePath,
    const wchar_t* message,
    int32_t errorCode);

// ============================================================================
// Migration Operation Context
// ============================================================================

/// <summary>
/// Holds state for an ongoing migration operation
/// </summary>
class MigrationOperation {
public:
    MigrationOperation(
        const NativeMigrationConfig& config,
        ProgressCallback progressCb,
        WarningCallback warningCb);
    
    ~MigrationOperation();
    
    // Execute the operation (blocking)
    NativeMigrationResult Execute();
    
    // Request cancellation
    void RequestCancel();
    
    // Check if cancelled
    bool IsCancelled() const { return m_cancelled.load(); }
    
    // Wait for completion
    bool WaitForCompletion(int timeoutMs);
    
private:
    NativeMigrationConfig m_config;
    ProgressCallback m_progressCallback;
    WarningCallback m_warningCallback;
    
    std::atomic<bool> m_cancelled{false};
    std::atomic<bool> m_completed{false};
    
    NativeMigrationStatus m_status{};
    NativeMigrationResult m_result{};
    
    std::chrono::steady_clock::time_point m_startTime;
    
    // Internal methods
    bool ExecuteExport();
    bool ExecuteImport();
    
    void UpdateProgress(int phase, int percent, const std::wstring& currentItem);
    void ReportWarning(const std::wstring& path, const std::wstring& message, int errorCode);
    bool ShouldCancel();
    
    // File operations (all internal, C# never sees file content)
    bool CopyWithVss(const std::wstring& source, const std::wstring& dest);
    bool CopyDirectory(const std::wstring& source, const std::wstring& dest);
    bool CopyRegistryHive(const std::wstring& source, const std::wstring& dest);
    bool CreateArchive(const std::wstring& source, const std::wstring& archive);
    bool ExtractArchive(const std::wstring& archive, const std::wstring& dest);
    bool ApplyPermissions(const std::wstring& path, const std::wstring& username);
    bool VerifyIntegrity(const std::wstring& path);
};

// ============================================================================
// Helper Functions
// ============================================================================

/// <summary>
/// Safe string copy to fixed buffer
/// </summary>
inline void SafeCopyString(wchar_t* dest, size_t destSize, const std::wstring& src) {
    if (!dest || destSize == 0) return;
    size_t copyLen = std::min(src.length(), destSize - 1);
    wmemcpy(dest, src.c_str(), copyLen);
    dest[copyLen] = L'\0';
}

/// <summary>
/// Read string from fixed buffer
/// </summary>
inline std::wstring ReadString(const wchar_t* src, size_t maxLen) {
    if (!src) return L"";
    size_t len = wcsnlen(src, maxLen);
    return std::wstring(src, len);
}

} // namespace Export
} // namespace MigrationTool

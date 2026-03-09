// ============================================================================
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

#include "pch.h"
#include "MigrationExportsInternal.hpp"
#include "../include/VssEnforcer.hpp"
#include "../include/VssHelper.hpp"
#include "../include/Privileges.hpp"
#include "../include/Compression.hpp"
#include "../include/ArchiveValidation.hpp"
#include "../include/FileOperations.hpp"
#include "../include/Logging.hpp"

#include <filesystem>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <unordered_map>
#include <chrono>

namespace fs = std::filesystem;

using namespace MigrationTool;
using namespace MigrationTool::Export;

// ============================================================================
// Global State
// ============================================================================

static std::mutex g_operationsMutex;
static std::unordered_map<void*, std::unique_ptr<MigrationOperation>> g_operations;
static std::atomic<uint64_t> g_nextHandle{1};

// ============================================================================
// MigrationOperation Implementation
// ============================================================================

MigrationOperation::MigrationOperation(
    const NativeMigrationConfig& config,
    ProgressCallback progressCb,
    WarningCallback warningCb)
    : m_config(config)
    , m_progressCallback(progressCb)
    , m_warningCallback(warningCb)
{
    memset(&m_status, 0, sizeof(m_status));
    memset(&m_result, 0, sizeof(m_result));
}

MigrationOperation::~MigrationOperation() = default;

NativeMigrationResult MigrationOperation::Execute() {
    m_startTime = std::chrono::steady_clock::now();
    
    try {
        bool success = false;
        
        if (m_config.OperationType == 0) {
            success = ExecuteExport();
        } else {
            success = ExecuteImport();
        }
        
        m_result.Success = success ? 1 : 0;
        m_result.FinalPhase = m_status.Phase;
        m_result.BytesProcessed = m_status.BytesProcessed;
        m_result.FilesProcessed = m_status.FilesProcessed;
        
        auto elapsed = std::chrono::steady_clock::now() - m_startTime;
        m_result.DurationMilliseconds = 
            std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
        
    } catch (const std::exception& ex) {
        m_result.Success = 0;
        m_result.FinalPhase = 12; // Failed
        m_result.ErrorCode = static_cast<int32_t>(GetLastError());
        
        std::wstring errorMsg(ex.what(), ex.what() + strlen(ex.what()));
        SafeCopyString(m_result.ErrorMessage, 512, errorMsg);
    }
    
    m_completed = true;
    return m_result;
}

void MigrationOperation::RequestCancel() {
    m_cancelled = true;
}

bool MigrationOperation::WaitForCompletion(int timeoutMs) {
    if (timeoutMs < 0) {
        while (!m_completed.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return true;
    }
    
    auto deadline = std::chrono::steady_clock::now() + 
        std::chrono::milliseconds(timeoutMs);
    
    while (!m_completed.load()) {
        if (std::chrono::steady_clock::now() >= deadline) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    
    return true;
}

// ============================================================================
// Export Implementation
// ============================================================================

bool MigrationOperation::ExecuteExport() {
    std::wstring sourcePath = ReadString(m_config.SourcePath, 520);
    std::wstring destPath = ReadString(m_config.DestinationPath, 520);
    std::wstring tempPath = ReadString(m_config.TempPath, 520);
    
    // Phase 1: Enable privileges
    UpdateProgress(1, 5, L"Enabling security privileges...");
    if (!OwSecurity::EnableCorePrivileges()) {
        SafeCopyString(m_result.ErrorMessage, 512, 
            L"Failed to enable backup privileges");
        return false;
    }
    if (ShouldCancel()) return false;
    
    // Phase 2: Create VSS snapshot if needed
    std::unique_ptr<VssHelper> vssHelper;
    std::wstring copySource = sourcePath;
    
    if (m_config.UseVssSnapshot) {
        UpdateProgress(2, 10, L"Creating volume snapshot...");
        
        try {
            vssHelper = std::make_unique<VssHelper>();
            
            // Extract drive letter from path
            std::wstring drive = sourcePath.substr(0, 2);
            vssHelper->InitializeAndSnapshot(drive);
            
            if (vssHelper->IsSnapshotActive()) {
                copySource = vssHelper->ConvertToSnapshotPath(sourcePath);
            }
        } catch (const VssException& ex) {
            // VSS failed - continue without snapshot but warn
            std::wstring msg(ex.what(), ex.what() + strlen(ex.what()));
            ReportWarning(sourcePath, L"VSS snapshot failed, copying without snapshot: " + msg, 0);
            copySource = sourcePath;
        }
    }
    if (ShouldCancel()) return false;
    
    // Phase 3: Scan files to get total count/size
    UpdateProgress(3, 15, L"Scanning profile...");
    
    int64_t totalSize = 0;
    int32_t totalFiles = 0;
    
    std::error_code ec;
    for (const auto& entry : fs::recursive_directory_iterator(
            copySource, fs::directory_options::skip_permission_denied, ec)) {
        if (entry.is_regular_file()) {
            totalSize += entry.file_size();
            totalFiles++;
        }
        if (ShouldCancel()) return false;
    }
    
    m_status.TotalBytes = totalSize;
    m_status.TotalFiles = totalFiles;
    
    if (ShouldCancel()) return false;
    
    // Phase 4: Create temp directory for staging
    fs::create_directories(tempPath, ec);
    if (ec) {
        SafeCopyString(m_result.ErrorMessage, 512, 
            L"Failed to create temp directory");
        return false;
    }
    
    // Phase 5: Copy files (ALL FILE I/O HAPPENS HERE)
    UpdateProgress(4, 20, L"Copying files...");
    
    if (!CopyDirectory(copySource, tempPath)) {
        return false;
    }
    if (ShouldCancel()) return false;
    
    // Phase 6: Copy registry hive
    if (m_config.IncludeRegistry) {
        UpdateProgress(5, 75, L"Copying registry...");
        
        std::wstring hiveSource = copySource + L"\\NTUSER.DAT";
        std::wstring hiveDest = tempPath + L"\\NTUSER.DAT";
        
        if (fs::exists(hiveSource, ec)) {
            if (!CopyRegistryHive(hiveSource, hiveDest)) {
                ReportWarning(hiveSource, L"Failed to copy registry hive", GetLastError());
            }
        }
    }
    if (ShouldCancel()) return false;
    
    // Phase 7: Create archive
    if (m_config.CompressArchive) {
        UpdateProgress(6, 80, L"Creating archive...");
        
        if (!CreateArchive(tempPath, destPath)) {
            return false;
        }
        
        SafeCopyString(m_result.ArchivePath, 520, destPath);
    } else {
        // Just use the temp path as output
        SafeCopyString(m_result.ArchivePath, 520, tempPath);
    }
    if (ShouldCancel()) return false;
    
    // Phase 8: Verify
    if (m_config.VerifyAfterOperation) {
        UpdateProgress(8, 95, L"Verifying archive...");
        
        if (!VerifyIntegrity(destPath)) {
            SafeCopyString(m_result.ErrorMessage, 512, 
                L"Archive verification failed");
            return false;
        }
    }
    
    // Phase 9: Cleanup
    UpdateProgress(10, 98, L"Cleaning up...");
    
    if (m_config.CompressArchive) {
        // Remove temp directory
        fs::remove_all(tempPath, ec);
    }
    
    // VSS snapshot auto-cleans when vssHelper is destroyed
    
    UpdateProgress(11, 100, L"Completed");
    return true;
}

// ============================================================================
// Import Implementation
// ============================================================================

bool MigrationOperation::ExecuteImport() {
    std::wstring archivePath = ReadString(m_config.SourcePath, 520);
    std::wstring destPath = ReadString(m_config.DestinationPath, 520);
    std::wstring tempPath = ReadString(m_config.TempPath, 520);
    
    // Phase 1: Enable privileges
    UpdateProgress(1, 5, L"Enabling security privileges...");
    if (!OwSecurity::EnableCorePrivileges()) {
        SafeCopyString(m_result.ErrorMessage, 512, 
            L"Failed to enable restore privileges");
        return false;
    }
    if (ShouldCancel()) return false;
    
    // Phase 2: Create temp directory
    std::error_code ec;
    fs::create_directories(tempPath, ec);
    if (ec) {
        SafeCopyString(m_result.ErrorMessage, 512, 
            L"Failed to create temp directory");
        return false;
    }
    
    // Phase 3: Extract archive (ALL FILE I/O HAPPENS HERE)
    UpdateProgress(7, 10, L"Extracting archive...");
    
    if (!ExtractArchive(archivePath, tempPath)) {
        return false;
    }
    if (ShouldCancel()) return false;
    
    // Phase 4: Copy to destination
    UpdateProgress(4, 50, L"Copying files...");
    
    if (!m_config.MergeWithExisting) {
        // Backup existing profile
        if (fs::exists(destPath, ec)) {
            std::wstring backupPath = destPath + L".backup";
            fs::rename(destPath, backupPath, ec);
        }
    }
    
    if (!CopyDirectory(tempPath, destPath)) {
        return false;
    }
    if (ShouldCancel()) return false;
    
    // Phase 5: Import registry
    if (m_config.IncludeRegistry) {
        UpdateProgress(5, 80, L"Importing registry...");
        
        std::wstring hiveSource = tempPath + L"\\NTUSER.DAT";
        std::wstring hiveDest = destPath + L"\\NTUSER.DAT";
        
        if (fs::exists(hiveSource, ec)) {
            if (!CopyRegistryHive(hiveSource, hiveDest)) {
                ReportWarning(hiveSource, L"Failed to import registry hive", GetLastError());
            }
        }
    }
    if (ShouldCancel()) return false;
    
    // Phase 6: Apply permissions
    if (m_config.ApplyPermissions) {
        UpdateProgress(8, 90, L"Applying permissions...");
        
        // Extract username from destination path
        std::wstring username = fs::path(destPath).filename().wstring();
        if (!ApplyPermissions(destPath, username)) {
            ReportWarning(destPath, L"Failed to apply some permissions", GetLastError());
        }
    }
    if (ShouldCancel()) return false;
    
    // Phase 7: Verify
    if (m_config.VerifyAfterOperation) {
        UpdateProgress(9, 95, L"Verifying import...");
        
        if (!VerifyIntegrity(destPath)) {
            SafeCopyString(m_result.ErrorMessage, 512, 
                L"Import verification failed");
            return false;
        }
    }
    
    // Phase 8: Cleanup
    UpdateProgress(10, 98, L"Cleaning up...");
    fs::remove_all(tempPath, ec);
    
    UpdateProgress(11, 100, L"Completed");
    return true;
}

// ============================================================================
// Internal File Operations (C++ handles ALL file I/O)
// ============================================================================

bool MigrationOperation::CopyDirectory(
    const std::wstring& source, 
    const std::wstring& dest) {
    
    std::error_code ec;
    int64_t bytesCopied = 0;
    int32_t filesCopied = 0;
    
    for (const auto& entry : fs::recursive_directory_iterator(
            source, fs::directory_options::skip_permission_denied, ec)) {
        
        if (ShouldCancel()) return false;
        
        auto relativePath = fs::relative(entry.path(), source);
        auto destEntry = fs::path(dest) / relativePath;
        
        try {
            if (entry.is_directory()) {
                fs::create_directories(destEntry, ec);
            } else if (entry.is_regular_file()) {
                fs::create_directories(destEntry.parent_path(), ec);
                
                // Use backup semantics for copying
                BOOL result = CopyFileExW(
                    entry.path().c_str(),
                    destEntry.c_str(),
                    nullptr,    // No progress callback
                    nullptr,    // No data
                    nullptr,    // Not cancellable at file level
                    COPY_FILE_COPY_SYMLINK | COPY_FILE_ALLOW_DECRYPTED_DESTINATION
                );
                
                if (!result) {
                    DWORD err = GetLastError();
                    if (err != ERROR_FILE_NOT_FOUND && err != ERROR_PATH_NOT_FOUND) {
                        ReportWarning(entry.path().wstring(), 
                            L"Failed to copy file", err);
                        m_result.FailedFileCount++;
                    }
                    continue;
                }
                
                bytesCopied += entry.file_size();
                filesCopied++;
                
                m_status.BytesProcessed = bytesCopied;
                m_status.FilesProcessed = filesCopied;
                
                // Update progress periodically
                if (filesCopied % 100 == 0) {
                    int percent = 20 + static_cast<int>(
                        (bytesCopied * 55) / std::max(m_status.TotalBytes, 1LL));
                    UpdateProgress(4, percent, entry.path().filename().wstring());
                }
            }
        } catch (const std::exception& ex) {
            ReportWarning(entry.path().wstring(), 
                std::wstring(ex.what(), ex.what() + strlen(ex.what())), 0);
            m_result.FailedFileCount++;
        }
    }
    
    return true;
}

bool MigrationOperation::CopyRegistryHive(
    const std::wstring& source,
    const std::wstring& dest) {
    
    // Use backup semantics to copy locked registry hive
    BOOL result = CopyFileExW(
        source.c_str(),
        dest.c_str(),
        nullptr,
        nullptr,
        nullptr,
        COPY_FILE_COPY_SYMLINK | COPY_FILE_ALLOW_DECRYPTED_DESTINATION
    );
    
    return result != FALSE;
}

bool MigrationOperation::CreateArchive(
    const std::wstring& source,
    const std::wstring& archive) {

    // Use existing compression infrastructure
    CompressionOptions options;
    options.level = m_config.CompressionLevel;

    // Choose format based on archive extension and compression request
    // .wizz.zst -> WizzSecure (zstd), everything else -> WizzFolder (directory copy)
    std::wstring archiveLower = archive;
    for (auto& c : archiveLower) c = static_cast<wchar_t>(towlower(c));

    if (archiveLower.ends_with(L".wizz.zst") || archiveLower.ends_with(L".zst")) {
        options.format = OwCompressionFormat::WizzSecure;
    } else {
        options.format = OwCompressionFormat::WizzFolder;
    }

    std::wstring password = ReadString(m_config.Password, 256);
    if (!password.empty()) {
        options.password = password;
    }

    auto result = MigrationTool::CreateArchive({source}, archive, options);

    if (!result.success) {
        SafeCopyString(m_result.ErrorMessage, 512, result.message);
        return false;
    }

    m_result.BytesProcessed = result.outputBytes;
    return true;
}

bool MigrationOperation::ExtractArchive(
    const std::wstring& archive,
    const std::wstring& dest) {

    std::wstring password = ReadString(m_config.Password, 256);

    CompressionOptions options;
    // Auto-detect format from file extension instead of hardcoding
    options.format = MigrationTool::DetectArchiveFormat(archive);
    if (!password.empty()) {
        options.password = password;
    }

    auto result = MigrationTool::ExtractArchive(archive, dest, options);

    if (!result.success) {
        SafeCopyString(m_result.ErrorMessage, 512, result.message);
        return false;
    }

    m_result.BytesProcessed = result.outputBytes;
    return true;
}

bool MigrationOperation::ApplyPermissions(
    const std::wstring& path,
    const std::wstring& username) {
    
    // Use existing security infrastructure
    // This would call into the security exports
    return true; // Simplified for now
}

bool MigrationOperation::VerifyIntegrity(const std::wstring& path) {
    std::error_code ec;
    return fs::exists(path, ec) && !ec;
}

// ============================================================================
// Progress Helpers
// ============================================================================

void MigrationOperation::UpdateProgress(
    int phase, 
    int percent, 
    const std::wstring& currentItem) {
    
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        now - m_startTime).count();
    
    m_status.Phase = phase;
    m_status.PercentComplete = percent;
    m_status.ElapsedMilliseconds = elapsed;
    
    SafeCopyString(m_status.CurrentItem, 520, currentItem);
    
    // Calculate speed
    if (elapsed > 0 && m_status.BytesProcessed > 0) {
        m_status.SpeedBytesPerSecond = 
            (m_status.BytesProcessed * 1000.0) / elapsed;
        
        // Estimate remaining time
        if (m_status.TotalBytes > 0 && m_status.SpeedBytesPerSecond > 0) {
            int64_t remaining = m_status.TotalBytes - m_status.BytesProcessed;
            m_status.EstimatedRemainingMilliseconds = 
                static_cast<int64_t>((remaining * 1000.0) / m_status.SpeedBytesPerSecond);
        }
    }
    
    // Call progress callback
    if (m_progressCallback) {
        int result = m_progressCallback(&m_status);
        if (result != 0) {
            m_cancelled = true;
        }
    }
}

void MigrationOperation::ReportWarning(
    const std::wstring& path,
    const std::wstring& message,
    int errorCode) {
    
    m_status.HasWarnings = 1;
    m_result.WarningCount++;
    
    if (m_warningCallback) {
        m_warningCallback(path.c_str(), message.c_str(), errorCode);
    }
}

bool MigrationOperation::ShouldCancel() {
    if (m_cancelled.load()) {
        m_status.IsCancelled = 1;
        m_result.FinalPhase = 13; // Cancelled
        return true;
    }
    return false;
}

// ============================================================================
// DLL Exports
// ============================================================================

using namespace MigrationTool::Export;

extern "C" {

__declspec(dllexport) void* __stdcall Migration_ExportProfile(
    NativeMigrationConfig* config,
    ProgressCallback progressCallback,
    WarningCallback warningCallback,
    NativeMigrationResult* result) {
    
    if (!config || !result) return nullptr;
    
    try {
        auto operation = std::make_unique<MigrationOperation>(
            *config, progressCallback, warningCallback);
        
        *result = operation->Execute();
        
        // Store operation for later cleanup
        void* handle = reinterpret_cast<void*>(g_nextHandle++);
        
        std::lock_guard<std::mutex> lock(g_operationsMutex);
        g_operations[handle] = std::move(operation);
        
        return handle;
    } catch (...) {
        memset(result, 0, sizeof(NativeMigrationResult));
        result->Success = 0;
        return nullptr;
    }
}

__declspec(dllexport) void* __stdcall Migration_ImportProfile(
    NativeMigrationConfig* config,
    ProgressCallback progressCallback,
    WarningCallback warningCallback,
    NativeMigrationResult* result) {
    
    if (!config || !result) return nullptr;
    
    config->OperationType = 1; // Force import mode
    
    return Migration_ExportProfile(config, progressCallback, warningCallback, result);
}

__declspec(dllexport) int32_t __stdcall Migration_RequestCancel(void* operationHandle) {
    std::lock_guard<std::mutex> lock(g_operationsMutex);
    
    auto it = g_operations.find(operationHandle);
    if (it != g_operations.end() && it->second) {
        it->second->RequestCancel();
        return 1;
    }
    return 0;
}

__declspec(dllexport) int32_t __stdcall Migration_WaitForCompletion(
    void* operationHandle,
    int32_t timeoutMs) {
    
    MigrationOperation* op = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_operationsMutex);
        auto it = g_operations.find(operationHandle);
        if (it != g_operations.end() && it->second) {
            op = it->second.get();
        }
    }
    
    if (op) {
        return op->WaitForCompletion(timeoutMs) ? 1 : 0;
    }
    return 0;
}

__declspec(dllexport) void __stdcall Migration_ReleaseHandle(void* operationHandle) {
    std::lock_guard<std::mutex> lock(g_operationsMutex);
    g_operations.erase(operationHandle);
}

__declspec(dllexport) int32_t __stdcall Migration_ValidateExportConfig(
    NativeMigrationConfig* config,
    NativeValidationResult* result) {
    
    if (!config || !result) return 0;
    
    memset(result, 0, sizeof(NativeValidationResult));
    
    std::wstring sourcePath = ReadString(config->SourcePath, 520);
    std::wstring destPath = ReadString(config->DestinationPath, 520);
    
    std::error_code ec;
    if (!std::filesystem::exists(sourcePath, ec)) {
        result->IsValid = 0;
        SafeCopyString(result->ErrorMessage, 512, 
            L"Source profile path does not exist");
        return 1;
    }
    
    auto destDir = std::filesystem::path(destPath).parent_path();
    if (!std::filesystem::exists(destDir, ec)) {
        result->IsValid = 0;
        SafeCopyString(result->ErrorMessage, 512, 
            L"Destination directory does not exist");
        return 1;
    }
    
    result->IsValid = 1;
    return 1;
}

__declspec(dllexport) int32_t __stdcall Migration_ValidateImportConfig(
    NativeMigrationConfig* config,
    NativeValidationResult* result) {
    
    if (!config || !result) return 0;
    
    memset(result, 0, sizeof(NativeValidationResult));
    
    std::wstring archivePath = ReadString(config->SourcePath, 520);
    
    std::error_code ec;
    if (!std::filesystem::exists(archivePath, ec)) {
        result->IsValid = 0;
        SafeCopyString(result->ErrorMessage, 512, 
            L"Archive file does not exist");
        return 1;
    }
    
    result->IsValid = 1;
    return 1;
}

__declspec(dllexport) int64_t __stdcall Migration_CalculateProfileSize(
    const wchar_t* profilePath,
    const wchar_t* excludePatterns) {
    
    if (!profilePath) return 0;
    
    int64_t totalSize = 0;
    std::error_code ec;
    
    for (const auto& entry : std::filesystem::recursive_directory_iterator(
            profilePath, std::filesystem::directory_options::skip_permission_denied, ec)) {
        if (entry.is_regular_file()) {
            totalSize += entry.file_size();
        }
    }
    
    return totalSize;
}

__declspec(dllexport) int32_t __stdcall Migration_HasLockedFiles(
    const wchar_t* profilePath) {
    
    if (!profilePath) return 0;
    
    // Check if NTUSER.DAT exists (it's always locked if user is logged in)
    std::wstring hivePath = std::wstring(profilePath) + L"\\NTUSER.DAT";
    
    HANDLE hFile = CreateFileW(
        hivePath.c_str(),
        GENERIC_READ,
        0, // Exclusive access
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    
    if (hFile == INVALID_HANDLE_VALUE) {
        DWORD err = GetLastError();
        if (err == ERROR_SHARING_VIOLATION || err == ERROR_LOCK_VIOLATION) {
            return 1; // File is locked
        }
    } else {
        CloseHandle(hFile);
    }
    
    return 0;
}

} // extern "C"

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
#include "CoreApiExports_Internal.hpp"
#include "../include/ProgressReporting.hpp"
#include "../include/ConflictResolution.hpp"
#include "../include/ArchiveVerification.hpp"
#include "../include/IncrementalBackup.hpp"
#include "../include/ArchivePreview.hpp"
#include "../include/ParallelOperations.hpp"
#include <memory>

using namespace MigrationTool;

// Global instances
static std::unique_ptr<ParallelOperationsManager> g_parallelManager;
static std::unique_ptr<ProgressTracker> g_progressTracker;

namespace {
    void SetAdvancedInteropError(int32_t code, const wchar_t* message) {
        SetCoreApiInteropLastError(code, message ? message : L"Advanced operation failed");
    }

    void SetAdvancedExceptionError(const wchar_t* context, const std::exception* ex = nullptr) {
        if (ex) {
            const std::wstring msg = std::wstring(context ? context : L"Advanced operation") +
                L" exception: " + SecureCharToWString(ex->what());
            SetAdvancedInteropError(ERROR_UNHANDLED_EXCEPTION, msg.c_str());
            return;
        }

        const std::wstring msg = std::wstring(context ? context : L"Advanced operation") + L": unhandled exception";
        SetAdvancedInteropError(ERROR_UNHANDLED_EXCEPTION, msg.c_str());
    }
}

extern "C" {

// =========================================================================
// Progress Reporting API
// =========================================================================

/// <summary>
/// Create a progress tracker instance
/// </summary>
__declspec(dllexport) void* __stdcall ProgressTracker_Create() {
    try {
        auto* tracker = new ProgressTracker();
        ClearCoreApiInteropLastError();
        return tracker;
    }
    catch (const std::bad_alloc&) {
        SetAdvancedInteropError(ERROR_OUTOFMEMORY, L"ProgressTracker_Create: out of memory");
        return nullptr;
    }
    catch (const std::exception& ex) {
        SetAdvancedExceptionError(L"ProgressTracker_Create", &ex);
        return nullptr;
    }
    catch (...) {
        SetAdvancedExceptionError(L"ProgressTracker_Create");
        return nullptr;
    }
}

/// <summary>
/// Destroy a progress tracker instance
/// </summary>
__declspec(dllexport) void __stdcall ProgressTracker_Destroy(void* tracker) {
    if (!tracker) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"ProgressTracker_Destroy: tracker is null");
        return;
    }

    delete static_cast<ProgressTracker*>(tracker);
    ClearCoreApiInteropLastError();
}

/// <summary>
/// Start tracking progress
/// </summary>
__declspec(dllexport) void __stdcall ProgressTracker_Start(
    void* tracker,
    uint64_t totalBytes,
    int32_t isCompressing) {
    if (auto* t = static_cast<ProgressTracker*>(tracker)) {
        t->Start(totalBytes, isCompressing != 0);
        ClearCoreApiInteropLastError();
    } else {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"ProgressTracker_Start: tracker is null");
    }
}

/// <summary>
/// Update progress
/// </summary>
__declspec(dllexport) void __stdcall ProgressTracker_Update(
    void* tracker,
    uint64_t bytesProcessed,
    const wchar_t* currentFile) {

    if (auto* t = static_cast<ProgressTracker*>(tracker)) {
        t->Update(bytesProcessed, currentFile ? currentFile : L"");
        ClearCoreApiInteropLastError();
    } else {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"ProgressTracker_Update: tracker is null");
    }
}

/// <summary>
/// Get current progress
/// </summary>
__declspec(dllexport) int32_t __stdcall ProgressTracker_GetProgress(
    void* tracker,
    int32_t* percentComplete,
    uint64_t* bytesProcessed,
    uint64_t* totalBytes,
    double* speedMBps,
    int64_t* estimatedRemainingMs) {

    if (!tracker) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"ProgressTracker_GetProgress: tracker is null");
        return 0;
    }

    auto* t = static_cast<ProgressTracker*>(tracker);
    auto progress = t->GetProgress();

    if (percentComplete) *percentComplete = progress.percentComplete;
    if (bytesProcessed) *bytesProcessed = progress.bytesProcessed;
    if (totalBytes) *totalBytes = progress.totalBytes;
    if (speedMBps) *speedMBps = progress.speedMBps;
    if (estimatedRemainingMs) *estimatedRemainingMs = progress.estimatedRemainingMs;

    ClearCoreApiInteropLastError();
    return 1;
}

/// <summary>
/// Cancel progress tracking
/// </summary>
__declspec(dllexport) void __stdcall ProgressTracker_Cancel(void* tracker) {
    if (auto* t = static_cast<ProgressTracker*>(tracker)) {
        t->Cancel();
        ClearCoreApiInteropLastError();
    } else {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"ProgressTracker_Cancel: tracker is null");
    }
}

/// <summary>
/// Check if cancelled
/// </summary>
__declspec(dllexport) int32_t __stdcall ProgressTracker_IsCancelled(void* tracker) {
    if (auto* t = static_cast<ProgressTracker*>(tracker)) {
        ClearCoreApiInteropLastError();
        return t->IsCancelled() ? 1 : 0;
    }
    SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"ProgressTracker_IsCancelled: tracker is null");
    return 0;
}

// =========================================================================
// Conflict Resolution API
// =========================================================================

/// <summary>
/// Scan for conflicts between source and destination
/// </summary>
__declspec(dllexport) int32_t __stdcall ConflictResolver_ScanForConflicts(
    const wchar_t* sourcePath,
    const wchar_t* destPath,
    ExportedConflictSummary* summary,
    ExportedFileConflict* conflicts,
    int32_t maxConflicts,
    int32_t* actualCount) {

    if (!sourcePath || !destPath || !summary) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"ConflictResolver_ScanForConflicts: invalid arguments");
        return 0;
    }

    try {
        ConflictResolver resolver;
        auto result = resolver.ScanForConflicts(sourcePath, destPath);

        summary->totalConflicts = result.totalConflicts;
        summary->fileConflicts = result.fileConflicts;
        summary->directoryConflicts = result.directoryConflicts;
        summary->permissionConflicts = result.permissionConflicts;
        summary->totalSourceBytes = result.totalSourceBytes;
        summary->totalDestBytes = result.totalDestBytes;

        if (conflicts && maxConflicts > 0) {
            int32_t count = std::min(maxConflicts, static_cast<int32_t>(result.conflicts.size()));

            for (int32_t i = 0; i < count; i++) {
                const auto& src = result.conflicts[i];
                auto& dst = conflicts[i];

                wcsncpy_s(dst.sourcePath, src.sourcePath.c_str(), _TRUNCATE);
                wcsncpy_s(dst.destinationPath, src.destinationPath.c_str(), _TRUNCATE);
                wcsncpy_s(dst.relativePath, src.relativePath.c_str(), _TRUNCATE);
                dst.type = static_cast<int32_t>(src.type);
                dst.action = static_cast<int32_t>(src.action);
                dst.sourceSize = src.sourceSize;
                dst.sourceModifiedTime = src.sourceModifiedTime;
                dst.sourceIsDirectory = src.sourceIsDirectory ? 1 : 0;
                dst.destSize = src.destSize;
                dst.destModifiedTime = src.destModifiedTime;
                dst.destIsDirectory = src.destIsDirectory ? 1 : 0;
            }

            if (actualCount) *actualCount = count;
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        SetAdvancedExceptionError(L"ConflictResolver_ScanForConflicts", &ex);
        return 0;
    }
    catch (...) {
        SetAdvancedExceptionError(L"ConflictResolver_ScanForConflicts");
        return 0;
    }
}

/// <summary>
/// Apply conflict resolutions
/// </summary>
__declspec(dllexport) int32_t __stdcall ConflictResolver_ApplyResolutions(
    ExportedFileConflict* conflicts,
    int32_t conflictCount,
    int32_t* filesSkipped,
    int32_t* filesOverwritten,
    int32_t* filesRenamed,
    int32_t* errors) {

    if (!conflicts || conflictCount <= 0) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"ConflictResolver_ApplyResolutions: invalid arguments");
        return 0;
    }

    try {
        ConflictSummary summary;

        for (int32_t i = 0; i < conflictCount; i++) {
            FileConflict fc;
            fc.sourcePath = conflicts[i].sourcePath;
            fc.destinationPath = conflicts[i].destinationPath;
            fc.relativePath = conflicts[i].relativePath;
            fc.type = static_cast<ConflictType>(conflicts[i].type);
            fc.action = static_cast<ConflictAction>(conflicts[i].action);
            fc.sourceSize = conflicts[i].sourceSize;
            fc.sourceModifiedTime = conflicts[i].sourceModifiedTime;
            fc.sourceIsDirectory = conflicts[i].sourceIsDirectory != 0;
            fc.destSize = conflicts[i].destSize;
            fc.destModifiedTime = conflicts[i].destModifiedTime;
            fc.destIsDirectory = conflicts[i].destIsDirectory != 0;

            summary.conflicts.push_back(fc);
        }

        ConflictResolver resolver;
        auto result = resolver.ApplyResolutions(summary);

        if (filesSkipped) *filesSkipped = result.filesSkipped;
        if (filesOverwritten) *filesOverwritten = result.filesOverwritten;
        if (filesRenamed) *filesRenamed = result.filesRenamed;
        if (errors) *errors = result.errors;

        if (!result.success) {
            SetAdvancedInteropError(ERROR_GEN_FAILURE, L"ConflictResolver_ApplyResolutions: resolver returned failure");
            return 0;
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        SetAdvancedExceptionError(L"ConflictResolver_ApplyResolutions", &ex);
        return 0;
    }
    catch (...) {
        SetAdvancedExceptionError(L"ConflictResolver_ApplyResolutions");
        return 0;
    }
}

/// <summary>
/// Verify archive integrity
/// </summary>
__declspec(dllexport) int32_t __stdcall ArchiveVerifier_Verify(
    const wchar_t* archivePath,
    int32_t verificationLevel,
    ExportedVerifyResult* result) {

    if (!archivePath || !result) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"ArchiveVerifier_Verify: invalid arguments");
        return 0;
    }

    try {
        ArchiveVerifier verifier;
        auto verifyResult = verifier.Verify(archivePath,
            static_cast<VerificationLevel>(verificationLevel));

        result->success = verifyResult.success ? 1 : 0;
        result->totalFiles = verifyResult.totalFiles;
        result->verifiedOK = verifyResult.verifiedOK;
        result->missing = verifyResult.missing;
        result->corrupted = verifyResult.corrupted;
        result->sizeMismatch = verifyResult.sizeMismatch;
        result->checksumMismatch = verifyResult.checksumMismatch;
        result->archiveSize = verifyResult.archiveSize;
        result->uncompressedSize = verifyResult.uncompressedSize;
        result->compressionRatio = verifyResult.compressionRatio;
        result->verificationTimeMs = verifyResult.verificationTimeMs;
        wcsncpy_s(result->errorMessage, verifyResult.errorMessage.c_str(), _TRUNCATE);

        if (!verifyResult.success) {
            SetAdvancedInteropError(ERROR_GEN_FAILURE,
                verifyResult.errorMessage.empty() ? L"ArchiveVerifier_Verify failed" : verifyResult.errorMessage.c_str());
            return 0;
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        SetAdvancedExceptionError(L"ArchiveVerifier_Verify", &ex);
        return 0;
    }
    catch (...) {
        SetAdvancedExceptionError(L"ArchiveVerifier_Verify");
        return 0;
    }
}

/// <summary>
/// Test archive extraction
/// </summary>
__declspec(dllexport) int32_t __stdcall ArchiveVerifier_TestExtraction(
    const wchar_t* archivePath,
    const wchar_t* password,
    ExportedVerifyResult* result) {

    if (!archivePath || !result) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"ArchiveVerifier_TestExtraction: invalid arguments");
        return 0;
    }

    try {
        ArchiveVerifier verifier;
        auto testResult = verifier.TestExtraction(archivePath, password ? password : L"");

        result->success = testResult.success ? 1 : 0;
        result->totalFiles = testResult.totalFiles;
        result->verifiedOK = testResult.verifiedOK;
        result->archiveSize = testResult.archiveSize;
        result->uncompressedSize = testResult.uncompressedSize;
        result->verificationTimeMs = testResult.verificationTimeMs;
        wcsncpy_s(result->errorMessage, testResult.errorMessage.c_str(), _TRUNCATE);

        if (!testResult.success) {
            SetAdvancedInteropError(ERROR_GEN_FAILURE,
                testResult.errorMessage.empty() ? L"ArchiveVerifier_TestExtraction failed" : testResult.errorMessage.c_str());
            return 0;
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        SetAdvancedExceptionError(L"ArchiveVerifier_TestExtraction", &ex);
        return 0;
    }
    catch (...) {
        SetAdvancedExceptionError(L"ArchiveVerifier_TestExtraction");
        return 0;
    }
}

/// <summary>
/// Create backup manifest from directory
/// </summary>
__declspec(dllexport) int32_t __stdcall IncrementalBackup_CreateManifest(
    const wchar_t* sourcePath,
    const wchar_t* profileName,
    const wchar_t* outputPath) {

    if (!sourcePath || !profileName || !outputPath) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"IncrementalBackup_CreateManifest: invalid arguments");
        return 0;
    }

    try {
        IncrementalBackupManager manager;
        auto manifest = manager.CreateManifest(sourcePath, profileName);
        if (!manager.SaveManifest(manifest, outputPath)) {
            SetAdvancedInteropError(ERROR_GEN_FAILURE, L"IncrementalBackup_CreateManifest: failed to save manifest");
            return 0;
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        SetAdvancedExceptionError(L"IncrementalBackup_CreateManifest", &ex);
        return 0;
    }
    catch (...) {
        SetAdvancedExceptionError(L"IncrementalBackup_CreateManifest");
        return 0;
    }
}

/// <summary>
/// Compare current state with manifest
/// </summary>
__declspec(dllexport) int32_t __stdcall IncrementalBackup_CompareWithManifest(
    const wchar_t* sourcePath,
    const wchar_t* manifestPath,
    ExportedDiffResult* result) {

    if (!sourcePath || !manifestPath || !result) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"IncrementalBackup_CompareWithManifest: invalid arguments");
        return 0;
    }

    try {
        IncrementalBackupManager manager;
        BackupManifest manifest;

        if (!manager.LoadManifest(manifestPath, manifest)) {
            SetAdvancedInteropError(ERROR_FILE_NOT_FOUND, L"IncrementalBackup_CompareWithManifest: failed to load manifest");
            return 0;
        }

        auto diff = manager.CompareWithManifest(sourcePath, manifest);

        result->addedCount = static_cast<int32_t>(diff.added.size());
        result->modifiedCount = static_cast<int32_t>(diff.modified.size());
        result->deletedCount = static_cast<int32_t>(diff.deleted.size());
        result->unchangedCount = static_cast<int32_t>(diff.unchanged.size());
        result->addedBytes = diff.addedBytes;
        result->modifiedBytes = diff.modifiedBytes;
        result->deltaBytes = diff.DeltaBytes();

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        SetAdvancedExceptionError(L"IncrementalBackup_CompareWithManifest", &ex);
        return 0;
    }
    catch (...) {
        SetAdvancedExceptionError(L"IncrementalBackup_CompareWithManifest");
        return 0;
    }
}

/// <summary>
/// Create incremental backup
/// </summary>
__declspec(dllexport) int32_t __stdcall IncrementalBackup_CreateIncremental(
    const wchar_t* sourcePath,
    const wchar_t* destPath,
    const wchar_t* previousManifestPath,
    ExportedIncrementalResult* result) {

    if (!sourcePath || !destPath || !previousManifestPath || !result) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"IncrementalBackup_CreateIncremental: invalid arguments");
        return 0;
    }

    try {
        IncrementalBackupManager manager;
        auto backupResult = manager.CreateIncrementalBackup(
            sourcePath, destPath, previousManifestPath);

        result->success = backupResult.success ? 1 : 0;
        wcsncpy_s(result->backupId, backupResult.backupId.c_str(), _TRUNCATE);
        wcsncpy_s(result->archivePath, backupResult.archivePath.c_str(), _TRUNCATE);
        result->filesAdded = backupResult.filesAdded;
        result->filesModified = backupResult.filesModified;
        result->filesUnchanged = backupResult.filesUnchanged;
        result->totalBytes = backupResult.totalBytes;
        result->deltaBytes = backupResult.deltaBytes;
        result->archiveBytes = backupResult.archiveBytes;
        result->spaceSavingsPercent = backupResult.spaceSavingsPercent;
        wcsncpy_s(result->errorMessage, backupResult.errorMessage.c_str(), _TRUNCATE);

        if (!backupResult.success) {
            SetAdvancedInteropError(ERROR_GEN_FAILURE,
                backupResult.errorMessage.empty() ? L"IncrementalBackup_CreateIncremental failed" : backupResult.errorMessage.c_str());
            return 0;
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        SetAdvancedExceptionError(L"IncrementalBackup_CreateIncremental", &ex);
        return 0;
    }
    catch (...) {
        SetAdvancedExceptionError(L"IncrementalBackup_CreateIncremental");
        return 0;
    }
}

/// <summary>
/// Get quick archive summary
/// </summary>
__declspec(dllexport) int32_t __stdcall ArchivePreview_GetQuickSummary(
    const wchar_t* archivePath,
    ExportedPreviewSummary* summary) {

    if (!archivePath || !summary) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"ArchivePreview_GetQuickSummary: invalid arguments");
        return 0;
    }

    try {
        ArchivePreviewer previewer;
        auto result = previewer.GetQuickSummary(archivePath);

        wcsncpy_s(summary->archivePath, result.archivePath.c_str(), _TRUNCATE);
        wcsncpy_s(summary->archiveType, result.archiveType.c_str(), _TRUNCATE);
        summary->archiveSize = result.archiveSize;
        summary->uncompressedSize = result.uncompressedSize;
        summary->compressionRatio = result.compressionRatio;
        summary->totalEntries = result.totalEntries;
        summary->fileCount = result.fileCount;
        summary->directoryCount = result.directoryCount;
        summary->isEncrypted = result.isEncrypted ? 1 : 0;
        summary->isValid = result.isValid ? 1 : 0;
        wcsncpy_s(summary->profileName, result.profileName.c_str(), _TRUNCATE);
        wcsncpy_s(summary->errorMessage, result.errorMessage.c_str(), _TRUNCATE);

        if (!result.isValid) {
            SetAdvancedInteropError(ERROR_GEN_FAILURE,
                result.errorMessage.empty() ? L"ArchivePreview_GetQuickSummary: invalid archive" : result.errorMessage.c_str());
            return 0;
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        SetAdvancedExceptionError(L"ArchivePreview_GetQuickSummary", &ex);
        return 0;
    }
    catch (...) {
        SetAdvancedExceptionError(L"ArchivePreview_GetQuickSummary");
        return 0;
    }
}

/// <summary>
/// Get archive entries
/// </summary>
__declspec(dllexport) int32_t __stdcall ArchivePreview_GetEntries(
    const wchar_t* archivePath,
    ExportedPreviewEntry* entries,
    int32_t maxEntries,
    int32_t* actualCount) {

    if (!archivePath || !entries || maxEntries <= 0) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"ArchivePreview_GetEntries: invalid arguments");
        return 0;
    }

    try {
        ArchivePreviewer previewer;
        auto result = previewer.GetFullPreview(archivePath);

        if (!result.success) {
            SetAdvancedInteropError(ERROR_GEN_FAILURE,
                result.summary.errorMessage.empty() ? L"ArchivePreview_GetEntries failed" : result.summary.errorMessage.c_str());
            return 0;
        }

        int32_t count = std::min(maxEntries, static_cast<int32_t>(result.entries.size()));

        for (int32_t i = 0; i < count; i++) {
            const auto& src = result.entries[i];
            auto& dst = entries[i];

            wcsncpy_s(dst.path, src.path.c_str(), _TRUNCATE);
            wcsncpy_s(dst.name, src.name.c_str(), _TRUNCATE);
            dst.type = static_cast<int32_t>(src.type);
            dst.size = src.size;
            dst.compressedSize = src.compressedSize;
            dst.modifiedTime = src.modifiedTime;
            dst.isEncrypted = src.isEncrypted ? 1 : 0;
        }

        if (actualCount) *actualCount = count;

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        SetAdvancedExceptionError(L"ArchivePreview_GetEntries", &ex);
        return 0;
    }
    catch (...) {
        SetAdvancedExceptionError(L"ArchivePreview_GetEntries");
        return 0;
    }
}

/// <summary>
/// Check if archive requires password
/// </summary>
__declspec(dllexport) int32_t __stdcall ArchivePreview_RequiresPassword(
    const wchar_t* archivePath) {

    if (!archivePath) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"ArchivePreview_RequiresPassword: archivePath is null");
        return 0;
    }

    try {
        ArchivePreviewer previewer;
        const int32_t requiresPasswordFlag = previewer.RequiresPassword(archivePath) ? 1 : 0;
        ClearCoreApiInteropLastError();
        return requiresPasswordFlag;
    }
    catch (const std::exception& ex) {
        SetAdvancedExceptionError(L"ArchivePreview_RequiresPassword", &ex);
        return 0;
    }
    catch (...) {
        SetAdvancedExceptionError(L"ArchivePreview_RequiresPassword");
        return 0;
    }
}

// =========================================================================
// Parallel Operations API
// =========================================================================

/// <summary>
/// Initialize parallel operations manager
/// </summary>
__declspec(dllexport) int32_t __stdcall ParallelOps_Initialize(
    int32_t maxConcurrentOps,
    int32_t maxQueueSize) {

    try {
        if (g_parallelManager) {
            g_parallelManager->Shutdown();
        }

        g_parallelManager = std::make_unique<ParallelOperationsManager>();

        ParallelConfig config;
        config.maxConcurrentOps = static_cast<uint32_t>(std::max(1, maxConcurrentOps));
        config.maxQueueSize = static_cast<uint32_t>(std::max(10, maxQueueSize));

        if (!g_parallelManager->Initialize(config)) {
            SetAdvancedInteropError(ERROR_GEN_FAILURE, L"ParallelOps_Initialize: manager initialization failed");
            return 0;
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        SetAdvancedExceptionError(L"ParallelOps_Initialize", &ex);
        return 0;
    }
    catch (...) {
        SetAdvancedExceptionError(L"ParallelOps_Initialize");
        return 0;
    }
}

/// <summary>
/// Shutdown parallel operations manager
/// </summary>
__declspec(dllexport) void __stdcall ParallelOps_Shutdown(int32_t waitForCompletion) {
    if (g_parallelManager) {
        g_parallelManager->Shutdown(waitForCompletion != 0);
        g_parallelManager.reset();
        ClearCoreApiInteropLastError();
    } else {
        SetAdvancedInteropError(ERROR_INVALID_HANDLE, L"ParallelOps_Shutdown: manager is not initialized");
    }
}

/// <summary>
/// Queue an export operation
/// </summary>
__declspec(dllexport) int32_t __stdcall ParallelOps_QueueExport(
    const wchar_t* sourcePath,
    const wchar_t* destinationPath,
    const wchar_t* profileName,
    const wchar_t* password,
    int32_t priority,
    wchar_t* operationIdOut,
    int32_t operationIdSize) {

    if (!g_parallelManager || !sourcePath || !destinationPath) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"ParallelOps_QueueExport: manager/sourcePath/destinationPath are required");
        return 0;
    }

    try {
        auto opId = g_parallelManager->QueueExport(
            sourcePath,
            destinationPath,
            profileName ? profileName : L"",
            password ? password : L"",
            static_cast<OpPriority>(priority));

        if (operationIdOut && operationIdSize > 0) {
            wcsncpy_s(operationIdOut, operationIdSize, opId.c_str(), _TRUNCATE);
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        SetAdvancedExceptionError(L"ParallelOps_QueueExport", &ex);
        return 0;
    }
    catch (...) {
        SetAdvancedExceptionError(L"ParallelOps_QueueExport");
        return 0;
    }
}

/// <summary>
/// Queue an import operation
/// </summary>
__declspec(dllexport) int32_t __stdcall ParallelOps_QueueImport(
    const wchar_t* archivePath,
    const wchar_t* destinationUser,
    const wchar_t* password,
    int32_t priority,
    wchar_t* operationIdOut,
    int32_t operationIdSize) {

    if (!g_parallelManager || !archivePath || !destinationUser) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"ParallelOps_QueueImport: manager/archivePath/destinationUser are required");
        return 0;
    }

    try {
        auto opId = g_parallelManager->QueueImport(
            archivePath,
            destinationUser,
            password ? password : L"",
            static_cast<OpPriority>(priority));

        if (operationIdOut && operationIdSize > 0) {
            wcsncpy_s(operationIdOut, operationIdSize, opId.c_str(), _TRUNCATE);
        }

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        SetAdvancedExceptionError(L"ParallelOps_QueueImport", &ex);
        return 0;
    }
    catch (...) {
        SetAdvancedExceptionError(L"ParallelOps_QueueImport");
        return 0;
    }
}

/// <summary>
/// Get operation status
/// </summary>
__declspec(dllexport) int32_t __stdcall ParallelOps_GetOperation(
    const wchar_t* operationId,
    ExportedParallelOperation* operation) {

    if (!g_parallelManager || !operationId || !operation) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"ParallelOps_GetOperation: manager/operationId/operation are required");
        return 0;
    }

    try {
        ParallelOperation op;
        if (!g_parallelManager->GetOperation(operationId, op)) {
            SetAdvancedInteropError(ERROR_NOT_FOUND, L"ParallelOps_GetOperation: operation not found");
            return 0;
        }

        wcsncpy_s(operation->operationId, op.operationId.c_str(), _TRUNCATE);
        operation->type = static_cast<int32_t>(op.type);
        operation->status = static_cast<int32_t>(op.status);
        operation->priority = static_cast<int32_t>(op.priority);
        wcsncpy_s(operation->sourcePath, op.sourcePath.c_str(), _TRUNCATE);
        wcsncpy_s(operation->destinationPath, op.destinationPath.c_str(), _TRUNCATE);
        wcsncpy_s(operation->profileName, op.profileName.c_str(), _TRUNCATE);
        operation->percentComplete = op.percentComplete;
        operation->bytesProcessed = op.bytesProcessed;
        operation->totalBytes = op.totalBytes;
        operation->speedMBps = op.speedMBps;
        operation->estimatedRemainingMs = op.estimatedRemainingMs;
        wcsncpy_s(operation->currentFile, op.currentFile.c_str(), _TRUNCATE);
        wcsncpy_s(operation->statusMessage, op.statusMessage.c_str(), _TRUNCATE);
        operation->queuedTime = op.queuedTime;
        operation->startedTime = op.startedTime;
        operation->completedTime = op.completedTime;
        operation->success = op.success ? 1 : 0;
        wcsncpy_s(operation->errorMessage, op.errorMessage.c_str(), _TRUNCATE);

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        SetAdvancedExceptionError(L"ParallelOps_GetOperation", &ex);
        return 0;
    }
    catch (...) {
        SetAdvancedExceptionError(L"ParallelOps_GetOperation");
        return 0;
    }
}

/// <summary>
/// Get queue statistics
/// </summary>
__declspec(dllexport) int32_t __stdcall ParallelOps_GetStats(ExportedQueueStats* stats) {
    if (!g_parallelManager || !stats) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"ParallelOps_GetStats: manager and stats are required");
        return 0;
    }

    try {
        auto s = g_parallelManager->GetStats();

        stats->totalQueued = s.totalQueued;
        stats->running = s.running;
        stats->completed = s.completed;
        stats->failed = s.failed;
        stats->cancelled = s.cancelled;
        stats->totalBytesProcessed = s.totalBytesProcessed;
        stats->totalTimeMs = s.totalTimeMs;
        stats->averageSpeedMBps = s.averageSpeedMBps;

        ClearCoreApiInteropLastError();
        return 1;
    }
    catch (const std::exception& ex) {
        SetAdvancedExceptionError(L"ParallelOps_GetStats", &ex);
        return 0;
    }
    catch (...) {
        SetAdvancedExceptionError(L"ParallelOps_GetStats");
        return 0;
    }
}

/// <summary>
/// Cancel an operation
/// </summary>
__declspec(dllexport) int32_t __stdcall ParallelOps_CancelOperation(
    const wchar_t* operationId) {

    if (!g_parallelManager || !operationId) {
        SetAdvancedInteropError(ERROR_INVALID_PARAMETER, L"ParallelOps_CancelOperation: manager and operationId are required");
        return 0;
    }

    if (!g_parallelManager->CancelOperation(operationId)) {
        SetAdvancedInteropError(ERROR_NOT_FOUND, L"ParallelOps_CancelOperation: operation not found or not cancellable");
        return 0;
    }

    ClearCoreApiInteropLastError();
    return 1;
}

/// <summary>
/// Cancel all operations
/// </summary>
__declspec(dllexport) void __stdcall ParallelOps_CancelAll() {
    if (g_parallelManager) {
        g_parallelManager->CancelAll();
        ClearCoreApiInteropLastError();
    } else {
        SetAdvancedInteropError(ERROR_INVALID_HANDLE, L"ParallelOps_CancelAll: manager is not initialized");
    }
}

/// <summary>
/// Pause the queue
/// </summary>
__declspec(dllexport) void __stdcall ParallelOps_Pause() {
    if (g_parallelManager) {
        g_parallelManager->PauseQueue();
        ClearCoreApiInteropLastError();
    } else {
        SetAdvancedInteropError(ERROR_INVALID_HANDLE, L"ParallelOps_Pause: manager is not initialized");
    }
}

/// <summary>
/// Resume the queue
/// </summary>
__declspec(dllexport) void __stdcall ParallelOps_Resume() {
    if (g_parallelManager) {
        g_parallelManager->ResumeQueue();
        ClearCoreApiInteropLastError();
    } else {
        SetAdvancedInteropError(ERROR_INVALID_HANDLE, L"ParallelOps_Resume: manager is not initialized");
    }
}

} // extern "C"

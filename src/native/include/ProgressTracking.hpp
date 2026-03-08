// ============================================================================
// ProgressTracking.hpp - Detailed Progress Tracking for Export/Import
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#pragma once

#include <string>
#include <functional>
#include <cstdint>

namespace MigrationTool {

    /// <summary>
    /// Detailed progress information for export/import operations
    /// </summary>
    struct OperationProgress {
        // Overall progress
        int percentComplete;                    // 0-100
        std::wstring currentOperation;          // e.g., "Copying Desktop files..."
        
        // File-level details
        std::wstring currentFile;               // Currently processing file
        uint64_t bytesProcessed;                // Bytes completed so far
        uint64_t totalBytes;                    // Total bytes to process
        uint64_t filesProcessed;                // Files completed
        uint64_t totalFiles;                    // Total files to process
        
        // Speed information
        double speedMBps;                       // Current speed in MB/s
        int estimatedSecondsRemaining;          // -1 if unknown
        
        // Stage information
        std::wstring currentStage;              // e.g., "Analyzing", "Copying", "Compressing"
        int currentStageNumber;                 // 1-based
        int totalStages;                        // Total number of stages
        
        OperationProgress()
            : percentComplete(0)
            , bytesProcessed(0)
            , totalBytes(0)
            , filesProcessed(0)
            , totalFiles(0)
            , speedMBps(0.0)
            , estimatedSecondsRemaining(-1)
            , currentStageNumber(0)
            , totalStages(0)
        {}
    };

    /// <summary>
    /// Progress callback function type for OperationProgress
    /// Returns: true to continue, false to cancel operation
    /// </summary>
    using OperationProgressCallback = std::function<bool(const OperationProgress&)>;

    /// <summary>
    /// Profile merge/conflict information
    /// </summary>
    struct ProfileConflictInfo {
        bool profileExists;                     // Target profile already exists
        std::wstring existingProfilePath;       // Path to existing profile
        uint64_t existingProfileSize;           // Size of existing profile
        int64_t existingProfileLastModified;    // Last modified time
        bool isProfileLoaded;                   // Is profile currently in use
        std::wstring username;                  // Username of existing profile
        
        ProfileConflictInfo()
            : profileExists(false)
            , existingProfileSize(0)
            , existingProfileLastModified(0)
            , isProfileLoaded(false)
        {}
    };

    /// <summary>
    /// Merge options for profile import
    /// </summary>
    enum class ProfileMergeMode {
        Overwrite,          // Replace entire existing profile
        Merge,              // Merge files (keep newer)
        Skip,               // Skip files that exist
        Prompt,             // Ask for each conflict
        Cancel              // Cancel operation
    };

} // namespace MigrationTool

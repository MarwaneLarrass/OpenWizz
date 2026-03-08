// ============================================================================
// CoreAPI_Advanced.hpp - Advanced Core API for C# Interop
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
// ============================================================================

#ifndef COREAPI_ADVANCED_HPP
#define COREAPI_ADVANCED_HPP

#include <cstdint>
#include <cstddef>
#include <cstring>

#if defined(DLL_EXPORTS) || defined(OPENWIZZ_DLL_EXPORTS)
    #define OWAPI __declspec(dllexport)
#else
    #define OWAPI __declspec(dllimport)
#endif

#define OWCALL __stdcall

// ============================================================================
// Interop Structure Definitions (Must match C# exactly!)
// Pack = 4 for consistent alignment across x86/x64
// ============================================================================

#pragma pack(push, 4)

// ---------------------------------------------------------------------------
// Archive Engine Structures
// ---------------------------------------------------------------------------

/// CRC32 checksum result with SIMD optimization info
struct OW_Crc32Result {
    uint32_t checksum;
    int64_t  bytesProcessed;
    int64_t  processingTimeNs;
    int32_t  usedSimd;           // 1 if SIMD was used, 0 otherwise
    wchar_t  algorithm[32];      // "CRC32-HW" or "CRC32-SW"
};

/// Archive verification result
struct OW_ArchiveVerifyResult {
    int32_t  success;
    int32_t  totalFiles;
    int32_t  verifiedOK;
    int32_t  missing;
    int32_t  corrupted;
    int32_t  sizeMismatch;
    int32_t  checksumMismatch;
    uint64_t archiveSize;
    uint64_t uncompressedSize;
    double   compressionRatio;
    int64_t  verificationTimeMs;
    wchar_t  errorMessage[512];
};

/// Incremental backup diff result
struct OW_IncrementalDiff {
    int32_t  addedCount;
    int32_t  modifiedCount;
    int32_t  deletedCount;
    int32_t  unchangedCount;
    uint64_t addedBytes;
    uint64_t modifiedBytes;
    uint64_t deltaBytes;
};

/// Compression options
struct OW_CompressionOptions {
    int32_t  level;              // 0-22 for Zstd, 1-9 for others
    int32_t  threads;            // 0 = auto
    int32_t  algorithm;          // 0=Zstd, 1=LZ4, 2=Deflate
    int32_t  enableDictionary;   // 1 to use dictionary compression
    uint64_t dictionarySize;     // Size in bytes (0 = default)
};

// ---------------------------------------------------------------------------
// Security Engine Structures  
// ---------------------------------------------------------------------------

/// Password hash result (Argon2id)
struct OW_PasswordHashResult {
    int32_t  success;
    uint8_t  hash[64];           // 64-byte hash
    uint8_t  salt[32];           // 32-byte salt  
    int32_t  hashLength;
    int32_t  saltLength;
    int32_t  memoryCostKB;       // Argon2 memory cost
    int32_t  timeCost;           // Argon2 time cost
    int32_t  parallelism;        // Argon2 parallelism
    wchar_t  errorMessage[256];
};

/// Password verification result
struct OW_PasswordVerifyResult {
    int32_t  success;
    int32_t  isValid;            // 1 if password matches, 0 otherwise
    int64_t  verificationTimeNs;
    wchar_t  errorMessage[256];
};

/// Registry repair result (WOW64-aware)
struct OW_RegistryRepairResult {
    int32_t  success;
    int32_t  keysProcessed;
    int32_t  keysRepaired;
    int32_t  keysFailed;
    int32_t  valuesProcessed;
    int32_t  valuesRepaired;
    uint32_t lastWin32Error;
    wchar_t  errorMessage[512];
    wchar_t  detailedLog[2048];
};

/// Deep profile repair result
struct OW_DeepRepairResult {
    int32_t  success;
    int32_t  profilePathResolved;
    int32_t  attributesCleared;
    int32_t  hiveLoaded;
    int32_t  keysProcessed;
    int32_t  keysSucceeded;
    int32_t  hiveUnloaded;
    uint32_t lastWin32Error;
    wchar_t  actualProfilePath[260];
    wchar_t  errorDetails[512];
};

// ---------------------------------------------------------------------------
// Scanner Engine Structures
// ---------------------------------------------------------------------------

/// Directory scan result
struct OW_ScanResult {
    int32_t  success;
    uint64_t totalFiles;
    uint64_t totalDirectories;
    uint64_t totalBytes;
    uint64_t accessibleBytes;
    uint64_t inaccessibleFiles;
    int64_t  scanTimeMs;
    wchar_t  rootPath[260];
    wchar_t  errorMessage[512];
};

/// Profile scan options
struct OW_ScanOptions {
    int32_t  includeHidden;      // Include hidden files
    int32_t  includeSystem;      // Include system files
    int32_t  followSymlinks;     // Follow symbolic links
    int32_t  calculateHashes;    // Calculate file hashes (slower)
    int32_t  maxDepth;           // Max recursion depth (0 = unlimited)
    uint64_t minFileSize;        // Minimum file size filter
    uint64_t maxFileSize;        // Maximum file size filter (0 = no limit)
};

/// VSS snapshot info
struct OW_VssSnapshot {
    int32_t  success;
    wchar_t  snapshotId[64];     // GUID string
    wchar_t  snapshotPath[512];  // Device path
    wchar_t  volumePath[64];     // Original volume
    int64_t  creationTime;       // FILETIME
    wchar_t  errorMessage[256];
};

/// Smart filter node for profile content analysis
struct OW_FilterNode {
    wchar_t  name[256];
    wchar_t  fullPath[512];
    int32_t  isDirectory;
    int32_t  isSelected;
    int32_t  isExcludedByFilter;
    uint64_t size;
    uint64_t childCount;
    int32_t  filterReason;       // 0=none, 1=cache, 2=temp, 3=large, 4=user
};

/// System essentials - Product key
struct OW_ProductKey {
    wchar_t  product[128];
    wchar_t  key[64];
    wchar_t  source[64];         // "Registry", "WMI", "SLIC", etc.
    int32_t  isValid;
};

/// System essentials - Driver info
struct OW_DriverInfo {
    wchar_t  name[256];
    wchar_t  provider[128];
    wchar_t  version[64];
    wchar_t  infPath[260];
    int32_t  isInbox;            // 1 if built-in Windows driver
    int32_t  isThirdParty;
};

#pragma pack(pop)

// ============================================================================
// Progress Callback Type
// ============================================================================

/// Progress callback: (status message, percent 0-100)
typedef void (OWCALL *OW_ProgressCallback)(const wchar_t* status, int32_t percent);

/// File enumeration callback: (path, size, isDirectory) -> return 0 to continue, 1 to skip, -1 to abort
typedef int32_t (OWCALL *OW_FileEnumCallback)(const wchar_t* path, uint64_t size, int32_t isDirectory);

// ============================================================================
// Archive Engine API
// ============================================================================

extern "C" {

/// Calculate CRC32 checksum with hardware acceleration (SSE4.2/ARM CRC)
OWAPI int32_t OWCALL OW_Archive_CalculateCrc32(
    const wchar_t* filePath,
    OW_Crc32Result* result);

/// Calculate CRC32 from memory buffer (SIMD optimized)
OWAPI int32_t OWCALL OW_Archive_CalculateCrc32Buffer(
    const uint8_t* buffer,
    size_t length,
    OW_Crc32Result* result);

/// Verify archive integrity
OWAPI int32_t OWCALL OW_Archive_Verify(
    const wchar_t* archivePath,
    int32_t verificationLevel,   // 0=Quick, 1=Standard, 2=Full, 3=Checksum
    OW_ArchiveVerifyResult* result);

/// Calculate incremental diff between base and current state
OWAPI int32_t OWCALL OW_Archive_CalculateIncrementalDiff(
    const wchar_t* baseArchivePath,
    const wchar_t* currentPath,
    OW_IncrementalDiff* result);

/// Create compressed archive with options
OWAPI int32_t OWCALL OW_Archive_Compress(
    const wchar_t* sourcePath,
    const wchar_t* destArchivePath,
    const wchar_t* password,         // NULL for no encryption
    const OW_CompressionOptions* options,
    OW_ProgressCallback callback);

/// Extract archive with progress
OWAPI int32_t OWCALL OW_Archive_Extract(
    const wchar_t* archivePath,
    const wchar_t* destPath,
    const wchar_t* password,
    OW_ProgressCallback callback);

// ============================================================================
// Security Engine API
// ============================================================================

/// Hash password using Argon2id (recommended for password storage)
/// Memory is securely zeroed after operation
OWAPI int32_t OWCALL OW_Security_HashPassword(
    const wchar_t* password,
    const uint8_t* salt,             // NULL to generate random salt
    int32_t saltLength,
    int32_t memoryCostKB,            // 0 for default (64MB)
    int32_t timeCost,                // 0 for default (3)
    int32_t parallelism,             // 0 for default (4)
    OW_PasswordHashResult* result);

/// Verify password against stored hash
OWAPI int32_t OWCALL OW_Security_VerifyPassword(
    const wchar_t* password,
    const uint8_t* storedHash,
    int32_t hashLength,
    const uint8_t* salt,
    int32_t saltLength,
    OW_PasswordVerifyResult* result);

/// Generate cryptographically secure random password
/// Result is written to buffer and length is returned
OWAPI int32_t OWCALL OW_Security_GenerateSecurePassword(
    wchar_t* buffer,
    int32_t maxLength,
    int32_t desiredLength,           // 8-128
    int32_t includeSpecialChars);    // 1 to include !@#$%^&*

/// Securely zero memory (prevents compiler optimization)
OWAPI void OWCALL OW_Security_SecureZeroMemory(
    void* buffer,
    size_t length);

/// Repair registry ACLs (WOW64-aware, handles 32/64-bit views)
OWAPI int32_t OWCALL OW_Security_RepairRegistryAcls(
    const wchar_t* username,
    int32_t registryView,            // 0=Default, 1=32-bit, 2=64-bit
    OW_RegistryRepairResult* result);

/// Deep repair user profile (hive loading, ACL repair, attribute fix)
OWAPI int32_t OWCALL OW_Security_DeepRepairProfile(
    const wchar_t* username,
    OW_DeepRepairResult* result);

/// Check if running with elevated privileges
OWAPI int32_t OWCALL OW_Security_IsElevated(void);

/// Check if running in WOW64 (32-bit on 64-bit OS)
OWAPI int32_t OWCALL OW_Security_IsWow64(void);

/// Get process architecture string ("x86" or "x64")
OWAPI int32_t OWCALL OW_Security_GetProcessArchitecture(
    wchar_t* buffer,
    int32_t maxLength);

// ============================================================================
// Scanner Engine API
// ============================================================================

/// Fast recursive directory scan (avoids GC pressure)
OWAPI int32_t OWCALL OW_Scanner_ScanDirectory(
    const wchar_t* rootPath,
    const OW_ScanOptions* options,
    OW_ProgressCallback progressCallback,
    OW_ScanResult* result);

/// Scan directory with file enumeration callback
OWAPI int32_t OWCALL OW_Scanner_EnumerateFiles(
    const wchar_t* rootPath,
    const OW_ScanOptions* options,
    OW_FileEnumCallback fileCallback,
    OW_ScanResult* result);

/// Check if profile is in use (hive loaded or user logged in)
OWAPI int32_t OWCALL OW_Scanner_IsProfileInUse(
    const wchar_t* username);

/// Check for locked files in directory
OWAPI int32_t OWCALL OW_Scanner_HasLockedFiles(
    const wchar_t* directoryPath);

/// Get profile size (fast, handles access denied)
OWAPI int32_t OWCALL OW_Scanner_GetProfileSize(
    const wchar_t* profilePath,
    uint64_t* totalSize,
    uint64_t* accessibleSize);

// ============================================================================
// VSS Controller API
// ============================================================================

/// Check if VSS is available on volume
OWAPI int32_t OWCALL OW_Vss_IsAvailable(
    const wchar_t* volumePath);

/// Create VSS snapshot
OWAPI int32_t OWCALL OW_Vss_CreateSnapshot(
    const wchar_t* volumePath,
    OW_VssSnapshot* result);

/// Delete VSS snapshot
OWAPI int32_t OWCALL OW_Vss_DeleteSnapshot(
    const wchar_t* snapshotId);

/// Convert local path to snapshot path
OWAPI int32_t OWCALL OW_Vss_GetSnapshotPath(
    const wchar_t* snapshotId,
    const wchar_t* localPath,
    wchar_t* snapshotPathBuffer,
    int32_t bufferLength);

// ============================================================================
// Smart Filter API (Profile Content Analysis)
// ============================================================================

/// Analyze profile for smart filtering
OWAPI int32_t OWCALL OW_Filter_AnalyzeProfile(
    const wchar_t* profilePath,
    const wchar_t* filterProfile,    // "Minimal", "Standard", "Complete", "NoCache"
    OW_ProgressCallback callback);

/// Get filter node at index (call after AnalyzeProfile)
OWAPI int32_t OWCALL OW_Filter_GetNode(
    int32_t index,
    OW_FilterNode* node);

/// Get total node count
OWAPI int32_t OWCALL OW_Filter_GetNodeCount(void);

/// Apply exclusion to node and children
OWAPI int32_t OWCALL OW_Filter_SetExcluded(
    const wchar_t* path,
    int32_t excluded);

/// Get estimated size after filtering
OWAPI int32_t OWCALL OW_Filter_GetFilteredSize(
    uint64_t* totalSize,
    uint64_t* filteredSize);

// ============================================================================
// System Essentials API
// ============================================================================

/// Extract Windows/Office product keys
OWAPI int32_t OWCALL OW_System_ExtractProductKeys(
    OW_ProductKey* keysBuffer,
    int32_t maxKeys,
    int32_t* foundCount);

/// List installed third-party drivers
OWAPI int32_t OWCALL OW_System_ListDrivers(
    OW_DriverInfo* driversBuffer,
    int32_t maxDrivers,
    int32_t* foundCount,
    int32_t includeInbox);           // 1 to include built-in drivers

/// Export drivers to folder
OWAPI int32_t OWCALL OW_System_ExportDrivers(
    const wchar_t* destinationPath,
    int32_t includeInbox,
    OW_ProgressCallback callback);

} // extern "C"

#endif // COREAPI_ADVANCED_HPP

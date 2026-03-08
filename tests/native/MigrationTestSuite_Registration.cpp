// ============================================================================
// MigrationTestSuite_Registration.cpp - Test Registration
// OpenWizz Profile Migration Tool
//
// Contains RegisterAllTests() which registers all test cases with the suite.
// Separated from the core file for easier navigation.
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/Logging.hpp"

#include <format>

namespace MigrationTool::Tests {

    // Forward declarations for standalone test files (Test_*.cpp)
    // -- VSS --
    TestResult Test_VssAvailability();
    TestResult Test_VssSnapshotCreateAndConvert();
    TestResult Test_VssAtomicRestoreLifecycle();
    TestResult Test_VssHelperRaiiCleanup();

    // -- Compression (Zstd) --
    TestResult Test_Zstd_SingleShotRoundTrip();
    TestResult Test_Zstd_StreamingRoundTrip();
    TestResult Test_Zstd_ContextPoolReuseIsValid();
    TestResult Test_Zstd_EmptyInput();

    // -- Encryption (CryptoEngine) --
    TestResult Test_AesGcm_RoundTrip();
    TestResult Test_CryptoEngine_MemoryRoundTrip();
    TestResult Test_CryptoEngine_WrongPasswordRejected();
    TestResult Test_AesGcm_TamperDetection();
    TestResult Test_SecureBytes_ClearsOnDestruction();

    // -- Advanced Crypto Tests --
    TestResult Test_CryptoEngine_RecoveryKeyRoundTrip();
    TestResult Test_AesGcm_LargePayload();
    TestResult Test_GenerateRandomBytes_Uniqueness();
    TestResult Test_EncryptionHeader_Serialization();
    TestResult Test_AesGcm_EmptyPayload();

    // -- Integrity Deep Validation --
    TestResult Test_Integrity_HiveMountability();
    TestResult Test_Integrity_AppDataACL();
    TestResult Test_Integrity_NoProfileTemp();

    // =========================================================================
    // Test Registration
    // =========================================================================

    void MigrationTestSuite::RegisterAllTests() {
        RegisterTest({
            L"Export_BasicProfile",
            L"Tests basic profile export functionality",
            TestCategory::Integration,
            TestSeverity::Critical,
            [this]() { return Test_Export_BasicProfile(); },
            nullptr, nullptr,
            {L"export", L"basic"},
            true
        });

        RegisterTest({
            L"Export_ManifestGeneration",
            L"Verifies manifest file is correctly generated",
            TestCategory::Integration,
            TestSeverity::Critical,
            [this]() { return Test_Export_ManifestGeneration(); },
            nullptr, nullptr,
            {L"export", L"manifest"},
            true
        });

        RegisterTest({
            L"Export_IntegrityData",
            L"Verifies integrity data is calculated and saved",
            TestCategory::Integration,
            TestSeverity::Major,
            [this]() { return Test_Export_IntegrityData(); },
            nullptr, nullptr,
            {L"export", L"integrity"},
            true
        });

        RegisterTest({
            L"Export_WithCompression",
            L"Tests export with ZIP compression",
            TestCategory::Integration,
            TestSeverity::Major,
            [this]() { return Test_Export_WithCompression(); },
            nullptr, nullptr,
            {L"export", L"compression"},
            true
        });

        RegisterTest({
            L"Import_BasicProfile",
            L"Tests basic profile import functionality",
            TestCategory::Integration,
            TestSeverity::Critical,
            [this]() { return Test_Import_BasicProfile(); },
            nullptr, nullptr,
            {L"import", L"basic"},
            true
        });

        RegisterTest({
            L"Import_NewUser",
            L"Tests creating a new user during import",
            TestCategory::Integration,
            TestSeverity::Critical,
            [this]() { return Test_Import_NewUser(); },
            nullptr, nullptr,
            {L"import", L"user"},
            true
        });

        RegisterTest({
            L"Import_IntegrityVerification",
            L"Verifies imported data matches manifest",
            TestCategory::Integration,
            TestSeverity::Critical,
            [this]() { return Test_Import_IntegrityVerification(); },
            nullptr, nullptr,
            {L"import", L"integrity"},
            true
        });

        RegisterTest({
            L"Import_ACLApplication",
            L"Verifies ACLs are correctly applied to imported files",
            TestCategory::Security,
            TestSeverity::Critical,
            [this]() { return Test_Import_ACLApplication(); },
            nullptr, nullptr,
            {L"import", L"security", L"acl"},
            true
        });

        RegisterTest({
            L"E2E_CompleteRoundTrip",
            L"Full export then import cycle with verification using test users",
            TestCategory::EndToEnd,
            TestSeverity::Critical,
            [this]() { return Test_E2E_CompleteRoundTrip(); },
            nullptr, nullptr,
            {L"e2e", L"roundtrip", L"full"},
            true
        });

        RegisterTest({
            L"Security_SIDRemapping",
            L"Verifies SID is correctly remapped after import",
            TestCategory::Security,
            TestSeverity::Critical,
            [this]() { return Test_Security_SIDRemapping(); },
            nullptr, nullptr,
            {L"security", L"sid"},
            true
        });

        RegisterTest({
            L"Security_OwnershipTransfer",
            L"Verifies file ownership is transferred to new user",
            TestCategory::Security,
            TestSeverity::Critical,
            [this]() { return Test_Security_OwnershipTransfer(); },
            nullptr, nullptr,
            {L"security", L"ownership"},
            true
        });

        RegisterTest({
            L"Perf_ExportThroughput",
            L"Measures export throughput performance",
            TestCategory::Performance,
            TestSeverity::Minor,
            [this]() { return Test_Perf_ExportThroughput(); },
            nullptr, nullptr,
            {L"performance", L"export"},
            true
        });

        RegisterTest({
            L"Perf_ImportThroughput",
            L"Measures import throughput performance",
            TestCategory::Performance,
            TestSeverity::Minor,
            [this]() { return Test_Perf_ImportThroughput(); },
            nullptr, nullptr,
            {L"performance", L"import"},
            true
        });

        RegisterTest({
            L"Perf_NativeBenchmark",
            L"Compares V1 vs V2 native C++ performance",
            TestCategory::Performance,
            TestSeverity::Minor,
            [this]() { return Test_Perf_NativeBenchmark(); },
            nullptr, nullptr,
            {L"performance", L"native", L"benchmark"},
            true
        });

        // Extended Test Suites
        RegisterTest({
            L"Suite_FileSystem",
            L"Comprehensive file system edge case tests",
            TestCategory::Integration,
            TestSeverity::Major,
            [this]() { return Test_Suite_FileSystem(); },
            nullptr, nullptr,
            {L"suite", L"filesystem", L"edge"},
            true
        });

        RegisterTest({
            L"Suite_UserManagement",
            L"User account management tests",
            TestCategory::Security,
            TestSeverity::Major,
            [this]() { return Test_Suite_UserManagement(); },
            nullptr, nullptr,
            {L"suite", L"user", L"management"},
            true
        });

        RegisterTest({
            L"Suite_ManifestLogic",
            L"Manifest serialization and logic tests",
            TestCategory::Integration,
            TestSeverity::Critical,
            [this]() { return Test_Suite_ManifestLogic(); },
            nullptr, nullptr,
            {L"suite", L"manifest", L"serialization"},
            true
        });

        RegisterTest({
            L"Suite_EdgeCases",
            L"Edge cases, security, and error handling tests",
            TestCategory::Security,
            TestSeverity::Critical,
            [this]() { return Test_Suite_EdgeCases(); },
            nullptr, nullptr,
            {L"suite", L"edge", L"security"},
            true
        });

        // GPSVC Root Cause Tests
        RegisterTest({
            L"Suite_GroupPolicyRootCauses",
            L"Root cause analysis tests for GPSVC Access Denied errors",
            TestCategory::Security,
            TestSeverity::Critical,
            [this]() { return Test_Suite_GroupPolicyRootCauses(); },
            nullptr, nullptr,
            {L"suite", L"gpsvc", L"rootcause", L"security"},
            true
        });

        RegisterTest({
            L"GPSVC_AtomicFolderTargeting",
            L"Detects wrong folder targeting (user.MACHINE vs user)",
            TestCategory::Security,
            TestSeverity::Critical,
            [this]() { return Test_GPSVC_AtomicFolderTargeting(); },
            nullptr, nullptr,
            {L"gpsvc", L"rootcause", L"atomic"},
            true
        });

        RegisterTest({
            L"GPSVC_InternalRegistryACLs",
            L"Verifies internal registry key ACLs (Transwiz Gap)",
            TestCategory::Security,
            TestSeverity::Critical,
            [this]() { return Test_GPSVC_InternalRegistryACLs(); },
            nullptr, nullptr,
            {L"gpsvc", L"rootcause", L"registry", L"acl"},
            true
        });

        RegisterTest({
            L"GPSVC_FileAttributeRestoration",
            L"Checks Hidden/System attributes on NTUSER.DAT",
            TestCategory::Security,
            TestSeverity::Major,
            [this]() { return Test_GPSVC_FileAttributeRestoration(); },
            nullptr, nullptr,
            {L"gpsvc", L"rootcause", L"attributes"},
            true
        });

        RegisterTest({
            L"GPSVC_TraversePermissions",
            L"Verifies traverse permissions on parent directories",
            TestCategory::Security,
            TestSeverity::Critical,
            [this]() { return Test_GPSVC_TraversePermissions(); },
            nullptr, nullptr,
            {L"gpsvc", L"rootcause", L"traverse"},
            true
        });

        RegisterTest({
            L"GPSVC_AntivirusSharingViolation",
            L"Detects AV/EDR sharing violation scenarios",
            TestCategory::Security,
            TestSeverity::Major,
            [this]() { return Test_GPSVC_AntivirusSharingViolation(); },
            nullptr, nullptr,
            {L"gpsvc", L"rootcause", L"antivirus"},
            true
        });

        RegisterTest({
            L"GPSVC_RegistryHiveCorruption",
            L"Checks for dirty hive (LOG file sync issues)",
            TestCategory::Security,
            TestSeverity::Critical,
            [this]() { return Test_GPSVC_RegistryHiveCorruption(); },
            nullptr, nullptr,
            {L"gpsvc", L"rootcause", L"hive", L"corruption"},
            true
        });

        RegisterTest({
            L"GPSVC_OwnerPropagation",
            L"Verifies owner propagation to child files",
            TestCategory::Security,
            TestSeverity::Critical,
            [this]() { return Test_GPSVC_OwnerPropagation(); },
            nullptr, nullptr,
            {L"gpsvc", L"rootcause", L"owner", L"propagation"},
            true
        });

        RegisterTest({
            L"GPSVC_SuffixedFolderDetection",
            L"Detects and repairs .COMPUTERNAME suffixed profile folders (e.g., user.MDORLY)",
            TestCategory::Security,
            TestSeverity::Critical,
            [this]() { return Test_GPSVC_SuffixedFolderDetection(); },
            nullptr, nullptr,
            {L"gpsvc", L"rootcause", L"suffix", L"profilelist"},
            true
        });

        // Interop Contract Tests
        RegisterTest({
            L"Interop_StructSize_NativeMigrationConfig",
            L"Validates NativeMigrationConfig struct size matches C# definition",
            TestCategory::Unit,
            TestSeverity::Critical,
            []() { return InteropContract::Test_StructSize_NativeMigrationConfig(); },
            nullptr, nullptr,
            {L"interop", L"contract", L"struct", L"critical"},
            true
        });

        RegisterTest({
            L"Interop_StructSize_NativeMigrationStatus",
            L"Validates NativeMigrationStatus struct size matches C# definition",
            TestCategory::Unit,
            TestSeverity::Critical,
            []() { return InteropContract::Test_StructSize_NativeMigrationStatus(); },
            nullptr, nullptr,
            {L"interop", L"contract", L"struct"},
            true
        });

        RegisterTest({
            L"Interop_StructSize_NativeMigrationResult",
            L"Validates NativeMigrationResult struct size matches C# definition",
            TestCategory::Unit,
            TestSeverity::Critical,
            []() { return InteropContract::Test_StructSize_NativeMigrationResult(); },
            nullptr, nullptr,
            {L"interop", L"contract", L"struct"},
            true
        });

        RegisterTest({
            L"Interop_FieldOffsets_NativeMigrationConfig",
            L"Validates field offsets within NativeMigrationConfig match C# layout",
            TestCategory::Unit,
            TestSeverity::Critical,
            []() { return InteropContract::Test_FieldOffsets_NativeMigrationConfig(); },
            nullptr, nullptr,
            {L"interop", L"contract", L"offset"},
            true
        });

        RegisterTest({
            L"Interop_CallbackPointerSize",
            L"Validates callback function pointers are correct size for platform",
            TestCategory::Unit,
            TestSeverity::Critical,
            []() { return InteropContract::Test_CallbackPointerSize(); },
            nullptr, nullptr,
            {L"interop", L"contract", L"callback"},
            true
        });

        RegisterTest({
            L"Interop_BooleanMarshalSize",
            L"Validates int32_t is used for booleans for correct P/Invoke marshaling",
            TestCategory::Unit,
            TestSeverity::Critical,
            []() { return InteropContract::Test_BooleanMarshalSize(); },
            nullptr, nullptr,
            {L"interop", L"contract", L"marshal"},
            true
        });

        RegisterTest({
            L"Interop_UnicodeCharSize",
            L"Validates wchar_t is 2 bytes for proper Unicode string marshaling",
            TestCategory::Unit,
            TestSeverity::Critical,
            []() { return InteropContract::Test_UnicodeCharSize(); },
            nullptr, nullptr,
            {L"interop", L"contract", L"unicode"},
            true
        });

        RegisterTest({
            L"Interop_StructSize_NativeValidationResult",
            L"Validates NativeValidationResult struct size matches C# definition",
            TestCategory::Unit,
            TestSeverity::Critical,
            []() { return InteropContract::Test_StructSize_NativeValidationResult(); },
            nullptr, nullptr,
            {L"interop", L"contract", L"struct"},
            true
        });

        RegisterTest({
            L"Interop_StructSize_NativeArchiveInfo",
            L"Validates NativeArchiveInfo struct size matches C# definition",
            TestCategory::Unit,
            TestSeverity::Critical,
            []() { return InteropContract::Test_StructSize_NativeArchiveInfo(); },
            nullptr, nullptr,
            {L"interop", L"contract", L"struct", L"archive"},
            true
        });

        // Export Tests (additional)
        RegisterTest({
            L"Export_LargeProfile",
            L"Tests export of large profile data",
            TestCategory::Performance,
            TestSeverity::Minor,
            [this]() { return Test_Export_LargeProfile(); },
            nullptr, nullptr,
            {L"export", L"large", L"performance"},
            true
        });

        RegisterTest({
            L"Export_LockedFiles",
            L"Tests handling of locked files during export",
            TestCategory::Integration,
            TestSeverity::Major,
            [this]() { return Test_Export_LockedFiles(); },
            nullptr, nullptr,
            {L"export", L"locked", L"edge"},
            true
        });

        RegisterTest({
            L"Export_SpecialCharacters",
            L"Tests export of files with special characters in names",
            TestCategory::Integration,
            TestSeverity::Major,
            [this]() { return Test_Export_SpecialCharacters(); },
            nullptr, nullptr,
            {L"export", L"unicode", L"edge"},
            true
        });

        RegisterTest({
            L"Export_AdminProfile",
            L"Tests admin profile detection and export",
            TestCategory::Integration,
            TestSeverity::Major,
            [this]() { return Test_Export_AdminProfile(); },
            nullptr, nullptr,
            {L"export", L"admin"},
            true
        });

        RegisterTest({
            L"Export_WithPassword",
            L"Tests password-protected archive export",
            TestCategory::Integration,
            TestSeverity::Major,
            [this]() { return Test_Export_WithPassword(); },
            nullptr, nullptr,
            {L"export", L"password", L"security"},
            true
        });

        RegisterTest({
            L"Export_WiFiProfiles",
            L"Tests Wi-Fi profile export functionality",
            TestCategory::Integration,
            TestSeverity::Major,
            [this]() { return Test_Export_WiFiProfiles(); },
            nullptr, nullptr,
            {L"export", L"wifi"},
            true
        });

        RegisterTest({
            L"Export_Registry",
            L"Tests registry data export",
            TestCategory::Integration,
            TestSeverity::Major,
            [this]() { return Test_Export_Registry(); },
            nullptr, nullptr,
            {L"export", L"registry"},
            true
        });

        // Import Tests (additional)
        RegisterTest({
            L"Import_ExistingUser",
            L"Tests import into an existing user account",
            TestCategory::Integration,
            TestSeverity::Major,
            [this]() { return Test_Import_ExistingUser(); },
            nullptr, nullptr,
            {L"import", L"existing", L"user"},
            true
        });

        RegisterTest({
            L"Import_AdminRestore",
            L"Tests restoring admin privileges during import",
            TestCategory::Security,
            TestSeverity::Major,
            [this]() { return Test_Import_AdminRestore(); },
            nullptr, nullptr,
            {L"import", L"admin", L"security"},
            true
        });

        RegisterTest({
            L"Import_PasswordProtected",
            L"Tests import from password-protected archive",
            TestCategory::Integration,
            TestSeverity::Major,
            [this]() { return Test_Import_PasswordProtected(); },
            nullptr, nullptr,
            {L"import", L"password"},
            true
        });

        RegisterTest({
            L"Import_WiFiRestore",
            L"Tests Wi-Fi profile restoration",
            TestCategory::Integration,
            TestSeverity::Major,
            [this]() { return Test_Import_WiFiRestore(); },
            nullptr, nullptr,
            {L"import", L"wifi"},
            true
        });

        RegisterTest({
            L"Import_RegistryRestore",
            L"Tests registry data restoration",
            TestCategory::Integration,
            TestSeverity::Major,
            [this]() { return Test_Import_RegistryRestore(); },
            nullptr, nullptr,
            {L"import", L"registry"},
            true
        });

        RegisterTest({
            L"Import_RollbackOnFailure",
            L"Tests rollback behavior when import fails",
            TestCategory::Integration,
            TestSeverity::Critical,
            [this]() { return Test_Import_RollbackOnFailure(); },
            nullptr, nullptr,
            {L"import", L"rollback", L"error"},
            true
        });

        // E2E Tests (additional)
        RegisterTest({
            L"E2E_CrossMachineSimulation",
            L"Simulates cross-machine migration by altering computer name in manifest",
            TestCategory::EndToEnd,
            TestSeverity::Major,
            [this]() { return Test_E2E_CrossMachineSimulation(); },
            nullptr, nullptr,
            {L"e2e", L"cross-machine"},
            true
        });

        RegisterTest({
            L"E2E_IncrementalMigration",
            L"Tests incremental migration with updated files",
            TestCategory::EndToEnd,
            TestSeverity::Minor,
            [this]() { return Test_E2E_IncrementalMigration(); },
            nullptr, nullptr,
            {L"e2e", L"incremental"},
            true
        });

        // Security Tests (additional)
        RegisterTest({
            L"Security_ACLPreservation",
            L"Tests ACL preservation during export/import cycle",
            TestCategory::Security,
            TestSeverity::Critical,
            [this]() { return Test_Security_ACLPreservation(); },
            nullptr, nullptr,
            {L"security", L"acl", L"preservation"},
            true
        });

        RegisterTest({
            L"Security_InheritanceFlags",
            L"Tests ACL inheritance flag handling",
            TestCategory::Security,
            TestSeverity::Major,
            [this]() { return Test_Security_InheritanceFlags(); },
            nullptr, nullptr,
            {L"security", L"acl", L"inheritance"},
            true
        });

        // Performance Tests (additional)
        RegisterTest({
            L"Perf_CompressionRatio",
            L"Measures compression ratio for different file types",
            TestCategory::Performance,
            TestSeverity::Minor,
            [this]() { return Test_Perf_CompressionRatio(); },
            nullptr, nullptr,
            {L"performance", L"compression"},
            true
        });

        RegisterTest({
            L"Perf_LargeFileHandling",
            L"Tests performance with large file operations",
            TestCategory::Performance,
            TestSeverity::Minor,
            [this]() { return Test_Perf_LargeFileHandling(); },
            nullptr, nullptr,
            {L"performance", L"large"},
            true
        });

        // Stress Tests
        RegisterTest({
            L"Stress_ManySmallFiles",
            L"Stress test with many small files",
            TestCategory::Stress,
            TestSeverity::Minor,
            [this]() { return Test_Stress_ManySmallFiles(); },
            nullptr, nullptr,
            {L"stress", L"files"},
            true
        });

        RegisterTest({
            L"Stress_DeepDirectoryTree",
            L"Stress test with deeply nested directories",
            TestCategory::Stress,
            TestSeverity::Minor,
            [this]() { return Test_Stress_DeepDirectoryTree(); },
            nullptr, nullptr,
            {L"stress", L"directory"},
            true
        });

        RegisterTest({
            L"Stress_ConcurrentOperations",
            L"Stress test with concurrent file operations",
            TestCategory::Stress,
            TestSeverity::Minor,
            [this]() { return Test_Stress_ConcurrentOperations(); },
            nullptr, nullptr,
            {L"stress", L"concurrent"},
            true
        });

        // VSS Tests
        RegisterTest({
            L"Vss_Availability",
            L"Checks VSS service availability",
            TestCategory::Unit,
            TestSeverity::Critical,
            []() { return Test_VssAvailability(); },
            nullptr, nullptr,
            {L"vss", L"unit"},
            true
        });

        RegisterTest({
            L"Vss_SnapshotCreateAndConvert",
            L"Creates a VSS snapshot and converts a path through it",
            TestCategory::Integration,
            TestSeverity::Critical,
            []() { return Test_VssSnapshotCreateAndConvert(); },
            nullptr, nullptr,
            {L"vss", L"snapshot"},
            true
        });

        RegisterTest({
            L"Vss_AtomicRestoreLifecycle",
            L"VssEnforcer atomic restore lifecycle (begin / commit / rollback)",
            TestCategory::Integration,
            TestSeverity::Major,
            []() { return Test_VssAtomicRestoreLifecycle(); },
            nullptr, nullptr,
            {L"vss", L"restore"},
            true
        });

        RegisterTest({
            L"Vss_HelperRaiiCleanup",
            L"RAII cleanup of VssHelper snapshots",
            TestCategory::Unit,
            TestSeverity::Major,
            []() { return Test_VssHelperRaiiCleanup(); },
            nullptr, nullptr,
            {L"vss", L"raii"},
            true
        });

        // Zstd Compression Tests
        RegisterTest({
            L"Zstd_SingleShotRoundTrip",
            L"Compress and decompress a buffer in one call",
            TestCategory::Unit,
            TestSeverity::Critical,
            []() { return Test_Zstd_SingleShotRoundTrip(); },
            nullptr, nullptr,
            {L"compression", L"zstd", L"unit"},
            true
        });

        RegisterTest({
            L"Zstd_StreamingRoundTrip",
            L"Streaming compress/decompress in chunks",
            TestCategory::Unit,
            TestSeverity::Critical,
            []() { return Test_Zstd_StreamingRoundTrip(); },
            nullptr, nullptr,
            {L"compression", L"zstd", L"streaming"},
            true
        });

        RegisterTest({
            L"Zstd_ContextPoolReuse",
            L"Acquire/release contexts and verify reuse from pool",
            TestCategory::Unit,
            TestSeverity::Major,
            []() { return Test_Zstd_ContextPoolReuseIsValid(); },
            nullptr, nullptr,
            {L"compression", L"zstd", L"pool"},
            true
        });

        RegisterTest({
            L"Zstd_EmptyInput",
            L"Compress/decompress empty buffer without crash",
            TestCategory::Unit,
            TestSeverity::Minor,
            []() { return Test_Zstd_EmptyInput(); },
            nullptr, nullptr,
            {L"compression", L"zstd", L"edge"},
            true
        });

        // Encryption Tests
        RegisterTest({
            L"AesGcm_RoundTrip",
            L"AES-256-GCM encrypt then decrypt 4 KB",
            TestCategory::Unit,
            TestSeverity::Critical,
            []() { return Test_AesGcm_RoundTrip(); },
            nullptr, nullptr,
            {L"encryption", L"aes", L"unit"},
            true
        });

        RegisterTest({
            L"CryptoEngine_MemoryRoundTrip",
            L"CryptoEngine Encrypt + Decrypt 8 KB in-memory",
            TestCategory::Unit,
            TestSeverity::Critical,
            []() { return Test_CryptoEngine_MemoryRoundTrip(); },
            nullptr, nullptr,
            {L"encryption", L"engine", L"unit"},
            true
        });

        RegisterTest({
            L"CryptoEngine_WrongPasswordRejected",
            L"Wrong password should fail InitializeFromHeader",
            TestCategory::Security,
            TestSeverity::Critical,
            []() { return Test_CryptoEngine_WrongPasswordRejected(); },
            nullptr, nullptr,
            {L"encryption", L"security"},
            true
        });

        RegisterTest({
            L"AesGcm_TamperDetection",
            L"Flipping a ciphertext bit should cause GCM auth failure",
            TestCategory::Security,
            TestSeverity::Critical,
            []() { return Test_AesGcm_TamperDetection(); },
            nullptr, nullptr,
            {L"encryption", L"security", L"tamper"},
            true
        });

        RegisterTest({
            L"SecureBytes_ClearsOnDestruction",
            L"SecureBytes should zero memory when destroyed",
            TestCategory::Security,
            TestSeverity::Major,
            []() { return Test_SecureBytes_ClearsOnDestruction(); },
            nullptr, nullptr,
            {L"encryption", L"security", L"memory"},
            true
        });

        RegisterTest({
            L"CryptoEngine_RecoveryKeyRoundTrip",
            L"Encrypt with password, decrypt with recovery key",
            TestCategory::Security,
            TestSeverity::Critical,
            []() { return Test_CryptoEngine_RecoveryKeyRoundTrip(); },
            nullptr, nullptr,
            {L"encryption", L"recovery", L"security"},
            true
        });

        RegisterTest({
            L"AesGcm_LargePayload",
            L"AES-256-GCM round-trip with 1 MB payload",
            TestCategory::Unit,
            TestSeverity::Major,
            []() { return Test_AesGcm_LargePayload(); },
            nullptr, nullptr,
            {L"encryption", L"aes", L"large"},
            true
        });

        RegisterTest({
            L"GenerateRandomBytes_Uniqueness",
            L"Two calls to GenerateRandomBytes produce different output",
            TestCategory::Security,
            TestSeverity::Critical,
            []() { return Test_GenerateRandomBytes_Uniqueness(); },
            nullptr, nullptr,
            {L"encryption", L"random", L"security"},
            true
        });

        RegisterTest({
            L"EncryptionHeader_Serialization",
            L"EncryptionHeader serialize + deserialize preserves fields",
            TestCategory::Unit,
            TestSeverity::Major,
            []() { return Test_EncryptionHeader_Serialization(); },
            nullptr, nullptr,
            {L"encryption", L"header", L"serialization"},
            true
        });

        RegisterTest({
            L"AesGcm_EmptyPayload",
            L"Encrypting zero-length data should not crash",
            TestCategory::Unit,
            TestSeverity::Minor,
            []() { return Test_AesGcm_EmptyPayload(); },
            nullptr, nullptr,
            {L"encryption", L"edge", L"empty"},
            true
        });

        // Integrity Deep Validation Tests
        RegisterTest({
            L"Suite_Integrity_DeepValidation",
            L"Deep integrity validation: hive mount, ACLs, profile temp check",
            TestCategory::Security,
            TestSeverity::Critical,
            [this]() { return Test_Suite_Integrity_DeepValidation(); },
            nullptr, nullptr,
            {L"suite", L"integrity", L"deep", L"validation"},
            true
        });

        RegisterTest({
            L"Integrity_HiveMountability",
            L"Verifies NTUSER.DAT can be loaded (not corrupted)",
            TestCategory::Security,
            TestSeverity::Critical,
            []() { return Test_Integrity_HiveMountability(); },
            nullptr, nullptr,
            {L"integrity", L"hive", L"mount"},
            true
        });

        RegisterTest({
            L"Integrity_AppDataACL",
            L"Verifies write access to AppData\\Local",
            TestCategory::Security,
            TestSeverity::Critical,
            []() { return Test_Integrity_AppDataACL(); },
            nullptr, nullptr,
            {L"integrity", L"acl", L"appdata"},
            true
        });

        RegisterTest({
            L"Integrity_NoProfileTemp",
            L"Scans for .bak SID keys indicating rejected profile sessions",
            TestCategory::Security,
            TestSeverity::Critical,
            []() { return Test_Integrity_NoProfileTemp(); },
            nullptr, nullptr,
            {L"integrity", L"profiletemp", L"bak"},
            true
        });

        OwLog::Info(std::format(L"Registered {} tests", m_registeredTests.size()), L"TestSuite");
    }

} // namespace MigrationTool::Tests

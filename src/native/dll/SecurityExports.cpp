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
#include "../include/CryptoEngine.hpp"
#include "../include/IntegrityVerifier.hpp"
#include "../include/SanitizationFilter.hpp"
#include "../include/VssEnforcer.hpp"
#include "../include/SidTranslation.hpp"
#include "../include/Compression.hpp"
#include <windows.h>
#include <memory>
#include <cstring>
#include <fstream>
#include <vector>

using namespace MigrationTool;
using namespace MigrationTool::Crypto;
using namespace MigrationTool::Integrity;
using namespace MigrationTool::Privacy;

// ============================================================================
// Exported Structures (must match C# interop)
// ============================================================================

#pragma pack(push, 4)

struct ExportedSecurityOptions {
    int32_t enableEncryption;
    int32_t generateRecoveryKey;
    wchar_t password[256];
    int32_t enableIntegrity;
    int32_t verifyAfterWrite;
    int32_t enableSanitization;
    int32_t excludeTempFiles;
    int32_t excludeBrowserCache;
    int32_t excludeSensitiveData;
};

struct ExportedSecureArchiveResult {
    int32_t success;
    wchar_t message[512];
    uint64_t inputBytes;
    uint64_t outputBytes;
    int32_t encrypted;
    int32_t integrityVerified;
    wchar_t recoveryKey[128];
    wchar_t manifestPath[260];
};

struct ExportedVerificationResult {
    int32_t success;
    uint64_t filesVerified;
    uint64_t filesFailed;
    uint64_t bytesVerified;
    uint64_t reserved;  // for future use
    wchar_t summaryMessage[512];
};

struct ExportedVssSnapshotInfo {
    GUID snapshotId;
    GUID snapshotSetId;
    wchar_t originalVolumeName[260];
    wchar_t snapshotDeviceObject[260];
    int64_t creationTimestamp;
    int32_t providerType;
};

#pragma pack(pop)

// ============================================================================
// Helper Functions
// ============================================================================

namespace {
    void SafeCopyWString(wchar_t* dest, size_t destSize, const std::wstring& src) {
        if (dest && destSize > 0) {
            wcsncpy_s(dest, destSize, src.c_str(), _TRUNCATE);
        }
    }

    void SetSecurityInteropError(int32_t code, const wchar_t* message) {
        SetCoreApiInteropLastError(code, message ? message : L"Security operation failed");
    }

    void SetSecurityExceptionError(const wchar_t* context, const std::exception* ex = nullptr) {
        if (ex) {
            const std::wstring msg = std::wstring(context ? context : L"Security operation") + L" exception: " + SecureCharToWString(ex->what());
            SetSecurityInteropError(ERROR_UNHANDLED_EXCEPTION, msg.c_str());
            return;
        }

        const std::wstring msg = std::wstring(context ? context : L"Security operation") + L": unhandled exception";
        SetSecurityInteropError(ERROR_UNHANDLED_EXCEPTION, msg.c_str());
    }

    void ClearSecurityInteropSuccess() {
        ClearCoreApiInteropLastError();
    }
}

// ============================================================================
// CryptoEngine Exports
// ============================================================================

extern "C" {

__declspec(dllexport) void* __stdcall Crypto_Create() {
    try {
        auto handle = std::make_unique<CryptoEngine>();
        ClearSecurityInteropSuccess();
        return handle.release();
    }
    catch (const std::bad_alloc&) {
        SetSecurityInteropError(ERROR_OUTOFMEMORY, L"Crypto_Create: out of memory");
        return nullptr;
    }
    catch (const std::exception& ex) {
        SetSecurityExceptionError(L"Crypto_Create", &ex);
        return nullptr;
    }
    catch (...) {
        SetSecurityExceptionError(L"Crypto_Create");
        return nullptr;
    }
}

__declspec(dllexport) void __stdcall Crypto_Destroy(void* handle) {
    if (handle) {
        std::unique_ptr<CryptoEngine> engine(static_cast<CryptoEngine*>(handle));
        ClearSecurityInteropSuccess();
    }
}

__declspec(dllexport) int32_t __stdcall Crypto_Initialize(
    void* handle,
    const wchar_t* password,
    int32_t generateRecoveryKey,
    wchar_t* recoveryKeyOut,
    int32_t recoveryKeyBufferSize) {
    
    if (!handle || !password) {
        SetSecurityInteropError(ERROR_INVALID_PARAMETER, L"Crypto_Initialize: handle/password are required");
        return 0;
    }
    
    try {
        auto* crypto = static_cast<CryptoEngine*>(handle);
        std::wstring recoveryKey = crypto->Initialize(password, generateRecoveryKey != 0);
        
        if (recoveryKeyOut && recoveryKeyBufferSize > 0 && !recoveryKey.empty()) {
            SafeCopyWString(recoveryKeyOut, static_cast<size_t>(recoveryKeyBufferSize), recoveryKey);
        }
        
        if (!crypto->IsInitialized()) {
            SetSecurityInteropError(ERROR_GEN_FAILURE, L"Crypto_Initialize: engine not initialized");
            return 0;
        }

        ClearSecurityInteropSuccess();
        return 1;
    }
    catch (const std::exception& ex) {
        SetSecurityExceptionError(L"Crypto_Initialize", &ex);
        return 0;
    }
    catch (...) {
        SetSecurityExceptionError(L"Crypto_Initialize");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall Crypto_EncryptFile(
    void* handle,
    const wchar_t* inputPath,
    const wchar_t* outputPath) {
    
    if (!handle || !inputPath || !outputPath) return 0;
    
    try {
        auto* crypto = static_cast<CryptoEngine*>(handle);
        auto result = crypto->EncryptFile(inputPath, outputPath);
        return result.success ? 1 : 0;
    }
    catch (...) {
        SetSecurityExceptionError(L"Crypto_EncryptFile");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall Crypto_DecryptFile(
    void* handle,
    const wchar_t* inputPath,
    const wchar_t* outputPath) {
    
    if (!handle || !inputPath || !outputPath) return 0;
    
    try {
        auto* crypto = static_cast<CryptoEngine*>(handle);
        auto result = crypto->DecryptFile(inputPath, outputPath);
        return result.success ? 1 : 0;
    }
    catch (...) {
        SetSecurityExceptionError(L"Crypto_DecryptFile");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall Crypto_InitializeWithRecoveryKey(
    void* handle,
    const wchar_t* recoveryKey,
    const wchar_t* headerPath) {
    
    if (!handle || !recoveryKey || !headerPath) return 0;
    
    try {
        auto* crypto = static_cast<CryptoEngine*>(handle);
        
        // Read header from file
        std::ifstream headerFile(headerPath, std::ios::binary | std::ios::ate);
        if (!headerFile.is_open()) return 0;
        
        size_t size = static_cast<size_t>(headerFile.tellg());
        headerFile.seekg(0, std::ios::beg);
        
        std::vector<uint8_t> headerData(size);
        headerFile.read(reinterpret_cast<char*>(headerData.data()), size);
        headerFile.close();
        
        EncryptionHeader header;
        if (!EncryptionHeader::Deserialize(headerData.data(), size, header)) {
            return 0;
        }
        
        return crypto->InitializeFromHeader(header, recoveryKey, true) ? 1 : 0;
    }
    catch (...) {
        SetSecurityExceptionError(L"Crypto_InitializeWithRecoveryKey");
        return 0;
    }
}

// ============================================================================
// IntegrityVerifier Exports
// ============================================================================

__declspec(dllexport) void* __stdcall Integrity_Create() {
    try {
        auto handle = std::make_unique<IntegrityVerifier>();
        return handle.release();
    }
    catch (...) {
        SetSecurityExceptionError(L"Integrity_Create");
        return nullptr;
    }
}

__declspec(dllexport) void __stdcall Integrity_Destroy(void* handle) {
    if (handle) {
        std::unique_ptr<IntegrityVerifier> verifier(static_cast<IntegrityVerifier*>(handle));
    }
}

__declspec(dllexport) int32_t __stdcall Integrity_GenerateManifest(
    void* handle,
    const wchar_t* rootPath,
    const wchar_t* manifestPath) {
    
    if (!handle || !rootPath || !manifestPath) return 0;
    
    try {
        auto* verifier = static_cast<IntegrityVerifier*>(handle);
        IntegrityManifest manifest;
        
        if (!verifier->GenerateManifest(rootPath, manifest, nullptr)) {
            return 0;
        }
        
        return verifier->SaveManifest(manifest, manifestPath) ? 1 : 0;
    }
    catch (...) {
        SetSecurityExceptionError(L"Integrity_GenerateManifest");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall Integrity_VerifyManifest(
    void* handle,
    const wchar_t* rootPath,
    const wchar_t* manifestPath,
    ExportedVerificationResult* result) {
    
    if (!handle || !rootPath || !manifestPath || !result) return 0;
    
    try {
        auto* verifier = static_cast<IntegrityVerifier*>(handle);
        IntegrityManifest manifest;
        
        if (!verifier->LoadManifest(manifestPath, manifest)) {
            result->success = 0;
            SafeCopyWString(result->summaryMessage, 512, L"Failed to load manifest");
            return 0;
        }
        
        auto verifyResult = verifier->VerifyAgainstManifest(rootPath, manifest, nullptr);
        
        result->success = verifyResult.success ? 1 : 0;
        result->filesVerified = verifyResult.filesVerified;
        result->filesFailed = verifyResult.filesFailed;
        result->bytesVerified = verifyResult.bytesVerified;
        result->reserved = 0;
        SafeCopyWString(result->summaryMessage, 512, verifyResult.summaryMessage);
        
        return 1;
    }
    catch (...) {
        result->success = 0;
        SafeCopyWString(result->summaryMessage, 512, L"Exception during verification");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall Integrity_ComputeFileHash(
    void* handle,
    const wchar_t* filePath,
    [[maybe_unused]] int32_t algorithm,
    wchar_t* hashOut,
    int32_t hashBufferSize)
{
    if (!handle || !filePath || !hashOut || hashBufferSize <= 0) {
        return 0;
    }

    try {
        Hash256 hash;
        if (!CalculateFileSha256(filePath, hash)) {
            return 0;
        }

        std::wstring hashStr = HashToHexString(hash);
        if (hashStr.empty()) {
            return 0;
        }

        SafeCopyWString(hashOut, static_cast<size_t>(hashBufferSize), hashStr);
        return 1;
    }
    catch (...) {
        SetSecurityExceptionError(L"Integrity_ComputeFileHash");
        return 0;
    }
}

// ============================================================================
// SanitizationFilter Exports
// ============================================================================

__declspec(dllexport) void* __stdcall Sanitize_Create() {
    try {
        auto handle = std::make_unique<SanitizationFilter>();
        return handle.release();
    }
    catch (...) {
        SetSecurityExceptionError(L"Sanitize_Create");
        return nullptr;
    }
}

__declspec(dllexport) void __stdcall Sanitize_Destroy(void* handle) {
    if (handle) {
        std::unique_ptr<SanitizationFilter> filter(static_cast<SanitizationFilter*>(handle));
    }
}

__declspec(dllexport) void __stdcall Sanitize_EnableCategories(
    void* handle,
    uint32_t categories) {
    
    if (!handle) return;
    
    try {
        auto* filter = static_cast<SanitizationFilter*>(handle);
        filter->EnableCategories(static_cast<FilterCategory>(categories));
    }
    catch (...) {
        SetSecurityExceptionError(L"Sanitize_EnableCategories");
    }
}

__declspec(dllexport) int32_t __stdcall Sanitize_ShouldExclude(
    void* handle,
    const wchar_t* path,
    int32_t isDirectory) {
    
    if (!handle || !path) return 0;
    
    try {
        auto* filter = static_cast<SanitizationFilter*>(handle);
        return filter->ShouldExclude(path, isDirectory != 0) ? 1 : 0;
    }
    catch (...) {
        SetSecurityExceptionError(L"Sanitize_ShouldExclude");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall Sanitize_AddCustomPattern(
    void* handle,
    const wchar_t* pattern) {
    
    if (!handle || !pattern) return 0;
    
    try {
        auto* filter = static_cast<SanitizationFilter*>(handle);
        filter->ExcludePath(pattern);
        return 1;
    }
    catch (...) {
        SetSecurityExceptionError(L"Sanitize_AddCustomPattern");
        return 0;
    }
}

// ============================================================================
// VssEnforcer Exports
// ============================================================================

__declspec(dllexport) void* __stdcall Vss_Create() {
    try {
        auto handle = std::make_unique<VssEnforcer>();
        return handle.release();
    }
    catch (...) {
        SetSecurityExceptionError(L"Vss_Create");
        return nullptr;
    }
}

__declspec(dllexport) void __stdcall Vss_Destroy(void* handle) {
    if (handle) {
        std::unique_ptr<VssEnforcer> enforcer(static_cast<VssEnforcer*>(handle));
    }
}

__declspec(dllexport) int32_t __stdcall Vss_IsAvailable() {
    try {
        return VssEnforcer::IsVssAvailable() ? 1 : 0;
    }
    catch (...) {
        SetSecurityExceptionError(L"Vss_IsAvailable");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall Vss_CreateSnapshot(
    void* handle,
    const wchar_t* volumePath,
    ExportedVssSnapshotInfo* snapshotInfo) {
    
    if (!handle || !volumePath || !snapshotInfo) return 0;
    
    try {
        auto* enforcer = static_cast<VssEnforcer*>(handle);
        VssSnapshotInfo info;
        
        if (!enforcer->CreateSnapshot(volumePath, info)) {
            return 0;
        }
        
        snapshotInfo->snapshotId = info.snapshotId;
        snapshotInfo->snapshotSetId = info.snapshotSetId;
        SafeCopyWString(snapshotInfo->originalVolumeName, 260, info.originalVolumeName);
        SafeCopyWString(snapshotInfo->snapshotDeviceObject, 260, info.snapshotDeviceObject);
        snapshotInfo->creationTimestamp = info.creationTimestamp;
        snapshotInfo->providerType = static_cast<int32_t>(info.providerType);
        
        return 1;
    }
    catch (...) {
        SetSecurityExceptionError(L"Vss_CreateSnapshot");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall Vss_DeleteSnapshot(
    void* handle,
    GUID* snapshotId) {
    
    if (!handle || !snapshotId) return 0;
    
    try {
        auto* enforcer = static_cast<VssEnforcer*>(handle);
        return enforcer->DeleteSnapshot(*snapshotId) ? 1 : 0;
    }
    catch (...) {
        SetSecurityExceptionError(L"Vss_DeleteSnapshot");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall Vss_GetSnapshotPath(
    void* handle,
    const wchar_t* originalPath,
    wchar_t* snapshotPath,
    int32_t bufferSize) {
    
    if (!handle || !originalPath || !snapshotPath || bufferSize <= 0) return 0;
    
    try {
        auto* enforcer = static_cast<VssEnforcer*>(handle);
        std::wstring path = enforcer->GetSnapshotPath(originalPath);
        
        if (path.empty()) return 0;
        
        SafeCopyWString(snapshotPath, static_cast<size_t>(bufferSize), path);
        return 1;
    }
    catch (...) {
        SetSecurityExceptionError(L"Vss_GetSnapshotPath");
        return 0;
    }
}

// ============================================================================
// SidTranslation Exports
// ============================================================================

__declspec(dllexport) int32_t __stdcall Sid_TranslateAcl(
    const wchar_t* path,
    const wchar_t* sourceSid,
    const wchar_t* targetSid) {
    
    if (!path || !sourceSid || !targetSid) return 0;
    
    try {
        // Create a migration context and use SidTranslator instance
        SidMigrationContext context;
        context.sourceSid = SecurityId::FromSidString(sourceSid);
        context.targetSid = SecurityId::FromSidString(targetSid);
        
        SidTranslator translator;
        if (!translator.Initialize(context)) {
            return 0;
        }
        return translator.TranslateFileSecurity(path) ? 1 : 0;
    }
    catch (...) {
        SetSecurityExceptionError(L"Sid_TranslateAcl");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall Sid_GetFileSddl(
    const wchar_t* path,
    wchar_t* sddlOut,
    int32_t bufferSize) {
    
    if (!path || !sddlOut || bufferSize <= 0) return 0;
    
    try {
        std::wstring sddl = SddlPreserver::GetFileSddl(path);
        if (sddl.empty()) return 0;
        
        SafeCopyWString(sddlOut, static_cast<size_t>(bufferSize), sddl);
        return 1;
    }
    catch (...) {
        SetSecurityExceptionError(L"Sid_GetFileSddl");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall Sid_SetFileSddl(
    const wchar_t* path,
    const wchar_t* sddl) {
    
    if (!path || !sddl) return 0;
    
    try {
        return SddlPreserver::SetFileSddl(path, sddl) ? 1 : 0;
    }
    catch (...) {
        SetSecurityExceptionError(L"Sid_SetFileSddl");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall Sid_ExportSddlManifest(
    const wchar_t* rootPath,
    const wchar_t* manifestPath) {
    
    if (!rootPath || !manifestPath) return 0;
    
    try {
        SddlPreserver preserver;
        SddlManifest manifest;
        auto result = preserver.ExportSddl(rootPath, manifest, L"", nullptr);
        if (!result.success) {
            return 0;
        }
        return preserver.SaveManifest(manifest, manifestPath) ? 1 : 0;
    }
    catch (...) {
        SetSecurityExceptionError(L"Sid_ExportSddlManifest");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall Sid_RestoreSddlManifest(
    const wchar_t* rootPath,
    const wchar_t* manifestPath,
    const wchar_t* sourceSid,
    const wchar_t* targetSid) {
    
    if (!rootPath || !manifestPath) return 0;
    
    try {
        SddlPreserver preserver;
        SddlManifest manifest;
        if (!preserver.LoadManifest(manifestPath, manifest)) {
            return 0;
        }
        
        // Create migration context for SID translation
        SidMigrationContext context;
        if (sourceSid && targetSid) {
            context.sourceSid = SecurityId::FromSidString(sourceSid);
            context.targetSid = SecurityId::FromSidString(targetSid);
        }
        
        auto result = preserver.RestoreSddl(rootPath, manifest, context, nullptr);
        return result.success ? 1 : 0;
    }
    catch (...) {
        SetSecurityExceptionError(L"Sid_RestoreSddlManifest");
        return 0;
    }
}

// ============================================================================
// Secure Archive Exports
// ============================================================================

__declspec(dllexport) int32_t __stdcall Archive_CreateSecure(
    const wchar_t* sourcePath,
    const wchar_t* archivePath,
    ExportedSecurityOptions* options,
    ExportedSecureArchiveResult* result) {
    
    if (!sourcePath || !archivePath || !options || !result) return 0;
    
    try {
        // Convert options
        CompressionOptions compOptions;
        compOptions.format = OwCompressionFormat::WizzSecure;
        compOptions.level = 5;
        
        compOptions.security.enableEncryption = options->enableEncryption != 0;
        compOptions.security.generateRecoveryKey = options->generateRecoveryKey != 0;
        compOptions.security.password = options->password;
        compOptions.security.enableIntegrity = options->enableIntegrity != 0;
        compOptions.security.verifyAfterWrite = options->verifyAfterWrite != 0;
        compOptions.security.enableSanitization = options->enableSanitization != 0;
        compOptions.security.excludeTempFiles = options->excludeTempFiles != 0;
        compOptions.security.excludeBrowserCache = options->excludeBrowserCache != 0;
        compOptions.security.excludeSensitiveData = options->excludeSensitiveData != 0;
        
        // Create secure archive
        std::vector<std::wstring> sources = { sourcePath };
        CompressionResult compResult = CreateSecureArchive(sources, archivePath, compOptions);
        
        // Fill result
        result->success = compResult.success ? 1 : 0;
        SafeCopyWString(result->message, 512, compResult.message);
        result->inputBytes = compResult.inputBytes;
        result->outputBytes = compResult.outputBytes;
        result->encrypted = compResult.encrypted ? 1 : 0;
        result->integrityVerified = compResult.integrityVerified ? 1 : 0;
        SafeCopyWString(result->recoveryKey, 128, compResult.recoveryKey);
        SafeCopyWString(result->manifestPath, 260, compResult.manifestPath);
        
        return 1;
    }
    catch (...) {
        SetSecurityExceptionError(L"Archive_CreateSecure");
        result->success = 0;
        SafeCopyWString(result->message, 512, L"Exception during archive creation");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall Archive_ExtractSecure(
    const wchar_t* archivePath,
    const wchar_t* destinationPath,
    const wchar_t* passwordOrRecoveryKey,
    int32_t isRecoveryKey,
    ExportedSecureArchiveResult* result) {
    
    if (!archivePath || !destinationPath || !result) return 0;
    
    try {
        std::wstring key = passwordOrRecoveryKey ? passwordOrRecoveryKey : L"";
        
        CompressionResult compResult = ExtractSecureArchive(
            archivePath, destinationPath, key, isRecoveryKey != 0);
        
        result->success = compResult.success ? 1 : 0;
        SafeCopyWString(result->message, 512, compResult.message);
        result->inputBytes = compResult.inputBytes;
        result->outputBytes = compResult.outputBytes;
        result->encrypted = compResult.encrypted ? 1 : 0;
        result->integrityVerified = compResult.integrityVerified ? 1 : 0;
        
        return 1;
    }
    catch (...) {
        SetSecurityExceptionError(L"Archive_ExtractSecure");
        result->success = 0;
        SafeCopyWString(result->message, 512, L"Exception during archive extraction");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall Archive_VerifyIntegrity(
    const wchar_t* archivePath,
    ExportedSecureArchiveResult* result) {
    
    if (!archivePath || !result) return 0;
    
    try {
        CompressionResult compResult = VerifyArchiveIntegrity(archivePath);
        
        result->success = compResult.success ? 1 : 0;
        SafeCopyWString(result->message, 512, compResult.message);
        result->inputBytes = compResult.inputBytes;
        result->outputBytes = 0;
        result->encrypted = 0;
        result->integrityVerified = compResult.integrityVerified ? 1 : 0;
        SafeCopyWString(result->manifestPath, 260, compResult.manifestPath);
        
        return 1;
    }
    catch (...) {
        SetSecurityExceptionError(L"Archive_VerifyIntegrity");
        result->success = 0;
        SafeCopyWString(result->message, 512, L"Exception during integrity verification");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall Archive_IsEncrypted(const wchar_t* archivePath) {
    if (!archivePath) return 0;
    
    try {
        return IsArchiveEncrypted(archivePath) ? 1 : 0;
    }
    catch (...) {
        SetSecurityExceptionError(L"Archive_IsEncrypted");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall Archive_HasRecoveryKey(const wchar_t* archivePath) {
    if (!archivePath) return 0;
    
    try {
        return HasRecoveryKey(archivePath) ? 1 : 0;
    }
    catch (...) {
        SetSecurityExceptionError(L"Archive_HasRecoveryKey");
        return 0;
    }
}

} // extern "C"

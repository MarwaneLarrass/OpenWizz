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
#include "../include/NetworkDriveExporter.hpp"
#include "../include/P2PTransfer.hpp"
#include "../include/TranswizMigration.hpp"
#include "../include/ProfileManager.hpp"
#include "../include/Logging.hpp"

#include <memory>
#include <mutex>
#include <filesystem>
#include <fstream>
#include <SetupAPI.h>

#pragma comment(lib, "setupapi.lib")

namespace fs = std::filesystem;
using namespace MigrationTool;

// ============================================================================
// Interop structures – MUST MATCH C# exactly (Pack = 4)
// ============================================================================

#pragma pack(push, 4)

struct ExportedNetworkDriveInfo {
    wchar_t driveLetter;
    wchar_t remotePath[520];
    wchar_t providerName[256];
    int32_t isPersistent;
};

struct ExportedNetworkDriveExportResult {
    int32_t success;
    wchar_t message[512];
    int32_t driveCount;
    wchar_t exportFilePath[520];
};

struct ExportedNetworkDriveImportResult {
    int32_t success;
    wchar_t message[512];
    int32_t restoredCount;
    int32_t failedCount;
};

struct ExportedP2PConfig {
    wchar_t bindIP[64];
    uint16_t port;
    wchar_t password[128];
    int32_t useTLS;
    int32_t bufferSize;
    int32_t connectionTimeout;
};

struct ExportedP2PProgress {
    uint64_t bytesSent;
    uint64_t bytesReceived;
    uint64_t bytesTotal;
    int32_t  filesTransferred;
    int32_t  filesTotal;
    double   speedMBps;
    wchar_t  currentFile[520];
    wchar_t  status[256];
    int32_t  percentComplete;
    int32_t  isRunning;
};

struct ExportedP2PResult {
    int32_t  success;
    wchar_t  message[512];
    uint64_t bytesTransferred;
    int32_t  filesTransferred;
    double   elapsedSeconds;
    double   averageSpeedMBps;
};

struct ExportedP2PSessionInfo {
    wchar_t  serverIP[64];
    uint16_t port;
    wchar_t  connectionString[128];
    wchar_t  password[64];
};

struct ExportedTranswizStats {
    uint64_t keysProcessed;
    uint64_t valuesScanned;
    uint64_t valuesReplaced;
    uint64_t binaryValuesScanned;
    uint64_t binaryValuesReplaced;
    uint64_t aclsUpdated;
    uint64_t errors;
};

struct ExportedKnownFolderCheck {
    wchar_t folderName[64];
    wchar_t expectedPath[520];
    wchar_t actualPath[520];
    int32_t isAligned;
};

struct ExportedTranswizArchiveInfo {
    int32_t isValid;
    int32_t format;
    wchar_t sourceUsername[256];
    wchar_t sourceSid[128];
    wchar_t sourceOsVersion[64];
    wchar_t sourceProfilePath[520];
    int64_t compressedSize;
    int64_t uncompressedSize;
    int32_t fileCount;
    int32_t isEncrypted;
    int32_t hasRegistryHive;
    wchar_t validationMessage[512];
};

typedef void(__stdcall* P2PNativeProgressCallback)(ExportedP2PProgress* progress);
using TranswizNativeProgressCallback = void(__stdcall*)(
    int32_t percentComplete, uint64_t keysProcessed, const wchar_t* currentKey);

#pragma pack(pop)

// ============================================================================
// Helpers
// ============================================================================

namespace {

inline void SafeCopy(wchar_t* dest, size_t destCount, const std::wstring& src) {
    wcsncpy_s(dest, destCount, src.c_str(), _TRUNCATE);
}

void FillDriveInfo(ExportedNetworkDriveInfo& out, const NetworkDriveInfo& in) {
    memset(&out, 0, sizeof(out));
    out.driveLetter  = in.driveLetter;
    SafeCopy(out.remotePath,    _countof(out.remotePath),    in.remotePath);
    SafeCopy(out.providerName,  _countof(out.providerName),  in.providerName);
    out.isPersistent = in.isPersistent ? 1 : 0;
}

void FillStats(ExportedTranswizStats& out, const TranswizStats& in) {
    out.keysProcessed        = in.keysProcessed;
    out.valuesScanned        = in.valuesScanned;
    out.valuesReplaced       = in.valuesReplaced;
    out.binaryValuesScanned  = in.binaryValuesScanned;
    out.binaryValuesReplaced = in.binaryValuesReplaced;
    out.aclsUpdated          = in.aclsUpdated;
    out.errors               = in.errors;
}

} // anonymous namespace

// ============================================================================
// Module 1: Network Drive Exports
// ============================================================================

extern "C" {

__declspec(dllexport) int32_t __stdcall NetworkDrive_EnumerateSession(
    ExportedNetworkDriveInfo* buffer,
    int32_t bufferCount)
{
    if (!buffer || bufferCount <= 0) return -1;
    try {
        NetworkDriveExporter exporter;
        auto drives = exporter.EnumerateMappedDrives();
        int32_t count = static_cast<int32_t>(
            (std::min)(drives.size(), static_cast<size_t>(bufferCount)));
        for (int32_t i = 0; i < count; ++i) {
            FillDriveInfo(buffer[i], drives[i]);
        }
        return count;
    }
    catch (const std::exception& ex) {
        OwLog::Error(L"NetworkDrive_EnumerateSession exception", L"DllExport");
        (void)ex;
        return -1;
    }
}

__declspec(dllexport) int32_t __stdcall NetworkDrive_EnumeratePersistent(
    const wchar_t* userSid,
    ExportedNetworkDriveInfo* buffer,
    int32_t bufferCount)
{
    if (!buffer || bufferCount <= 0) return -1;
    try {
        NetworkDriveExporter exporter;
        const std::wstring sid = userSid ? userSid : L"";
        auto drives = exporter.EnumeratePersistentDrives(sid);
        int32_t count = static_cast<int32_t>(
            (std::min)(drives.size(), static_cast<size_t>(bufferCount)));
        for (int32_t i = 0; i < count; ++i) {
            FillDriveInfo(buffer[i], drives[i]);
        }
        return count;
    }
    catch (...) {
        OwLog::Error(L"NetworkDrive_EnumeratePersistent exception", L"DllExport");
        return -1;
    }
}

__declspec(dllexport) int32_t __stdcall NetworkDrive_Export(
    const wchar_t* destinationFolder,
    const wchar_t* userSid,
    int32_t dryRun,
    ExportedNetworkDriveExportResult* result)
{
    if (!destinationFolder || !result) return 0;
    memset(result, 0, sizeof(*result));
    try {
        NetworkDriveExporter exporter;
        NetworkDriveExportOptions opts;
        opts.dryRun = dryRun != 0;
        const std::wstring sid = userSid ? userSid : L"";

        auto native = exporter.ExportDrives(destinationFolder, sid, opts);

        result->success    = native.success ? 1 : 0;
        result->driveCount = native.driveCount;
        SafeCopy(result->message,        _countof(result->message),        native.message);
        SafeCopy(result->exportFilePath, _countof(result->exportFilePath), native.exportFilePath);
        return result->success;
    }
    catch (...) {
        SafeCopy(result->message, _countof(result->message), L"Internal exception during export");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall NetworkDrive_Import(
    const wchar_t* sourceFolder,
    int32_t dryRun,
    int32_t skipExisting,
    ExportedNetworkDriveImportResult* result)
{
    if (!sourceFolder || !result) return 0;
    memset(result, 0, sizeof(*result));
    try {
        NetworkDriveExporter exporter;
        NetworkDriveImportOptions opts;
        opts.dryRun      = dryRun != 0;
        opts.skipExisting = skipExisting != 0;

        auto native = exporter.ImportDrives(sourceFolder, opts);

        result->success       = native.success ? 1 : 0;
        result->restoredCount = static_cast<int32_t>(native.restoredDrives.size());
        result->failedCount   = static_cast<int32_t>(native.failedDrives.size());
        SafeCopy(result->message, _countof(result->message), native.message);
        return result->success;
    }
    catch (...) {
        SafeCopy(result->message, _countof(result->message), L"Internal exception during import");
        return 0;
    }
}

// ============================================================================
// Module 2: P2P Transfer Exports
// ============================================================================

__declspec(dllexport) void* __stdcall P2PServer_Create() {
    try {
        if (!P2PUtils::InitializeWinSock()) return nullptr;
        return new P2PTransferServer();
    }
    catch (...) { return nullptr; }
}

__declspec(dllexport) void __stdcall P2PServer_Destroy(void* server) {
    delete static_cast<P2PTransferServer*>(server);
}

__declspec(dllexport) int32_t __stdcall P2PServer_Start(
    void* server,
    ExportedP2PConfig* config,
    ExportedP2PSessionInfo* sessionInfo)
{
    if (!server || !config || !sessionInfo) return 0;
    memset(sessionInfo, 0, sizeof(*sessionInfo));
    try {
        auto* srv = static_cast<P2PTransferServer*>(server);

        P2PConfig cfg;
        cfg.bindIP            = config->bindIP;
        cfg.port              = config->port;
        cfg.password          = config->password;
        cfg.bufferSize        = config->bufferSize;
        cfg.connectionTimeout = config->connectionTimeout;

        if (!srv->Start(cfg)) return 0;

        SafeCopy(sessionInfo->serverIP,         _countof(sessionInfo->serverIP),         srv->GetServerIP());
        sessionInfo->port = srv->GetPort();
        SafeCopy(sessionInfo->connectionString, _countof(sessionInfo->connectionString), srv->GetConnectionString());
        SafeCopy(sessionInfo->password,         _countof(sessionInfo->password),         cfg.password);
        return 1;
    }
    catch (...) { return 0; }
}

__declspec(dllexport) void __stdcall P2PServer_Stop(void* server) {
    if (server) {
        static_cast<P2PTransferServer*>(server)->Stop();
    }
}

__declspec(dllexport) int32_t __stdcall P2PServer_IsRunning(void* server) {
    if (!server) return 0;
    return static_cast<P2PTransferServer*>(server)->IsRunning() ? 1 : 0;
}

__declspec(dllexport) int32_t __stdcall P2PServer_SendProfile(
    void* server,
    const wchar_t* username,
    const wchar_t* profilePath,
    P2PNativeProgressCallback progressCallback,
    ExportedP2PResult* result)
{
    if (!server || !username || !profilePath || !result) return 0;
    memset(result, 0, sizeof(*result));
    try {
        auto* srv = static_cast<P2PTransferServer*>(server);

        if (progressCallback) {
            srv->SetProgressCallback([progressCallback](const P2PProgress& p) {
                ExportedP2PProgress ep{};
                ep.bytesSent        = p.bytesSent;
                ep.bytesReceived     = p.bytesReceived;
                ep.bytesTotal        = p.bytesTotal;
                ep.filesTransferred  = p.filesTransferred;
                ep.filesTotal        = p.filesTotal;
                ep.speedMBps         = p.speedMBps;
                SafeCopy(ep.currentFile, _countof(ep.currentFile), p.currentFile);
                SafeCopy(ep.status,      _countof(ep.status),      p.status);
                ep.percentComplete   = p.percentComplete;
                ep.isRunning         = p.isRunning ? 1 : 0;
                progressCallback(&ep);
            });
        }

        ExportOptions opts;
        auto native = srv->SendProfile(username, profilePath, opts);

        result->success          = native.success ? 1 : 0;
        result->bytesTransferred = native.bytesTransferred;
        result->filesTransferred = native.filesTransferred;
        result->elapsedSeconds   = native.elapsedSeconds;
        result->averageSpeedMBps = native.averageSpeedMBps;
        SafeCopy(result->message, _countof(result->message), native.message);
        return result->success;
    }
    catch (...) {
        SafeCopy(result->message, _countof(result->message), L"Internal exception during send");
        return 0;
    }
}

__declspec(dllexport) void* __stdcall P2PClient_Create() {
    try {
        if (!P2PUtils::InitializeWinSock()) return nullptr;
        return new P2PTransferClient();
    }
    catch (...) { return nullptr; }
}

__declspec(dllexport) void __stdcall P2PClient_Destroy(void* client) {
    delete static_cast<P2PTransferClient*>(client);
}

__declspec(dllexport) int32_t __stdcall P2PClient_Connect(
    void* client,
    const wchar_t* serverIP,
    uint16_t port,
    const wchar_t* password)
{
    if (!client || !serverIP) return 0;
    try {
        auto* cli = static_cast<P2PTransferClient*>(client);
        return cli->Connect(serverIP, port, password ? password : L"") ? 1 : 0;
    }
    catch (...) { return 0; }
}

__declspec(dllexport) void __stdcall P2PClient_Disconnect(void* client) {
    if (client) {
        static_cast<P2PTransferClient*>(client)->Disconnect();
    }
}

__declspec(dllexport) int32_t __stdcall P2PClient_IsConnected(void* client) {
    if (!client) return 0;
    return static_cast<P2PTransferClient*>(client)->IsConnected() ? 1 : 0;
}

__declspec(dllexport) int32_t __stdcall P2PClient_ReceiveProfile(
    void* client,
    const wchar_t* targetPath,
    P2PNativeProgressCallback progressCallback,
    ExportedP2PResult* result)
{
    if (!client || !targetPath || !result) return 0;
    memset(result, 0, sizeof(*result));
    try {
        auto* cli = static_cast<P2PTransferClient*>(client);

        if (progressCallback) {
            cli->SetProgressCallback([progressCallback](const P2PProgress& p) {
                ExportedP2PProgress ep{};
                ep.bytesSent        = p.bytesSent;
                ep.bytesReceived     = p.bytesReceived;
                ep.bytesTotal        = p.bytesTotal;
                ep.filesTransferred  = p.filesTransferred;
                ep.filesTotal        = p.filesTotal;
                ep.speedMBps         = p.speedMBps;
                SafeCopy(ep.currentFile, _countof(ep.currentFile), p.currentFile);
                SafeCopy(ep.status,      _countof(ep.status),      p.status);
                ep.percentComplete   = p.percentComplete;
                ep.isRunning         = p.isRunning ? 1 : 0;
                progressCallback(&ep);
            });
        }

        auto native = cli->ReceiveProfile(targetPath);

        result->success          = native.success ? 1 : 0;
        result->bytesTransferred = native.bytesTransferred;
        result->filesTransferred = native.filesTransferred;
        result->elapsedSeconds   = native.elapsedSeconds;
        result->averageSpeedMBps = native.averageSpeedMBps;
        SafeCopy(result->message, _countof(result->message), native.message);
        return result->success;
    }
    catch (...) {
        OwLog::Error(L"CoreApi_ReceiveProfile exception", L"DllExport");
        SafeCopy(result->message, _countof(result->message), L"Internal exception during receive");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall P2P_GeneratePassword(
    wchar_t* buffer, int32_t bufferSize, int32_t length)
{
    if (!buffer || bufferSize <= 0) return 0;
    try {
        auto pwd = P2PUtils::GeneratePassword(length > 0 ? length : 6);
        wcsncpy_s(buffer, bufferSize, pwd.c_str(), _TRUNCATE);
        return 1;
    }
    catch (...) { return 0; }
}

__declspec(dllexport) int32_t __stdcall P2P_GetLocalIP(
    wchar_t* buffer, int32_t bufferSize)
{
    if (!buffer || bufferSize <= 0) return 0;
    try {
        auto ip = P2PUtils::GetLocalIPAddress();
        wcsncpy_s(buffer, bufferSize, ip.c_str(), _TRUNCATE);
        return 1;
    }
    catch (...) { return 0; }
}

// ============================================================================
// Module 3: Registry Migration (TranswizEngine & ProfSvcManager) Exports
// ============================================================================

__declspec(dllexport) void* __stdcall TranswizEngine_Create() {
    try {
        return new TranswizEngine();
    }
    catch (...) { return nullptr; }
}

__declspec(dllexport) void __stdcall TranswizEngine_Destroy(void* engine) {
    delete static_cast<TranswizEngine*>(engine);
}

__declspec(dllexport) int32_t __stdcall TranswizEngine_MountHive(
    void* engine, const wchar_t* hivePath)
{
    if (!engine || !hivePath) return 0;
    auto* eng = static_cast<TranswizEngine*>(engine);
    auto res = eng->MountHive(hivePath);
    return res.has_value() ? 1 : 0;
}

__declspec(dllexport) int32_t __stdcall TranswizEngine_UnmountHive(void* engine) {
    if (!engine) return 0;
    auto* eng = static_cast<TranswizEngine*>(engine);
    auto res = eng->UnmountHive();
    return res.has_value() ? 1 : 0;
}

__declspec(dllexport) int32_t __stdcall TranswizEngine_IsMounted(void* engine) {
    if (!engine) return 0;
    return static_cast<TranswizEngine*>(engine)->IsMounted() ? 1 : 0;
}

__declspec(dllexport) int32_t __stdcall TranswizEngine_ReplaceSid(
    void* engine,
    const wchar_t* sourceSid,
    const wchar_t* targetSid,
    TranswizNativeProgressCallback progressCallback,
    ExportedTranswizStats* stats)
{
    if (!engine || !sourceSid || !targetSid || !stats) return 0;
    memset(stats, 0, sizeof(*stats));
    try {
        auto* eng = static_cast<TranswizEngine*>(engine);

        TranswizProgress progress;
        if (progressCallback) {
            progress = [progressCallback](int pc, uint64_t keys, const std::wstring& key) {
                progressCallback(pc, keys, key.c_str());
            };
        }

        auto res = eng->ReplaceSidRecursive(sourceSid, targetSid, progress);
        if (!res) return 0;

        FillStats(*stats, res.value());
        return 1;
    }
    catch (...) { return 0; }
}

__declspec(dllexport) int32_t __stdcall TranswizEngine_ApplyPermissions(
    void* engine, const wchar_t* targetSid)
{
    if (!engine || !targetSid) return 0;
    auto* eng = static_cast<TranswizEngine*>(engine);
    auto res = eng->ApplyHivePermissions(targetSid);
    return res.has_value() ? 1 : 0;
}

__declspec(dllexport) int32_t __stdcall TranswizEngine_MigrateHive(
    void* engine,
    const wchar_t* hivePath,
    const wchar_t* sourceSid,
    const wchar_t* targetSid,
    TranswizNativeProgressCallback progressCallback,
    ExportedTranswizStats* stats)
{
    if (!engine || !hivePath || !sourceSid || !targetSid || !stats) return 0;
    memset(stats, 0, sizeof(*stats));
    try {
        auto* eng = static_cast<TranswizEngine*>(engine);

        TranswizProgress progress;
        if (progressCallback) {
            progress = [progressCallback](int pc, uint64_t keys, const std::wstring& key) {
                progressCallback(pc, keys, key.c_str());
            };
        }

        auto res = eng->MigrateHive(hivePath, sourceSid, targetSid, progress);
        if (!res) return 0;

        FillStats(*stats, res.value());
        return 1;
    }
    catch (...) { return 0; }
}

__declspec(dllexport) int32_t __stdcall TranswizEngine_CleanupOrphanedMount() {
    try {
        LONG status = RegUnLoadKeyW(HKEY_USERS, TranswizEngine::MOUNT_KEY_NAME);
        return (status == ERROR_SUCCESS) ? 1 : 0;
    }
    catch (...) { return 0; }
}

// --- ProfSvcManager ---

__declspec(dllexport) int32_t __stdcall ProfSvc_EnsureProfileListEntry(
    const wchar_t* sid, const wchar_t* profileImagePath)
{
    if (!sid || !profileImagePath) return 0;
    try {
        ProfSvcManager mgr;
        auto res = mgr.EnsureProfileListEntry(sid, profileImagePath);
        return res.has_value() ? 1 : 0;
    }
    catch (...) { return 0; }
}

__declspec(dllexport) int32_t __stdcall ProfSvc_ResetSessionState(const wchar_t* sid) {
    if (!sid) return 0;
    try {
        ProfSvcManager mgr;
        auto res = mgr.ResetSessionState(sid);
        return res.has_value() ? 1 : 0;
    }
    catch (...) { return 0; }
}

__declspec(dllexport) int32_t __stdcall ProfSvc_VerifyKnownFolders(
    const wchar_t* profilePath,
    const wchar_t* hivePath,
    ExportedKnownFolderCheck* buffer,
    int32_t bufferCount)
{
    if (!profilePath || !hivePath || !buffer || bufferCount <= 0) return 0;
    try {
        ProfSvcManager mgr;
        auto res = mgr.VerifyKnownFolders(profilePath, hivePath);
        if (!res) return 0;

        auto& checks = res.value();
        int32_t count = static_cast<int32_t>(
            (std::min)(checks.size(), static_cast<size_t>(bufferCount)));
        for (int32_t i = 0; i < count; ++i) {
            memset(&buffer[i], 0, sizeof(buffer[i]));
            SafeCopy(buffer[i].folderName,   _countof(buffer[i].folderName),   checks[i].folderName);
            SafeCopy(buffer[i].expectedPath, _countof(buffer[i].expectedPath), checks[i].expectedPath);
            SafeCopy(buffer[i].actualPath,   _countof(buffer[i].actualPath),   checks[i].actualPath);
            buffer[i].isAligned = checks[i].aligned ? 1 : 0;
        }
        return count;
    }
    catch (...) { return 0; }
}

__declspec(dllexport) int32_t __stdcall ProfSvc_AlignKnownFolders(
    const wchar_t* oldProfilePath,
    const wchar_t* newProfilePath,
    const wchar_t* hivePath)
{
    if (!oldProfilePath || !newProfilePath || !hivePath) return 0;
    try {
        ProfSvcManager mgr;
        auto res = mgr.AlignKnownFolders(oldProfilePath, newProfilePath, hivePath);
        return res.has_value() ? 1 : 0;
    }
    catch (...) { return 0; }
}

// ============================================================================
// Module 4: Transwiz Archive Import Exports
// ============================================================================

__declspec(dllexport) int32_t __stdcall TranswizImport_Validate(
    const wchar_t* archivePath,
    const wchar_t* /*password*/,
    ExportedTranswizArchiveInfo* info)
{
    if (!archivePath || !info) return 0;
    memset(info, 0, sizeof(*info));

    try {
        // Detect format by reading magic bytes
        std::ifstream file(archivePath, std::ios::binary);
        if (!file.is_open()) {
            SafeCopy(info->validationMessage, _countof(info->validationMessage),
                     L"Cannot open file");
            return 0;
        }

        char magic[4]{};
        file.read(magic, 4);
        file.seekg(0, std::ios::end);
        auto fileSize = file.tellg();
        file.close();

        // MSCF = Microsoft Cabinet
        if (magic[0] == 'M' && magic[1] == 'S' && magic[2] == 'C' && magic[3] == 'F') {
            info->format = 1; // MicrosoftCabinet
        }
        // PK = ZIP
        else if (magic[0] == 'P' && magic[1] == 'K') {
            info->format = 2; // Zip
        }
        else {
            SafeCopy(info->validationMessage, _countof(info->validationMessage),
                     L"Unrecognized archive format (expected CAB or ZIP)");
            return 0;
        }

        info->isValid        = 1;
        info->compressedSize = static_cast<int64_t>(fileSize);

        // Check for NTUSER.DAT marker in the archive name
        std::wstring pathStr = archivePath;
        if (pathStr.find(L".transwiz") != std::wstring::npos) {
            info->hasRegistryHive = 1;
        }

        SafeCopy(info->validationMessage, _countof(info->validationMessage),
                 L"Archive validated successfully");
        return 1;
    }
    catch (...) {
        SafeCopy(info->validationMessage, _countof(info->validationMessage),
                 L"Internal exception during validation");
        return 0;
    }
}

// ============================================================================
// Cabinet Extraction Context — passed through SetupIterateCabinet callback
// ============================================================================

namespace {

struct CabExtractContext {
    std::wstring stagingPath;
    TranswizNativeProgressCallback progressCallback;
    uint32_t filesExtracted;
    uint32_t totalFiles;
};

/// SetupIterateCabinet callback — invoked once per file in the .cab
static UINT CALLBACK CabExtractCallback(
    PVOID            pContext,
    UINT             notification,
    UINT_PTR         param1,
    UINT_PTR         /*param2*/)
{
    auto* ctx = static_cast<CabExtractContext*>(pContext);
    if (!ctx) return NO_ERROR;

    switch (notification) {
    case SPFILENOTIFY_CABINETINFO:
        // First callback — we now know the cabinet is valid
        return NO_ERROR;

    case SPFILENOTIFY_FILEINCABINET: {
        // param1 = FILE_IN_CABINET_INFO_W*
        auto* info = reinterpret_cast<FILE_IN_CABINET_INFO_W*>(param1);
        if (!info) return FILEOP_SKIP;

        // Build full target path: stagingPath\<nameInCabinet>
        fs::path targetFile = fs::path(ctx->stagingPath) / info->NameInCabinet;

        // Ensure parent directory exists
        std::error_code ec;
        fs::create_directories(targetFile.parent_path(), ec);

        // Tell SetupAPI where to extract
        wcsncpy_s(info->FullTargetName, MAX_PATH,
                  targetFile.c_str(), _TRUNCATE);

        // Progress — monotonically increasing, asymptotically approaching 95%
        ctx->totalFiles++;
        if (ctx->progressCallback) {
            // Logarithmic curve: quickly reaches ~80%, then slows to cap at 95%
            int pct = static_cast<int>(95.0 * (1.0 - 1.0 / (1.0 + ctx->totalFiles * 0.05)));
            ctx->progressCallback(pct, ctx->totalFiles, info->NameInCabinet);
        }

        return FILEOP_DOIT;  // extract this file
    }

    case SPFILENOTIFY_FILEEXTRACTED: {
        // param1 = FILEPATHS_W*
        auto* info = reinterpret_cast<FILEPATHS_W*>(param1);
        if (info && info->Win32Error == NO_ERROR) {
            ctx->filesExtracted++;
        }
        return NO_ERROR;
    }

    case SPFILENOTIFY_NEEDNEWCABINET:
        // Multi-span cabinet — not expected for .transwiz
        return NO_ERROR;

    default:
        return NO_ERROR;
    }
}

} // anonymous namespace

__declspec(dllexport) int32_t __stdcall TranswizImport_ExtractToStaging(
    const wchar_t* archivePath,
    const wchar_t* /*password*/,
    const wchar_t* stagingPath,
    TranswizNativeProgressCallback progressCallback)
{
    if (!archivePath || !stagingPath) return 0;

    try {
        // Ensure staging directory exists
        std::error_code ec;
        fs::create_directories(stagingPath, ec);
        if (ec) {
            OwLog::Error(L"Failed to create staging dir: " + std::wstring(stagingPath),
                         L"TranswizImport");
            return 0;
        }

        if (progressCallback) {
            progressCallback(0, 0, L"Starting extraction...");
        }

        // Detect format by magic bytes
        std::ifstream probe(archivePath, std::ios::binary);
        if (!probe.is_open()) {
            OwLog::Error(L"Cannot open archive file", L"TranswizImport");
            return 0;
        }
        char magic[4]{};
        probe.read(magic, 4);
        probe.close();

        bool isCab = (magic[0] == 'M' && magic[1] == 'S' &&
                      magic[2] == 'C' && magic[3] == 'F');

        if (isCab) {
            // ---------------------------------------------------------
            // In-process CAB extraction via SetupIterateCabinetW
            // Stays entirely in the native boundary, zero managed heap
            // ---------------------------------------------------------
            CabExtractContext ctx;
            ctx.stagingPath     = stagingPath;
            ctx.progressCallback = progressCallback;
            ctx.filesExtracted  = 0;
            ctx.totalFiles      = 0;

            BOOL ok = SetupIterateCabinetW(
                archivePath,
                0,            // reserved
                CabExtractCallback,
                &ctx);

            if (!ok) {
                DWORD lastErr = GetLastError();
                OwLog::Error(L"SetupIterateCabinetW failed, err=" +
                             std::to_wstring(lastErr), L"TranswizImport");
                return 0;
            }

            if (progressCallback) {
                progressCallback(100, ctx.filesExtracted, L"Extraction complete");
            }

            OwLog::Success(L"CAB extracted (" + std::to_wstring(ctx.filesExtracted) +
                           L" files) to " + std::wstring(stagingPath),
                           L"TranswizImport");
            return 1;
        }

        // ---------------------------------------------------------
        // ZIP format — use shell COM IFileOperation (in-process)
        // Fallback: CreateProcess + PowerShell Expand-Archive
        // ---------------------------------------------------------
        bool isZip = (magic[0] == 'P' && magic[1] == 'K');
        if (isZip) {
            if (progressCallback) {
                progressCallback(10, 0, L"Extracting ZIP archive...");
            }

            std::wstring cmd =
                L"powershell.exe -NoProfile -NonInteractive -Command \""
                L"Expand-Archive -LiteralPath '" + std::wstring(archivePath) +
                L"' -DestinationPath '" + std::wstring(stagingPath) +
                L"' -Force\"";

            STARTUPINFOW si{};
            si.cb = sizeof(si);
            si.dwFlags    = STARTF_USESHOWWINDOW;
            si.wShowWindow = SW_HIDE;
            PROCESS_INFORMATION pi{};

            BOOL ok = CreateProcessW(
                nullptr, cmd.data(), nullptr, nullptr,
                FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);

            if (!ok) {
                OwLog::Error(L"Failed to launch PowerShell for ZIP extraction",
                             L"TranswizImport");
                return 0;
            }

            // RAII-style handle cleanup to prevent leaks on any code path
            struct ProcessHandles {
                HANDLE hProcess;
                HANDLE hThread;
                ~ProcessHandles() {
                    if (hProcess) CloseHandle(hProcess);
                    if (hThread)  CloseHandle(hThread);
                }
            } handles{ pi.hProcess, pi.hThread };

            WaitForSingleObject(handles.hProcess, INFINITE);
            DWORD exitCode = 0;
            GetExitCodeProcess(handles.hProcess, &exitCode);

            if (exitCode != 0) {
                OwLog::Error(L"Expand-Archive failed, exit=" +
                             std::to_wstring(exitCode), L"TranswizImport");
                return 0;
            }

            if (progressCallback) {
                progressCallback(100, 0, L"ZIP extraction complete");
            }

            OwLog::Success(L"ZIP extracted to " + std::wstring(stagingPath),
                           L"TranswizImport");
            return 1;
        }

        OwLog::Error(L"Unrecognized archive format", L"TranswizImport");
        return 0;
    }
    catch (...) {
        OwLog::Error(L"Internal exception during extraction", L"TranswizImport");
        return 0;
    }
}

} // extern "C"

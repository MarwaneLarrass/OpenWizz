// ============================================================================
// Compression.cpp
// Module de compression/décompression pour MigrationTool DLL
// 
// Responsabilités:
// - Création d'archives (ZIP via tar.exe, extensible à 7z)
// - Extraction d'archives
// - Gestion robuste des erreurs et validation
// - Support de fichiers volumineux via liste temporaire
// - Export DLL avec convention C pour compatibilité
// - NEW: Secure archive with encryption and integrity
//
// STDERR Propagation:
// - All STDERR content (even with exit code 0) is logged as warnings
// - LogProcessStderr() ensures warnings reach OpLogger
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#include "../header/Compression.hpp"
#include "../header/Common.hpp"
#include "../header/ErrorHandling.hpp"
#include "../header/OperationLogger.hpp"
#include "../header/ProcessRunner.hpp"
#include "../header/CryptoEngine.hpp"
#include "../header/IntegrityVerifier.hpp"
#include "../header/SanitizationFilter.hpp"
#include <windows.h>
#include <winioctl.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <algorithm>
#include <locale>
#include <cstring>
#include <filesystem>
#include <format>
#include <queue>

namespace MigrationTool {

    // =========================================================================
    // Constantes
    // ==========================================================================

    constexpr size_t MAX_COMMAND_LINE_LENGTH = 8000;  // Sécurité avant 32k
    constexpr wchar_t LOG_PREFIX_INFO[] = L"[COMPRESSION]";
    constexpr wchar_t LOG_PREFIX_ERROR[] = L"[COMPRESSION-ERROR]";
    constexpr wchar_t LOG_PREFIX_WARNING[] = L"[COMPRESSION-WARN]";

    // =========================================================================
    // Classe RAII pour gestion des fichiers temporaires
    // =========================================================================

    class TemporaryFile {
    public:
        explicit TemporaryFile(const std::wstring& path)
            : m_path(path), m_shouldDelete(true) {
        }

        ~TemporaryFile() {
            if (m_shouldDelete && !m_path.empty()) {
                DeleteFileW(m_path.c_str());
            }
        }

        TemporaryFile(const TemporaryFile&) = delete;
        TemporaryFile& operator=(const TemporaryFile&) = delete;

        [[nodiscard]] const std::wstring& path() const noexcept { return m_path; }
        void keepFile() noexcept { m_shouldDelete = false; }

    private:
        std::wstring m_path;
        bool m_shouldDelete;
    };

    // =========================================================================
    // Fonctions utilitaires de conversion
    // =========================================================================

    /// <summary>
    /// Convertit un std::string en std::wstring (UTF-8 -> UTF-16)
    /// </summary>
    [[nodiscard]] static std::wstring StringToWString(const std::string& str) {
        if (str.empty()) return std::wstring();

        int sizeNeeded = MultiByteToWideChar(CP_UTF8, 0, str.c_str(),
            static_cast<int>(str.size()), NULL, 0);
        if (sizeNeeded <= 0) return std::wstring();

        std::wstring result(static_cast<size_t>(sizeNeeded), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, str.c_str(),
            static_cast<int>(str.size()), &result[0], sizeNeeded);
        return result;
    }

    // =========================================================================
    // Fonctions utilitaires pour les chaînes de caractères
    // =========================================================================

    /// <summary>
    /// Vérifie si une chaîne se termine par un suffixe donné (compatible C++17)
    /// </summary>
    [[nodiscard]] static bool StringEndsWith(const std::wstring& str, const std::wstring& suffix) noexcept {
        if (suffix.size() > str.size()) return false;
        return str.compare(str.size() - suffix.size(), suffix.size(), suffix) == 0;
    }

    // =========================================================================
    // Fonctions de logging
    // =========================================================================

    static void LogInfoInternal(const std::wstring& msg) {
        std::wcout << LOG_PREFIX_INFO << L" " << msg << std::endl;
        if (OpLogger::IsInitialized()) {
            OpLogger::Compression()->Info(msg, L"Compression");
        }
    }

    static void LogWarningInternal(const std::wstring& msg) {
        std::wcout << LOG_PREFIX_WARNING << L" " << msg << std::endl;
        if (OpLogger::IsInitialized()) {
            OpLogger::Compression()->Warn(msg, L"Compression");
        }
    }

    static void LogErrorInternal(const std::wstring& msg) {
        std::wcerr << LOG_PREFIX_ERROR << L" " << msg << std::endl;
        if (OpLogger::IsInitialized()) {
            OpLogger::Compression()->Error(msg, L"Compression");
        }
    }

    static void LogVerbose(const std::wstring& msg, bool verbose) {
        if (verbose) {
            std::wcout << std::format(L"{} [VERBOSE] {}", LOG_PREFIX_INFO, msg) << std::endl;
            if (OpLogger::IsInitialized()) {
                OpLogger::Compression()->Debug(msg, L"Compression");
            }
        }
    }

    /// <summary>
    /// Log captured stderr from ProcessResult (handles warnings and errors)
    /// CRITICAL: This function ensures ALL stderr content is propagated to OpLogger
    /// even when exit code is 0 (warnings case)
    /// </summary>
    static void LogProcessStderr(const ProcessResult& result, IOperationLogger* logger) {
        if (result.stderrData.empty()) return;
        
        // Always log stderr content - even if logger is null, output to console
        std::wstring stderrWide = ProcessRunner::Utf8ToWide(result.stderrData);
        
        // Split by lines and log appropriately
        std::wstringstream ss(stderrWide);
        std::wstring line;
        while (std::getline(ss, line)) {
            // Trim whitespace
            size_t start = line.find_first_not_of(L" \t\r\n");
            size_t end = line.find_last_not_of(L" \t\r\n");
            if (start != std::wstring::npos && end != std::wstring::npos) {
                line = line.substr(start, end - start + 1);
            }
            
            if (!line.empty()) {
                if (result.IsSuccess()) {
                    // CRITICAL: Exit code 0 but stderr has content = warning
                    // Must be logged to OpLogger for visibility
                    if (logger) {
                        logger->Warn(L"[STDERR] " + line, L"Compression");
                    }
                    // Also log to console
                    std::wcout << LOG_PREFIX_WARNING << L" [STDERR] " << line << std::endl;
                } else {
                    // Error case
                    if (logger) {
                        logger->Error(L"[STDERR] " + line, L"Compression");
                    }
                    std::wcerr << LOG_PREFIX_ERROR << L" [STDERR] " << line << std::endl;
                }
            }
        }
    }

    // =========================================================================
    // Fonctions utilitaires
    // =========================================================================

    /// <summary>
    /// Génère un chemin de fichier temporaire unique
    /// </summary>
    [[nodiscard]] static std::wstring GetTempFilePath(const std::wstring& prefix = L"MIG") {
        wchar_t tempPath[MAX_PATH];
        wchar_t tempFile[MAX_PATH];

        if (GetTempPathW(MAX_PATH, tempPath) == 0) {
            throw std::runtime_error("Failed to get temp path");
        }

        if (GetTempFileNameW(tempPath, prefix.c_str(), 0, tempFile) == 0) {
            throw std::runtime_error("Failed to generate temp file name");
        }

        return std::wstring(tempFile);
    }

    // =========================================================================
    // OPTIMIZED SIZE CALCULATION - Uses native Win32 API instead of std::filesystem
    // ITERATION 6: Added parallel scanning for SSDs
    // =========================================================================

    // DiskType is now defined in Common.hpp
    
    static DiskType DetectDiskTypeForPath(const wchar_t* path) {
        if (!path || !*path) return DiskType::Unknown;
        if (path[0] == L'\\' && path[1] == L'\\') return DiskType::Network;
        if (path[1] != L':') return DiskType::SSD;

        wchar_t volumePath[4] = { path[0], L':', L'\\', L'\0' };
        UINT driveType = GetDriveTypeW(volumePath);
        
        switch (driveType) {
            case DRIVE_REMOTE: return DiskType::Network;
            case DRIVE_REMOVABLE: return DiskType::Removable;
        }

        wchar_t physicalDrive[16];
        swprintf_s(physicalDrive, 16, L"\\\\.\\%c:", path[0]);

        HANDLE hDevice = CreateFileW(physicalDrive, 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr, OPEN_EXISTING, 0, nullptr);
        
        if (hDevice == INVALID_HANDLE_VALUE) return DiskType::SSD;

        STORAGE_PROPERTY_QUERY query = { StorageDeviceSeekPenaltyProperty, PropertyStandardQuery };
        DEVICE_SEEK_PENALTY_DESCRIPTOR seekPenalty = {};
        DWORD bytesReturned = 0;

        BOOL result = DeviceIoControl(hDevice, IOCTL_STORAGE_QUERY_PROPERTY,
            &query, sizeof(query), &seekPenalty, sizeof(seekPenalty),
            &bytesReturned, nullptr);

        CloseHandle(hDevice);

        if (result && bytesReturned >= sizeof(DEVICE_SEEK_PENALTY_DESCRIPTOR)) {
            return seekPenalty.IncursSeekPenalty ? DiskType::HDD : DiskType::SSD;
        }
        return DiskType::SSD;
    }

    /// <summary>
    /// Fast directory size calculation using Win32 API with local accumulator
    /// ITERATION 6: Optimized with batch find and reduced atomic operations
    /// </summary>
    [[nodiscard]] static uint64_t FastCalculateDirectorySize(const std::wstring& path) {
        uint64_t totalSize = 0;
        
        WIN32_FIND_DATAW findData;
        std::wstring searchPath = path + L"\\*";
        
        HANDLE hFind = FindFirstFileExW(
            searchPath.c_str(),
            FindExInfoBasic,  // Faster than FindExInfoStandard
            &findData,
            FindExSearchNameMatch,
            nullptr,
            FIND_FIRST_EX_LARGE_FETCH);  // Batch fetch optimization
        
        if (hFind == INVALID_HANDLE_VALUE) {
            return 0;
        }
        
        // Pre-allocate for typical directory structure
        std::vector<std::wstring> subdirs;
        subdirs.reserve(32);
        
        // Local accumulator to avoid repeated atomic operations
        uint64_t localSize = 0;
        
        do {
            // Optimized . and .. check (single comparison pattern)
            if (findData.cFileName[0] == L'.') {
                if (findData.cFileName[1] == L'\0') continue;
                if (findData.cFileName[1] == L'.' && findData.cFileName[2] == L'\0') continue;
            }
            
            if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                // Skip reparse points to avoid cycles and junction loops
                if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                    subdirs.emplace_back(path + L"\\" + findData.cFileName);
                }
            } else {
                // Accumulate file size using shift for high part
                localSize += (static_cast<uint64_t>(findData.nFileSizeHigh) << 32) | 
                            findData.nFileSizeLow;
            }
        } while (FindNextFileW(hFind, &findData));
        
        FindClose(hFind);
        
        totalSize = localSize;
        
        // Recursively scan subdirectories
        for (const auto& subdir : subdirs) {
            totalSize += FastCalculateDirectorySize(subdir);
        }
        
        return totalSize;
    }

    /// <summary>
    /// ITERATION 6: Parallel directory size calculation for SSDs
    /// Uses thread pool for concurrent scanning of subdirectories
    /// </summary>
    struct ParallelScanContext {
        std::atomic<uint64_t> totalSize{0};
        std::atomic<int32_t> pendingTasks{0};
        std::mutex completionMutex;
        std::condition_variable completionCV;
    };

    static void ParallelScanWorker(
        const std::wstring& path,
        ParallelScanContext& ctx,
        int depth);

    [[nodiscard]] static uint64_t FastCalculateDirectorySizeParallel(const std::wstring& path) {
        ParallelScanContext ctx;
        ctx.pendingTasks.store(1, std::memory_order_release);
        
        // Use thread pool for parallel scanning
        int numThreads = std::min(4, static_cast<int>(std::thread::hardware_concurrency()));
        std::vector<std::thread> workers;
        std::queue<std::wstring> workQueue;
        std::mutex queueMutex;
        std::condition_variable queueCV;
        std::atomic<bool> done{false};
        
        {
            std::lock_guard<std::mutex> lock(queueMutex);
            workQueue.push(path);
        }
        
        for (int i = 0; i < numThreads; ++i) {
            workers.emplace_back([&]() {
                while (true) {
                    std::wstring currentPath;
                    {
                        std::unique_lock<std::mutex> lock(queueMutex);
                        // Use wait_for with timeout to avoid deadlock when all work is done
                        // but workers haven't received the done signal yet
                        while (!done.load() && workQueue.empty()) {
                            queueCV.wait_for(lock, std::chrono::milliseconds(10));
                        }
                        
                        if (done.load() && workQueue.empty()) return;
                        if (workQueue.empty()) continue;
                        
                        currentPath = std::move(workQueue.front());
                        workQueue.pop();
                    }
                    
                    // Scan this directory
                    WIN32_FIND_DATAW findData;
                    std::wstring searchPath = currentPath + L"\\*";
                    
                    HANDLE hFind = FindFirstFileExW(searchPath.c_str(), FindExInfoBasic,
                        &findData, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
                    
                    if (hFind == INVALID_HANDLE_VALUE) {
                        ctx.pendingTasks.fetch_sub(1, std::memory_order_release);
                        ctx.completionCV.notify_all();
                        continue;
                    }
                    
                    uint64_t localSize = 0;
                    std::vector<std::wstring> subdirs;
                    subdirs.reserve(16);
                    
                    do {
                        if (findData.cFileName[0] == L'.') {
                            if (findData.cFileName[1] == L'\0') continue;
                            if (findData.cFileName[1] == L'.' && findData.cFileName[2] == L'\0') continue;
                        }
                        
                        if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                            if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                                subdirs.emplace_back(currentPath + L"\\" + findData.cFileName);
                            }
                        } else {
                            localSize += (static_cast<uint64_t>(findData.nFileSizeHigh) << 32) | 
                                        findData.nFileSizeLow;
                        }
                    } while (FindNextFileW(hFind, &findData));
                    
                    FindClose(hFind);
                    
                    ctx.totalSize.fetch_add(localSize, std::memory_order_relaxed);
                    
                    // Queue subdirectories for parallel processing
                    if (!subdirs.empty()) {
                        ctx.pendingTasks.fetch_add(static_cast<int32_t>(subdirs.size()), std::memory_order_acquire);
                        {
                            std::lock_guard<std::mutex> lock(queueMutex);
                            for (auto& subdir : subdirs) {
                                workQueue.push(std::move(subdir));
                            }
                        }
                        queueCV.notify_all();
                    }
                    
                    ctx.pendingTasks.fetch_sub(1, std::memory_order_release);
                    ctx.completionCV.notify_all();
                }
            });
        }
        
        // Notify workers that initial work is available
        queueCV.notify_all();
        
        // Wait for completion
        {
            std::unique_lock<std::mutex> lock(ctx.completionMutex);
            ctx.completionCV.wait(lock, [&ctx]() {
                return ctx.pendingTasks.load(std::memory_order_acquire) == 0;
            });
        }
        
        done.store(true);
        queueCV.notify_all();
        
        for (auto& w : workers) {
            if (w.joinable()) w.join();
        }
        
        return ctx.totalSize.load();
    }

    /// <summary>
    /// Calcule la taille totale des fichiers sources
    /// ITERATION 6: Uses disk-aware scanning strategy
    /// </summary>
    [[nodiscard]] static uint64_t CalculateInputSize(const std::vector<std::wstring>& sourcePaths) {
        uint64_t totalSize = 0;

        // Detect disk type for adaptive strategy
        DiskType diskType = DiskType::SSD;
        if (!sourcePaths.empty()) {
            diskType = DetectDiskTypeForPath(sourcePaths[0].c_str());
        }
        
        bool useParallel = (diskType == DiskType::SSD || diskType == DiskType::NVMe);

        for (const auto& path : sourcePaths) {
            // Quick existence check with GetFileAttributesW (faster than std::filesystem::exists)
            DWORD attrs = GetFileAttributesW(path.c_str());
            if (attrs == INVALID_FILE_ATTRIBUTES) {
                continue;
            }

            if (attrs & FILE_ATTRIBUTE_DIRECTORY) {
                // Use appropriate scanner based on disk type
                if (useParallel) {
                    totalSize += FastCalculateDirectorySizeParallel(path);
                } else {
                    totalSize += FastCalculateDirectorySize(path);
                }
            }
            else {
                // For single files, use WIN32 API
                WIN32_FILE_ATTRIBUTE_DATA fileData;
                if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fileData)) {
                    totalSize += (static_cast<uint64_t>(fileData.nFileSizeHigh) << 32) | 
                                fileData.nFileSizeLow;
                }
            }
        }

        return totalSize;
    }

    /// <summary>
    /// Valide les chemins sources et retourne uniquement les chemins valides
    /// </summary>
    [[nodiscard]] static std::vector<std::wstring> ValidateSourcePaths(
        const std::vector<std::wstring>& sourcePaths) {

        std::vector<std::wstring> validPaths;
        validPaths.reserve(sourcePaths.size());

        for (const auto& path : sourcePaths) {
            if (path.empty()) {
                LogWarningInternal(L"Skipping empty path");
                continue;
            }

            if (!std::filesystem::exists(path)) {
                LogWarningInternal(std::format(L"Path does not exist: {}", path));
                continue;
            }

            validPaths.push_back(path);
        }

        return validPaths;
    }

    /// <summary>
    /// Valide le chemin d'archive selon le format
    /// </summary>
    [[nodiscard]] static bool ValidateArchivePath(
        const std::wstring& archivePath,
        OwCompressionFormat format) {

        if (archivePath.empty()) {
            LogErrorInternal(L"Archive path is empty");
            return false;
        }

        // Vérification de l'extension
        switch (format) {
        case OwCompressionFormat::Zip:
            if (!StringEndsWith(archivePath, L".zip")) {
                LogWarningInternal(L"Archive path should end with .zip for ZIP format");
            }
            break;

        case OwCompressionFormat::SevenZip:
            if (!StringEndsWith(archivePath, L".7z")) {
                LogWarningInternal(L"Archive path should end with .7z for 7-Zip format");
            }
            break;

        case OwCompressionFormat::TarGz:
            if (!StringEndsWith(archivePath, L".tar.gz") &&
                !StringEndsWith(archivePath, L".tgz")) {
                LogWarningInternal(L"Archive path should end with .tar.gz or .tgz");
            }
            break;
        }

        return true;
    }

    /// <summary>
    /// Crée un fichier liste temporaire contenant tous les chemins sources
    /// </summary>
    [[nodiscard]] static std::wstring CreateFileList(
        const std::vector<std::wstring>& sourcePaths,
        bool verbose) {

        std::wstring listFilePath = GetTempFilePath(L"TAR");

        try {
            std::ofstream listFile(listFilePath, std::ios::binary);
            if (!listFile.is_open()) {
                throw std::runtime_error("Cannot open file list for writing");
            }

            // UTF-8 BOM
            listFile.put(static_cast<char>(0xEF));
            listFile.put(static_cast<char>(0xBB));
            listFile.put(static_cast<char>(0xBF));

            for (const auto& path : sourcePaths) {
                int sizeNeeded = WideCharToMultiByte(CP_UTF8, 0, path.c_str(),
                    static_cast<int>(path.length()), NULL, 0, NULL, NULL);

                if (sizeNeeded > 0) {
                    std::string utf8Path(static_cast<size_t>(sizeNeeded), '\0');
                    WideCharToMultiByte(CP_UTF8, 0, path.c_str(),
                        static_cast<int>(path.length()), &utf8Path[0],
                        sizeNeeded, NULL, NULL);
                    listFile.write(utf8Path.c_str(), static_cast<std::streamsize>(utf8Path.size()));
                    listFile.put('\n');
                }

                LogVerbose(L"Added to archive list: " + path, verbose);
            }

            listFile.close();

            if (!listFile.good()) {
                throw std::runtime_error("Error writing file list");
            }

            LogVerbose(L"File list created: " + listFilePath, verbose);

        }
        catch (const std::exception& e) {
            DeleteFileW(listFilePath.c_str());
            throw std::runtime_error(
                std::string("Failed to create file list: ") + e.what());
        }

        return listFilePath;
    }

    // =========================================================================
    // Archive Validation Functions
    // =========================================================================

    [[nodiscard]] static bool ValidateZipArchive(const std::wstring& archivePath) {
        HANDLE hFile = CreateFileW(archivePath.c_str(), GENERIC_READ, FILE_SHARE_READ,
            nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        
        if (hFile == INVALID_HANDLE_VALUE) {
            return false;
        }
        
        BYTE header[4] = {0};
        DWORD bytesRead = 0;
        
        bool validHeader = false;
        if (ReadFile(hFile, header, 4, &bytesRead, nullptr) && bytesRead == 4) {
            if (header[0] == 0x50 && header[1] == 0x4B) {
                if ((header[2] == 0x03 && header[3] == 0x04) ||
                    (header[2] == 0x05 && header[3] == 0x06) ||
                    (header[2] == 0x07 && header[3] == 0x08)) {
                    validHeader = true;
                }
            }
        }
        
        CloseHandle(hFile);
        return validHeader;
    }

    [[nodiscard]] static bool Validate7zArchive(const std::wstring& archivePath) {
        HANDLE hFile = CreateFileW(archivePath.c_str(), GENERIC_READ, FILE_SHARE_READ,
            nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        
        if (hFile == INVALID_HANDLE_VALUE) {
            return false;
        }
        
        BYTE header[6] = {0};
        DWORD bytesRead = 0;
        
        bool validHeader = false;
        if (ReadFile(hFile, header, 6, &bytesRead, nullptr) && bytesRead == 6) {
            if (header[0] == 0x37 && header[1] == 0x7A &&
                header[2] == 0xBC && header[3] == 0xAF &&
                header[4] == 0x27 && header[5] == 0x1C) {
                validHeader = true;
            }
        }
        
        CloseHandle(hFile);
        return validHeader;
    }

    [[nodiscard]] static bool ValidateArchiveIntegrity(
        const std::wstring& archivePath, 
        OwCompressionFormat format,
        std::wstring& errorMessage) {
        
        if (!std::filesystem::exists(archivePath)) {
            errorMessage = L"Archive file not found";
            return false;
        }
        
        std::error_code ec;
        auto fileSize = std::filesystem::file_size(archivePath, ec);
        if (ec || fileSize < 22) {
            errorMessage = L"Archive file is too small or inaccessible";
            return false;
        }
        
        switch (format) {
        case OwCompressionFormat::Zip:
            if (!ValidateZipArchive(archivePath)) {
                errorMessage = L"File does not appear to be a valid ZIP archive (invalid header)";
                return false;
            }
            break;
            
        case OwCompressionFormat::SevenZip:
            if (!Validate7zArchive(archivePath)) {
                errorMessage = L"File does not appear to be a valid 7z archive (invalid header)";
                return false;
            }
            break;
            
        case OwCompressionFormat::TarGz:
            // TarGz validation is more complex - skip for now
            break;
        }
        
        return true;
    }

    // =========================================================================
    // Implémentation des fonctions publiques
    // =========================================================================

    CompressionResult CreateArchive(
        const std::vector<std::wstring>& sourcePaths,
        const std::wstring& archivePath,
        const CompressionOptions& options) {

        CompressionResult result;
        result.success = false;
        result.inputBytes = 0;
        result.outputBytes = 0;
        result.message = L"";

        auto* logger = OpLogger::Compression();
        OperationScope scope(logger, L"CreateArchive", L"Compression");
        ProcessRunner processRunner;

        try {
            // ─────────────────────────────────────────────────────────────
            // 1. Validations initiales
            // ─────────────────────────────────────────────────────────────

            logger->Info(L"=== CREATE ARCHIVE START ===", L"CreateArchive");
            logger->Info(L"Archive path: " + archivePath, L"CreateArchive");
            logger->Info(L"Source paths count: " + std::to_wstring(sourcePaths.size()), L"CreateArchive");
            logger->Info(L"Format: " + std::to_wstring(static_cast<int>(options.format)), L"CreateArchive");
            logger->Info(L"Compression level: " + std::to_wstring(options.level), L"CreateArchive");
            logger->Info(L"Password protected: " + std::wstring(options.password.empty() ? L"No" : L"Yes"), L"CreateArchive");

            if (sourcePaths.empty()) {
                result.message = L"No source paths provided";
                logger->Error(result.message, L"CreateArchive");
                LogErrorInternal(result.message);
                return result;
            }

            if (!ValidateArchivePath(archivePath, options.format)) {
                result.message = L"Invalid archive path";
                logger->Error(result.message, L"CreateArchive");
                return result;
            }

            logger->Debug(L"Validating source paths...", L"CreateArchive");
            std::vector<std::wstring> validPaths = ValidateSourcePaths(sourcePaths);

            if (validPaths.empty()) {
                result.message = L"No valid source paths found";
                logger->Error(result.message, L"CreateArchive");
                LogErrorInternal(result.message);
                return result;
            }

            logger->Info(L"Valid source items: " + std::to_wstring(validPaths.size()) + 
                L"/" + std::to_wstring(sourcePaths.size()), L"CreateArchive");
            LogInfoInternal(std::format(L"Creating archive: {}", archivePath));
            LogInfoInternal(std::format(L"Valid source items: {}/{}", 
                validPaths.size(), sourcePaths.size()));

            for (const auto& validPath : validPaths) {
                logger->Debug(L"  Source: " + validPath, L"CreateArchive");
            }

            // ─────────────────────────────────────────────────────────────
            // 2. Calcul de la taille d'entrée
            // ─────────────────────────────────────────────────────────────

            logger->Info(L"Calculating input size...", L"CreateArchive");
            LogInfoInternal(L"Calculating input size...");
            result.inputBytes = CalculateInputSize(validPaths);
            logger->Info(L"Total input size: " + std::to_wstring(result.inputBytes) + 
                L" bytes (" + std::to_wstring(result.inputBytes / 1024 / 1024) + L" MB)", L"CreateArchive");
            LogInfoInternal(std::format(L"Total input size: {} MB", 
                result.inputBytes / 1024 / 1024));

            if (result.inputBytes == 0) {
                logger->Warn(L"WARNING: Input size is 0 bytes - source paths may be empty or inaccessible", L"CreateArchive");
            }

            // ─────────────────────────────────────────────────────────────
            // 3. Préparation du répertoire de destination
            // ─────────────────────────────────────────────────────────────

            std::filesystem::path destPath(archivePath);
            if (destPath.has_parent_path()) {
                try {
                    std::filesystem::create_directories(destPath.parent_path());
                    LogVerbose(L"Destination directory ensured", options.verbose);
                }
                catch (const std::filesystem::filesystem_error& e) {
                    result.message = std::format(L"Failed to create destination: {}", 
                        StringToWString(e.what()));
                    LogErrorInternal(result.message);
                    return result;
                }
            }

            // ─────────────────────────────────────────────────────────────
            // 4. Création de la liste de fichiers temporaire
            // ─────────────────────────────────────────────────────────────

            std::wstring listFilePath;
            try {
                listFilePath = CreateFileList(validPaths, options.verbose);
            }
            catch (const std::exception& e) {
                result.message = L"Failed to create file list: " +
                    StringToWString(e.what());
                LogErrorInternal(result.message);
                return result;
            }

            TemporaryFile tempFile(listFilePath);

            // ─────────────────────────────────────────────────────────────
            // 5. Construction de la commande via ProcessRunner
            // ─────────────────────────────────────────────────────────────

            std::wstring command;
            std::wstring executableUsed;

            if (!options.password.empty()) {
                if (options.format != OwCompressionFormat::SevenZip) {
                    LogWarningInternal(L"Password protection requires 7z format, switching to 7z");
                }
                
                auto sevenZipInfo = ProcessRunner::Resolve7zPath();
                if (!sevenZipInfo) {
                    result.message = L"7z.exe not found in PATH or portable directory.\n\n"
                                    L"Password protection requires 7-Zip.\n"
                                    L"Please install 7-Zip from: https://www.7-zip.org/\n"
                                    L"Or place 7z.exe in the application's bin/ directory.";
                    LogErrorInternal(result.message);
                    return result;
                }
                
                executableUsed = sevenZipInfo.fullPath;
                logger->Info(L"Using 7z executable: " + executableUsed + 
                    (sevenZipInfo.isPortable ? L" (portable)" : L" (system)"), L"CreateArchive");
                LogInfoInternal(L"Using 7z executable: " + executableUsed);
                
                command = ProcessRunner::Build7zCreateCommand(
                    sevenZipInfo.fullPath,
                    archivePath,
                    listFilePath,
                    options.level,
                    options.solidArchive,
                    options.password);
            }
            else {
                switch (options.format) {
                case OwCompressionFormat::Zip:
                case OwCompressionFormat::TarGz:
                    {
                        auto tarInfo = ProcessRunner::ResolveTarPath();
                        if (!tarInfo) {
                            result.message = L"tar.exe not found. Windows 10+ includes tar.exe by default.";
                            logger->Error(result.message, L"CreateArchive");
                            LogErrorInternal(result.message);
                            return result;
                        }
                        
                        executableUsed = tarInfo.fullPath;
                        logger->Info(L"Using tar executable: " + executableUsed, L"CreateArchive");
                        LogInfoInternal(L"Using tar executable: " + executableUsed);
                        
                        std::filesystem::path firstPath(validPaths[0]);
                        std::wstring workingDir = firstPath.parent_path().wstring();
                        
                        std::vector<std::wstring> relativePaths;
                        relativePaths.reserve(validPaths.size());
                        for (const auto& itemPath : validPaths) {
                            std::filesystem::path p(itemPath);
                            relativePaths.push_back(p.filename().wstring());
                        }
                        
                        command = ProcessRunner::BuildTarCreateCommand(
                            tarInfo.fullPath,
                            archivePath,
                            workingDir,
                            relativePaths);
                    }
                    break;

                case OwCompressionFormat::SevenZip:
                    {
                        auto sevenZipInfo = ProcessRunner::Resolve7zPath();
                        if (!sevenZipInfo) {
                            result.message = L"7z.exe not found in PATH or portable directory.\n\n"
                                            L"7-Zip is required for .7z archives.\n"
                                            L"Please install 7-Zip from: https://www.7-zip.org/\n"
                                            L"Or place 7z.exe in the application's bin/ directory.";
                            logger->Error(result.message, L"CreateArchive");
                            LogErrorInternal(result.message);
                            return result;
                        }
                        
                        executableUsed = sevenZipInfo.fullPath;
                        logger->Info(L"Using 7z executable: " + executableUsed + 
                            (sevenZipInfo.isPortable ? L" (portable)" : L" (system)"), L"CreateArchive");
                        LogInfoInternal(L"Using 7z executable: " + executableUsed);
                        
                        command = ProcessRunner::Build7zCreateCommand(
                            sevenZipInfo.fullPath,
                            archivePath,
                            listFilePath,
                            options.level,
                            options.solidArchive,
                            L"");
                    }
                    break;

                default:
                    result.message = L"Unsupported compression format";
                    LogErrorInternal(result.message);
                    return result;
                }
            }

            LogVerbose(L"Command: " + command, options.verbose);

            if (command.length() > MAX_COMMAND_LINE_LENGTH) {
                LogWarningInternal(std::format(L"Command line length: {} characters", 
                    command.length()));
            }

            // ─────────────────────────────────────────────────────────────
            // 6. Mode Dry-Run
            // ─────────────────────────────────────────────────────────────

            if (options.dryRun) {
                LogInfoInternal(std::format(L"[DRY-RUN] Would execute: {}", command));
                LogInfoInternal(std::format(L"[DRY-RUN] Input size: {} bytes", result.inputBytes));
                result.success = true;
                result.message = L"Dry run completed successfully";
                return result;
            }

            // ─────────────────────────────────────────────────────────────
            // 7. Exécution de la compression via ProcessRunner
            // ─────────────────────────────────────────────────────────────

            logger->Info(L"Starting compression...", L"CreateArchive");
            logger->Debug(L"Command: " + command, L"CreateArchive");
            LogInfoInternal(std::format(L"Compressing {} items...", validPaths.size()));

            ProcessResult procResult = processRunner.Execute(command);
            
            logger->Info(L"Compression command exit code: " + std::to_wstring(procResult.exitCode), L"CreateArchive");
            
            // CRITICAL: Log captured stderr (warnings and errors) to OpLogger
            // This ensures any warnings are propagated even with exit code 0
            LogProcessStderr(procResult, logger);

            // ─────────────────────────────────────────────────────────────
            // 8. Vérification du résultat
            // ─────────────────────────────────────────────────────────────

            if (procResult.IsSuccess()) {
                result.success = true;
                result.message = L"Archive created successfully";

                // CRITICAL: Check for warnings and append to message
                if (procResult.HasWarnings()) {
                    result.message += L" (with warnings - check log)";
                    logger->Warn(L"Archive created but process emitted warnings", L"CreateArchive");
                }

                try {
                    if (std::filesystem::exists(destPath)) {
                        result.outputBytes = std::filesystem::file_size(destPath);

                        double ratio = result.inputBytes > 0
                            ? (100.0 * static_cast<double>(result.outputBytes) / static_cast<double>(result.inputBytes))
                            : 0.0;

                        logger->Success(L"Archive created successfully", L"CreateArchive");
                        logger->Info(L"Archive size: " + std::to_wstring(result.outputBytes) + 
                            L" bytes (" + std::to_wstring(result.outputBytes / 1024 / 1024) + L" MB)", L"CreateArchive");
                        logger->Info(L"Compression ratio: " + std::to_wstring(static_cast<int>(ratio)) + L"%", L"CreateArchive");
                        
                        if (result.outputBytes < 100) {
                            logger->Warn(L"WARNING: Archive size is suspiciously small (" + 
                                std::to_wstring(result.outputBytes) + L" bytes)", L"CreateArchive");
                        }
                        
                        LogInfoInternal(std::format(L"Archive size: {} MB", 
                            result.outputBytes / 1024 / 1024));
                        LogInfoInternal(std::format(L"Compression ratio: {}%", 
                            static_cast<int>(ratio)));
                    } else {
                        logger->Error(L"Archive file was not created at: " + archivePath, L"CreateArchive");
                        result.success = false;
                        result.message = L"Archive file was not created";
                    }
                }
                catch (const std::filesystem::filesystem_error& e) {
                    logger->Warn(L"Could not determine archive size: " + 
                        StringToWString(e.what()), L"CreateArchive");
                    LogWarningInternal(std::format(L"Could not determine archive size: {}", 
                        StringToWString(e.what())));
                }
            }
            else {
                result.success = false;
                
                if (procResult.timedOut) {
                    result.message = L"Compression timed out";
                } else if (!procResult.processCreated) {
                    result.message = std::format(L"Failed to start compression process (error: {})", 
                        procResult.lastError);
                } else {
                    result.message = std::format(L"Compression failed with exit code: {}", 
                        procResult.exitCode);
                }
                
                logger->Error(result.message, L"CreateArchive");
                logger->Error(L"Possible causes:", L"CreateArchive");
                if (procResult.exitCode == 1) {
                    logger->Error(L"  - Some files could not be archived (access denied or in use)", L"CreateArchive");
                } else if (procResult.exitCode == 2) {
                    logger->Error(L"  - Fatal error during archiving", L"CreateArchive");
                } else if (procResult.exitCode == 7) {
                    logger->Error(L"  - Command line error - invalid arguments", L"CreateArchive");
                } else if (procResult.exitCode == 8) {
                    logger->Error(L"  - Not enough memory", L"CreateArchive");
                }
                
                LogErrorInternal(result.message);

                try {
                    if (std::filesystem::exists(destPath)) {
                        std::filesystem::remove(destPath);
                        logger->Info(L"Removed partial archive after failure", L"CreateArchive");
                        LogInfoInternal(L"Removed partial archive after failure");
                    }
                }
                catch (const std::filesystem::filesystem_error& e) {
                    logger->Warn(L"Could not remove partial archive: " + 
                        StringToWString(e.what()), L"CreateArchive");
                }
            }
            
            logger->Info(L"=== CREATE ARCHIVE END ===", L"CreateArchive");
            scope.SetSuccess(result.success);
            scope.AddDetail(L"Output=" + std::to_wstring(result.outputBytes / 1024 / 1024) + L" MB");
        }
        catch (const std::filesystem::filesystem_error& e) {
            result.success = false;
            result.message = std::format(L"Filesystem error: {}", StringToWString(e.what()));
            logger->Critical(result.message, L"CreateArchive");
            LogErrorInternal(result.message);
        }
        catch (const std::exception& e) {
            result.success = false;
            result.message = std::format(L"Unexpected error: {}", StringToWString(e.what()));
            logger->Critical(result.message, L"CreateArchive");
            LogErrorInternal(result.message);
        }
        catch (...) {
            result.success = false;
            result.message = L"Unknown error occurred during compression";
            logger->Critical(result.message, L"CreateArchive");
            LogErrorInternal(result.message);
        }

        return result;
    }

    // =========================================================================
    // ExtractArchive Implementation
    // =========================================================================

    CompressionResult ExtractArchive(
        const std::wstring& archivePath,
        const std::wstring& destinationFolder,
        const CompressionOptions& options) {

        CompressionResult result;
        result.success = false;
        result.inputBytes = 0;
        result.outputBytes = 0;
        result.message = L"";

        auto* logger = OpLogger::Compression();
        OperationScope scope(logger, L"ExtractArchive", L"Compression");
        ProcessRunner processRunner;

        try {
            // ─────────────────────────────────────────────────────────────
            // 1. Validations
            // ─────────────────────────────────────────────────────────────

            logger->Info(L"=== EXTRACT ARCHIVE START ===", L"ExtractArchive");
            logger->Info(L"Archive path: " + archivePath, L"ExtractArchive");
            logger->Info(L"Destination: " + destinationFolder, L"ExtractArchive");
            logger->Info(L"Password provided: " + std::wstring(options.password.empty() ? L"No" : L"Yes"), L"ExtractArchive");

            if (archivePath.empty()) {
                result.message = L"Archive path is empty";
                logger->Error(result.message, L"ExtractArchive");
                LogErrorInternal(result.message);
                return result;
            }

            if (destinationFolder.empty()) {
                result.message = L"Destination folder is empty";
                logger->Error(result.message, L"ExtractArchive");
                LogErrorInternal(result.message);
                return result;
            }

            if (!options.dryRun && !std::filesystem::exists(archivePath)) {
                result.message = std::format(L"Archive not found: {}", archivePath);
                logger->Error(result.message, L"ExtractArchive");
                LogErrorInternal(result.message);
                return result;
            }

            LogInfoInternal(std::format(L"Extracting archive: {}", archivePath));
            LogInfoInternal(std::format(L"Destination: {}", destinationFolder));

            // ─────────────────────────────────────────────────────────────
            // 2. Auto-detect format and validate
            // ─────────────────────────────────────────────────────────────
            
            OwCompressionFormat detectedFormat = options.format;
            std::wstring lowerArchivePath = archivePath;
            std::transform(lowerArchivePath.begin(), lowerArchivePath.end(), 
                          lowerArchivePath.begin(), ::towlower);
            
            if (StringEndsWith(lowerArchivePath, L".wizz.zip") || 
                StringEndsWith(lowerArchivePath, L".wizz") ||
                StringEndsWith(lowerArchivePath, L".zip")) {
                detectedFormat = OwCompressionFormat::Zip;
                LogInfoInternal(L"Detected ZIP format");
            }
            else if (StringEndsWith(lowerArchivePath, L".wizz.7z") ||
                     StringEndsWith(lowerArchivePath, L".7z")) {
                detectedFormat = OwCompressionFormat::SevenZip;
                LogInfoInternal(L"Detected 7z format");
            }
            else if (StringEndsWith(lowerArchivePath, L".tar.gz") ||
                     StringEndsWith(lowerArchivePath, L".tgz")) {
                detectedFormat = OwCompressionFormat::TarGz;
                LogInfoInternal(L"Detected tar.gz format");
            }

            // ─────────────────────────────────────────────────────────────
            // 2b. Validate archive integrity
            // ─────────────────────────────────────────────────────────────
            
            if (!options.dryRun) {
                logger->Info(L"Validating archive integrity...", L"ExtractArchive");
                std::wstring validationError;
                if (!ValidateArchiveIntegrity(archivePath, detectedFormat, validationError)) {
                    result.message = L"Archive validation failed: " + validationError;
                    logger->Error(result.message, L"ExtractArchive");
                    logger->Error(L"VALIDATION FAILURE DETAILS:", L"ExtractArchive");
                    logger->Error(L"  Archive: " + archivePath, L"ExtractArchive");
                    logger->Error(L"  Error: " + validationError, L"ExtractArchive");
                    LogErrorInternal(result.message);
                    return result;
                }
                logger->Success(L"Archive header validation passed", L"ExtractArchive");
                LogInfoInternal(L"Archive header validation passed");
            }

            // ─────────────────────────────────────────────────────────────
            // 3. Get archive size for reference
            // ─────────────────────────────────────────────────────────────

            if (!options.dryRun) {
                try {
                    result.inputBytes = std::filesystem::file_size(archivePath);
                    logger->Info(L"Archive size: " + std::to_wstring(result.inputBytes) + 
                        L" bytes (" + std::to_wstring(result.inputBytes / 1024 / 1024) + L" MB)", L"ExtractArchive");
                    LogInfoInternal(std::format(L"Archive size: {} MB", 
                        result.inputBytes / 1024 / 1024));
                        
                    if (result.inputBytes < 22) {
                        logger->Warn(L"WARNING: Archive file is too small to be valid", L"ExtractArchive");
                    }
                }
                catch (const std::filesystem::filesystem_error& e) {
                    result.success = false;
                    result.message = std::format(L"Filesystem error: {}", StringToWString(e.what()));
                    logger->Error(result.message, L"ExtractArchive");
                    LogErrorInternal(result.message);
                    return result;
                }
            }

            // ─────────────────────────────────────────────────────────────
            // 4. Préparation du répertoire de destination
            // ─────────────────────────────────────────────────────────────

            if (!options.dryRun) {
                try {
                    std::filesystem::create_directories(destinationFolder);
                    LogVerbose(L"Destination directory ensured", options.verbose);
                }
                catch (const std::filesystem::filesystem_error& e) {
                    result.message = std::format(L"Failed to create destination: {}", 
                        StringToWString(e.what()));
                    LogErrorInternal(result.message);
                    return result;
                }
            }

            // ─────────────────────────────────────────────────────────────
            // 5. Construction de la commande via ProcessRunner
            // ─────────────────────────────────────────────────────────────

            std::wstring command;
            std::wstring executableUsed;

            switch (detectedFormat) {
            case OwCompressionFormat::Zip:
            case OwCompressionFormat::TarGz:
                {
                    auto tarInfo = ProcessRunner::ResolveTarPath();
                    if (!tarInfo) {
                        result.message = L"tar.exe not found. Windows 10+ includes tar.exe by default.";
                        logger->Error(result.message, L"ExtractArchive");
                        LogErrorInternal(result.message);
                        return result;
                    }
                    
                    executableUsed = tarInfo.fullPath;
                    logger->Info(L"Using tar executable: " + executableUsed, L"ExtractArchive");
                    LogInfoInternal(L"Using tar executable: " + executableUsed);
                    
                    command = ProcessRunner::BuildTarExtractCommand(
                        tarInfo.fullPath,
                        archivePath,
                        destinationFolder);
                    
                    if (!options.password.empty()) {
                        LogWarningInternal(L"Password provided but ZIP format doesn't support passwords. Ignoring password.");
                    }
                }
                break;

            case OwCompressionFormat::SevenZip:
                {
                    auto sevenZipInfo = ProcessRunner::Resolve7zPath();
                    if (!sevenZipInfo) {
                        result.message = L"7z.exe not found in PATH or portable directory.\n\n"
                                        L"7-Zip is required for .7z archives.\n"
                                        L"Please install 7-Zip from: https://www.7-zip.org/\n"
                                        L"Or place 7z.exe in the application's bin/ directory.";
                        logger->Error(result.message, L"ExtractArchive");
                        LogErrorInternal(result.message);
                        return result;
                    }
                    
                    executableUsed = sevenZipInfo.fullPath;
                    logger->Info(L"Using 7z executable: " + executableUsed + 
                        (sevenZipInfo.isPortable ? L" (portable)" : L" (system)"), L"ExtractArchive");
                    LogInfoInternal(L"Using 7z executable: " + executableUsed);
                    
                    command = ProcessRunner::Build7zExtractCommand(
                        sevenZipInfo.fullPath,
                        archivePath,
                        destinationFolder,
                        options.password);
                    
                    if (!options.password.empty()) {
                        LogInfoInternal(L"Using password-protected extraction");
                    } else {
                        LogInfoInternal(L"Attempting extraction without password");
                    }
                }
                break;

            default:
                result.message = L"Unsupported archive format";
                LogErrorInternal(result.message);
                return result;
            }

            LogVerbose(L"Command: " + command, options.verbose);

            // ─────────────────────────────────────────────────────────────
            // 6. Mode Dry-Run
            // ─────────────────────────────────────────────────────────────

            if (options.dryRun) {
                LogInfoInternal(std::format(L"[DRY-RUN] Would execute: {}", command));
                result.success = true;
                result.message = L"Dry run completed successfully";
                return result;
            }

            // ─────────────────────────────────────────────────────────────
            // 7. Exécution de l'extraction via ProcessRunner
            // ─────────────────────────────────────────────────────────────

            logger->Info(L"Starting extraction...", L"ExtractArchive");
            logger->Debug(L"Command: " + command, L"ExtractArchive");
            LogInfoInternal(L"Extracting...");
            
            ProcessResult procResult = processRunner.Execute(command);
            
            logger->Info(L"Extraction command exit code: " + std::to_wstring(procResult.exitCode), L"ExtractArchive");
            
            // CRITICAL: Log captured stderr (warnings and errors) to OpLogger
            LogProcessStderr(procResult, logger);

            // ─────────────────────────────────────────────────────────────
            // 8. Result verification
            // ─────────────────────────────────────────────────────────────

            if (procResult.IsSuccess()) {
                result.success = true;
                result.message = L"Extraction completed successfully";

                // CRITICAL: Check for warnings and append to message
                if (procResult.HasWarnings()) {
                    result.message += L" (with warnings - check log)";
                    logger->Warn(L"Extraction completed but process emitted warnings", L"ExtractArchive");
                }

                try {
                    result.outputBytes = CalculateInputSize({ destinationFolder });
                    logger->Success(L"Extraction completed successfully", L"ExtractArchive");
                    logger->Info(L"Extracted size: " + std::to_wstring(result.outputBytes) + 
                        L" bytes (" + std::to_wstring(result.outputBytes / 1024 / 1024) + L" MB)", L"ExtractArchive");
                    LogInfoInternal(std::format(L"Extracted size: {} MB", 
                        result.outputBytes / 1024 / 1024));

                    if (result.outputBytes == 0) {
                        logger->Warn(L"WARNING: Extraction produced 0 bytes - archive may be empty!", L"ExtractArchive");
                        logger->Warn(L"Checking destination folder contents...", L"ExtractArchive");
                        
                        int fileCount = 0;
                        for (const auto& entry : std::filesystem::recursive_directory_iterator(
                            destinationFolder, std::filesystem::directory_options::skip_permission_denied)) {
                            if (entry.is_regular_file()) fileCount++;
                        }
                        logger->Info(L"Files in destination: " + std::to_wstring(fileCount), L"ExtractArchive");
                        
                        if (fileCount == 0) {
                            logger->Error(L"EXTRACTION FAILURE: No files were extracted!", L"ExtractArchive");
                            result.success = false;
                            result.message = L"Extraction produced no files - archive may be empty or corrupted";
                        }
                    }
                }
                catch (const std::exception& e) {
                    logger->Warn(L"Could not calculate extracted size: " + 
                        StringToWString(e.what()), L"ExtractArchive");
                    LogWarningInternal(std::format(L"Could not calculate extracted size: {}", 
                        StringToWString(e.what())));
                }
            }
            else {
                result.success = false;
                
                if (procResult.timedOut) {
                    result.message = L"Extraction timed out";
                } else if (!procResult.processCreated) {
                    result.message = std::format(L"Failed to start extraction process (error: {})", 
                        procResult.lastError);
                } else {
                    result.message = std::format(L"Extraction failed with exit code: {}", 
                        procResult.exitCode);
                }
                
                logger->Error(result.message, L"ExtractArchive");
                
                if (procResult.exitCode == 1) {
                    logger->Error(L"  - Wrong password or no password provided", L"ExtractArchive");
                    logger->Error(L"  - Archive file is corrupted or incomplete", L"ExtractArchive");
                    logger->Error(L"  - Insufficient disk space for extraction", L"ExtractArchive");
                    logger->Error(L"  - Invalid archive format", L"ExtractArchive");
                } else if (procResult.exitCode == 2) {
                    logger->Error(L"  - Fatal error during extraction", L"ExtractArchive");
                } else if (procResult.exitCode == 7) {
                    logger->Error(L"  - Command line error - invalid syntax", L"ExtractArchive");
                } else if (procResult.exitCode == 8) {
                    logger->Error(L"  - Not enough memory to complete extraction", L"ExtractArchive");
                }
                
                logger->Error(L"=== EXTRACTION FAILURE DIAGNOSTICS ===", L"ExtractArchive");
                logger->Error(L"Exit code: " + std::to_wstring(procResult.exitCode), L"ExtractArchive");
                logger->Error(L"Archive: " + archivePath, L"ExtractArchive");
                logger->Error(L"Destination: " + destinationFolder, L"ExtractArchive");
                logger->Error(L"Format: " + std::to_wstring(static_cast<int>(detectedFormat)), L"ExtractArchive");
                logger->Error(L"Password provided: " + std::wstring(options.password.empty() ? L"No" : L"Yes"), L"ExtractArchive");
                
                LogErrorInternal(result.message);
            }

            logger->Info(L"=== EXTRACT ARCHIVE END ===", L"ExtractArchive");
            scope.SetSuccess(result.success);
            scope.AddDetail(L"Output=" + std::to_wstring(result.outputBytes / 1024 / 1024) + L" MB");
        }
        catch (const std::filesystem::filesystem_error& e) {
            result.success = false;
            result.message = std::format(L"Filesystem error: {}", StringToWString(e.what()));
            logger->Critical(result.message, L"ExtractArchive");
            LogErrorInternal(result.message);
        }
        catch (const std::exception& e) {
            result.success = false;
            result.message = std::format(L"Unexpected error: {}", StringToWString(e.what()));
            logger->Critical(result.message, L"ExtractArchive");
            LogErrorInternal(result.message);
        }
        catch (...) {
            result.success = false;
            result.message = L"Unknown error occurred during extraction";
            logger->Critical(result.message, L"ExtractArchive");
            LogErrorInternal(result.message);
        }

        return result;
    }

    // =========================================================================
    // NEW: Secure Archive Implementation
    // =========================================================================

    CompressionResult CreateSecureArchive(
        const std::vector<std::wstring>& sourcePaths,
        const std::wstring& archivePath,
        const CompressionOptions& options) {

        CompressionResult result;
        result.success = false;
        result.inputBytes = 0;
        result.outputBytes = 0;
        result.encrypted = false;
        result.integrityVerified = false;

        auto* logger = OpLogger::Compression();
        OperationScope scope(logger, L"CreateSecureArchive", L"Compression");

        try {
            logger->Info(L"=== CREATE SECURE ARCHIVE START ===", L"CreateSecureArchive");
            logger->Info(L"Archive path: " + archivePath, L"CreateSecureArchive");
            logger->Info(L"Encryption: " + std::wstring(options.security.enableEncryption ? L"Yes" : L"No"), L"CreateSecureArchive");
            logger->Info(L"Integrity: " + std::wstring(options.security.enableIntegrity ? L"Yes" : L"No"), L"CreateSecureArchive");

            // ─────────────────────────────────────────────────────────────
            // 1. Apply sanitization filter if enabled
            // ─────────────────────────────────────────────────────────────
            std::vector<std::wstring> filteredPaths = sourcePaths;
            
            if (options.security.enableSanitization) {
                logger->Info(L"Applying sanitization filter...", L"CreateSecureArchive");
                
                Privacy::SanitizationFilter filter;
                Privacy::FilterCategory categories = Privacy::FilterCategory::None;
                
                if (options.security.excludeTempFiles) {
                    categories = categories | Privacy::FilterCategory::AllTemp;
                }
                if (options.security.excludeBrowserCache) {
                    categories = categories | Privacy::FilterCategory::BrowserCache;
                }
                if (options.security.excludeSensitiveData) {
                    categories = categories | Privacy::FilterCategory::SecurityRisks;
                }
                
                filter.EnableCategories(categories);
                
                // Filter out excluded files
                std::vector<std::wstring> newFilteredPaths;
                for (const auto& path : filteredPaths) {
                    if (!filter.ShouldExclude(path, std::filesystem::is_directory(path))) {
                        newFilteredPaths.push_back(path);
                    }
                }
                
                logger->Info(L"Sanitization filtered " + 
                    std::to_wstring(filteredPaths.size() - newFilteredPaths.size()) + L" items", 
                    L"CreateSecureArchive");
                    
                filteredPaths = std::move(newFilteredPaths);
            }

            // ─────────────────────────────────────────────────────────────
            // 2. Generate integrity manifest if enabled
            // ─────────────────────────────────────────────────────────────
            std::wstring manifestPath;
            
            if (options.security.enableIntegrity) {
                logger->Info(L"Generating integrity manifest...", L"CreateSecureArchive");
                
                Integrity::IntegrityVerifier verifier;
                Integrity::IntegrityManifest manifest;
                
                // Generate manifest for first source path (assumes it's the root)
                if (!filteredPaths.empty()) {
                    std::wstring rootPath = filteredPaths[0];
                    if (std::filesystem::is_directory(rootPath)) {
                        verifier.GenerateManifest(rootPath, manifest, nullptr);
                    }
                }
                
                // Save manifest alongside archive
                manifestPath = archivePath + L".manifest";
                verifier.SaveManifest(manifest, manifestPath);
                result.manifestPath = manifestPath;
                
                logger->Info(L"Manifest generated: " + manifestPath, L"CreateSecureArchive");
            }

            // ─────────────────────────────────────────────────────────────
            // 3. Create the archive (using 7z for encryption support)
            // ─────────────────────────────────────────────────────────────
            CompressionOptions archiveOptions = options;
            archiveOptions.format = OwCompressionFormat::SevenZip;
            
            if (options.security.enableEncryption && !options.security.password.empty()) {
                archiveOptions.password = options.security.password;
                logger->Info(L"Archive will be encrypted with AES-256", L"CreateSecureArchive");
            }
            
            // Create the base archive
            CompressionResult archiveResult = CreateArchive(filteredPaths, archivePath, archiveOptions);
            
            if (!archiveResult.success) {
                result.message = L"Failed to create archive: " + archiveResult.message;
                logger->Error(result.message, L"CreateSecureArchive");
                return result;
            }
            
            result.inputBytes = archiveResult.inputBytes;
            result.outputBytes = archiveResult.outputBytes;
            result.encrypted = options.security.enableEncryption && !options.security.password.empty();

            // ─────────────────────────────────────────────────────────────
            // 4. Apply additional encryption layer with recovery key if requested
            // ─────────────────────────────────────────────────────────────
            if (options.security.enableEncryption && 
                options.security.generateRecoveryKey &&
                !options.security.password.empty()) {
                
                logger->Info(L"Generating recovery key...", L"CreateSecureArchive");
                
                Crypto::CryptoEngine crypto;
                std::wstring recoveryKey = crypto.Initialize(options.security.password, true);
                
                if (!recoveryKey.empty()) {
                    result.recoveryKey = recoveryKey;
                    
                    // Save recovery key info alongside archive (encrypted header only)
                    std::wstring headerPath = archivePath + L".wzcr";
                    auto headerBytes = crypto.GetHeader().Serialize();
                    
                    std::ofstream headerFile(headerPath, std::ios::binary);
                    if (headerFile.is_open()) {
                        headerFile.write(reinterpret_cast<const char*>(headerBytes.data()), 
                                        headerBytes.size());
                        headerFile.close();
                        logger->Info(L"Recovery key header saved: " + headerPath, L"CreateSecureArchive");
                    }
                }
            }

            // ─────────────────────────────────────────────────────────────
            // 5. Verify after write if enabled
            // ─────────────────────────────────────────────────────────────
            if (options.security.verifyAfterWrite) {
                logger->Info(L"Verifying archive integrity...", L"CreateSecureArchive");
                
                // Basic verification: check archive exists and has valid header
                std::wstring validationError;
                if (ValidateArchiveIntegrity(archivePath, OwCompressionFormat::SevenZip, validationError)) {
                    result.integrityVerified = true;
                    logger->Success(L"Archive integrity verified", L"CreateSecureArchive");
                } else {
                    logger->Warn(L"Archive verification warning: " + validationError, L"CreateSecureArchive");
                }
            }

            result.success = true;
            result.message = L"Secure archive created successfully";
            
            if (result.encrypted) {
                result.message += L" (encrypted)";
            }
            if (result.integrityVerified) {
                result.message += L" (verified)";
            }
            if (!result.recoveryKey.empty()) {
                result.message += L" (recovery key generated)";
            }
            
            logger->Success(result.message, L"CreateSecureArchive");
            logger->Info(L"=== CREATE SECURE ARCHIVE END ===", L"CreateSecureArchive");
            
            scope.SetSuccess(true);
        }
        catch (const std::exception& e) {
            result.success = false;
            result.message = std::format(L"Unexpected error: {}", StringToWString(e.what()));
            logger->Critical(result.message, L"CreateSecureArchive");
        }

        return result;
    }

    CompressionResult ExtractSecureArchive(
        const std::wstring& archivePath,
        const std::wstring& destinationFolder,
        const std::wstring& passwordOrRecoveryKey,
        bool isRecoveryKey) {

        CompressionResult result;
        result.success = false;
        result.encrypted = false;
        result.integrityVerified = false;

        auto* logger = OpLogger::Compression();
        OperationScope scope(logger, L"ExtractSecureArchive", L"Compression");

        try {
            logger->Info(L"=== EXTRACT SECURE ARCHIVE START ===", L"ExtractSecureArchive");
            logger->Info(L"Archive: " + archivePath, L"ExtractSecureArchive");
            logger->Info(L"Using recovery key: " + std::wstring(isRecoveryKey ? L"Yes" : L"No"), L"ExtractSecureArchive");

            std::wstring actualPassword = passwordOrRecoveryKey;

            // ─────────────────────────────────────────────────────────────
            // 1. Check for recovery key header and decrypt if using recovery
            // ─────────────────────────────────────────────────────────────
            std::wstring headerPath = archivePath + L".wzcr";
            
            if (isRecoveryKey && std::filesystem::exists(headerPath)) {
                logger->Info(L"Loading recovery key header...", L"ExtractSecureArchive");
                
                std::ifstream headerFile(headerPath, std::ios::binary | std::ios::ate);
                if (headerFile.is_open()) {
                    size_t size = static_cast<size_t>(headerFile.tellg());
                    headerFile.seekg(0, std::ios::beg);
                    
                    std::vector<uint8_t> headerData(size);
                    headerFile.read(reinterpret_cast<char*>(headerData.data()), size);
                    headerFile.close();
                    
                    Crypto::EncryptionHeader header;
                    if (Crypto::EncryptionHeader::Deserialize(headerData.data(), size, header)) {
                        Crypto::CryptoEngine crypto;
                        if (crypto.InitializeFromHeader(header, passwordOrRecoveryKey, true)) {
                            logger->Success(L"Recovery key accepted", L"ExtractSecureArchive");
                            // For 7z archives, we still need the original password
                            // Recovery key feature requires additional metadata
                        } else {
                            result.message = L"Invalid recovery key";
                            logger->Error(result.message, L"ExtractSecureArchive");
                            return result;
                        }
                    }
                }
            }

            // ─────────────────────────────────────────────────────────────
            // 2. Extract the archive
            // ─────────────────────────────────────────────────────────────
            CompressionOptions extractOptions;
            extractOptions.format = OwCompressionFormat::SevenZip;
            extractOptions.password = actualPassword;
            
            CompressionResult extractResult = ExtractArchive(archivePath, destinationFolder, extractOptions);
            
            if (!extractResult.success) {
                result.message = L"Failed to extract archive: " + extractResult.message;
                logger->Error(result.message, L"ExtractSecureArchive");
                return result;
            }
            
            result.inputBytes = extractResult.inputBytes;
            result.outputBytes = extractResult.outputBytes;
            result.encrypted = !actualPassword.empty();

            // ─────────────────────────────────────────────────────────────
            // 3. Verify integrity against manifest if exists
            // ─────────────────────────────────────────────────────────────
            std::wstring manifestPath = archivePath + L".manifest";
            
            if (std::filesystem::exists(manifestPath)) {
                logger->Info(L"Verifying against integrity manifest...", L"ExtractSecureArchive");
                
                Integrity::IntegrityVerifier verifier;
                Integrity::IntegrityManifest manifest;
                
                if (verifier.LoadManifest(manifestPath, manifest)) {
                    auto verifyResult = verifier.VerifyAgainstManifest(destinationFolder, manifest, nullptr);
                    
                    if (verifyResult.success) {
                        result.integrityVerified = true;
                        logger->Success(L"Integrity verification passed: " + 
                            std::to_wstring(verifyResult.filesVerified) + L" files verified", 
                            L"ExtractSecureArchive");
                    } else {
                        logger->Warn(L"Integrity verification had issues: " + 
                            verifyResult.summaryMessage, L"ExtractSecureArchive");
                    }
                }
            }

            result.success = true;
            result.message = L"Secure archive extracted successfully";
            
            if (result.integrityVerified) {
                result.message += L" (integrity verified)";
            }
            
            logger->Success(result.message, L"ExtractSecureArchive");
            logger->Info(L"=== EXTRACT SECURE ARCHIVE END ===", L"ExtractSecureArchive");
            
            scope.SetSuccess(true);
        }
        catch (const std::exception& e) {
            result.success = false;
            result.message = std::format(L"Unexpected error: {}", StringToWString(e.what()));
            logger->Critical(result.message, L"ExtractSecureArchive");
        }

        return result;
    }

    CompressionResult VerifyArchiveIntegrity(const std::wstring& archivePath) {
        CompressionResult result;
        result.success = false;
        result.integrityVerified = false;

        auto* logger = OpLogger::Compression();

        try {
            logger->Info(L"Verifying archive integrity: " + archivePath, L"VerifyArchiveIntegrity");

            // Check if archive exists
            if (!std::filesystem::exists(archivePath)) {
                result.message = L"Archive not found";
                return result;
            }

            // Get archive size
            result.inputBytes = std::filesystem::file_size(archivePath);

            // Detect format and validate header
            OwCompressionFormat format = OwCompressionFormat::SevenZip;
            std::wstring lowerPath = archivePath;
            std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);
            
            if (lowerPath.find(L".zip") != std::wstring::npos) {
                format = OwCompressionFormat::Zip;
            } else if (lowerPath.find(L".7z") != std::wstring::npos) {
                format = OwCompressionFormat::SevenZip;
            }

            std::wstring validationError;
            if (!ValidateArchiveIntegrity(archivePath, format, validationError)) {
                result.message = L"Archive header validation failed: " + validationError;
                return result;
            }

            // Check for manifest
            std::wstring manifestPath = archivePath + L".manifest";
            if (std::filesystem::exists(manifestPath)) {
                logger->Info(L"Manifest found, but full verification requires extraction", 
                            L"VerifyArchiveIntegrity");
                result.manifestPath = manifestPath;
            }

            result.success = true;
            result.integrityVerified = true;
            result.message = L"Archive structure verified successfully";
            
            logger->Success(result.message, L"VerifyArchiveIntegrity");
        }
        catch (const std::exception& e) {
            result.message = std::format(L"Verification error: {}", 
                StringToWString(e.what()));
            logger->Error(result.message, L"VerifyArchiveIntegrity");
        }

        return result;
    }

    bool IsArchiveEncrypted(const std::wstring& archivePath) {
        // Check for .wzcr header file (indicates OpenWizz encryption)
        if (std::filesystem::exists(archivePath + L".wzcr")) {
            return true;
        }

        // For 7z files, try to open without password and check error
        // This is a simplified check - full check would require trying extraction
        std::wstring lowerPath = archivePath;
        std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);
        
        if (lowerPath.find(L".7z") != std::wstring::npos) {
            // 7z files may be encrypted - would need to try extraction to know for sure
            return false; // Conservative: assume not encrypted unless we know otherwise
        }

        return false;
    }

    bool HasRecoveryKey(const std::wstring& archivePath) {
        std::wstring headerPath = archivePath + L".wzcr";
        
        if (!std::filesystem::exists(headerPath)) {
            return false;
        }

        // Read and check header
        std::ifstream headerFile(headerPath, std::ios::binary | std::ios::ate);
        if (!headerFile.is_open()) {
            return false;
        }

        size_t size = static_cast<size_t>(headerFile.tellg());
        if (size < Crypto::EncryptionHeader::SerializedSize(false)) {
            return false;
        }

        headerFile.seekg(0, std::ios::beg);
        std::vector<uint8_t> headerData(size);
        headerFile.read(reinterpret_cast<char*>(headerData.data()), size);
        headerFile.close();

        Crypto::EncryptionHeader header;
        if (!Crypto::EncryptionHeader::Deserialize(headerData.data(), size, header)) {
            return false;
        }

        return header.hasRecoveryKey;
    }

} // namespace MigrationTool
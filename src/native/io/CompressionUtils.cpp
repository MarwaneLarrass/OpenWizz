// ============================================================================
// CompressionUtils.cpp
// Utility functions for compression module
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#include "../include/CompressionUtils.hpp"
#include "../include/Compression.hpp"
#include "../include/ProcessRunner.hpp"
#include <windows.h>
#include <winioctl.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <format>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <filesystem>

namespace MigrationTool {

    // =========================================================================
    // Constants
    // =========================================================================

    const wchar_t LOG_PREFIX_INFO[] = L"[COMPRESSION]";
    const wchar_t LOG_PREFIX_ERROR[] = L"[COMPRESSION-ERROR]";
    const wchar_t LOG_PREFIX_WARNING[] = L"[COMPRESSION-WARN]";

    // =========================================================================
    // String Conversion
    // =========================================================================

    std::wstring StringToWString(const std::string& str) {
        if (str.empty()) return std::wstring();

        // Try UTF-8 first (for proper UTF-8 encoded strings)
        int sizeNeeded = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, str.c_str(),
            static_cast<int>(str.size()), NULL, 0);
        
        // If UTF-8 conversion fails, the string might be in system ANSI codepage
        // (e.g., from std::exception::what() with French accents)
        if (sizeNeeded <= 0) {
            // Fall back to system ANSI codepage (CP_ACP) for exception messages
            sizeNeeded = MultiByteToWideChar(CP_ACP, 0, str.c_str(),
                static_cast<int>(str.size()), NULL, 0);
            if (sizeNeeded <= 0) return std::wstring();

            std::wstring result(static_cast<size_t>(sizeNeeded), L'\0');
            MultiByteToWideChar(CP_ACP, 0, str.c_str(),
                static_cast<int>(str.size()), &result[0], sizeNeeded);
            return result;
        }

        std::wstring result(static_cast<size_t>(sizeNeeded), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, str.c_str(),
            static_cast<int>(str.size()), &result[0], sizeNeeded);
        return result;
    }

    bool StringEndsWith(const std::wstring& str, const std::wstring& suffix) noexcept {
        if (suffix.size() > str.size()) return false;
        return str.compare(str.size() - suffix.size(), suffix.size(), suffix) == 0;
    }

    // =========================================================================
    // Logging Functions
    // =========================================================================

    void LogInfoInternal(const std::wstring& msg) {
        // Only write to console if NOT running in a test harness.
        // Concurrent wcout writes from worker threads vs. main thread
        // cause pipe deadlocks when stdout is redirected.
        if (OpLogger::IsInitialized()) {
            OpLogger::Compression()->Info(msg, L"Compression");
        } else {
            std::wcout << LOG_PREFIX_INFO << L" " << msg << std::endl;
        }
    }

    void LogWarningInternal(const std::wstring& msg) {
        if (OpLogger::IsInitialized()) {
            OpLogger::Compression()->Warn(msg, L"Compression");
        } else {
            std::wcout << LOG_PREFIX_WARNING << L" " << msg << std::endl;
        }
    }

    void LogErrorInternal(const std::wstring& msg) {
        if (OpLogger::IsInitialized()) {
            OpLogger::Compression()->Error(msg, L"Compression");
        } else {
            std::wcerr << LOG_PREFIX_ERROR << L" " << msg << std::endl;
        }
    }

    void LogVerbose(const std::wstring& msg, bool verbose) {
        if (verbose) {
            if (OpLogger::IsInitialized()) {
                OpLogger::Compression()->Debug(msg, L"Compression");
            } else {
                std::wcout << std::format(L"{} [VERBOSE] {}", LOG_PREFIX_INFO, msg) << std::endl;
            }
        }
    }

    void LogProcessStderr(const ProcessResult& result, IOperationLogger* logger) {
        if (result.stderrData.empty()) return;
        
        std::wstring stderrWide = ProcessRunner::Utf8ToWide(result.stderrData);
        
        std::wstringstream ss(stderrWide);
        std::wstring line;
        while (std::getline(ss, line)) {
            size_t start = line.find_first_not_of(L" \t\r\n");
            size_t end = line.find_last_not_of(L" \t\r\n");
            if (start != std::wstring::npos && end != std::wstring::npos) {
                line = line.substr(start, end - start + 1);
            }
            
            if (!line.empty()) {
                if (result.IsSuccess()) {
                    if (logger) {
                        logger->Warn(L"[STDERR] " + line, L"Compression");
                    }
                    std::wcout << LOG_PREFIX_WARNING << L" [STDERR] " << line << std::endl;
                } else {
                    if (logger) {
                        logger->Error(L"[STDERR] " + line, L"Compression");
                    }
                    std::wcerr << LOG_PREFIX_ERROR << L" [STDERR] " << line << std::endl;
                }
            }
        }
    }

    // =========================================================================
    // Temporary File Management
    // =========================================================================

    TemporaryFile::TemporaryFile(const std::wstring& path)
        : m_path(path), m_shouldDelete(true) {
    }

    TemporaryFile::~TemporaryFile() {
        if (m_shouldDelete && !m_path.empty()) {
            DeleteFileW(m_path.c_str());
        }
    }

    std::wstring GetTempFilePath(const std::wstring& prefix) {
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

    std::wstring CreateFileList(const std::vector<std::wstring>& sourcePaths, bool verbose) {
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
            throw std::runtime_error(std::string("Failed to create file list: ") + e.what());
        }

        return listFilePath;
    }

    // =========================================================================
    // Size Calculation Functions
    // =========================================================================

    DiskType DetectDiskTypeForPath(const wchar_t* path) {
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

    uint64_t FastCalculateDirectorySize(const std::wstring& path) {
        uint64_t totalSize = 0;
        
        WIN32_FIND_DATAW findData;
        std::wstring searchPath = path + L"\\*";
        
        HANDLE hFind = FindFirstFileExW(
            searchPath.c_str(),
            FindExInfoBasic,
            &findData,
            FindExSearchNameMatch,
            nullptr,
            FIND_FIRST_EX_LARGE_FETCH);
        
        if (hFind == INVALID_HANDLE_VALUE) {
            return 0;
        }
        
        std::vector<std::wstring> subdirs;
        subdirs.reserve(32);
        
        uint64_t localSize = 0;
        
        do {
            if (findData.cFileName[0] == L'.') {
                if (findData.cFileName[1] == L'\0') continue;
                if (findData.cFileName[1] == L'.' && findData.cFileName[2] == L'\0') continue;
            }
            
            if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                    subdirs.emplace_back(path + L"\\" + findData.cFileName);
                }
            } else {
                localSize += (static_cast<uint64_t>(findData.nFileSizeHigh) << 32) | 
                            findData.nFileSizeLow;
            }
        } while (FindNextFileW(hFind, &findData));
        
        FindClose(hFind);
        
        totalSize = localSize;
        
        for (const auto& subdir : subdirs) {
            totalSize += FastCalculateDirectorySize(subdir);
        }
        
        return totalSize;
    }

    // Parallel scan context
    struct ParallelScanContext {
        std::atomic<uint64_t> totalSize{0};
        std::atomic<int32_t> pendingTasks{0};
        std::mutex completionMutex;
        std::condition_variable completionCV;
    };

    uint64_t FastCalculateDirectorySizeParallel(const std::wstring& path) {
        ParallelScanContext ctx;
        ctx.pendingTasks.store(1, std::memory_order_release);
        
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
                        while (!done.load() && workQueue.empty()) {
                            queueCV.wait_for(lock, std::chrono::milliseconds(10));
                        }
                        
                        if (done.load() && workQueue.empty()) return;
                        if (workQueue.empty()) continue;
                        
                        currentPath = std::move(workQueue.front());
                        workQueue.pop();
                    }
                    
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
        
        queueCV.notify_all();
        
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

    uint64_t CalculateInputSize(const std::vector<std::wstring>& sourcePaths) {
        uint64_t totalSize = 0;

        DiskType diskType = DiskType::SSD;
        if (!sourcePaths.empty()) {
            diskType = DetectDiskTypeForPath(sourcePaths[0].c_str());
        }
        
        bool useParallel = (diskType == DiskType::SSD || diskType == DiskType::NVMe);

        for (const auto& path : sourcePaths) {
            DWORD attrs = GetFileAttributesW(path.c_str());
            if (attrs == INVALID_FILE_ATTRIBUTES) {
                continue;
            }

            if (attrs & FILE_ATTRIBUTE_DIRECTORY) {
                if (useParallel) {
                    totalSize += FastCalculateDirectorySizeParallel(path);
                } else {
                    totalSize += FastCalculateDirectorySize(path);
                }
            }
            else {
                WIN32_FILE_ATTRIBUTE_DATA fileData;
                if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fileData)) {
                    totalSize += (static_cast<uint64_t>(fileData.nFileSizeHigh) << 32) | 
                                fileData.nFileSizeLow;
                }
            }
        }

        return totalSize;
    }

    // =========================================================================
    // Path Validation
    // =========================================================================

    std::vector<std::wstring> ValidateSourcePaths(const std::vector<std::wstring>& sourcePaths) {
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

    bool ValidateArchivePath(const std::wstring& archivePath, OwCompressionFormat format) {
        if (archivePath.empty()) {
            LogErrorInternal(L"Archive path is empty");
            return false;
        }

        switch (format) {
        case OwCompressionFormat::WizzFolder:
            // Folder format - just check path is valid
            break;
            
        case OwCompressionFormat::WizzSecure:
            if (!StringEndsWith(archivePath, L".wizz.zst") &&
                !StringEndsWith(archivePath, L".zst")) {
                LogWarningInternal(L"Archive path should end with .wizz.zst for WizzSecure format");
            }
            break;
        }

        return true;
    }

} // namespace MigrationTool

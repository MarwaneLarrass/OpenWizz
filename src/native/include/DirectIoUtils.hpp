// ============================================================================
// DirectIoUtils.hpp
// Direct I/O Utilities for High-Performance File Operations
// OpenWizz Profile Migration Tool
//
// Features:
// - Sector-aligned buffer management
// - FILE_FLAG_NO_BUFFERING support
// - Automatic I/O strategy selection
// - Volume sector size detection
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include "Common.hpp"
#include "ZstdStream.hpp"
#include <span>
#include <memory>
#include <windows.h>

namespace MigrationTool {

// ============================================================================
// Constants
// ============================================================================

namespace DirectIo {
    constexpr size_t DEFAULT_SECTOR_SIZE = 4096;
    constexpr size_t MIN_SECTOR_SIZE = 512;
    constexpr size_t MAX_SECTOR_SIZE = 4096;
    
    constexpr size_t SMALL_FILE_THRESHOLD = 1024 * 1024;           // 1 MB
    constexpr size_t LARGE_FILE_THRESHOLD = 100 * 1024 * 1024ULL;  // 100 MB
    
    constexpr size_t BUFFERED_BUFFER_SIZE = 256 * 1024;            // 256 KB
    constexpr size_t DIRECT_BUFFER_SIZE = 8 * 1024 * 1024;         // 8 MB
    constexpr size_t MMAP_VIEW_SIZE = 1024 * 1024 * 1024ULL;       // 1 GB views
}

// ============================================================================
// I/O Strategy
// ============================================================================

enum class IoStrategy {
    Buffered,       // Standard buffered I/O for small files
    DirectIo,       // FILE_FLAG_NO_BUFFERING for medium-large files
    MemoryMapped    // Memory-mapped I/O for very large files
};

/// <summary>
/// Determine optimal I/O strategy for given file size
/// </summary>
inline IoStrategy DetermineIoStrategy(uint64_t fileSize) noexcept {
    if (fileSize >= DirectIo::LARGE_FILE_THRESHOLD) {
        return IoStrategy::MemoryMapped;
    }
    if (fileSize >= DirectIo::SMALL_FILE_THRESHOLD) {
        return IoStrategy::DirectIo;
    }
    return IoStrategy::Buffered;
}

// ============================================================================
// Volume Sector Info
// ============================================================================

struct VolumeSectorInfo {
    size_t sectorSize = DirectIo::DEFAULT_SECTOR_SIZE;
    size_t clusterSize = 0;
    bool isNvme = false;
    bool isSsd = false;
    bool isRemote = false;
    
    /// <summary>
    /// Get optimal buffer size for this volume
    /// </summary>
    [[nodiscard]] size_t GetOptimalBufferSize(IoStrategy strategy) const noexcept {
        switch (strategy) {
            case IoStrategy::Buffered:
                return DirectIo::BUFFERED_BUFFER_SIZE;
            case IoStrategy::DirectIo:
                // NVMe can handle larger buffers
                return isNvme ? DirectIo::DIRECT_BUFFER_SIZE * 2 
                              : DirectIo::DIRECT_BUFFER_SIZE;
            case IoStrategy::MemoryMapped:
                return DirectIo::MMAP_VIEW_SIZE;
        }
        return DirectIo::BUFFERED_BUFFER_SIZE;
    }
};

/// <summary>
/// Get sector information for a volume
/// </summary>
[[nodiscard]] inline VolumeSectorInfo GetVolumeSectorInfo(const std::wstring& path) noexcept {
    VolumeSectorInfo info;
    
    if (path.empty()) return info;
    
    // Handle UNC paths
    if (path.length() >= 2 && path[0] == L'\\' && path[1] == L'\\') {
        info.isRemote = true;
        return info;
    }
    
    // Get root path
    wchar_t rootPath[4] = { path[0], L':', L'\\', L'\0' };
    
    // Check drive type
    UINT driveType = GetDriveTypeW(rootPath);
    info.isRemote = (driveType == DRIVE_REMOTE);
    
    // Get sector size
    DWORD sectorsPerCluster, bytesPerSector, freeClusters, totalClusters;
    if (GetDiskFreeSpaceW(rootPath, &sectorsPerCluster, &bytesPerSector, 
                          &freeClusters, &totalClusters)) {
        info.sectorSize = bytesPerSector;
        info.clusterSize = static_cast<size_t>(sectorsPerCluster) * bytesPerSector;
    }
    
    // Detect SSD/NVMe
    if (driveType == DRIVE_FIXED && path.length() >= 1) {
        wchar_t physicalDrive[16];
        swprintf_s(physicalDrive, L"\\\\.\\%c:", path[0]);
        
        HANDLE hDevice = CreateFileW(physicalDrive, 0,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr, OPEN_EXISTING, 0, nullptr);
        
        if (hDevice != INVALID_HANDLE_VALUE) {
            // Query seek penalty (HDD vs SSD)
            STORAGE_PROPERTY_QUERY query = {};
            query.PropertyId = StorageDeviceSeekPenaltyProperty;
            query.QueryType = PropertyStandardQuery;
            
            DEVICE_SEEK_PENALTY_DESCRIPTOR seekPenalty = {};
            DWORD bytesReturned = 0;
            
            if (DeviceIoControl(hDevice, IOCTL_STORAGE_QUERY_PROPERTY,
                &query, sizeof(query), &seekPenalty, sizeof(seekPenalty),
                &bytesReturned, nullptr)) {
                info.isSsd = !seekPenalty.IncursSeekPenalty;
            }
            
            // Query for NVMe
            query.PropertyId = StorageAdapterProtocolSpecificProperty;
            STORAGE_PROTOCOL_SPECIFIC_DATA protocolData = {};
            protocolData.ProtocolType = ProtocolTypeNvme;
            
            // Simplified NVMe detection
            if (info.isSsd) {
                // Heuristic: Modern NVMe drives typically have 4KB sectors
                info.isNvme = (info.sectorSize >= 4096);
            }
            
            CloseHandle(hDevice);
        }
    }
    
    return info;
}

// ============================================================================
// Direct I/O File Handle
// ============================================================================

class DirectIoFile {
public:
    DirectIoFile() = default;
    ~DirectIoFile() { Close(); }
    
    // Move-only
    DirectIoFile(const DirectIoFile&) = delete;
    DirectIoFile& operator=(const DirectIoFile&) = delete;
    DirectIoFile(DirectIoFile&& other) noexcept;
    DirectIoFile& operator=(DirectIoFile&& other) noexcept;
    
    /// <summary>
    /// Open file for reading with Direct I/O if size >= threshold
    /// </summary>
    [[nodiscard]] bool OpenRead(
        const std::wstring& path,
        uint64_t fileSize,
        bool forceDirectIo = false);
    
    /// <summary>
    /// Create file for writing with Direct I/O if size >= threshold
    /// </summary>
    [[nodiscard]] bool OpenWrite(
        const std::wstring& path,
        uint64_t fileSize,
        bool forceDirectIo = false);
    
    /// <summary>
    /// Close the file
    /// </summary>
    void Close();
    
    /// <summary>
    /// Read into aligned buffer
    /// For Direct I/O, buffer must be sector-aligned and size must be multiple of sector
    /// </summary>
    [[nodiscard]] size_t Read(std::span<std::byte> buffer, uint64_t offset);
    
    /// <summary>
    /// Write from aligned buffer
    /// </summary>
    [[nodiscard]] size_t Write(std::span<const std::byte> buffer, uint64_t offset);
    
    /// <summary>
    /// Set final file size (important after Direct I/O which may have written aligned)
    /// </summary>
    bool SetFinalSize(uint64_t size);
    
    // Properties
    [[nodiscard]] bool IsOpen() const noexcept { return m_handle != INVALID_HANDLE_VALUE; }
    [[nodiscard]] bool IsDirectIo() const noexcept { return m_directIo; }
    [[nodiscard]] size_t GetSectorSize() const noexcept { return m_sectorSize; }
    [[nodiscard]] uint64_t GetFileSize() const noexcept { return m_fileSize; }
    [[nodiscard]] HANDLE GetHandle() const noexcept { return m_handle; }
    
    /// <summary>
    /// Round size up to sector alignment
    /// </summary>
    [[nodiscard]] size_t AlignUp(size_t size) const noexcept {
        return (size + m_sectorSize - 1) & ~(m_sectorSize - 1);
    }
    
    /// <summary>
    /// Round size down to sector alignment
    /// </summary>
    [[nodiscard]] size_t AlignDown(size_t size) const noexcept {
        return size & ~(m_sectorSize - 1);
    }
    
private:
    HANDLE m_handle = INVALID_HANDLE_VALUE;
    uint64_t m_fileSize = 0;
    size_t m_sectorSize = DirectIo::DEFAULT_SECTOR_SIZE;
    bool m_directIo = false;
    bool m_isWrite = false;
};

// ============================================================================
// Inline Implementations
// ============================================================================

inline DirectIoFile::DirectIoFile(DirectIoFile&& other) noexcept
    : m_handle(other.m_handle)
    , m_fileSize(other.m_fileSize)
    , m_sectorSize(other.m_sectorSize)
    , m_directIo(other.m_directIo)
    , m_isWrite(other.m_isWrite) {
    other.m_handle = INVALID_HANDLE_VALUE;
}

inline DirectIoFile& DirectIoFile::operator=(DirectIoFile&& other) noexcept {
    if (this != &other) {
        Close();
        m_handle = other.m_handle;
        m_fileSize = other.m_fileSize;
        m_sectorSize = other.m_sectorSize;
        m_directIo = other.m_directIo;
        m_isWrite = other.m_isWrite;
        other.m_handle = INVALID_HANDLE_VALUE;
    }
    return *this;
}

inline void DirectIoFile::Close() {
    if (m_handle != INVALID_HANDLE_VALUE) {
        // If writing with Direct I/O, ensure final size is set
        if (m_isWrite && m_directIo) {
            SetFinalSize(m_fileSize);
        }
        CloseHandle(m_handle);
        m_handle = INVALID_HANDLE_VALUE;
    }
}

inline bool DirectIoFile::OpenRead(
    const std::wstring& path,
    uint64_t fileSize,
    bool forceDirectIo) {
    
    Close();
    
    m_fileSize = fileSize;
    m_isWrite = false;
    
    // Determine if Direct I/O should be used
    m_directIo = forceDirectIo || (fileSize >= DirectIo::SMALL_FILE_THRESHOLD);
    
    // Get sector info for path
    auto volumeInfo = GetVolumeSectorInfo(path);
    m_sectorSize = volumeInfo.sectorSize;
    
    DWORD flags = FILE_FLAG_SEQUENTIAL_SCAN;
    if (m_directIo) {
        flags |= FILE_FLAG_NO_BUFFERING;
    }
    
    m_handle = CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ,
        nullptr,
        OPEN_EXISTING,
        flags,
        nullptr);
    
    return m_handle != INVALID_HANDLE_VALUE;
}

inline bool DirectIoFile::OpenWrite(
    const std::wstring& path,
    uint64_t fileSize,
    bool forceDirectIo) {
    
    Close();
    
    m_fileSize = fileSize;
    m_isWrite = true;
    
    m_directIo = forceDirectIo || (fileSize >= DirectIo::SMALL_FILE_THRESHOLD);
    
    auto volumeInfo = GetVolumeSectorInfo(path);
    m_sectorSize = volumeInfo.sectorSize;
    
    DWORD flags = FILE_ATTRIBUTE_NORMAL;
    if (m_directIo) {
        flags |= FILE_FLAG_NO_BUFFERING | FILE_FLAG_WRITE_THROUGH;
    }
    
    m_handle = CreateFileW(
        path.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        flags,
        nullptr);
    
    if (m_handle == INVALID_HANDLE_VALUE) {
        return false;
    }
    
    // Pre-allocate for performance
    if (fileSize > 0) {
        LARGE_INTEGER liSize;
        // For Direct I/O, allocate aligned size
        liSize.QuadPart = m_directIo 
            ? static_cast<LONGLONG>(AlignUp(static_cast<size_t>(fileSize)))
            : static_cast<LONGLONG>(fileSize);
        SetFilePointerEx(m_handle, liSize, nullptr, FILE_BEGIN);
        SetEndOfFile(m_handle);
        SetFilePointerEx(m_handle, {}, nullptr, FILE_BEGIN);
    }
    
    return true;
}

inline size_t DirectIoFile::Read(std::span<std::byte> buffer, uint64_t offset) {
    if (m_handle == INVALID_HANDLE_VALUE) return 0;
    
    DWORD bytesRead = 0;
    OVERLAPPED ovl = {};
    ovl.Offset = static_cast<DWORD>(offset & 0xFFFFFFFF);
    ovl.OffsetHigh = static_cast<DWORD>(offset >> 32);
    ovl.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    
    DWORD toRead = static_cast<DWORD>(buffer.size());
    
    // For Direct I/O, must read in multiples of sector size
    if (m_directIo) {
        toRead = static_cast<DWORD>(AlignUp(toRead));
    }
    
    BOOL result = ReadFile(m_handle, buffer.data(), toRead, nullptr, &ovl);
    
    if (!result && GetLastError() == ERROR_IO_PENDING) {
        WaitForSingleObject(ovl.hEvent, INFINITE);
        GetOverlappedResult(m_handle, &ovl, &bytesRead, FALSE);
    } else if (result) {
        GetOverlappedResult(m_handle, &ovl, &bytesRead, FALSE);
    }
    
    CloseHandle(ovl.hEvent);
    return bytesRead;
}

inline size_t DirectIoFile::Write(std::span<const std::byte> buffer, uint64_t offset) {
    if (m_handle == INVALID_HANDLE_VALUE) return 0;
    
    DWORD bytesWritten = 0;
    OVERLAPPED ovl = {};
    ovl.Offset = static_cast<DWORD>(offset & 0xFFFFFFFF);
    ovl.OffsetHigh = static_cast<DWORD>(offset >> 32);
    ovl.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    
    DWORD toWrite = static_cast<DWORD>(buffer.size());
    
    // For Direct I/O, must write in multiples of sector size
    if (m_directIo) {
        toWrite = static_cast<DWORD>(AlignUp(toWrite));
    }
    
    BOOL result = WriteFile(m_handle, buffer.data(), toWrite, nullptr, &ovl);
    
    if (!result && GetLastError() == ERROR_IO_PENDING) {
        WaitForSingleObject(ovl.hEvent, INFINITE);
        GetOverlappedResult(m_handle, &ovl, &bytesWritten, FALSE);
    } else if (result) {
        GetOverlappedResult(m_handle, &ovl, &bytesWritten, FALSE);
    }
    
    CloseHandle(ovl.hEvent);
    return bytesWritten;
}

inline bool DirectIoFile::SetFinalSize(uint64_t size) {
    if (m_handle == INVALID_HANDLE_VALUE) return false;
    
    // Need to close and reopen without NO_BUFFERING to set accurate size
    // Or use SetFileInformationByHandle
    LARGE_INTEGER liSize;
    liSize.QuadPart = static_cast<LONGLONG>(size);
    
    if (!SetFilePointerEx(m_handle, liSize, nullptr, FILE_BEGIN)) {
        return false;
    }
    
    return SetEndOfFile(m_handle) != 0;
}

// ============================================================================
// Memory-Mapped File Helper
// ============================================================================

class MemoryMappedFile {
public:
    MemoryMappedFile() = default;
    ~MemoryMappedFile() { Close(); }
    
    // Move-only
    MemoryMappedFile(const MemoryMappedFile&) = delete;
    MemoryMappedFile& operator=(const MemoryMappedFile&) = delete;
    
    /// <summary>
    /// Open existing file for reading
    /// </summary>
    [[nodiscard]] bool OpenRead(const std::wstring& path);
    
    /// <summary>
    /// Create or open file for read/write with specified size
    /// </summary>
    [[nodiscard]] bool OpenWrite(const std::wstring& path, uint64_t size);
    
    /// <summary>
    /// Close file and mappings
    /// </summary>
    void Close();
    
    /// <summary>
    /// Map a view of the file
    /// Returns nullptr on failure
    /// </summary>
    [[nodiscard]] std::byte* MapView(uint64_t offset, size_t size, bool writable);
    
    /// <summary>
    /// Unmap a previously mapped view
    /// </summary>
    void UnmapView(void* view);
    
    /// <summary>
    /// Flush a mapped view to disk
    /// </summary>
    bool FlushView(void* view, size_t size);
    
    // Properties
    [[nodiscard]] bool IsOpen() const noexcept { return m_mapping != nullptr; }
    [[nodiscard]] uint64_t GetFileSize() const noexcept { return m_fileSize; }
    
private:
    HANDLE m_file = INVALID_HANDLE_VALUE;
    HANDLE m_mapping = nullptr;
    uint64_t m_fileSize = 0;
    bool m_writable = false;
};

inline bool MemoryMappedFile::OpenRead(const std::wstring& path) {
    Close();
    
    m_file = CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    
    if (m_file == INVALID_HANDLE_VALUE) return false;
    
    LARGE_INTEGER liSize;
    if (!GetFileSizeEx(m_file, &liSize)) {
        Close();
        return false;
    }
    m_fileSize = static_cast<uint64_t>(liSize.QuadPart);
    
    m_mapping = CreateFileMappingW(m_file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!m_mapping) {
        Close();
        return false;
    }
    
    m_writable = false;
    return true;
}

inline bool MemoryMappedFile::OpenWrite(const std::wstring& path, uint64_t size) {
    Close();
    
    m_file = CreateFileW(
        path.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    
    if (m_file == INVALID_HANDLE_VALUE) return false;
    
    // Set file size
    LARGE_INTEGER liSize;
    liSize.QuadPart = static_cast<LONGLONG>(size);
    SetFilePointerEx(m_file, liSize, nullptr, FILE_BEGIN);
    SetEndOfFile(m_file);
    
    m_fileSize = size;
    
    m_mapping = CreateFileMappingW(m_file, nullptr, PAGE_READWRITE, 0, 0, nullptr);
    if (!m_mapping) {
        Close();
        return false;
    }
    
    m_writable = true;
    return true;
}

inline void MemoryMappedFile::Close() {
    if (m_mapping) {
        CloseHandle(m_mapping);
        m_mapping = nullptr;
    }
    if (m_file != INVALID_HANDLE_VALUE) {
        CloseHandle(m_file);
        m_file = INVALID_HANDLE_VALUE;
    }
    m_fileSize = 0;
}

inline std::byte* MemoryMappedFile::MapView(uint64_t offset, size_t size, bool writable) {
    if (!m_mapping) return nullptr;
    
    DWORD access = writable ? FILE_MAP_WRITE : FILE_MAP_READ;
    
    LARGE_INTEGER liOffset;
    liOffset.QuadPart = static_cast<LONGLONG>(offset);
    
    void* view = MapViewOfFile(
        m_mapping,
        access,
        liOffset.HighPart,
        liOffset.LowPart,
        size);
    
    return static_cast<std::byte*>(view);
}

inline void MemoryMappedFile::UnmapView(void* view) {
    if (view) {
        UnmapViewOfFile(view);
    }
}

inline bool MemoryMappedFile::FlushView(void* view, size_t size) {
    return FlushViewOfFile(view, size) != 0;
}

} // namespace MigrationTool

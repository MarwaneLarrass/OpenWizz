// ============================================================================
// IntegrityVerifier.cpp
// Block-Level Integrity Verification Implementation for OpenWizz
//
// Implementation Details:
// - Uses Windows CNG for SHA-256 (BCRYPT_SHA256_ALGORITHM)
// - Efficient streaming hash calculation for large files
// - Merkle tree construction for block-level verification
// - JSON manifest format for human readability
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#include "../include/IntegrityVerifier.hpp"
#include "../include/OperationLogger.hpp"
#include "../include/ErrorHandling.hpp"

#include <Windows.h>
#include <bcrypt.h>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <filesystem>
#include <algorithm>
#include <stack>
#include <cstring>

#pragma comment(lib, "bcrypt.lib")

namespace MigrationTool {
namespace Integrity {

    // =========================================================================
    // Logging Helpers
    // =========================================================================

    static void LogIntegrity(const std::wstring& msg, const std::wstring& level = L"Info") {
        if (OpLogger::IsInitialized()) {
            if (level == L"Error") {
                OpLogger::Compression()->Error(L"[INTEGRITY] " + msg, L"IntegrityVerifier");
            } else if (level == L"Warn") {
                OpLogger::Compression()->Warn(L"[INTEGRITY] " + msg, L"IntegrityVerifier");
            } else if (level == L"Debug") {
                OpLogger::Compression()->Debug(L"[INTEGRITY] " + msg, L"IntegrityVerifier");
            } else {
                OpLogger::Compression()->Info(L"[INTEGRITY] " + msg, L"IntegrityVerifier");
            }
        }
    }

    // =========================================================================
    // Hash Utilities
    // =========================================================================

    std::wstring HashToHexString(const Hash256& hash) {
        static constexpr wchar_t hexChars[] = L"0123456789abcdef";
        std::wstring result;
        result.reserve(SHA256_HASH_SIZE * 2);
        for (uint8_t b : hash) {
            result += hexChars[b >> 4];
            result += hexChars[b & 0x0F];
        }
        return result;
    }

    bool HexStringToHash(const std::wstring& hexStr, Hash256& outHash) {
        if (hexStr.length() != SHA256_HASH_SIZE * 2) return false;

        for (size_t i = 0; i < SHA256_HASH_SIZE; i++) {
            std::wstring byteStr = hexStr.substr(i * 2, 2);
            try {
                outHash[i] = static_cast<uint8_t>(std::stoul(byteStr, nullptr, 16));
            } catch (...) {
                return false;
            }
        }
        return true;
    }

    // =========================================================================
    // SHA-256 Implementation
    // =========================================================================

    // Cached BCrypt SHA-256 provider (thread-safe singleton, process-lifetime)
    static BCRYPT_ALG_HANDLE GetCachedSha256Provider() {
        static BCRYPT_ALG_HANDLE hAlg = [] {
            BCRYPT_ALG_HANDLE h = nullptr;
            BCryptOpenAlgorithmProvider(&h, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
            return h;
        }();
        return hAlg;
    }

    class Sha256Context {
    public:
        Sha256Context() {
            BCRYPT_ALG_HANDLE hAlg = GetCachedSha256Provider();
            if (!hAlg) {
                throw std::runtime_error("SHA256 provider not available");
            }

            DWORD objectLen = 0;
            DWORD result = 0;
            NTSTATUS status = BCryptGetProperty(hAlg, BCRYPT_OBJECT_LENGTH, 
                                       reinterpret_cast<PUCHAR>(&objectLen),
                                       sizeof(objectLen), &result, 0);
            if (!BCRYPT_SUCCESS(status)) {
                throw std::runtime_error("Failed to get hash object size");
            }

            m_hashObject.resize(objectLen);

            status = BCryptCreateHash(hAlg, &m_hHash, m_hashObject.data(), objectLen,
                                      nullptr, 0, 0);
            if (!BCRYPT_SUCCESS(status)) {
                throw std::runtime_error("Failed to create hash object");
            }
        }

        ~Sha256Context() {
            if (m_hHash) BCryptDestroyHash(m_hHash);
            // Provider is cached statically, not owned by this instance
        }

        void Update(const uint8_t* data, size_t size) {
            NTSTATUS status = BCryptHashData(m_hHash, const_cast<PUCHAR>(data), 
                                             static_cast<ULONG>(size), 0);
            if (!BCRYPT_SUCCESS(status)) {
                throw std::runtime_error("Hash update failed");
            }
        }

        void Finish(Hash256& outHash) {
            NTSTATUS status = BCryptFinishHash(m_hHash, outHash.data(), 
                                               SHA256_HASH_SIZE, 0);
            if (!BCRYPT_SUCCESS(status)) {
                throw std::runtime_error("Hash finish failed");
            }
        }

    private:
        BCRYPT_HASH_HANDLE m_hHash = nullptr;
        std::vector<uint8_t> m_hashObject;
    };

    bool CalculateSha256(const uint8_t* data, size_t size, Hash256& outHash) {
        try {
            Sha256Context ctx;
            ctx.Update(data, size);
            ctx.Finish(outHash);
            return true;
        } catch (const std::exception& e) {
            LogIntegrity(L"SHA256 calculation failed: " + 
                         std::wstring(e.what(), e.what() + strlen(e.what())), L"Error");
            return false;
        }
    }

    bool CalculateFileSha256(const std::wstring& filePath, Hash256& outHash) {
        try {
            std::ifstream file(filePath, std::ios::binary);
            if (!file.is_open()) {
                LogIntegrity(L"Cannot open file for hashing: " + filePath, L"Error");
                return false;
            }

            Sha256Context ctx;
            std::vector<uint8_t> buffer(256 * 1024); // 256 KB buffer for better SSD throughput

            while (file) {
                file.read(reinterpret_cast<char*>(buffer.data()), buffer.size());
                std::streamsize bytesRead = file.gcount();
                if (bytesRead > 0) {
                    ctx.Update(buffer.data(), static_cast<size_t>(bytesRead));
                }
            }

            ctx.Finish(outHash);
            return true;
        } catch (const std::exception& e) {
            LogIntegrity(L"File hash calculation failed: " + 
                         std::wstring(e.what(), e.what() + strlen(e.what())), L"Error");
            return false;
        }
    }

    bool CalculateFileMerkleTree(
        const std::wstring& filePath,
        std::vector<Hash256>& outBlockHashes,
        Hash256& outMerkleRoot) {

        try {
            std::ifstream file(filePath, std::ios::binary | std::ios::ate);
            if (!file.is_open()) {
                return false;
            }

            uint64_t fileSize = static_cast<uint64_t>(file.tellg());
            file.seekg(0, std::ios::beg);

            outBlockHashes.clear();

            // Calculate block hashes
            std::vector<uint8_t> buffer(BLOCK_SIZE);
            uint64_t remaining = fileSize;

            while (remaining > 0) {
                size_t toRead = static_cast<size_t>(std::min(remaining, static_cast<uint64_t>(BLOCK_SIZE)));
                file.read(reinterpret_cast<char*>(buffer.data()), toRead);

                Hash256 blockHash;
                if (!CalculateSha256(buffer.data(), toRead, blockHash)) {
                    return false;
                }
                outBlockHashes.push_back(blockHash);
                remaining -= toRead;
            }

            // Calculate Merkle root
            if (outBlockHashes.empty()) {
                outMerkleRoot.fill(0);
                return true;
            }

            std::vector<Hash256> currentLevel = outBlockHashes;

            while (currentLevel.size() > 1) {
                std::vector<Hash256> nextLevel;

                for (size_t i = 0; i < currentLevel.size(); i += 2) {
                    Hash256 combined;
                    if (i + 1 < currentLevel.size()) {
                        // Hash two nodes together
                        std::vector<uint8_t> data(SHA256_HASH_SIZE * 2);
                        std::memcpy(data.data(), currentLevel[i].data(), SHA256_HASH_SIZE);
                        std::memcpy(data.data() + SHA256_HASH_SIZE, currentLevel[i + 1].data(), SHA256_HASH_SIZE);
                        CalculateSha256(data.data(), data.size(), combined);
                    } else {
                        // Odd node - hash with itself
                        std::vector<uint8_t> data(SHA256_HASH_SIZE * 2);
                        std::memcpy(data.data(), currentLevel[i].data(), SHA256_HASH_SIZE);
                        std::memcpy(data.data() + SHA256_HASH_SIZE, currentLevel[i].data(), SHA256_HASH_SIZE);
                        CalculateSha256(data.data(), data.size(), combined);
                    }
                    nextLevel.push_back(combined);
                }

                currentLevel = std::move(nextLevel);
            }

            outMerkleRoot = currentLevel[0];
            return true;
        } catch (...) {
            return false;
        }
    }

    // =========================================================================
    // IntegrityManifest Implementation
    // =========================================================================

    static std::wstring EscapeJsonString(const std::wstring& str) {
        std::wstring result;
        result.reserve(str.size() + 10);
        for (wchar_t c : str) {
            switch (c) {
                case L'\\': result += L"\\\\"; break;
                case L'"': result += L"\\\""; break;
                case L'\n': result += L"\\n"; break;
                case L'\r': result += L"\\r"; break;
                case L'\t': result += L"\\t"; break;
                default: result += c; break;
            }
        }
        return result;
    }

    std::wstring IntegrityManifest::SerializeToJson() const {
        std::wstringstream ss;
        ss << L"{\n";
        ss << L"  \"magic\": " << magic << L",\n";
        ss << L"  \"version\": " << version << L",\n";
        ss << L"  \"creationTime\": " << creationTime << L",\n";
        ss << L"  \"sourceComputer\": \"" << EscapeJsonString(sourceComputer) << L"\",\n";
        ss << L"  \"sourceUser\": \"" << EscapeJsonString(sourceUser) << L"\",\n";
        ss << L"  \"totalFiles\": " << totalFiles << L",\n";
        ss << L"  \"totalSize\": " << totalSize << L",\n";
        ss << L"  \"totalCompressedSize\": " << totalCompressedSize << L",\n";
        ss << L"  \"manifestHash\": \"" << HashToHexString(manifestHash) << L"\",\n";
        ss << L"  \"files\": [\n";

        for (size_t i = 0; i < entries.size(); i++) {
            const auto& entry = entries[i];
            ss << L"    {\n";
            ss << L"      \"path\": \"" << EscapeJsonString(entry.relativePath) << L"\",\n";
            ss << L"      \"size\": " << entry.fileSize << L",\n";
            ss << L"      \"hash\": \"" << HashToHexString(entry.fileHash) << L"\",\n";
            ss << L"      \"compressedSize\": " << entry.compressedSize << L",\n";
            ss << L"      \"lastModified\": \"" << entry.lastModified << L"\",\n";
            ss << L"      \"attributes\": " << entry.attributes << L",\n";
            ss << L"      \"hasMerkleTree\": " << (entry.hasMerkleTree ? L"true" : L"false");
            
            if (entry.hasMerkleTree) {
                ss << L",\n      \"merkleRoot\": \"" << HashToHexString(entry.merkleRoot) << L"\",\n";
                ss << L"      \"blockHashes\": [\n";
                for (size_t j = 0; j < entry.blockHashes.size(); j++) {
                    ss << L"        \"" << HashToHexString(entry.blockHashes[j]) << L"\"";
                    if (j < entry.blockHashes.size() - 1) ss << L",";
                    ss << L"\n";
                }
                ss << L"      ]";
            }
            
            ss << L"\n    }";
            if (i < entries.size() - 1) ss << L",";
            ss << L"\n";
        }

        ss << L"  ]\n";
        ss << L"}\n";

        return ss.str();
    }

    bool IntegrityManifest::DeserializeFromJson(const std::wstring& json, IntegrityManifest& out) {
        // Simple JSON parser for our specific format
        // In production, use a proper JSON library like nlohmann/json
        
        out.entries.clear();
        
        // Find key fields (simplified parsing)
        auto findValue = [&json](const std::wstring& key) -> std::wstring {
            size_t pos = json.find(L"\"" + key + L"\"");
            if (pos == std::wstring::npos) return L"";
            pos = json.find(L':', pos);
            if (pos == std::wstring::npos) return L"";
            pos++;
            while (pos < json.size() && (json[pos] == L' ' || json[pos] == L'\t')) pos++;
            
            if (json[pos] == L'"') {
                // String value
                pos++;
                size_t end = json.find(L'"', pos);
                if (end == std::wstring::npos) return L"";
                return json.substr(pos, end - pos);
            } else {
                // Numeric value
                size_t end = json.find_first_of(L",\n}", pos);
                if (end == std::wstring::npos) return L"";
                return json.substr(pos, end - pos);
            }
        };

        try {
            out.magic = static_cast<uint32_t>(std::stoul(findValue(L"magic")));
            out.version = static_cast<uint16_t>(std::stoul(findValue(L"version")));
            out.creationTime = std::stoull(findValue(L"creationTime"));
            out.sourceComputer = findValue(L"sourceComputer");
            out.sourceUser = findValue(L"sourceUser");
            out.totalFiles = std::stoull(findValue(L"totalFiles"));
            out.totalSize = std::stoull(findValue(L"totalSize"));
            out.totalCompressedSize = std::stoull(findValue(L"totalCompressedSize"));

            std::wstring hashStr = findValue(L"manifestHash");
            HexStringToHash(hashStr, out.manifestHash);

            if (out.magic != IntegrityManifest::MAGIC) return false;

            // Parse files array
            size_t filesStart = json.find(L"\"files\"");
            if (filesStart != std::wstring::npos) {
                filesStart = json.find(L'[', filesStart);
                if (filesStart != std::wstring::npos) {
                    // Find each file object within the array
                    size_t searchPos = filesStart;
                    while (true) {
                        size_t objStart = json.find(L'{', searchPos);
                        if (objStart == std::wstring::npos) break;

                        // Find matching closing brace (handle nested braces)
                        int braceCount = 1;
                        size_t objEnd = objStart + 1;
                        while (objEnd < json.size() && braceCount > 0) {
                            if (json[objEnd] == L'{') braceCount++;
                            else if (json[objEnd] == L'}') braceCount--;
                            objEnd++;
                        }
                        if (braceCount != 0) break;

                        std::wstring objStr = json.substr(objStart, objEnd - objStart);

                        // Parse individual entry from the object substring
                        auto findEntryValue = [&objStr](const std::wstring& key) -> std::wstring {
                            size_t pos = objStr.find(L"\"" + key + L"\"");
                            if (pos == std::wstring::npos) return L"";
                            pos = objStr.find(L':', pos);
                            if (pos == std::wstring::npos) return L"";
                            pos++;
                            while (pos < objStr.size() && (objStr[pos] == L' ' || objStr[pos] == L'\t')) pos++;
                            if (objStr[pos] == L'"') {
                                pos++;
                                size_t end = objStr.find(L'"', pos);
                                if (end == std::wstring::npos) return L"";
                                return objStr.substr(pos, end - pos);
                            } else {
                                size_t end = objStr.find_first_of(L",\n}", pos);
                                if (end == std::wstring::npos) return L"";
                                std::wstring val = objStr.substr(pos, end - pos);
                                // Trim whitespace
                                while (!val.empty() && (val.back() == L' ' || val.back() == L'\t')) val.pop_back();
                                return val;
                            }
                        };

                        ManifestEntry entry;
                        entry.relativePath = findEntryValue(L"path");
                        if (!entry.relativePath.empty()) {
                            std::wstring sizeStr = findEntryValue(L"size");
                            entry.fileSize = sizeStr.empty() ? 0 : std::stoull(sizeStr);
                            HexStringToHash(findEntryValue(L"hash"), entry.fileHash);
                            std::wstring compStr = findEntryValue(L"compressedSize");
                            entry.compressedSize = compStr.empty() ? 0 : std::stoull(compStr);
                            entry.lastModified = findEntryValue(L"lastModified");
                            std::wstring attrStr = findEntryValue(L"attributes");
                            entry.attributes = attrStr.empty() ? 0 : static_cast<uint32_t>(std::stoul(attrStr));
                            entry.hasMerkleTree = findEntryValue(L"hasMerkleTree") == L"true";
                            if (entry.hasMerkleTree) {
                                HexStringToHash(findEntryValue(L"merkleRoot"), entry.merkleRoot);
                            }
                            out.entries.push_back(std::move(entry));
                        }

                        searchPos = objEnd;
                        // Check if we've passed the end of the array
                        size_t arrayEnd = json.find(L']', filesStart);
                        if (arrayEnd != std::wstring::npos && searchPos >= arrayEnd) break;
                    }
                }
            }

            return true;
        } catch (...) {
            return false;
        }
    }

    std::vector<uint8_t> IntegrityManifest::SerializeBinary() const {
        // Binary format for efficient storage
        std::vector<uint8_t> result;
        
        auto writeU32 = [&result](uint32_t val) {
            result.push_back(val & 0xFF);
            result.push_back((val >> 8) & 0xFF);
            result.push_back((val >> 16) & 0xFF);
            result.push_back((val >> 24) & 0xFF);
        };
        
        auto writeU64 = [&result](uint64_t val) {
            for (int i = 0; i < 8; i++) {
                result.push_back((val >> (i * 8)) & 0xFF);
            }
        };
        
        auto writeString = [&result, &writeU32](const std::wstring& str) {
            std::string utf8;
            int len = WideCharToMultiByte(CP_UTF8, 0, str.c_str(), -1, nullptr, 0, nullptr, nullptr);
            if (len > 0) {
                utf8.resize(len - 1);
                WideCharToMultiByte(CP_UTF8, 0, str.c_str(), -1, &utf8[0], len, nullptr, nullptr);
            }
            writeU32(static_cast<uint32_t>(utf8.size()));
            result.insert(result.end(), utf8.begin(), utf8.end());
        };
        
        auto writeHash = [&result](const Hash256& hash) {
            result.insert(result.end(), hash.begin(), hash.end());
        };

        writeU32(magic);
        result.push_back(version & 0xFF);
        result.push_back((version >> 8) & 0xFF);
        writeU64(creationTime);
        writeString(sourceComputer);
        writeString(sourceUser);
        writeU64(totalFiles);
        writeU64(totalSize);
        writeU64(totalCompressedSize);
        writeHash(manifestHash);
        
        writeU64(entries.size());
        for (const auto& entry : entries) {
            writeString(entry.relativePath);
            writeU64(entry.fileSize);
            writeHash(entry.fileHash);
            writeU64(entry.compressedSize);
            writeString(entry.lastModified);
            writeU32(entry.attributes);
            result.push_back(entry.hasMerkleTree ? 1 : 0);
            
            if (entry.hasMerkleTree) {
                writeHash(entry.merkleRoot);
                writeU64(entry.blockHashes.size());
                for (const auto& blockHash : entry.blockHashes) {
                    writeHash(blockHash);
                }
            }
        }

        return result;
    }

    bool IntegrityManifest::DeserializeBinary(const uint8_t* data, size_t size, IntegrityManifest& out) {
        if (size < 4) return false;
        
        size_t offset = 0;
        
        auto readU32 = [&data, &offset]() -> uint32_t {
            uint32_t val = data[offset] | (data[offset+1] << 8) | 
                          (data[offset+2] << 16) | (data[offset+3] << 24);
            offset += 4;
            return val;
        };
        
        auto readU64 = [&data, &offset]() -> uint64_t {
            uint64_t val = 0;
            for (int i = 0; i < 8; i++) {
                val |= static_cast<uint64_t>(data[offset + i]) << (i * 8);
            }
            offset += 8;
            return val;
        };
        
        auto readString = [&data, &offset, &readU32]() -> std::wstring {
            uint32_t len = readU32();
            std::string utf8(reinterpret_cast<const char*>(data + offset), len);
            offset += len;
            int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
            std::wstring result(wlen - 1, L'\0');
            MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, &result[0], wlen);
            return result;
        };
        
        auto readHash = [&data, &offset](Hash256& hash) {
            std::memcpy(hash.data(), data + offset, SHA256_HASH_SIZE);
            offset += SHA256_HASH_SIZE;
        };

        try {
            out.magic = readU32();
            if (out.magic != IntegrityManifest::MAGIC) return false;
            
            out.version = static_cast<uint16_t>(data[offset] | (data[offset+1] << 8));
            offset += 2;
            
            out.creationTime = readU64();
            out.sourceComputer = readString();
            out.sourceUser = readString();
            out.totalFiles = readU64();
            out.totalSize = readU64();
            out.totalCompressedSize = readU64();
            readHash(out.manifestHash);
            
            uint64_t entryCount = readU64();
            out.entries.resize(static_cast<size_t>(entryCount));
            
            for (auto& entry : out.entries) {
                entry.relativePath = readString();
                entry.fileSize = readU64();
                readHash(entry.fileHash);
                entry.compressedSize = readU64();
                entry.lastModified = readString();
                entry.attributes = readU32();
                entry.hasMerkleTree = data[offset++] != 0;
                
                if (entry.hasMerkleTree) {
                    readHash(entry.merkleRoot);
                    uint64_t blockCount = readU64();
                    entry.blockHashes.resize(static_cast<size_t>(blockCount));
                    for (auto& blockHash : entry.blockHashes) {
                        readHash(blockHash);
                    }
                }
            }
            
            return true;
        } catch (...) {
            return false;
        }
    }

    // =========================================================================
    // IntegrityVerifier Implementation
    // =========================================================================

    IntegrityVerifier::IntegrityVerifier() {}
    IntegrityVerifier::~IntegrityVerifier() {}

    bool IntegrityVerifier::GenerateManifest(
        const std::wstring& rootPath,
        IntegrityManifest& manifest,
        VerificationProgress progress) {

        LogIntegrity(L"Generating integrity manifest for: " + rootPath, L"Info");

        manifest = IntegrityManifest();
        
        // Get system info
        wchar_t computerName[MAX_COMPUTERNAME_LENGTH + 1];
        DWORD compLen = MAX_COMPUTERNAME_LENGTH + 1;
        GetComputerNameW(computerName, &compLen);
        manifest.sourceComputer = computerName;
        
        wchar_t userName[256];
        DWORD userLen = 256;
        GetUserNameW(userName, &userLen);
        manifest.sourceUser = userName;
        
        FILETIME ft;
        GetSystemTimeAsFileTime(&ft);
        manifest.creationTime = (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;

        // Scan files
        std::error_code ec;
        std::vector<std::filesystem::path> files;
        
        for (const auto& entry : std::filesystem::recursive_directory_iterator(
            rootPath, std::filesystem::directory_options::skip_permission_denied, ec)) {
            if (m_cancelled) {
                LogIntegrity(L"Manifest generation cancelled", L"Warn");
                return false;
            }
            if (entry.is_regular_file()) {
                files.push_back(entry.path());
            }
        }

        manifest.entries.reserve(files.size());
        uint64_t processedBytes = 0;
        uint64_t totalBytes = 0;

        // First pass: calculate total size
        for (const auto& file : files) {
            try {
                totalBytes += std::filesystem::file_size(file);
            } catch (...) {}
        }

        // Second pass: generate entries
        size_t fileIndex = 0;
        for (const auto& file : files) {
            if (m_cancelled) return false;

            ManifestEntry entry;
            std::wstring relativePath = std::filesystem::relative(file, rootPath).wstring();

            if (progress) {
                int percent = totalBytes > 0 ? static_cast<int>((processedBytes * 100) / totalBytes) : 0;
                progress(percent, relativePath, processedBytes);
            }

            if (GenerateEntryForFile(file.wstring(), relativePath, entry)) {
                manifest.entries.push_back(std::move(entry));
                manifest.totalSize += entry.fileSize;
                manifest.totalFiles++;
            }

            try {
                processedBytes += std::filesystem::file_size(file);
            } catch (...) {}
            
            fileIndex++;
        }

        // Calculate manifest self-hash
        std::wstring json = manifest.SerializeToJson();
        std::string utf8;
        int len = WideCharToMultiByte(CP_UTF8, 0, json.c_str(), -1, nullptr, 0, nullptr, nullptr);
        utf8.resize(len - 1);
        WideCharToMultiByte(CP_UTF8, 0, json.c_str(), -1, &utf8[0], len, nullptr, nullptr);
        CalculateSha256(reinterpret_cast<const uint8_t*>(utf8.data()), utf8.size(), manifest.manifestHash);

        LogIntegrity(L"Manifest generated: " + std::to_wstring(manifest.totalFiles) + 
                     L" files, " + std::to_wstring(manifest.totalSize / 1024 / 1024) + L" MB", L"Info");

        return true;
    }

    bool IntegrityVerifier::GenerateEntryForFile(
        const std::wstring& filePath,
        const std::wstring& relativePath,
        ManifestEntry& entry) {

        entry.relativePath = relativePath;

        try {
            entry.fileSize = std::filesystem::file_size(filePath);
            
            // Get file attributes
            WIN32_FILE_ATTRIBUTE_DATA fileData;
            if (GetFileAttributesExW(filePath.c_str(), GetFileExInfoStandard, &fileData)) {
                entry.attributes = fileData.dwFileAttributes;
                
                // Convert FILETIME to ISO 8601
                SYSTEMTIME st;
                FileTimeToSystemTime(&fileData.ftLastWriteTime, &st);
                wchar_t timeStr[32];
                swprintf_s(timeStr, L"%04d-%02d-%02dT%02d:%02d:%02d",
                           st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
                entry.lastModified = timeStr;
            }

            // Calculate file hash
            if (!CalculateFileSha256(filePath, entry.fileHash)) {
                return false;
            }

            // For large files, also calculate Merkle tree
            if (entry.fileSize >= MIN_FILE_FOR_MERKLE) {
                entry.hasMerkleTree = CalculateFileMerkleTree(filePath, entry.blockHashes, entry.merkleRoot);
            }

            return true;
        } catch (const std::exception& e) {
            LogIntegrity(L"Failed to process file: " + filePath + L" - " +
                         std::wstring(e.what(), e.what() + strlen(e.what())), L"Error");
            return false;
        }
    }

    VerificationResult IntegrityVerifier::VerifyAgainstManifest(
        const std::wstring& rootPath,
        const IntegrityManifest& manifest,
        VerificationProgress progress) {

        LogIntegrity(L"Verifying against manifest: " + rootPath, L"Info");

        VerificationResult result;
        result.success = true;
        result.overallStatus = VerificationStatus::Valid;
        result.filesVerified = 0;
        result.filesFailed = 0;
        result.bytesVerified = 0;

        uint64_t totalBytes = manifest.totalSize;
        uint64_t processedBytes = 0;

        for (const auto& entry : manifest.entries) {
            if (m_cancelled) {
                result.overallStatus = VerificationStatus::Error;
                result.summaryMessage = L"Verification cancelled";
                return result;
            }

            std::wstring filePath = rootPath + L"\\" + entry.relativePath;
            
            if (progress) {
                int percent = totalBytes > 0 ? static_cast<int>((processedBytes * 100) / totalBytes) : 0;
                progress(percent, entry.relativePath, processedBytes);
            }

            FileVerificationResult fileResult = VerifyFile(filePath, entry);
            result.fileResults.push_back(fileResult);

            if (fileResult.status == VerificationStatus::Valid) {
                result.filesVerified++;
                result.bytesVerified += entry.fileSize;
            } else {
                result.filesFailed++;
                result.success = false;
                result.overallStatus = fileResult.status;
            }

            processedBytes += entry.fileSize;
        }

        if (result.success) {
            result.summaryMessage = L"All " + std::to_wstring(result.filesVerified) + 
                                    L" files verified successfully";
        } else {
            result.summaryMessage = std::to_wstring(result.filesFailed) + L" of " + 
                                    std::to_wstring(manifest.totalFiles) + L" files failed verification";
        }

        LogIntegrity(result.summaryMessage, result.success ? L"Info" : L"Error");
        return result;
    }

    FileVerificationResult IntegrityVerifier::VerifyFile(
        const std::wstring& filePath,
        const ManifestEntry& entry) {

        FileVerificationResult result;
        result.relativePath = entry.relativePath;

        // Check if file exists
        if (!std::filesystem::exists(filePath)) {
            result.status = VerificationStatus::FileMissing;
            result.errorMessage = L"File not found";
            return result;
        }

        // Check file size
        try {
            uint64_t actualSize = std::filesystem::file_size(filePath);
            if (actualSize != entry.fileSize) {
                result.status = VerificationStatus::SizeMismatch;
                result.errorMessage = L"Size mismatch: expected " + std::to_wstring(entry.fileSize) +
                                      L", got " + std::to_wstring(actualSize);
                return result;
            }
        } catch (...) {
            result.status = VerificationStatus::Error;
            result.errorMessage = L"Cannot read file size";
            return result;
        }

        // Use Merkle tree verification for large files
        if (entry.hasMerkleTree && !entry.blockHashes.empty()) {
            std::ifstream file(filePath, std::ios::binary);
            if (!file.is_open()) {
                result.status = VerificationStatus::Error;
                result.errorMessage = L"Cannot open file for verification";
                return result;
            }

            std::vector<uint8_t> buffer(BLOCK_SIZE);
            uint64_t remaining = entry.fileSize;
            size_t blockIndex = 0;

            while (remaining > 0 && blockIndex < entry.blockHashes.size()) {
                size_t toRead = static_cast<size_t>(std::min(remaining, static_cast<uint64_t>(BLOCK_SIZE)));
                file.read(reinterpret_cast<char*>(buffer.data()), toRead);

                Hash256 actualHash;
                if (!CalculateSha256(buffer.data(), toRead, actualHash)) {
                    result.status = VerificationStatus::Error;
                    result.errorMessage = L"Hash calculation failed";
                    return result;
                }

                if (actualHash != entry.blockHashes[blockIndex]) {
                    BlockVerificationResult blockResult;
                    blockResult.blockIndex = blockIndex;
                    blockResult.valid = false;
                    blockResult.expectedHash = entry.blockHashes[blockIndex];
                    blockResult.actualHash = actualHash;
                    result.corruptedBlocks.push_back(blockResult);
                }

                remaining -= toRead;
                blockIndex++;
            }

            if (!result.corruptedBlocks.empty()) {
                result.status = VerificationStatus::BlockCorrupted;
                result.errorMessage = std::to_wstring(result.corruptedBlocks.size()) + 
                                      L" block(s) corrupted";
                return result;
            }
        } else {
            // Simple file hash verification
            Hash256 actualHash;
            if (!CalculateFileSha256(filePath, actualHash)) {
                result.status = VerificationStatus::Error;
                result.errorMessage = L"Hash calculation failed";
                return result;
            }

            if (actualHash != entry.fileHash) {
                result.status = VerificationStatus::HashMismatch;
                result.errorMessage = L"Hash mismatch";
                return result;
            }
        }

        result.status = VerificationStatus::Valid;
        return result;
    }

    bool IntegrityVerifier::VerifyAfterWrite(
        const std::wstring& sourcePath,
        const std::wstring& destPath,
        VerificationProgress progress) {

        LogIntegrity(L"Verify-after-write: " + sourcePath + L" -> " + destPath, L"Info");

        // Generate manifest of source
        IntegrityManifest sourceManifest;
        if (!GenerateManifest(sourcePath, sourceManifest, progress)) {
            LogIntegrity(L"Failed to generate source manifest", L"Error");
            return false;
        }

        // Verify destination against source manifest
        VerificationResult result = VerifyAgainstManifest(destPath, sourceManifest, progress);

        if (!result.success) {
            LogIntegrity(L"Verify-after-write FAILED: " + result.summaryMessage, L"Error");
        } else {
            LogIntegrity(L"Verify-after-write PASSED: " + result.summaryMessage, L"Info");
        }

        return result.success;
    }

    bool IntegrityVerifier::SaveManifest(const IntegrityManifest& manifest, const std::wstring& filePath) {
        try {
            std::wstring json = manifest.SerializeToJson();
            std::ofstream file(filePath, std::ios::binary);
            if (!file.is_open()) return false;

            // Write as UTF-8 with BOM
            file.put(static_cast<char>(0xEF));
            file.put(static_cast<char>(0xBB));
            file.put(static_cast<char>(0xBF));

            int len = WideCharToMultiByte(CP_UTF8, 0, json.c_str(), -1, nullptr, 0, nullptr, nullptr);
            std::string utf8(len - 1, '\0');
            WideCharToMultiByte(CP_UTF8, 0, json.c_str(), -1, &utf8[0], len, nullptr, nullptr);
            file.write(utf8.c_str(), utf8.size());

            return file.good();
        } catch (...) {
            return false;
        }
    }

    bool IntegrityVerifier::LoadManifest(const std::wstring& filePath, IntegrityManifest& manifest) {
        try {
            std::ifstream file(filePath, std::ios::binary);
            if (!file.is_open()) return false;

            // Read entire file
            std::stringstream ss;
            ss << file.rdbuf();
            std::string utf8 = ss.str();

            // Skip BOM if present
            size_t start = 0;
            if (utf8.size() >= 3 && 
                static_cast<uint8_t>(utf8[0]) == 0xEF &&
                static_cast<uint8_t>(utf8[1]) == 0xBB &&
                static_cast<uint8_t>(utf8[2]) == 0xBF) {
                start = 3;
            }

            // Convert to wide string
            int len = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str() + start, -1, nullptr, 0);
            std::wstring json(len - 1, L'\0');
            MultiByteToWideChar(CP_UTF8, 0, utf8.c_str() + start, -1, &json[0], len);

            return IntegrityManifest::DeserializeFromJson(json, manifest);
        } catch (...) {
            return false;
        }
    }

    // =========================================================================
    // MerkleTree Implementation
    // =========================================================================

    void MerkleTree::Build(const std::vector<Hash256>& blockHashes) {
        m_levels.clear();
        
        if (blockHashes.empty()) {
            m_root.fill(0);
            return;
        }

        m_levels.push_back(blockHashes);

        while (m_levels.back().size() > 1) {
            const auto& currentLevel = m_levels.back();
            std::vector<Hash256> nextLevel;

            for (size_t i = 0; i < currentLevel.size(); i += 2) {
                Hash256 combined;
                std::vector<uint8_t> data(SHA256_HASH_SIZE * 2);
                
                std::memcpy(data.data(), currentLevel[i].data(), SHA256_HASH_SIZE);
                if (i + 1 < currentLevel.size()) {
                    std::memcpy(data.data() + SHA256_HASH_SIZE, currentLevel[i + 1].data(), SHA256_HASH_SIZE);
                } else {
                    std::memcpy(data.data() + SHA256_HASH_SIZE, currentLevel[i].data(), SHA256_HASH_SIZE);
                }
                
                CalculateSha256(data.data(), data.size(), combined);
                nextLevel.push_back(combined);
            }

            m_levels.push_back(std::move(nextLevel));
        }

        m_root = m_levels.back()[0];
    }

    bool MerkleTree::VerifyBlock(uint64_t blockIndex, const Hash256& blockHash) const {
        if (m_levels.empty() || blockIndex >= m_levels[0].size()) {
            return false;
        }

        // Recompute from the leaf up through the tree to verify against root
        Hash256 currentHash = blockHash;
        size_t idx = static_cast<size_t>(blockIndex);

        for (size_t level = 0; level < m_levels.size() - 1; level++) {
            const auto& currentLevel = m_levels[level];
            size_t siblingIdx = (idx % 2 == 0) ? idx + 1 : idx - 1;

            std::vector<uint8_t> data(SHA256_HASH_SIZE * 2);
            if (idx % 2 == 0) {
                std::memcpy(data.data(), currentHash.data(), SHA256_HASH_SIZE);
                if (siblingIdx < currentLevel.size()) {
                    std::memcpy(data.data() + SHA256_HASH_SIZE, currentLevel[siblingIdx].data(), SHA256_HASH_SIZE);
                } else {
                    std::memcpy(data.data() + SHA256_HASH_SIZE, currentHash.data(), SHA256_HASH_SIZE);
                }
            } else {
                std::memcpy(data.data(), currentLevel[siblingIdx].data(), SHA256_HASH_SIZE);
                std::memcpy(data.data() + SHA256_HASH_SIZE, currentHash.data(), SHA256_HASH_SIZE);
            }

            if (!CalculateSha256(data.data(), data.size(), currentHash)) {
                return false;
            }
            idx /= 2;
        }

        return currentHash == m_root;
    }

    std::vector<Hash256> MerkleTree::GetProofPath(uint64_t blockIndex) const {
        std::vector<Hash256> proof;
        
        if (m_levels.empty()) return proof;

        size_t idx = static_cast<size_t>(blockIndex);
        
        for (size_t level = 0; level < m_levels.size() - 1; level++) {
            const auto& currentLevel = m_levels[level];
            
            size_t siblingIdx = (idx % 2 == 0) ? idx + 1 : idx - 1;
            if (siblingIdx < currentLevel.size()) {
                proof.push_back(currentLevel[siblingIdx]);
            } else {
                proof.push_back(currentLevel[idx]);
            }
            
            idx /= 2;
        }

        return proof;
    }

    // =========================================================================
    // Convenience Functions
    // =========================================================================

    bool QuickVerifyFile(const std::wstring& filePath, const Hash256& expectedHash) {
        Hash256 actualHash;
        if (!CalculateFileSha256(filePath, actualHash)) {
            return false;
        }
        return actualHash == expectedHash;
    }

    std::wstring QuickFileHash(const std::wstring& filePath) {
        Hash256 hash;
        if (CalculateFileSha256(filePath, hash)) {
            return HashToHexString(hash);
        }
        return L"";
    }

} // namespace Integrity
} // namespace MigrationTool

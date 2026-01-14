// ============================================================================
// IntegrityVerifier.hpp
// Block-Level Integrity Verification Module for OpenWizz
//
// Purpose:
// - Merkle tree hashing for block-level integrity verification
// - Manifest file generation with per-file SHA-256 hashes
// - Verify-after-write mode for guaranteed data integrity
// - Corruption detection with precise block identification
//
// Security Features:
// - SHA-256 for all hashing operations
// - Block-level verification allows partial verification
// - Merkle tree enables efficient verification of large archives
// - Tamper-evident manifest files
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <array>
#include <memory>
#include <cstdint>
#include <functional>
#include <map>

namespace MigrationTool {
namespace Integrity {

    // =========================================================================
    // Constants
    // =========================================================================

    constexpr size_t SHA256_HASH_SIZE = 32;           // 256 bits
    constexpr size_t BLOCK_SIZE = 4 * 1024 * 1024;    // 4 MB blocks
    constexpr size_t MIN_FILE_FOR_MERKLE = 16 * 1024 * 1024;  // 16 MB minimum for Merkle

    // =========================================================================
    // Hash Types
    // =========================================================================

    using Hash256 = std::array<uint8_t, SHA256_HASH_SIZE>;

    /// <summary>
    /// Converts a hash to hex string
    /// </summary>
    std::wstring HashToHexString(const Hash256& hash);

    /// <summary>
    /// Converts hex string back to hash
    /// </summary>
    bool HexStringToHash(const std::wstring& hexStr, Hash256& outHash);

    // =========================================================================
    // File Entry in Manifest
    // =========================================================================

    struct ManifestEntry {
        std::wstring relativePath;      // Path relative to archive root
        uint64_t fileSize;              // Original file size
        Hash256 fileHash;               // SHA-256 of entire file
        uint64_t compressedSize;        // Size after compression (0 if uncompressed)
        std::wstring lastModified;      // ISO 8601 timestamp
        uint32_t attributes;            // File attributes
        
        // For large files: Merkle tree data
        bool hasMerkleTree;
        std::vector<Hash256> blockHashes;  // Hash of each block
        Hash256 merkleRoot;                // Root of Merkle tree
        
        ManifestEntry() : fileSize(0), compressedSize(0), attributes(0), hasMerkleTree(false) {
            fileHash.fill(0);
            merkleRoot.fill(0);
        }
    };

    // =========================================================================
    // Manifest Structure
    // =========================================================================

    /// <summary>
    /// Manifest file containing integrity data for all files in archive
    /// </summary>
    struct IntegrityManifest {
        static constexpr uint32_t MAGIC = 0x575A494D;  // "WZIM" (WiZz Integrity Manifest)
        static constexpr uint16_t VERSION = 1;

        uint32_t magic = MAGIC;
        uint16_t version = VERSION;
        uint64_t creationTime = 0;       // FILETIME
        std::wstring sourceComputer;     // Computer name where created
        std::wstring sourceUser;         // Username who created
        
        uint64_t totalFiles = 0;
        uint64_t totalSize = 0;
        uint64_t totalCompressedSize = 0;
        
        Hash256 manifestHash{};          // Self-hash (all entries)
        
        std::vector<ManifestEntry> entries;

        // Serialize to JSON-like format
        std::wstring SerializeToJson() const;
        static bool DeserializeFromJson(const std::wstring& json, IntegrityManifest& out);

        // Binary serialization
        std::vector<uint8_t> SerializeBinary() const;
        static bool DeserializeBinary(const uint8_t* data, size_t size, IntegrityManifest& out);
    };

    // =========================================================================
    // Verification Result
    // =========================================================================

    enum class VerificationStatus {
        Valid,               // All checks passed
        HashMismatch,        // File hash doesn't match
        BlockCorrupted,      // Specific block(s) corrupted
        FileMissing,         // File not found
        SizeMismatch,        // File size doesn't match
        ManifestInvalid,     // Manifest itself is corrupt
        ManifestMissing,     // No manifest found
        Error                // Verification error occurred
    };

    struct BlockVerificationResult {
        uint64_t blockIndex;
        bool valid;
        Hash256 expectedHash;
        Hash256 actualHash;
    };

    struct FileVerificationResult {
        std::wstring relativePath;
        VerificationStatus status = VerificationStatus::Error;
        std::wstring errorMessage;
        std::vector<BlockVerificationResult> corruptedBlocks;  // Only for BlockCorrupted
    };

    struct VerificationResult {
        bool success = false;
        VerificationStatus overallStatus = VerificationStatus::Error;
        uint64_t filesVerified = 0;
        uint64_t filesFailed = 0;
        uint64_t bytesVerified = 0;
        std::vector<FileVerificationResult> fileResults;
        std::wstring summaryMessage;
    };

    /// <summary>
    /// Progress callback for verification
    /// </summary>
    using VerificationProgress = std::function<void(
        int percentComplete,
        const std::wstring& currentFile,
        uint64_t bytesVerified
    )>;

    // =========================================================================
    // Hash Calculator
    // =========================================================================

    /// <summary>
    /// Calculate SHA-256 hash of data
    /// </summary>
    bool CalculateSha256(const uint8_t* data, size_t size, Hash256& outHash);

    /// <summary>
    /// Calculate SHA-256 hash of a file
    /// </summary>
    bool CalculateFileSha256(const std::wstring& filePath, Hash256& outHash);

    /// <summary>
    /// Calculate block hashes and Merkle root for a file
    /// </summary>
    bool CalculateFileMerkleTree(
        const std::wstring& filePath,
        std::vector<Hash256>& outBlockHashes,
        Hash256& outMerkleRoot);

    // =========================================================================
    // IntegrityVerifier Class
    // =========================================================================

    /// <summary>
    /// Main class for integrity verification operations
    /// </summary>
    class IntegrityVerifier {
    public:
        IntegrityVerifier();
        ~IntegrityVerifier();

        /// <summary>
        /// Generate integrity manifest for a directory
        /// </summary>
        /// <param name="rootPath">Root directory to scan</param>
        /// <param name="manifest">Output manifest</param>
        /// <param name="progress">Progress callback</param>
        /// <returns>true on success</returns>
        bool GenerateManifest(
            const std::wstring& rootPath,
            IntegrityManifest& manifest,
            VerificationProgress progress = nullptr);

        /// <summary>
        /// Verify files against manifest
        /// </summary>
        /// <param name="rootPath">Root directory to verify</param>
        /// <param name="manifest">Manifest to verify against</param>
        /// <param name="progress">Progress callback</param>
        /// <returns>Verification result</returns>
        VerificationResult VerifyAgainstManifest(
            const std::wstring& rootPath,
            const IntegrityManifest& manifest,
            VerificationProgress progress = nullptr);

        /// <summary>
        /// Verify a single file against its manifest entry
        /// </summary>
        FileVerificationResult VerifyFile(
            const std::wstring& filePath,
            const ManifestEntry& entry);

        /// <summary>
        /// Perform verify-after-write: copy source to dest and verify
        /// </summary>
        /// <param name="sourcePath">Source file/directory</param>
        /// <param name="destPath">Destination path</param>
        /// <param name="progress">Progress callback</param>
        /// <returns>true if copy and verification both succeeded</returns>
        bool VerifyAfterWrite(
            const std::wstring& sourcePath,
            const std::wstring& destPath,
            VerificationProgress progress = nullptr);

        /// <summary>
        /// Save manifest to file
        /// </summary>
        bool SaveManifest(const IntegrityManifest& manifest, const std::wstring& filePath);

        /// <summary>
        /// Load manifest from file
        /// </summary>
        bool LoadManifest(const std::wstring& filePath, IntegrityManifest& manifest);

        /// <summary>
        /// Cancel ongoing operation
        /// </summary>
        void Cancel() { m_cancelled = true; }
        bool IsCancelled() const { return m_cancelled; }

    private:
        bool m_cancelled = false;

        bool GenerateEntryForFile(const std::wstring& filePath, 
                                  const std::wstring& relativePath,
                                  ManifestEntry& entry);
        Hash256 CalculateMerkleRoot(const std::vector<Hash256>& leaves);
    };

    // =========================================================================
    // Merkle Tree Utilities
    // =========================================================================

    /// <summary>
    /// Merkle tree node for efficient verification
    /// </summary>
    class MerkleTree {
    public:
        MerkleTree() = default;
        
        /// <summary>
        /// Build tree from block hashes
        /// </summary>
        void Build(const std::vector<Hash256>& blockHashes);

        /// <summary>
        /// Get the root hash
        /// </summary>
        const Hash256& GetRoot() const { return m_root; }

        /// <summary>
        /// Verify a single block with proof
        /// </summary>
        bool VerifyBlock(uint64_t blockIndex, const Hash256& blockHash) const;

        /// <summary>
        /// Get proof path for a block (hashes needed to verify)
        /// </summary>
        std::vector<Hash256> GetProofPath(uint64_t blockIndex) const;

    private:
        Hash256 m_root;
        std::vector<std::vector<Hash256>> m_levels;  // All levels of tree
    };

    // =========================================================================
    // Convenience Functions
    // =========================================================================

    /// <summary>
    /// Quick verification of a single file
    /// </summary>
    bool QuickVerifyFile(const std::wstring& filePath, const Hash256& expectedHash);

    /// <summary>
    /// Quick hash calculation for display
    /// </summary>
    std::wstring QuickFileHash(const std::wstring& filePath);

} // namespace Integrity
} // namespace MigrationTool

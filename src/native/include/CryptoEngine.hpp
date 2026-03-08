// ============================================================================
// CryptoEngine.hpp
// Military-Grade Encryption Module for OpenWizz
//
// Purpose:
// - AES-256-GCM encryption (authenticated encryption)
// - Argon2id key derivation (memory-hard, GPU-resistant)
// - Ephemeral key wrapping with user password
// - Recovery key generation and verification
// - Secure memory handling
//
// Security Features:
// - GCM mode provides both encryption AND integrity (tamper detection)
// - Argon2id prevents brute-force attacks even with powerful GPUs
// - Ephemeral keys allow recovery key feature
// - All sensitive data zeroed on destruction
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <memory>
#include <array>
#include <cstdint>

// Undefine Windows macros that conflict with our method names
#ifdef EncryptFile
#undef EncryptFile
#endif
#ifdef DecryptFile
#undef DecryptFile
#endif

namespace MigrationTool {
namespace Crypto {

    // =========================================================================
    // Constants
    // =========================================================================

    constexpr size_t AES_KEY_SIZE = 32;       // 256 bits
    constexpr size_t AES_IV_SIZE = 12;        // 96 bits (GCM recommended)
    constexpr size_t AES_TAG_SIZE = 16;       // 128 bits (GCM auth tag)
    constexpr size_t SALT_SIZE = 32;          // 256 bits
    constexpr size_t RECOVERY_KEY_SIZE = 32;  // 256 bits

    // Argon2id parameters (OWASP recommendations)
    constexpr uint32_t ARGON2_MEMORY_KB = 65536;  // 64 MB
    constexpr uint32_t ARGON2_ITERATIONS = 3;     // Time cost
    constexpr uint32_t ARGON2_PARALLELISM = 4;    // Parallel threads

    // =========================================================================
    // Secure Memory Types
    // =========================================================================

    /// <summary>
    /// Secure byte array that zeros memory on destruction
    /// </summary>
    class SecureBytes {
    public:
        SecureBytes() = default;
        explicit SecureBytes(size_t size);
        SecureBytes(const uint8_t* data, size_t size);
        ~SecureBytes();

        // Non-copyable, movable
        SecureBytes(const SecureBytes&) = delete;
        SecureBytes& operator=(const SecureBytes&) = delete;
        SecureBytes(SecureBytes&& other) noexcept;
        SecureBytes& operator=(SecureBytes&& other) noexcept;

        uint8_t* Data() { return m_data.data(); }
        const uint8_t* Data() const { return m_data.data(); }
        size_t Size() const { return m_data.size(); }
        bool Empty() const { return m_data.empty(); }
        
        void Clear();
        void Resize(size_t newSize);

    private:
        std::vector<uint8_t> m_data;
        void SecureZero();
    };

    // =========================================================================
    // Encryption Header Structure
    // =========================================================================

    /// <summary>
    /// Header stored at the beginning of encrypted files
    /// Contains all information needed for decryption (except the password)
    /// </summary>
    struct EncryptionHeader {
        static constexpr uint32_t MAGIC = 0x575A4352; // "WZCR" (WiZz CRypto)
        static constexpr uint16_t VERSION = 1;

        uint32_t magic = MAGIC;
        uint16_t version = VERSION;
        uint16_t reserved = 0;
        
        // Argon2 parameters (stored for future-proofing)
        uint32_t argon2Memory = ARGON2_MEMORY_KB;
        uint32_t argon2Iterations = ARGON2_ITERATIONS;
        uint32_t argon2Parallelism = ARGON2_PARALLELISM;
        
        // Key derivation salt
        std::array<uint8_t, SALT_SIZE> salt{};
        
        // Wrapped ephemeral key (encrypted with password-derived key)
        std::array<uint8_t, AES_KEY_SIZE + AES_TAG_SIZE> wrappedKey{};
        std::array<uint8_t, AES_IV_SIZE> keyWrapIv{};
        
        // Optional: Recovery key wrapped ephemeral key
        // Note: Using uint8_t instead of bool for consistent serialization size (1 byte)
        uint8_t hasRecoveryKey = 0;
        std::array<uint8_t, AES_KEY_SIZE + AES_TAG_SIZE> recoveryWrappedKey{};
        std::array<uint8_t, AES_IV_SIZE> recoveryKeyWrapIv{};
        std::array<uint8_t, SALT_SIZE> recoveryKeySalt{};

        // Serialize/deserialize
        std::vector<uint8_t> Serialize() const;
        static bool Deserialize(const uint8_t* data, size_t size, EncryptionHeader& out);
        static size_t SerializedSize(bool withRecovery);
    };

    // =========================================================================
    // Key Derivation
    // =========================================================================

    /// <summary>
    /// Derives an encryption key from a password using Argon2id
    /// </summary>
    /// <param name="password">User password</param>
    /// <param name="salt">Salt (should be random, stored with encrypted data)</param>
    /// <param name="outKey">Output key buffer (must be AES_KEY_SIZE)</param>
    /// <returns>true on success</returns>
    bool DeriveKeyArgon2(
        const std::wstring& password,
        const uint8_t* salt,
        size_t saltSize,
        uint8_t* outKey,
        size_t keySize);

    /// <summary>
    /// Generates cryptographically secure random bytes
    /// </summary>
    bool GenerateRandomBytes(uint8_t* buffer, size_t size);

    /// <summary>
    /// Generates a human-readable recovery key (32 chars, groups of 5)
    /// Format: XXXXX-XXXXX-XXXXX-XXXXX-XXXXX-XXXXX
    /// </summary>
    std::wstring GenerateRecoveryKey();

    /// <summary>
    /// Converts recovery key string back to bytes
    /// </summary>
    bool RecoveryKeyToBytes(const std::wstring& recoveryKey, uint8_t* outBytes, size_t size);

    // =========================================================================
    // AES-256-GCM Encryption
    // =========================================================================

    /// <summary>
    /// Result of encryption/decryption operations
    /// </summary>
    struct CryptoResult {
        bool success = false;
        std::wstring errorMessage;
        size_t bytesProcessed = 0;
    };

    /// <summary>
    /// Encrypts data using AES-256-GCM
    /// </summary>
    /// <param name="plaintext">Data to encrypt</param>
    /// <param name="plaintextSize">Size of plaintext</param>
    /// <param name="key">256-bit encryption key</param>
    /// <param name="iv">96-bit initialization vector (will be generated if nullptr)</param>
    /// <param name="aad">Additional authenticated data (optional)</param>
    /// <param name="aadSize">Size of AAD</param>
    /// <param name="ciphertext">Output buffer (must be plaintextSize + AES_TAG_SIZE)</param>
    /// <param name="outIv">Output IV (must be AES_IV_SIZE)</param>
    /// <returns>Encryption result</returns>
    CryptoResult EncryptAesGcm(
        const uint8_t* plaintext, size_t plaintextSize,
        const uint8_t* key,
        const uint8_t* iv,
        const uint8_t* aad, size_t aadSize,
        uint8_t* ciphertext,
        uint8_t* outIv);

    /// <summary>
    /// Decrypts data using AES-256-GCM
    /// Verifies authentication tag - fails if data was tampered
    /// </summary>
    CryptoResult DecryptAesGcm(
        const uint8_t* ciphertext, size_t ciphertextSize,
        const uint8_t* key,
        const uint8_t* iv,
        const uint8_t* aad, size_t aadSize,
        uint8_t* plaintext);

    // =========================================================================
    // CryptoEngine Class
    // =========================================================================

    /// <summary>
    /// Main encryption engine for file/archive encryption
    /// </summary>
    class CryptoEngine {
    public:
        CryptoEngine();
        ~CryptoEngine();

        // Non-copyable
        CryptoEngine(const CryptoEngine&) = delete;
        CryptoEngine& operator=(const CryptoEngine&) = delete;

        /// <summary>
        /// Initialize with password (generates ephemeral key internally)
        /// </summary>
        /// <param name="password">User password</param>
        /// <param name="generateRecoveryKey">Generate a recovery key</param>
        /// <returns>Recovery key string if generated, empty otherwise</returns>
        std::wstring Initialize(const std::wstring& password, bool generateRecoveryKey = false);

        /// <summary>
        /// Initialize from existing header (for decryption)
        /// </summary>
        /// <param name="header">Header read from encrypted file</param>
        /// <param name="password">User password or recovery key</param>
        /// <param name="isRecoveryKey">True if using recovery key</param>
        /// <returns>true if password/recovery key is correct</returns>
        bool InitializeFromHeader(
            const EncryptionHeader& header,
            const std::wstring& passwordOrRecoveryKey,
            bool isRecoveryKey = false);

        /// <summary>
        /// Get the encryption header to store with encrypted file
        /// </summary>
        const EncryptionHeader& GetHeader() const { return m_header; }

        /// <summary>
        /// Encrypt a file
        /// </summary>
        /// <param name="inputPath">Path to plaintext file</param>
        /// <param name="outputPath">Path for encrypted output</param>
        /// <returns>Encryption result</returns>
        CryptoResult EncryptFile(
            const std::wstring& inputPath,
            const std::wstring& outputPath);

        /// <summary>
        /// Decrypt a file
        /// </summary>
        CryptoResult DecryptFile(
            const std::wstring& inputPath,
            const std::wstring& outputPath);

        /// <summary>
        /// Encrypt data in memory
        /// </summary>
        CryptoResult Encrypt(
            const uint8_t* input, size_t inputSize,
            std::vector<uint8_t>& output);

        /// <summary>
        /// Decrypt data in memory
        /// </summary>
        CryptoResult Decrypt(
            const uint8_t* input, size_t inputSize,
            std::vector<uint8_t>& output);

        /// <summary>
        /// Check if engine is initialized and ready
        /// </summary>
        bool IsInitialized() const { return m_initialized; }

        /// <summary>
        /// Verify password without full decryption
        /// </summary>
        static bool VerifyPassword(
            const EncryptionHeader& header,
            const std::wstring& password);

    private:
        bool m_initialized = false;
        EncryptionHeader m_header;
        SecureBytes m_ephemeralKey;  // The actual encryption key

        bool WrapKey(const uint8_t* keyToWrap, const uint8_t* wrappingKey,
                     const uint8_t* iv, uint8_t* wrappedKey);
        bool UnwrapKey(const uint8_t* wrappedKey, const uint8_t* unwrappingKey,
                       const uint8_t* iv, uint8_t* unwrappedKey);
    };

    // =========================================================================
    // Streaming Encryption for Large Files
    // =========================================================================

    /// <summary>
    /// Streaming encryptor for large files (processes in chunks)
    /// </summary>
    class StreamingEncryptor {
    public:
        static constexpr size_t CHUNK_SIZE = 4 * 1024 * 1024; // 4 MB chunks

        StreamingEncryptor(const uint8_t* key);
        ~StreamingEncryptor();

        /// <summary>
        /// Process next chunk of data
        /// </summary>
        CryptoResult ProcessChunk(
            const uint8_t* input, size_t inputSize,
            uint8_t* output, size_t& outputSize,
            bool isFinalChunk);

        /// <summary>
        /// Get the IV used for this chunk (needed for decryption)
        /// </summary>
        const uint8_t* GetChunkIv() const { return m_currentIv.data(); }

    private:
        SecureBytes m_key;
        std::array<uint8_t, AES_IV_SIZE> m_currentIv;
        uint64_t m_chunkCounter = 0;
        
        void DeriveChunkIv();
    };

    /// <summary>
    /// Streaming decryptor for large files
    /// </summary>
    class StreamingDecryptor {
    public:
        StreamingDecryptor(const uint8_t* key);
        ~StreamingDecryptor();

        CryptoResult ProcessChunk(
            const uint8_t* input, size_t inputSize,
            const uint8_t* chunkIv,
            uint8_t* output, size_t& outputSize);

    private:
        SecureBytes m_key;
    };

    // =========================================================================
    // CryptoProvider - Streaming Encryption for Archive Transit Security
    // =========================================================================

    /// <summary>
    /// High-level provider that integrates AES-256-GCM encryption with the
    /// zstd streaming compression pipeline. Processes data in chunks so that
    /// encryption happens "à la volée" (on-the-fly) during compression,
    /// keeping memory usage constant regardless of archive size.
    ///
    /// Uses exclusively Windows CNG (Bcrypt.dll) — zero external dependencies.
    /// Key derivation: BCryptDeriveKeyPBKDF2 with random salt stored in the
    /// .wizz file header.
    /// </summary>
    class CryptoProvider {
    public:
        CryptoProvider();
        ~CryptoProvider();

        CryptoProvider(const CryptoProvider&) = delete;
        CryptoProvider& operator=(const CryptoProvider&) = delete;

        /// <summary>
        /// Begin an encryption session for archive export.
        /// Derives key via PBKDF2, generates ephemeral key + salt stored in header.
        /// </summary>
        /// <param name="password">User password</param>
        /// <param name="generateRecovery">If true, a recovery key is returned</param>
        /// <returns>Recovery key string (empty if not requested or on error)</returns>
        std::wstring BeginEncrypt(const std::wstring& password, bool generateRecovery = false);

        /// <summary>
        /// Begin a decryption session for archive import.
        /// Reads header from the given buffer and unwraps the ephemeral key.
        /// </summary>
        /// <param name="headerData">Serialized EncryptionHeader bytes</param>
        /// <param name="headerSize">Size of headerData</param>
        /// <param name="password">User password or recovery key</param>
        /// <param name="isRecoveryKey">True when password is actually a recovery key</param>
        /// <returns>true if password is correct</returns>
        bool BeginDecrypt(const uint8_t* headerData, size_t headerSize,
                          const std::wstring& password, bool isRecoveryKey = false);

        /// <summary>
        /// Encrypt the next chunk that comes out of the zstd compressor.
        /// Thread-safe for a single producer.
        /// </summary>
        /// <param name="compressedChunk">Input (compressed) data</param>
        /// <param name="chunkSize">Size of the input chunk</param>
        /// <param name="output">Output buffer (must be at least chunkSize + AES_TAG_SIZE + AES_IV_SIZE)</param>
        /// <param name="outputSize">Receives the actual output size written</param>
        /// <returns>CryptoResult with success/error info</returns>
        CryptoResult EncryptChunk(const uint8_t* compressedChunk, size_t chunkSize,
                                  uint8_t* output, size_t& outputSize);

        /// <summary>
        /// Decrypt the next chunk read from an encrypted archive.
        /// Output is fed into the zstd decompressor.
        /// </summary>
        /// <param name="encryptedChunk">Input (IV + ciphertext + tag)</param>
        /// <param name="encryptedSize">Size of the input chunk</param>
        /// <param name="output">Output buffer (must be at least encryptedSize)</param>
        /// <param name="outputSize">Receives the actual plaintext size written</param>
        /// <returns>CryptoResult — on auth failure errorMessage contains "Authentication failed"</returns>
        CryptoResult DecryptChunk(const uint8_t* encryptedChunk, size_t encryptedSize,
                                  uint8_t* output, size_t& outputSize);

        /// <summary>
        /// Get the serialized header to write at the beginning of the .wizz file.
        /// Only valid after BeginEncrypt().
        /// </summary>
        std::vector<uint8_t> GetSerializedHeader() const;

        /// <summary>
        /// Check if the provider is ready for encrypt/decrypt operations.
        /// </summary>
        bool IsReady() const { return m_engine.IsInitialized(); }

    private:
        CryptoEngine m_engine;
        uint64_t m_chunkCounter = 0;

        /// Derives a per-chunk IV from the header keyWrapIv + chunk counter.
        void DeriveChunkIv(std::array<uint8_t, AES_IV_SIZE>& iv) const;
    };

    // =========================================================================
    // Certificate-Based Encryption
    // =========================================================================

    struct CertificateInfo {
        std::wstring subjectName;      // e.g. L"CN=OpenWizz Backup"
        std::wstring thumbprint;       // SHA-1 hex thumbprint
        std::wstring storeName;        // e.g. L"MY" (personal store)
        bool useMachineStore = false;  // CERT_SYSTEM_STORE_LOCAL_MACHINE vs CURRENT_USER
    };

    /// <summary>
    /// Encrypts the ephemeral key using an RSA certificate from the Windows
    /// certificate store so the archive can be decrypted without a password.
    /// </summary>
    class CertificateCryptoProvider {
    public:
        CertificateCryptoProvider();
        ~CertificateCryptoProvider();

        CertificateCryptoProvider(const CertificateCryptoProvider&) = delete;
        CertificateCryptoProvider& operator=(const CertificateCryptoProvider&) = delete;

        /// <summary>
        /// Wrap (encrypt) the given key using the public key from a certificate.
        /// Returns the wrapped blob that can be stored alongside the archive.
        /// </summary>
        bool WrapKeyWithCertificate(
            const uint8_t* keyToWrap, size_t keySize,
            const CertificateInfo& cert,
            std::vector<uint8_t>& wrappedBlob);

        /// <summary>
        /// Unwrap (decrypt) the key using the private key from a certificate.
        /// </summary>
        bool UnwrapKeyWithCertificate(
            const uint8_t* wrappedBlob, size_t blobSize,
            const CertificateInfo& cert,
            uint8_t* outKey, size_t keySize);

        /// <summary>
        /// Lists certificates suitable for key wrapping from a given store.
        /// </summary>
        static std::vector<CertificateInfo> ListAvailableCertificates(
            const std::wstring& storeName = L"MY",
            bool machineStore = false);
    };

} // namespace Crypto
} // namespace MigrationTool

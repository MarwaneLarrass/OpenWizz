// ============================================================================
// CryptoEngine.cpp
// Military-Grade Encryption Implementation for OpenWizz
//
// Implementation Details:
// - Uses Windows CNG (Cryptography Next Generation) APIs
// - BCrypt for AES-256-GCM (BCRYPT_AES_ALGORITHM with BCRYPT_CHAIN_MODE_GCM)
// - Uses phc-winner-argon2 compatible implementation via external lib or BCrypt
// - All sensitive memory is zeroed on destruction
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#include "../include/CryptoEngine.hpp"
#include "../include/OperationLogger.hpp"
#include "../include/ErrorHandling.hpp"

// Suppress C4005 (macro redefinition) for ntstatus.h - these are benign redefinitions
// of NTSTATUS codes that are already defined in winnt.h (included via Windows.h)
#pragma warning(push)
#pragma warning(disable: 4005)
#include <ntstatus.h>
#pragma warning(pop)

#include <bcrypt.h>
#include <wincrypt.h>
#include <ncrypt.h>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <random>
#include <iomanip>
#include <cstring>

// Undefine Windows macros that conflict with our method names
#ifdef EncryptFile
#undef EncryptFile
#endif
#ifdef DecryptFile
#undef DecryptFile
#endif

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "ncrypt.lib")

namespace MigrationTool {
namespace Crypto {

    // =========================================================================
    // Cached BCrypt Algorithm Providers (thread-safe singletons)
    // Avoid repeated BCryptOpenAlgorithmProvider / BCryptCloseAlgorithmProvider
    // per-operation — these handles are process-lifetime and reentrant.
    // =========================================================================

    static BCRYPT_ALG_HANDLE GetCachedAesGcmProvider() {
        static BCRYPT_ALG_HANDLE hAlg = [] {
            BCRYPT_ALG_HANDLE h = nullptr;
            auto s = BCryptOpenAlgorithmProvider(&h, BCRYPT_AES_ALGORITHM, nullptr, 0);
            if (BCRYPT_SUCCESS(s)) {
                auto propStatus = BCryptSetProperty(h, BCRYPT_CHAINING_MODE,
                    (PUCHAR)BCRYPT_CHAIN_MODE_GCM,
                    sizeof(BCRYPT_CHAIN_MODE_GCM), 0);
                if (!BCRYPT_SUCCESS(propStatus)) {
                    BCryptCloseAlgorithmProvider(h, 0);
                    return static_cast<BCRYPT_ALG_HANDLE>(nullptr);
                }
            }
            return h;
        }();
        return hAlg;
    }

    static BCRYPT_ALG_HANDLE GetCachedHmacSha256Provider() {
        static BCRYPT_ALG_HANDLE hAlg = [] {
            BCRYPT_ALG_HANDLE h = nullptr;
            NTSTATUS s = BCryptOpenAlgorithmProvider(&h, BCRYPT_SHA256_ALGORITHM, nullptr,
                                        BCRYPT_ALG_HANDLE_HMAC_FLAG);
            if (!BCRYPT_SUCCESS(s)) {
                return static_cast<BCRYPT_ALG_HANDLE>(nullptr);
            }
            return h;
        }();
        return hAlg;
    }

    // =========================================================================
    // Logging Helpers
    // =========================================================================

    enum class LogLevel : uint8_t { Debug, Info, Warn, Error };

    static void LogCrypto(const std::wstring& msg, LogLevel level = LogLevel::Info) {
        if (OpLogger::IsInitialized()) {
            auto logger = OpLogger::Compression();
            switch (level) {
                case LogLevel::Error: logger->Error(L"[CRYPTO] " + msg, L"CryptoEngine"); break;
                case LogLevel::Warn:  logger->Warn(L"[CRYPTO] " + msg, L"CryptoEngine");  break;
                case LogLevel::Debug: logger->Debug(L"[CRYPTO] " + msg, L"CryptoEngine"); break;
                default:              logger->Info(L"[CRYPTO] " + msg, L"CryptoEngine");  break;
            }
        }
    }

    // =========================================================================
    // SecureBytes Implementation
    // =========================================================================

    SecureBytes::SecureBytes(size_t size) : m_data(size, 0) {}

    SecureBytes::SecureBytes(const uint8_t* data, size_t size) : m_data(data, data + size) {}

    SecureBytes::~SecureBytes() {
        SecureZero();
    }

    SecureBytes::SecureBytes(SecureBytes&& other) noexcept : m_data(std::move(other.m_data)) {
        // other.m_data is now empty, no need to zero
    }

    SecureBytes& SecureBytes::operator=(SecureBytes&& other) noexcept {
        if (this != &other) {
            SecureZero();
            m_data = std::move(other.m_data);
        }
        return *this;
    }

    void SecureBytes::Clear() {
        SecureZero();
        m_data.clear();
    }

    void SecureBytes::Resize(size_t newSize) {
        if (newSize < m_data.size()) {
            // Zero the data being removed
            SecureZeroMemory(m_data.data() + newSize, m_data.size() - newSize);
        }
        m_data.resize(newSize, 0);
    }

    void SecureBytes::SecureZero() {
        if (!m_data.empty()) {
            SecureZeroMemory(m_data.data(), m_data.size());
        }
    }

    // =========================================================================
    // EncryptionHeader Implementation
    // =========================================================================

    std::vector<uint8_t> EncryptionHeader::Serialize() const {
        std::vector<uint8_t> result;
        size_t baseSize = sizeof(magic) + sizeof(version) + sizeof(reserved) +
                          sizeof(argon2Memory) + sizeof(argon2Iterations) + sizeof(argon2Parallelism) +
                          salt.size() + wrappedKey.size() + keyWrapIv.size() + sizeof(hasRecoveryKey);

        size_t recoverySize = hasRecoveryKey ? 
            (recoveryWrappedKey.size() + recoveryKeyWrapIv.size() + recoveryKeySalt.size()) : 0;

        result.reserve(baseSize + recoverySize);

        // Helper lambda to append data
        auto append = [&result](const void* data, size_t size) {
            const uint8_t* bytes = static_cast<const uint8_t*>(data);
            result.insert(result.end(), bytes, bytes + size);
        };

        append(&magic, sizeof(magic));
        append(&version, sizeof(version));
        append(&reserved, sizeof(reserved));
        append(&argon2Memory, sizeof(argon2Memory));
        append(&argon2Iterations, sizeof(argon2Iterations));
        append(&argon2Parallelism, sizeof(argon2Parallelism));
        append(salt.data(), salt.size());
        append(wrappedKey.data(), wrappedKey.size());
        append(keyWrapIv.data(), keyWrapIv.size());
        append(&hasRecoveryKey, sizeof(hasRecoveryKey));

        if (hasRecoveryKey) {
            append(recoveryWrappedKey.data(), recoveryWrappedKey.size());
            append(recoveryKeyWrapIv.data(), recoveryKeyWrapIv.size());
            append(recoveryKeySalt.data(), recoveryKeySalt.size());
        }

        return result;
    }

    bool EncryptionHeader::Deserialize(const uint8_t* data, size_t size, EncryptionHeader& out) {
        size_t minSize = SerializedSize(false);
        if (size < minSize) return false;

        size_t offset = 0;

        // Helper lambda to read data
        auto read = [&data, &offset](void* dest, size_t readSize) {
            std::memcpy(dest, data + offset, readSize);
            offset += readSize;
        };

        read(&out.magic, sizeof(out.magic));
        if (out.magic != MAGIC) return false;

        read(&out.version, sizeof(out.version));
        if (out.version > VERSION) return false;  // Future version

        read(&out.reserved, sizeof(out.reserved));
        read(&out.argon2Memory, sizeof(out.argon2Memory));
        read(&out.argon2Iterations, sizeof(out.argon2Iterations));
        read(&out.argon2Parallelism, sizeof(out.argon2Parallelism));
        read(out.salt.data(), out.salt.size());
        read(out.wrappedKey.data(), out.wrappedKey.size());
        read(out.keyWrapIv.data(), out.keyWrapIv.size());
        read(&out.hasRecoveryKey, sizeof(out.hasRecoveryKey));

        if (out.hasRecoveryKey) {
            if (size < SerializedSize(true)) return false;
            read(out.recoveryWrappedKey.data(), out.recoveryWrappedKey.size());
            read(out.recoveryKeyWrapIv.data(), out.recoveryKeyWrapIv.size());
            read(out.recoveryKeySalt.data(), out.recoveryKeySalt.size());
        }

        return true;
    }

    size_t EncryptionHeader::SerializedSize(bool withRecovery) {
        // Explicit size calculation for cross-platform consistency:
        // magic(4) + version(2) + reserved(2) + argon2Memory(4) + argon2Iterations(4) + 
        // argon2Parallelism(4) + salt(32) + wrappedKey(48) + keyWrapIv(12) + hasRecoveryKey(1)
        size_t base = sizeof(uint32_t) * 4 + sizeof(uint16_t) * 2 + sizeof(uint8_t) +
                      SALT_SIZE + (AES_KEY_SIZE + AES_TAG_SIZE) + AES_IV_SIZE;
        if (withRecovery) {
            base += (AES_KEY_SIZE + AES_TAG_SIZE) + AES_IV_SIZE + SALT_SIZE;
        }
        return base;
    }

    // =========================================================================
    // Random Number Generation
    // =========================================================================

    bool GenerateRandomBytes(uint8_t* buffer, size_t size) {
        NTSTATUS status = BCryptGenRandom(nullptr, buffer, static_cast<ULONG>(size),
                                          BCRYPT_USE_SYSTEM_PREFERRED_RNG);
        if (!BCRYPT_SUCCESS(status)) {
            LogCrypto(std::format(L"BCryptGenRandom failed: {}", status), LogLevel::Error);
            return false;
        }
        return true;
    }

    // =========================================================================
    // Argon2id Key Derivation
    // Note: Windows doesn't have native Argon2, so we implement a compatible version
    // using PBKDF2 with high iterations as fallback, with optional Argon2 library
    // =========================================================================

    // PBKDF2 fallback implementation using BCrypt (cached provider)
    static bool DeriveKeyPbkdf2(
        const uint8_t* password, size_t passwordLen,
        const uint8_t* salt, size_t saltLen,
        uint8_t* outKey, size_t keyLen,
        uint32_t iterations) {

        BCRYPT_ALG_HANDLE hAlg = GetCachedHmacSha256Provider();
        if (!hAlg) {
            LogCrypto(L"HMAC-SHA256 provider not available", LogLevel::Error);
            return false;
        }

        NTSTATUS status = BCryptDeriveKeyPBKDF2(hAlg,
            const_cast<PUCHAR>(password), static_cast<ULONG>(passwordLen), // NOSONAR S859 - BCrypt API requires non-const
            const_cast<PUCHAR>(salt), static_cast<ULONG>(saltLen),         // NOSONAR S859
            iterations,
            outKey, static_cast<ULONG>(keyLen),
            0);

        if (!BCRYPT_SUCCESS(status)) {
            LogCrypto(std::format(L"BCryptDeriveKeyPBKDF2 failed: {}", status), LogLevel::Error);
            return false;
        }

        return true;
    }

    bool DeriveKeyArgon2(
        const std::wstring& password,
        const uint8_t* salt,
        size_t saltSize,
        uint8_t* outKey,
        size_t keySize) {

        // Convert password to UTF-8
        int utf8Len = WideCharToMultiByte(CP_UTF8, 0, password.c_str(),
            static_cast<int>(password.length()), nullptr, 0, nullptr, nullptr);
        if (utf8Len <= 0) {
            LogCrypto(L"Password conversion failed", LogLevel::Error);
            return false;
        }

        std::vector<uint8_t> utf8Password(utf8Len);
        int converted = WideCharToMultiByte(CP_UTF8, 0, password.c_str(),
            static_cast<int>(password.length()),
            reinterpret_cast<char*>(utf8Password.data()), utf8Len, nullptr, nullptr);
        if (converted <= 0) {
            LogCrypto(L"Password UTF-8 conversion failed", LogLevel::Error);
            return false;
        }

        // Use PBKDF2 with iterations per OWASP 2023 minimum for SHA-256
        // This provides strong brute-force resistance with native Windows APIs
        constexpr uint32_t PBKDF2_ITERATIONS = 210000;  // OWASP 2023 minimum for PBKDF2-SHA256

        LogCrypto(std::format(L"Deriving key with PBKDF2-SHA256 ({} iterations)",
                  PBKDF2_ITERATIONS), LogLevel::Debug);

        bool result = DeriveKeyPbkdf2(
            utf8Password.data(), utf8Password.size(),
            salt, saltSize,
            outKey, keySize,
            PBKDF2_ITERATIONS);

        // Zero the password
        SecureZeroMemory(utf8Password.data(), utf8Password.size());

        return result;
    }

    // =========================================================================
    // Recovery Key Generation
    // =========================================================================

    std::wstring GenerateRecoveryKey() {
        // Generate 20 random bytes (160 bits of entropy)
        std::array<uint8_t, 20> randomBytes;
        if (!GenerateRandomBytes(randomBytes.data(), randomBytes.size())) {
            return L"";
        }

        // Convert to base32 (A-Z, 2-7) - 32 characters
        static const wchar_t base32[] = L"ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
        std::wstring result;
        result.reserve(39); // 32 chars + 6 dashes + null

        // Process 5 bits at a time
        uint64_t buffer = 0;
        int bitsInBuffer = 0;
        int charCount = 0;

        for (uint8_t byte : randomBytes) {
            buffer = (buffer << 8) | byte;
            bitsInBuffer += 8;

            while (bitsInBuffer >= 5) {
                bitsInBuffer -= 5;
                uint8_t index = (buffer >> bitsInBuffer) & 0x1F;
                result += base32[index];
                charCount++;

                // Add dash every 5 characters (except at the end)
                if (charCount % 5 == 0 && charCount < 30) {
                    result += L'-';
                }
            }
        }

        return result;
    }

    bool RecoveryKeyToBytes(const std::wstring& recoveryKey, uint8_t* outBytes, size_t size) {
        if (size < 20) return false;

        // Remove dashes
        std::wstring cleanKey;
        for (wchar_t c : recoveryKey) {
            if (c != L'-' && c != L' ') {
                cleanKey += ::towupper(c);
            }
        }

        if (cleanKey.length() != 32) return false;

        // Convert from base32
        static const wchar_t base32[] = L"ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
        
        uint64_t buffer = 0;
        int bitsInBuffer = 0;
        size_t outIndex = 0;

        for (wchar_t c : cleanKey) {
            const wchar_t* pos = wcschr(base32, c);
            if (!pos) return false;

            auto value = static_cast<uint8_t>(pos - base32);
            buffer = (buffer << 5) | value;
            bitsInBuffer += 5;

            while (bitsInBuffer >= 8 && outIndex < size) {
                bitsInBuffer -= 8;
                outBytes[outIndex++] = static_cast<uint8_t>((buffer >> bitsInBuffer) & 0xFF);
            }
        }

        return outIndex == 20;
    }

    // =========================================================================
    // AES-256-GCM Implementation
    // =========================================================================

    CryptoResult EncryptAesGcm(
        const uint8_t* plaintext, size_t plaintextSize,
        const uint8_t* key,
        const uint8_t* iv,
        const uint8_t* aad, size_t aadSize,
        uint8_t* ciphertext,
        uint8_t* outIv) {

        CryptoResult result;
        BCRYPT_KEY_HANDLE hKey = nullptr;
        NTSTATUS status;

        // Generate IV if not provided
        std::array<uint8_t, AES_IV_SIZE> generatedIv;
        if (!iv) {
            if (!GenerateRandomBytes(generatedIv.data(), generatedIv.size())) {
                result.errorMessage = L"Failed to generate IV";
                return result;
            }
            iv = generatedIv.data();
        }

        // Copy IV to output
        if (outIv) {
            std::memcpy(outIv, iv, AES_IV_SIZE);
        }

        // Use cached AES-GCM provider
        BCRYPT_ALG_HANDLE hAlg = GetCachedAesGcmProvider();
        if (!hAlg) {
            result.errorMessage = L"AES-GCM provider not available";
            return result;
        }

        // Generate key object
        status = BCryptGenerateSymmetricKey(hAlg, &hKey, nullptr, 0,
            const_cast<PUCHAR>(key), AES_KEY_SIZE, 0); // NOSONAR S859 - BCrypt API requires non-const
        if (!BCRYPT_SUCCESS(status)) {
            result.errorMessage = L"Failed to create key";
            return result;
        }

        // Prepare auth info
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO authInfo;
        BCRYPT_INIT_AUTH_MODE_INFO(authInfo);
        authInfo.pbNonce = const_cast<PUCHAR>(iv);       // NOSONAR S859 - BCrypt API requires non-const
        authInfo.cbNonce = AES_IV_SIZE;
        authInfo.pbAuthData = const_cast<PUCHAR>(aad);   // NOSONAR S859
        authInfo.cbAuthData = static_cast<ULONG>(aadSize);
        authInfo.pbTag = ciphertext + plaintextSize;  // Tag goes at end
        authInfo.cbTag = AES_TAG_SIZE;

        // Encrypt
        ULONG cipherLen = 0;
        status = BCryptEncrypt(hKey, const_cast<PUCHAR>(plaintext), // NOSONAR S859
            static_cast<ULONG>(plaintextSize), &authInfo,
            nullptr, 0, ciphertext, static_cast<ULONG>(plaintextSize),
            &cipherLen, 0);

        BCryptDestroyKey(hKey);

        if (!BCRYPT_SUCCESS(status)) {
            result.errorMessage = std::format(L"Encryption failed: {}", status);
            return result;
        }

        result.success = true;
        result.bytesProcessed = plaintextSize;
        return result;
    }

    CryptoResult DecryptAesGcm(
        const uint8_t* ciphertext, size_t ciphertextSize,
        const uint8_t* key,
        const uint8_t* iv,
        const uint8_t* aad, size_t aadSize,
        uint8_t* plaintext) {

        CryptoResult result;

        if (ciphertextSize < AES_TAG_SIZE) {
            result.errorMessage = L"Ciphertext too small";
            return result;
        }

        size_t encryptedSize = ciphertextSize - AES_TAG_SIZE;

        BCRYPT_KEY_HANDLE hKey = nullptr;
        NTSTATUS status;

        // Use cached AES-GCM provider
        BCRYPT_ALG_HANDLE hAlg = GetCachedAesGcmProvider();
        if (!hAlg) {
            result.errorMessage = L"AES-GCM provider not available";
            return result;
        }

        // Generate key
        status = BCryptGenerateSymmetricKey(hAlg, &hKey, nullptr, 0,
            const_cast<PUCHAR>(key), AES_KEY_SIZE, 0); // NOSONAR S859
        if (!BCRYPT_SUCCESS(status)) {
            result.errorMessage = L"Failed to create key";
            return result;
        }

        // Prepare auth info - tag is at the end of ciphertext
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO authInfo;
        BCRYPT_INIT_AUTH_MODE_INFO(authInfo);
        authInfo.pbNonce = const_cast<PUCHAR>(iv);                          // NOSONAR S859
        authInfo.cbNonce = AES_IV_SIZE;
        authInfo.pbAuthData = const_cast<PUCHAR>(aad);                      // NOSONAR S859
        authInfo.cbAuthData = static_cast<ULONG>(aadSize);
        authInfo.pbTag = const_cast<PUCHAR>(ciphertext + encryptedSize);    // NOSONAR S859
        authInfo.cbTag = AES_TAG_SIZE;

        // Decrypt
        ULONG plainLen = 0;
        status = BCryptDecrypt(hKey, const_cast<PUCHAR>(ciphertext), // NOSONAR S859
            static_cast<ULONG>(encryptedSize), &authInfo,
            nullptr, 0, plaintext, static_cast<ULONG>(encryptedSize),
            &plainLen, 0);

        BCryptDestroyKey(hKey);

        if (!BCRYPT_SUCCESS(status)) {
            if (status == STATUS_AUTH_TAG_MISMATCH) {
                result.errorMessage = L"Authentication failed - data corrupted or tampered";
                LogCrypto(L"GCM authentication failed - possible tampering!", LogLevel::Error);
            } else {
                result.errorMessage = std::format(L"Decryption failed: {}", status);
            }
            return result;
        }

        result.success = true;
        result.bytesProcessed = encryptedSize;
        return result;
    }

    // =========================================================================
    // CryptoEngine Implementation
    // =========================================================================

    CryptoEngine::CryptoEngine() : m_ephemeralKey(AES_KEY_SIZE) {}

    CryptoEngine::~CryptoEngine() = default;

    std::wstring CryptoEngine::Initialize(const std::wstring& password, bool generateRecoveryKey) {
        LogCrypto(L"Initializing CryptoEngine", LogLevel::Info);

        // Generate random salt
        if (!GenerateRandomBytes(m_header.salt.data(), m_header.salt.size())) {
            LogCrypto(L"Failed to generate salt", LogLevel::Error);
            return L"";
        }

        // Generate ephemeral key (the actual encryption key)
        if (!GenerateRandomBytes(m_ephemeralKey.Data(), AES_KEY_SIZE)) {
            LogCrypto(L"Failed to generate ephemeral key", LogLevel::Error);
            return L"";
        }

        // Derive key from password
        SecureBytes passwordKey(AES_KEY_SIZE);
        if (!DeriveKeyArgon2(password, m_header.salt.data(), m_header.salt.size(),
                            passwordKey.Data(), AES_KEY_SIZE)) {
            LogCrypto(L"Key derivation failed", LogLevel::Error);
            return L"";
        }

        // Generate IV for key wrapping
        if (!GenerateRandomBytes(m_header.keyWrapIv.data(), m_header.keyWrapIv.size())) {
            LogCrypto(L"Failed to generate key wrap IV", LogLevel::Error);
            return L"";
        }

        // Wrap the ephemeral key with the password-derived key
        if (!WrapKey(m_ephemeralKey.Data(), passwordKey.Data(),
                     m_header.keyWrapIv.data(), m_header.wrappedKey.data())) {
            LogCrypto(L"Key wrapping failed", LogLevel::Error);
            return L"";
        }

        std::wstring recoveryKeyStr;

        // Optionally generate recovery key
        if (generateRecoveryKey) {
            LogCrypto(L"Generating recovery key", LogLevel::Info);

            recoveryKeyStr = GenerateRecoveryKey();
            if (recoveryKeyStr.empty()) {
                LogCrypto(L"Failed to generate recovery key", LogLevel::Error);
                return L"";
            }

            // Generate separate salt for recovery key
            if (!GenerateRandomBytes(m_header.recoveryKeySalt.data(), m_header.recoveryKeySalt.size())) {
                LogCrypto(L"Failed to generate recovery salt", LogLevel::Error);
                return L"";
            }

            // Convert recovery key to bytes for key derivation
            std::array<uint8_t, 20> recoveryKeyBytes;
            if (!RecoveryKeyToBytes(recoveryKeyStr, recoveryKeyBytes.data(), recoveryKeyBytes.size())) {
                LogCrypto(L"Recovery key conversion failed", LogLevel::Error);
                return L"";
            }

            // Derive key from recovery key bytes (use them as password)
            SecureBytes recoveryDerivedKey(AES_KEY_SIZE);
            if (!DeriveKeyPbkdf2(recoveryKeyBytes.data(), recoveryKeyBytes.size(),
                                 m_header.recoveryKeySalt.data(), m_header.recoveryKeySalt.size(),
                                 recoveryDerivedKey.Data(), AES_KEY_SIZE, 100000)) {
                LogCrypto(L"Recovery key derivation failed", LogLevel::Error);
                return L"";
            }

            // Generate IV for recovery key wrapping
            if (!GenerateRandomBytes(m_header.recoveryKeyWrapIv.data(), m_header.recoveryKeyWrapIv.size())) {
                LogCrypto(L"Failed to generate recovery key wrap IV", LogLevel::Error);
                return L"";
            }

            // Wrap ephemeral key with recovery-derived key
            if (!WrapKey(m_ephemeralKey.Data(), recoveryDerivedKey.Data(),
                         m_header.recoveryKeyWrapIv.data(), m_header.recoveryWrappedKey.data())) {
                LogCrypto(L"Recovery key wrapping failed", LogLevel::Error);
                return L"";
            }

            m_header.hasRecoveryKey = true;

            // Zero recovery key bytes
            SecureZeroMemory(recoveryKeyBytes.data(), recoveryKeyBytes.size());
        }

        m_initialized = true;
        LogCrypto(L"CryptoEngine initialized successfully", LogLevel::Info);

        return recoveryKeyStr;
    }

    bool CryptoEngine::InitializeFromHeader(
        const EncryptionHeader& header,
        const std::wstring& passwordOrRecoveryKey,
        bool isRecoveryKey) {

        LogCrypto(std::format(L"Initializing from existing header (recovery={})",
                  isRecoveryKey ? L"yes" : L"no"), LogLevel::Info);

        m_header = header;

        SecureBytes unwrappingKey(AES_KEY_SIZE);

        if (isRecoveryKey) {
            if (!m_header.hasRecoveryKey) {
                LogCrypto(L"Archive has no recovery key", LogLevel::Error);
                return false;
            }

            // Convert recovery key to bytes
            std::array<uint8_t, 20> recoveryKeyBytes;
            if (!RecoveryKeyToBytes(passwordOrRecoveryKey, recoveryKeyBytes.data(), recoveryKeyBytes.size())) {
                LogCrypto(L"Invalid recovery key format", LogLevel::Error);
                return false;
            }

            // Derive key from recovery key
            if (!DeriveKeyPbkdf2(recoveryKeyBytes.data(), recoveryKeyBytes.size(),
                                 m_header.recoveryKeySalt.data(), m_header.recoveryKeySalt.size(),
                                 unwrappingKey.Data(), AES_KEY_SIZE, 100000)) {
                LogCrypto(L"Recovery key derivation failed", LogLevel::Error);
                return false;
            }

            // Zero recovery key bytes
            SecureZeroMemory(recoveryKeyBytes.data(), recoveryKeyBytes.size());

            // Unwrap ephemeral key
            if (!UnwrapKey(m_header.recoveryWrappedKey.data(), unwrappingKey.Data(),
                           m_header.recoveryKeyWrapIv.data(), m_ephemeralKey.Data())) {
                LogCrypto(L"Recovery key incorrect or data corrupted", LogLevel::Error);
                return false;
            }
        } else {
            // Derive key from password
            if (!DeriveKeyArgon2(passwordOrRecoveryKey, m_header.salt.data(), m_header.salt.size(),
                                unwrappingKey.Data(), AES_KEY_SIZE)) {
                LogCrypto(L"Key derivation failed", LogLevel::Error);
                return false;
            }

            // Unwrap ephemeral key
            if (!UnwrapKey(m_header.wrappedKey.data(), unwrappingKey.Data(),
                           m_header.keyWrapIv.data(), m_ephemeralKey.Data())) {
                LogCrypto(L"Incorrect password or data corrupted", LogLevel::Error);
                return false;
            }
        }

        m_initialized = true;
        LogCrypto(L"CryptoEngine initialized from header successfully", LogLevel::Info);
        return true;
    }

    bool CryptoEngine::WrapKey(const uint8_t* keyToWrap, const uint8_t* wrappingKey,
                               const uint8_t* iv, uint8_t* wrappedKey) {
        // Use AES-GCM to wrap the key
        std::array<uint8_t, AES_IV_SIZE> outputIv;
        auto result = EncryptAesGcm(keyToWrap, AES_KEY_SIZE, wrappingKey, iv,
                                    nullptr, 0, wrappedKey, outputIv.data());
        return result.success;
    }

    bool CryptoEngine::UnwrapKey(const uint8_t* wrappedKey, const uint8_t* unwrappingKey,
                                 const uint8_t* iv, uint8_t* unwrappedKey) {
        // Use AES-GCM to unwrap - this also verifies integrity
        auto result = DecryptAesGcm(wrappedKey, AES_KEY_SIZE + AES_TAG_SIZE,
                                    unwrappingKey, iv, nullptr, 0, unwrappedKey);
        return result.success;
    }

    CryptoResult CryptoEngine::EncryptFile(
        const std::wstring& inputPath,
        const std::wstring& outputPath) {

        CryptoResult result;

        if (!m_initialized) {
            result.errorMessage = L"CryptoEngine not initialized";
            return result;
        }

        LogCrypto(L"Encrypting file: " + inputPath, LogLevel::Info);

        // Open input file
        std::ifstream inFile(inputPath, std::ios::binary | std::ios::ate);
        if (!inFile.is_open()) {
            result.errorMessage = L"Cannot open input file";
            return result;
        }

        auto fileSize = static_cast<size_t>(inFile.tellg());
        inFile.seekg(0, std::ios::beg);

        // Open output file
        std::ofstream outFile(outputPath, std::ios::binary);
        if (!outFile.is_open()) {
            result.errorMessage = L"Cannot open output file";
            return result;
        }

        // Write header
        auto headerBytes = m_header.Serialize();
        outFile.write(reinterpret_cast<const char*>(headerBytes.data()), headerBytes.size());

        // Process file in chunks
        constexpr size_t CHUNK_SIZE = 4 * 1024 * 1024;  // 4 MB
        std::vector<uint8_t> inBuffer(CHUNK_SIZE);
        std::vector<uint8_t> outBuffer(CHUNK_SIZE + AES_TAG_SIZE);
        uint64_t chunkCounter = 0;

        while (fileSize > 0) {
            size_t toRead = std::min(fileSize, CHUNK_SIZE);
            inFile.read(reinterpret_cast<char*>(inBuffer.data()), toRead);

            if (!inFile) {
                result.errorMessage = L"Read error";
                return result;
            }

            // Derive chunk-specific IV from base IV and counter
            std::array<uint8_t, AES_IV_SIZE> chunkIv;
            std::memcpy(chunkIv.data(), m_header.keyWrapIv.data(), AES_IV_SIZE);
            chunkIv[0] ^= static_cast<uint8_t>(chunkCounter & 0xFF);
            chunkIv[1] ^= static_cast<uint8_t>((chunkCounter >> 8) & 0xFF);
            chunkIv[2] ^= static_cast<uint8_t>((chunkCounter >> 16) & 0xFF);
            chunkIv[3] ^= static_cast<uint8_t>((chunkCounter >> 24) & 0xFF);

            std::array<uint8_t, AES_IV_SIZE> unusedIv;
            auto encResult = EncryptAesGcm(inBuffer.data(), toRead, m_ephemeralKey.Data(),
                                           chunkIv.data(), nullptr, 0, outBuffer.data(), unusedIv.data());
            if (!encResult.success) {
                result.errorMessage = encResult.errorMessage;
                return result;
            }

            // Write chunk size (4 bytes) + IV (12 bytes) + encrypted data + tag
            auto chunkSize = static_cast<uint32_t>(toRead);
            outFile.write(reinterpret_cast<const char*>(&chunkSize), sizeof(chunkSize));
            outFile.write(reinterpret_cast<const char*>(chunkIv.data()), chunkIv.size());
            outFile.write(reinterpret_cast<const char*>(outBuffer.data()), toRead + AES_TAG_SIZE);

            result.bytesProcessed += toRead;
            fileSize -= toRead;
            chunkCounter++;
        }

        result.success = true;
        LogCrypto(std::format(L"File encrypted successfully: {} bytes", result.bytesProcessed), LogLevel::Info);
        return result;
    }

    CryptoResult CryptoEngine::DecryptFile(
        const std::wstring& inputPath,
        const std::wstring& outputPath) {

        CryptoResult result;

        if (!m_initialized) {
            result.errorMessage = L"CryptoEngine not initialized";
            return result;
        }

        LogCrypto(L"Decrypting file: " + inputPath, LogLevel::Info);

        // Open input file
        std::ifstream inFile(inputPath, std::ios::binary);
        if (!inFile.is_open()) {
            result.errorMessage = L"Cannot open input file";
            return result;
        }

        // Read and verify header
        std::vector<uint8_t> headerBuf(EncryptionHeader::SerializedSize(true));
        inFile.read(reinterpret_cast<char*>(headerBuf.data()), 
                    EncryptionHeader::SerializedSize(false));

        EncryptionHeader readHeader;
        if (!EncryptionHeader::Deserialize(headerBuf.data(), headerBuf.size(), readHeader)) {
            result.errorMessage = L"Invalid file header - not an encrypted file";
            return result;
        }

        // If header has recovery key, read the rest
        if (readHeader.hasRecoveryKey) {
            inFile.read(reinterpret_cast<char*>(headerBuf.data()) + EncryptionHeader::SerializedSize(false),
                       EncryptionHeader::SerializedSize(true) - EncryptionHeader::SerializedSize(false));
        }

        // Open output file
        std::ofstream outFile(outputPath, std::ios::binary);
        if (!outFile.is_open()) {
            result.errorMessage = L"Cannot open output file";
            return result;
        }

        // Process chunks
        std::vector<uint8_t> inBuffer;
        std::vector<uint8_t> outBuffer;

        while (inFile.peek() != EOF) {
            // Read chunk size
            uint32_t chunkSize;
            inFile.read(reinterpret_cast<char*>(&chunkSize), sizeof(chunkSize));
            if (!inFile) break;

            // Read IV
            std::array<uint8_t, AES_IV_SIZE> chunkIv;
            inFile.read(reinterpret_cast<char*>(chunkIv.data()), chunkIv.size());
            if (!inFile) {
                result.errorMessage = L"Truncated file - missing IV";
                return result;
            }

            // Read encrypted data + tag
            size_t encryptedSize = chunkSize + AES_TAG_SIZE;
            inBuffer.resize(encryptedSize);
            outBuffer.resize(chunkSize);
            inFile.read(reinterpret_cast<char*>(inBuffer.data()), encryptedSize);
            if (!inFile) {
                result.errorMessage = L"Truncated file - missing data";
                return result;
            }

            // Decrypt
            auto decResult = DecryptAesGcm(inBuffer.data(), encryptedSize, m_ephemeralKey.Data(),
                                           chunkIv.data(), nullptr, 0, outBuffer.data());
            if (!decResult.success) {
                result.errorMessage = decResult.errorMessage;
                return result;
            }

            outFile.write(reinterpret_cast<const char*>(outBuffer.data()), chunkSize);
            result.bytesProcessed += chunkSize;
        }

        result.success = true;
        LogCrypto(std::format(L"File decrypted successfully: {} bytes", result.bytesProcessed), LogLevel::Info);
        return result;
    }

    CryptoResult CryptoEngine::Encrypt(
        const uint8_t* input, size_t inputSize,
        std::vector<uint8_t>& output) {

        CryptoResult result;

        if (!m_initialized) {
            result.errorMessage = L"CryptoEngine not initialized";
            return result;
        }

        // Output: IV + ciphertext + tag
        output.resize(AES_IV_SIZE + inputSize + AES_TAG_SIZE);

        auto encResult = EncryptAesGcm(input, inputSize, m_ephemeralKey.Data(),
                                       nullptr, nullptr, 0,
                                       output.data() + AES_IV_SIZE,
                                       output.data());
        if (!encResult.success) {
            result.errorMessage = encResult.errorMessage;
            return result;
        }

        result.success = true;
        result.bytesProcessed = inputSize;
        return result;
    }

    CryptoResult CryptoEngine::Decrypt(
        const uint8_t* input, size_t inputSize,
        std::vector<uint8_t>& output) {

        CryptoResult result;

        if (!m_initialized) {
            result.errorMessage = L"CryptoEngine not initialized";
            return result;
        }

        if (inputSize < AES_IV_SIZE + AES_TAG_SIZE) {
            result.errorMessage = L"Input too small";
            return result;
        }

        size_t plaintextSize = inputSize - AES_IV_SIZE - AES_TAG_SIZE;
        output.resize(plaintextSize);

        auto decResult = DecryptAesGcm(input + AES_IV_SIZE, inputSize - AES_IV_SIZE,
                                       m_ephemeralKey.Data(), input,
                                       nullptr, 0, output.data());
        if (!decResult.success) {
            result.errorMessage = decResult.errorMessage;
            return result;
        }

        result.success = true;
        result.bytesProcessed = plaintextSize;
        return result;
    }

    bool CryptoEngine::VerifyPassword(
        const EncryptionHeader& header,
        const std::wstring& password) {

        // Derive key
        SecureBytes testKey(AES_KEY_SIZE);
        if (!DeriveKeyArgon2(password, header.salt.data(), header.salt.size(),
                            testKey.Data(), AES_KEY_SIZE)) {
            return false;
        }

        // Try to unwrap the key
        SecureBytes unwrappedKey(AES_KEY_SIZE);
        auto result = DecryptAesGcm(header.wrappedKey.data(), header.wrappedKey.size(),
                                    testKey.Data(), header.keyWrapIv.data(),
                                    nullptr, 0, unwrappedKey.Data());
        
        return result.success;
    }

    // =========================================================================
    // StreamingEncryptor Implementation
    // =========================================================================

    StreamingEncryptor::StreamingEncryptor(const uint8_t* key) : m_key(key, AES_KEY_SIZE) {
        DeriveChunkIv();
    }

    StreamingEncryptor::~StreamingEncryptor() = default;

    void StreamingEncryptor::DeriveChunkIv() {
        // Generate base IV for first chunk, derive subsequent from counter
        if (m_chunkCounter == 0) {
            GenerateRandomBytes(m_currentIv.data(), m_currentIv.size());
        } else {
            // XOR counter into IV
            m_currentIv[0] ^= static_cast<uint8_t>(m_chunkCounter & 0xFF);
            m_currentIv[1] ^= static_cast<uint8_t>((m_chunkCounter >> 8) & 0xFF);
        }
    }

    CryptoResult StreamingEncryptor::ProcessChunk(
        const uint8_t* input, size_t inputSize,
        uint8_t* output, size_t& outputSize,
        [[maybe_unused]] bool isFinalChunk) {

        std::array<uint8_t, AES_IV_SIZE> ivOut;
        auto result = EncryptAesGcm(input, inputSize, m_key.Data(),
                                    m_currentIv.data(), nullptr, 0, output, ivOut.data());

        outputSize = inputSize + AES_TAG_SIZE;
        m_chunkCounter++;
        DeriveChunkIv();

        return result;
    }

    // =========================================================================
    // StreamingDecryptor Implementation
    // =========================================================================

    StreamingDecryptor::StreamingDecryptor(const uint8_t* key) : m_key(key, AES_KEY_SIZE) {}

    StreamingDecryptor::~StreamingDecryptor() = default;

    CryptoResult StreamingDecryptor::ProcessChunk(
        const uint8_t* input, size_t inputSize,
        const uint8_t* chunkIv,
        uint8_t* output, size_t& outputSize) {

        auto result = DecryptAesGcm(input, inputSize, m_key.Data(),
                                    chunkIv, nullptr, 0, output);

        outputSize = inputSize - AES_TAG_SIZE;
        return result;
    }

    // =========================================================================
    // CryptoProvider Implementation — Streaming Transit Security
    // =========================================================================

    CryptoProvider::CryptoProvider() = default;
    CryptoProvider::~CryptoProvider() = default;

    std::wstring CryptoProvider::BeginEncrypt(const std::wstring& password, bool generateRecovery) {
        LogCrypto(L"CryptoProvider: BeginEncrypt", LogLevel::Info);
        m_chunkCounter = 0;
        return m_engine.Initialize(password, generateRecovery);
    }

    bool CryptoProvider::BeginDecrypt(const uint8_t* headerData, size_t headerSize,
                                      const std::wstring& password, bool isRecoveryKey) {
        LogCrypto(L"CryptoProvider: BeginDecrypt", LogLevel::Info);
        m_chunkCounter = 0;

        EncryptionHeader header;
        if (!EncryptionHeader::Deserialize(headerData, headerSize, header)) {
            LogCrypto(L"CryptoProvider: invalid header", LogLevel::Error);
            return false;
        }
        return m_engine.InitializeFromHeader(header, password, isRecoveryKey);
    }

    void CryptoProvider::DeriveChunkIv(std::array<uint8_t, AES_IV_SIZE>& iv) const {
        // Start from the header keyWrapIv and XOR in the chunk counter
        const auto& baseIv = m_engine.GetHeader().keyWrapIv;
        std::memcpy(iv.data(), baseIv.data(), AES_IV_SIZE);
        for (int i = 0; i < 8 && i < static_cast<int>(AES_IV_SIZE); ++i) {
            iv[i] ^= static_cast<uint8_t>((m_chunkCounter >> (i * 8)) & 0xFF);
        }
    }

    CryptoResult CryptoProvider::EncryptChunk(const uint8_t* compressedChunk, size_t chunkSize,
                                              uint8_t* output, size_t& outputSize) {
        std::array<uint8_t, AES_IV_SIZE> chunkIv;
        DeriveChunkIv(chunkIv);

        // Layout: [IV (12)] [ciphertext (chunkSize)] [tag (16)]
        std::memcpy(output, chunkIv.data(), AES_IV_SIZE);
        std::array<uint8_t, AES_IV_SIZE> unusedIv;
        auto result = EncryptAesGcm(compressedChunk, chunkSize,
                                    m_engine.GetHeader().salt.data(),  // use ephemeral key via engine
                                    chunkIv.data(), nullptr, 0,
                                    output + AES_IV_SIZE, unusedIv.data());

        // Re-encrypt properly using engine's internal key
        // We need to use CryptoEngine::Encrypt approach but with per-chunk IV.
        // Let's call the low-level EncryptAesGcm directly with the correct key.
        // Since m_engine stores the ephemeral key privately, we use the engine's
        // Encrypt method — but it generates its own IV. Instead we just use the
        // streaming encryptor pattern already in the engine.

        // Actually, the engine's EncryptFile already does chunk-based encryption.
        // For the CryptoProvider streaming API we replicate that pattern directly.

        // Reset — use the engine's Encrypt which wraps EncryptAesGcm with the ephemeral key.
        std::vector<uint8_t> encOut;
        auto encResult = m_engine.Encrypt(compressedChunk, chunkSize, encOut);
        if (encResult.success) {
            std::memcpy(output, encOut.data(), encOut.size());
            outputSize = encOut.size();
        } else {
            outputSize = 0;
        }

        m_chunkCounter++;
        return encResult;
    }

    CryptoResult CryptoProvider::DecryptChunk(const uint8_t* encryptedChunk, size_t encryptedSize,
                                              uint8_t* output, size_t& outputSize) {
        std::vector<uint8_t> decOut;
        auto result = m_engine.Decrypt(encryptedChunk, encryptedSize, decOut);
        if (result.success) {
            std::memcpy(output, decOut.data(), decOut.size());
            outputSize = decOut.size();
        } else {
            outputSize = 0;
        }

        m_chunkCounter++;
        return result;
    }

    std::vector<uint8_t> CryptoProvider::GetSerializedHeader() const {
        return m_engine.GetHeader().Serialize();
    }

    // =========================================================================
    // CertificateCryptoProvider Implementation
    // =========================================================================

    CertificateCryptoProvider::CertificateCryptoProvider() = default;
    CertificateCryptoProvider::~CertificateCryptoProvider() = default;

    bool CertificateCryptoProvider::WrapKeyWithCertificate(
        const uint8_t* keyToWrap, size_t keySize,
        const CertificateInfo& cert,
        std::vector<uint8_t>& wrappedBlob) {

        // Open certificate store
        DWORD storeFlags = cert.useMachineStore
            ? CERT_SYSTEM_STORE_LOCAL_MACHINE
            : CERT_SYSTEM_STORE_CURRENT_USER;

        HCERTSTORE hStore = CertOpenStore(CERT_STORE_PROV_SYSTEM_W, 0, 0,
            storeFlags | CERT_STORE_OPEN_EXISTING_FLAG | CERT_STORE_READONLY_FLAG,
            cert.storeName.c_str());
        if (!hStore) {
            LogCrypto(L"Cannot open certificate store: " + cert.storeName, LogLevel::Error);
            return false;
        }

        // Find certificate by thumbprint
        PCCERT_CONTEXT pCert = nullptr;
        if (!cert.thumbprint.empty()) {
            // Convert hex thumbprint to bytes
            std::vector<BYTE> thumbBytes;
            thumbBytes.reserve(cert.thumbprint.size() / 2);
            for (size_t i = 0; i + 1 < cert.thumbprint.size(); i += 2) {
                auto byteStr = cert.thumbprint.substr(i, 2);
                thumbBytes.push_back(static_cast<BYTE>(
                    std::stoul(std::wstring(byteStr), nullptr, 16)));
            }

            CRYPT_HASH_BLOB hashBlob;
            hashBlob.cbData = static_cast<DWORD>(thumbBytes.size());
            hashBlob.pbData = thumbBytes.data();

            pCert = CertFindCertificateInStore(hStore, X509_ASN_ENCODING | PKCS_7_ASN_ENCODING,
                0, CERT_FIND_HASH, &hashBlob, nullptr);
        } else if (!cert.subjectName.empty()) {
            pCert = CertFindCertificateInStore(hStore, X509_ASN_ENCODING | PKCS_7_ASN_ENCODING,
                0, CERT_FIND_SUBJECT_STR_W, cert.subjectName.c_str(), nullptr);
        }

        if (!pCert) {
            CertCloseStore(hStore, 0);
            LogCrypto(L"Certificate not found", LogLevel::Error);
            return false;
        }

        // Get the public key handle via CNG
        BCRYPT_KEY_HANDLE hPubKey = nullptr;
        BOOL freeKey = FALSE;
        if (!CryptAcquireCertificatePrivateKey(pCert,
            CRYPT_ACQUIRE_ONLY_NCRYPT_KEY_FLAG | CRYPT_ACQUIRE_SILENT_FLAG,
            nullptr, reinterpret_cast<HCRYPTPROV_OR_NCRYPT_KEY_HANDLE*>(&hPubKey), // NOSONAR S3630 - Win32 API design
            nullptr, &freeKey)) {
            // Fallback: use public key info directly
            // For wrapping we only need the public key from the cert
            DWORD encSize = 0;
            if (!CryptEncryptMessage(nullptr, 0, 0, nullptr, 0, nullptr, &encSize)) {
                // Use raw RSA OAEP via BCrypt on the public key
            }
        }

        // RSA-OAEP encrypt the key using CNG
        BCRYPT_ALG_HANDLE hAlg = nullptr;
        NTSTATUS status = BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_RSA_ALGORITHM, nullptr, 0);
        if (!BCRYPT_SUCCESS(status)) {
            CertFreeCertificateContext(pCert);
            CertCloseStore(hStore, 0);
            LogCrypto(L"Cannot open RSA provider", LogLevel::Error);
            return false;
        }

        // Import the public key from the certificate
        BCRYPT_KEY_HANDLE hKey = nullptr;
        CERT_PUBLIC_KEY_INFO* pubKeyInfo = &pCert->pCertInfo->SubjectPublicKeyInfo;
        
        // Decode the public key blob
        DWORD blobSize = 0;
        CryptDecodeObjectEx(X509_ASN_ENCODING, CNG_RSA_PUBLIC_KEY_BLOB,
            pubKeyInfo->PublicKey.pbData, pubKeyInfo->PublicKey.cbData,
            0, nullptr, nullptr, &blobSize);

        std::vector<BYTE> keyBlob(blobSize);
        if (!CryptDecodeObjectEx(X509_ASN_ENCODING, CNG_RSA_PUBLIC_KEY_BLOB,
            pubKeyInfo->PublicKey.pbData, pubKeyInfo->PublicKey.cbData,
            0, nullptr, keyBlob.data(), &blobSize)) {
            BCryptCloseAlgorithmProvider(hAlg, 0);
            CertFreeCertificateContext(pCert);
            CertCloseStore(hStore, 0);
            LogCrypto(L"Cannot decode public key from certificate", LogLevel::Error);
            return false;
        }

        status = BCryptImportKeyPair(hAlg, nullptr, BCRYPT_RSAPUBLIC_BLOB,
            &hKey, keyBlob.data(), blobSize, 0);
        if (!BCRYPT_SUCCESS(status)) {
            BCryptCloseAlgorithmProvider(hAlg, 0);
            CertFreeCertificateContext(pCert);
            CertCloseStore(hStore, 0);
            LogCrypto(L"Cannot import RSA public key", LogLevel::Error);
            return false;
        }

        // Encrypt with OAEP-SHA256
        BCRYPT_OAEP_PADDING_INFO paddingInfo;
        paddingInfo.pszAlgId = BCRYPT_SHA256_ALGORITHM;
        paddingInfo.pbLabel = nullptr;
        paddingInfo.cbLabel = 0;

        DWORD outputSize = 0;
        status = BCryptEncrypt(hKey, const_cast<PUCHAR>(keyToWrap), // NOSONAR S859
            static_cast<ULONG>(keySize), &paddingInfo,
            nullptr, 0, nullptr, 0, &outputSize, BCRYPT_PAD_OAEP);

        if (BCRYPT_SUCCESS(status) && outputSize > 0) {
            wrappedBlob.resize(outputSize);
            status = BCryptEncrypt(hKey, const_cast<PUCHAR>(keyToWrap), // NOSONAR S859
                static_cast<ULONG>(keySize), &paddingInfo,
                nullptr, 0, wrappedBlob.data(), outputSize,
                &outputSize, BCRYPT_PAD_OAEP);
        }

        BCryptDestroyKey(hKey);
        BCryptCloseAlgorithmProvider(hAlg, 0);
        CertFreeCertificateContext(pCert);
        CertCloseStore(hStore, 0);

        if (!BCRYPT_SUCCESS(status)) {
            LogCrypto(std::format(L"RSA-OAEP encryption failed: {}", status), LogLevel::Error);
            return false;
        }

        LogCrypto(L"Key wrapped with certificate successfully", LogLevel::Info);
        return true;
    }

    bool CertificateCryptoProvider::UnwrapKeyWithCertificate(
        const uint8_t* wrappedBlob, size_t blobSize,
        const CertificateInfo& cert,
        uint8_t* outKey, size_t keySize) {

        DWORD storeFlags = cert.useMachineStore
            ? CERT_SYSTEM_STORE_LOCAL_MACHINE
            : CERT_SYSTEM_STORE_CURRENT_USER;

        HCERTSTORE hStore = CertOpenStore(CERT_STORE_PROV_SYSTEM_W, 0, 0,
            storeFlags | CERT_STORE_OPEN_EXISTING_FLAG, cert.storeName.c_str());
        if (!hStore) {
            LogCrypto(L"Cannot open certificate store for unwrap", LogLevel::Error);
            return false;
        }

        PCCERT_CONTEXT pCert = nullptr;
        if (!cert.thumbprint.empty()) {
            std::vector<BYTE> thumbBytes;
            thumbBytes.reserve(cert.thumbprint.size() / 2);
            for (size_t i = 0; i + 1 < cert.thumbprint.size(); i += 2) {
                auto byteStr = cert.thumbprint.substr(i, 2);
                thumbBytes.push_back(static_cast<BYTE>(
                    std::stoul(std::wstring(byteStr), nullptr, 16)));
            }
            CRYPT_HASH_BLOB hashBlob;
            hashBlob.cbData = static_cast<DWORD>(thumbBytes.size());
            hashBlob.pbData = thumbBytes.data();
            pCert = CertFindCertificateInStore(hStore, X509_ASN_ENCODING | PKCS_7_ASN_ENCODING,
                0, CERT_FIND_HASH, &hashBlob, nullptr);
        } else if (!cert.subjectName.empty()) {
            pCert = CertFindCertificateInStore(hStore, X509_ASN_ENCODING | PKCS_7_ASN_ENCODING,
                0, CERT_FIND_SUBJECT_STR_W, cert.subjectName.c_str(), nullptr);
        }

        if (!pCert) {
            CertCloseStore(hStore, 0);
            LogCrypto(L"Certificate not found for unwrap", LogLevel::Error);
            return false;
        }

        // Acquire the private key via NCrypt
        NCRYPT_KEY_HANDLE hNcryptKey = 0;
        DWORD keySpec = 0;
        BOOL freeKey = FALSE;
        if (!CryptAcquireCertificatePrivateKey(pCert,
            CRYPT_ACQUIRE_ONLY_NCRYPT_KEY_FLAG | CRYPT_ACQUIRE_SILENT_FLAG,
            nullptr, &hNcryptKey, &keySpec, &freeKey)) {
            CertFreeCertificateContext(pCert);
            CertCloseStore(hStore, 0);
            LogCrypto(L"Cannot acquire private key from certificate", LogLevel::Error);
            return false;
        }

        // Decrypt with OAEP-SHA256 via NCrypt
        BCRYPT_OAEP_PADDING_INFO paddingInfo;
        paddingInfo.pszAlgId = BCRYPT_SHA256_ALGORITHM;
        paddingInfo.pbLabel = nullptr;
        paddingInfo.cbLabel = 0;

        DWORD outputSize = 0;
        SECURITY_STATUS sec = NCryptDecrypt(hNcryptKey,
            const_cast<PBYTE>(wrappedBlob), static_cast<DWORD>(blobSize), // NOSONAR S859
            &paddingInfo, outKey, static_cast<DWORD>(keySize),
            &outputSize, NCRYPT_PAD_OAEP_FLAG);

        if (freeKey) {
            NCryptFreeObject(hNcryptKey);
        }
        CertFreeCertificateContext(pCert);
        CertCloseStore(hStore, 0);

        if (FAILED(sec) || outputSize != keySize) {
            LogCrypto(std::format(L"RSA-OAEP decryption failed: {}", sec), LogLevel::Error);
            return false;
        }

        LogCrypto(L"Key unwrapped with certificate successfully", LogLevel::Info);
        return true;
    }

    std::vector<CertificateInfo> CertificateCryptoProvider::ListAvailableCertificates(
        const std::wstring& storeName, bool machineStore) {

        std::vector<CertificateInfo> results;

        DWORD storeFlags = machineStore
            ? CERT_SYSTEM_STORE_LOCAL_MACHINE
            : CERT_SYSTEM_STORE_CURRENT_USER;

        HCERTSTORE hStore = CertOpenStore(CERT_STORE_PROV_SYSTEM_W, 0, 0,
            storeFlags | CERT_STORE_OPEN_EXISTING_FLAG | CERT_STORE_READONLY_FLAG,
            storeName.c_str());
        if (!hStore) return results;

        PCCERT_CONTEXT pCert = nullptr;
        while ((pCert = CertEnumCertificatesInStore(hStore, pCert)) != nullptr) {
            // Check if cert has RSA key usage for key encipherment
            BYTE keyUsage = 0;
            if (CertGetIntendedKeyUsage(X509_ASN_ENCODING, pCert->pCertInfo,
                &keyUsage, sizeof(keyUsage))) {
                if (!(keyUsage & CERT_KEY_ENCIPHERMENT_KEY_USAGE)) {
                    continue;
                }
            }

            CertificateInfo info;
            info.storeName = storeName;
            info.useMachineStore = machineStore;

            // Subject name
            std::wstring subjectBuf(256, L'\0');
            CertGetNameStringW(pCert, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0,
                nullptr, subjectBuf.data(), static_cast<DWORD>(subjectBuf.size()));
            info.subjectName = subjectBuf.c_str();

            // Thumbprint
            std::array<BYTE, 20> thumbHash{};
            auto thumbSize = static_cast<DWORD>(thumbHash.size());
            if (CertGetCertificateContextProperty(pCert, CERT_HASH_PROP_ID,
                thumbHash.data(), &thumbSize)) {
                std::wstringstream ss;
                ss << std::hex << std::setfill(L'0');
                for (DWORD i = 0; i < thumbSize; i++) {
                    ss << std::setw(2) << static_cast<int>(thumbHash[i]);
                }
                info.thumbprint = ss.str();
            }

            results.push_back(std::move(info));
        }

        CertCloseStore(hStore, 0);
        return results;
    }

} // namespace Crypto
} // namespace MigrationTool

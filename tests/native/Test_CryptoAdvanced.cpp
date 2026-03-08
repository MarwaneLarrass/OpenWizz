// ============================================================================
// Test_CryptoAdvanced.cpp - Advanced CryptoEngine Tests
// OpenWizz Profile Migration Tool
//
// Tests:
// - Recovery key encrypt/decrypt round-trip
// - AES-GCM large payload (1 MB buffer boundary)
// - Random bytes generation quality
// - EncryptionHeader serialization round-trip
// - Encryption of empty payload edge case
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/CryptoEngine.hpp"
#include "../../src/native/include/Logging.hpp"

#include <Windows.h>
#include <cstring>
#include <vector>

#ifdef EncryptFile
#undef EncryptFile
#endif
#ifdef DecryptFile
#undef DecryptFile
#endif

namespace MigrationTool::Tests {

    // ========================================================================
    // Helpers
    // ========================================================================

    static std::vector<uint8_t> MakeCryptoTestPayload(size_t size) {
        std::vector<uint8_t> data(size);
        for (size_t i = 0; i < size; ++i)
            data[i] = static_cast<uint8_t>(i & 0xFF);
        return data;
    }

    // ========================================================================
    // Test: Recovery key round-trip
    // ========================================================================

    TestResult Test_CryptoEngine_RecoveryKeyRoundTrip() {
        TestResult result;
        result.testName = L"CryptoEngine_RecoveryKeyRoundTrip";
        result.testDescription = L"Encrypt with password, decrypt with recovery key";
        result.category = TestCategory::Security;
        result.severity = TestSeverity::Critical;
        result.startTime = std::chrono::system_clock::now();

        using namespace MigrationTool::Crypto;

        CryptoEngine engine;
        auto recoveryKey = engine.Initialize(L"PrimaryPassword!1", true);

        TestAssertion a1;
        a1.description = L"Recovery key should be generated";
        a1.expected = L"non-empty";
        a1.actual = recoveryKey.empty() ? L"empty" : L"len=" + std::to_wstring(recoveryKey.size());
        a1.passed = !recoveryKey.empty();
        result.assertions.push_back(a1);

        auto plaintext = MakeCryptoTestPayload(512);
        std::vector<uint8_t> encrypted;
        auto encRes = engine.Encrypt(plaintext.data(), plaintext.size(), encrypted);

        TestAssertion a2;
        a2.description = L"Encrypt should succeed";
        a2.expected = L"success";
        a2.actual = encRes.success ? L"success" : encRes.errorMessage;
        a2.passed = encRes.success;
        result.assertions.push_back(a2);

        CryptoEngine recoveryEngine;
        bool initOk = recoveryEngine.InitializeFromHeader(engine.GetHeader(), recoveryKey, true);

        TestAssertion a3;
        a3.description = L"InitializeFromHeader with recovery key should succeed";
        a3.expected = L"true";
        a3.actual = initOk ? L"true" : L"false";
        a3.passed = initOk;
        result.assertions.push_back(a3);

        if (initOk) {
            std::vector<uint8_t> decrypted;
            auto decRes = recoveryEngine.Decrypt(encrypted.data(), encrypted.size(), decrypted);

            TestAssertion a4;
            a4.description = L"Decrypt with recovery key should succeed";
            a4.expected = L"success";
            a4.actual = decRes.success ? L"success" : decRes.errorMessage;
            a4.passed = decRes.success;
            result.assertions.push_back(a4);

            if (decRes.success) {
                bool eq = decrypted.size() == plaintext.size()
                    && std::memcmp(plaintext.data(), decrypted.data(), plaintext.size()) == 0;
                TestAssertion a5;
                a5.description = L"Decrypted content matches original";
                a5.expected = L"byte-equal";
                a5.actual = eq ? L"equal" : L"mismatch";
                a5.passed = eq;
                result.assertions.push_back(a5);
            }
        }

        result.passedAssertions = 0; result.failedAssertions = 0;
        for (const auto& a : result.assertions) {
            if (a.passed) result.passedAssertions++; else result.failedAssertions++;
        }
        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        result.endTime = std::chrono::system_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            result.endTime - result.startTime);
        return result;
    }

    // ========================================================================
    // Test: AES-GCM large payload (buffer boundary check)
    // ========================================================================

    TestResult Test_AesGcm_LargePayload() {
        TestResult result;
        result.testName = L"AesGcm_LargePayload";
        result.testDescription = L"AES-256-GCM round-trip with 1 MB payload";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Major;
        result.startTime = std::chrono::system_clock::now();

        using namespace MigrationTool::Crypto;

        uint8_t key[AES_KEY_SIZE]{};
        uint8_t iv[AES_IV_SIZE]{};
        GenerateRandomBytes(key, AES_KEY_SIZE);
        GenerateRandomBytes(iv, AES_IV_SIZE);

        auto plaintext = MakeCryptoTestPayload(1024 * 1024);
        std::vector<uint8_t> ciphertext(plaintext.size() + AES_TAG_SIZE);
        uint8_t outIv[AES_IV_SIZE]{};

        auto encResult = EncryptAesGcm(
            plaintext.data(), plaintext.size(),
            key, iv, nullptr, 0,
            ciphertext.data(), outIv);

        TestAssertion a1;
        a1.description = L"Encrypt 1 MB should succeed";
        a1.expected = L"success";
        a1.actual = encResult.success ? L"success" : encResult.errorMessage;
        a1.passed = encResult.success;
        result.assertions.push_back(a1);

        std::vector<uint8_t> decrypted(plaintext.size());
        auto decResult = DecryptAesGcm(
            ciphertext.data(), ciphertext.size(),
            key, outIv, nullptr, 0,
            decrypted.data());

        TestAssertion a2;
        a2.description = L"Decrypt 1 MB should succeed";
        a2.expected = L"success";
        a2.actual = decResult.success ? L"success" : decResult.errorMessage;
        a2.passed = decResult.success;
        result.assertions.push_back(a2);

        bool equal = std::memcmp(plaintext.data(), decrypted.data(), plaintext.size()) == 0;
        TestAssertion a3;
        a3.description = L"1 MB decrypted content matches original";
        a3.expected = L"byte-equal";
        a3.actual = equal ? L"equal" : L"mismatch";
        a3.passed = equal;
        result.assertions.push_back(a3);

        result.passedAssertions = 0; result.failedAssertions = 0;
        for (const auto& a : result.assertions) {
            if (a.passed) result.passedAssertions++; else result.failedAssertions++;
        }
        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        result.endTime = std::chrono::system_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            result.endTime - result.startTime);
        return result;
    }

    // ========================================================================
    // Test: Random bytes generation quality
    // ========================================================================

    TestResult Test_GenerateRandomBytes_Uniqueness() {
        TestResult result;
        result.testName = L"GenerateRandomBytes_Uniqueness";
        result.testDescription = L"Two calls to GenerateRandomBytes produce different output";
        result.category = TestCategory::Security;
        result.severity = TestSeverity::Critical;
        result.startTime = std::chrono::system_clock::now();

        using namespace MigrationTool::Crypto;

        uint8_t buf1[32]{};
        uint8_t buf2[32]{};
        bool ok1 = GenerateRandomBytes(buf1, 32);
        bool ok2 = GenerateRandomBytes(buf2, 32);

        TestAssertion a1;
        a1.description = L"First GenerateRandomBytes call should succeed";
        a1.expected = L"true";
        a1.actual = ok1 ? L"true" : L"false";
        a1.passed = ok1;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"Second GenerateRandomBytes call should succeed";
        a2.expected = L"true";
        a2.actual = ok2 ? L"true" : L"false";
        a2.passed = ok2;
        result.assertions.push_back(a2);

        bool different = std::memcmp(buf1, buf2, 32) != 0;
        TestAssertion a3;
        a3.description = L"Two random buffers should differ";
        a3.expected = L"different";
        a3.actual = different ? L"different" : L"identical (BUG!)";
        a3.passed = different;
        result.assertions.push_back(a3);

        bool allZero = true;
        for (int i = 0; i < 32; ++i) { if (buf1[i] != 0) { allZero = false; break; } }
        TestAssertion a4;
        a4.description = L"Random buffer should not be all zeros";
        a4.expected = L"non-zero";
        a4.actual = allZero ? L"all zeros (BUG!)" : L"has non-zero bytes";
        a4.passed = !allZero;
        result.assertions.push_back(a4);

        result.passedAssertions = 0; result.failedAssertions = 0;
        for (const auto& a : result.assertions) {
            if (a.passed) result.passedAssertions++; else result.failedAssertions++;
        }
        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        result.endTime = std::chrono::system_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            result.endTime - result.startTime);
        return result;
    }

    // ========================================================================
    // Test: Header serialization round-trip
    // ========================================================================

    TestResult Test_EncryptionHeader_Serialization() {
        TestResult result;
        result.testName = L"EncryptionHeader_Serialization";
        result.testDescription = L"EncryptionHeader serialize + deserialize preserves fields";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Major;
        result.startTime = std::chrono::system_clock::now();

        using namespace MigrationTool::Crypto;

        CryptoEngine engine;
        engine.Initialize(L"TestSerialize!99", true);

        const auto& original = engine.GetHeader();

        auto serialized = original.Serialize();

        TestAssertion a1;
        a1.description = L"Serialized header should be non-empty";
        a1.expected = L"non-empty";
        a1.actual = serialized.empty() ? L"empty" : L"size=" + std::to_wstring(serialized.size());
        a1.passed = !serialized.empty();
        result.assertions.push_back(a1);

        EncryptionHeader restored;
        bool parsed = EncryptionHeader::Deserialize(serialized.data(), serialized.size(), restored);

        TestAssertion a2;
        a2.description = L"Deserialize should succeed";
        a2.expected = L"true";
        a2.actual = parsed ? L"true" : L"false";
        a2.passed = parsed;
        result.assertions.push_back(a2);

        if (parsed) {
            TestAssertion a3;
            a3.description = L"Salt should match after round-trip";
            a3.expected = L"equal";
            bool saltEq = original.salt == restored.salt;
            a3.actual = saltEq ? L"equal" : L"mismatch";
            a3.passed = saltEq;
            result.assertions.push_back(a3);

            TestAssertion a4;
            a4.description = L"hasRecoveryKey should match";
            a4.expected = std::to_wstring(original.hasRecoveryKey);
            a4.actual = std::to_wstring(restored.hasRecoveryKey);
            a4.passed = original.hasRecoveryKey == restored.hasRecoveryKey;
            result.assertions.push_back(a4);

            TestAssertion a5;
            a5.description = L"Argon2 params should match";
            a5.expected = L"equal";
            bool paramsEq = original.argon2Memory == restored.argon2Memory
                && original.argon2Iterations == restored.argon2Iterations
                && original.argon2Parallelism == restored.argon2Parallelism;
            a5.actual = paramsEq ? L"equal" : L"mismatch";
            a5.passed = paramsEq;
            result.assertions.push_back(a5);
        }

        result.passedAssertions = 0; result.failedAssertions = 0;
        for (const auto& a : result.assertions) {
            if (a.passed) result.passedAssertions++; else result.failedAssertions++;
        }
        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        result.endTime = std::chrono::system_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            result.endTime - result.startTime);
        return result;
    }

    // ========================================================================
    // Test: Encrypt empty payload edge case
    // ========================================================================

    TestResult Test_AesGcm_EmptyPayload() {
        TestResult result;
        result.testName = L"AesGcm_EmptyPayload";
        result.testDescription = L"Encrypting zero-length data should not crash";
        result.category = TestCategory::Unit;
        result.severity = TestSeverity::Minor;
        result.startTime = std::chrono::system_clock::now();

        using namespace MigrationTool::Crypto;

        uint8_t key[AES_KEY_SIZE]{};
        uint8_t iv[AES_IV_SIZE]{};
        GenerateRandomBytes(key, AES_KEY_SIZE);
        GenerateRandomBytes(iv, AES_IV_SIZE);

        bool crashed = false;
        try {
            std::vector<uint8_t> ciphertext(AES_TAG_SIZE);
            uint8_t outIv[AES_IV_SIZE]{};
            EncryptAesGcm(nullptr, 0, key, iv, nullptr, 0, ciphertext.data(), outIv);
        }
        catch (...) {
            crashed = true;
        }

        TestAssertion a1;
        a1.description = L"Empty encrypt should not crash";
        a1.expected = L"no exception";
        a1.actual = crashed ? L"crashed" : L"ok";
        a1.passed = !crashed;
        result.assertions.push_back(a1);

        result.passedAssertions = a1.passed ? 1 : 0;
        result.failedAssertions = a1.passed ? 0 : 1;
        result.status = a1.passed ? TestStatus::Passed : TestStatus::Failed;
        result.endTime = std::chrono::system_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            result.endTime - result.startTime);
        return result;
    }

} // namespace MigrationTool::Tests

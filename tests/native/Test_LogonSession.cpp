// ============================================================================
// Test_LogonSession.cpp - Logon Session Dry Run Tests
// OpenWizz Profile Migration Tool
//
// Simule exactement ce que Windows fait au démarrage de session
// sans interface graphique, en enchaînant :
//   1. LogonUser  (advapi32)  → obtenir un token d'accès
//   2. LoadUserProfile (userenv) → monter NTUSER.DAT et préparer les dossiers
//   3. Vérifier que lpProfilePath ≠ C:\Users\TEMP (profil temporaire)
//   4. UnloadUserProfile + CloseHandle (cleanup garanti)
//
// Vérifie aussi les 3 coupables du profil temporaire :
//   A. Clé .bak dans ProfileList
//   B. ACL NTFS du dossier profil (ownership)
//   C. Droits NTFS sur NTUSER.DAT
//
// ⚠ Ces tests créent un compte local temporaire (préfixe OW_LS_)
//   et le suppriment en fin de test. Ils nécessitent des droits Admin.
//   Sur une machine sans droits Admin ils sont automatiquement ignorés (Skipped).
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/Logging.hpp"

// Windows API headers
#include <Windows.h>
#include <userenv.h>
#include <lm.h>
#include <Sddl.h>
#include <Aclapi.h>
#include <shlobj.h>
#include <winreg.h>
#include <filesystem>
#include <format>
#include <string>
#include <vector>
#include <array>

#pragma comment(lib, "userenv.lib")
#pragma comment(lib, "netapi32.lib")
#pragma comment(lib, "advapi32.lib")

namespace fs = std::filesystem;

namespace MigrationTool::Tests {

    // =========================================================================
    // Constants
    // =========================================================================

    static constexpr const wchar_t* TEST_USER_PREFIX  = L"OW_LS_";
    static constexpr const wchar_t* TEST_USER_PASSWORD = L"OpenWizz@DryRun!2025";
    static constexpr const wchar_t* PROFILELIST_KEY   =
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList";
    static constexpr const wchar_t* TEMP_PROFILE_MARKER = L"TEMP";

    // =========================================================================
    // Helpers
    // =========================================================================

    static void FinalizeResult(TestResult& result) {
        result.passedAssertions = 0; result.failedAssertions = 0;
        for (const auto& a : result.assertions) {
            if (a.passed) result.passedAssertions++; else result.failedAssertions++;
        }
        result.status = (result.failedAssertions == 0) ? TestStatus::Passed : TestStatus::Failed;
        result.endTime = std::chrono::system_clock::now();
        result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            result.endTime - result.startTime);
    }

    static bool IsAdmin() {
        BOOL admin = FALSE;
        PSID sid = nullptr;
        SID_IDENTIFIER_AUTHORITY auth = SECURITY_NT_AUTHORITY;
        if (AllocateAndInitializeSid(&auth, 2, SECURITY_BUILTIN_DOMAIN_RID,
            DOMAIN_ALIAS_RID_ADMINS, 0,0,0,0,0,0, &sid)) {
            CheckTokenMembership(nullptr, sid, &admin);
            FreeSid(sid);
        }
        return (admin == TRUE);
    }

    /// <summary>Create a minimal local user. Returns true on success.</summary>
    static bool CreateTempUser(const std::wstring& name, const std::wstring& password) {
        USER_INFO_1 ui{};
        ui.usri1_name     = const_cast<LPWSTR>(name.c_str());
        ui.usri1_password = const_cast<LPWSTR>(password.c_str());
        ui.usri1_priv     = USER_PRIV_USER;
        ui.usri1_flags    = UF_SCRIPT | UF_DONT_EXPIRE_PASSWD;
        DWORD paramErr = 0;
        return NetUserAdd(nullptr, 1, reinterpret_cast<LPBYTE>(&ui), &paramErr) == NERR_Success;
    }

    /// <summary>Delete a local user account.</summary>
    static void DeleteTempUser(const std::wstring& name) {
        NetUserDel(nullptr, name.c_str());
    }

    /// <summary>Returns the SID string for a given local user name.</summary>
    static std::wstring GetUserSid(const std::wstring& name) {
        DWORD sidSize = 0, domainSize = 0;
        SID_NAME_USE use;
        LookupAccountNameW(nullptr, name.c_str(), nullptr, &sidSize, nullptr, &domainSize, &use);
        if (sidSize == 0) return {};

        std::vector<BYTE> sidBuf(sidSize);
        std::vector<wchar_t> domainBuf(domainSize);
        if (!LookupAccountNameW(nullptr, name.c_str(),
                sidBuf.data(), &sidSize, domainBuf.data(), &domainSize, &use))
            return {};

        LPWSTR sidStr = nullptr;
        if (!ConvertSidToStringSidW(sidBuf.data(), &sidStr)) return {};
        std::wstring result(sidStr);
        LocalFree(sidStr);
        return result;
    }

    // =========================================================================
    // Test A – ProfileList registry structure (pre-load, read-only)
    // =========================================================================

    /// <summary>
    /// Vérifie que les clés ProfileList ne contiennent pas de clé .bak
    /// pour les profils utilisateur standards.
    /// Purement read-only : aucune modification du registre.
    /// </summary>
    TestResult Test_LogonSession_NoStaleBackKeys() {
        TestResult result;
        result.testName        = L"LogonSession_NoStaleBackKeys";
        result.testDescription = L"ProfileList ne contient aucune clé SID.bak orpheline liée aux profils de test OpenWizz";
        result.category        = TestCategory::Security;
        result.severity        = TestSeverity::Critical;
        result.startTime       = std::chrono::system_clock::now();

        HKEY hProfileList = nullptr;
        LONG rc = RegOpenKeyExW(HKEY_LOCAL_MACHINE, PROFILELIST_KEY, 0, KEY_READ, &hProfileList);

        TestAssertion a1;
        a1.description = L"ProfileList registry key should be accessible";
        a1.expected = L"ERROR_SUCCESS"; a1.actual = std::to_wstring(rc);
        a1.passed = (rc == ERROR_SUCCESS);
        result.assertions.push_back(a1);

        if (rc != ERROR_SUCCESS) { FinalizeResult(result); return result; }

        std::vector<std::wstring> testBakKeys;
        std::vector<std::wstring> ambientBakKeys;
        wchar_t subKeyName[256];
        DWORD idx = 0;
        while (true) {
            DWORD nameLen = static_cast<DWORD>(std::size(subKeyName));
            LONG enumRc = RegEnumKeyExW(hProfileList, idx++, subKeyName, &nameLen,
                                        nullptr, nullptr, nullptr, nullptr);
            if (enumRc == ERROR_NO_MORE_ITEMS) break;
            if (enumRc != ERROR_SUCCESS) continue;

            std::wstring keyName(subKeyName, nameLen);
            if (keyName.size() > 4 && keyName.substr(keyName.size() - 4) == L".bak") {
                std::wstring baseSid = keyName.substr(0, keyName.size() - 4);
                HKEY hBase = nullptr;
                bool baseExists = (RegOpenKeyExW(hProfileList, baseSid.c_str(), 0, KEY_READ, &hBase) == ERROR_SUCCESS);
                if (hBase) RegCloseKey(hBase);
                if (baseExists) {
                    continue;
                }

                // Attribute orphan keys to OpenWizz logon-session test users when possible.
                HKEY hBak = nullptr;
                std::wstring profileImagePath;
                if (RegOpenKeyExW(hProfileList, keyName.c_str(), 0, KEY_READ, &hBak) == ERROR_SUCCESS) {
                    DWORD valueSize = 0;
                    LONG valueRc = RegGetValueW(hBak, nullptr, L"ProfileImagePath",
                        RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, nullptr, nullptr, &valueSize);
                    if (valueRc == ERROR_SUCCESS && valueSize >= sizeof(wchar_t)) {
                        std::wstring rawPath(valueSize / sizeof(wchar_t), L'\0');
                        valueRc = RegGetValueW(hBak, nullptr, L"ProfileImagePath",
                            RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, nullptr, rawPath.data(), &valueSize);
                        if (valueRc == ERROR_SUCCESS && valueSize >= sizeof(wchar_t)) {
                            rawPath.resize((valueSize / sizeof(wchar_t)) - 1);

                            DWORD expandedSize = ExpandEnvironmentStringsW(rawPath.c_str(), nullptr, 0);
                            if (expandedSize > 0) {
                                std::wstring expanded(expandedSize, L'\0');
                                DWORD expandedLen = ExpandEnvironmentStringsW(rawPath.c_str(), expanded.data(), expandedSize);
                                if (expandedLen > 0 && expandedLen <= expanded.size()) {
                                    expanded.resize(expandedLen - 1);
                                    profileImagePath = expanded;
                                }
                            }

                            if (profileImagePath.empty()) {
                                profileImagePath = rawPath;
                            }
                        }
                    }
                    RegCloseKey(hBak);
                }

                const std::wstring fileName = fs::path(profileImagePath).filename().wstring();
                if (!fileName.empty() && fileName.rfind(TEST_USER_PREFIX, 0) == 0) {
                    testBakKeys.push_back(keyName);
                } else {
                    ambientBakKeys.push_back(keyName);
                }
            }
        }
        RegCloseKey(hProfileList);

        if (!ambientBakKeys.empty() && testBakKeys.empty()) {
            result.status = TestStatus::Skipped;
            result.errorMessage = L"Précondition non satisfaite: clés SID.bak orphelines pré-existantes détectées (ex: "
                + ambientBakKeys.front() + L"). Nettoyer l'environnement avant exécution stricte.";
            result.endTime = std::chrono::system_clock::now();
            return result;
        }

        TestAssertion a2;
        a2.description = L"Aucune clé SID.bak orpheline pour les profils de test OpenWizz";
        a2.expected = L"0 clés .bak orphelines (OW_LS_*)";
        if (testBakKeys.empty()) {
            a2.actual = L"aucune";
        } else {
            a2.actual = std::to_wstring(testBakKeys.size()) + L" clés : " + testBakKeys[0];
        }
        a2.passed = testBakKeys.empty();
        result.assertions.push_back(a2);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test B – LogonUser + LoadUserProfile dry run (nécessite Admin)
    // =========================================================================

    /// <summary>
    /// Crée un utilisateur temporaire, charge son profil via LogonUser +
    /// LoadUserProfile, valide que le chemin retourné N'EST PAS un profil
    /// temporaire (C:\Users\TEMP ou équivalent), puis décharge proprement.
    /// </summary>
    TestResult Test_LogonSession_LoadUserProfile_DryRun() {
        TestResult result;
        result.testName        = L"LogonSession_LoadUserProfile_DryRun";
        result.testDescription =
            L"LogonUser + LoadUserProfile : vérifie que le chemin chargé est le bon profil (pas TEMP)";
        result.category        = TestCategory::Security;
        result.severity        = TestSeverity::Critical;
        result.startTime       = std::chrono::system_clock::now();

        if (!IsAdmin()) {
            result.status = TestStatus::Skipped;
            result.errorMessage = L"Nécessite des droits administrateur";
            result.endTime = std::chrono::system_clock::now();
            return result;
        }

        // --- Phase 1 : création du compte temporaire ---
        ULONGLONG tick = GetTickCount64();
        std::wstring userName = std::wstring(TEST_USER_PREFIX) + std::to_wstring(tick % 100000);

        bool userCreated = CreateTempUser(userName, TEST_USER_PASSWORD);

        TestAssertion a1;
        a1.description = L"Création du compte temporaire";
        a1.expected = L"success"; a1.actual = userCreated ? L"success" : L"failed";
        a1.passed = userCreated;
        result.assertions.push_back(a1);

        if (!userCreated) { FinalizeResult(result); return result; }

        // --- Phase 2 : LogonUser ---
        HANDLE hToken = nullptr;
        BOOL logonOk = LogonUserW(
            userName.c_str(),
            L".",                           // domaine = machine locale
            TEST_USER_PASSWORD,
            LOGON32_LOGON_INTERACTIVE,
            LOGON32_PROVIDER_DEFAULT,
            &hToken);

        TestAssertion a2;
        a2.description = L"LogonUser avec identifiants corrects";
        a2.expected = L"TRUE";
        a2.actual = logonOk ? L"TRUE" : (L"FALSE (err=" + std::to_wstring(GetLastError()) + L")");
        a2.passed = (logonOk == TRUE);
        result.assertions.push_back(a2);

        if (!logonOk) {
            DeleteTempUser(userName);
            FinalizeResult(result);
            return result;
        }

        // --- Phase 3 : LoadUserProfile ---
        PROFILEINFOW pi{};
        pi.dwSize     = sizeof(pi);
        pi.lpUserName = const_cast<LPWSTR>(userName.c_str());
        pi.dwFlags    = PI_NOUI; // pas d'interface graphique

        BOOL loadOk = LoadUserProfileW(hToken, &pi);
        DWORD loadErr = GetLastError();

        TestAssertion a3;
        a3.description = L"LoadUserProfile charge le profil sans erreur";
        a3.expected = L"TRUE";
        a3.actual = loadOk ? L"TRUE" : (L"FALSE (err=" + std::to_wstring(loadErr) + L")");
        a3.passed = (loadOk == TRUE);
        result.assertions.push_back(a3);

        if (loadOk && pi.lpProfilePath) {
            std::wstring profilePath(pi.lpProfilePath);

            // --- Phase 4a : Le chemin NE DOIT PAS contenir "TEMP" ---
            bool isTemp = (profilePath.find(TEMP_PROFILE_MARKER) != std::wstring::npos);

            TestAssertion a4;
            a4.description = L"Chemin du profil chargé ne doit pas être TEMP";
            a4.expected = L"C:\\Users\\" + userName;
            a4.actual = profilePath;
            a4.passed = !isTemp;
            result.assertions.push_back(a4);

            // --- Phase 4b : Le chemin DOIT contenir le nom d'utilisateur ---
            std::wstring lowerPath = profilePath;
            std::wstring lowerUser = userName;
            std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);
            std::transform(lowerUser.begin(), lowerUser.end(), lowerUser.begin(), ::towlower);

            TestAssertion a5;
            a5.description = L"Chemin du profil contient le nom d'utilisateur";
            a5.expected = L"contient '" + userName + L"'";
            a5.actual = profilePath;
            a5.passed = (lowerPath.find(lowerUser) != std::wstring::npos);
            result.assertions.push_back(a5);

            // --- Phase 4c : Le dossier profil doit exister sur le disque ---
            TestAssertion a6;
            a6.description = L"Dossier du profil existe sur le disque";
            a6.expected = L"exists"; a6.actual = fs::is_directory(profilePath) ? L"exists" : L"missing";
            a6.passed = fs::is_directory(profilePath);
            result.assertions.push_back(a6);

            // --- Phase 5 : Vérification des ACL du dossier profil ---
            if (fs::is_directory(profilePath)) {
                PSECURITY_DESCRIPTOR pSD = nullptr;
                PSID pOwner = nullptr;
                DWORD aclRc = GetNamedSecurityInfoW(
                    profilePath.c_str(), SE_FILE_OBJECT,
                    OWNER_SECURITY_INFORMATION,
                    &pOwner, nullptr, nullptr, nullptr, &pSD);

                TestAssertion a7;
                a7.description = L"Lecture des ACL du dossier profil";
                a7.expected = L"ERROR_SUCCESS"; a7.actual = std::to_wstring(aclRc);
                a7.passed = (aclRc == ERROR_SUCCESS);
                result.assertions.push_back(a7);

                if (aclRc == ERROR_SUCCESS && pOwner) {
                    // L'owner doit être le nouvel utilisateur (pas un SID inconnu)
                    LPWSTR ownerStr = nullptr;
                    if (ConvertSidToStringSidW(pOwner, &ownerStr)) {
                        std::wstring ownerSid(ownerStr);
                        LocalFree(ownerStr);
                        std::wstring expectedSid = GetUserSid(userName);

                        TestAssertion a8;
                        a8.description = L"Owner du dossier profil = SID du nouvel utilisateur";
                        a8.expected = expectedSid.empty() ? L"<SID>" : expectedSid;
                        a8.actual = ownerSid;
                        // On accepte aussi SYSTEM comme owner (cas Windows 11 récent)
                        a8.passed = (!expectedSid.empty() && ownerSid == expectedSid) ||
                                    ownerSid.find(L"S-1-5-18") != std::wstring::npos; // SYSTEM
                        result.assertions.push_back(a8);
                    }
                }
                if (pSD) LocalFree(pSD);
            }

            // --- Phase 6 : Vérification des droits sur NTUSER.DAT ---
            std::wstring ntuserPath = profilePath + L"\\NTUSER.DAT";
            if (fs::exists(ntuserPath)) {
                DWORD fileAttr = GetFileAttributesW(ntuserPath.c_str());

                TestAssertion a9;
                a9.description = L"NTUSER.DAT existe et est accessible";
                a9.expected = L"INVALID_FILE_ATTRIBUTES != result";
                a9.actual = (fileAttr != INVALID_FILE_ATTRIBUTES) ? L"accessible" : L"inaccessible";
                a9.passed = (fileAttr != INVALID_FILE_ATTRIBUTES);
                result.assertions.push_back(a9);

                // NTUSER.DAT ne doit PAS être marqué Read-Only
                if (fileAttr != INVALID_FILE_ATTRIBUTES) {
                    TestAssertion a10;
                    a10.description = L"NTUSER.DAT ne doit pas être en lecture seule";
                    a10.expected = L"not read-only";
                    bool readOnly = (fileAttr & FILE_ATTRIBUTE_READONLY) != 0;
                    a10.actual = readOnly ? L"read-only" : L"writable";
                    a10.passed = !readOnly;
                    result.assertions.push_back(a10);
                }
            }
        }

        // --- Cleanup garanti : UnloadUserProfile + CloseHandle ---
        if (loadOk && pi.hProfile)
            UnloadUserProfile(hToken, pi.hProfile);
        if (hToken)
            CloseHandle(hToken);

        // Attente courte pour que Windows libère les handles sur le profil
        Sleep(500);
        DeleteTempUser(userName);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test C – LogonUser avec mauvais mot de passe (dry-safe, pas d'admin requis)
    // =========================================================================

    TestResult Test_LogonSession_WrongPassword_Rejected() {
        TestResult result;
        result.testName        = L"LogonSession_WrongPassword_Rejected";
        result.testDescription = L"LogonUser rejette un mauvais mot de passe (ERROR_LOGON_FAILURE)";
        result.category        = TestCategory::Security;
        result.severity        = TestSeverity::Critical;
        result.startTime       = std::chrono::system_clock::now();

        // Compte qui n'existe pas → pas de modification du système
        HANDLE hToken = nullptr;
        BOOL ok = LogonUserW(
            L"OW_NonExistentUser_ABCXYZ",
            L".",
            L"WrongPassword123!",
            LOGON32_LOGON_INTERACTIVE,
            LOGON32_PROVIDER_DEFAULT,
            &hToken);
        DWORD err = GetLastError();
        if (hToken) CloseHandle(hToken);

        TestAssertion a1;
        a1.description = L"LogonUser avec compte inexistant doit échouer";
        a1.expected = L"FALSE"; a1.actual = ok ? L"TRUE (inattendu!)" : L"FALSE";
        a1.passed = !ok;
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"Erreur retournée = ERROR_LOGON_FAILURE (1326) ou ERROR_NO_SUCH_USER (1317)";
        a2.expected = L"1317 ou 1326";
        a2.actual = std::to_wstring(err);
        a2.passed = (err == ERROR_LOGON_FAILURE || err == ERROR_NO_SUCH_USER ||
                     err == ERROR_ACCOUNT_RESTRICTION);
        result.assertions.push_back(a2);

        FinalizeResult(result);
        return result;
    }

    // =========================================================================
    // Test D – ProfileImagePath cohérence registre vs disque (read-only)
    // =========================================================================

    TestResult Test_LogonSession_ProfileImagePath_Coherence() {
        TestResult result;
        result.testName        = L"LogonSession_ProfileImagePath_Coherence";
        result.testDescription =
            L"Chaque ProfileImagePath dans le registre correspond à un dossier existant sur disque";
        result.category        = TestCategory::Security;
        result.severity        = TestSeverity::Major;
        result.startTime       = std::chrono::system_clock::now();

        HKEY hProfileList = nullptr;
        LONG rc = RegOpenKeyExW(HKEY_LOCAL_MACHINE, PROFILELIST_KEY, 0, KEY_READ, &hProfileList);
        if (rc != ERROR_SUCCESS) {
            result.status = TestStatus::Skipped;
            result.errorMessage = L"Impossible d'ouvrir ProfileList (droits insuffisants)";
            result.endTime = std::chrono::system_clock::now();
            return result;
        }

        std::vector<std::wstring> mismatches;
        int checked = 0;
        wchar_t subKeyName[256];
        DWORD idx = 0;

        while (true) {
            DWORD nameLen = static_cast<DWORD>(std::size(subKeyName));
            if (RegEnumKeyExW(hProfileList, idx++, subKeyName, &nameLen,
                              nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;

            std::wstring keyName(subKeyName, nameLen);
            // Skip .bak keys and system SIDs (S-1-5-18, S-1-5-19, S-1-5-20)
            if (keyName.find(L".bak") != std::wstring::npos) continue;
            if (keyName == L"S-1-5-18" || keyName == L"S-1-5-19" || keyName == L"S-1-5-20") continue;

            HKEY hSid = nullptr;
            if (RegOpenKeyExW(hProfileList, keyName.c_str(), 0, KEY_READ, &hSid) != ERROR_SUCCESS) continue;

            wchar_t profilePath[MAX_PATH]{};
            DWORD type = REG_SZ, pathLen = sizeof(profilePath);
            LONG vrc = RegQueryValueExW(hSid, L"ProfileImagePath", nullptr, &type,
                                        reinterpret_cast<LPBYTE>(profilePath), &pathLen);
            RegCloseKey(hSid);
            if (vrc != ERROR_SUCCESS) continue;

            // Expand environment variables (%SystemDrive%, etc.)
            wchar_t expanded[MAX_PATH]{};
            ExpandEnvironmentStringsW(profilePath, expanded, MAX_PATH);

            checked++;
            if (!fs::is_directory(expanded))
                mismatches.push_back(std::wstring(expanded));
        }
        RegCloseKey(hProfileList);

        TestAssertion a1;
        a1.description = L"Au moins un profil utilisateur standard trouvé";
        a1.expected = L">= 1"; a1.actual = std::to_wstring(checked);
        a1.passed = (checked >= 1);
        result.assertions.push_back(a1);

        TestAssertion a2;
        a2.description = L"Tous les ProfileImagePath pointent vers un dossier existant";
        a2.expected = L"0 écarts";
        if (mismatches.empty()) {
            a2.actual = L"aucun écart";
        } else {
            a2.actual = std::to_wstring(mismatches.size()) + L" manquant(s) : " + mismatches[0];
        }
        a2.passed = mismatches.empty();
        result.assertions.push_back(a2);

        FinalizeResult(result);
        return result;
    }

} // namespace MigrationTool::Tests

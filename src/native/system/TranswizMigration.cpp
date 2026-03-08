// ============================================================================
// TranswizMigration.cpp
// Transwiz-Style SID Translation & Modern ProfSvc Registration Implementation
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#include "../include/TranswizMigration.hpp"
#include "../include/Privileges.hpp"
#include "../include/Logging.hpp"

#include <algorithm>
#include <ranges>
#include <sddl.h>
#include <ShlObj.h>
#include <UserEnv.h>
#include <span>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "userenv.lib")

namespace MigrationTool {

    // =========================================================================
    // Constants to replace magic numbers (SonarQube: S109)
    // =========================================================================
    static constexpr DWORD MAX_VALUE_NAME_LEN = 16384;
    static constexpr DWORD MAX_SUBKEY_NAME_LEN = 256;
    static constexpr const wchar_t* USERPROFILE_VAR = L"%USERPROFILE%";

    // =========================================================================
    // TranswizEngine Implementation
    // =========================================================================

    TranswizEngine::TranswizEngine() = default;

    TranswizEngine::~TranswizEngine() {
        if (m_mounted) {
            (void)UnmountHive();
        }
    }

    std::expected<void, OwErrorCode> TranswizEngine::EnsurePrivileges() {
        if (!OwSecurity::EnablePrivilege(SE_BACKUP_NAME)) {
            OwLog::Warn(L"Failed to enable SE_BACKUP_NAME", L"TranswizEngine");
            return std::unexpected(OwErrorCode::PRIVILEGE_MISSING);
        }
        if (!OwSecurity::EnablePrivilege(SE_RESTORE_NAME)) {
            OwLog::Warn(L"Failed to enable SE_RESTORE_NAME", L"TranswizEngine");
            return std::unexpected(OwErrorCode::PRIVILEGE_MISSING);
        }
        return {};
    }

    std::expected<void, OwErrorCode> TranswizEngine::MountHive(const std::wstring& hivePath) {
        if (m_mounted) {
            auto res = UnmountHive();
            if (!res) return res;
        }

        auto privResult = EnsurePrivileges();
        if (!privResult) return privResult;

        LONG status = RegLoadKeyW(HKEY_USERS, MOUNT_KEY_NAME, hivePath.c_str());
        if (status != ERROR_SUCCESS) {
            OwLog::Error(L"RegLoadKeyW failed: " + std::to_wstring(status), L"TranswizEngine");
            return std::unexpected(OwErrorCode::REGISTRY_LOAD_FAILED);
        }

        m_mounted = true;
        m_hivePath = hivePath;
        OwLog::Info(L"Hive mounted: " + hivePath, L"TranswizEngine");
        return {};
    }

    std::expected<void, OwErrorCode> TranswizEngine::UnmountHive() {
        if (!m_mounted) return {};

        LONG status = RegUnLoadKeyW(HKEY_USERS, MOUNT_KEY_NAME);
        if (status != ERROR_SUCCESS) {
            OwLog::Error(L"RegUnLoadKeyW failed: " + std::to_wstring(status), L"TranswizEngine");
            return std::unexpected(OwErrorCode::REGISTRY_FIXUP_FAILED);
        }

        m_mounted = false;
        m_hivePath.clear();
        OwLog::Info(L"Hive unmounted", L"TranswizEngine");
        return {};
    }

    std::expected<TranswizStats, OwErrorCode> TranswizEngine::ReplaceSidRecursive(
        const std::wstring& sourceSid,
        const std::wstring& targetSid,
        TranswizProgress progress) {

        if (!m_mounted) {
            return std::unexpected(OwErrorCode::REGISTRY_LOAD_FAILED);
        }

        TranswizStats stats;

        std::wstring mountPath = std::wstring(MOUNT_KEY_NAME);
        HKEY hMountRoot = nullptr;
        LONG status = RegOpenKeyExW(HKEY_USERS, mountPath.c_str(), 0, KEY_ALL_ACCESS, &hMountRoot);
        if (status != ERROR_SUCCESS) {
            return std::unexpected(OwErrorCode::REGISTRY_LOAD_FAILED);
        }

        ProcessKeyRecursive(hMountRoot, L"", sourceSid, targetSid, stats, progress);
        RegCloseKey(hMountRoot);

        OwLog::Info(L"SID replacement complete: " + std::to_wstring(stats.valuesReplaced)
            + L" values replaced in " + std::to_wstring(stats.keysProcessed) + L" keys",
            L"TranswizEngine");

        return stats;
    }

    void TranswizEngine::ProcessKeyRecursive(
        HKEY hKey,
        const std::wstring& keyPath,
        const std::wstring& sourceSid,
        const std::wstring& targetSid,
        TranswizStats& stats,
        TranswizProgress& progress) {

        stats.keysProcessed++;

        if (progress) {
            int pct = static_cast<int>(std::min(stats.keysProcessed * 100 / (stats.keysProcessed + 100), uint64_t{99}));
            progress(pct, stats.keysProcessed, keyPath);
        }

        // Enumerate values
        DWORD valueIndex = 0;
        wchar_t valueName[MAX_VALUE_NAME_LEN];
        DWORD valueNameLen = MAX_VALUE_NAME_LEN;
        DWORD valueType = 0;
        DWORD dataSize = 0;

        while (RegEnumValueW(hKey, valueIndex, valueName, &valueNameLen,
            nullptr, &valueType, nullptr, &dataSize) == ERROR_SUCCESS) {

            stats.valuesScanned++;
            std::wstring valName(valueName);

            if (valueType == REG_SZ || valueType == REG_EXPAND_SZ) {
                if (ReplaceSidInStringValue(hKey, valName, valueType, sourceSid, targetSid)) {
                    stats.valuesReplaced++;
                }
            }
            else if (valueType == REG_BINARY) {
                stats.binaryValuesScanned++;
                if (ReplaceSidInBinaryValue(hKey, valName, sourceSid, targetSid)) {
                    stats.binaryValuesReplaced++;
                    stats.valuesReplaced++;
                }
            }

            valueIndex++;
            valueNameLen = MAX_VALUE_NAME_LEN;
            dataSize = 0;
        }

        // Enumerate subkeys
        DWORD subKeyIndex = 0;
        wchar_t subKeyName[MAX_SUBKEY_NAME_LEN];
        DWORD subKeyNameLen = MAX_SUBKEY_NAME_LEN;

        while (RegEnumKeyExW(hKey, subKeyIndex, subKeyName, &subKeyNameLen,
            nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) {

            HKEY hSubKey = nullptr;
            if (RegOpenKeyExW(hKey, subKeyName, 0, KEY_ALL_ACCESS, &hSubKey) == ERROR_SUCCESS) {
                std::wstring subKeyPath = keyPath.empty()
                    ? std::wstring(subKeyName)
                    : keyPath + L"\\" + subKeyName;
                ProcessKeyRecursive(hSubKey, subKeyPath, sourceSid, targetSid, stats, progress);
                RegCloseKey(hSubKey);
            }
            else {
                stats.errors++;
                stats.failedKeys.push_back(keyPath + L"\\" + subKeyName);
            }

            subKeyIndex++;
            subKeyNameLen = MAX_SUBKEY_NAME_LEN;
        }
    }

    bool TranswizEngine::ReplaceSidInStringValue(
        HKEY hKey,
        const std::wstring& valueName,
        DWORD valueType,
        const std::wstring& sourceSid,
        const std::wstring& targetSid) {

        // Read the current value
        DWORD dataSize = 0;
        if (RegQueryValueExW(hKey, valueName.c_str(), nullptr, nullptr, nullptr, &dataSize) != ERROR_SUCCESS) {
            return false;
        }

        std::vector<uint8_t> buffer(dataSize);
        if (RegQueryValueExW(hKey, valueName.c_str(), nullptr, nullptr, buffer.data(), &dataSize) != ERROR_SUCCESS) {
            return false;
        }

        std::wstring value(reinterpret_cast<const wchar_t*>(buffer.data()), dataSize / sizeof(wchar_t));
        // Remove trailing null
        while (!value.empty() && value.back() == L'\0') {
            value.pop_back();
        }

        // Search and replace
        bool modified = false;
        size_t pos = 0;
        while ((pos = value.find(sourceSid, pos)) != std::wstring::npos) {
            value.replace(pos, sourceSid.length(), targetSid);
            pos += targetSid.length();
            modified = true;
        }

        if (!modified) return false;

        // Write back with null terminator
        value += L'\0';
        DWORD newSize = static_cast<DWORD>(value.size() * sizeof(wchar_t));
        LONG status = RegSetValueExW(hKey, valueName.c_str(), 0, valueType,
            reinterpret_cast<const BYTE*>(value.c_str()), newSize);

        return status == ERROR_SUCCESS;
    }

    bool TranswizEngine::ReplaceSidInBinaryValue(
        HKEY hKey,
        const std::wstring& valueName,
        const std::wstring& sourceSid,
        const std::wstring& targetSid) {

        // Read binary data
        DWORD dataSize = 0;
        if (RegQueryValueExW(hKey, valueName.c_str(), nullptr, nullptr, nullptr, &dataSize) != ERROR_SUCCESS) {
            return false;
        }
        if (dataSize == 0) return false;

        std::vector<uint8_t> data(dataSize);
        if (RegQueryValueExW(hKey, valueName.c_str(), nullptr, nullptr, data.data(), &dataSize) != ERROR_SUCCESS) {
            return false;
        }

        // Convert SID strings to UTF-16LE byte patterns for binary search
        auto toBytes = [](const std::wstring& s) -> std::vector<uint8_t> {
            std::vector<uint8_t> bytes(s.size() * sizeof(wchar_t));
            std::memcpy(bytes.data(), s.data(), bytes.size());
            return bytes;
        };

        std::vector<uint8_t> sourcePattern = toBytes(sourceSid);
        std::vector<uint8_t> targetPattern = toBytes(targetSid);

        // Use std::span + std::ranges::search for C++23 binary scanning
        std::span<uint8_t> dataSpan(data);
        bool modified = false;

        // If source and target are the same size, in-place replace
        if (sourcePattern.size() == targetPattern.size()) {
            auto it = dataSpan.begin();
            while (it != dataSpan.end()) {
                auto remaining = std::span<uint8_t>(it, dataSpan.end());
                auto found = std::ranges::search(remaining, sourcePattern);
                if (found.empty()) break;

                auto offset = std::distance(remaining.begin(), found.begin());
                std::ranges::copy(targetPattern, it + offset);
                it += offset + static_cast<ptrdiff_t>(targetPattern.size());
                modified = true;
            }
        }
        else {
            // Different sizes: rebuild the buffer
            std::vector<uint8_t> newData;
            newData.reserve(data.size());
            size_t pos = 0;

            while (pos < data.size()) {
                if (pos + sourcePattern.size() <= data.size()) {
                    std::span<const uint8_t> window(data.data() + pos, sourcePattern.size());
                    if (std::ranges::equal(window, sourcePattern)) {
                        newData.insert(newData.end(), targetPattern.begin(), targetPattern.end());
                        pos += sourcePattern.size();
                        modified = true;
                        continue;
                    }
                }
                newData.push_back(data[pos]);
                pos++;
            }

            if (modified) {
                data = std::move(newData);
            }
        }

        if (!modified) return false;

        LONG status = RegSetValueExW(hKey, valueName.c_str(), 0, REG_BINARY,
            data.data(), static_cast<DWORD>(data.size()));

        return status == ERROR_SUCCESS;
    }

    std::expected<void, OwErrorCode> TranswizEngine::ApplyHivePermissions(const std::wstring& targetSid) {
        if (!m_mounted) {
            return std::unexpected(OwErrorCode::REGISTRY_LOAD_FAILED);
        }

        // Convert SID string to PSID
        PSID pSid = nullptr;
        if (!ConvertStringSidToSidW(targetSid.c_str(), &pSid)) {
            return std::unexpected(OwErrorCode::INVALID_PARAMETER);
        }

        HKEY hMountRoot = nullptr;
        LONG status = RegOpenKeyExW(HKEY_USERS, MOUNT_KEY_NAME, 0,
            WRITE_OWNER | WRITE_DAC, &hMountRoot);
        if (status != ERROR_SUCCESS) {
            LocalFree(pSid);
            return std::unexpected(OwErrorCode::REGISTRY_LOAD_FAILED);
        }

        // Set owner
        DWORD setResult = SetSecurityInfo(
            hMountRoot,
            SE_REGISTRY_KEY,
            OWNER_SECURITY_INFORMATION,
            pSid,
            nullptr,
            nullptr,
            nullptr);

        if (setResult != ERROR_SUCCESS) {
            OwLog::Error(L"SetSecurityInfo (owner) failed: " + std::to_wstring(setResult),
                L"TranswizEngine");
            RegCloseKey(hMountRoot);
            LocalFree(pSid);
            return std::unexpected(OwErrorCode::REGISTRY_FIXUP_FAILED);
        }

        // Build Full Control DACL for the target SID
        EXPLICIT_ACCESS_W ea = {};
        ea.grfAccessPermissions = KEY_ALL_ACCESS;
        ea.grfAccessMode = SET_ACCESS;
        ea.grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
        ea.Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea.Trustee.TrusteeType = TRUSTEE_IS_USER;
        ea.Trustee.ptstrName = reinterpret_cast<LPWSTR>(pSid);

        PACL pNewDacl = nullptr;
        setResult = SetEntriesInAclW(1, &ea, nullptr, &pNewDacl);
        if (setResult != ERROR_SUCCESS) {
            RegCloseKey(hMountRoot);
            LocalFree(pSid);
            return std::unexpected(OwErrorCode::REGISTRY_FIXUP_FAILED);
        }

        // Apply DACL
        setResult = SetSecurityInfo(
            hMountRoot,
            SE_REGISTRY_KEY,
            DACL_SECURITY_INFORMATION,
            nullptr,
            nullptr,
            pNewDacl,
            nullptr);

        LocalFree(pNewDacl);
        RegCloseKey(hMountRoot);
        LocalFree(pSid);

        if (setResult != ERROR_SUCCESS) {
            OwLog::Error(L"SetSecurityInfo (DACL) failed: " + std::to_wstring(setResult),
                L"TranswizEngine");
            return std::unexpected(OwErrorCode::REGISTRY_FIXUP_FAILED);
        }

        OwLog::Info(L"Hive permissions applied for SID: " + targetSid, L"TranswizEngine");
        return {};
    }

    std::expected<TranswizStats, OwErrorCode> TranswizEngine::MigrateHive(
        const std::wstring& hivePath,
        const std::wstring& sourceSid,
        const std::wstring& targetSid,
        TranswizProgress progress) {

        // Step 1: Mount
        auto mountResult = MountHive(hivePath);
        if (!mountResult) return std::unexpected(mountResult.error());

        // Step 2: Recursive SID replacement
        auto replaceResult = ReplaceSidRecursive(sourceSid, targetSid, progress);
        if (!replaceResult) {
            (void)UnmountHive();
            return std::unexpected(replaceResult.error());
        }

        auto stats = replaceResult.value();

        // Step 3: Apply permissions
        auto permResult = ApplyHivePermissions(targetSid);
        if (!permResult) {
            OwLog::Warn(L"Permission application failed, continuing", L"TranswizEngine");
            stats.errors++;
        }

        // Step 4: Unmount
        auto unmountResult = UnmountHive();
        if (!unmountResult) {
            stats.errors++;
        }

        return stats;
    }

    // =========================================================================
    // ProfSvcManager Implementation
    // =========================================================================

    std::expected<void, OwErrorCode> ProfSvcManager::EnsureProfileListEntry(
        const std::wstring& sid,
        const std::wstring& profileImagePath) {

        std::wstring keyPath = std::wstring(PROFILE_LIST_KEY) + L"\\" + sid;

        HKEY hKey = nullptr;
        DWORD disposition = 0;
        LONG status = RegCreateKeyExW(
            HKEY_LOCAL_MACHINE,
            keyPath.c_str(),
            0, nullptr,
            REG_OPTION_NON_VOLATILE,
            KEY_WRITE | KEY_READ,
            nullptr,
            &hKey,
            &disposition);

        if (status != ERROR_SUCCESS) {
            return std::unexpected(OwErrorCode::REGISTRY_FIXUP_FAILED);
        }

        // Set ProfileImagePath
        std::wstring pathValue = profileImagePath;
        status = RegSetValueExW(hKey, L"ProfileImagePath", 0, REG_EXPAND_SZ,
            reinterpret_cast<const BYTE*>(pathValue.c_str()),
            static_cast<DWORD>((pathValue.size() + 1) * sizeof(wchar_t)));

        if (status != ERROR_SUCCESS) {
            RegCloseKey(hKey);
            return std::unexpected(OwErrorCode::REGISTRY_FIXUP_FAILED);
        }

        // Set Flags (0 = local profile)
        DWORD flags = 0;
        status = RegSetValueExW(hKey, L"Flags", 0, REG_DWORD,
            reinterpret_cast<const BYTE*>(&flags), sizeof(DWORD));
        if (status != ERROR_SUCCESS) {
            OwLog::Warn(L"Failed to set Flags for SID: " + sid, L"ProfSvcManager");
        }

        // Initialize RefCount = 0, State = 0 for clean first-login
        DWORD zero = 0;
        status = RegSetValueExW(hKey, L"RefCount", 0, REG_DWORD,
            reinterpret_cast<const BYTE*>(&zero), sizeof(DWORD));
        if (status != ERROR_SUCCESS) {
            OwLog::Warn(L"Failed to set RefCount for SID: " + sid, L"ProfSvcManager");
        }
        status = RegSetValueExW(hKey, L"State", 0, REG_DWORD,
            reinterpret_cast<const BYTE*>(&zero), sizeof(DWORD));
        if (status != ERROR_SUCCESS) {
            OwLog::Warn(L"Failed to set State for SID: " + sid, L"ProfSvcManager");
        }

        RegCloseKey(hKey);

        OwLog::Info(L"ProfileList entry ensured for SID: " + sid
            + (disposition == REG_CREATED_NEW_KEY ? L" (created)" : L" (updated)"),
            L"ProfSvcManager");

        return {};
    }

    std::expected<ProfileListEntry, OwErrorCode> ProfSvcManager::ReadProfileListEntry(
        const std::wstring& sid) {

        ProfileListEntry entry;
        entry.sid = sid;

        std::wstring keyPath = std::wstring(PROFILE_LIST_KEY) + L"\\" + sid;

        HKEY hKey = nullptr;
        LONG status = RegOpenKeyExW(HKEY_LOCAL_MACHINE, keyPath.c_str(), 0, KEY_READ, &hKey);
        if (status != ERROR_SUCCESS) {
            entry.exists = false;
            return entry;
        }

        entry.exists = true;

        // Read ProfileImagePath
        wchar_t pathBuf[MAX_PATH];
        DWORD pathSize = sizeof(pathBuf);
        if (RegQueryValueExW(hKey, L"ProfileImagePath", nullptr, nullptr,
            reinterpret_cast<LPBYTE>(pathBuf), &pathSize) == ERROR_SUCCESS) {
            entry.profileImagePath = pathBuf;
        }

        // Read State
        DWORD val = 0;
        DWORD valSize = sizeof(val);
        if (RegQueryValueExW(hKey, L"State", nullptr, nullptr,
            reinterpret_cast<LPBYTE>(&val), &valSize) == ERROR_SUCCESS) {
            entry.state = val;
        }

        // Read RefCount
        valSize = sizeof(val);
        if (RegQueryValueExW(hKey, L"RefCount", nullptr, nullptr,
            reinterpret_cast<LPBYTE>(&val), &valSize) == ERROR_SUCCESS) {
            entry.refCount = val;
        }

        // Read Flags
        valSize = sizeof(val);
        if (RegQueryValueExW(hKey, L"Flags", nullptr, nullptr,
            reinterpret_cast<LPBYTE>(&val), &valSize) == ERROR_SUCCESS) {
            entry.flags = val;
        }

        RegCloseKey(hKey);
        return entry;
    }

    std::expected<void, OwErrorCode> ProfSvcManager::ResetSessionState(const std::wstring& sid) {
        std::wstring keyPath = std::wstring(PROFILE_LIST_KEY) + L"\\" + sid;

        HKEY hKey = nullptr;
        LONG status = RegOpenKeyExW(HKEY_LOCAL_MACHINE, keyPath.c_str(), 0, KEY_WRITE, &hKey);
        if (status != ERROR_SUCCESS) {
            return std::unexpected(OwErrorCode::REGISTRY_FIXUP_FAILED);
        }

        DWORD zero = 0;
        LONG refStatus = RegSetValueExW(hKey, L"RefCount", 0, REG_DWORD,
            reinterpret_cast<const BYTE*>(&zero), sizeof(DWORD));
        LONG stateStatus = RegSetValueExW(hKey, L"State", 0, REG_DWORD,
            reinterpret_cast<const BYTE*>(&zero), sizeof(DWORD));

        RegCloseKey(hKey);

        if (refStatus != ERROR_SUCCESS || stateStatus != ERROR_SUCCESS) {
            OwLog::Warn(L"Partial failure resetting session state for SID: " + sid, L"ProfSvcManager");
        }
        OwLog::Info(L"Session state reset for SID: " + sid, L"ProfSvcManager");
        return {};
    }

    std::expected<std::vector<KnownFolderCheck>, OwErrorCode> ProfSvcManager::VerifyKnownFolders(
        const std::wstring& profilePath,
        const std::wstring& hivePath) {

        std::vector<KnownFolderCheck> checks;

        // Mount the hive temporarily to check known folder paths
        const wchar_t* tempMount = L"OW_KF_CHECK";

        // Enable privileges
        if (!OwSecurity::EnablePrivilege(SE_BACKUP_NAME) ||
            !OwSecurity::EnablePrivilege(SE_RESTORE_NAME)) {
            OwLog::Warn(L"Failed to enable backup/restore privileges", L"ProfSvcManager");
            return std::unexpected(OwErrorCode::PRIVILEGE_MISSING);
        }

        LONG status = RegLoadKeyW(HKEY_USERS, tempMount, hivePath.c_str());
        if (status != ERROR_SUCCESS) {
            return std::unexpected(OwErrorCode::REGISTRY_LOAD_FAILED);
        }

        std::wstring shellKey = std::wstring(tempMount) + L"\\" + SHELL_FOLDERS_KEY;
        HKEY hShellKey = nullptr;
        status = RegOpenKeyExW(HKEY_USERS, shellKey.c_str(), 0, KEY_READ, &hShellKey);

        if (status == ERROR_SUCCESS) {
            struct FolderMapping {
                const wchar_t* regValue;
                const wchar_t* folderName;
                const wchar_t* subDir;
            };

            constexpr FolderMapping folders[] = {
                { L"Desktop",                 L"Desktop",    L"\\Desktop" },
                { L"Personal",                L"Documents",  L"\\Documents" },
                { L"{F42EE2D3-909F-4907-8871-4C22FC0BF756}", L"Documents", L"\\Documents" },
                { L"AppData",                 L"AppData",    L"\\AppData\\Roaming" },
                { L"Local AppData",           L"LocalAppData", L"\\AppData\\Local" },
            };

            for (const auto& folder : folders) {
                KnownFolderCheck check;
                check.folderName = folder.folderName;
                check.expectedPath = profilePath + folder.subDir;

                wchar_t valueBuf[MAX_PATH];
                DWORD bufSize = sizeof(valueBuf);
                if (RegQueryValueExW(hShellKey, folder.regValue, nullptr, nullptr,
                    reinterpret_cast<LPBYTE>(valueBuf), &bufSize) == ERROR_SUCCESS) {
                    check.actualPath = valueBuf;
                    // Expand %USERPROFILE% if present
                    bool usesProfileVar = (check.actualPath.find(USERPROFILE_VAR) != std::wstring::npos);
                    if (usesProfileVar) {
                        std::wstring expanded = check.actualPath;
                        size_t pos = expanded.find(USERPROFILE_VAR);
                        if (pos != std::wstring::npos) {
                            expanded.replace(pos, wcslen(USERPROFILE_VAR), profilePath);
                        }
                        check.actualPath = expanded;
                    }

                    // Check alignment (case-insensitive), or accept paths using %USERPROFILE% variable
                    check.aligned = (_wcsicmp(check.actualPath.c_str(), check.expectedPath.c_str()) == 0)
                        || usesProfileVar;
                }
                else {
                    check.actualPath = L"(not set)";
                    check.aligned = false;
                }

                checks.push_back(std::move(check));
            }

            RegCloseKey(hShellKey);
        }

        LONG unloadStatus = RegUnLoadKeyW(HKEY_USERS, tempMount);
        if (unloadStatus != ERROR_SUCCESS) {
            OwLog::Warn(L"Failed to unload temp hive: " + std::to_wstring(unloadStatus), L"ProfSvcManager");
        }
        return checks;
    }

    std::expected<void, OwErrorCode> ProfSvcManager::AlignKnownFolders(
        const std::wstring& oldProfilePath,
        const std::wstring& newProfilePath,
        const std::wstring& hivePath) {

        if (!OwSecurity::EnablePrivilege(SE_BACKUP_NAME) ||
            !OwSecurity::EnablePrivilege(SE_RESTORE_NAME)) {
            OwLog::Warn(L"Failed to enable backup/restore privileges", L"ProfSvcManager");
            return std::unexpected(OwErrorCode::PRIVILEGE_MISSING);
        }

        const wchar_t* tempMount = L"OW_KF_ALIGN";
        LONG status = RegLoadKeyW(HKEY_USERS, tempMount, hivePath.c_str());
        if (status != ERROR_SUCCESS) {
            return std::unexpected(OwErrorCode::REGISTRY_LOAD_FAILED);
        }

        std::wstring shellKey = std::wstring(tempMount) + L"\\" + SHELL_FOLDERS_KEY;
        HKEY hShellKey = nullptr;
        status = RegOpenKeyExW(HKEY_USERS, shellKey.c_str(), 0, KEY_READ | KEY_WRITE, &hShellKey);

        if (status == ERROR_SUCCESS) {
            // Enumerate all values and replace old path with new
            DWORD index = 0;
            wchar_t valueName[MAX_SUBKEY_NAME_LEN];
            DWORD valueNameLen = MAX_SUBKEY_NAME_LEN;
            DWORD valueType = 0;
            DWORD dataSize = 0;

            while (RegEnumValueW(hShellKey, index, valueName, &valueNameLen,
                nullptr, &valueType, nullptr, &dataSize) == ERROR_SUCCESS) {

                if (valueType == REG_SZ || valueType == REG_EXPAND_SZ) {
                    std::vector<uint8_t> buffer(dataSize);
                    DWORD readSize = dataSize;
                    if (RegQueryValueExW(hShellKey, valueName, nullptr, nullptr,
                        buffer.data(), &readSize) == ERROR_SUCCESS) {

                        std::wstring value(reinterpret_cast<const wchar_t*>(buffer.data()),
                            readSize / sizeof(wchar_t));
                        while (!value.empty() && value.back() == L'\0') value.pop_back();

                        // Replace old path with new (case-insensitive)
                        std::wstring lowerValue = value;
                        std::wstring lowerOld = oldProfilePath;
                        std::ranges::transform(lowerValue, lowerValue.begin(), ::towlower);
                        std::ranges::transform(lowerOld, lowerOld.begin(), ::towlower);

                        // Replace all occurrences (case-insensitive)
                        bool valueModified = false;
                        size_t pos = 0;
                        while ((pos = lowerValue.find(lowerOld, pos)) != std::wstring::npos) {
                            value.replace(pos, oldProfilePath.length(), newProfilePath);
                            // Rebuild lowercase view after replacement
                            lowerValue = value;
                            std::ranges::transform(lowerValue, lowerValue.begin(), ::towlower);
                            pos += newProfilePath.length();
                            valueModified = true;
                        }
                        if (valueModified) {
                            value += L'\0';
                            DWORD newSize = static_cast<DWORD>(value.size() * sizeof(wchar_t));
                            LONG writeStatus = RegSetValueExW(hShellKey, valueName, 0, valueType,
                                reinterpret_cast<const BYTE*>(value.c_str()), newSize);
                            if (writeStatus != ERROR_SUCCESS) {
                                OwLog::Warn(L"Failed to write aligned folder value: " + std::wstring(valueName), L"ProfSvcManager");
                            }
                        }
                    }
                }

                index++;
                valueNameLen = MAX_SUBKEY_NAME_LEN;
                dataSize = 0;
            }

            RegCloseKey(hShellKey);
        }

        LONG unloadStatus = RegUnLoadKeyW(HKEY_USERS, tempMount);
        if (unloadStatus != ERROR_SUCCESS) {
            OwLog::Warn(L"Failed to unload temp hive: " + std::to_wstring(unloadStatus), L"ProfSvcManager");
        }
        OwLog::Info(L"KnownFolders aligned from " + oldProfilePath + L" to " + newProfilePath,
            L"ProfSvcManager");
        return {};
    }

} // namespace MigrationTool

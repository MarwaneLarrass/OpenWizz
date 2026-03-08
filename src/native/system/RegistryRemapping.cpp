// ============================================================================
// RegistryRemapping.cpp
// Registry Hive Remapping Implementation
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

#include "../include/RegistryRemapping.hpp"
#include "../include/ErrorHandling.hpp"
#include <sstream>
#include <algorithm>
#include <cctype>
#include <cwctype>
#include <memory>
#include <Shlwapi.h>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shlwapi.lib")

namespace MigrationTool {

    // =========================================================================
    // UserRegistryPaths Implementation
    // =========================================================================

    const std::vector<std::wstring>& UserRegistryPaths::GetPathContainingKeys() {
        static std::vector<std::wstring> keys = {
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Folders",
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\User Shell Folders",
            L"Environment",
            L"Software\\Microsoft\\Office",
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\RecentDocs",
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\TypedPaths",
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\ComDlg32\\OpenSavePidlMRU",
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\ComDlg32\\LastVisitedPidlMRU",
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Applets\\Regedit",
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
            L"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce",
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall"
        };
        return keys;
    }

    const std::vector<std::wstring>& UserRegistryPaths::GetUsernameContainingKeys() {
        static std::vector<std::wstring> keys = {
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer",
            L"Software\\Microsoft\\Office",
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Windows Messaging Subsystem",
            L"Identities"
        };
        return keys;
    }

    const std::set<std::wstring>& UserRegistryPaths::GetExcludedKeys() {
        static std::set<std::wstring> keys = {
            L"Software\\Classes",  // Large, usually doesn't need remapping
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts",
            L"Software\\Microsoft\\Internet Explorer\\TypedURLs"  // URLs not paths
        };
        return keys;
    }

    const std::vector<std::wstring>& UserRegistryPaths::GetEnvironmentKeys() {
        static std::vector<std::wstring> keys = {
            L"Environment"
        };
        return keys;
    }

    // =========================================================================
    // RegistryHiveLoader Implementation
    // =========================================================================

    RegistryHiveLoader::RegistryHiveLoader() = default;

    RegistryHiveLoader::~RegistryHiveLoader() {
        Unload();
    }

    RegistryHiveLoader::RegistryHiveLoader(RegistryHiveLoader&& other) noexcept
        : m_baseKey(other.m_baseKey)
        , m_hKey(other.m_hKey)
        , m_keyName(std::move(other.m_keyName))
        , m_error(std::move(other.m_error))
        , m_loaded(other.m_loaded) {
        other.m_loaded = false;
        other.m_hKey = nullptr;
    }

    RegistryHiveLoader& RegistryHiveLoader::operator=(RegistryHiveLoader&& other) noexcept {
        if (this != &other) {
            Unload();
            m_baseKey = other.m_baseKey;
            m_hKey = other.m_hKey;
            m_keyName = std::move(other.m_keyName);
            m_error = std::move(other.m_error);
            m_loaded = other.m_loaded;
            other.m_loaded = false;
            other.m_hKey = nullptr;
        }
        return *this;
    }

    bool RegistryHiveLoader::EnableBackupPrivilege() const {
        HANDLE hToken = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), 
            TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
            return false;
        }

        // RAII guard for token handle (SonarQube: S2095)
        struct TokenGuard {
            HANDLE h;
            ~TokenGuard() { if (h) CloseHandle(h); }
        } guard{ hToken };

        TOKEN_PRIVILEGES tp;
        bool allOk = true;

        // Enable SE_BACKUP_NAME
        if (LookupPrivilegeValueW(nullptr, SE_BACKUP_NAME, &tp.Privileges[0].Luid)) {
            tp.PrivilegeCount = 1;
            tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
            if (!AdjustTokenPrivileges(hToken, FALSE, &tp, 0, nullptr, nullptr)
                || GetLastError() == ERROR_NOT_ALL_ASSIGNED) {
                allOk = false;
            }
        }

        // Enable SE_RESTORE_NAME
        if (LookupPrivilegeValueW(nullptr, SE_RESTORE_NAME, &tp.Privileges[0].Luid)) {
            tp.PrivilegeCount = 1;
            tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
            if (!AdjustTokenPrivileges(hToken, FALSE, &tp, 0, nullptr, nullptr)
                || GetLastError() == ERROR_NOT_ALL_ASSIGNED) {
                allOk = false;
            }
        }

        return allOk;
    }

    std::wstring RegistryHiveLoader::GenerateUniqueName() {
        return std::format(L"OpenWizzHive_{}_{}", GetCurrentProcessId(), GetTickCount64());
    }

    bool RegistryHiveLoader::Load(const std::wstring& hivePath, HKEY baseKey) {
        if (m_loaded) {
            Unload();
        }

        EnableBackupPrivilege();

        m_baseKey = baseKey;
        m_keyName = GenerateUniqueName();

        LONG result = RegLoadKeyW(m_baseKey, m_keyName.c_str(), hivePath.c_str());
        if (result != ERROR_SUCCESS) {
            m_error = std::format(L"Failed to load hive: {}", result);
            return false;
        }

        result = RegOpenKeyExW(m_baseKey, m_keyName.c_str(), 0, KEY_ALL_ACCESS, &m_hKey);
        if (result != ERROR_SUCCESS) {
            RegUnLoadKeyW(m_baseKey, m_keyName.c_str());
            m_error = std::format(L"Failed to open loaded hive: {}", result);
            return false;
        }

        m_loaded = true;
        return true;
    }

    bool RegistryHiveLoader::Unload() {
        if (!m_loaded) return true;

        if (m_hKey) {
            RegCloseKey(m_hKey);
            m_hKey = nullptr;
        }

        LONG result = RegUnLoadKeyW(m_baseKey, m_keyName.c_str());
        m_loaded = false;
        
        return result == ERROR_SUCCESS;
    }

    // =========================================================================
    // RegistryRemapper Implementation
    // =========================================================================

    RegistryRemapper::RegistryRemapper() = default;
    RegistryRemapper::~RegistryRemapper() = default;

    bool RegistryRemapper::Initialize(const RegistryRemapOptions& options) {
        m_options = options;
        m_cancelled = false;
        m_initialized = true;
        return true;
    }

    bool RegistryRemapper::EnablePrivileges() {
        HANDLE hToken = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), 
            TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
            return false;
        }

        // RAII guard for token handle (SonarQube: S2095)
        struct TokenGuard {
            HANDLE h;
            ~TokenGuard() { if (h) CloseHandle(h); }
        } guard{ hToken };

        TOKEN_PRIVILEGES tp;
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

        bool result = true;
        if (LookupPrivilegeValueW(nullptr, SE_BACKUP_NAME, &tp.Privileges[0].Luid) &&
            (!AdjustTokenPrivileges(hToken, FALSE, &tp, 0, nullptr, nullptr)
             || GetLastError() == ERROR_NOT_ALL_ASSIGNED)) {
            result = false;
        }

        if (LookupPrivilegeValueW(nullptr, SE_RESTORE_NAME, &tp.Privileges[0].Luid) &&
            (!AdjustTokenPrivileges(hToken, FALSE, &tp, 0, nullptr, nullptr)
             || GetLastError() == ERROR_NOT_ALL_ASSIGNED)) {
            result = false;
        }

        return result;
    }

    bool RegistryRemapper::BackupHive(const std::wstring& hivePath) const {
        std::wstring backupPath = hivePath + L".owbackup";
        return CopyFileW(hivePath.c_str(), backupPath.c_str(), FALSE) != FALSE;
    }

    RegistryRemapResult RegistryRemapper::RemapHive(
        const std::wstring& hivePath,
        const RegistryRemapProgress& progress) {
        
        m_lastResult = RegistryRemapResult();
        m_previewMode = false;

        if (!m_initialized) {
            m_lastResult.errorMessage = L"Remapper not initialized";
            return m_lastResult;
        }

        EnablePrivileges();

        // Backup if requested
        if (m_options.backupOriginal) {
            if (!BackupHive(hivePath)) {
                m_lastResult.errorMessage = L"Failed to backup hive";
                return m_lastResult;
            }
        }

        // Load the hive
        RegistryHiveLoader loader;
        if (!loader.Load(hivePath)) {
            m_lastResult.errorMessage = std::format(L"Failed to load hive: {}", loader.GetError());
            return m_lastResult;
        }

        // Process the hive
        ProcessKeyRecursive(loader.GetKey(), L"", m_lastResult, progress);

        // Unload (saves changes)
        if (!loader.Unload()) {
            m_lastResult.errors.push_back(L"Warning: Hive unload may have failed");
        }

        m_lastResult.success = !m_cancelled && m_lastResult.errorCount == 0;
        return m_lastResult;
    }

    RegistryRemapResult RegistryRemapper::RemapKey(
        HKEY hKey,
        const RegistryRemapProgress& progress) {
        
        m_lastResult = RegistryRemapResult();
        m_previewMode = false;

        if (!m_initialized) {
            m_lastResult.errorMessage = L"Remapper not initialized";
            return m_lastResult;
        }

        ProcessKeyRecursive(hKey, L"", m_lastResult, progress);

        m_lastResult.success = !m_cancelled && m_lastResult.errorCount == 0;
        return m_lastResult;
    }

    RegistryRemapResult RegistryRemapper::PreviewChanges(
        const std::wstring& hivePath,
        const RegistryRemapProgress& progress) {
        
        m_lastResult = RegistryRemapResult();
        m_previewMode = true;

        if (!m_initialized) {
            m_lastResult.errorMessage = L"Remapper not initialized";
            return m_lastResult;
        }

        // Load the hive read-only
        RegistryHiveLoader loader;
        if (!loader.Load(hivePath)) {
            m_lastResult.errorMessage = std::format(L"Failed to load hive: {}", loader.GetError());
            return m_lastResult;
        }

        // Process without writing
        ProcessKeyRecursive(loader.GetKey(), L"", m_lastResult, progress);

        loader.Unload();

        m_lastResult.success = true;
        return m_lastResult;
    }

    void RegistryRemapper::ProcessKeyRecursive(
        HKEY hKey,
        const std::wstring& keyPath,
        RegistryRemapResult& result,
        const RegistryRemapProgress& progress) {
        
        if (m_cancelled) return;

        // Check if key is excluded
        for (const auto& excluded : m_options.excludeKeys) {
            if (keyPath.find(excluded) == 0) {
                return;
            }
        }

        result.keysProcessed++;

        // Report progress
        if (progress) {
            uint64_t total = result.keysProcessed + 1000;
            auto percent = static_cast<int>((result.keysProcessed * 100) / total);
            progress(percent, result.keysProcessed, keyPath);
        }

        // Enumerate and process values
        DWORD valueIndex = 0;
        // Use heap allocation to avoid C6262 warning (33KB+ stack)
        constexpr DWORD VALUE_NAME_SIZE = 16384;
        auto valueName = std::make_unique<wchar_t[]>(VALUE_NAME_SIZE);
        DWORD valueNameSize;
        DWORD valueType;
        std::vector<BYTE> valueData;
        DWORD valueDataSize;

        while (!m_cancelled) {
            valueNameSize = VALUE_NAME_SIZE;
            valueDataSize = 0;

            // First call to get size
            LONG enumResult = RegEnumValueW(hKey, valueIndex, valueName.get(), &valueNameSize,
                nullptr, &valueType, nullptr, &valueDataSize);

            if (enumResult == ERROR_NO_MORE_ITEMS) break;
            if (enumResult != ERROR_SUCCESS) {
                valueIndex++;
                continue;
            }

            // Get the value data
            valueData.resize(valueDataSize);
            valueNameSize = VALUE_NAME_SIZE;

            enumResult = RegEnumValueW(hKey, valueIndex, valueName.get(), &valueNameSize,
                nullptr, &valueType, valueData.data(), &valueDataSize);

            if (enumResult == ERROR_SUCCESS) {
                result.valuesProcessed++;

                std::vector<BYTE> newData;
                if (ProcessValue(hKey, valueName.get(), valueType, valueData, newData)) {
                    result.valuesModified++;
                    result.modifiedPaths.emplace_back(keyPath + L"\\" + valueName.get());

                    // Write the new value if not in preview mode
                    if (!m_previewMode && !newData.empty()) {
                        LONG setResult = RegSetValueExW(hKey, valueName.get(), 0, valueType,
                            newData.data(), static_cast<DWORD>(newData.size()));
                        
                        if (setResult != ERROR_SUCCESS) {
                            result.errorCount++;
                            result.errors.emplace_back(
                                std::format(L"{}\\{} - Failed to write",
                                    keyPath, valueName.get()));
                        }
                    }
                }
            }

            valueIndex++;
        }

        // Enumerate and recurse into subkeys
        DWORD subKeyIndex = 0;
        static constexpr DWORD MAX_SUBKEY_NAME = 256;
        std::wstring subKeyName(MAX_SUBKEY_NAME, L'\0');
        DWORD subKeyNameSize;

        while (!m_cancelled) {
            subKeyNameSize = MAX_SUBKEY_NAME;

            LONG enumResult = RegEnumKeyExW(hKey, subKeyIndex, subKeyName.data(), &subKeyNameSize,
                nullptr, nullptr, nullptr, nullptr);

            if (enumResult == ERROR_NO_MORE_ITEMS) break;
            if (enumResult != ERROR_SUCCESS) {
                subKeyIndex++;
                continue;
            }
            subKeyName.resize(subKeyNameSize);

            // Open subkey
            HKEY hSubKey = nullptr;
            DWORD access = m_previewMode ? KEY_READ : KEY_ALL_ACCESS;

            if (RegOpenKeyExW(hKey, subKeyName.c_str(), 0, access, &hSubKey) == ERROR_SUCCESS) {
                std::wstring subKeyPath = keyPath.empty() ?
                    subKeyName : keyPath + L"\\" + subKeyName;

                ProcessKeyRecursive(hSubKey, subKeyPath, result, progress);

                RegCloseKey(hSubKey);
            }

            subKeyIndex++;
            subKeyName.resize(MAX_SUBKEY_NAME);
        }
    }

    bool RegistryRemapper::ProcessValue(
        [[maybe_unused]] HKEY hKey,
        [[maybe_unused]] const std::wstring& valueName,
        DWORD valueType,
        const std::vector<BYTE>& data,
        std::vector<BYTE>& newData) {
        
        // Only process string types
        if (valueType != REG_SZ && valueType != REG_EXPAND_SZ && 
            valueType != REG_MULTI_SZ) {
            return false;
        }

        if (data.empty()) return false;

        std::wstring originalString;
        std::wstring remappedString;

        if (valueType == REG_MULTI_SZ) {
            // Handle multi-string
            const wchar_t* ptr = reinterpret_cast<const wchar_t*>(data.data()); // NOSONAR S3630 - byte buffer to wchar_t for registry value
            const wchar_t* end = ptr + (data.size() / sizeof(wchar_t));
            bool modified = false;

            std::wstring multiResult;
            while (ptr < end && *ptr != L'\0') {
                std::wstring str(ptr);
                std::wstring remapped = RemapString(str);
                
                if (remapped != str) {
                    modified = true;
                }
                
                multiResult += remapped;
                multiResult += L'\0';
                ptr += str.length() + 1;
            }
            multiResult += L'\0';  // Double null terminator

            if (modified) {
                newData.resize((multiResult.length() + 1) * sizeof(wchar_t));
                memcpy(newData.data(), multiResult.c_str(), newData.size());
                return true;
            }
        } else {
            // REG_SZ or REG_EXPAND_SZ
            originalString = std::wstring(
                reinterpret_cast<const wchar_t*>(data.data()), // NOSONAR S3630
                data.size() / sizeof(wchar_t));
            
            // Remove null terminator for processing
            while (!originalString.empty() && originalString.back() == L'\0') {
                originalString.pop_back();
            }

            remappedString = RemapString(originalString);

            if (remappedString != originalString) {
                remappedString += L'\0';  // Add null terminator
                newData.resize(remappedString.length() * sizeof(wchar_t));
                memcpy(newData.data(), remappedString.c_str(), newData.size());
                return true;
            }
        }

        return false;
    }

    std::wstring RegistryRemapper::RemapString(const std::wstring& input) const {
        std::wstring result = input;

        // Remap paths first
        if (m_options.remapPaths) {
            result = RemapPath(result);
        }

        // Then remap usernames
        if (m_options.remapUsernames) {
            result = RemapUsername(result);
        }

        // Remap SIDs
        if (m_options.remapSids) {
            for (const auto& mapping : m_options.usernameMappings) {
                if (!mapping.oldSid.empty() && !mapping.newSid.empty()) {
                    size_t pos = 0;
                    while ((pos = result.find(mapping.oldSid, pos)) != std::wstring::npos) {
                        result.replace(pos, mapping.oldSid.length(), mapping.newSid);
                        pos += mapping.newSid.length();
                    }
                }
            }
        }

        return result;
    }

    std::wstring RegistryRemapper::RemapPath(const std::wstring& path) const {
        std::wstring result = path;

        for (const auto& mapping : m_options.pathMappings) {
            size_t pos = 0;
            
            if (mapping.caseInsensitive) {
                // Case-insensitive replacement
                std::wstring lowerResult = result;
                std::wstring lowerOld = mapping.oldPath;
                std::transform(lowerResult.begin(), lowerResult.end(), 
                    lowerResult.begin(), ::towlower);
                std::transform(lowerOld.begin(), lowerOld.end(), 
                    lowerOld.begin(), ::towlower);

                while ((pos = lowerResult.find(lowerOld, pos)) != std::wstring::npos) {
                    result.replace(pos, mapping.oldPath.length(), mapping.newPath);
                    lowerResult.replace(pos, lowerOld.length(), 
                        std::wstring(mapping.newPath.length(), L'x'));
                    pos += mapping.newPath.length();
                }
            } else {
                while ((pos = result.find(mapping.oldPath, pos)) != std::wstring::npos) {
                    result.replace(pos, mapping.oldPath.length(), mapping.newPath);
                    pos += mapping.newPath.length();
                }
            }
        }

        return result;
    }

    std::wstring RegistryRemapper::RemapUsername(const std::wstring& text) const {
        std::wstring result = text;

        for (const auto& mapping : m_options.usernameMappings) {
            // Replace DOMAIN\username format
            if (!mapping.oldDomain.empty()) {
                std::wstring oldFull = mapping.oldDomain + L"\\" + mapping.oldUsername;
                std::wstring newFull = mapping.newDomain.empty() ? 
                    mapping.newUsername : 
                    mapping.newDomain + L"\\" + mapping.newUsername;

                size_t pos = 0;
                while ((pos = result.find(oldFull, pos)) != std::wstring::npos) {
                    result.replace(pos, oldFull.length(), newFull);
                    pos += newFull.length();
                }
            }

            // Replace just username
            size_t pos = 0;
            while ((pos = result.find(mapping.oldUsername, pos)) != std::wstring::npos) {
                // Check if it's a standalone username (not part of a larger word)
                bool isStart = (pos == 0 || !std::iswalnum(static_cast<wint_t>(result[pos - 1])));
                bool isEnd = (pos + mapping.oldUsername.length() >= result.length() ||
                    !std::iswalnum(static_cast<wint_t>(result[pos + mapping.oldUsername.length()])));

                if (isStart && isEnd) {
                    result.replace(pos, mapping.oldUsername.length(), mapping.newUsername);
                    pos += mapping.newUsername.length();
                } else {
                    pos++;
                }
            }
        }

        return result;
    }

    bool RegistryRemapper::ContainsMappableContent(const std::wstring& text) const {
        // Check for paths
        for (const auto& mapping : m_options.pathMappings) {
            if (text.contains(mapping.oldPath)) {
                return true;
            }
        }

        // Check for usernames
        for (const auto& mapping : m_options.usernameMappings) {
            if (text.contains(mapping.oldUsername)) {
                return true;
            }
        }

        return false;
    }

    // =========================================================================
    // RegistryValueAnalyzer Implementation
    // =========================================================================

    RegistryValueAnalyzer::AnalysisResult RegistryValueAnalyzer::AnalyzeString(
        const std::wstring& value,
        const std::wstring& oldUsername,
        const std::wstring& oldPath) {
        
        AnalysisResult result;

        // Check for paths
        if (!oldPath.empty() && value.contains(oldPath)) {
            result.containsPath = true;
            result.foundPaths.emplace_back(oldPath);
        }

        // Check for username
        if (!oldUsername.empty() && value.contains(oldUsername)) {
            result.containsUsername = true;
            result.foundUsernames.emplace_back(oldUsername);
        }

        // Check for SID pattern (S-1-5-21-...)
        if (value.contains(L"S-1-5-21-")) {
            result.containsSid = true;
            // Extract SID
            size_t pos = value.find(L"S-1-5-21-");
            if (pos != std::wstring::npos) {
                size_t endPos = pos;
                while (endPos < value.length() && 
                    (std::iswdigit(static_cast<wint_t>(value[endPos])) || 
                     value[endPos] == L'-' || 
                     value[endPos] == L'S')) {
                    endPos++;
                }
                result.foundSids.emplace_back(value.substr(pos, endPos - pos));
            }
        }

        return result;
    }

    std::vector<std::wstring> RegistryValueAnalyzer::ExtractPaths(const std::wstring& text) {
        std::vector<std::wstring> paths;

        // Simple path extraction (looks for drive letters)
        size_t pos = 0;
        while (pos < text.length()) {
            // Look for drive letter pattern
            if (pos + 2 < text.length() && 
                std::iswalpha(static_cast<wint_t>(text[pos])) && 
                text[pos + 1] == L':' && 
                (text[pos + 2] == L'\\' || text[pos + 2] == L'/')) {
                
                // Extract path
                size_t start = pos;
                size_t end = pos + 3;
                
                while (end < text.length() && 
                    text[end] != L'"' && 
                    text[end] != L';' && 
                    text[end] != L'\0' &&
                    text[end] != L'\n' &&
                    text[end] != L'\r') {
                    end++;
                }

                paths.push_back(text.substr(start, end - start));
                pos = end;
            } else {
                pos++;
            }
        }

        return paths;
    }

    bool RegistryValueAnalyzer::IsProfilePath(const std::wstring& path) {
        std::wstring lowerPath = path;
        std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);

        return lowerPath.contains(L"\\users\\") ||
               lowerPath.contains(L"\\documents and settings\\");
    }

    // =========================================================================
    // ProfileRegistryMigration Implementation
    // =========================================================================

    RegistryRemapResult ProfileRegistryMigration::MigrateRegistry(
        const MigrationOptions& options,
        const RegistryRemapProgress& progress) {
        
        RegistryRemapOptions remapOptions;
        remapOptions.pathMappings = CreatePathMappings(options);
        remapOptions.usernameMappings = CreateUsernameMappings(options);
        remapOptions.backupOriginal = options.backupOriginal;
        remapOptions.excludeKeys = UserRegistryPaths::GetExcludedKeys();

        RegistryRemapper remapper;
        if (!remapper.Initialize(remapOptions)) {
            RegistryRemapResult result;
            result.errorMessage = L"Failed to initialize remapper";
            return result;
        }

        std::wstring ntuserPath = options.sourceProfilePath + L"\\NTUSER.DAT";
        return remapper.RemapHive(ntuserPath, progress);
    }

    std::vector<PathMapping> ProfileRegistryMigration::CreatePathMappings(
        const MigrationOptions& options) {
        
        std::vector<PathMapping> mappings;

        // Main profile path
        if (!options.sourceProfilePath.empty() && !options.targetProfilePath.empty()) {
            PathMapping pm;
            pm.oldPath = options.sourceProfilePath;
            pm.newPath = options.targetProfilePath;
            pm.caseInsensitive = true;
            mappings.push_back(pm);
        }

        // Also handle short paths (8.3 format)
        // And common variations

        return mappings;
    }

    std::vector<UsernameMapping> ProfileRegistryMigration::CreateUsernameMappings(
        const MigrationOptions& options) {
        
        std::vector<UsernameMapping> mappings;

        UsernameMapping um;
        um.oldUsername = options.sourceUsername;
        um.newUsername = options.targetUsername;
        um.oldDomain = options.sourceDomain;
        um.newDomain = options.targetDomain;
        um.oldSid = options.sourceSid;
        um.newSid = options.targetSid;
        mappings.push_back(um);

        return mappings;
    }

} // namespace MigrationTool

// ============================================================================
// RegistryEngine.cpp - Engine implementation
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================
#include "../header/RegistryEngine.hpp"
#include "../header/Privileges.hpp"
#include <iostream>
#include <filesystem>
#include <vector>
#include <algorithm>
#include <memory>
#include <cctype>
#include <strsafe.h>
#include <cwctype>

namespace fs = std::filesystem;

namespace MigrationTool {

// ==========================================
// MOCK LOGGING
// ==========================================
void RegistryEngine::LogInfo(const std::wstring& msg) {
    std::wcout << L"[INFO] [Registry] " << msg << std::endl;
}
void RegistryEngine::LogVerbose(const std::wstring& msg) {
    // std::wcout << L"[VERB] " << msg << std::endl;
}
void RegistryEngine::LogError(const std::wstring& msg) {
    std::wcerr << L"[ERROR] [Registry] " << msg << std::endl;
}

// RAII pour HKEY
class ScopedRegKey {
public:
    explicit ScopedRegKey(HKEY hKey = nullptr) : m_hKey(hKey) {}

    ~ScopedRegKey() {
        if (m_hKey && m_hKey != HKEY_LOCAL_MACHINE && m_hKey != HKEY_CURRENT_USER) {
            RegCloseKey(m_hKey);
        }
    }

    ScopedRegKey(const ScopedRegKey&) = delete;
    ScopedRegKey& operator=(const ScopedRegKey&) = delete;

    ScopedRegKey(ScopedRegKey&& other) noexcept : m_hKey(other.m_hKey) {
        other.m_hKey = nullptr;
    }

    HKEY get() const { return m_hKey; }
    HKEY* address() { return &m_hKey; }
    operator HKEY() const { return m_hKey; }

    void reset(HKEY hKey = nullptr) {
        if (m_hKey && m_hKey != HKEY_LOCAL_MACHINE && m_hKey != HKEY_CURRENT_USER) {
            RegCloseKey(m_hKey);
        }
        m_hKey = hKey;
    }

private:
    HKEY m_hKey;
};

class ScopedHiveLoader {
public:
    ScopedHiveLoader(const std::wstring& hivePath, const std::wstring& mountPoint)
        : m_mountPoint(mountPoint), m_loaded(false) {
        if (!fs::exists(hivePath)) {
            throw std::runtime_error("Hive file does not exist");
        }

        RegUnLoadKeyW(HKEY_LOCAL_MACHINE, mountPoint.c_str());

        LONG res = RegLoadKeyW(HKEY_LOCAL_MACHINE, mountPoint.c_str(), hivePath.c_str());
        if (res == ERROR_SUCCESS) {
            m_loaded = true;
        } else {
            throw std::runtime_error("RegLoadKey failed");
        }
    }
    
    // Non-copyable, non-movable - hive mount point is a system-wide resource
    ScopedHiveLoader(const ScopedHiveLoader&) = delete;
    ScopedHiveLoader& operator=(const ScopedHiveLoader&) = delete;
    ScopedHiveLoader(ScopedHiveLoader&&) = delete;
    ScopedHiveLoader& operator=(ScopedHiveLoader&&) = delete;

    ~ScopedHiveLoader() {
        if (m_loaded) {
            Sleep(100);
            const int MAX_ATTEMPTS = 5;
            for (int attempt = 0; attempt < MAX_ATTEMPTS; ++attempt) {
                LONG res = RegUnLoadKeyW(HKEY_LOCAL_MACHINE, m_mountPoint.c_str());
                if (res == ERROR_SUCCESS) {
                    return;
                }
                if (attempt < MAX_ATTEMPTS - 1) {
                    Sleep(500);
                }
            }
        }
    }

    bool IsLoaded() const { return m_loaded; }

private:
    std::wstring m_mountPoint;
    bool m_loaded;
};

RegistryEngine::RegistryEngine() : m_dryRun(false) {
    m_tempMountName = L"MIGTOOL_TEMP_FIXUP";
    EnablePrivileges();
}

RegistryEngine::~RegistryEngine() {
}

void RegistryEngine::SetDryRun(bool enabled) {
    m_dryRun = enabled;
}

void RegistryEngine::EnablePrivileges() {
    // D�l�guer au module central OwSecurity afin d'�viter
    // duplication et messages en double.
    if (OwSecurity::EnableCorePrivileges()) {
        LogInfo(L"RegistryEngine: core privileges enabled via OwSecurity.");
    } else {
        LogError(L"RegistryEngine: failed to enable some core privileges via OwSecurity.");
    }
}

std::wstring RegistryEngine::BuildProfilePath(const std::wstring& username) {
    return L"C:\\Users\\" + username;
}

std::wstring RegistryEngine::ToLower(const std::wstring& str) {
    std::wstring result = str;
    std::transform(result.begin(), result.end(), result.begin(),
        [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return result;
}

std::wstring RegistryEngine::ReplaceAll(std::wstring str, const std::wstring& from, const std::wstring& to) {
    if (from.empty()) return str;

    std::wstring strLower = ToLower(str);
    std::wstring fromLower = ToLower(from);

    size_t start_pos = 0;
    while ((start_pos = strLower.find(fromLower, start_pos)) != std::wstring::npos) {
        str.replace(start_pos, from.length(), to);
        strLower.replace(start_pos, from.length(), ToLower(to));
        start_pos += to.length();
    }
    return str;
}

bool RegistryEngine::PerformFixup(const std::wstring& profileDir,
    const std::wstring& oldUsername,
    const std::wstring& newUsername) {

    m_stats = RegistryFixupStats();

    std::wstring hivePath = profileDir + L"\\NTUSER.DAT";

    if (!fs::exists(hivePath)) {
        LogError(L"NTUSER.DAT not found at: " + hivePath);
        return false;
    }

    DWORD attrs = GetFileAttributesW(hivePath.c_str());
    if (attrs & FILE_ATTRIBUTE_READONLY) {
        LogError(L"NTUSER.DAT is read-only. Cannot load hive.");
        return false;
    }

    std::wstring oldPathStr = BuildProfilePath(oldUsername);
    std::wstring newPathStr = BuildProfilePath(newUsername);

    LogInfo(L"Starting Registry Fixup...");
    LogInfo(L"Hive: " + hivePath);
    LogInfo(L"Replace: [" + oldPathStr + L"] -> [" + newPathStr + L"]");
    if (m_dryRun) LogInfo(L"MODE: DRY-RUN (No changes will be written)");

    try {
        ScopedHiveLoader hiveLoader(hivePath, m_tempMountName);

        ScopedRegKey hKeyRoot;
        LONG res = RegOpenKeyExW(HKEY_LOCAL_MACHINE, m_tempMountName.c_str(), 0,
            KEY_READ | KEY_WRITE, hKeyRoot.address());

        if (res != ERROR_SUCCESS) {
            throw std::runtime_error("Could not open mounted hive key");
        }

        FixRegistryPathsRecursive(hKeyRoot.get(), oldPathStr, newPathStr);

    } catch (const std::exception& e) {
        // Convert UTF-8 exception message to wide string using Windows API
        const char* what = e.what();
        int len = MultiByteToWideChar(CP_UTF8, 0, what, -1, nullptr, 0);
        std::wstring ws(len > 0 ? len - 1 : 0, L'\0');
        if (len > 0) {
            MultiByteToWideChar(CP_UTF8, 0, what, -1, ws.data(), len);
        }
        LogError(L"Exception during registry fixup: " + ws);
        return false;
    }

    LogInfo(L"Fixup Complete.");
    LogInfo(L"Keys Scanned: " + std::to_wstring(m_stats.keysVisited));
    LogInfo(L"Values Scanned: " + std::to_wstring(m_stats.valuesScanned));
    LogInfo(L"Values Modified: " + std::to_wstring(m_stats.valuesModified));
    if (m_stats.errors > 0) {
        LogError(L"Errors Encountered: " + std::to_wstring(m_stats.errors));
    }

    return m_stats.errors == 0;
}

void RegistryEngine::FixRegistryPathsRecursive(HKEY hKey, const std::wstring& oldPath, const std::wstring& newPath) {
    m_stats.keysVisited++;

    std::wstring oldPathLower = ToLower(oldPath);

    DWORD index = 0;
    const DWORD MAX_VALUE_NAME = 16383;
    std::vector<WCHAR> valueNameBuffer(MAX_VALUE_NAME);

    while (true) {
        DWORD valueNameSize = MAX_VALUE_NAME;
        DWORD type = 0;

        LONG res = RegEnumValueW(hKey, index, valueNameBuffer.data(), &valueNameSize,
            NULL, &type, NULL, NULL);

        if (res == ERROR_NO_MORE_ITEMS) break;
        if (res != ERROR_SUCCESS) {
            m_stats.errors++;
            index++;
            continue;
        }

        m_stats.valuesScanned++;

        if (type == REG_SZ || type == REG_EXPAND_SZ) {
            std::wstring valueName(valueNameBuffer.data(), valueNameSize);

            DWORD dataSize = 0;
            res = RegQueryValueExW(hKey, valueName.c_str(), NULL, NULL, NULL, &dataSize);

            if (res == ERROR_SUCCESS && dataSize > 0 && dataSize < 1024 * 1024) {
                std::vector<BYTE> buffer(dataSize + sizeof(wchar_t));
                res = RegQueryValueExW(hKey, valueName.c_str(), NULL, &type, buffer.data(), &dataSize);

                if (res == ERROR_SUCCESS) {
                    buffer[dataSize] = 0;
                    buffer[dataSize + 1] = 0;

                    std::wstring currentVal(reinterpret_cast<wchar_t*>(buffer.data()));

                    if (!currentVal.empty() && currentVal.length() * sizeof(wchar_t) <= dataSize) {
                        std::wstring currentValLower = ToLower(currentVal);
                        if (currentValLower.find(oldPathLower) != std::wstring::npos) {
                            std::wstring newVal = ReplaceAll(currentVal, oldPath, newPath);

                            if (newVal != currentVal) {
                                LogVerbose(L"Match found in [" + valueName + L"]");

                                if (!m_dryRun) {
                                    DWORD newSize = static_cast<DWORD>((newVal.length() + 1) * sizeof(wchar_t));
                                    LONG writeRes = RegSetValueExW(hKey, valueName.c_str(), 0, type,
                                        reinterpret_cast<const BYTE*>(newVal.c_str()),
                                        newSize);

                                    if (writeRes != ERROR_SUCCESS) {
                                        m_stats.errors++;
                                    } else {
                                        m_stats.valuesModified++;
                                    }
                                } else {
                                    m_stats.valuesModified++;
                                }
                            }
                        }
                    }
                }
            }
        }
        index++;
    }

    index = 0;
    const DWORD MAX_KEY_LENGTH = 255;
    std::vector<WCHAR> subKeyNameBuffer(MAX_KEY_LENGTH + 1);

    while (true) {
        DWORD subKeyNameSize = MAX_KEY_LENGTH;

        LONG res = RegEnumKeyExW(hKey, index, subKeyNameBuffer.data(), &subKeyNameSize,
            NULL, NULL, NULL, NULL);
        if (res == ERROR_NO_MORE_ITEMS) break;

        if (res == ERROR_SUCCESS) {
            std::wstring subKeyName(subKeyNameBuffer.data(), subKeyNameSize);

            ScopedRegKey hSubKey;
            res = RegOpenKeyExW(hKey, subKeyName.c_str(), 0, KEY_READ | KEY_WRITE,
                hSubKey.address());

            if (res == ERROR_SUCCESS) {
                try {
                    FixRegistryPathsRecursive(hSubKey.get(), oldPath, newPath);
                } catch (const std::exception&) { // variable d'exception non nomm�e pour �viter warning C4101
                    LogVerbose(L"Error in subkey: " + subKeyName);
                    m_stats.errors++;
                }
            }
        }
        index++;
    }
}

} // namespace MigrationTool
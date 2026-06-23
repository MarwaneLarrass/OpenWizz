// ============================================================================
// Copyright (C) 2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY, without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

#include "pch.h"
#include "ProfileManagement.h"
#include <lm.h>
#include <string>
#include <string_view>
#include <array>
#include <filesystem>
#include <vector>
#include <cwctype>
#include <algorithm>
#include <ranges>
#include <wbemidl.h>
#include <comdef.h>

#pragma comment(lib, "netapi32.lib")
#pragma comment(lib, "wbemuuid.lib")

namespace {
    constexpr const wchar_t* PROFILE_LIST_KEY = 
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList";
    constexpr const wchar_t* PROFILE_GUID_KEY =
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileGuid";

    struct ComScope {
        HRESULT initHr = E_FAIL;
        bool shouldUninitialize = false;

        ComScope() {
            initHr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            shouldUninitialize = SUCCEEDED(initHr);
        }

        ~ComScope() {
            if (shouldUninitialize) {
                CoUninitialize();
            }
        }

        ComScope(const ComScope&) = delete;
        ComScope& operator=(const ComScope&) = delete;
        ComScope(ComScope&&) = delete;
        ComScope& operator=(ComScope&&) = delete;

        bool IsUsable() const {
            return SUCCEEDED(initHr) || initHr == RPC_E_CHANGED_MODE;
        }
    };

    template <typename T>
    class ScopedComPtr {
    public:
        ScopedComPtr() = default;
        ~ScopedComPtr() {
            if (ptr_ != nullptr) {
                ptr_->Release();
                ptr_ = nullptr;
            }
        }

        ScopedComPtr(const ScopedComPtr&) = delete;
        ScopedComPtr& operator=(const ScopedComPtr&) = delete;

        T* get() const { return ptr_; }
        T** put() { return &ptr_; }
        T* operator->() const { return ptr_; }
        void Attach(T* ptr) { ptr_ = ptr; }

    private:
        T* ptr_ = nullptr;
    };

    bool TryDeleteProfileViaWmi(
        const wchar_t* sid,
        int32_t& errorCode,
        std::wstring& errorMessage)
    {
        errorCode = 0;
        errorMessage.clear();

        auto fail = [&](HRESULT hr, const wchar_t* message) {
            errorCode = static_cast<int32_t>(hr);
            errorMessage = message;
            return false;
        };

        if (sid == nullptr || *sid == L'\0') {
            errorCode = ERROR_INVALID_PARAMETER;
            errorMessage = L"Missing SID for WMI profile deletion";
            return false;
        }

        if (ComScope com; !com.IsUsable()) {
            return fail(com.initHr, L"CoInitializeEx failed");
        }

        if (const HRESULT initSecurityHr = CoInitializeSecurity(
            nullptr,
            -1,
            nullptr,
            nullptr,
            RPC_C_AUTHN_LEVEL_DEFAULT,
            RPC_C_IMP_LEVEL_IMPERSONATE,
            nullptr,
            EOAC_NONE,
            nullptr); FAILED(initSecurityHr) && initSecurityHr != RPC_E_TOO_LATE) {
            return fail(initSecurityHr, L"CoInitializeSecurity failed");
        }

        ScopedComPtr<IWbemLocator> locator;
        ScopedComPtr<IWbemServices> services;
        ScopedComPtr<IEnumWbemClassObject> enumerator;
        ScopedComPtr<IWbemClassObject> profileObject;
        ScopedComPtr<IWbemClassObject> outParams;

        IWbemLocator* rawLocator = nullptr;
        auto hr = CoCreateInstance(
            CLSID_WbemLocator,
            nullptr,
            CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&rawLocator));
        if (FAILED(hr)) {
            return fail(hr, L"CoCreateInstance(IWbemLocator) failed");
        }
        locator.Attach(rawLocator);

        hr = locator->ConnectServer(
            _bstr_t(L"ROOT\\CIMV2"),
            nullptr,
            nullptr,
            nullptr,
            0,
            nullptr,
            nullptr,
            services.put());
        if (FAILED(hr)) {
            return fail(hr, L"WMI ConnectServer(ROOT\\CIMV2) failed");
        }

        hr = CoSetProxyBlanket(
            services.get(),
            RPC_C_AUTHN_WINNT,
            RPC_C_AUTHZ_NONE,
            nullptr,
            RPC_C_AUTHN_LEVEL_CALL,
            RPC_C_IMP_LEVEL_IMPERSONATE,
            nullptr,
            EOAC_NONE);
        if (FAILED(hr)) {
            return fail(hr, L"CoSetProxyBlanket failed");
        }

        std::wstring query = L"SELECT * FROM Win32_UserProfile WHERE SID='" + std::wstring(sid) + L"'";
        hr = services->ExecQuery(
            _bstr_t(L"WQL"),
            _bstr_t(query.c_str()),
            WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
            nullptr,
            enumerator.put());
        if (FAILED(hr)) {
            return fail(hr, L"WMI query for Win32_UserProfile failed");
        }

        ULONG returned = 0;
        hr = enumerator->Next(5000, 1, profileObject.put(), &returned);
        if (FAILED(hr) || returned == 0 || profileObject.get() == nullptr) {
            errorCode = ERROR_NOT_FOUND;
            errorMessage = L"No Win32_UserProfile instance found for SID";
            return false;
        }

        VARIANT profilePath;
        VariantInit(&profilePath);

        hr = profileObject->Get(L"__PATH", 0, &profilePath, nullptr, nullptr);
        if (FAILED(hr) || profilePath.vt != VT_BSTR || profilePath.bstrVal == nullptr) {
            VariantClear(&profilePath);
            return fail(FAILED(hr) ? hr : E_FAIL, L"Failed to get __PATH for Win32_UserProfile instance");
        }

        hr = services->ExecMethod(
            profilePath.bstrVal,
            _bstr_t(L"Delete"),
            0,
            nullptr,
            nullptr,
            outParams.put(),
            nullptr);
        VariantClear(&profilePath);

        if (FAILED(hr)) {
            return fail(hr, L"Win32_UserProfile.Delete() invocation failed");
        }

        VARIANT returnValue;
        VariantInit(&returnValue);
        hr = outParams->Get(L"ReturnValue", 0, &returnValue, nullptr, nullptr);
        if (FAILED(hr)) {
            VariantClear(&returnValue);
            return fail(hr, L"Failed to read Win32_UserProfile.Delete() ReturnValue");
        }

        LONG wmiReturn = -1;
        if (returnValue.vt == VT_I4 || returnValue.vt == VT_INT) {
            wmiReturn = returnValue.lVal;
        }
        else if (returnValue.vt == VT_UI4 || returnValue.vt == VT_UINT) {
            wmiReturn = static_cast<LONG>(returnValue.ulVal);
        }
        VariantClear(&returnValue);

        if (wmiReturn != 0) {
            errorCode = static_cast<int32_t>(wmiReturn);
            errorMessage = L"Win32_UserProfile.Delete() returned non-zero status";
            return false;
        }

        return true;
    }

    int32_t DeleteRegistryEntryBySid(
        const wchar_t* keyPath,
        const wchar_t* sid,
        int32_t* errorCode,
        wchar_t* errorMessage,
        size_t errorMessageCount)
    {
        HKEY hKey = nullptr;
        LSTATUS status = RegOpenKeyExW(
            HKEY_LOCAL_MACHINE,
            keyPath,
            0,
            KEY_ALL_ACCESS | KEY_WOW64_64KEY,
            &hKey);

        if (status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND) {
            return 1;
        }

        if (status != ERROR_SUCCESS) {
            if (errorCode) *errorCode = static_cast<int32_t>(status);
            if (errorMessage && errorMessageCount > 0) {
                swprintf_s(errorMessage, errorMessageCount, L"Failed to open registry key: %ls", keyPath);
            }
            return 0;
        }

        status = RegDeleteTreeW(hKey, sid);
        RegCloseKey(hKey);

        if (status != ERROR_SUCCESS && status != ERROR_FILE_NOT_FOUND && status != ERROR_PATH_NOT_FOUND) {
            if (errorCode) *errorCode = static_cast<int32_t>(status);
            if (errorMessage && errorMessageCount > 0) {
                swprintf_s(errorMessage, errorMessageCount, L"Failed to delete registry entry in key: %ls", keyPath);
            }
            return 0;
        }

        return 1;
    }

    bool IsGeneratedSuffix(const std::wstring& suffix)
    {
        if (suffix.length() < 3 || suffix.length() > 8) {
            return false;
        }

        bool hasUpper = false;
        for (wchar_t ch : suffix) {
            if (!iswalnum(ch)) {
                return false;
            }
            if (iswupper(ch)) {
                hasUpper = true;
            }
        }

        // Windows-generated profile suffixes are typically uppercase alnum or numeric.
        return hasUpper || std::all_of(suffix.begin(), suffix.end(), iswdigit);
    }

    std::wstring TrimGeneratedSuffix(const std::wstring& value)
    {
        const size_t dotPos = value.rfind(L'.');
        if (dotPos == std::wstring::npos || dotPos == 0 || dotPos + 1 >= value.length()) {
            return value;
        }

        const std::wstring suffix = value.substr(dotPos + 1);
        return IsGeneratedSuffix(suffix) ? value.substr(0, dotPos) : value;
    }

    void AddUniqueBaseName(std::vector<std::wstring>& names, const std::wstring& candidate)
    {
        if (candidate.empty()) {
            return;
        }

        for (const auto& existing : names) {
            if (_wcsicmp(existing.c_str(), candidate.c_str()) == 0) {
                return;
            }
        }

        names.push_back(candidate);
    }

    std::wstring GetProfilesParentDirectory(const wchar_t* registeredProfilePath)
    {
        std::wstring parentDir;
        if (registeredProfilePath && *registeredProfilePath) {
            std::filesystem::path p(registeredProfilePath);
            parentDir = p.parent_path().wstring();
        }

        if (!parentDir.empty()) {
            return parentDir;
        }

        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
            PROFILE_LIST_KEY,
            0, KEY_READ, &hKey) == ERROR_SUCCESS) {

            DWORD regSize = 0;
            LONG readResult = RegGetValueW(
                hKey,
                nullptr,
                L"ProfilesDirectory",
                RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ,
                nullptr,
                nullptr,
                &regSize);

            if (readResult == ERROR_SUCCESS && regSize >= sizeof(wchar_t)) {
                std::wstring regPath(regSize / sizeof(wchar_t), L'\0');
                readResult = RegGetValueW(
                    hKey,
                    nullptr,
                    L"ProfilesDirectory",
                    RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ,
                    nullptr,
                    regPath.data(),
                    &regSize);

                if (readResult == ERROR_SUCCESS && regSize >= sizeof(wchar_t)) {
                    regPath.resize((regSize / sizeof(wchar_t)) - 1);
                    if (!regPath.empty()) {
                        const DWORD required = ExpandEnvironmentStringsW(regPath.c_str(), nullptr, 0);
                        if (required > 0) {
                            std::wstring expanded(required, L'\0');
                            const DWORD expandedLen = ExpandEnvironmentStringsW(
                                regPath.c_str(),
                                expanded.data(),
                                static_cast<DWORD>(expanded.size()));

                            if (expandedLen > 0 && expandedLen <= expanded.size()) {
                                expanded.resize(expandedLen - 1);
                                parentDir = expanded;
                            }
                            else {
                                parentDir = regPath;
                            }
                        }
                        else {
                            parentDir = regPath;
                        }
                    }
                }
            }

            RegCloseKey(hKey);
        }

        if (parentDir.empty()) {
            parentDir = L"C:\\Users";
        }

        return parentDir;
    }

    bool IsMatchingSuffixedFolder(const std::wstring& baseName, const std::wstring& folderName)
    {
        return folderName.length() > baseName.length() &&
               _wcsnicmp(folderName.c_str(), baseName.c_str(), baseName.length()) == 0 &&
               folderName[baseName.length()] == L'.';
    }

    void DeleteSuffixedFolderIfNeeded(
        const std::wstring& parentDir,
        const std::wstring& baseName,
        const WIN32_FIND_DATAW& fd,
        int32_t& totalProcessed,
        int32_t& totalFailed)
    {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            return;
        }

        const std::wstring folderName = fd.cFileName;
        if (!IsMatchingSuffixedFolder(baseName, folderName)) {
            return;
        }

        const std::wstring fullPath = parentDir + L"\\" + folderName;

        DeleteDirectoryOptions delOpts = {
            .HandleJunctionPoints = 1,
            .SkipInUseFiles = 1,
            .MarkForRebootDelete = 1,
            .RemoveReadOnly = 1
        };

        NativeProfileResult delResult = {};
        ProfileMgmt_DeleteDirectoryRecursive(fullPath.c_str(), &delOpts, &delResult);

        totalProcessed += delResult.ItemsProcessed;
        totalFailed += delResult.ItemsFailed;
        if (!delResult.Success) {
            totalFailed++;
        }
    }

    void DeleteSuffixedProfileFolders(
        const wchar_t* username,
        const wchar_t* registeredProfilePath,
        int32_t& totalProcessed,
        int32_t& totalFailed)
    {
        if (!username || !*username) return;

        std::wstring parentDir = GetProfilesParentDirectory(registeredProfilePath);

        // Build base names for suffixed-folder scan.
        std::vector<std::wstring> baseNames;
        const std::wstring usernameValue = username;
        AddUniqueBaseName(baseNames, usernameValue);
        AddUniqueBaseName(baseNames, TrimGeneratedSuffix(usernameValue));

        if (registeredProfilePath && *registeredProfilePath) {
            const std::wstring profileFolderName = std::filesystem::path(registeredProfilePath).filename().wstring();
            AddUniqueBaseName(baseNames, profileFolderName);
            AddUniqueBaseName(baseNames, TrimGeneratedSuffix(profileFolderName));
        }

        for (const auto& baseName : baseNames) {
            std::wstring searchPattern = parentDir + L"\\" + baseName + L".*";

            WIN32_FIND_DATAW fd = {};
            HANDLE hFind = FindFirstFileW(searchPattern.c_str(), &fd);
            if (hFind == INVALID_HANDLE_VALUE) {
                continue;
            }

            do {
                DeleteSuffixedFolderIfNeeded(parentDir, baseName, fd, totalProcessed, totalFailed);
            } while (FindNextFileW(hFind, &fd));

            FindClose(hFind);
        }
    }

    bool TryResolveProfilePath(
        const wchar_t* username,
        bool hasSid,
        const wchar_t* sid,
        wchar_t* profilePath,
        size_t profilePathCount,
        bool& hasPath)
    {
        hasPath = false;
        if (profilePath == nullptr || profilePathCount == 0) {
            return false;
        }

        profilePath[0] = L'\0';

        if (hasSid) {
            hasPath = ProfileMgmt_GetProfilePath(sid, profilePath, static_cast<int32_t>(profilePathCount)) != 0;
        }

        if (hasPath) {
            return true;
        }

        if (username == nullptr || *username == L'\0') {
            return false;
        }

        const std::wstring fallbackPath = GetProfilesParentDirectory(nullptr) + L"\\" + username;
        if (fallbackPath.length() >= profilePathCount) {
            return false;
        }

        if (const DWORD fallbackAttrs = GetFileAttributesW(fallbackPath.c_str()); fallbackAttrs == INVALID_FILE_ATTRIBUTES || (fallbackAttrs & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            return true;
        }

        wcsncpy_s(profilePath, profilePathCount, fallbackPath.c_str(), _TRUNCATE);
        hasPath = true;
        return true;
    }

    bool EndsWithBak(std::wstring_view sidLike)
    {
        return sidLike.ends_with(L".bak");
    }

    std::wstring NormalizeProfilePathForCompare(const std::wstring& rawPath)
    {
        if (rawPath.empty()) {
            return {};
        }

        std::wstring expanded = rawPath;
        const DWORD required = ExpandEnvironmentStringsW(rawPath.c_str(), nullptr, 0);
        if (required > 0) {
            std::wstring temp(required, L'\0');
            const DWORD expandedLen = ExpandEnvironmentStringsW(rawPath.c_str(), temp.data(), static_cast<DWORD>(temp.size()));
            if (expandedLen > 0 && expandedLen <= temp.size()) {
                temp.resize(expandedLen - 1);
                expanded = std::move(temp);
            }
        }

        while (!expanded.empty() && (expanded.back() == L'\\' || expanded.back() == L'/')) {
            expanded.pop_back();
        }

        std::transform(expanded.begin(), expanded.end(), expanded.begin(), [](wchar_t ch) {
            return static_cast<wchar_t>(towlower(ch));
        });

        return expanded;
    }

    bool EqualsInsensitive(const std::wstring& left, const std::wstring& right)
    {
        return _wcsicmp(left.c_str(), right.c_str()) == 0;
    }

    bool MatchesProfileIdentity(
        const std::wstring& registryProfilePath,
        const std::wstring& targetProfilePath,
        const std::vector<std::wstring>& baseNames)
    {
        if (!targetProfilePath.empty() && EqualsInsensitive(registryProfilePath, targetProfilePath)) {
            return true;
        }

        if (registryProfilePath.empty() || baseNames.empty()) {
            return false;
        }

        const std::wstring folderName = std::filesystem::path(registryProfilePath).filename().wstring();
        if (folderName.empty()) {
            return false;
        }

        const std::wstring folderBase = TrimGeneratedSuffix(folderName);
        return std::ranges::any_of(baseNames, [&](const std::wstring& baseName) {
            return !baseName.empty() &&
                   (EqualsInsensitive(folderName, baseName) || EqualsInsensitive(folderBase, baseName) ||
                    IsMatchingSuffixedFolder(baseName, folderName));
        });
    }

    bool TryReadProfileImagePath(HKEY profileListHandle, const std::wstring& sidKeyName, std::wstring& profilePath)
    {
        profilePath.clear();

        HKEY hSid = nullptr;
        if (const LONG openStatus = RegOpenKeyExW(profileListHandle, sidKeyName.c_str(), 0, KEY_READ, &hSid);
            openStatus != ERROR_SUCCESS) {
            return false;
        }

        DWORD valueSize = 0;
        LONG valueStatus = RegGetValueW(
            hSid,
            nullptr,
            L"ProfileImagePath",
            RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ,
            nullptr,
            nullptr,
            &valueSize);

        if (valueStatus == ERROR_SUCCESS && valueSize >= sizeof(wchar_t)) {
            std::wstring value(valueSize / sizeof(wchar_t), L'\0');
            valueStatus = RegGetValueW(
                hSid,
                nullptr,
                L"ProfileImagePath",
                RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ,
                nullptr,
                value.data(),
                &valueSize);

            if (valueStatus == ERROR_SUCCESS && valueSize >= sizeof(wchar_t)) {
                value.resize((valueSize / sizeof(wchar_t)) - 1);
                profilePath = NormalizeProfilePathForCompare(value);
            }
        }

        RegCloseKey(hSid);
        return !profilePath.empty();
    }

    void RemoveRegistryEntriesByProfileIdentity(
        const wchar_t* username,
        const wchar_t* profilePath,
        int32_t& totalProcessed,
        int32_t& totalFailed,
        NativeProfileResult* result)
    {
        if (!username || !*username) {
            return;
        }

        std::vector<std::wstring> baseNames;
        const std::wstring usernameValue = username;
        AddUniqueBaseName(baseNames, usernameValue);
        AddUniqueBaseName(baseNames, TrimGeneratedSuffix(usernameValue));

        const std::wstring normalizedTargetPath = NormalizeProfilePathForCompare(profilePath ? profilePath : L"");
        if (!normalizedTargetPath.empty()) {
            const std::wstring targetFolder = std::filesystem::path(normalizedTargetPath).filename().wstring();
            AddUniqueBaseName(baseNames, targetFolder);
            AddUniqueBaseName(baseNames, TrimGeneratedSuffix(targetFolder));
        }

        HKEY hProfileList = nullptr;
        LONG status = RegOpenKeyExW(
            HKEY_LOCAL_MACHINE,
            PROFILE_LIST_KEY,
            0,
            KEY_READ | KEY_WOW64_64KEY,
            &hProfileList);

        if (status != ERROR_SUCCESS) {
            return;
        }

        std::vector<std::wstring> sidKeysToDelete;
        DWORD index = 0;
        wchar_t subKeyName[256];

        while (true) {
            DWORD nameLen = static_cast<DWORD>(_countof(subKeyName));
            const LONG enumStatus = RegEnumKeyExW(
                hProfileList,
                index++,
                subKeyName,
                &nameLen,
                nullptr,
                nullptr,
                nullptr,
                nullptr);

            if (enumStatus == ERROR_NO_MORE_ITEMS) {
                break;
            }
            if (enumStatus != ERROR_SUCCESS) {
                continue;
            }

            const std::wstring sidKey(subKeyName, nameLen);
            std::wstring registryProfilePath;
            if (!TryReadProfileImagePath(hProfileList, sidKey, registryProfilePath)) {
                continue;
            }

            if (MatchesProfileIdentity(registryProfilePath, normalizedTargetPath, baseNames)) {
                AddUniqueBaseName(sidKeysToDelete, sidKey);
            }
        }

        RegCloseKey(hProfileList);

        std::vector<std::wstring> processedBaseSids;

        for (const auto& sidKey : sidKeysToDelete) {
            const std::wstring baseSid = EndsWithBak(sidKey)
                ? sidKey.substr(0, sidKey.length() - 4)
                : sidKey;

            const int32_t profileListRemoved = DeleteRegistryEntryBySid(
                PROFILE_LIST_KEY,
                sidKey.c_str(),
                &result->ErrorCode,
                result->ErrorMessage,
                _countof(result->ErrorMessage));

            const int32_t profileGuidRemoved = DeleteRegistryEntryBySid(
                PROFILE_GUID_KEY,
                sidKey.c_str(),
                &result->ErrorCode,
                result->ErrorMessage,
                _countof(result->ErrorMessage));

            // Ensure stale SID/.bak counterpart is also removed.
            const std::wstring sidCounterpart = EndsWithBak(sidKey)
                 ? baseSid
                 : sidKey + L".bak";
            DeleteRegistryEntryBySid(PROFILE_LIST_KEY, sidCounterpart.c_str(), nullptr, nullptr, 0);
            DeleteRegistryEntryBySid(PROFILE_GUID_KEY, sidCounterpart.c_str(), nullptr, nullptr, 0);

            if (std::ranges::none_of(processedBaseSids, [&](const std::wstring& existing) {
                    return _wcsicmp(existing.c_str(), baseSid.c_str()) == 0;
                })) {
                 processedBaseSids.push_back(baseSid);

                DeleteRegistryEntryBySid(
                    L"SOFTWARE\\Microsoft\\Windows Search\\Gather\\Windows\\SystemIndex\\Gather\\Users",
                    baseSid.c_str(),
                    nullptr, nullptr, 0);
                DeleteRegistryEntryBySid(
                    L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Group Policy\\State",
                    baseSid.c_str(),
                    nullptr, nullptr, 0);
                DeleteRegistryEntryBySid(
                    L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Group Policy\\History",
                    baseSid.c_str(),
                    nullptr, nullptr, 0);
                DeleteRegistryEntryBySid(
                    L"SOFTWARE\\Microsoft\\IdentityStore\\Cache",
                    baseSid.c_str(),
                    nullptr, nullptr, 0);
            }

            totalProcessed++;
            if (profileListRemoved == 0 || profileGuidRemoved == 0) {
                totalFailed++;
            }
        }
    }

    void DeleteProfileDirectoryManual(
        const wchar_t* profilePath,
        int32_t& totalProcessed,
        int32_t& totalFailed)
    {
        if (profilePath == nullptr || *profilePath == L'\0') {
            return;
        }

        if (const DWORD attrs = GetFileAttributesW(profilePath); attrs == INVALID_FILE_ATTRIBUTES) {
            return;
        }

        DeleteDirectoryOptions options = {
            .HandleJunctionPoints = 1,
            .SkipInUseFiles = 1,
            .MarkForRebootDelete = 1,
            .RemoveReadOnly = 1
        };

        NativeProfileResult dirResult = {};
        ProfileMgmt_DeleteDirectoryRecursive(profilePath, &options, &dirResult);

        totalProcessed += dirResult.ItemsProcessed;
        totalFailed += dirResult.ItemsFailed;
        if (!dirResult.Success) {
            totalFailed++;
        }
    }

    void DeleteResidualProfileFolders(
        const wchar_t* username,
        const wchar_t* profilePath,
        int32_t& totalProcessed,
        int32_t& totalFailed)
    {
        if (!username || !*username) {
            return;
        }

        std::vector<std::wstring> candidates;
        if (profilePath && *profilePath) {
            candidates.emplace_back(profilePath);
        }

        const std::wstring usersRoot = GetProfilesParentDirectory(profilePath);
        if (!usersRoot.empty()) {
            candidates.emplace_back(usersRoot + L"\\" + username);
            candidates.emplace_back(usersRoot + L"\\" + username + L".bak");

            for (const auto& entry : std::filesystem::directory_iterator(usersRoot)) {
                if (!entry.is_directory()) {
                    continue;
                }

                const std::wstring folderName = entry.path().filename().wstring();
                if (_wcsicmp(folderName.c_str(), username) == 0 ||
                    folderName.rfind(std::wstring(username) + L".", 0) == 0) {
                    candidates.push_back(entry.path().wstring());
                }
            }
        }

        for (const auto& candidate : candidates) {
            if (candidate.empty() || GetFileAttributesW(candidate.c_str()) == INVALID_FILE_ATTRIBUTES) {
                continue;
            }

            DeleteProfileDirectoryManual(candidate.c_str(), totalProcessed, totalFailed);

            if (GetFileAttributesW(candidate.c_str()) != INVALID_FILE_ATTRIBUTES) {
                DeleteDirectoryOptions options = {
                    .HandleJunctionPoints = 1,
                    .SkipInUseFiles = 1,
                    .MarkForRebootDelete = 1,
                    .RemoveReadOnly = 1
                };

                NativeProfileResult retryResult = {};
                ProfileMgmt_DeleteDirectoryRecursive(candidate.c_str(), &options, &retryResult);
                totalProcessed += retryResult.ItemsProcessed;
                totalFailed += retryResult.ItemsFailed;
            }
        }
    }
}

// ============================================================================
// Exported Functions Implementation
// ============================================================================

extern "C" {

__declspec(dllexport) int32_t __stdcall ProfileMgmt_RemoveFromRegistry(
    const wchar_t* sid,
    NativeProfileResult* result)
{
    if (!sid || !result) {
        return 0;
    }

    *result = {};

    try {
        std::wstring sidBak = std::wstring(sid) + L".bak";

        const int32_t profileListRemoved = DeleteRegistryEntryBySid(
            PROFILE_LIST_KEY,
            sid,
            &result->ErrorCode,
            result->ErrorMessage,
            _countof(result->ErrorMessage));

        DeleteRegistryEntryBySid(
            PROFILE_LIST_KEY,
            sidBak.c_str(),
            nullptr, nullptr, 0);

        const int32_t profileGuidRemoved = DeleteRegistryEntryBySid(
            PROFILE_GUID_KEY,
            sid,
            &result->ErrorCode,
            result->ErrorMessage,
            _countof(result->ErrorMessage));

        DeleteRegistryEntryBySid(
            PROFILE_GUID_KEY,
            sidBak.c_str(),
            nullptr, nullptr, 0);

        DeleteRegistryEntryBySid(
            L"SOFTWARE\\Microsoft\\Windows Search\\Gather\\Windows\\SystemIndex\\Gather\\Users",
            sid,
            nullptr, nullptr, 0);

        DeleteRegistryEntryBySid(
            L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Group Policy\\State",
            sid,
            nullptr, nullptr, 0);
        DeleteRegistryEntryBySid(
            L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Group Policy\\History",
            sid,
            nullptr, nullptr, 0);

        DeleteRegistryEntryBySid(
            L"SOFTWARE\\Microsoft\\IdentityStore\\Cache",
            sid,
            nullptr, nullptr, 0);

        if (profileListRemoved == 0 || profileGuidRemoved == 0) {
            result->ItemsFailed = 1;
            if (result->ErrorCode == 0) {
                result->ErrorCode = ERROR_ACCESS_DENIED;
                wcscpy_s(result->ErrorMessage, L"Failed to remove one or more required profile registry keys");
            }
            result->Success = 0;
            return 0;
        }

        result->Success = 1;
        result->ItemsProcessed = 1;
        return 1;
    }
    catch (...) {
        result->ErrorCode = static_cast<int32_t>(E_FAIL);
        wcscpy_s(result->ErrorMessage, L"Unexpected error removing registry entry");
        return 0;
    }
}

__declspec(dllexport) int32_t __stdcall ProfileMgmt_DeleteProfile(
    const wchar_t* username,
    int32_t deleteUserAccount,
    int32_t forceDelete,
    NativeProfileResult* result)
{
    if (!username || !result) {
        return 0;
    }
    
    *result = {};
    
    try {
        // Get current user name to prevent self-deletion
        std::array<wchar_t, 256> currentUser{};
        if (DWORD currentUserSize = static_cast<DWORD>(currentUser.size()); GetUserNameW(currentUser.data(), &currentUserSize) && _wcsicmp(username, currentUser.data()) == 0) {
            result->ErrorCode = 0x800700AA;  // ERROR_BUSY
            wcscpy_s(result->ErrorMessage, L"Cannot delete currently logged-in user's profile");
            return 0;
        }
        
        // Get SID for username (optional for orphaned profile cleanup)
        std::array<wchar_t, 128> sidString{};
        const bool hasSid = ProfileMgmt_GetUserSid(username, nullptr, sidString.data(), static_cast<int32_t>(sidString.size())) != 0;

        // Get profile path (registry by SID when available, fallback to standard root)
        std::array<wchar_t, 520> profilePath{};
        bool hasPath = false;
        TryResolveProfilePath(username, hasSid, sidString.data(), profilePath.data(), profilePath.size(), hasPath);

        // Check if profile is loaded
        if (hasPath && ProfileMgmt_IsProfileLoaded(profilePath.data()) && !forceDelete) {
            result->ErrorCode = 0x800700AA;  // ERROR_BUSY
            wcscpy_s(result->ErrorMessage, L"Profile is currently loaded. User must log off first.");
            return 0;
        }

        // Best effort: unload user hive if it is still attached under HKEY_USERS\SID
        if (hasSid) {
            RegUnLoadKeyW(HKEY_USERS, sidString.data());
        }

        int32_t totalProcessed = 0;
        int32_t totalFailed = 0;
        const bool forceDelete = true;
        
        // Step 1: Preferred deletion path via WMI (same mechanism as Windows UI)
        if (hasSid) {
            int32_t wmiError = 0;
            std::wstring wmiErrorMessage;
            if (TryDeleteProfileViaWmi(sidString.data(), wmiError, wmiErrorMessage)) {
                totalProcessed++;
            }
            else {
                // Keep non-fatal trace and continue with manual fallback
                result->ErrorCode = wmiError;
                if (!wmiErrorMessage.empty()) {
                    swprintf_s(result->ErrorMessage,
                        L"WMI profile deletion failed (%d): %ls. Falling back to manual cleanup.",
                        wmiError,
                        wmiErrorMessage.c_str());
                }
            }
        }

        // Step 2: Manual fallback path (directory cleanup)
        if (hasPath && GetFileAttributesW(profilePath.data()) != INVALID_FILE_ATTRIBUTES) {
            DeleteProfileDirectoryManual(profilePath.data(), totalProcessed, totalFailed);
        }

        DeleteResidualProfileFolders(username, hasPath ? profilePath.data() : nullptr, totalProcessed, totalFailed);
 
        // Step 3: Cleanup orphaned suffixed profile folders (username.*)
        DeleteSuffixedProfileFolders(username, hasPath ? profilePath.data() : nullptr, totalProcessed, totalFailed);

        // Step 4: Remove from registry (ProfileList + ProfileGuid)
        if (hasSid) {
            NativeProfileResult regResult = {};
            ProfileMgmt_RemoveFromRegistry(sidString.data(), &regResult);
            totalProcessed += regResult.ItemsProcessed;
            if (!regResult.Success && !forceDelete) {
                totalFailed++;
            }
        }
        else {
            RemoveRegistryEntriesByProfileIdentity(username, hasPath ? profilePath.data() : nullptr, totalProcessed, totalFailed, result);
        }

        // Step 5: Delete user account if requested
        if (deleteUserAccount) {
            if (const NET_API_STATUS netStatus = NetUserDel(nullptr, username); netStatus == NERR_Success || netStatus == NERR_UserNotFound) {
                totalProcessed++;
            }
            else {
                totalFailed++;
                result->ErrorCode = static_cast<int32_t>(netStatus);
                swprintf_s(result->ErrorMessage,
                    L"User account deletion failed with status: %lu",
                    static_cast<unsigned long>(netStatus));
            }
        }

        result->ItemsProcessed = totalProcessed;
        result->ItemsFailed = totalFailed;

        const bool profileRemoved = !hasPath || GetFileAttributesW(profilePath.data()) == INVALID_FILE_ATTRIBUTES;
        const bool completedCleanly = totalFailed == 0;

        result->Success = (profileRemoved || completedCleanly || forceDelete != 0) ? 1 : 0;

        if (!result->Success) {
            swprintf_s(result->ErrorMessage,
                      L"Profile deletion incomplete: %d item(s) failed, %d item(s) processed",
                      totalFailed,
                      totalProcessed);
        }
        else {
            result->ErrorCode = 0;
            result->ErrorMessage[0] = L'\0';
        }

        return result->Success;
    }
    catch (...) {
        result->ErrorCode = static_cast<int32_t>(E_FAIL);
        wcscpy_s(result->ErrorMessage, L"Unexpected error during profile deletion");
        return 0;
    }
}

} // extern "C"

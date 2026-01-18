// ============================================================================
// RegistryOperations.cpp
// Native Windows Registry operations implementation
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "../header/RegistryOperations.hpp"
#include <format>
#include <sstream>

namespace MigrationTool {

// ============================================================================
// RegistryValue Helpers
// ============================================================================

std::wstring RegistryValue::GetString() const
{
    if (type != RegistryValueType::String && type != RegistryValueType::ExpandString)
        return L"";
    
    if (data.size() < sizeof(wchar_t))
        return L"";
    
    return std::wstring(reinterpret_cast<const wchar_t*>(data.data()), 
                       data.size() / sizeof(wchar_t));
}

DWORD RegistryValue::GetDWord() const
{
    if (type != RegistryValueType::DWord || data.size() != sizeof(DWORD))
        return 0;
    
    return *reinterpret_cast<const DWORD*>(data.data());
}

ULONGLONG RegistryValue::GetQWord() const
{
    if (type != RegistryValueType::QWord || data.size() != sizeof(ULONGLONG))
        return 0;
    
    return *reinterpret_cast<const ULONGLONG*>(data.data());
}

std::vector<std::wstring> RegistryValue::GetMultiString() const
{
    std::vector<std::wstring> strings;
    
    if (type != RegistryValueType::MultiString || data.empty())
        return strings;
    
    const wchar_t* ptr = reinterpret_cast<const wchar_t*>(data.data());
    size_t remaining = data.size() / sizeof(wchar_t);
    
    while (remaining > 0 && *ptr != L'\0')
    {
        size_t len = wcsnlen_s(ptr, remaining);
        if (len > 0)
        {
            strings.emplace_back(ptr, len);
            ptr += len + 1;
            remaining -= len + 1;
        }
        else
        {
            break;
        }
    }
    
    return strings;
}

// ============================================================================
// Open Registry Key
// ============================================================================

HKEY RegistryOperations::OpenKey(
    HKEY hKeyParent,
    const std::wstring& subKey,
    REGSAM samDesired)
{
    HKEY hKey = nullptr;
    LONG result = ::RegOpenKeyExW(hKeyParent, subKey.c_str(), 0, samDesired, &hKey);
    
    if (result != ERROR_SUCCESS)
        return nullptr;
    
    return hKey;
}

// ============================================================================
// Create Registry Key
// ============================================================================

RegistryResult RegistryOperations::CreateKey(
    HKEY hKeyParent,
    const std::wstring& subKey,
    HKEY* phkResult)
{
    HKEY hKey = nullptr;
    DWORD disposition = 0;
    
    LONG result = ::RegCreateKeyExW(
        hKeyParent,
        subKey.c_str(),
        0,
        nullptr,
        REG_OPTION_NON_VOLATILE,
        KEY_ALL_ACCESS,
        nullptr,
        &hKey,
        &disposition);
    
    if (result != ERROR_SUCCESS)
    {
        return RegistryResult::Failed(GetErrorMessage(result), result);
    }
    
    if (phkResult)
        *phkResult = hKey;
    else
        ::RegCloseKey(hKey);
    
    return RegistryResult::Success();
}

// ============================================================================
// Delete Registry Key
// ============================================================================

RegistryResult RegistryOperations::DeleteKey(
    HKEY hKeyParent,
    const std::wstring& subKey,
    bool recursive)
{
    LONG result;
    
    if (recursive)
    {
        result = ::RegDeleteTreeW(hKeyParent, subKey.c_str());
    }
    else
    {
        result = ::RegDeleteKeyW(hKeyParent, subKey.c_str());
    }
    
    if (result != ERROR_SUCCESS && result != ERROR_FILE_NOT_FOUND)
    {
        return RegistryResult::Failed(GetErrorMessage(result), result);
    }
    
    return RegistryResult::Success();
}

// ============================================================================
// Check if Key Exists
// ============================================================================

bool RegistryOperations::KeyExists(
    HKEY hKeyParent,
    const std::wstring& subKey)
{
    HKEY hKey = OpenKey(hKeyParent, subKey, KEY_READ);
    if (hKey)
    {
        ::RegCloseKey(hKey);
        return true;
    }
    return false;
}

// ============================================================================
// Enumerate SubKeys
// ============================================================================

std::vector<std::wstring> RegistryOperations::EnumerateSubKeys(HKEY hKey)
{
    std::vector<std::wstring> subKeys;
    
    DWORD index = 0;
    wchar_t keyName[256];
    DWORD keyNameSize = 256;
    
    while (::RegEnumKeyExW(hKey, index++, keyName, &keyNameSize, 
                          nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS)
    {
        subKeys.emplace_back(keyName);
        keyNameSize = 256;
    }
    
    return subKeys;
}

// ============================================================================
// Read Registry Value
// ============================================================================

std::optional<RegistryValue> RegistryOperations::ReadValue(
    HKEY hKey,
    const std::wstring& valueName)
{
    DWORD type = 0;
    DWORD size = 0;
    
    // Get size first
    LONG result = ::RegQueryValueExW(hKey, valueName.c_str(), nullptr, &type, nullptr, &size);
    if (result != ERROR_SUCCESS)
        return std::nullopt;
    
    // Read data
    RegistryValue value;
    value.name = valueName;
    value.type = static_cast<RegistryValueType>(type);
    value.data.resize(size);
    
    result = ::RegQueryValueExW(hKey, valueName.c_str(), nullptr, &type, 
                                value.data.data(), &size);
    if (result != ERROR_SUCCESS)
        return std::nullopt;
    
    return value;
}

// ============================================================================
// Write Registry Value
// ============================================================================

RegistryResult RegistryOperations::WriteValue(
    HKEY hKey,
    const std::wstring& valueName,
    const RegistryValue& value)
{
    LONG result = ::RegSetValueExW(
        hKey,
        valueName.c_str(),
        0,
        static_cast<DWORD>(value.type),
        value.data.data(),
        static_cast<DWORD>(value.data.size()));
    
    if (result != ERROR_SUCCESS)
    {
        return RegistryResult::Failed(GetErrorMessage(result), result);
    }
    
    return RegistryResult::Success();
}

// ============================================================================
// Delete Registry Value
// ============================================================================

RegistryResult RegistryOperations::DeleteValue(
    HKEY hKey,
    const std::wstring& valueName)
{
    LONG result = ::RegDeleteValueW(hKey, valueName.c_str());
    
    if (result != ERROR_SUCCESS && result != ERROR_FILE_NOT_FOUND)
    {
        return RegistryResult::Failed(GetErrorMessage(result), result);
    }
    
    return RegistryResult::Success();
}

// ============================================================================
// String Value Helpers
// ============================================================================

std::optional<std::wstring> RegistryOperations::ReadString(
    HKEY hKey,
    const std::wstring& valueName)
{
    auto value = ReadValue(hKey, valueName);
    if (!value.has_value())
        return std::nullopt;
    
    return value->GetString();
}

RegistryResult RegistryOperations::WriteString(
    HKEY hKey,
    const std::wstring& valueName,
    const std::wstring& value)
{
    RegistryValue regValue;
    regValue.name = valueName;
    regValue.type = RegistryValueType::String;
    
    size_t dataSize = (value.length() + 1) * sizeof(wchar_t);
    regValue.data.resize(dataSize);
    memcpy(regValue.data.data(), value.c_str(), dataSize);
    
    return WriteValue(hKey, valueName, regValue);
}

std::optional<DWORD> RegistryOperations::ReadDWord(
    HKEY hKey,
    const std::wstring& valueName)
{
    auto value = ReadValue(hKey, valueName);
    if (!value.has_value())
        return std::nullopt;
    
    return value->GetDWord();
}

RegistryResult RegistryOperations::WriteDWord(
    HKEY hKey,
    const std::wstring& valueName,
    DWORD value)
{
    RegistryValue regValue;
    regValue.name = valueName;
    regValue.type = RegistryValueType::DWord;
    regValue.data.resize(sizeof(DWORD));
    memcpy(regValue.data.data(), &value, sizeof(DWORD));
    
    return WriteValue(hKey, valueName, regValue);
}

// ============================================================================
// Profile Registry Operations
// ============================================================================

std::optional<std::wstring> RegistryOperations::GetProfilePath(
    const std::wstring& sid)
{
    std::wstring keyPath = std::wstring(PROFILE_LIST_KEY) + L"\\" + sid;
    HKEY hKey = OpenKey(HKEY_LOCAL_MACHINE, keyPath, KEY_READ);
    
    if (!hKey)
        return std::nullopt;
    
    auto path = ReadString(hKey, L"ProfileImagePath");
    ::RegCloseKey(hKey);
    
    return path;
}

RegistryResult RegistryOperations::SetProfilePath(
    const std::wstring& sid,
    const std::wstring& path)
{
    std::wstring keyPath = std::wstring(PROFILE_LIST_KEY) + L"\\" + sid;
    HKEY hKey = OpenKey(HKEY_LOCAL_MACHINE, keyPath, KEY_WRITE);
    
    if (!hKey)
    {
        return RegistryResult::Failed(L"Failed to open profile key");
    }
    
    auto result = WriteString(hKey, L"ProfileImagePath", path);
    ::RegCloseKey(hKey);
    
    return result;
}

RegistryResult RegistryOperations::RemoveProfileEntry(const std::wstring& sid)
{
    return DeleteKey(HKEY_LOCAL_MACHINE, 
                    std::wstring(PROFILE_LIST_KEY) + L"\\" + sid, 
                    true);
}

std::vector<std::wstring> RegistryOperations::GetAllProfileSids()
{
    HKEY hKey = OpenKey(HKEY_LOCAL_MACHINE, PROFILE_LIST_KEY, KEY_READ);
    if (!hKey)
        return {};
    
    auto sids = EnumerateSubKeys(hKey);
    ::RegCloseKey(hKey);
    
    return sids;
}

// ============================================================================
// Utility Functions
// ============================================================================

std::wstring RegistryOperations::GetErrorMessage(DWORD errorCode)
{
    wchar_t* msgBuf = nullptr;
    DWORD size = ::FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM,
        nullptr,
        errorCode,
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPWSTR>(&msgBuf),
        0,
        nullptr);
    
    std::wstring message;
    if (size > 0)
    {
        message = msgBuf;
        ::LocalFree(msgBuf);
    }
    else
    {
        message = std::format(L"Registry error code: {}", errorCode);
    }
    
    return message;
}

// ============================================================================
// User Hive Operations (Stub implementations)
// ============================================================================

RegistryResult RegistryOperations::ExportUserHive(
    const std::wstring& userSid,
    const std::wstring& outputPath,
    const RegistryExportOptions& options)
{
    // TODO: Implement full registry hive export
    // For now, return a stub result
    (void)options; // Unused for now
    
    std::wstring hivePath = L"HKU\\" + userSid;
    
    // Use RegSaveKeyExW if available
    HKEY hKey = OpenKey(HKEY_USERS, userSid, KEY_READ);
    if (!hKey) {
        return RegistryResult::Failed(L"Failed to open user hive: " + userSid);
    }
    
    LONG result = ::RegSaveKeyExW(hKey, outputPath.c_str(), nullptr, REG_LATEST_FORMAT);
    ::RegCloseKey(hKey);
    
    if (result != ERROR_SUCCESS) {
        return RegistryResult::Failed(L"Failed to export registry hive", static_cast<DWORD>(result));
    }
    
    return RegistryResult::Success();
}

RegistryResult RegistryOperations::ImportUserHive(
    const std::wstring& inputPath,
    const std::wstring& targetSid)
{
    // TODO: Implement full registry hive import
    // For now, return a stub result
    
    std::wstring hiveName = L"TEMP_IMPORT_" + targetSid;
    
    // Load the hive to a temporary location
    LONG result = ::RegLoadKeyW(HKEY_USERS, hiveName.c_str(), inputPath.c_str());
    if (result != ERROR_SUCCESS) {
        return RegistryResult::Failed(L"Failed to load registry hive", static_cast<DWORD>(result));
    }
    
    // Copy keys to target location and unload
    // This is a simplified implementation
    ::RegUnLoadKeyW(HKEY_USERS, hiveName.c_str());
    
    return RegistryResult::Success();
}

RegistryResult RegistryOperations::RemapSidInRegistry(
    HKEY hKey,
    const std::wstring& oldSid,
    const std::wstring& newSid)
{
    if (!hKey) {
        return RegistryResult::Failed(L"Invalid registry key handle");
    }
    
    // Search and replace SID references in values
    std::vector<std::wstring> valuesToCheck;
    
    // Enumerate all values
    DWORD valueCount = 0;
    DWORD maxValueNameLen = 0;
    
    LONG result = ::RegQueryInfoKeyW(hKey, nullptr, nullptr, nullptr, nullptr, nullptr, 
                                      nullptr, &valueCount, &maxValueNameLen, nullptr, 
                                      nullptr, nullptr);
    
    if (result != ERROR_SUCCESS || valueCount == 0) {
        return RegistryResult::Success(); // No values to remap
    }
    
    // Process each value - look for SID strings and replace
    // This is a simplified implementation
    (void)oldSid;
    (void)newSid;
    
    return RegistryResult::Success();
}

std::optional<HKEY> RegistryOperations::StringToHKey(const std::wstring& str)
{
    if (str == L"HKEY_CLASSES_ROOT" || str == L"HKCR") {
        return HKEY_CLASSES_ROOT;
    }
    if (str == L"HKEY_CURRENT_USER" || str == L"HKCU") {
        return HKEY_CURRENT_USER;
    }
    if (str == L"HKEY_LOCAL_MACHINE" || str == L"HKLM") {
        return HKEY_LOCAL_MACHINE;
    }
    if (str == L"HKEY_USERS" || str == L"HKU") {
        return HKEY_USERS;
    }
    if (str == L"HKEY_CURRENT_CONFIG" || str == L"HKCC") {
        return HKEY_CURRENT_CONFIG;
    }
    
    return std::nullopt;
}

std::wstring RegistryOperations::HKeyToString(HKEY hKey)
{
    if (hKey == HKEY_CLASSES_ROOT) return L"HKEY_CLASSES_ROOT";
    if (hKey == HKEY_CURRENT_USER) return L"HKEY_CURRENT_USER";
    if (hKey == HKEY_LOCAL_MACHINE) return L"HKEY_LOCAL_MACHINE";
    if (hKey == HKEY_USERS) return L"HKEY_USERS";
    if (hKey == HKEY_CURRENT_CONFIG) return L"HKEY_CURRENT_CONFIG";
    return L"UNKNOWN";
}

} // namespace MigrationTool

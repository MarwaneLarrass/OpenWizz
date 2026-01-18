// ============================================================================
// RegistryOperations.hpp
// Native Windows Registry manipulation using RegXxx APIs
//
// Purpose:
// - High-performance registry operations
// - Profile registry export/import
// - Registry key remapping for SID translation
// - Safe registry manipulation with error handling
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#pragma once

#include "Common.hpp"
#include <string>
#include <vector>
#include <map>
#include <optional>
#include <functional>

namespace MigrationTool {

// ============================================================================
// Registry Data Types
// ============================================================================

enum class RegistryValueType {
    None = REG_NONE,
    String = REG_SZ,
    ExpandString = REG_EXPAND_SZ,
    Binary = REG_BINARY,
    DWord = REG_DWORD,
    QWord = REG_QWORD,
    MultiString = REG_MULTI_SZ
};

// ============================================================================
// Registry Value Data
// ============================================================================

struct RegistryValue {
    std::wstring name;
    RegistryValueType type = RegistryValueType::None;
    std::vector<BYTE> data;
    
    // Helpers to get typed data
    [[nodiscard]] std::wstring GetString() const;
    [[nodiscard]] DWORD GetDWord() const;
    [[nodiscard]] ULONGLONG GetQWord() const;
    [[nodiscard]] std::vector<std::wstring> GetMultiString() const;
};

// ============================================================================
// Registry Key Information
// ============================================================================

struct RegistryKeyInfo {
    std::wstring path;
    std::vector<std::wstring> subKeys;
    std::vector<RegistryValue> values;
    FILETIME lastWriteTime{};
};

// ============================================================================
// Registry Operation Results
// ============================================================================

struct RegistryResult {
    bool success = false;
    std::wstring errorMessage;
    DWORD lastError = 0;
    
    [[nodiscard]] static RegistryResult Success() noexcept {
        RegistryResult result;
        result.success = true;
        return result;
    }
    
    [[nodiscard]] static RegistryResult Failed(const std::wstring& error, DWORD errorCode = 0) noexcept {
        RegistryResult result;
        result.success = false;
        result.errorMessage = error;
        result.lastError = errorCode;
        return result;
    }
};

// ============================================================================
// Registry Export Options
// ============================================================================

struct RegistryExportOptions {
    bool exportPermissions = true;
    bool exportRecursive = true;
    bool exportBinaryAsHex = true;
    std::function<bool(const std::wstring&)> keyFilter = nullptr;
};

// ============================================================================
// RegistryOperations Class
// Native Windows Registry operations wrapper
// ============================================================================

class RegistryOperations {
public:
    // ========================================================================
    // Key Operations
    // ========================================================================
    
    /// <summary>
    /// Open registry key with native RegOpenKeyEx
    /// </summary>
    [[nodiscard]] static HKEY OpenKey(
        HKEY hKeyParent,
        const std::wstring& subKey,
        REGSAM samDesired = KEY_READ);
    
    /// <summary>
    /// Create registry key with native RegCreateKeyEx
    /// </summary>
    [[nodiscard]] static RegistryResult CreateKey(
        HKEY hKeyParent,
        const std::wstring& subKey,
        HKEY* phkResult = nullptr);
    
    /// <summary>
    /// Delete registry key recursively with native RegDeleteTree
    /// </summary>
    [[nodiscard]] static RegistryResult DeleteKey(
        HKEY hKeyParent,
        const std::wstring& subKey,
        bool recursive = true);
    
    /// <summary>
    /// Check if registry key exists
    /// </summary>
    [[nodiscard]] static bool KeyExists(
        HKEY hKeyParent,
        const std::wstring& subKey);
    
    /// <summary>
    /// Enumerate all subkeys of a key
    /// </summary>
    [[nodiscard]] static std::vector<std::wstring> EnumerateSubKeys(
        HKEY hKey);
    
    // ========================================================================
    // Value Operations
    // ========================================================================
    
    /// <summary>
    /// Read registry value with native RegQueryValueEx
    /// </summary>
    [[nodiscard]] static std::optional<RegistryValue> ReadValue(
        HKEY hKey,
        const std::wstring& valueName);
    
    /// <summary>
    /// Write registry value with native RegSetValueEx
    /// </summary>
    [[nodiscard]] static RegistryResult WriteValue(
        HKEY hKey,
        const std::wstring& valueName,
        const RegistryValue& value);
    
    /// <summary>
    /// Delete registry value
    /// </summary>
    [[nodiscard]] static RegistryResult DeleteValue(
        HKEY hKey,
        const std::wstring& valueName);
    
    /// <summary>
    /// Enumerate all values under a key
    /// </summary>
    [[nodiscard]] static std::vector<RegistryValue> EnumerateValues(
        HKEY hKey);
    
    // ========================================================================
    // String Value Helpers
    // ========================================================================
    
    /// <summary>
    /// Read string value (REG_SZ)
    /// </summary>
    [[nodiscard]] static std::optional<std::wstring> ReadString(
        HKEY hKey,
        const std::wstring& valueName);
    
    /// <summary>
    /// Write string value (REG_SZ)
    /// </summary>
    [[nodiscard]] static RegistryResult WriteString(
        HKEY hKey,
        const std::wstring& valueName,
        const std::wstring& value);
    
    /// <summary>
    /// Read DWORD value
    /// </summary>
    [[nodiscard]] static std::optional<DWORD> ReadDWord(
        HKEY hKey,
        const std::wstring& valueName);
    
    /// <summary>
    /// Write DWORD value
    /// </summary>
    [[nodiscard]] static RegistryResult WriteDWord(
        HKEY hKey,
        const std::wstring& valueName,
        DWORD value);
    
    // ========================================================================
    // Profile Registry Operations
    // ========================================================================
    
    /// <summary>
    /// Export user profile registry hive to .reg file
    /// </summary>
    [[nodiscard]] static RegistryResult ExportUserHive(
        const std::wstring& userSid,
        const std::wstring& outputPath,
        const RegistryExportOptions& options = RegistryExportOptions{});
    
    /// <summary>
    /// Import user profile registry hive from .reg file
    /// </summary>
    [[nodiscard]] static RegistryResult ImportUserHive(
        const std::wstring& inputPath,
        const std::wstring& targetSid);
    
    /// <summary>
    /// Export entire registry key tree to binary hive file
    /// </summary>
    [[nodiscard]] static RegistryResult ExportKeyToBinaryHive(
        HKEY hKey,
        const std::wstring& outputPath);
    
    /// <summary>
    /// Load registry hive file into Windows registry
    /// </summary>
    [[nodiscard]] static RegistryResult LoadHive(
        HKEY hKeyParent,
        const std::wstring& subKey,
        const std::wstring& hiveFilePath);
    
    /// <summary>
    /// Unload registry hive
    /// </summary>
    [[nodiscard]] static RegistryResult UnloadHive(
        HKEY hKeyParent,
        const std::wstring& subKey);
    
    // ========================================================================
    // SID Translation / Remapping
    // ========================================================================
    
    /// <summary>
    /// Replace all occurrences of old SID with new SID in registry tree
    /// </summary>
    [[nodiscard]] static RegistryResult RemapSidInRegistry(
        HKEY hKey,
        const std::wstring& oldSid,
        const std::wstring& newSid);
    
    /// <summary>
    /// Find all registry keys containing a specific SID
    /// </summary>
    [[nodiscard]] static std::vector<std::wstring> FindKeysContainingSid(
        HKEY hKey,
        const std::wstring& sid);
    
    // ========================================================================
    // Batch Operations
    // ========================================================================
    
    /// <summary>
    /// Copy entire registry key tree from source to destination
    /// </summary>
    [[nodiscard]] static RegistryResult CopyKeyTree(
        HKEY hKeySrc,
        const std::wstring& srcSubKey,
        HKEY hKeyDest,
        const std::wstring& destSubKey);
    
    /// <summary>
    /// Merge registry key tree (source into destination)
    /// </summary>
    [[nodiscard]] static RegistryResult MergeKeyTree(
        HKEY hKeySrc,
        HKEY hKeyDest,
        bool overwriteExisting = true);
    
    // ========================================================================
    // Profile List Operations
    // ========================================================================
    
    /// <summary>
    /// Get profile path from registry for a given SID
    /// </summary>
    [[nodiscard]] static std::optional<std::wstring> GetProfilePath(
        const std::wstring& sid);
    
    /// <summary>
    /// Set profile path in registry for a given SID
    /// </summary>
    [[nodiscard]] static RegistryResult SetProfilePath(
        const std::wstring& sid,
        const std::wstring& path);
    
    /// <summary>
    /// Remove profile entry from ProfileList
    /// </summary>
    [[nodiscard]] static RegistryResult RemoveProfileEntry(
        const std::wstring& sid);
    
    /// <summary>
    /// Get all profile SIDs from registry
    /// </summary>
    [[nodiscard]] static std::vector<std::wstring> GetAllProfileSids();
    
    // ========================================================================
    // Utility Functions
    // ========================================================================
    
    /// <summary>
    /// Convert HKEY to string representation
    /// </summary>
    [[nodiscard]] static std::wstring HKeyToString(HKEY hKey);
    
    /// <summary>
    /// Convert string to HKEY
    /// </summary>
    [[nodiscard]] static std::optional<HKEY> StringToHKey(const std::wstring& str);
    
    /// <summary>
    /// Get registry error message
    /// </summary>
    [[nodiscard]] static std::wstring GetErrorMessage(DWORD errorCode);

private:
    // Internal helpers
    static RegistryResult CopyKeyRecursive(HKEY hKeySrc, HKEY hKeyDest);
    static bool ShouldSkipKey(const std::wstring& keyPath);
    
    // Profile list registry path
    static constexpr const wchar_t* PROFILE_LIST_KEY = 
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList";
};

} // namespace MigrationTool

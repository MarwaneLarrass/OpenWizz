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
#include <string>
#include <unordered_map>
#include <fstream>
#include <sstream>
#include <mutex>
#include <memory>
#include <windows.h>

namespace {
    // Global localization storage
    std::unordered_map<std::wstring, std::wstring> g_translations;
    std::unordered_map<std::wstring, std::wstring> g_fallbackTranslations;
    std::wstring g_currentLanguage = L"en";
    std::mutex g_mutex;
    bool g_initialized = false;

    // Simple JSON string value extractor (no external dependencies)
    // Handles: "key": "value" pairs
    bool ParseJsonTranslations(const std::wstring& json, std::unordered_map<std::wstring, std::wstring>& out) {
        out.clear();
        
        size_t pos = 0;
        while (pos < json.length()) {
            // Find opening quote for key
            size_t keyStart = json.find(L'"', pos);
            if (keyStart == std::wstring::npos) break;
            
            size_t keyEnd = json.find(L'"', keyStart + 1);
            if (keyEnd == std::wstring::npos) break;
            
            std::wstring key = json.substr(keyStart + 1, keyEnd - keyStart - 1);
            
            // Skip metadata and comment keys
            if (key.empty() || key[0] == L'_') {
                pos = keyEnd + 1;
                continue;
            }
            
            // Find colon
            size_t colonPos = json.find(L':', keyEnd);
            if (colonPos == std::wstring::npos) break;
            
            // Find opening quote for value
            size_t valueStart = json.find(L'"', colonPos);
            if (valueStart == std::wstring::npos) {
                pos = colonPos + 1;
                continue;
            }
            
            // Find closing quote for value (handle escaped quotes)
            size_t valueEnd = valueStart + 1;
            while (valueEnd < json.length()) {
                if (json[valueEnd] == L'"' && json[valueEnd - 1] != L'\\') {
                    break;
                }
                valueEnd++;
            }
            
            if (valueEnd >= json.length()) break;
            
            std::wstring value = json.substr(valueStart + 1, valueEnd - valueStart - 1);
            
            // Unescape common sequences
            size_t escPos = 0;
            while ((escPos = value.find(L"\\n", escPos)) != std::wstring::npos) {
                value.replace(escPos, 2, L"\n");
            }
            escPos = 0;
            while ((escPos = value.find(L"\\\"", escPos)) != std::wstring::npos) {
                value.replace(escPos, 2, L"\"");
            }
            escPos = 0;
            while ((escPos = value.find(L"\\\\", escPos)) != std::wstring::npos) {
                value.replace(escPos, 2, L"\\");
            }
            
            out[key] = value;
            pos = valueEnd + 1;
        }
        
        return !out.empty();
    }

    std::wstring ReadFileToString(const std::wstring& path) {
        // Use memory-mapped file for fastest possible read
        HANDLE hFile = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, 
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        
        if (hFile == INVALID_HANDLE_VALUE) {
            return L"";
        }
        
        LARGE_INTEGER fileSize;
        if (!GetFileSizeEx(hFile, &fileSize) || fileSize.QuadPart == 0) {
            CloseHandle(hFile);
            return L"";
        }
        
        HANDLE hMapping = CreateFileMappingW(hFile, nullptr, PAGE_READONLY, 0, 0, nullptr);
        if (!hMapping) {
            CloseHandle(hFile);
            return L"";
        }
        
        const char* data = static_cast<const char*>(MapViewOfFile(hMapping, FILE_MAP_READ, 0, 0, 0));
        if (!data) {
            CloseHandle(hMapping);
            CloseHandle(hFile);
            return L"";
        }
        
        // Convert UTF-8 to wide string
        int wideLen = MultiByteToWideChar(CP_UTF8, 0, data, static_cast<int>(fileSize.QuadPart), nullptr, 0);
        std::wstring result(wideLen, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, data, static_cast<int>(fileSize.QuadPart), result.data(), wideLen);
        
        UnmapViewOfFile(data);
        CloseHandle(hMapping);
        CloseHandle(hFile);
        
        return result;
    }
}

extern "C" {

    /// <summary>
    /// Initialize the localization system with a specific language
    /// </summary>
    /// <param name="languagesFolder">Path to the Languages folder</param>
    /// <param name="languageCode">Two-letter language code (e.g., "en", "fr")</param>
    /// <returns>Number of keys loaded, or 0 on failure</returns>
    __declspec(dllexport) int32_t __stdcall Localization_Initialize(
        const wchar_t* languagesFolder,
        const wchar_t* languageCode) {
        
        if (!languagesFolder || !languageCode) return 0;
        
        std::lock_guard<std::mutex> lock(g_mutex);
        
        std::wstring folder(languagesFolder);
        std::wstring lang(languageCode);
        
        // Always load English as fallback first
        if (lang != L"en") {
            std::wstring enPath = folder + L"\\en.json";
            std::wstring enJson = ReadFileToString(enPath);
            if (!enJson.empty()) {
                ParseJsonTranslations(enJson, g_fallbackTranslations);
            }
        }
        
        // Load requested language
        std::wstring langPath = folder + L"\\" + lang + L".json";
        std::wstring langJson = ReadFileToString(langPath);
        
        if (langJson.empty()) {
            // Fall back to English
            langPath = folder + L"\\en.json";
            langJson = ReadFileToString(langPath);
            lang = L"en";
        }
        
        if (langJson.empty()) {
            return 0;
        }
        
        if (!ParseJsonTranslations(langJson, g_translations)) {
            return 0;
        }
        
        g_currentLanguage = lang;
        g_initialized = true;
        
        return static_cast<int32_t>(g_translations.size());
    }

    /// <summary>
    /// Get a localized string by key
    /// </summary>
    /// <param name="key">The translation key</param>
    /// <param name="buffer">Output buffer for the translation</param>
    /// <param name="bufferSize">Size of the output buffer in characters</param>
    /// <returns>Length of the string, or 0 if not found</returns>
    __declspec(dllexport) int32_t __stdcall Localization_GetString(
        const wchar_t* key,
        wchar_t* buffer,
        int32_t bufferSize) {
        
        if (!key || !buffer || bufferSize <= 0) return 0;
        
        std::wstring keyStr(key);
        
        // Try current language first
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            
            auto it = g_translations.find(keyStr);
            if (it != g_translations.end()) {
                wcsncpy_s(buffer, bufferSize, it->second.c_str(), _TRUNCATE);
                return static_cast<int32_t>(it->second.length());
            }
            
            // Try fallback
            it = g_fallbackTranslations.find(keyStr);
            if (it != g_fallbackTranslations.end()) {
                wcsncpy_s(buffer, bufferSize, it->second.c_str(), _TRUNCATE);
                return static_cast<int32_t>(it->second.length());
            }
        }
        
        // Return key as fallback
        wcsncpy_s(buffer, bufferSize, key, _TRUNCATE);
        return static_cast<int32_t>(wcslen(key));
    }

    /// <summary>
    /// Check if a key exists in the current translations
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Localization_HasKey(const wchar_t* key) {
        if (!key) return 0;
        
        std::lock_guard<std::mutex> lock(g_mutex);
        std::wstring keyStr(key);
        
        return (g_translations.count(keyStr) > 0 || g_fallbackTranslations.count(keyStr) > 0) ? 1 : 0;
    }

    /// <summary>
    /// Get the current language code
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Localization_GetCurrentLanguage(
        wchar_t* buffer,
        int32_t bufferSize) {
        
        if (!buffer || bufferSize <= 0) return 0;
        
        std::lock_guard<std::mutex> lock(g_mutex);
        wcsncpy_s(buffer, bufferSize, g_currentLanguage.c_str(), _TRUNCATE);
        return static_cast<int32_t>(g_currentLanguage.length());
    }

    /// <summary>
    /// Change the current language
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Localization_SetLanguage(
        const wchar_t* languagesFolder,
        const wchar_t* languageCode) {
        
        return Localization_Initialize(languagesFolder, languageCode);
    }

    /// <summary>
    /// Get count of loaded translations
    /// </summary>
    __declspec(dllexport) int32_t __stdcall Localization_GetKeyCount() {
        std::lock_guard<std::mutex> lock(g_mutex);
        return static_cast<int32_t>(g_translations.size());
    }

    /// <summary>
    /// Clear all translations (for cleanup)
    /// </summary>
    __declspec(dllexport) void __stdcall Localization_Clear() {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_translations.clear();
        g_fallbackTranslations.clear();
        g_currentLanguage = L"en";
        g_initialized = false;
    }

} // extern "C"

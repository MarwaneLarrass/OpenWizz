// ============================================================================
// StringUtils.cpp - OpenWizz component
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
#include "../include/StringUtils.hpp"
#include "../include/Common.hpp"
#include <windows.h>
#include <algorithm>
#include <iomanip>
#include <sstream>
#include <cwctype>

namespace fs = std::filesystem;

namespace MigrationTool {
    namespace StringUtils {

        // =========================================================
        // Conversions
        // =========================================================

        std::string WStringToUtf8(const std::wstring& wstr) {
            if (wstr.empty()) return std::string();

            // Demander la taille nécessaire
            int size_needed = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), (int)wstr.length(), NULL, 0, NULL, NULL);

            std::string strTo(size_needed, 0);
            WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), (int)wstr.length(), &strTo[0], size_needed, NULL, NULL);

            return strTo;
        }

        std::wstring Utf8ToWString(const std::string& str) {
            if (str.empty()) return std::wstring();

            int size_needed = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), (int)str.length(), NULL, 0);

            std::wstring wstrTo(size_needed, 0);
            MultiByteToWideChar(CP_UTF8, 0, str.c_str(), (int)str.length(), &wstrTo[0], size_needed);

            return wstrTo;
        }

        // =========================================================
        // Manipulation
        // =========================================================

        std::wstring ReplaceAll(std::wstring str, const std::wstring& from, const std::wstring& to) {
            if (from.empty()) return str;

            size_t start_pos = 0;
            while ((start_pos = str.find(from, start_pos)) != std::wstring::npos) {
                str.replace(start_pos, from.length(), to);
                // Avancer de la taille de 'to' pour éviter les boucles infinies si 'to' contient 'from'
                start_pos += to.length();
            }
            return str;
        }

        std::wstring ToLower(const std::wstring& str) {
            std::wstring result = str;
            std::transform(result.begin(), result.end(), result.begin(),
                [](wchar_t c) { return std::towlower(c); });
            return result;
        }

        std::wstring ToUpper(const std::wstring& str) {
            std::wstring result = str;
            std::transform(result.begin(), result.end(), result.begin(),
                [](wchar_t c) { return std::towupper(c); });
            return result;
        }

        bool StartsWith(const std::wstring& str, const std::wstring& prefix, bool ignoreCase) {
            if (prefix.length() > str.length()) return false;

            std::wstring sSub = str.substr(0, prefix.length());
            std::wstring pSub = prefix;

            if (ignoreCase) {
                sSub = ToLower(sSub);
                pSub = ToLower(pSub);
            }
            return sSub == pSub;
        }

        bool EndsWith(const std::wstring& str, const std::wstring& suffix, bool ignoreCase) {
            if (suffix.length() > str.length()) return false;

            std::wstring sSub = str.substr(str.length() - suffix.length());
            std::wstring pSub = suffix;

            if (ignoreCase) {
                sSub = ToLower(sSub);
                pSub = ToLower(pSub);
            }
            return sSub == pSub;
        }

        bool Contains(const std::wstring& str, const std::wstring& sub, bool ignoreCase) {
            if (ignoreCase) {
                return ToLower(str).find(ToLower(sub)) != std::wstring::npos;
            }
            return str.find(sub) != std::wstring::npos;
        }

        // =========================================================
        // Formatage
        // =========================================================

        std::wstring FormatBytes(uint64_t bytes) {
            const wchar_t* suffixes[] = { L" B", L" KB", L" MB", L" GB", L" TB" };
            int suffixIndex = 0;
            double doubleBytes = static_cast<double>(bytes);

            while (doubleBytes >= 1024.0 && suffixIndex < 4) {
                doubleBytes /= 1024.0;
                suffixIndex++;
            }

            std::wstringstream ss;
            ss << std::fixed << std::setprecision(2) << doubleBytes << suffixes[suffixIndex];
            return ss.str();
        }

        // =========================================================
        // Validation / Chemins
        // =========================================================

        bool IsValidFilename(const std::wstring& name) {
            if (name.empty()) return false;
            // Caractères interdits par NTFS : < > : " / \ | ? *
            const std::wstring invalid = L"<>:\"/\\|?*";
            // Vérifier aussi les caractères de contrôle (0-31)
            for (wchar_t c : name) {
                if (c < 32) return false;
                if (invalid.find(c) != std::wstring::npos) return false;
            }
            return true;
        }

        std::wstring SanitizePathQuotes(const std::wstring& path) {
            std::wstring p = path;
            // Enlever les espaces autour
            const std::wstring whitespace = L" \t\n\r";
            size_t first = p.find_first_not_of(whitespace);
            if (first == std::wstring::npos) return L"";

            size_t last = p.find_last_not_of(whitespace);
            p = p.substr(first, (last - first + 1));

            if (p.length() >= 2 && p.front() == L'"' && p.back() == L'"') {
                p = p.substr(1, p.length() - 2);
            }
            return p;
        }

    } // namespace StringUtils
} // namespace MigrationTool
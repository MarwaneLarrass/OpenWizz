// ============================================================================
// StringUtils.hpp - OpenWizz component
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
#pragma once

#include <string>
#include <vector>
#include <cstdint>

namespace MigrationTool {
    namespace StringUtils {

        // =========================================================
        // Conversions d'encodage (UTF-8 <-> UTF-16)
        // =========================================================
        std::string  WStringToUtf8(const std::wstring& wstr);
        std::wstring Utf8ToWString(const std::string& str);

        // =========================================================
        // Manipulation de chaînes
        // =========================================================

        // Remplace toutes les occurrences (Sensible à la casse)
        std::wstring ReplaceAll(std::wstring str, const std::wstring& from, const std::wstring& to);

        // Conversion casse
        std::wstring ToLower(const std::wstring& str);
        std::wstring ToUpper(const std::wstring& str);

        // Prédicats
        bool StartsWith(const std::wstring& str, const std::wstring& prefix, bool ignoreCase = false);
        bool EndsWith(const std::wstring& str, const std::wstring& suffix, bool ignoreCase = false);
        bool Contains(const std::wstring& str, const std::wstring& sub, bool ignoreCase = false);

        // =========================================================
        // Formatage Humain
        // =========================================================

        // Ex: 1024 -> "1.00 KB", 1048576 -> "1.00 MB"
        std::wstring FormatBytes(uint64_t bytes);

        // =========================================================
        // Validation et Nettoyage de Chemins / Inputs
        // =========================================================

        // Vérifie les caractères interdits dans les noms de fichiers Windows (< > : " / \ | ? *)
        bool IsValidFilename(const std::wstring& name);

        // Retire les guillemets autour d'un chemin ("C:\Path" -> C:\Path)
        std::wstring SanitizePathQuotes(const std::wstring& path);

        // Helpers filesystem légers (Wrappers std::filesystem)
        std::wstring GetFileName(const std::wstring& path);
        std::wstring GetDirectoryName(const std::wstring& path);
        std::wstring CombinePaths(const std::wstring& p1, const std::wstring& p2);

    } // namespace StringUtils
} // namespace MigrationTool
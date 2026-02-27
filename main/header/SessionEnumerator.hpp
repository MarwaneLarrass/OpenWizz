// ============================================================================
// SessionEnumerator.hpp - Linker pragma pour Visual Studio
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
#include <windows.h>
#include <wtsapi32.h> // Nécessite de lier Wtsapi32.lib

// Linker pragma pour Visual Studio
#pragma comment(lib, "Wtsapi32.lib")
#pragma comment(lib, "Advapi32.lib") // Pour les fonctions de sécurité/SID

namespace MigrationTool {

    // Structure représentant un profil stocké sur le disque (Registry ProfileList)
    struct SessionInfo {
        int id = 0;                     // Index séquentiel pour l'UI
        std::wstring sid;               // Ex: S-1-5-21-...
        std::wstring username;          // Ex: Jean
        std::wstring domain;            // Ex: MONPC (Local) ou MONDOMAINE
        std::wstring profilePath;       // Ex: C:\Users\Jean
        std::wstring accountType;       // "LOCAL" ou "DOMAIN"
        bool isLocalAccount = true;
    };

    // Structure représentant une session active (Utilisateur connecté)
    struct UserSession {
        DWORD sessionId = 0;                // WTS Session ID
        std::wstring username;
        std::wstring domain;
        WTS_CONNECTSTATE_CLASS state = WTSActive;   // WTSActive, WTSDisconnected...
        bool isCurrentSession = false;          // Si c'est la session où tourne l'outil
    };

    class SessionEnumerator {
    public:
        SessionEnumerator();
        ~SessionEnumerator();

        // Source de vérité #1 : Les profils présents dans le registre
        std::vector<SessionInfo> EnumerateProfiles() const;

        // Source de vérité #2 : Les utilisateurs actuellement connectés
        std::vector<UserSession> EnumerateActiveSessions();

        // Helpers de recherche
        bool GetProfileBySid(const std::wstring& sid, SessionInfo& out) const;

        // Helper utilitaire : Convertit un SID string en Nom/Domaine
        bool ResolveAccountFromSid(const std::wstring& sidStr, std::wstring& outName, std::wstring& outDomain) const;

    private:
        // Helper interne pour nettoyer les chemins (retirer les nulls, etc.)
        std::wstring CleanPath(const std::wstring& path) const;

        // Helper interne pour filtrer les profils système
        bool IsSystemProfile(const std::wstring& sidStr, const std::wstring& profilePath) const;
    };

}

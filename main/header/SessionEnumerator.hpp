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
        std::vector<SessionInfo> EnumerateProfiles();

        // Source de vérité #2 : Les utilisateurs actuellement connectés
        std::vector<UserSession> EnumerateActiveSessions();

        // Helpers de recherche
        bool GetProfileBySid(const std::wstring& sid, SessionInfo& out);

        // Helper utilitaire : Convertit un SID string en Nom/Domaine
        static bool ResolveAccountFromSid(const std::wstring& sidStr, std::wstring& outName, std::wstring& outDomain);

    private:
        // Helper interne pour nettoyer les chemins (retirer les nulls, etc.)
        std::wstring CleanPath(const std::wstring& path);

        // Helper interne pour filtrer les profils système
        bool IsSystemProfile(const std::wstring& sidStr, const std::wstring& profilePath);
    };

}
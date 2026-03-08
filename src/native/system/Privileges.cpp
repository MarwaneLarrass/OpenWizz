// ============================================================================
// Privileges.cpp - Inclusion pour AllocateAndInitializeSid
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
#include "../include/Privileges.hpp"
#include <windows.h>
#include <iostream>
#include <vector>
#include <memory>
#include <algorithm>

// Inclusion pour AllocateAndInitializeSid
#include <sddl.h>

namespace MigrationTool {
    namespace OwSecurity {

        // =========================================================
        // Helpers Internes (RAII)
        // =========================================================

        // RAII pour les handles (Token, etc.)
        class ScopedHandle {
        public:
            explicit ScopedHandle(HANDLE h = INVALID_HANDLE_VALUE) : m_handle(h) {}
            ~ScopedHandle() {
                if (m_handle != INVALID_HANDLE_VALUE && m_handle != NULL) {
                    CloseHandle(m_handle);
                }
            }
            // Non-copiable
            ScopedHandle(const ScopedHandle&) = delete;
            ScopedHandle& operator=(const ScopedHandle&) = delete;

            HANDLE get() const { return m_handle; }
            // Pour passer l'adresse à une fonction qui initialise le handle
            PHANDLE address() { return &m_handle; }

        private:
            HANDLE m_handle;
        };

        // Mock logs (à remplacer par ton système centralisé)
        void LogInfo(const std::wstring& msg) {
            std::wcout << L"[SEC-INFO] " << msg << std::endl;
        }
        void LogWarn(const std::wstring& msg) {
            std::wcout << L"[SEC-WARN] " << msg << std::endl;
        }
        void LogError(const std::wstring& msg) {
            std::wcerr << L"[SEC-ERROR] " << msg << std::endl;
        }

        // =========================================================
        // Implémentation des Fonctions de Privilèges
        // =========================================================

        bool IsRunAsAdmin() {
            BOOL isMember = FALSE;
            PSID adminGroupSid = NULL;

            // Allocation du SID pour le groupe Administrateurs
            SID_IDENTIFIER_AUTHORITY ntAuthority = SECURITY_NT_AUTHORITY;

            if (!AllocateAndInitializeSid(
                &ntAuthority,
                2,
                SECURITY_BUILTIN_DOMAIN_RID,
                DOMAIN_ALIAS_RID_ADMINS,
                0, 0, 0, 0, 0, 0,
                &adminGroupSid))
            {
                LogError(L"Failed to initialize SID for Admin check.");
                return false;
            }

            // Vérification du token
            if (!CheckTokenMembership(NULL, adminGroupSid, &isMember)) {
                LogError(L"CheckTokenMembership failed.");
                isMember = FALSE;
            }

            FreeSid(adminGroupSid);

            return (isMember == TRUE);
        }

        bool EnablePrivilege(const wchar_t* privilegeName) {
            ScopedHandle hToken;

            // 1. Ouvrir le token du processus
            if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, hToken.address())) {
                LogError(L"OpenProcessToken failed during privilege adjustment.");
                return false;
            }

            // 2. Récupérer le LUID du privilège (identifiant local unique)
            LUID luid;
            if (!LookupPrivilegeValueW(NULL, privilegeName, &luid)) {
                LogError(std::wstring(L"LookupPrivilegeValue failed for: ") + privilegeName);
                return false;
            }

            // 3. Préparer la structure
            TOKEN_PRIVILEGES tp;
            tp.PrivilegeCount = 1;
            tp.Privileges[0].Luid = luid;
            tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

            // 4. Appliquer le changement
            if (!AdjustTokenPrivileges(hToken.get(), FALSE, &tp, sizeof(TOKEN_PRIVILEGES), NULL, NULL)) {
                LogError(std::wstring(L"AdjustTokenPrivileges failed for: ") + privilegeName);
                return false;
            }

            // IMPORTANT : AdjustTokenPrivileges peut retourner TRUE même s'il a échoué 
            // si on demandait plusieurs privilèges et que certains n'ont pas pu être mis.
            if (GetLastError() == ERROR_NOT_ALL_ASSIGNED) {
                LogError(std::wstring(L"Privilege not held by the process (Access Denied): ") + privilegeName);
                return false;
            }

            return true;
        }

        bool EnableCorePrivileges() {
            bool allGood = true;

            // SE_BACKUP_NAME : Lecture outrepassant les ACL (Vital pour NTUSER.DAT et fichiers lockés)
            if (!EnablePrivilege(SE_BACKUP_NAME)) {
                LogWarn(L"Failed to enable SeBackupPrivilege. Some files might be unreadable.");
                allGood = false;
            }

            // SE_RESTORE_NAME : Écriture outrepassant les ACL (Vital pour restauration et RegLoadKey)
            if (!EnablePrivilege(SE_RESTORE_NAME)) {
                LogWarn(L"Failed to enable SeRestorePrivilege. Registry operations might fail.");
                allGood = false;
            }

            // SE_DEBUG_NAME : Parfois nécessaire pour accéder aux process système (optionnel)
            if (!EnablePrivilege(SE_DEBUG_NAME)) {
                // On ne marque pas allGood à false car ce n'est pas toujours critique
                LogWarn(L"Failed to enable SeDebugPrivilege (Optional).");
            }

            if (allGood) {
                LogInfo(L"Core privileges enabled successfully.");
            }

            return allGood;
        }

        std::vector<PrivilegeState> GetCorePrivilegesState() {
            std::vector<PrivilegeState> states;

            // Liste des privilèges à auditer
            const std::vector<std::wstring> privilegesToCheck = {
                SE_BACKUP_NAME,
                SE_RESTORE_NAME,
                SE_DEBUG_NAME,
                SE_SECURITY_NAME, // Gestion des ACL (SACL)
                SE_TAKE_OWNERSHIP_NAME
            };

            ScopedHandle hToken;
            if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, hToken.address())) {
                LogError(L"Failed to open token for diagnostics.");
                return states;
            }

            // On doit récupérer tous les privilèges du token pour vérifier leur état actuel
            // GetTokenInformation demande une taille dynamique
            DWORD dwSize = 0;
            GetTokenInformation(hToken.get(), TokenPrivileges, NULL, 0, &dwSize);

            if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) {
                // Erreur bizarre ou token vide
                return states;
            }

            std::vector<BYTE> buffer(dwSize);
            PTOKEN_PRIVILEGES pTokenPrivileges = reinterpret_cast<PTOKEN_PRIVILEGES>(buffer.data());

            if (!GetTokenInformation(hToken.get(), TokenPrivileges, pTokenPrivileges, dwSize, &dwSize)) {
                LogError(L"GetTokenInformation failed.");
                return states;
            }

            // Pour chaque privilège qu'on veut surveiller
            for (const auto& name : privilegesToCheck) {
                PrivilegeState state;
                state.name = name;
                state.present = false;
                state.enabled = false;

                // Trouver le LUID correspondant au nom
                LUID luid;
                if (LookupPrivilegeValueW(NULL, name.c_str(), &luid)) {

                    // Chercher ce LUID dans la liste retournée par le token
                    for (DWORD i = 0; i < pTokenPrivileges->PrivilegeCount; i++) {
                        if (pTokenPrivileges->Privileges[i].Luid.LowPart == luid.LowPart &&
                            pTokenPrivileges->Privileges[i].Luid.HighPart == luid.HighPart) {

                            state.present = true;
                            if (pTokenPrivileges->Privileges[i].Attributes & SE_PRIVILEGE_ENABLED) {
                                state.enabled = true;
                            }
                            break;
                        }
                    }
                }

                states.push_back(state);
            }

            return states;
        }

    } // namespace OwSecurity
} // namespace MigrationTool
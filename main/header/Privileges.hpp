// ============================================================================
// Privileges.hpp
// Module de gestion des privilèges Windows
//
// Responsabilités:
// - Vérification des droits administrateur
// - Activation des privilèges système
// - Diagnostic des privilèges
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include <string>
#include <vector>

namespace MigrationTool {
    namespace OwSecurity {

        // =========================================================================
        // Structures
        // =========================================================================

        /// <summary>
        /// État d'un privilège système
        /// </summary>
        struct PrivilegeState {
            std::wstring name;      // Nom du privilège (ex: "SeBackupPrivilege")
            bool present = false;   // Le privilège est-il présent dans le token ?
            bool enabled = false;   // Le privilège est-il activé ?
        };

        // =========================================================================
        // Fonctions Publiques
        // =========================================================================

        /// <summary>
        /// Vérifie si le processus s'exécute avec des droits administrateur
        /// </summary>
        /// <returns>true si administrateur, false sinon</returns>
        bool IsRunAsAdmin();

        /// <summary>
        /// Active un privilège système par son nom
        /// </summary>
        /// <param name="privilegeName">Nom du privilège (ex: SE_BACKUP_NAME)</param>
        /// <returns>true si activation réussie, false sinon</returns>
        bool EnablePrivilege(const wchar_t* privilegeName);

        /// <summary>
        /// Active les privilèges essentiels pour la migration
        /// Cible: SE_BACKUP_NAME et SE_RESTORE_NAME
        /// </summary>
        /// <returns>true si au moins les privilèges critiques sont activés</returns>
        bool EnableCorePrivileges();

        /// <summary>
        /// Récupère l'état des privilèges système clés
        /// </summary>
        /// <returns>Vecteur contenant l'état de chaque privilège</returns>
        std::vector<PrivilegeState> GetCorePrivilegesState();

    } // namespace OwSecurity
} // namespace MigrationTool
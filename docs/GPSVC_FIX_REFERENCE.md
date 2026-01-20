# Guide de Résolution du Problème GPSVC (Group Policy Client Service)
**OpenWizz Profile Migration Tool - Documentation Technique**

## 📋 Table des Matières
1. [Comprendre le Problème](#comprendre-le-problème)
2. [Permissions NTFS Requises](#permissions-ntfs-requises)
3. [Structure de ProfileList dans le Registre](#structure-de-profilelist-dans-le-registre)
4. [Checklist de Vérification](#checklist-de-vérification)
5. [Fonction C# de Réparation](#fonction-c-de-réparation)

---

## 🔍 Comprendre le Problème

### Symptôme
```
Erreur lors de la connexion : "Le service Client de stratégie de groupe a échoué à la connexion (gpsvc)"
→ Déconnexion immédiate après tentative de login
```

### Causes Racines (par ordre de fréquence)

1. **Permissions NTFS incorrectes sur NTUSER.DAT** ⚠️ **CAUSE #1**
   - Le compte SYSTEM n'a pas accès en lecture/écriture
   - Le propriétaire du fichier n'est pas le bon utilisateur
   - Les ACLs héritées du dossier parent sont bloquées

2. **Attributs de fichier problématiques**
   - NTUSER.DAT marqué comme Hidden/System/ReadOnly
   - Ces attributs empêchent l'accès même avec les bonnes permissions

3. **Permissions insuffisantes pour Interactive/Authenticated Users**
   - Ces groupes doivent avoir au minimum READ+EXECUTE sur le profil
   - Sans eux : échec de l'initialisation de session

4. **SID mal configuré dans ProfileList**
   - Le chemin ProfileImagePath pointe vers un mauvais dossier
   - Le SID dans le registre ne correspond pas à l'utilisateur actuel

5. **ACLs internes du registre (dans NTUSER.DAT)**
   - Les clés à l'intérieur du fichier NTUSER.DAT contiennent des références au vieux SID
   - Le registre refuse de charger le hive car les ACLs internes sont invalides

---

## 🔒 Permissions NTFS Requises

### Pour le Dossier Utilisateur (`C:\Users\NomUtilisateur`)

| Principal de Sécurité | Type | Permissions | Héritage | Obligatoire |
|----------------------|------|-------------|----------|-------------|
| **SYSTEM** | Compte | **Full Control** | Conteneur + Objets | ✅ CRITIQUE |
| **Administrators** | Groupe | **Full Control** | Conteneur + Objets | ✅ CRITIQUE |
| **UtilisateurCible** (SID) | Compte | **Full Control** | Conteneur + Objets | ✅ CRITIQUE |
| **INTERACTIVE** (S-1-5-4) | Groupe Well-Known | **Read & Execute** | Conteneur + Objets | ✅ CRITIQUE |
| **Authenticated Users** (S-1-5-11) | Groupe Well-Known | **Read & Execute** | Conteneur + Objets | ✅ CRITIQUE |
| **ALL APPLICATION PACKAGES** (S-1-15-2-1) | Groupe Well-Known | **Read & Execute** | Conteneur + Objets | ✅ **CRITIQUE Win10/11** |

⚠️ **IMPORTANT** : Le 6ème SID **ALL APPLICATION PACKAGES** est **obligatoire pour Windows 10/11** !  
Sans lui, les applications UWP (Menu Démarrer, Paramètres, Photos, Calculatrice, etc.) ne fonctionneront pas.

### Flags d'Héritage
```cpp
CONTAINER_INHERIT_ACE   // Les sous-dossiers héritent
OBJECT_INHERIT_ACE      // Les fichiers héritent
```

### Pour NTUSER.DAT (Fichier Critique)

| Principal | Permissions | Héritage | Notes |
|-----------|-------------|----------|-------|
| **SYSTEM** | Full Control | Aucun (fichier) | **Accès direct requis pour GPSVC** |
| **Administrators** | Full Control | Aucun | Permet la maintenance |
| **UtilisateurCible** | Full Control | Aucun | Propriétaire du profil |
| **INTERACTIVE** | Read & Execute | Aucun | Requis pour le chargement du hive |
| **Authenticated Users** | Read & Execute | Aucun | Requis pour le chargement du hive |
| **ALL APPLICATION PACKAGES** | Read & Execute | Aucun | **Requis pour UWP Win10/11** |

### Propriétaire (Owner)
```
Le propriétaire DOIT être : SID de l'utilisateur cible
❌ Pas "Administrators"
❌ Pas "SYSTEM"
✅ Le SID spécifique de l'utilisateur (ex: S-1-5-21-xxx-xxx-xxx-1001)
```

### Flags de Protection DACL
```cpp
PROTECTED_DACL_SECURITY_INFORMATION  // Empêche l'héritage depuis le parent
```
⚠️ Important : Le dossier racine du profil doit avoir cette protection pour éviter l'héritage de permissions incorrectes depuis C:\Users.

---

## 📂 Structure de ProfileList dans le Registre

### Emplacement Clé
```
HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList\<SID>
```

### Valeurs Obligatoires

| Nom de Valeur | Type | Description | Exemple |
|---------------|------|-------------|---------|
| **ProfileImagePath** | REG_SZ | Chemin complet vers le profil | `C:\Users\JohnDoe` |
| **Flags** | REG_DWORD | État du profil | `0x00000000` (normal) |
| **State** | REG_DWORD | État de chargement | `0x00000000` (non chargé) |
| **RefCount** | REG_DWORD | Nombre de références | `0x00000000` |
| **RunLogonScriptSync** | REG_DWORD | Exécution synchrone | `0x00000000` |

### Valeurs Flags Importantes

| Valeur | Signification | Action Requise |
|--------|---------------|----------------|
| `0x00000000` | Profil normal | ✅ OK |
| `0x00000001` | Profil temporaire | ❌ Supprimer la valeur ou forcer à 0 |
| `0x00000002` | Profil obligatoire | ⚠️ Vérifier si intentionnel |
| `0x00000008` | Profil en cours de suppression | ❌ Recréer l'entrée |

### Exemple d'Entrée Correcte
```reg
[HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList\S-1-5-21-123456789-123456789-123456789-1001]
"ProfileImagePath"="C:\\Users\\JohnDoe"
"Flags"=dword:00000000
"State"=dword:00000000
"RefCount"=dword:00000000
"FullProfile"=dword:00000001
"LocalProfileLoadTimeLow"=dword:00000000
"LocalProfileLoadTimeHigh"=dword:00000000
```

---

## ✅ Checklist de Vérification Post-Import

### 1. Vérification du Système de Fichiers

```powershell
# Vérifier que le dossier existe
Test-Path "C:\Users\NomUtilisateur"

# Vérifier le propriétaire
Get-Acl "C:\Users\NomUtilisateur" | Select-Object Owner

# Vérifier les permissions
Get-Acl "C:\Users\NomUtilisateur" | Select-Object -ExpandProperty Access

# Vérifier NTUSER.DAT
Get-Item "C:\Users\NomUtilisateur\NTUSER.DAT" -Force
Get-Acl "C:\Users\NomUtilisateur\NTUSER.DAT" | Select-Object -ExpandProperty Access
```

### 2. Vérification du Registre ProfileList

```powershell
# Obtenir le SID de l'utilisateur
$user = New-Object System.Security.Principal.NTAccount("NomUtilisateur")
$sid = $user.Translate([System.Security.Principal.SecurityIdentifier]).Value

# Vérifier l'entrée ProfileList
$profilePath = "HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList\$sid"
Test-Path $profilePath

# Vérifier les valeurs
Get-ItemProperty -Path $profilePath | Select-Object ProfileImagePath, Flags, State, RefCount
```

### 3. Checklist Détaillée

- [ ] **Dossier Utilisateur**
  - [ ] Le dossier `C:\Users\NomUtilisateur` existe
  - [ ] Le propriétaire est le SID de l'utilisateur
  - [ ] SYSTEM a Full Control
  - [ ] Administrators a Full Control
  - [ ] L'utilisateur a Full Control
  - [ ] INTERACTIVE a Read & Execute
  - [ ] Authenticated Users a Read & Execute

- [ ] **NTUSER.DAT**
  - [ ] Le fichier existe
  - [ ] Attributs Hidden/System/ReadOnly sont DÉSACTIVÉS
  - [ ] Propriétaire = SID utilisateur
  - [ ] SYSTEM a Full Control
  - [ ] L'utilisateur a Full Control
  - [ ] Taille > 0 octets (non corrompu)

- [ ] **Registre ProfileList**
  - [ ] Clé existe : `HKLM\...\ProfileList\<SID>`
  - [ ] `ProfileImagePath` = chemin correct
  - [ ] `Flags` = 0 (pas de profil temporaire)
  - [ ] `State` = 0 (non chargé)
  - [ ] `RefCount` = 0

- [ ] **ACLs Internes du Registre**
  - [ ] Le hive NTUSER.DAT monte sans erreur avec `reg load`
  - [ ] Les clés racines (`Software`, `Environment`, etc.) sont accessibles
  - [ ] Aucune référence au vieux SID dans les permissions internes

---

## 🔧 Fonction C# de Réparation

Voici une fonction C# autonome que vous pouvez intégrer dans votre projet pour réparer les permissions après import :

```csharp
using System;
using System.IO;
using System.Security.AccessControl;
using System.Security.Principal;
using Microsoft.Win32;

namespace OpenWizz.ProfileRepair
{
    /// <summary>
    /// Répare les permissions NTFS et le registre ProfileList pour un profil importé
    /// Résout le problème GPSVC (Group Policy Client Service failed)
    /// </summary>
    public class ProfileSecurityRepairer
    {
        /// <summary>
        /// Répare complètement le profil d'un utilisateur
        /// </summary>
        /// <param name="username">Nom d'utilisateur (ex: "JohnDoe")</param>
        /// <param name="profilePath">Chemin vers le profil (ex: "C:\Users\JohnDoe")</param>
        /// <returns>True si la réparation a réussi</returns>
        public static bool RepairProfileAfterImport(string username, string profilePath)
        {
            if (string.IsNullOrWhiteSpace(username) || string.IsNullOrWhiteSpace(profilePath))
            {
                Console.WriteLine("❌ Username ou profilePath est vide");
                return false;
            }

            if (!Directory.Exists(profilePath))
            {
                Console.WriteLine($"❌ Le dossier {profilePath} n'existe pas");
                return false;
            }

            Console.WriteLine($"🔧 Réparation du profil pour : {username}");
            Console.WriteLine($"📂 Chemin : {profilePath}");

            try
            {
                // Étape 1 : Résoudre les SIDs nécessaires
                var userSid = GetUserSid(username);
                var systemSid = new SecurityIdentifier(WellKnownSidType.LocalSystemSid, null);
                var adminsSid = new SecurityIdentifier(WellKnownSidType.BuiltinAdministratorsSid, null);
                var interactiveSid = new SecurityIdentifier(WellKnownSidType.InteractiveSid, null);
                var authenticatedUsersSid = new SecurityIdentifier(WellKnownSidType.AuthenticatedUserSid, null);

                if (userSid == null)
                {
                    Console.WriteLine($"❌ Impossible de résoudre le SID pour {username}");
                    return false;
                }

                Console.WriteLine($"✅ SID utilisateur : {userSid.Value}");

                // Étape 2 : Réparer le dossier racine
                Console.WriteLine("🔧 Étape 1/4 : Réparation du dossier racine...");
                RepairFolderSecurity(profilePath, userSid, systemSid, adminsSid, 
                    interactiveSid, authenticatedUsersSid, isRootFolder: true);

                // Étape 3 : Réparer NTUSER.DAT
                Console.WriteLine("🔧 Étape 2/4 : Réparation de NTUSER.DAT...");
                string ntuserPath = Path.Combine(profilePath, "NTUSER.DAT");
                if (File.Exists(ntuserPath))
                {
                    RepairNtuserDat(ntuserPath, userSid, systemSid, adminsSid, 
                        interactiveSid, authenticatedUsersSid);
                }
                else
                {
                    Console.WriteLine("⚠️  NTUSER.DAT introuvable - étape ignorée");
                }

                // Étape 4 : Réparer les sous-dossiers (AppData, etc.)
                Console.WriteLine("🔧 Étape 3/4 : Réparation des sous-dossiers...");
                RepairSubfolders(profilePath, userSid, systemSid, adminsSid, 
                    interactiveSid, authenticatedUsersSid);

                // Étape 5 : Vérifier/Réparer ProfileList dans le registre
                Console.WriteLine("🔧 Étape 4/4 : Vérification du registre ProfileList...");
                VerifyProfileListRegistry(username, profilePath, userSid);

                Console.WriteLine("✅ Réparation terminée avec succès");
                return true;
            }
            catch (Exception ex)
            {
                Console.WriteLine($"❌ Erreur lors de la réparation : {ex.Message}");
                Console.WriteLine($"Stack trace : {ex.StackTrace}");
                return false;
            }
        }

        /// <summary>
        /// Répare les ACLs d'un dossier
        /// </summary>
        private static void RepairFolderSecurity(string folderPath, 
            SecurityIdentifier userSid, SecurityIdentifier systemSid, 
            SecurityIdentifier adminsSid, SecurityIdentifier interactiveSid,
            SecurityIdentifier authenticatedUsersSid, bool isRootFolder)
        {
            var dirInfo = new DirectoryInfo(folderPath);
            var dirSecurity = new DirectorySecurity();

            // Définir le propriétaire
            dirSecurity.SetOwner(userSid);

            // Désactiver l'héritage pour le dossier racine
            if (isRootFolder)
            {
                dirSecurity.SetAccessRuleProtection(true, false);
            }

            // Flags d'héritage pour les dossiers
            var inheritanceFlags = InheritanceFlags.ContainerInherit | InheritanceFlags.ObjectInherit;
            var propagationFlags = PropagationFlags.None;

            // Ajouter les ACEs (Access Control Entries)
            // 1. Utilisateur - Full Control
            dirSecurity.AddAccessRule(new FileSystemAccessRule(
                userSid,
                FileSystemRights.FullControl,
                inheritanceFlags,
                propagationFlags,
                AccessControlType.Allow));

            // 2. SYSTEM - Full Control (CRITIQUE pour GPSVC)
            dirSecurity.AddAccessRule(new FileSystemAccessRule(
                systemSid,
                FileSystemRights.FullControl,
                inheritanceFlags,
                propagationFlags,
                AccessControlType.Allow));

            // 3. Administrators - Full Control
            dirSecurity.AddAccessRule(new FileSystemAccessRule(
                adminsSid,
                FileSystemRights.FullControl,
                inheritanceFlags,
                propagationFlags,
                AccessControlType.Allow));

            // 4. INTERACTIVE - Read & Execute (CRITIQUE pour login)
            dirSecurity.AddAccessRule(new FileSystemAccessRule(
                interactiveSid,
                FileSystemRights.ReadAndExecute,
                inheritanceFlags,
                propagationFlags,
                AccessControlType.Allow));

            // 5. Authenticated Users - Read & Execute (CRITIQUE pour login)
            dirSecurity.AddAccessRule(new FileSystemAccessRule(
                authenticatedUsersSid,
                FileSystemRights.ReadAndExecute,
                inheritanceFlags,
                propagationFlags,
                AccessControlType.Allow));

            // Appliquer les permissions
            dirInfo.SetAccessControl(dirSecurity);
            Console.WriteLine($"  ✅ Permissions appliquées : {folderPath}");
        }

        /// <summary>
        /// Répare NTUSER.DAT avec les permissions correctes
        /// </summary>
        private static void RepairNtuserDat(string ntuserPath,
            SecurityIdentifier userSid, SecurityIdentifier systemSid,
            SecurityIdentifier adminsSid, SecurityIdentifier interactiveSid,
            SecurityIdentifier authenticatedUsersSid)
        {
            var fileInfo = new FileInfo(ntuserPath);

            // Étape 1 : Retirer les attributs problématiques
            var attrs = fileInfo.Attributes;
            if ((attrs & FileAttributes.Hidden) != 0 || 
                (attrs & FileAttributes.System) != 0 || 
                (attrs & FileAttributes.ReadOnly) != 0)
            {
                fileInfo.Attributes = FileAttributes.Normal;
                Console.WriteLine("  ✅ Attributs Hidden/System/ReadOnly retirés");
            }

            // Étape 2 : Appliquer les ACLs
            var fileSecurity = new FileSecurity();
            fileSecurity.SetOwner(userSid);
            fileSecurity.SetAccessRuleProtection(true, false); // Pas d'héritage

            // Pas de flags d'héritage pour les fichiers
            var inheritanceFlags = InheritanceFlags.None;
            var propagationFlags = PropagationFlags.None;

            // Full Control pour User, SYSTEM, Admins
            fileSecurity.AddAccessRule(new FileSystemAccessRule(
                userSid, FileSystemRights.FullControl, AccessControlType.Allow));
            fileSecurity.AddAccessRule(new FileSystemAccessRule(
                systemSid, FileSystemRights.FullControl, AccessControlType.Allow));
            fileSecurity.AddAccessRule(new FileSystemAccessRule(
                adminsSid, FileSystemRights.FullControl, AccessControlType.Allow));

            // Read & Execute pour Interactive et Authenticated Users
            fileSecurity.AddAccessRule(new FileSystemAccessRule(
                interactiveSid, FileSystemRights.ReadAndExecute, AccessControlType.Allow));
            fileSecurity.AddAccessRule(new FileSystemAccessRule(
                authenticatedUsersSid, FileSystemRights.ReadAndExecute, AccessControlType.Allow));

            fileInfo.SetAccessControl(fileSecurity);
            Console.WriteLine($"  ✅ NTUSER.DAT réparé : {ntuserPath}");
        }

        /// <summary>
        /// Répare les sous-dossiers importants (AppData, etc.)
        /// </summary>
        private static void RepairSubfolders(string profilePath,
            SecurityIdentifier userSid, SecurityIdentifier systemSid,
            SecurityIdentifier adminsSid, SecurityIdentifier interactiveSid,
            SecurityIdentifier authenticatedUsersSid)
        {
            string[] criticalFolders = {
                "AppData",
                "AppData\\Local",
                "AppData\\Roaming",
                "AppData\\LocalLow",
                "Desktop",
                "Documents"
            };

            foreach (var folder in criticalFolders)
            {
                string fullPath = Path.Combine(profilePath, folder);
                if (Directory.Exists(fullPath))
                {
                    RepairFolderSecurity(fullPath, userSid, systemSid, adminsSid,
                        interactiveSid, authenticatedUsersSid, isRootFolder: false);
                }
            }
        }

        /// <summary>
        /// Vérifie et répare l'entrée ProfileList dans le registre
        /// </summary>
        private static void VerifyProfileListRegistry(string username, 
            string profilePath, SecurityIdentifier userSid)
        {
            string profileListPath = $@"SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList\{userSid.Value}";

            try
            {
                using (var key = Registry.LocalMachine.OpenSubKey(profileListPath, writable: true))
                {
                    if (key == null)
                    {
                        Console.WriteLine($"  ⚠️  Clé ProfileList introuvable : {profileListPath}");
                        Console.WriteLine("     → L'utilisateur devra peut-être se reconnecter pour créer le profil");
                        return;
                    }

                    // Vérifier/Corriger ProfileImagePath
                    var currentPath = key.GetValue("ProfileImagePath") as string;
                    if (currentPath != profilePath)
                    {
                        key.SetValue("ProfileImagePath", profilePath, RegistryValueKind.String);
                        Console.WriteLine($"  ✅ ProfileImagePath corrigé : {profilePath}");
                    }

                    // Vérifier/Corriger Flags (doit être 0 pour un profil normal)
                    var flags = key.GetValue("Flags");
                    if (flags != null && (int)flags != 0)
                    {
                        key.SetValue("Flags", 0, RegistryValueKind.DWord);
                        Console.WriteLine("  ✅ Flags corrigé à 0 (profil normal)");
                    }

                    // Vérifier State (doit être 0 si non chargé)
                    var state = key.GetValue("State");
                    if (state != null && (int)state != 0)
                    {
                        key.SetValue("State", 0, RegistryValueKind.DWord);
                        Console.WriteLine("  ✅ State corrigé à 0");
                    }

                    // Vérifier RefCount (doit être 0 si non utilisé)
                    var refCount = key.GetValue("RefCount");
                    if (refCount != null && (int)refCount != 0)
                    {
                        key.SetValue("RefCount", 0, RegistryValueKind.DWord);
                        Console.WriteLine("  ✅ RefCount corrigé à 0");
                    }

                    Console.WriteLine("  ✅ Registre ProfileList vérifié et corrigé");
                }
            }
            catch (Exception ex)
            {
                Console.WriteLine($"  ⚠️  Erreur lors de la vérification du registre : {ex.Message}");
            }
        }

        /// <summary>
        /// Résout le SID d'un utilisateur à partir de son nom
        /// </summary>
        private static SecurityIdentifier GetUserSid(string username)
        {
            try
            {
                var account = new NTAccount(username);
                return (SecurityIdentifier)account.Translate(typeof(SecurityIdentifier));
            }
            catch
            {
                return null;
            }
        }
    }
}
```

### Utilisation de la Fonction C#

```csharp
// Exemple d'utilisation
bool success = ProfileSecurityRepairer.RepairProfileAfterImport(
    username: "JohnDoe",
    profilePath: @"C:\Users\JohnDoe"
);

if (success)
{
    Console.WriteLine("✅ Le profil a été réparé. L'utilisateur peut maintenant se connecter.");
}
else
{
    Console.WriteLine("❌ Échec de la réparation. Vérifiez les logs.");
}
```

---

## 🔍 Diagnostic Avancé

### Commandes PowerShell pour Diagnostiquer

```powershell
# Script de diagnostic complet
$username = "JohnDoe"
$user = New-Object System.Security.Principal.NTAccount($username)
$sid = $user.Translate([System.Security.Principal.SecurityIdentifier]).Value
$profilePath = "C:\Users\$username"

Write-Host "=== DIAGNOSTIC PROFIL ===" -ForegroundColor Cyan
Write-Host "Utilisateur : $username"
Write-Host "SID : $sid"
Write-Host "Chemin : $profilePath"
Write-Host ""

# 1. Vérifier le dossier
Write-Host "1. DOSSIER UTILISATEUR" -ForegroundColor Yellow
if (Test-Path $profilePath) {
    Write-Host "  ✅ Dossier existe" -ForegroundColor Green
    
    $acl = Get-Acl $profilePath
    Write-Host "  Propriétaire : $($acl.Owner)"
    Write-Host "  Permissions :"
    $acl.Access | ForEach-Object {
        Write-Host "    - $($_.IdentityReference): $($_.FileSystemRights)"
    }
} else {
    Write-Host "  ❌ Dossier introuvable" -ForegroundColor Red
}

# 2. Vérifier NTUSER.DAT
Write-Host "`n2. NTUSER.DAT" -ForegroundColor Yellow
$ntuserPath = Join-Path $profilePath "NTUSER.DAT"
if (Test-Path $ntuserPath) {
    $ntuserItem = Get-Item $ntuserPath -Force
    Write-Host "  ✅ Fichier existe" -ForegroundColor Green
    Write-Host "  Taille : $($ntuserItem.Length) octets"
    Write-Host "  Attributs : $($ntuserItem.Attributes)"
    
    $ntuserAcl = Get-Acl $ntuserPath
    Write-Host "  Propriétaire : $($ntuserAcl.Owner)"
    Write-Host "  Permissions :"
    $ntuserAcl.Access | ForEach-Object {
        Write-Host "    - $($_.IdentityReference): $($_.FileSystemRights)"
    }
} else {
    Write-Host "  ❌ NTUSER.DAT introuvable" -ForegroundColor Red
}

# 3. Vérifier le registre ProfileList
Write-Host "`n3. REGISTRE PROFILELIST" -ForegroundColor Yellow
$regPath = "HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList\$sid"
if (Test-Path $regPath) {
    Write-Host "  ✅ Clé existe" -ForegroundColor Green
    $regValues = Get-ItemProperty -Path $regPath
    Write-Host "  ProfileImagePath : $($regValues.ProfileImagePath)"
    Write-Host "  Flags : $($regValues.Flags)"
    Write-Host "  State : $($regValues.State)"
    Write-Host "  RefCount : $($regValues.RefCount)"
} else {
    Write-Host "  ❌ Clé ProfileList introuvable" -ForegroundColor Red
}

Write-Host "`n=== FIN DU DIAGNOSTIC ===" -ForegroundColor Cyan
```

---

## 📚 Références

### Documentation Microsoft
- [User Profiles](https://docs.microsoft.com/en-us/windows/win32/shell/user-profiles)
- [Security Identifiers (SIDs)](https://docs.microsoft.com/en-us/windows-server/identity/ad-ds/manage/understand-security-identifiers)
- [Group Policy Client Service](https://docs.microsoft.com/en-us/windows/client-management/group-policy-overview)

### SIDs Well-Known
```
S-1-5-18 = SYSTEM (LocalSystem)
S-1-5-32-544 = Administrators
S-1-5-4 = INTERACTIVE
S-1-5-11 = Authenticated Users
S-1-5-21-xxx-xxx-xxx-RID = User SID (unique par domaine)
```

### Codes d'Erreur Courants
```
ERROR_LOGON_TYPE_NOT_GRANTED (0x569) = Droits de connexion insuffisants
ERROR_PROFILE_LOAD_FAILED (0x80090302) = Échec du chargement du profil
ERROR_ACCESS_DENIED (0x5) = Accès refusé (permissions)
```

---

## ⚡ Résumé des Actions Clés

1. **Toujours mettre SYSTEM en Full Control** → Requis pour GPSVC
2. **Toujours ajouter INTERACTIVE et Authenticated Users** → Requis pour le login
3. **Toujours ajouter ALL APPLICATION PACKAGES** → **Requis pour Windows 10/11 (UWP apps)**
4. **Définir le bon propriétaire (SID utilisateur)** → Évite les conflits
5. **Retirer Hidden/System/ReadOnly de NTUSER.DAT** → Permet l'accès
6. **Vérifier ProfileList dans le registre** → Le chemin doit correspondre
7. **Protéger la DACL racine (no inheritance)** → Évite les permissions héritées incorrectes

⚠️ **Sans ALL APPLICATION PACKAGES, les symptômes suivants apparaîtront sur Windows 10/11** :
- Menu Démarrer ne s'ouvre pas ou reste vide
- Barre de recherche Windows non fonctionnelle
- Applications Paramètres, Photos, Calculatrice refusent de démarrer
- Error dans Event Viewer : `Access Denied` pour les packages UWP

---

**Document créé pour OpenWizz Profile Migration Tool**  
**Dernière mise à jour : 2025**

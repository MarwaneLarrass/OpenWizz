# Intégration de la Réparation GPSVC dans OpenWizz

## Vue d'ensemble

Ce document explique comment votre système **ProfileSecurityManager** existant résout déjà le problème GPSVC, et comment l'utiliser correctement.

---

## ✅ Votre Code Actuel (Analyse)

### 1. Vous avez déjà la bonne architecture !

Votre fichier `ProfileSecurityManager.cpp` implémente **TOUTES** les meilleures pratiques :

#### ✅ Permissions Trinity ACL
```cpp
// BuildTrinityAcl() ajoute déjà les 5 principaux requis :
ea[0] = User - Full Control
ea[1] = SYSTEM - Full Control        ← CRITIQUE pour GPSVC
ea[2] = Administrators - Full Control
ea[3] = Interactive - Read/Execute    ← CRITIQUE pour login
ea[4] = Authenticated Users - R/X     ← CRITIQUE pour login
```

#### ✅ Gestion des attributs de fichiers
```cpp
FileAttributeGuard  // RAII pour retirer Hidden/System/ReadOnly
```

#### ✅ Réparation des fichiers critiques
```cpp
static constexpr std::array CRITICAL_FILES = {
    L"NTUSER.DAT",
    L"NTUSER.DAT.LOG",
    L"NTUSER.DAT.LOG1",
    L"NTUSER.DAT.LOG2",
    // ... 11 fichiers critiques
};
```

#### ✅ Réparation des ACLs internes du registre
```cpp
RepairInternalRegistryACLs()  // Monte le hive et corrige les vieux SIDs
```

---

## 🔧 Comment Utiliser votre Code Existant

### Scénario 1 : Après un Import Complet

Dans votre code d'import, appelez simplement :

```cpp
#include "../header/ProfileSecurityManager.hpp"

// Après avoir copié les fichiers du profil...
ProfileSecurityOptions options{};
options.takeOwnership = true;
options.setFullControl = true;
options.ensureSystemAccess = true;     // CRITIQUE pour GPSVC
options.ensureAdminAccess = true;
options.protectDacl = true;
options.repairNtuserDat = true;        // CRITIQUE
options.restoreFileAttributes = true;

auto result = ProfileSecurityManager::ApplyProfileSecurity(
    profilePath,    // ex: L"C:\\Users\\JohnDoe"
    username,       // ex: L"JohnDoe"
    options
);

if (!result.success) {
    logger->Error(L"ACL repair failed: " + result.lastErrorMessage);
    // Gérer l'erreur...
}
```

### Scénario 2 : Réparation Rapide (NTUSER.DAT seulement)

Si vous voulez juste réparer les fichiers critiques sans tout refaire :

```cpp
auto result = ProfileSecurityManager::RepairNtuserDat(
    L"C:\\Users\\JohnDoe",
    L"JohnDoe"
);
```

### Scénario 3 : Prise de Propriété Uniquement

```cpp
auto result = ProfileSecurityManager::TakeProfileOwnership(
    L"C:\\Users\\JohnDoe",
    L"JohnDoe"
);
```

---

## 📋 Checklist d'Intégration

### Dans votre Code d'Import Principal

**Fichier à modifier :** `dll\CoreApiExports_ImportExport.cpp`

Votre fonction `PerformPostImportACLRepair()` appelle déjà :
```cpp
int32_t repairResult = RepairProfileACLs_Nuclear_Simple(
    realProfilePath.c_str(), 
    destinationUser
);
```

✅ **C'EST DÉJÀ BON !** Mais vérifiez que cette fonction utilise bien `ProfileSecurityManager`.

#### Vérification Recommandée

Ouvrez `dll\CoreApiExports_Security.cpp` et cherchez `RepairProfileACLs_Nuclear_Simple`.  
Assurez-vous qu'elle appelle :

```cpp
ProfileSecurityOptions options{};
options.takeOwnership = true;
options.ensureSystemAccess = true;      // MUST BE TRUE
options.repairNtuserDat = true;         // MUST BE TRUE

return ProfileSecurityManager::ApplyProfileSecurity(
    profilePath, 
    targetUsername, 
    options
).success ? 1 : 0;
```

---

## 🚨 Points d'Attention Critiques

### 1. Timing de l'Appel

❌ **Mauvais :** Appeler la réparation ACL AVANT la copie des fichiers
✅ **Bon :** Appeler APRÈS la copie complète du profil

```cpp
// 1. Copier les fichiers
CopyProfileFiles(source, destination);

// 2. Créer l'utilisateur si nécessaire
CreateLocalUser(username, password);

// 3. PUIS réparer les ACLs
ProfileSecurityManager::ApplyProfileSecurity(...);
```

### 2. Retry Logic pour les Nouveaux Utilisateurs

Votre code utilise déjà `WaitForUserSid()` avec retry :
```cpp
UniqueLocalPtr userSid(
    WaitForUserSid(username.c_str(), 10, 100),  // 10 tentatives, 100ms
    LocalMemoryDeleter{}
);
```

✅ **C'est parfait !** Le délai permet au SAM de committer le nouvel utilisateur.

### 3. Gestion du Registre ProfileList

Votre code lit déjà `ProfileImagePath` depuis le registre :
```cpp
std::wstring regKeyPath = 
    L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList\\" + sidString;
```

#### Amélioration Suggérée

Ajoutez une vérification après l'import :

```cpp
// Dans CoreApiExports_ImportExport.cpp, après RepairProfileACLs_Nuclear_Simple

// Vérifier que ProfileList pointe vers le bon chemin
HKEY hKey = nullptr;
LONG result = RegOpenKeyExW(
    HKEY_LOCAL_MACHINE, 
    regKeyPath.c_str(), 
    0, 
    KEY_READ | KEY_WRITE, 
    &hKey
);

if (result == ERROR_SUCCESS) {
    // Vérifier/Corriger Flags
    DWORD flags = 0;
    DWORD size = sizeof(flags);
    if (RegQueryValueExW(hKey, L"Flags", nullptr, nullptr, 
                        (LPBYTE)&flags, &size) == ERROR_SUCCESS) {
        if (flags != 0) {
            // Corriger : Flags doit être 0 pour un profil normal
            flags = 0;
            RegSetValueExW(hKey, L"Flags", 0, REG_DWORD, 
                          (LPBYTE)&flags, sizeof(flags));
        }
    }
    
    RegCloseKey(hKey);
}
```

---

## 🔍 Diagnostic : Comment Vérifier que ça Marche

### Test 1 : Vérifier les Permissions

Après l'import, exécutez dans PowerShell :

```powershell
$username = "JohnDoe"
$profilePath = "C:\Users\$username"

# Vérifier le propriétaire
$acl = Get-Acl $profilePath
Write-Host "Propriétaire: $($acl.Owner)"

# Vérifier les permissions
$acl.Access | Where-Object { 
    $_.IdentityReference -match "SYSTEM|Administrators|INTERACTIVE|Authenticated Users|$username" 
} | Format-Table IdentityReference, FileSystemRights
```

**Résultat attendu :**
```
IdentityReference           FileSystemRights
-----------------           ----------------
NT AUTHORITY\SYSTEM         FullControl
BUILTIN\Administrators      FullControl
JohnDoe                     FullControl
NT AUTHORITY\INTERACTIVE    ReadAndExecute
NT AUTHORITY\Authenticated Users ReadAndExecute
```

### Test 2 : Vérifier NTUSER.DAT

```powershell
$ntuserPath = "C:\Users\JohnDoe\NTUSER.DAT"

# Attributs
$file = Get-Item $ntuserPath -Force
Write-Host "Attributs: $($file.Attributes)"
# Doit être "Archive" ou "Normal" (PAS "Hidden, System")

# Permissions
$acl = Get-Acl $ntuserPath
$acl.Access | Format-Table IdentityReference, FileSystemRights
```

### Test 3 : Vérifier ProfileList

```powershell
$user = New-Object System.Security.Principal.NTAccount("JohnDoe")
$sid = $user.Translate([System.Security.Principal.SecurityIdentifier]).Value

$regPath = "HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList\$sid"
Get-ItemProperty -Path $regPath | Select-Object ProfileImagePath, Flags, State
```

**Résultat attendu :**
```
ProfileImagePath    : C:\Users\JohnDoe
Flags              : 0
State              : 0
```

---

## 🐛 Dépannage

### Problème : "User SID not found after retries"

**Cause :** Le compte utilisateur n'est pas encore dans le SAM.

**Solution :**
1. Vérifiez que `CreateLocalUser()` se termine avec succès
2. Augmentez le délai dans `WaitForUserSid()` :
```cpp
UniqueLocalPtr userSid(
    WaitForUserSid(username.c_str(), 20, 200),  // Plus de tentatives
    LocalMemoryDeleter{}
);
```

### Problème : "SetNamedSecurityInfo failed: Access Denied"

**Cause :** Privilèges insuffisants ou fichier verrouillé.

**Solution :**
1. Vérifiez que `EnableSecurityPrivileges()` est appelé
2. Vérifiez qu'aucun processus ne verrouille NTUSER.DAT :
```powershell
# Vérifier si le hive est monté
reg query HKU
# Si vous voyez le SID de l'utilisateur, le hive est chargé → déchargez-le
```

### Problème : GPSVC échoue encore après réparation

**Diagnostic avancé :**

1. **Vérifier les Event Logs :**
```
Applications and Services Logs > 
  Microsoft > Windows > GroupPolicy > Operational
```

2. **Activer le debug GPSVC :**
```powershell
reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Diagnostics" /v GPSvcDebugLevel /t REG_DWORD /d 0x00030002 /f
```

3. **Vérifier les ACLs internes du registre :**
```powershell
# Monter le hive temporairement
reg load HKU\TempHive "C:\Users\JohnDoe\NTUSER.DAT"

# Vérifier les permissions sur la clé racine
Get-Acl "Registry::HKU\TempHive" | Select-Object -ExpandProperty Access

# Démonter
reg unload HKU\TempHive
```

---

## 📚 Références de Code

### Fichiers Clés de votre Projet

| Fichier | Rôle | Utilisation |
|---------|------|-------------|
| `ProfileSecurityManager.cpp` | **Principal** | Toutes les opérations de sécurité |
| `SecurityUtils.cpp` | Helpers | SIDs, ACLs, FileAttributeGuard |
| `CoreApiExports_ImportExport.cpp` | Point d'entrée | Appelle la réparation post-import |
| `CoreApiExports_Security.cpp` | Wrapper export | `RepairProfileACLs_Nuclear_Simple()` |

### Fonctions Clés

```cpp
// Réparation complète (RECOMMANDÉ)
ProfileSecurityManager::ApplyProfileSecurity()

// Réparation ciblée
ProfileSecurityManager::RepairNtuserDat()
ProfileSecurityManager::TakeProfileOwnership()

// Helpers
Security::BuildTrinityAcl()           // Construit l'ACL avec les 5 principaux
Security::WaitForUserSid()            // Résout le SID avec retry
Security::FileAttributeGuard          // RAII pour attributs de fichier
Security::ApplySecurityToPath()       // Applique ACL + propriétaire
```

---

## ✅ Checklist Finale d'Intégration

- [x] **CRITIQUE** : `RepairProfileACLs_Nuclear` ajoute maintenant les 5 SIDs requis (User, SYSTEM, Admins, Interactive, AuthUsers)
- [x] **CRITIQUE** : Les attributs Hidden/System de NTUSER.DAT ne sont plus restaurés après réparation
- [x] **CRITIQUE** : `VerifyProfileListRegistry()` est appelée automatiquement après `RepairProfileACLs_Nuclear_Simple()`
- [ ] `ApplyProfileSecurity()` est appelé après chaque import (optionnel - la réparation Nuclear suffit)
- [ ] L'option `ensureSystemAccess = true` est activée (si vous utilisez ProfileSecurityManager)
- [ ] L'option `repairNtuserDat = true` est activée (si vous utilisez ProfileSecurityManager)
- [ ] `WaitForUserSid()` a au moins 10 tentatives (déjà fait : 10 retries, 100ms)
- [ ] Le registre ProfileList est vérifié après import (maintenant automatique)
- [ ] Les tests passent sur Windows 10 et Windows 11
- [ ] Les Event Logs ne montrent plus d'erreurs GPSVC
- [ ] L'utilisateur peut se connecter sans déconnexion immédiate

---

## 🔧 Corrections Appliquées (2025)

### Problème Identifié

La fonction `RepairProfileACLs_Nuclear_Simple()` appelée depuis l'import utilisait **seulement 3 ACEs** :
- User (Full Control)
- SYSTEM (Full Control)
- Administrators (Full Control)

### ❌ Ce qui Manquait

- **INTERACTIVE** (S-1-5-4) - Read & Execute
- **Authenticated Users** (S-1-5-11) - Read & Execute

### ✅ Solution Appliquée

**Fichier modifié : `dll\CoreApiExports_Security.cpp`**

1. **`RepairSingleFileNuclear()` (ligne ~1159)**
   - Ajout de 2 entrées ACL supplémentaires
   - Total : **5 ACEs** au lieu de 3

2. **`RepairProfileACLs_Nuclear()` (ligne ~1328)**
   - Le dossier root du profil a maintenant **5 ACEs**
   - Les permissions sont héritées par les sous-dossiers

3. **`RepairProfileACLs_Nuclear_Simple()` (ligne ~1459)**
   - Appelle maintenant `VerifyProfileListRegistry()` automatiquement
   - Vérifie et corrige :
     - `ProfileImagePath` (chemin correct)
     - `Flags` = 0 (profil normal, pas temporaire)
     - `State` = 0 (non chargé)
     - `RefCount` = 0 (non utilisé)

4. **Attributs de fichier (ligne ~1218)**
   - Les attributs Hidden/System de NTUSER.DAT **ne sont plus restaurés**
   - Permet à GPSVC d'accéder au fichier sans problème

### Code Final (Extrait)

```cpp
// RepairSingleFileNuclear() - 5 ACEs au lieu de 3
UniqueLocalPtr interactiveSid(GetWellKnownSid(WinInteractiveSid), LocalMemoryDeleter{});
UniqueLocalPtr authenticatedSid(GetWellKnownSid(WinAuthenticatedUserSid), LocalMemoryDeleter{});

EXPLICIT_ACCESS_W ea[5] = {};
ea[0] = User - Full Control
ea[1] = SYSTEM - Full Control
ea[2] = Administrators - Full Control
ea[3] = INTERACTIVE - Read & Execute    ← AJOUTÉ
ea[4] = Authenticated Users - R/X       ← AJOUTÉ

const ULONG numEntries = (interactiveSid && authenticatedSid) ? 5 : 3;
result = ::SetEntriesInAclW(numEntries, ea, nullptr, &newDacl);
```

```cpp
// RepairProfileACLs_Nuclear_Simple() - Vérification registre automatique
int32_t RepairProfileACLs_Nuclear_Simple(
    const wchar_t* profilePath,
    const wchar_t* targetUsername)
{
    NuclearRepairResult result = {};
    int32_t aclResult = RepairProfileACLs_Nuclear(profilePath, targetUsername, &result);
    
    // CRITICAL FIX: Vérifier/Réparer ProfileList automatiquement
    (void)VerifyProfileListRegistry(profilePath, targetUsername);
    
    return aclResult;
}
```

---

## 🎯 Résumé

**Votre code existant est déjà excellent !** Vous avez :

1. ✅ **BuildTrinityAcl()** - Les 5 principaux (User, SYSTEM, Admins, Interactive, AuthUsers)
2. ✅ **RepairNtuserDat()** - Répare les 11 fichiers critiques
3. ✅ **FileAttributeGuard** - Gère Hidden/System/ReadOnly
4. ✅ **WaitForUserSid()** - Retry logic pour les nouveaux comptes
5. ✅ **RepairInternalRegistryACLs()** - Corrige les vieux SIDs dans le hive

**Seules vérifications nécessaires :**

1. Assurez-vous que `ensureSystemAccess = true` dans vos options
2. Vérifiez que le registre ProfileList a `Flags = 0` après import
3. Testez avec un profil réel pour confirmer que l'utilisateur peut se connecter

---

**Pour toute question sur l'intégration, consultez :**
- `docs\GPSVC_FIX_REFERENCE.md` - Guide complet
- `tools\Repair-ProfilePermissions.ps1` - Script PowerShell de dépannage

---

**OpenWizz Profile Migration Tool**  
**Documentation Technique - v1.0**

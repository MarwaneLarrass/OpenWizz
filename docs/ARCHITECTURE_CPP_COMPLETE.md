# 📚 Documentation Technique OpenWizz - Architecture C++

## Vue d'ensemble du projet

OpenWizz est un outil de migration de profils utilisateur Windows composé de :
- **DLL C++ native** (`OpenWizz.dll`) - Opérations système bas niveau
- **Bibliothèque Core** (`OpenWizz.Core.lib`) - Logique métier partagée
- **Interface C#** (`OpenWizz.UI.exe`) - Interface utilisateur WPF

---

## 🏗️ Architecture en couches

```
┌─────────────────────────────────────┐
│   UI Layer (C# / WPF / .NET 10)    │
│   - Interface utilisateur           │
│   - P/Invoke vers DLL               │
└──────────────┬──────────────────────┘
               │ Interop
┌──────────────▼──────────────────────┐
│   DLL Layer (C++ Exports)           │
│   - CoreApiExports_*.cpp            │
│   - Marshaling C/C++                │
└──────────────┬──────────────────────┘
               │ Appels
┌──────────────▼──────────────────────┐
│   Core Library (C++ Logic)          │
│   - Logique métier                  │
│   - Win32 API                       │
└─────────────────────────────────────┘
```

---

# 📂 DLL Layer - Fichiers d'export (`dll/`)

## 1. `CoreApiExports_Core.cpp`

### 🎯 Responsabilité
Gestion du cycle de vie de l'API et initialisation du système.

### 📋 Fonctions exportées

| Fonction | Description | Retour |
|----------|-------------|--------|
| `CoreApi_Create()` | Crée une instance CoreApi | `void*` handle |
| `CoreApi_Initialize(handle)` | Initialise l'API et scan les profils | `int32_t` (1=succès) |
| `CoreApi_Destroy(handle)` | Libère les ressources | `void` |
| `CoreApi_IsAvailable(handle)` | Vérifie si l'API est prête | `int32_t` |
| `CoreApi_GetStatus(handle, buffer, size)` | État actuel de l'API | `int32_t` |

### 🔧 Principes utilisés
- **RAII (Resource Acquisition Is Initialization)** : `CoreApiHandle` avec `std::unique_ptr`
- **Opaque pointer pattern** : Le handle C `void*` cache la complexité C++
- **Cache pattern** : `GetProfileCache()` pour optimiser les scans répétés
- **Exception safety** : Tous les exports C++ capturent les exceptions

### 🔗 Dépendances
- `CoreApi.hpp` - Classe principale
- `CoreApiExports_Internal.hpp` - Structures partagées

---

## 2. `CoreApiExports_Profile.cpp`

### 🎯 Responsabilité
Énumération et gestion des profils utilisateur Windows.

### 📋 Fonctions exportées

| Fonction | Description |
|----------|-------------|
| `CoreApi_GetProfileCount(handle)` | Nombre de profils détectés |
| `CoreApi_GetProfile(handle, index, profile*)` | Récupère un profil par index |
| `CoreApi_GetProfiles(handle, profiles*, maxCount, actualCount*)` | Récupération en masse |

### 🔧 Principes utilisés
- **Iterator pattern** : Accès par index pour compatibilité C
- **Lazy loading** : Les profils sont scannés à la première demande
- **Thread-safe caching** : `std::scoped_lock` sur le cache global
- **Structure marshaling** : `ExportedProfile` avec layout C-compatible

### 📊 Structure `ExportedProfile`
```cpp
struct ExportedProfile {
    wchar_t username[256];      // Nom d'utilisateur
    wchar_t path[260];          // Chemin du profil (MAX_PATH)
    wchar_t sid[128];           // SID (Security Identifier)
    ExportedProfileStatus status; // Active, Inactive, Domain, etc.
    int32_t isDomain;           // Compte domaine ?
    int32_t hasLocalProfile;    // Profil local existe ?
    int32_t isLoaded;           // Hive chargée ?
    int64_t profileSize;        // Taille en octets
    wchar_t domainName[128];    // Nom du domaine
    int64_t lastUseTime;        // FILETIME
};
```

### 🔗 Dépendances
- `ProfileManager.hpp`
- `ProfileSizeCalculator.hpp`

---

## 3. `CoreApiExports_FileSystem.cpp`

### 🎯 Responsabilité
Opérations fichiers et registre bas niveau.

### 📋 Fonctions exportées - Fichiers

| Fonction | Description |
|----------|-------------|
| `CoreApi_CopyFile(src, dst)` | Copie simple de fichier |
| `CoreApi_CopyFileEx(src, dst, overwrite, callback)` | Copie avec progression |
| `CoreApi_CopyDirectory(src, dst, recursive)` | Copie de dossiers |
| `CoreApi_DeleteFile(path)` | Suppression de fichier |
| `CoreApi_DeleteDirectory(path, recursive)` | Suppression de dossiers |

### 📋 Fonctions exportées - Registre

| Fonction | Description |
|----------|-------------|
| `CoreApi_ExportUserRegistry(sid, path)` | Exporter hive utilisateur |
| `CoreApi_ImportUserRegistry(path, sid)` | Importer hive utilisateur |
| `CoreApi_GetProfilePathFromRegistry(sid)` | Obtenir chemin profil |
| `CoreApi_SetProfilePathInRegistry(sid, path)` | Définir chemin profil |
| `CoreApi_RemoveProfileFromRegistry(sid)` | Supprimer entrée profil |
| `CoreApi_RemapSidInRegistry(oldSid, newSid)` | Remapper les SIDs |
| `CoreApi_RegistryKeyExists(keyPath)` | Vérifier existence clé |

### 🔧 Principes utilisés
- **Windows API native** : `CopyFileEx`, `RegSaveKeyEx`, `RegLoadKey`
- **Callback pattern** : Progression avec pointeurs de fonction `__stdcall`
- **Error handling** : Codes d'erreur Win32 propagés
- **Registry abstraction** : Wrapper autour de `RegistryOperations`

### 🔗 Dépendances
- `FileOperations.hpp`
- `RegistryOperations.hpp`

---

## 4. `CoreApiExports_ImportExport.cpp`

### 🎯 Responsabilité
Opérations d'export et import de profils complets.

### 📋 Fonctions exportées

| Fonction | Description |
|----------|-------------|
| `CoreApi_ExportProfile(handle, username, dest, result*)` | Export basique |
| `CoreApi_ExportProfileEx(handle, username, dest, options*, result*)` | Export avec options |
| `CoreApi_ExportProfileWithProgress(handle, username, dest, callback, result*)` | Export avec progression |
| `CoreApi_ExportProfileWithPassword(handle, username, dest, password, result*)` | Export chiffré |
| `CoreApi_ImportProfile(handle, archive, destUser, result*)` | Import basique |
| `CoreApi_ImportProfileWithPassword(handle, archive, destUser, password, result*)` | Import chiffré |

### 📊 Structure `ExportedExportOptions`
```cpp
struct ExportedExportOptions {
    int32_t includeDocuments;
    int32_t includeDesktop;
    int32_t includeDownloads;
    int32_t includePictures;
    int32_t includeVideos;
    int32_t includeMusic;
    int32_t includeAppDataRoaming;
    int32_t includeAppDataLocal;
    int32_t includeAppDataLocalLow;
    int32_t includeContacts;
    int32_t includeSavedGames;
    int32_t includeLinks;
    int32_t includeSearches;
    int32_t includeRegistry;
    int32_t compressOutput;
    int32_t fullCopy;          // v3.1: Mode copie complète
    int32_t copyJunctions;     // v3.1: Copier les junction points
    wchar_t password[256];
};
```

### 🔧 Principes utilisés
- **Builder pattern** : Conversion `ExportOptionsData` → `ExportOptions` C++
- **Strategy pattern** : Différentes stratégies d'export selon les options
- **Callback mechanism** : Rapports de progression en temps réel
- **Encryption support** : Chiffrement AES-256 optionnel

### 🔗 Dépendances
- `CoreApi.hpp`
- `ProfileManager.hpp`

---

## 5. `CoreApiExports_UserAccount.cpp`

### 🎯 Responsabilité
Gestion des comptes utilisateurs Windows locaux.

### 📋 Fonctions exportées

| Fonction | Description |
|----------|-------------|
| `UserAccount_Exists(username)` | Vérifie si un compte existe |
| `UserAccount_Create(username, password, fullName, desc, isAdmin)` | Crée un compte |
| `UserAccount_Delete(username)` | Supprime un compte |
| `UserAccount_SetPassword(username, password)` | Change le mot de passe |
| `UserAccount_AddToAdministrators(username)` | Ajoute aux administrateurs |
| `UserAccount_RemoveFromAdministrators(username)` | Retire des administrateurs |
| `UserAccount_Enable(username)` | Active un compte |
| `UserAccount_Disable(username)` | Désactive un compte |
| `UserAccount_GetInfo(username, info*)` | Informations compte |
| `UserAccount_EnumerateUsers(users*, maxCount, actualCount*)` | Liste tous les utilisateurs |

### 📊 Structure `ExportedUserInfo`
```cpp
struct ExportedUserInfo {
    wchar_t username[256];
    wchar_t fullName[256];
    wchar_t description[512];
    int32_t isAdmin;
    int32_t isDisabled;
};
```

### 🔧 Principes utilisés
- **NetAPI32 wrapper** : `NetUserAdd`, `NetUserDel`, `NetUserSetInfo`, `NetUserGetInfo`
- **RAII pour NetAPI** : `NetApiBufferFree` automatique
- **Security checks** : Vérification des privilèges administrateur
- **Cognitive complexity reduction** : Helpers extraits (`IsUserAdministrator`, `FillUserInfo`, `CreateProfileDirectories`)

### 🔗 Dépendances
- `UserAccountManager.hpp`
- `<LM.h>` (NetAPI32)

---

## 6. `CoreApiExports_Utilities.cpp`

### 🎯 Responsabilité
Fonctions utilitaires et gestion des versions.

### 📋 Fonctions exportées

| Fonction | Description |
|----------|-------------|
| `CoreApi_GetVersion(buffer, size)` | Version courte (ex: "4.0.0-net10-cpp20") |
| `CoreApi_GetVersionInfo(version, date, major, minor, patch)` | Version détaillée |
| `CoreApi_GetCapabilities()` | Flags des fonctionnalités supportées |
| `CoreApi_RefreshProfiles(handle)` | Force rescan des profils |

### 🔧 Principes utilisés
- **Version semver** : Major.Minor.Patch
- **Capability flags** : Bitmap de fonctionnalités
- **Build metadata** : `__DATE__` et `__TIME__` macros

### 📊 Capability Flags
```cpp
Bit 0: Profile export
Bit 1: Profile import
Bit 2: Progress callbacks
Bit 3: Password protection
Bit 4: User account management
Bit 5: Registry operations
Bit 6: Native C++ performance
Bit 7: Multi-threading
Bit 8: Compression support
```

---

## 7. `CoreApiExports_Security.cpp` ⭐ **NOUVEAU**

### 🎯 Responsabilité
**Réparation des ACLs NTFS pour résoudre l'erreur GPSVC "Access Denied".**

### 📋 Fonctions exportées

| Fonction | Description |
|----------|-------------|
| `RepairProfileSecurity(profilePath, username, result*)` | Réparation complète des ACLs |
| `RepairProfileSecurityBySid(profilePath, sidString, result*)` | Réparation par SID |
| `RepairNtuserDatSecurity(profilePath, username)` | Réparation rapide NTUSER.DAT uniquement |
| `TakeOwnership(path, newOwner)` | Prendre possession d'un fichier/dossier |
| `GrantSystemAccess(path)` | Accorder accès SYSTEM (fix GPSVC rapide) |

### 📊 Structure `ExportedSecurityResult`
```cpp
struct ExportedSecurityResult {
    int32_t success;
    int32_t itemsProcessed;
    int32_t errorsEncountered;
    wchar_t errorMessage[512];
    int32_t lastWin32Error;
};
```

### 🔧 Principes utilisés (⭐ Expert Win32 Security)

#### **1. RAII Pattern pour SIDs**
```cpp
struct SidDeleter {
    void operator()(PSID sid) const noexcept {
        if (sid) ::FreeSid(sid);
    }
};
using UniqueSid = std::unique_ptr<void, SidDeleter>;
```

#### **2. Security Descriptor Construction**
- **`BuildFullControlAcl()`** : Construit une DACL avec `GENERIC_ALL` pour :
  - **User** (utilisateur cible)
  - **SYSTEM** (NT AUTHORITY\SYSTEM) ⚠️ **CRITIQUE pour GPSVC!**
  - **Administrators** (groupe Admins local)

#### **3. ACE Inheritance Flags**
```cpp
const DWORD inheritFlags = enableInheritance 
    ? (CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE) 
    : 0;
```

#### **4. FileAttributeGuard (RAII pour attributs)**
Supprime temporairement `Hidden`, `System`, `ReadOnly` sur NTUSER.DAT, puis restaure automatiquement.

#### **5. Recursive ACL Application**
- `ApplySecurityRecursive()` parcourt l'arborescence
- Applique ACLs différentes pour dossiers (avec héritage) et fichiers (sans héritage)
- Compte les erreurs mais continue le traitement

#### **6. Special Handling NTUSER.DAT**
```cpp
const wchar_t* criticalFiles[] = {
    L"NTUSER.DAT",
    L"NTUSER.DAT.LOG",
    L"NTUSER.DAT.LOG1",
    L"NTUSER.DAT.LOG2",
    L"ntuser.ini",
    L"NTUSER.MAN"
};
```

### 🔗 API Windows utilisées
- `SetNamedSecurityInfo()` - Applique ACLs
- `GetNamedSecurityInfo()` - Lit ACLs existantes
- `SetEntriesInAcl()` - Construit nouvelles ACLs
- `LookupAccountName()` - Résout username → SID
- `ConvertStringSidToSid()` - Parse SID string
- `CreateWellKnownSid()` - Obtient SIDs système (SYSTEM, Admins)

### 💡 Pourquoi SYSTEM est critique ?
Le service **GPSVC (Group Policy Client)** s'exécute en tant que `NT AUTHORITY\SYSTEM`. Si SYSTEM n'a pas accès à `NTUSER.DAT`, le chargement du profil échoue avec **"Access Denied"**.

### 🔗 Dépendances
- `<aclapi.h>` - Advanced ACL API
- `<sddl.h>` - Security Descriptor Definition Language
- `<userenv.h>` - User environment functions

---

## 8. `CoreApiExportsAdvanced.cpp`

### 🎯 Responsabilité
Fonctionnalités avancées v2.3.0+ : SmartFilter, DeadDiskRecovery.

### 📋 Fonctions exportées - SmartFilter

| Fonction | Description |
|----------|-------------|
| `SmartFilter_Create()` | Crée instance SmartFilter |
| `SmartFilter_Destroy(handle)` | Libère instance |
| `SmartFilter_ScanFolder(handle, path, callback, result*)` | Scan avec filtres |
| `SmartFilter_GetFolderInfo(handle, index, info*)` | Info dossier scanné |
| `SmartFilter_SetFolderSelected(handle, path, selected)` | Inclusion/exclusion |
| `SmartFilter_GetScanSummary(handle, summary*)` | Résumé du scan |

### 📋 Fonctions exportées - DeadDiskRecovery

| Fonction | Description |
|----------|-------------|
| `DeadDisk_Create()` | Crée scanner DeadDisk |
| `DeadDisk_Destroy(handle)` | Libère scanner |
| `DeadDisk_ScanDisks(handle, disks*, maxCount, actualCount*)` | Liste disques |
| `DeadDisk_ScanProfiles(handle, driveLetter, profiles*, maxCount, actualCount*)` | Profils offline |
| `DeadDisk_RecoverProfile(handle, diskLetter, username, dest, result*)` | Récupération |

### 🔧 Principes utilisés
- **State management** : `std::unordered_map<void*, State>` pour instances multiples
- **Forensic mode** : Lecture de profils sur disques non bootables
- **Volume Shadow Copy (VSS)** : Accès aux fichiers verrouillés
- **Progress reporting** : Callbacks natifs pour long-running ops

---

# 📂 Core Library - Logique métier (`main/core/`)

## 9. `CoreApi.cpp`

### 🎯 Responsabilité
Classe principale orchestrant toutes les opérations.

### 🏗️ Classe `CoreApi`
```cpp
class CoreApi {
public:
    bool Initialize();
    void Shutdown();
    std::vector<UserProfile> ScanProfiles();
    void SetProgressCallback(ProgressCallback callback);
    OwResult StartExport(const std::wstring& username, 
                        const std::wstring& dest);
    OwResult StartImport(const std::wstring& archive, 
                        const std::wstring& destUser);
};
```

### 🔧 Principes utilisés
- **PImpl idiom** : `struct Impl` cache les détails d'implémentation
- **Dependency injection** : `ProfileManager`, `VssHelper` injectés
- **Observer pattern** : `ProgressCallback` pour notifications
- **Domain resolution cache** : `DomainCache` pour éviter les lookups répétés

### 🔗 Dépendances
- `ProfileManager.hpp`
- `VssHelper.hpp`
- `Privileges.hpp`
- `DomainResolutionCache.hpp`

---

## 10. `ProfileManager.cpp`

### 🎯 Responsabilité
Gestion complète des profils utilisateur Windows.

### 🔧 Principes utilisés
- **Registry operations** : Lecture `HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList`
- **SID resolution** : `LookupAccountSid()` pour obtenir username/domain
- **Profile status detection** : Détermine si Active, Inactive, Domain, Orphaned, etc.
- **Hive loading** : `RegLoadKey` / `RegUnLoadKey` pour profils non chargés

### 📊 Détection du statut
```cpp
ProfileStatus DetermineStatus(const UserProfile& profile) {
    if (IsLoadedInRegistry(profile.sid)) return ProfileStatus::Active;
    if (IsDomainAccount(profile.sid)) return ProfileStatus::Domain;
    if (!DirectoryExists(profile.path)) return ProfileStatus::Orphaned;
    if (LastUseTime < 90Days) return ProfileStatus::Inactive;
    return ProfileStatus::NeverOpened;
}
```

---

## 11. `ProfileSizeCalculator.cpp`

### 🎯 Responsabilité
Calcul rapide et précis de la taille des profils.

### 🔧 Principes utilisés
- **Multi-threaded scanning** : `std::async` pour paralléliser
- **FindFirstFile/FindNextFile** : Énumération Win32 rapide
- **Reparse point detection** : Évite de compter deux fois les junction points
- **Memory mapping** : Accès direct aux fichiers volumineux

### ⚡ Optimisations
- Skip des dossiers système (`System Volume Information`)
- Cache des résultats récents
- Interruption sur timeout

---

## 12. `FileOperations.cpp`

### 🎯 Responsabilité
Opérations fichiers avancées avec gestion VSS.

### 🔧 Principes utilisés
- **VSS Integration** : `IVssBackupComponents` pour accès aux fichiers verrouillés
- **Atomic operations** : Transactions pour intégrité
- **Symbolic link handling** : Préservation des liens symboliques
- **Alternate Data Streams** : Copie des ADS NTFS

---

## 13. `RegistryOperations.cpp`

### 🎯 Responsabilité
Abstraction haut niveau du registre Windows.

### 🔧 Principes utilisés
- **RAII pour HKEY** : Fermeture automatique avec destructeurs
- **Type-safe wrappers** : `ReadString()`, `ReadDWord()`, `ReadQWord()`
- **Recursive operations** : `CopyKeyTree()`, `DeleteKey(recursive)`
- **SID translation** : `RemapSidInRegistry()` pour changer les SIDs

### 📋 Fonctions principales

| Fonction | Description |
|----------|-------------|
| `OpenKey(root, subkey, access)` | Ouvre une clé avec accès spécifié |
| `ReadValue(hKey, name)` | Lit une valeur (type automatique) |
| `WriteValue(hKey, name, value)` | Écrit une valeur |
| `EnumerateSubKeys(hKey)` | Liste les sous-clés |
| `DeleteKey(root, subkey, recursive)` | Supprime une clé |
| `ExportUserHive(sid, outputPath)` | Exporte hive utilisateur (`.reg`) |
| `ImportUserHive(inputPath, sid)` | Importe hive utilisateur |
| `GetProfilePath(sid)` | Chemin profil depuis registre |
| `RemapSidInRegistry(hKey, oldSid, newSid)` | Remplace SIDs |

---

## 14. `CompressionEngine.cpp`

### 🎯 Responsabilité
Compression/décompression des archives de profil.

### 🔧 Principes utilisés
- **7-Zip LZMA SDK** : Compression haute performance
- **Streaming compression** : Pas besoin de tout charger en mémoire
- **Multi-format support** : ZIP, 7Z, TAR.GZ
- **Compression levels** : Fast, Normal, Maximum

---

# 🔗 Patterns et principes transversaux

## 1. **RAII (Resource Acquisition Is Initialization)**
Utilisé partout pour la gestion automatique des ressources.

```cpp
// Handles Win32
struct HandleDeleter {
    void operator()(HANDLE h) const { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
};
using UniqueHandle = std::unique_ptr<std::remove_pointer_t<HANDLE>, HandleDeleter>;

// SIDs
using UniqueSid = std::unique_ptr<void, SidDeleter>;

// Registry keys
class RegistryKey {
    HKEY m_key;
public:
    ~RegistryKey() { if (m_key) RegCloseKey(m_key); }
};
```

## 2. **Opaque Pointer Pattern (Pimpl)**
Interface C propre cachant l'implémentation C++.

```cpp
// Header (C-compatible)
extern "C" {
    __declspec(dllexport) void* CoreApi_Create();
}

// Implementation
struct CoreApiHandle {
    std::unique_ptr<CoreApi> api;
};

void* CoreApi_Create() {
    auto api = std::make_unique<CoreApi>();
    return new CoreApiHandle{std::move(api)};
}
```

## 3. **Error Handling Pattern**
Pas d'exceptions à travers la frontière C/C++.

```cpp
struct OwResult {
    bool success;
    OwError error;
    
    static OwResult Success() { return {true, {}}; }
    static OwResult Failed(OwErrorCode code, std::wstring msg) {
        return {false, {code, msg}};
    }
};
```

## 4. **Marshaling Pattern**
Conversion automatique entre structures C et C++.

```cpp
// C++ (interne)
struct UserProfile {
    std::wstring username;
    std::wstring path;
    ProfileStatus status;
};

// C (export)
#pragma pack(push, 8)
struct ExportedProfile {
    wchar_t username[256];
    wchar_t path[260];
    int32_t status;
};
#pragma pack(pop)

// Conversion
void ConvertProfile(const UserProfile& src, ExportedProfile* dst) {
    wcsncpy_s(dst->username, src.username.c_str(), _TRUNCATE);
    wcsncpy_s(dst->path, src.path.c_str(), _TRUNCATE);
    dst->status = static_cast<int32_t>(src.status);
}
```

## 5. **Thread-Safe Singleton Pattern**
Pour les caches globaux.

```cpp
inline ProfileCache& GetProfileCache() {
    static ProfileCache cache; // Thread-safe depuis C++11
    return cache;
}
```

## 6. **Callback Pattern**
Communication C++ → C# pour progression.

```cpp
// Type callback
using ProgressCallback = std::function<void(const std::wstring&, int)>;

// Dans CoreApi
void CoreApi::SetProgressCallback(ProgressCallback callback) {
    m_progressCallback = callback;
}

// Utilisation
if (m_progressCallback) {
    m_progressCallback(L"Copying files...", 50);
}
```

---

# 📊 Flux de données typique

## Scénario : Export d'un profil

```
1. UI (C#)
   └─> CoreApiNative.ExportProfile(handle, "John", "C:\Backup\john.zip")

2. DLL Export (C++)
   └─> CoreApiExports_ImportExport.cpp::CoreApi_ExportProfile()
       ├─> Validation des paramètres
       ├─> Conversion handle → CoreApi*
       ├─> Conversion options C → C++
       └─> apiHandle->get()->StartExport(username, dest, options)

3. Core Logic (C++)
   └─> CoreApi.cpp::StartExport()
       ├─> Élévation privilèges (SeBackupPrivilege)
       ├─> Création snapshot VSS
       ├─> ProfileManager::ExportProfile()
       │   ├─> Scan dossiers profil
       │   ├─> Application filtres (exclusions)
       │   ├─> FileOperations::CopyDirectory()
       │   │   └─> Copie avec progress callbacks
       │   ├─> RegistryOperations::ExportUserHive()
       │   └─> Génération manifeste JSON
       ├─> CompressionEngine::CreateArchive()
       │   └─> Compression LZMA
       └─> Libération snapshot VSS

4. Progress Callbacks (C++ → C#)
   └─> callback("Copying Documents...", 25)
       └─> UI met à jour la ProgressBar
```

---

# 🔐 Sécurité et privilèges

## Privilèges requis

| Privilège | Utilisé pour |
|-----------|--------------|
| `SeBackupPrivilege` | Lire fichiers protégés |
| `SeRestorePrivilege` | Restaurer fichiers avec ACLs |
| `SeTakeOwnershipPrivilege` | Prendre possession de fichiers orphelins |
| `SeDebugPrivilege` | Accès processus système (VSS) |

## Gestion des ACLs

Voir `CoreApiExports_Security.cpp` pour la réparation complète des permissions NTFS.

---

# 📈 Performance et optimisations

## 1. **Multi-threading**
- Scan de profils en parallèle (`std::async`)
- Compression par chunks en arrière-plan
- Calcul de taille avec thread pool

## 2. **Caching**
- `ProfileCache` pour éviter rescans
- `DomainCache` pour résolutions SID
- Registry key handles réutilisés

## 3. **Memory mapping**
- Fichiers volumineux mappés en mémoire
- Accès séquentiel optimisé

## 4. **VSS (Volume Shadow Copy)**
- Accès cohérent aux fichiers actifs
- Pas de verrouillage utilisateur

---

# 🧪 Tests et validation

## Stratégie de test

1. **Unit tests** : `main/tests/MigrationTestSuite.cpp`
   - Test de chaque fonction Core isolément
   - Mocks pour Win32 API

2. **Integration tests**
   - Scénarios end-to-end
   - Profils de test synthétiques

3. **Stress tests**
   - Profils volumineux (>100 GB)
   - Milliers de fichiers

---

# 📚 Références

## Standards et conventions

- **C++20** : Standard langage
- **Win32 API** : Documentation Microsoft
- **SonarQube** : Règles de qualité (`GUIDE_SUPPRESSIONS_SONAR.md`)
- **.editorconfig** : Style de code

## Documentation externe

- [Win32 Security API](https://docs.microsoft.com/en-us/windows/win32/secauthz/)
- [Volume Shadow Copy](https://docs.microsoft.com/en-us/windows/win32/vss/)
- [Registry Functions](https://docs.microsoft.com/en-us/windows/win32/sysinfo/registry-functions)
- [P/Invoke Marshaling](https://docs.microsoft.com/en-us/dotnet/standard/native-interop/)

---

# 🎓 Pour les développeurs

## Ajouter une nouvelle fonction export

### 1. Définir la signature C
```cpp
// Dans CoreApiExports_XXX.cpp
extern "C" {
    __declspec(dllexport) int32_t __stdcall MaNouvelleFonction(
        const wchar_t* param1,
        int32_t param2,
        ExportedResult* result);
}
```

### 2. Implémenter avec pattern standard
```cpp
int32_t __stdcall MaNouvelleFonction(
    const wchar_t* param1,
    int32_t param2,
    ExportedResult* result)
{
    // Validation
    if (!param1 || !result) return 0;
    memset(result, 0, sizeof(ExportedResult));
    
    try {
        // Logique métier
        auto owResult = /* ... */;
        
        // Conversion résultat
        ConvertResult(owResult, result);
        return 1;
    }
    catch (...) {
        result->success = 0;
        result->error.code = static_cast<int32_t>(OwErrorCode::INTERNAL_EXCEPTION);
        wcscpy_s(result->error.message, L"Exception non gérée");
        return 0;
    }
}
```

### 3. Déclarer en C#
```csharp
[DllImport("OpenWizz.dll", CharSet = CharSet.Unicode, 
           CallingConvention = CallingConvention.StdCall)]
public static extern int MaNouvelleFonction(
    string param1,
    int param2,
    out NativeResult result);
```

### 4. Wrapper haut niveau (optionnel)
```csharp
public static class MonManager {
    public static OperationResult MaFonction(string param1, int param2) {
        int success = CoreApiNative.MaNouvelleFonction(
            param1, param2, out var result);
        return new OperationResult {
            Success = success != 0,
            Message = result.ErrorMessage
        };
    }
}
```

---

## Checklist avant commit

- [ ] Code compile sans warnings
- [ ] Tests unitaires passent
- [ ] Pas de fuites mémoire (valgrind/ASAN)
- [ ] Documentation XML à jour
- [ ] SonarQube rules respectées
- [ ] .editorconfig appliqué

---

**Version** : 4.0.0  
**Date** : 2025-01-20  
**Auteur** : Documentation auto-générée  
**Projet** : OpenWizz - Profile Migration Tool

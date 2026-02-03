# Architecture Globale - OpenWizz

## Vue d'ensemble

OpenWizz est une solution de migration de profils utilisateur Windows construite sur une architecture hybride C++/C# moderne. Le projet est structuré en 5 composants principaux qui collaborent pour offrir une expérience de migration sécurisée et performante.

## Structure des Projets

```
OpenWizz/
├── lib/                    # Bibliothèque statique C++ (OpenWizz.Core)
├── dll/                    # DLL C++ exposant l'API native
├── main/                   # Application console C++ (CLI)
├── ui/                     # Interface graphique WPF (.NET 10)
└── tests/                  # Tests unitaires (C# et C++)
```

## Les 5 Projets Principaux

### 1. **OpenWizz.Core** (lib/) - Bibliothèque Statique C++
**Rôle** : Cœur métier contenant toute la logique de migration

**Responsabilités** :
- Gestion des profils utilisateur Windows
- Algorithmes de compression/décompression (Zstandard)
- Exportation/Importation de données
- Gestion de la sécurité (chiffrement, ACL, SDDL)
- Intégration VSS (Volume Shadow Copy Service)
- Gestion des erreurs et logging

**Technologies** :
- C++23 (compilateur MSVC v145)
- Windows SDK 10.0
- vcpkg pour les dépendances (zstd, libsodium, etc.)

### 2. **OpenWizz DLL** (dll/) - Bibliothèque Dynamique C++
**Rôle** : Pont entre le code C++ natif et le code managé C#

**Responsabilités** :
- Exposition des API C++ via des fonctions exportées (extern "C")
- Marshalling de données entre C++ et C#
- Gestion du cycle de vie des objets natifs
- Callbacks pour les progressions asynchrones

**Interface d'exportation** :
```cpp
extern "C" {
    __declspec(dllexport) HRESULT InitializeCoreApi();
    __declspec(dllexport) HRESULT ExportProfile(...);
    __declspec(dllexport) HRESULT ImportProfile(...);
    // ... autres exports
}
```

### 3. **Main** (main/) - Application Console C++
**Rôle** : Interface en ligne de commande pour les utilisateurs avancés et scripts

**Responsabilités** :
- CLI interactive pour la migration
- Support des scripts batch
- Tests et diagnostics
- Mode autonome sans dépendances GUI

**Utilisation** :
```bash
OpenWizz.exe export --user JohnDoe --output C:\Backup\john.wizz.zst
OpenWizz.exe import --file C:\Backup\john.wizz.zst --target MachineB
```

### 4. **OpenWizz.UI** (ui/) - Interface Graphique WPF
**Rôle** : Interface utilisateur moderne et conviviale

**Responsabilités** :
- Interface graphique WPF en .NET 10
- Consommation de la DLL native via P/Invoke
- Gestion des profils visuellement
- Configuration des options d'export/import
- Feedback visuel et progressions

**Architecture** :
- Pattern MVVM partiel (ViewModels pour certaines vues)
- Code-behind pour la logique UI simple
- Interop via classes dédiées (CoreApiInterop, SecurityInterop, etc.)

### 5. **Tests** (tests/) - Suite de Tests
**Rôle** : Validation de la qualité et de la fiabilité

**Composants** :
- `TestRunner.vcxproj` : Tests unitaires C++
- `OpenWizz.Tests.csproj` : Tests C# pour l'UI et l'interop

## Architecture de Communication

### Flux de Données Principal

```
┌──────────────────────────────────────────────────────────┐
│                    OpenWizz.UI (C#)                      │
│  ┌────────────────────────────────────────────────────┐  │
│  │  MainWindow, Views, ViewModels                     │  │
│  └─────────────────┬──────────────────────────────────┘  │
│                    │                                     │
│  ┌─────────────────▼──────────────────────────────────┐  │
│  │  Interop Layer (P/Invoke)                          │  │
│  │  - CoreApiInterop.cs                               │  │
│  │  - SecurityInterop.cs                              │  │
│  │  - MigrationInterop.cs                             │  │
│  │  - PerformanceInterop.cs                           │  │
│  └─────────────────┬──────────────────────────────────┘  │
└────────────────────┼─────────────────────────────────────┘
                     │ DllImport / LibraryImport
                     │ (Marshalling automatique)
┌────────────────────▼──────────────────────────────────────┐
│                OpenWizz.dll (C++)                         │
│  ┌────────────────────────────────────────────────────┐   │
│  │  Exported Functions (extern "C")                   │   │
│  │  - InitializeCoreApi()                             │   │
│  │  - ExportProfile()                                 │   │
│  │  - ImportProfile()                                 │   │
│  └─────────────────┬──────────────────────────────────┘   │
│                    │                                      │
│  ┌─────────────────▼──────────────────────────────────┐   │
│  │  Internal C++ Logic                                │   │
│  │  Uses OpenWizz.Core (static lib)                   │   │
│  └────────────────────────────────────────────────────┘   │
└───────────────────────────────────────────────────────────┘
                     │
┌────────────────────▼──────────────────────────────────────┐
│            OpenWizz.Core (Static Library)                 │
│  ┌────────────────────────────────────────────────────┐   │
│  │  ProfileManager                                    │   │
│  │  - Export/Import logic                             │   │
│  │  - VSS integration                                 │   │
│  │  - Compression (Zstandard)                         │   │
│  │  - Encryption (libsodium)                          │   │
│  │  - Security (ACL, SDDL)                            │   │
│  └────────────────────────────────────────────────────┘   │
└───────────────────────────────────────────────────────────┘
                     │
                     ▼
        ┌────────────────────────────┐
        │   Windows APIs             │
        │   - Registry               │
        │   - File System            │
        │   - Security               │
        │   - VSS                    │
        └────────────────────────────┘
```

## Mécanismes de Communication Inter-Projets

### 1. **C# → DLL : P/Invoke (Platform Invocation)**

La couche Interop en C# utilise `DllImport` et le nouveau `LibraryImport` (.NET 7+) pour appeler les fonctions natives :

```csharp
// Ancien style (runtime marshalling)
[DllImport("OpenWizz.dll", CallingConvention = CallingConvention.Cdecl)]
private static extern int SomeFunction();

// Nouveau style (.NET 7+, compile-time marshalling)
[LibraryImport("OpenWizz.dll")]
[UnmanagedCallConv(CallConvs = new[] { typeof(CallConvCdecl) })]
private static partial int SomeFunction();
```

**Avantages du LibraryImport** :
- Génération de code de marshalling au moment de la compilation
- Meilleure performance (pas de marshalling dynamique)
- Détection d'erreurs à la compilation
- Support des Custom Marshallers pour les types complexes

### 2. **Marshalling de Données**

#### Structures Simples
```csharp
[StructLayout(LayoutKind.Sequential, Pack = 4)]
public struct NativeError
{
    public int Code;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
    public string Message;
}
```

#### Custom Marshallers (pour LibraryImport)
```csharp
[CustomMarshaller(typeof(UserProfile), MarshalMode.Default, typeof(UserProfileMarshaller))]
internal static class UserProfileMarshaller
{
    public static UserProfileUnmanaged ConvertToUnmanaged(UserProfile managed)
    {
        // Conversion managed → unmanaged
    }
    
    public static UserProfile ConvertToManaged(UserProfileUnmanaged unmanaged)
    {
        // Conversion unmanaged → managed
    }
}
```

### 3. **Callbacks Asynchrones**

Pour les opérations longues, la DLL utilise des callbacks pour notifier la progression :

**Côté C++ (DLL)** :
```cpp
typedef void (*ProgressCallback)(int percent, const wchar_t* message);

__declspec(dllexport) HRESULT ExportProfileAsync(
    const wchar_t* username,
    const wchar_t* outputPath,
    ProgressCallback callback
);
```

**Côté C# (UI)** :
```csharp
[UnmanagedFunctionPointer(CallingConvention.Cdecl)]
private delegate void ProgressCallback(int percent, 
    [MarshalAs(UnmanagedType.LPWStr)] string message);

private void OnProgress(int percent, string message)
{
    // Mise à jour UI sur le thread principal
    Dispatcher.Invoke(() => {
        ProgressBar.Value = percent;
        StatusText.Text = message;
    });
}
```

### 4. **Gestion de la Mémoire**

**Principe clé** : Qui alloue, qui libère ?

- **Chaînes C++ → C#** : La DLL alloue avec `CoTaskMemAlloc`, C# libère automatiquement
- **Structures complexes** : Utilisation de pointeurs et libération explicite
- **Buffers temporaires** : Stackalloc en C# pour éviter le GC

```csharp
// Allocation sûre pour buffers temporaires
Span<char> buffer = stackalloc char[256];
// Pas d'allocation heap, pas de GC
```

## Flux de Données Typique : Export de Profil

1. **Utilisateur clique sur "Export" dans l'UI (C#)**
   - `MainWindow.xaml.cs` → `ExportButton_Click`

2. **Validation des entrées (C#)**
   - Vérification du nom d'utilisateur
   - Vérification du chemin de sortie
   - Configuration des options (compression, chiffrement, etc.)

3. **Appel Interop (C# → C++)**
   - `CoreApiInterop.ExportProfileAsync(username, path, options, callback)`
   - Marshalling des paramètres vers types natifs

4. **Traitement dans la DLL (C++)**
   - Validation des paramètres côté natif
   - Création d'un snapshot VSS si nécessaire
   - Appel de `ProfileManager::ExportProfile` (OpenWizz.Core)

5. **Logique métier (C++ Core)**
   - Énumération des fichiers du profil
   - Compression avec Zstandard
   - Chiffrement optionnel avec libsodium
   - Génération du manifeste d'intégrité
   - Callbacks de progression vers C#

6. **Mise à jour UI (C#)**
   - Réception des callbacks de progression
   - Mise à jour de la ProgressBar
   - Affichage des fichiers en cours

7. **Finalisation**
   - Retour du résultat (succès/échec)
   - Nettoyage des ressources non-managées
   - Affichage du message de confirmation

## Format de Fichier : .wizz.zst

Les fichiers exportés utilisent une extension double :
- `.wizz` : Format propriétaire OpenWizz
- `.zst` : Compression Zstandard

**Structure interne** :
```
[Header Magic]              # Signature du format
[Version]                   # Version du format
[Manifest Hash]             # Hash du manifeste (intégrité)
[Encryption Metadata]       # Si chiffré : algorithme, salt, nonce
[Compressed Manifest]       # Métadonnées JSON compressées
[Compressed Data Blocks]    # Données réelles compressées
```

## Sécurité et Intégrité

### Niveaux de Sécurité

1. **Niveau 1 : Intégrité de base**
   - Hash SHA-256 du manifeste
   - Vérification à l'importation

2. **Niveau 2 : Chiffrement**
   - AES-256-GCM via libsodium
   - Clé dérivée du mot de passe utilisateur (Argon2)
   - Protection contre les modifications

3. **Niveau 3 : Sécurité renforcée**
   - Merkle Tree pour la vérification incrémentale
   - Préservation des ACL et SDDL
   - Translation des SIDs entre machines

### Volume Shadow Copy Service (VSS)

Pour garantir la cohérence des données même si des fichiers sont verrouillés :

```cpp
// Création d'un snapshot VSS
VssHelper vss;
vss.CreateSnapshot(L"C:");
// Les opérations de lecture utilisent le snapshot
// Garantit la cohérence des fichiers ouverts
```

## Technologies Clés

### Côté C++ (Core & DLL)

| Technologie | Usage | Justification |
|-------------|-------|---------------|
| **C++23** | Langage principal | Performance, contrôle mémoire |
| **Zstandard** | Compression | Excellent ratio/vitesse |
| **libsodium** | Chiffrement | API simple, sécurisé |
| **Windows SDK** | APIs natives | Registry, VSS, Security |
| **vcpkg** | Gestion dépendances | Build reproductible |

### Côté C# (UI)

| Technologie | Usage | Justification |
|-------------|-------|---------------|
| **.NET 10** | Framework | Dernière version LTS |
| **WPF** | Interface graphique | Rich UI, XAML |
| **LibraryImport** | Interop moderne | Performance, sécurité |
| **System.Text.Json** | Sérialisation | Performance, natif |

## Performance et Optimisations

### Compression Parallèle
- Utilisation de threads workers pour compresser en parallèle
- Buffer pooling pour réduire les allocations

### Streaming
- Lecture/écriture par blocs pour les gros fichiers
- Évite le chargement complet en mémoire

### Memory Mapping
- Utilisation de `CreateFileMapping` pour les très gros fichiers
- Accès direct sans copies intermédiaires

## Limitations et Contraintes

1. **Windows uniquement**
   - Dépendances aux APIs Windows (Registry, VSS, etc.)
   - Pas de support Linux/macOS

2. **Privilèges administrateur**
   - Requis pour VSS et certaines opérations de sécurité
   - Gestion des élévations de privilèges

3. **Taille des profils**
   - Optimisé pour des profils jusqu'à 100 GB
   - Au-delà, considérer la migration incrémentale

## Roadmap et Évolutions Futures

### Court terme
- [ ] Support du chiffrement par certificat
- [ ] Migration réseau directe (sans fichier intermédiaire)
- [ ] Restauration sélective de dossiers

### Moyen terme
- [ ] Support d'Active Directory pour la translation SID
- [ ] API REST pour l'automatisation
- [ ] Intégration avec Azure AD

### Long terme
- [ ] Support de containers (Docker, WSL)
- [ ] Migration cloud (OneDrive, Google Drive)

## Conclusion

OpenWizz est une solution robuste et performante qui combine le meilleur des deux mondes :
- **C++** pour la performance critique et l'accès bas niveau
- **C#** pour une interface moderne et maintenable

L'architecture modulaire permet une évolution indépendante de chaque composant tout en maintenant une intégration solide via des interfaces bien définies.

---

**Prochaines sections** :
- [Détails Techniques C++ Core](Core_Cpp.md) - Architecture interne du cœur C++
- [Interface et Logique C#](Client_CSharp.md) - Architecture de l'interface utilisateur

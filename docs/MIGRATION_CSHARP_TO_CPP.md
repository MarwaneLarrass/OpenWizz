# Migration C# vers C++ - Guide d'Intégration

## Vue d'Ensemble

Ce projet a été refactorisé pour déplacer les opérations critiques de performance de C# vers C++ natif.

## Nouveaux Modules C++

### 1. **FileOperations** (`main/header/FileOperations.hpp`)
- **Copie de fichiers** : Utilise `CopyFileEx()` natif avec callbacks de progression
- **Copie de répertoires** : Scan parallèle multi-threadé
- **Gestion des junction points** : Détection et traitement approprié
- **Suppression récursive** : Avec gestion des fichiers verrouillés

### 2. **ProfileSizeCalculator** (`main/header/ProfileSizeCalculator.hpp`)
- **Calcul de taille parallèle** : Utilise plusieurs threads pour scanner
- **Cache intelligent** : Mémoisation des résultats avec expiration
- **Estimation rapide** : Mode échantillonnage pour grandes données
- **Batch processing** : Calcul de plusieurs profils simultanément

### 3. **RegistryOperations** (`main/header/RegistryOperations.hpp`)
- **APIs natives RegXxx** : Performance maximale
- **Export/Import de hives** : Sauvegarde et restauration de registre
- **Remapping de SID** : Pour migration de profils
- **Opérations par lot** : Copie et fusion d'arbres de registre

### 4. **CompressionEngine** (`main/header/CompressionEngine.hpp`)
- **Intégration 7-Zip** : Structure prête pour le SDK 7-Zip
- **AES-256** : Chiffrement natif
- **Multi-threading** : Compression parallèle
- **NOTE** : Implémentation stub, nécessite intégration complète du SDK 7-Zip

## Refactorisation CoreAPI

L'ancien fichier monolithique `CoreApiExports.cpp` (64KB) a été divisé en :

1. **CoreApiExports_Core.cpp** : Lifecycle (Create, Initialize, Destroy)
2. **CoreApiExports_Profile.cpp** : Découverte et information de profils
3. **CoreApiExports_FileSystem.cpp** : Opérations fichiers et registre
4. **CoreApiExports_Internal.hpp** : Structures partagées

### Avantages
- ? Code organisé et maintenable
- ? Compilation plus rapide (modules indépendants)
- ? Responsabilités clairement séparées
- ? Thread-safe avec mutex sur cache

## Intégration dans Visual Studio

### Étape 1 : Ajouter les fichiers au projet DLL

```xml
<!-- Dans dll/dll.vcxproj, section <ClCompile> -->
<ClCompile Include="CoreApiExports_Core.cpp" />
<ClCompile Include="CoreApiExports_Profile.cpp" />
<ClCompile Include="CoreApiExports_FileSystem.cpp" />
<ClCompile Include="..\main\core\FileOperations.cpp" />
<ClCompile Include="..\main\core\ProfileSizeCalculator.cpp" />
<ClCompile Include="..\main\core\RegistryOperations.cpp" />
<ClCompile Include="..\main\core\CompressionEngine.cpp" />

<!-- Section <ClInclude> -->
<ClInclude Include="CoreApiExports_Internal.hpp" />
<ClInclude Include="..\main\header\FileOperations.hpp" />
<ClInclude Include="..\main\header\ProfileSizeCalculator.hpp" />
<ClInclude Include="..\main\header\RegistryOperations.hpp" />
<ClInclude Include="..\main\header\CompressionEngine.hpp" />
```

### Étape 2 : Ajouter les fichiers au projet UI (C#)

```xml
<!-- Dans ui/ui.csproj -->
<Compile Include="Interop\CoreApiNative_FileSystem.cs" />
```

### Étape 3 : Compiler

```bash
# Compiler le C++ (Release x64)
msbuild dll\dll.vcxproj /p:Configuration=Release /p:Platform=x64

# Compiler le C#
msbuild ui\ui.csproj /p:Configuration=Release /p:Platform=AnyCPU
```

## Utilisation des Nouvelles APIs

### Exemple 1 : Copie de fichier avec progression

```csharp
using OpenWizz.UI.Interop;

// Callback de progression
void OnProgress(string status, int percent)
{
    Console.WriteLine($"{percent}% - {status}");
}

// Copier avec callback natif
var callback = Marshal.GetFunctionPointerForDelegate(
    new Action<string, int>(OnProgress));
    
bool success = CoreApiNative_FileSystem.CoreApi_CopyFile(
    @"C:\Source\file.txt",
    @"C:\Dest\file.txt",
    failIfExists: false,
    callback);
```

### Exemple 2 : Calcul de taille parallèle

```csharp
// Calculer taille d'un profil (parallèle)
ulong size = CoreApiNative_FileSystem.CoreApi_CalculateProfileSize(
    @"C:\Users\John",
    useParallel: true);

Console.WriteLine($"Profile size: {size / (1024 * 1024)} MB");

// Calculer plusieurs profils en batch
string[] paths = { @"C:\Users\John", @"C:\Users\Jane", @"C:\Users\Bob" };
ulong[] sizes = new ulong[paths.Length];

CoreApiNative_FileSystem.CoreApi_CalculateMultipleProfileSizes(
    paths,
    paths.Length,
    sizes,
    useParallel: true);

for (int i = 0; i < paths.Length; i++)
{
    Console.WriteLine($"{paths[i]}: {sizes[i] / (1024 * 1024)} MB");
}
```

### Exemple 3 : Opérations de registre

```csharp
// Exporter registre utilisateur
bool exported = CoreApiNative_FileSystem.CoreApi_ExportUserRegistry(
    "S-1-5-21-...",
    @"C:\Backup\user_registry.reg");

// Remapper SID (migration)
bool remapped = CoreApiNative_FileSystem.CoreApi_RemapSidInRegistry(
    "S-1-5-21-OLD...",
    "S-1-5-21-NEW...");

// Obtenir chemin de profil depuis registre
var pathBuffer = new StringBuilder(260);
bool found = CoreApiNative_FileSystem.CoreApi_GetProfilePathFromRegistry(
    "S-1-5-21-...",
    pathBuffer,
    pathBuffer.Capacity);

if (found)
{
    Console.WriteLine($"Profile path: {pathBuffer}");
}
```

## Performance Attendue

### Avant (C#)
- Copie de fichiers : 50-80 MB/s
- Calcul de taille : 1 thread, ~200 MB/s
- Opérations registre : Overhead P/Invoke

### Après (C++ natif)
- Copie de fichiers : 150-300 MB/s (CopyFileEx)
- Calcul de taille : 8 threads, ~1.2 GB/s
- Opérations registre : Direct RegXxx, 3-5x plus rapide

## TODO - Intégration 7-Zip

Pour activer la compression native :

1. Télécharger le SDK 7-Zip : https://www.7-zip.org/sdk.html
2. Ajouter `7z.dll` ou linker statiquement avec `7z.lib`
3. Implémenter les interfaces :
   - `IArchiveUpdateCallback` (création d'archives)
   - `IArchiveExtractCallback` (extraction)
   - `ISequentialInStream` / `ISequentialOutStream`

4. Exemple d'initialisation :
```cpp
HMODULE h7z = LoadLibraryW(L"7z.dll");
CreateObjectFunc createObject = 
    (CreateObjectFunc)GetProcAddress(h7z, "CreateObject");

IOutArchive* outArchive = nullptr;
createObject(&CLSID_CFormat7z, &IID_IOutArchive, (void**)&outArchive);
```

## Tests de Validation

Après intégration, exécuter :

```bash
# Test compilation C++
msbuild /t:Rebuild /p:Configuration=Release /p:Platform=x64

# Test compilation C#
dotnet build ui/ui.csproj --configuration Release

# Test d'intégration
dotnet test tests/IntegrationTests.csproj
```

## Notes Importantes

?? **Compatibilité** : Tous les exports utilisent `__stdcall` pour compatibilité P/Invoke

?? **Thread Safety** : Le cache de profils est protégé par mutex

?? **Gestion d'Erreurs** : Tous les exports C++ capturent les exceptions

?? **Marshaling** : Utiliser `CharSet.Unicode` pour toutes les strings

## Support

Pour questions ou problèmes :
- Vérifier `docs/OPTIMIZATION_CPP_OVER_CSHARP.md`
- Consulter les commentaires dans les headers (.hpp)
- Tester avec `PerformanceBenchmarks.cpp`

---

**Auteur** : OpenWizz Contributors  
**Dernière mise à jour** : 2025-01-17  
**Version** : 4.0.0

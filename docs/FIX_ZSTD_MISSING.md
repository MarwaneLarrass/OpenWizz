# FIX : Erreur LNK1181 - zstd.lib Manquant

## 🎯 Problème

```
LINK : fatal error LNK1181: impossible d'ouvrir le fichier en entrée 'zstd.lib'
```

La bibliothèque **Zstandard** (compression haute performance) est manquante.

---

## ✅ Solution 1 : Installer zstd via vcpkg (RECOMMANDÉ)

### Étape 1 : Installer vcpkg

```powershell
# Cloner vcpkg dans C:\tools\
cd C:\
git clone https://github.com/Microsoft/vcpkg.git C:\tools\vcpkg
cd C:\tools\vcpkg
.\bootstrap-vcpkg.bat
```

### Étape 2 : Installer zstd

```powershell
# Installer zstd pour x64
.\vcpkg install zstd:x64-windows-static

# Intégrer avec Visual Studio
.\vcpkg integrate install
```

### Étape 3 : Configurer le projet

Ajouter dans `lib\OpenWizz.Core.vcxproj` (avant `</Project>`) :

```xml
<Import Project="C:\tools\vcpkg\scripts\buildsystems\msbuild\vcpkg.targets" />
```

---

## ✅ Solution 2 : Télécharger zstd Manuellement

### Étape 1 : Télécharger

Aller sur : https://github.com/facebook/zstd/releases/latest

Télécharger : `zstd-v1.5.5-win64.zip` (ou version plus récente)

### Étape 2 : Extraire

```powershell
# Extraire dans le projet
Expand-Archive -Path "zstd-v1.5.5-win64.zip" -DestinationPath "C:\Users\FuzeX\source\repos\Sartome\OpenWizz\external\zstd"
```

### Étape 3 : Configurer lib\OpenWizz.Core.vcxproj

Chercher `<AdditionalLibraryDirectories>` et ajouter :

```xml
<ItemDefinitionGroup Condition="'$(Configuration)|$(Platform)'=='Debug|x64'">
  <Link>
    <AdditionalLibraryDirectories>$(SolutionDir)external\zstd\lib;%(AdditionalLibraryDirectories)</AdditionalLibraryDirectories>
    <AdditionalDependencies>zstd.lib;%(AdditionalDependencies)</AdditionalDependencies>
  </Link>
</ItemDefinitionGroup>

<ItemDefinitionGroup Condition="'$(Configuration)|$(Platform)'=='Release|x64'">
  <Link>
    <AdditionalLibraryDirectories>$(SolutionDir)external\zstd\lib;%(AdditionalLibraryDirectories)</AdditionalLibraryDirectories>
    <AdditionalDependencies>zstd.lib;%(AdditionalDependencies)</AdditionalDependencies>
  </Link>
</ItemDefinitionGroup>
```

---

## ✅ Solution 3 : Désactiver zstd (Si Non Utilisé)

### Vérifier l'utilisation

```powershell
# Chercher où zstd est utilisé
Get-ChildItem -Recurse -Filter "*.cpp" | Select-String -Pattern "zstd" | Select-Object Path, LineNumber
```

### Si zstd n'est pas critique

Commenter les includes dans les fichiers concernés :

```cpp
// #include <zstd.h>
// Code qui utilise zstd...
```

Et retirer `zstd.lib` des dépendances du projet.

---

## ✅ Solution 4 : Build zstd depuis les Sources

### Étape 1 : Cloner

```powershell
cd C:\Users\FuzeX\source\repos\Sartome\OpenWizz\external
git clone https://github.com/facebook/zstd.git
cd zstd\build\VS2010
```

### Étape 2 : Ouvrir zstd.sln dans Visual Studio

```powershell
# Ouvrir la solution
start zstd.sln
```

### Étape 3 : Compiler en Release x64

1. Configuration → Release
2. Platform → x64
3. Build → Build Solution

### Étape 4 : Copier les fichiers

```powershell
# Copier zstd.lib et zstd.dll
Copy-Item "zstd\build\VS2010\bin\x64_Release\zstd.lib" -Destination "C:\Users\FuzeX\source\repos\Sartome\OpenWizz\lib\bin\Release\"
Copy-Item "zstd\build\VS2010\bin\x64_Release\zstd.dll" -Destination "C:\Users\FuzeX\source\repos\Sartome\OpenWizz\lib\bin\Release\"
```

---

## 🚀 Après Installation

### Recompiler

```powershell
# Clean solution
msbuild OpenWizz.sln /t:Clean

# Rebuild
msbuild OpenWizz.sln /t:Rebuild /p:Configuration=Release /p:Platform=x64
```

### Vérifier

```powershell
# Vérifier que OpenWizz.Core.lib est créé
Test-Path "lib\bin\Release\x64\OpenWizz.Core.lib"
# Doit retourner True
```

---

## 📋 Résumé Rapide

**Option la plus simple** : Solution 1 (vcpkg)

```powershell
# 3 commandes seulement
git clone https://github.com/Microsoft/vcpkg.git C:\tools\vcpkg
C:\tools\vcpkg\bootstrap-vcpkg.bat
C:\tools\vcpkg\vcpkg install zstd:x64-windows-static
C:\tools\vcpkg\vcpkg integrate install
```

Puis recompiler le projet.

---

## ⚠️ Warnings Non Bloquants

Les autres warnings sont **non critiques** :

### Warning C4099 (class/struct)
```cpp
// Dans AsyncCopyEngine.hpp ligne 91
// Remplacer 'class' par 'struct' ou vice-versa pour cohérence
```

### Warning CS0618 (LocalizationService obsolète)
```
// Ces warnings ne bloquent pas la compilation
// Migration vers .resx recommandée mais pas urgente
```

---

**Prochaine action** : Choisir la Solution 1 (vcpkg) et installer zstd.

---

**Auteur** : GitHub Copilot + OpenWizz Team  
**Date** : 2025  
**Status** : 📋 **GUIDE DE RÉSOLUTION ZSTD.LIB**

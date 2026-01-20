# MIGRATION VERS ARCHITECTURE STANDALONE

## 🎯 Objectif

Transformer OpenWizz en application **standalone** avec un seul EXE autonome :
- **OpenWizz.UI.exe** : Application .NET 10 self-contained
- **OpenWizzCore.dll** : DLL C++ compilée en linkage statique (/MT)
- **Aucune dépendance externe** : Pas de VC++ Redistributable, pas de .NET Runtime externe

---

## 📊 Architecture Actuelle vs Cible

### ❌ Avant (Architecture Dispersée)

```
Solution OpenWizz
├─ OpenWizz.vcxproj (EXE C++)
├─ lib\OpenWizz.Core.vcxproj (LIB statique)
├─ dll\dll.vcxproj (DLL avec CRT dynamique /MD)
├─ main\main.vcxproj (Ancien main)
├─ ui\OpenWizz.UI.csproj (.NET 10)
└─ Dépendances:
   ├─ VC++ Redistributable (requis pour dll.vcxproj)
   └─ .NET 10 Runtime (requis pour ui)
```

**Problèmes** :
- ❌ DLL C++ dépend du CRT dynamique → Besoin du Redistributable
- ❌ .NET 10 framework-dependent → Besoin du runtime .NET
- ❌ Plusieurs EXE/DLL → Déploiement complexe
- ❌ Risque de "DLL Hell" (conflits de versions)

### ✅ Après (Architecture Standalone)

```
OpenWizz.UI.exe (STANDALONE)
├─ Runtime .NET 10 embarqué (self-contained)
├─ OpenWizzCore.dll (C++ /MT statique)
│  ├─ Security operations
│  ├─ Profile management
│  └─ Aucune dépendance CRT externe
└─ Ressources (images, strings) embarquées

Installation MSI
├─ Copie OpenWizz.UI.exe dans C:\Program Files\
├─ Crée raccourcis
└─ Inscrit dans Ajout/Suppression programmes
```

**Avantages** :
- ✅ **Zéro dépendance** : Tout est dans l'EXE
- ✅ **Déploiement simple** : 1 fichier à copier
- ✅ **Pas de Redistributable** : /MT inclut tout
- ✅ **Pas de DLL Hell** : Tout est statique

---

## 🔧 Étape 1 : Configurer C++ en Linkage Statique (/MT)

### 1.1 Modifier `dll\dll.vcxproj`

Cherchez les sections `<RuntimeLibrary>` et modifiez :

```xml
<!-- AVANT (CRT Dynamique) -->
<ItemDefinitionGroup Condition="'$(Configuration)|$(Platform)'=='Debug|x64'">
  <ClCompile>
    <RuntimeLibrary>MultiThreadedDebugDLL</RuntimeLibrary>  <!-- /MDd -->
  </ClCompile>
</ItemDefinitionGroup>

<ItemDefinitionGroup Condition="'$(Configuration)|$(Platform)'=='Release|x64'">
  <ClCompile>
    <RuntimeLibrary>MultiThreadedDLL</RuntimeLibrary>  <!-- /MD -->
  </ClCompile>
</ItemDefinitionGroup>
```

```xml
<!-- APRÈS (CRT Statique) -->
<ItemDefinitionGroup Condition="'$(Configuration)|$(Platform)'=='Debug|x64'">
  <ClCompile>
    <RuntimeLibrary>MultiThreadedDebug</RuntimeLibrary>  <!-- /MTd -->
  </ClCompile>
</ItemDefinitionGroup>

<ItemDefinitionGroup Condition="'$(Configuration)|$(Platform)'=='Release|x64'">
  <ClCompile>
    <RuntimeLibrary>MultiThreaded</RuntimeLibrary>  <!-- /MT -->
  </ClCompile>
</ItemDefinitionGroup>
```

**Impact** : La DLL inclura maintenant le CRT statiquement → Pas besoin du Redistributable.

### 1.2 Modifier `lib\OpenWizz.Core.vcxproj`

Même changement pour la bibliothèque Core :

```xml
<RuntimeLibrary>MultiThreaded</RuntimeLibrary>  <!-- Release -->
<RuntimeLibrary>MultiThreadedDebug</RuntimeLibrary>  <!-- Debug -->
```

### 1.3 Vérifier les Dépendances Externes

Assurez-vous que **toutes** les bibliothèques tierces sont aussi en `/MT` :

```powershell
# PowerShell - Vérifier les dépendances d'une DLL
dumpbin /DEPENDENTS "dll\bin\Release\OpenWizzCore.dll"
```

**Résultat attendu** :
```
KERNEL32.dll
USER32.dll
ADVAPI32.dll
# PAS de msvcr140.dll, msvcp140.dll, vcruntime140.dll
```

---

## 🔧 Étape 2 : Configurer .NET en Self-Contained

### 2.1 Modifier `ui\OpenWizz.UI.csproj`

```xml
<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup>
    <OutputType>WinExe</OutputType>
    <TargetFramework>net10.0-windows10.0.17763.0</TargetFramework>
    <UseWPF>true</UseWPF>
    
    <!-- AJOUT : Self-Contained -->
    <PublishSelfContained>true</PublishSelfContained>
    <RuntimeIdentifier>win-x64</RuntimeIdentifier>
    
    <!-- AJOUT : Single File -->
    <PublishSingleFile>true</PublishSingleFile>
    <IncludeNativeLibrariesForSelfExtract>true</IncludeNativeLibrariesForSelfExtract>
    
    <!-- AJOUT : Trimming (optionnel - réduit la taille) -->
    <PublishTrimmed>true</PublishTrimmed>
    <TrimMode>link</TrimMode>
    
    <!-- AJOUT : Compression (optionnel - réduit encore plus) -->
    <EnableCompressionInSingleFile>true</EnableCompressionInSingleFile>
  </PropertyGroup>
  
  <!-- Embarquer la DLL C++ -->
  <ItemGroup>
    <Content Include="..\dll\bin\Release\OpenWizzCore.dll">
      <CopyToOutputDirectory>PreserveNewest</CopyToOutputDirectory>
    </Content>
  </ItemGroup>
</Project>
```

**Impact** :
- `PublishSelfContained=true` : Embarque le runtime .NET 10
- `PublishSingleFile=true` : 1 seul EXE (au lieu de 100+ fichiers)
- `IncludeNativeLibrariesForSelfExtract=true` : Embarque OpenWizzCore.dll
- `PublishTrimmed=true` : Retire le code .NET inutilisé (50MB → 30MB)

### 2.2 Tester le Build Self-Contained

```powershell
# Build en mode Release
dotnet publish ui\OpenWizz.UI.csproj -c Release -r win-x64 --self-contained

# Résultat attendu :
# ui\bin\Release\net10.0-windows10.0.17763.0\win-x64\publish\OpenWizz.UI.exe
# Taille : ~35-45 MB (au lieu de 500 KB + 100 fichiers)
```

---

## 🔧 Étape 3 : Réorganiser la Structure du Projet

### 3.1 Supprimer les Projets Obsolètes

**Projets à garder** :
- ✅ `dll\dll.vcxproj` → Renommer en `OpenWizzCore.vcxproj`
- ✅ `lib\OpenWizz.Core.vcxproj` → Fusionner dans dll
- ✅ `ui\OpenWizz.UI.csproj` → Projet principal
- ✅ `tests\OpenWizz.Tests.csproj` → Tests unitaires

**Projets à supprimer/archiver** :
- ❌ `OpenWizz.vcxproj` (ancien EXE C++ standalone)
- ❌ `main\main.vcxproj` (ancien main)
- ❌ `main\tests\TestRunner.vcxproj` (vieux tests)

### 3.2 Renommer et Consolider

**Avant** :
```
dll\dll.vcxproj → Nom générique
lib\OpenWizz.Core.vcxproj → Code séparé
```

**Après** :
```
native\OpenWizzCore.vcxproj → Nom clair, tout le code C++
```

**Migration** :
1. Créer dossier `native\`
2. Copier tout le contenu de `dll\` et `lib\` dans `native\`
3. Fusionner les sources
4. Mettre à jour les références dans `ui\OpenWizz.UI.csproj`

---

## 🔧 Étape 4 : Créer l'Installateur MSI

### 4.1 Structure de l'Installateur

```
setup\
├─ Product.wxs (Configuration WiX)
├─ OpenWizz.ico (Icône)
└─ License.rtf (Licence)
```

### 4.2 `setup\Product.wxs`

```xml
<?xml version="1.0" encoding="UTF-8"?>
<Wix xmlns="http://schemas.microsoft.com/wix/2006/wi">
  <Product Id="*" 
           Name="OpenWizz Migration Tool" 
           Language="1033" 
           Version="2.0.0.0" 
           Manufacturer="OpenWizz Contributors" 
           UpgradeCode="YOUR-GUID-HERE">
    
    <Package InstallerVersion="500" Compressed="yes" InstallScope="perMachine" />
    
    <!-- Demander l'élévation Admin -->
    <Property Id="ALLUSERS" Value="1" />
    
    <!-- Vérifier Windows 10/11 -->
    <Condition Message="Windows 10 or higher is required.">
      <![CDATA[Installed OR (VersionNT >= 603)]]>
    </Condition>
    
    <!-- Structure de l'installation -->
    <Directory Id="TARGETDIR" Name="SourceDir">
      <Directory Id="ProgramFiles64Folder">
        <Directory Id="ManufacturerFolder" Name="OpenWizz">
          <Directory Id="INSTALLFOLDER" Name="MigrationTool">
            
            <!-- L'EXE principal -->
            <Component Id="MainExecutable" Guid="YOUR-GUID-HERE">
              <File Id="OpenWizzExe" 
                    Source="..\ui\bin\Release\net10.0-windows10.0.17763.0\win-x64\publish\OpenWizz.UI.exe" 
                    KeyPath="yes" 
                    Checksum="yes">
                
                <!-- Raccourci Bureau -->
                <Shortcut Id="DesktopShortcut"
                          Directory="DesktopFolder"
                          Name="OpenWizz Migration"
                          Description="User Profile Migration Tool"
                          WorkingDirectory="INSTALLFOLDER"
                          Icon="OpenWizz.ico"
                          IconIndex="0"
                          Advertise="yes" />
                
                <!-- Raccourci Menu Démarrer -->
                <Shortcut Id="StartMenuShortcut"
                          Directory="ProgramMenuDir"
                          Name="OpenWizz Migration"
                          Description="User Profile Migration Tool"
                          WorkingDirectory="INSTALLFOLDER"
                          Icon="OpenWizz.ico"
                          IconIndex="0"
                          Advertise="yes" />
              </File>
            </Component>
            
          </Directory>
        </Directory>
      </Directory>
      
      <!-- Menu Démarrer -->
      <Directory Id="ProgramMenuFolder">
        <Directory Id="ProgramMenuDir" Name="OpenWizz" />
      </Directory>
      
      <!-- Bureau -->
      <Directory Id="DesktopFolder" Name="Desktop" />
    </Directory>
    
    <!-- Icône -->
    <Icon Id="OpenWizz.ico" SourceFile="OpenWizz.ico" />
    
    <!-- Installation -->
    <Feature Id="ProductFeature" Title="OpenWizz" Level="1">
      <ComponentRef Id="MainExecutable" />
    </Feature>
    
    <!-- Interface utilisateur -->
    <UIRef Id="WixUI_Minimal" />
    <UIRef Id="WixUI_ErrorProgressText" />
    
  </Product>
</Wix>
```

### 4.3 Compiler l'Installateur

```powershell
# Installer WiX Toolset v5
dotnet tool install --global wix

# Compiler le MSI
wix build setup\Product.wxs -o setup\bin\OpenWizz-Setup.msi

# Résultat : setup\bin\OpenWizz-Setup.msi (~40 MB)
```

---

## 📊 Comparaison Tailles

| Configuration | Taille Totale | Fichiers | Dépendances |
|---------------|---------------|----------|-------------|
| **Avant (Framework-Dependent)** | 2 MB | 100+ | VC++ Redist + .NET Runtime |
| **Après (Self-Contained + /MT)** | 45 MB | 1 | Aucune |
| **Après + Trimmed** | 35 MB | 1 | Aucune |
| **Après + Trimmed + Compressed** | 28 MB | 1 | Aucune |

---

## ✅ Checklist de Migration

### Phase 1 : Linkage Statique C++
- [ ] Modifier `dll\dll.vcxproj` : `/MT` au lieu de `/MD`
- [ ] Modifier `lib\OpenWizz.Core.vcxproj` : `/MT`
- [ ] Recompiler en Release
- [ ] Vérifier avec `dumpbin /DEPENDENTS` : Pas de msvcr*.dll

### Phase 2 : Self-Contained .NET
- [ ] Modifier `ui\OpenWizz.UI.csproj` : Ajouter `<PublishSelfContained>true</PublishSelfContained>`
- [ ] Ajouter `<PublishSingleFile>true</PublishSingleFile>`
- [ ] Tester : `dotnet publish -c Release -r win-x64 --self-contained`
- [ ] Vérifier : 1 seul fichier .exe généré

### Phase 3 : Réorganisation
- [ ] Créer dossier `native\`
- [ ] Fusionner `dll\` et `lib\` dans `native\`
- [ ] Renommer `dll.vcxproj` → `OpenWizzCore.vcxproj`
- [ ] Archiver anciens projets (OpenWizz.vcxproj, main\*)

### Phase 4 : Installateur MSI
- [ ] Créer `setup\Product.wxs`
- [ ] Compiler avec WiX Toolset
- [ ] Tester l'installation sur machine vierge
- [ ] Vérifier : Aucune erreur "DLL manquante"

---

## 🧪 Tests de Validation

### Test 1 : Machine Vierge (Sans Redistributable)

```powershell
# Sur une VM Windows 10 fraîche (sans VC++ Redist ni .NET)
.\OpenWizz.UI.exe

# Résultat attendu : ✅ Lance sans erreur
# Si erreur "VCRUNTIME140.dll manquante" → ❌ /MT pas activé
```

### Test 2 : Vérifier les Dépendances

```powershell
# Vérifier les DLL requises
dumpbin /DEPENDENTS ui\bin\Release\net10.0-windows10.0.17763.0\win-x64\publish\OpenWizz.UI.exe

# Résultat attendu :
# KERNEL32.dll
# USER32.dll
# (Pas de msvcr*.dll, pas de msvcp*.dll)
```

### Test 3 : Taille du Package

```powershell
Get-ChildItem "ui\bin\Release\net10.0-windows10.0.17763.0\win-x64\publish\OpenWizz.UI.exe" | 
    Select-Object Name, @{N="Size (MB)";E={[math]::Round($_.Length / 1MB, 2)}}

# Résultat attendu : 28-45 MB
```

---

## 📝 Notes Importantes

### Pourquoi /MT et pas /MD ?

| Option | Description | Avantage | Inconvénient |
|--------|-------------|----------|--------------|
| **/MD** | CRT dynamique (DLL externe) | Fichier plus petit (~500 KB) | Nécessite Redistributable |
| **/MT** | CRT statique (inclus dans l'EXE/DLL) | Zéro dépendance | Fichier plus gros (~1-2 MB) |

**Pour un outil de migration**, `/MT` est **obligatoire** :
- ✅ Pas de dépendance → Pas de risque d'échec installation
- ✅ Fonctionne sur toute machine Windows 10/11
- ✅ Pas de conflit de version de CRT

### Pourquoi Self-Contained .NET ?

| Option | Description | Taille | Dépendance |
|--------|-------------|--------|------------|
| **Framework-Dependent** | Utilise le runtime .NET installé | ~500 KB | .NET Runtime requis |
| **Self-Contained** | Embarque le runtime | ~40 MB | Aucune |

**Pour un outil de migration**, Self-Contained est **recommandé** :
- ✅ Fonctionne sur toute machine (même sans .NET)
- ✅ Version .NET garantie (pas de conflit)
- ❌ Fichier plus gros (mais acceptable en 2025)

---

## 🎉 Résultat Final

**Avant** :
```
Installation :
1. Installer VC++ Redistributable
2. Installer .NET 10 Runtime
3. Copier OpenWizz.UI.exe + 10 DLLs
4. Risque de conflit de versions
```

**Après** :
```
Installation :
1. Double-cliquer OpenWizz-Setup.msi
2. C'est tout ! ✅
```

**Déploiement** :
- 1 fichier MSI (~40 MB)
- Aucune dépendance externe
- Fonctionne sur Windows 10/11 out-of-the-box

---

**Auteur** : GitHub Copilot + OpenWizz Team  
**Date** : 2025  
**Status** : 📋 **PLAN DÉTAILLÉ PRÊT POUR IMPLÉMENTATION**

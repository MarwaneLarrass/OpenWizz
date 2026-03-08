# OpenWizz — Project Restructuring Plan

## 1. Current Structure (problème)

```
OpenWizz/
├── .github/workflows/ci.yml
├── AI/                              # AI docs, non-standard location
├── dll/                             # C++ DLL project (exports for C# P/Invoke)
│   ├── dll.vcxproj
│   ├── *.cpp / *.hpp / *.h
│   └── dll.slnx
├── docs/                            # Architecture.md, README.md, TESTING.md
├── lib/                             # C++ static library (OpenWizz.Core.vcxproj)
│   ├── OpenWizz.Core.vcxproj
│   ├── pch.cpp / pch.h
│   └── vcpkg.json
├── main/                            # MIXED: CLI app + ALL shared C++ source
│   ├── main.cpp / main.vcxproj      #   CLI entry point
│   ├── core/                        #   Shared core logic (compiled by lib/)
│   ├── cpu/                         #   CPU feature detection
│   ├── crypto/                      #   Cryptographic engine
│   ├── header/                      #   ALL .hpp headers (shared by every project)
│   ├── integrity/                   #   Integrity verification
│   ├── interop/                     #   C++ ↔ C# interop
│   ├── io/                          #   I/O & compression
│   ├── privacy/                     #   Sanitization filter
│   ├── system/                      #   System-level ops
│   ├── tests/                       #   C++ test runner (TestRunner.vcxproj)
│   ├── ui/                          #   C++ UI helpers
│   └── util/                        #   Utility functions
├── tests/OpenWizz.Tests/            # C# xUnit tests
├── tools/                           # Build helper scripts
├── ui/                              # C# WPF project (OpenWizz.UI.csproj)
├── vcpkg/ / vcpkg_installed/        # Package manager
├── x64/                             # Build output left at root
├── *.ps1 scripts at root            # Scattered scripts
├── LICENSE.txt                       # Non-standard name
├── QUICKSTART.md                     # No README.md
└── OpenWizz.sln
```

### Problèmes identifiés

| # | Problème | Impact |
|---|----------|--------|
| 1 | `main/` est à la fois l'application CLI **et** le dépôt de tout le code source partagé C++ | Confusion, couplage fort |
| 2 | `header/` est enfoui dans `main/` mais utilisé par `lib/`, `dll/`, `tests/` | Chemins relatifs fragiles (`../main/header/`) |
| 3 | Tests C++ dans `main/tests/`, tests C# dans `tests/` | Pas de séparation claire |
| 4 | Scripts éparpillés à la racine et dans `tools/` | Désordre |
| 5 | Pas de `README.md` à la racine | Non-conventionnel open source |
| 6 | Pas de `CONTRIBUTING.md` | Frein aux contributions |
| 7 | `LICENSE.txt` au lieu de `LICENSE` | Convention GitHub non respectée |
| 8 | `AI/` à la racine | Polluant, non-standard |
| 9 | Dossier de build `x64/` à la racine | Devrait être ignoré / sous `build/` |

---

## 2. Structure Proposée

```
OpenWizz/
│
├── .github/
│   └── workflows/ci.yml
│
├── docs/
│   ├── Architecture.md
│   ├── TESTING.md
│   └── ai/                          # Déplacé depuis AI/
│       ├── Init.txt
│       ├── Sow.txt
│       └── Transwiz project.txt
│
├── scripts/                          # TOUS les scripts utilitaires
│   ├── RunAllTests.bat
│   ├── RunAllTests.ps1
│   ├── cleanup.ps1
│   ├── fix_filters.ps1
│   ├── fix_vcxproj.ps1
│   ├── install-vcpkg.ps1
│   ├── install-zstd.ps1
│   ├── kill_openwizz.cmd
│   ├── KillOpenWizz.cpp
│   └── verify_sync.ps1
│
├── src/
│   ├── native/                       # ══ Tout le C++ ══
│   │   ├── include/                  # Headers partagés (ex main/header/)
│   │   │   └── *.hpp
│   │   ├── core/                     # Logique métier (ex main/core/)
│   │   ├── cpu/                      # Détection CPU (ex main/cpu/)
│   │   ├── crypto/                   # Moteur crypto (ex main/crypto/)
│   │   ├── integrity/                # Vérification intégrité
│   │   ├── interop/                  # Interop C++ ↔ C#
│   │   ├── io/                       # I/O, compression
│   │   ├── privacy/                  # Filtre sanitisation
│   │   ├── system/                   # Opérations système
│   │   ├── ui/                       # Helpers UI C++
│   │   ├── util/                     # Utilitaires
│   │   │
│   │   ├── app/                      # CLI (ex main/)
│   │   │   ├── main.cpp
│   │   │   ├── main.vcxproj
│   │   │   ├── main.vcxproj.filters
│   │   │   └── pch.h
│   │   │
│   │   ├── dll/                      # DLL exports (ex dll/)
│   │   │   ├── *.cpp, *.hpp, *.h
│   │   │   ├── dll.vcxproj
│   │   │   ├── dll.vcxproj.filters
│   │   │   └── dll.slnx
│   │   │
│   │   └── lib/                      # Bibliothèque statique (ex lib/)
│   │       ├── pch.cpp
│   │       ├── pch.h
│   │       ├── OpenWizz.Core.vcxproj
│   │       ├── OpenWizz.Core.vcxproj.filters
│   │       └── vcpkg.json
│   │
│   └── dotnet/                       # ══ Tout le C# / .NET ══
│       └── OpenWizz.UI/             # WPF (ex ui/)
│           ├── Converters/
│           ├── Core/
│           ├── Helpers/
│           ├── Installer/
│           ├── Interop/
│           ├── Models/
│           ├── Properties/
│           ├── Resources/
│           ├── Services/
│           ├── Styles/
│           ├── ViewModels/
│           ├── Views/
│           └── OpenWizz.UI.csproj
│
├── tests/
│   ├── native/                       # Tests C++ (ex main/tests/)
│   │   ├── TestRunner.vcxproj
│   │   ├── TestRunner.cpp
│   │   ├── Test_*.cpp
│   │   └── MigrationTestSuite*.cpp
│   │
│   └── dotnet/                       # Tests C# (ex tests/OpenWizz.Tests/)
│       └── OpenWizz.Tests/
│           ├── OpenWizz.Tests.csproj
│           └── (structure interne inchangée)
│
├── vcpkg/                            # Inchangé (submodule/clone)
│
├── .editorconfig
├── .gitattributes
├── .gitignore
├── CONTRIBUTING.md                    # NOUVEAU
├── Directory.Build.props
├── LICENSE                            # Renommé depuis LICENSE.txt
├── OpenWizz.sln
├── OWizz.ico
├── QUICKSTART.md
├── README.md                          # NOUVEAU
├── ResXManager.config.xml
└── vcpkg.json
```

---

## 3. Correspondance ancien → nouveau chemin

| Ancien chemin | Nouveau chemin |
|---------------|----------------|
| `main/header/*.hpp` | `src/native/include/*.hpp` |
| `main/core/*.cpp` | `src/native/core/*.cpp` |
| `main/cpu/*.cpp` | `src/native/cpu/*.cpp` |
| `main/crypto/*.cpp` | `src/native/crypto/*.cpp` |
| `main/integrity/*.cpp` | `src/native/integrity/*.cpp` |
| `main/interop/*.cpp` | `src/native/interop/*.cpp` |
| `main/io/*.cpp` | `src/native/io/*.cpp` |
| `main/privacy/*.cpp` | `src/native/privacy/*.cpp` |
| `main/system/*.cpp` | `src/native/system/*.cpp` |
| `main/ui/*.cpp` | `src/native/ui/*.cpp` |
| `main/util/*.cpp` | `src/native/util/*.cpp` |
| `main/main.cpp` | `src/native/app/main.cpp` |
| `main/main.vcxproj` | `src/native/app/main.vcxproj` |
| `main/pch.h` | `src/native/app/pch.h` |
| `dll/*` | `src/native/dll/*` |
| `lib/*` | `src/native/lib/*` |
| `ui/*` | `src/dotnet/OpenWizz.UI/*` |
| `main/tests/*` | `tests/native/*` |
| `tests/OpenWizz.Tests/*` | `tests/dotnet/OpenWizz.Tests/*` |
| `tools/*` | `scripts/*` |
| `AI/*` | `docs/ai/*` |
| `RunAllTests.bat` | `scripts/RunAllTests.bat` |
| `RunAllTests.ps1` | `scripts/RunAllTests.ps1` |
| `fix_vcxproj.ps1` | `scripts/fix_vcxproj.ps1` |
| `fix_filters.ps1` | `scripts/fix_filters.ps1` |
| `verify_sync.ps1` | `scripts/verify_sync.ps1` |
| `LICENSE.txt` | `LICENSE` |

---

## 4. Modifications des fichiers de build nécessaires

### 4.1 `OpenWizz.sln`

| Projet | Ancien chemin | Nouveau chemin |
|--------|---------------|----------------|
| OpenWizz.Core | `lib\OpenWizz.Core.vcxproj` | `src\native\lib\OpenWizz.Core.vcxproj` |
| main | `main\main.vcxproj` | `src\native\app\main.vcxproj` |
| dll | `dll\dll.vcxproj` | `src\native\dll\dll.vcxproj` |
| OpenWizz.UI | `ui\OpenWizz.UI.csproj` | `src\dotnet\OpenWizz.UI\OpenWizz.UI.csproj` |
| TestRunner | `main\tests\TestRunner.vcxproj` | `tests\native\TestRunner.vcxproj` |

### 4.2 `src/native/lib/OpenWizz.Core.vcxproj`

- **Tous** les `ClCompile Include="..\main\{module}\*.cpp"` deviennent `..\..\{module}\*.cpp` → relatif à `src/native/lib/`
- **Tous** les `ClInclude Include="..\main\header\*.hpp"` deviennent `..\include\*.hpp`
- Le `pch.cpp` et `pch.h` restent locaux

Nouveau calcul des chemins relatifs (depuis `src/native/lib/`) :
| Type | Ancien | Nouveau |
|------|--------|---------|
| Sources core | `..\main\core\*.cpp` | `..\core\*.cpp` |
| Sources system | `..\main\system\*.cpp` | `..\system\*.cpp` |
| Sources io | `..\main\io\*.cpp` | `..\io\*.cpp` |
| Sources util | `..\main\util\*.cpp` | `..\util\*.cpp` |
| Sources cpu | `..\main\cpu\*.cpp` | `..\cpu\*.cpp` |
| Sources crypto | `..\main\crypto\*.cpp` | `..\crypto\*.cpp` |
| Sources integrity | `..\main\integrity\*.cpp` | `..\integrity\*.cpp` |
| Sources interop | `..\main\interop\*.cpp` | `..\interop\*.cpp` |
| Sources privacy | `..\main\privacy\*.cpp` | `..\privacy\*.cpp` |
| Sources ui | `..\main\ui\*.cpp` | `..\ui\*.cpp` |
| Headers | `..\main\header\*.hpp` | `..\include\*.hpp` |

### 4.3 `src/native/app/main.vcxproj`

- Les `ClCompile Include="core\*.cpp"` deviennent `..\core\*.cpp`
- Les `ClCompile Include="io\*.cpp"` deviennent `..\io\*.cpp`
- Les `ClCompile Include="system\*.cpp"` deviennent `..\system\*.cpp`
- Les `ClCompile Include="util\*.cpp"` deviennent `..\util\*.cpp`
- Les `ClCompile Include="ui\*.cpp"` deviennent `..\ui\*.cpp`
- Les `ClInclude Include="header\*.hpp"` deviennent `..\include\*.hpp`
- `AdditionalIncludeDirectories` : `header;` → `..\include;`
- `ProjectReference` : `..\lib\OpenWizz.Core.vcxproj` → `..\lib\OpenWizz.Core.vcxproj` (inchangé car même niveau relatif)
- `AdditionalLibraryDirectories` : `$(SolutionDir)x64\$(Configuration)` → `$(SolutionDir)x64\$(Configuration)` (inchangé)

### 4.4 `src/native/dll/dll.vcxproj`

- `ProjectReference` : `..\lib\OpenWizz.Core.vcxproj` → `..\lib\OpenWizz.Core.vcxproj` (même niveau relatif)
- `ClCompile Include="..\main\util\EarlyDiagnostics.cpp"` → `..\util\EarlyDiagnostics.cpp`
- `AdditionalIncludeDirectories` : mettre à jour pour `..\include`

### 4.5 `tests/native/TestRunner.vcxproj`

- `ProjectReference` : `..\..\lib\OpenWizz.Core.vcxproj` → `..\..\src\native\lib\OpenWizz.Core.vcxproj`
- `ClInclude Include="..\header\*.hpp"` → `..\..\src\native\include\*.hpp`
- `AdditionalIncludeDirectories` : mettre à jour

### 4.6 `src/dotnet/OpenWizz.UI/OpenWizz.UI.csproj`

- Les paths DLL build output doivent être recalculés
- `$(SolutionDir)` references restent valides

### 4.7 `tests/dotnet/OpenWizz.Tests/OpenWizz.Tests.csproj`

- `ProjectReference` : `..\..\ui\OpenWizz.UI.csproj` → `..\..\src\dotnet\OpenWizz.UI\OpenWizz.UI.csproj`
- Paths DLL natif à ajuster

### 4.8 `Directory.Build.props`

- `VcpkgManifestRoot` : `$(MSBuildThisFileDirectory)` → inchangé (reste à la racine)
- `VcpkgInstalledDir` : inchangé

### 4.9 `.github/workflows/ci.yml`

- `dotnet publish ui/OpenWizz.UI.csproj` → `dotnet publish src/dotnet/OpenWizz.UI/OpenWizz.UI.csproj`
- Les `Get-ChildItem -Recurse -Filter` ne sont pas impactés (recherche récursive)

### 4.10 `#include` dans le code C++

- **Tous** les `#include` utilisant des chemins relatifs vers `header/` ou `../main/header/` doivent être vérifiés
- Si les `AdditionalIncludeDirectories` sont correctement configurés, les `#include "*.hpp"` sans chemin restent valides
- Les `#include "header/Foo.hpp"` devront devenir `#include "Foo.hpp"` ou `#include "include/Foo.hpp"` selon la convention

---

## 5. Contraintes CI/CD

- La structure est conçue pour supporter des builds parallèles C++ (MSBuild) et .NET (`dotnet build`)
- `vcpkg.json` reste à la racine pour la résolution globale
- `Directory.Build.props` reste à la racine pour s'appliquer à tous les projets .NET
- Les artefacts de build (`x64/`, `bin/`, `obj/`) sont déjà dans `.gitignore`

---

## 6. Ordre d'exécution recommandé

1. Commit/push l'état actuel (point de restauration)
2. Exécuter `scripts/migrate-structure.ps1` (le script de migration)
3. Vérifier que tous les fichiers sont au bon endroit
4. Exécuter `scripts/update-project-refs.ps1` (mise à jour des .vcxproj, .csproj, .sln)
5. Build complet : `msbuild OpenWizz.sln /m`
6. Exécuter les tests
7. Commit la nouvelle structure

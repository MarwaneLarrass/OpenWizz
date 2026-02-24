# OpenWizz Test Suite

Ce document décrit comment exécuter les tests du projet OpenWizz (C++ natif + C# managé).

## 🧪 Architecture des tests

| Suite | Emplacement | Language | Framework | Tests |
|---|---|---|---|---|
| **Natifs** | `main/tests/` | C++ | Custom | Migration, Crypto, VSS, ACL, EdgeCases (97 tests) |
| **Managés** | `tests/OpenWizz.Tests/` | C# | xUnit + FluentAssertions | Interop, Queue, Validation, Errors (135 tests) |

---

## ⚡ Lancement rapide

### Toutes les suites (recommandé)

```powershell
# Windows PowerShell / PowerShell 7
.\RunAllTests.ps1

# Batch (cmd.exe)
RunAllTests.bat
```

### Suites individuelles

```powershell
# Tests C++ uniquement
.\RunAllTests.ps1 -SkipCSharp

# Tests C# uniquement
.\RunAllTests.ps1 -SkipCpp

# Tests C# avec filtre (ex: seulement les tests d'interop)
.\RunAllTests.ps1 -SkipCpp -Filter "FullyQualifiedName~Interop"
```

---

## 🔧 Prérequis

### Build

Les deux projets de test doivent être compilés **avant** de lancer les tests :

```powershell
# Visual Studio (Ctrl+Shift+B)
# ou via MSBuild
msbuild ui\ui.sln /p:Configuration=Debug /p:Platform=x64
```

### Privilèges administrateur

Certains tests nécessitent des droits élevés :

| Test | Raison |
|---|---|
| `E2E_CompleteRoundTrip` | `NetUserAdd`/`NetUserDel` (création de comptes Windows) |
| `Test_VssSnapshot` | Volume Shadow Copy Service (VSS) |
| `Test_SecurityACL` | `SeBackupPrivilege` / `SeRestorePrivilege` |
| `[AdminFact]` C# | Validation des contrats P/Invoke avec privilèges |

**Sans élévation**, ces tests sont marqués `Skipped` (pas d'échec).

---

## 📊 Sortie exemple

```
═══════════════════════════════════════════════════════════════
  OpenWizz Unified Test Suite
═══════════════════════════════════════════════════════════════

Configuration: Debug
Repository:    C:\...\OpenWizz

⚠ Not running as Administrator - some tests may be skipped
   Admin tests require: VSS snapshots, NetUserAdd, SeBackupPrivilege

═══════════════════════════════════════════════════════════════
  C++ Native Tests (TestRunner.exe)
═══════════════════════════════════════════════════════════════

[====================] 97 tests from 12 test suites
[  PASSED  ] 94 tests
[  SKIPPED ] 3 tests (require admin)

✓ C++ tests passed

═══════════════════════════════════════════════════════════════
  C# Managed Tests (xUnit)
═══════════════════════════════════════════════════════════════

Passed! - Failed: 0, Passed: 135, Skipped: 0, Total: 135

✓ C# tests passed

═══════════════════════════════════════════════════════════════
  Test Summary
═══════════════════════════════════════════════════════════════

✓ All test suites passed ✓
```

---

## 🔍 Débogage

### Tests C++ (TestRunner.exe)

```powershell
# Lister les tests disponibles
main\tests\x64\Debug\TestRunner.exe --list

# Exécuter un test spécifique
main\tests\x64\Debug\TestRunner.exe --test E2E_CompleteRoundTrip

# Catégorie spécifique
main\tests\x64\Debug\TestRunner.exe --category security
```

### Tests C# (xUnit)

```powershell
# Via dotnet CLI
dotnet test tests/OpenWizz.Tests/OpenWizz.Tests.csproj --verbosity detailed

# Avec filtre
dotnet test tests/OpenWizz.Tests/OpenWizz.Tests.csproj `
    --filter "FullyQualifiedName~QueueManager"

# Via Visual Studio
# Ouvrir Test Explorer (Ctrl+E, T)
# Clic droit → Run/Debug
```

---

## 🚀 Intégration CI/CD

### GitHub Actions

```yaml
name: Tests

on: [push, pull_request]

jobs:
  test:
    runs-on: windows-latest
    steps:
      - uses: actions/checkout@v3
      
      - name: Setup MSBuild
        uses: microsoft/setup-msbuild@v1
      
      - name: Build
        run: msbuild ui\ui.sln /p:Configuration=Debug /p:Platform=x64
      
      - name: Run All Tests
        run: .\RunAllTests.ps1
        shell: powershell
```

### Azure Pipelines

```yaml
trigger:
  - master

pool:
  vmImage: 'windows-latest'

steps:
- task: VSBuild@1
  inputs:
    solution: 'ui\ui.sln'
    platform: 'x64'
    configuration: 'Debug'

- task: PowerShell@2
  inputs:
    filePath: 'RunAllTests.ps1'
    failOnStderr: true
  displayName: 'Run All Tests'
```

---

## 📝 Notes techniques

### Tests C# (xUnit)

- **AdminFactAttribute** : auto-skip sans droits admin (pas d'échec `ACCESS_DENIED`)
- **Win32ErrorMapper** : valide la conversion HRESULT → Exception typée
- **InteropContractTests** : vérifie l'alignement mémoire (`Marshal.SizeOf`) pour éviter la corruption P/Invoke
- **QueueManagerTests** : teste la gestion de la file + `CancellationToken`
- **SessionIntegrityTests** : GCM authentication, collision de profils, isolation WiFi

### Tests C++ (Custom Framework)

- **Test_E2E** : end-to-end avec création de comptes Windows réels
- **Test_Encryption** : AES-256-GCM + Argon2id
- **Test_VssSnapshot** : snapshots VSS pour fichiers verrouillés
- **Test_EdgeCases** : disque plein, archives corrompues, concurrence
- **Test_Performance** : benchmarks de throughput

---

## ❓ FAQ

**Q: Pourquoi certains tests sont-ils marqués `Skipped` ?**  
R: Ils nécessitent des droits administrateur. Lance PowerShell/cmd en tant qu'Administrateur.

**Q: `TestRunner.exe not found` — comment résoudre ?**  
R: Build le projet `TestRunner` dans Visual Studio (clic droit → Build).

**Q: Les tests C# échouent avec `OpenWizz.UI.dll not found`**  
R: Build le projet `OpenWizz.UI` d'abord (dépendance du projet de test).

**Q: Comment exécuter uniquement les tests d'interop ?**  
R: `.\RunAllTests.ps1 -SkipCpp -Filter "FullyQualifiedName~Interop"`

**Q: Les tests VSS échouent avec `ERROR_SERVICE_DISABLED`**  
R: Démarre le service VSS : `net start vss` (requiert admin).

---

## 📚 Références

- [xUnit Documentation](https://xunit.net/)
- [FluentAssertions Documentation](https://fluentassertions.com/)
- [Visual Studio Test Explorer](https://learn.microsoft.com/en-us/visualstudio/test/run-unit-tests-with-test-explorer)
- [dotnet test CLI](https://learn.microsoft.com/en-us/dotnet/core/tools/dotnet-test)

# Documentation OpenWizz

Bienvenue dans la documentation technique d'OpenWizz, l'outil de migration de profils utilisateur Windows de nouvelle génération.

## 📚 Table des Matières

### Documents Principaux

1. **[Architecture Globale](Architecture.md)**
   - Vue d'ensemble du système
   - Communication entre les composants (C++/C#)
   - Flux de données et technologies utilisées
   - **Commencez ici si vous découvrez le projet**

2. **[Détails Techniques C++ Core](Core_Cpp.md)**
   - Architecture interne du cœur C++
   - Algorithmes clés (compression, chiffrement, VSS)
   - Gestion de la mémoire et performance
   - API d'exportation (DLL)
   - **Pour les développeurs C++ et contributeurs au cœur**

3. **[Interface et Logique C#](Client_CSharp.md)**
   - Architecture de l'application WPF
   - Pattern MVVM et services
   - Couche Interop (P/Invoke)
   - Fonctionnalités utilisateur
   - **Pour les développeurs UI et intégration**

4. **[Format de Fichier .wizz.zst](FileFormat.md)**
   - Spécification technique du format
   - Structure binaire et manifeste JSON
   - Chiffrement et intégrité
   - Validation et outils
   - **Pour comprendre le format de stockage**

5. **[Guide de Contribution](CONTRIBUTING.md)**
   - Comment contribuer au projet
   - Standards de code et tests
   - Workflow Git et Pull Requests
   - Rapporter des bugs et proposer des fonctionnalités
   - **Pour les contributeurs**

## 🎯 Guides de Lecture

### Vous êtes...

#### **Nouveau sur le Projet**
1. Lisez [Architecture.md](Architecture.md) pour comprendre la vue d'ensemble
2. Parcourez rapidement [Core_Cpp.md](Core_Cpp.md) section "Classes Principales"
3. Explorez [Client_CSharp.md](Client_CSharp.md) section "Fonctionnalités Utilisateur"

#### **Développeur C++**
1. [Core_Cpp.md](Core_Cpp.md) - Documentation complète du cœur
2. [Architecture.md](Architecture.md) section "API d'Exportation" - Interface DLL
3. Fichiers sources : `lib/`, `dll/`, `main/`

#### **Développeur C# / UI**
1. [Client_CSharp.md](Client_CSharp.md) - Documentation UI complète
2. [Architecture.md](Architecture.md) section "Interop" - Communication C++/C#
3. Fichiers sources : `ui/`

#### **Contributeur sur la Sécurité**
1. [Core_Cpp.md](Core_Cpp.md) section "Sécurité et Chiffrement"
2. [Architecture.md](Architecture.md) section "Sécurité et Intégrité"
3. [Client_CSharp.md](Client_CSharp.md) section "Sécurité et Privilèges"
4. [FileFormat.md](FileFormat.md) section "Chiffrement"

#### **Contributeur**
1. [CONTRIBUTING.md](CONTRIBUTING.md) - Guide complet de contribution
2. Lisez les documents pertinents à votre contribution
3. Suivez les standards et le workflow Git

## 🔧 Technologies Clés

### Côté C++ (Cœur)
- **C++23** avec MSVC v145
- **Zstandard** pour la compression
- **libsodium** pour le chiffrement
- **Windows SDK 10** pour VSS, Registry, Security
- **vcpkg** pour la gestion des dépendances

### Côté C# (Interface)
- **.NET 10** (dernière LTS)
- **WPF** pour l'interface graphique
- **LibraryImport** pour l'interop moderne
- **Microsoft.Extensions.DependencyInjection** pour l'IoC

## 📖 Structure de la Documentation

```
docs/
├── README.md                   # Ce fichier (index)
├── Architecture.md             # Vue d'ensemble du système
├── Core_Cpp.md                 # Détails C++ Core
├── Client_CSharp.md            # Détails Interface C#
├── FileFormat.md               # Spécification format .wizz.zst
└── CONTRIBUTING.md             # Guide de contribution
```

## 🚀 Démarrage Rapide

### Compiler le Projet

```bash
# Cloner le dépôt
git clone https://github.com/Sartome/OpenWizz.git
cd OpenWizz

# Restaurer les dépendances vcpkg
vcpkg integrate install

# Compiler en mode Release
msbuild OpenWizz.sln /p:Configuration=Release /p:Platform=x64
```

### Exécuter l'Interface

```bash
cd bin\x64\Release
OpenWizz.UI.exe
```

### Exécuter la CLI

```bash
cd bin\x64\Release
OpenWizz.exe export --user JohnDoe --output C:\Backup\john.wizz.zst
```

## 📝 Conventions de Code

### C++
- **Naming** : `PascalCase` pour classes, `camelCase` pour variables
- **Namespaces** : `MigrationTool::`
- **Erreurs** : Utiliser `OwResult<T>` (pattern Result)
- **Mémoire** : RAII et smart pointers (`std::unique_ptr`, `std::shared_ptr`)

### C#
- **Naming** : `PascalCase` pour public, `_camelCase` pour private
- **Async** : Toutes les méthodes async avec suffixe `Async`
- **Null Safety** : `nullable` activé, utiliser `?` et `!` judicieusement
- **XAML** : Indentation 4 espaces, attributs sur lignes séparées si > 3

## 🐛 Déboguer

### Activer les Logs Détaillés

**C++** :
```cpp
// main/header/Logging.hpp
OwLog::SetLogLevel(OwLogLevel::Debug);
```

**C#** :
```csharp
// App.xaml.cs
#if DEBUG
    System.Diagnostics.Debug.WriteLine("Debug mode active");
#endif
```

### Outils Recommandés

- **Visual Studio 2022** (v17.10+) avec charge de travail "Développement Desktop C++"
- **ReSharper** ou **Rider** pour le C# (optionnel)
- **WinDbg** pour le débogage natif avancé
- **PerfView** pour le profiling de performance

## 🤝 Contribuer

1. Lisez la documentation pertinente pour votre contribution
2. Créez une branche feature : `git checkout -b feature/ma-fonctionnalite`
3. Suivez les conventions de code
4. Testez votre code (unit tests + tests manuels)
5. Créez une Pull Request avec description détaillée

## 📊 Diagrammes

### Architecture Globale

```
┌─────────────────────┐
│   OpenWizz.UI (C#)  │  Interface graphique WPF
│      .NET 10        │
└──────────┬──────────┘
           │ P/Invoke (LibraryImport)
┌──────────▼──────────┐
│   OpenWizz.dll      │  Pont C++/C#
│     (C++)           │
└──────────┬──────────┘
           │ Static Link
┌──────────▼──────────┐
│  OpenWizz.Core      │  Cœur métier C++
│  (Static Library)   │  - Compression (Zstandard)
│                     │  - Chiffrement (libsodium)
└──────────┬──────────┘  - VSS, Registry, Security
           │
┌──────────▼──────────┐
│    Windows APIs     │
│  VSS, Registry, FS  │
└─────────────────────┘
```

### Flux d'Export

```
1. User → UI (Select Profile)
2. UI → CoreApiService (ExportProfileAsync)
3. CoreApiService → CoreApiInterop (P/Invoke)
4. CoreApiInterop → OpenWizz.dll (Native Call)
5. OpenWizz.dll → ProfileManager::ExportProfile
6. ProfileManager → VssHelper (Create Snapshot)
7. ProfileManager → AsyncFileOperations (Copy Files)
8. ProfileManager → Compression (Zstandard)
9. ProfileManager → Encryption (Optional, libsodium)
10. ProfileManager → Callbacks (Progress)
11. Callbacks → UI (Update Progress Bar)
12. Return Result → UI (Show Success/Error)
```

## 🔗 Liens Utiles

- [Dépôt GitHub](https://github.com/Sartome/OpenWizz)
- [Issues et Bugs](https://github.com/Sartome/OpenWizz/issues)
- [Discussions](https://github.com/Sartome/OpenWizz/discussions)

## 📄 Licence

OpenWizz est distribué sous licence **GNU General Public License v3.0** (GPL-3.0).

Voir [LICENSE](../LICENSE) pour plus de détails.

---

**Dernière mise à jour** : 2026-01-XX  
**Version** : 1.0.0-alpha  
**Auteurs** : Sartome et contributeurs

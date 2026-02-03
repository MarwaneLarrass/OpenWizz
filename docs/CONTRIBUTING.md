# Guide de Contribution - OpenWizz

Merci de votre intérêt pour contribuer à OpenWizz ! Ce guide vous aidera à démarrer.

## 📋 Table des Matières

1. [Code de Conduite](#code-de-conduite)
2. [Comment Contribuer](#comment-contribuer)
3. [Configuration de l'Environnement](#configuration-de-lenvironnement)
4. [Workflow de Développement](#workflow-de-développement)
5. [Standards de Code](#standards-de-code)
6. [Tests](#tests)
7. [Pull Requests](#pull-requests)
8. [Rapporter des Bugs](#rapporter-des-bugs)
9. [Proposer des Fonctionnalités](#proposer-des-fonctionnalités)

---

## Code de Conduite

En participant à ce projet, vous acceptez de respecter notre code de conduite. Soyez respectueux, inclusif et constructif dans toutes vos interactions.

---

## Comment Contribuer

Il existe plusieurs façons de contribuer à OpenWizz :

### 🐛 Rapporter des Bugs
- Vérifiez que le bug n'a pas déjà été rapporté dans les [Issues](https://github.com/Sartome/OpenWizz/issues)
- Créez une nouvelle issue avec un titre clair et une description détaillée
- Incluez les étapes pour reproduire le bug
- Ajoutez des captures d'écran si pertinent
- Mentionnez votre version de Windows et de .NET

### 💡 Proposer des Fonctionnalités
- Ouvrez une [Discussion](https://github.com/Sartome/OpenWizz/discussions) pour discuter de l'idée
- Expliquez le problème que cela résout
- Proposez une solution ou plusieurs alternatives
- Attendez les retours avant de commencer le développement

### 📝 Améliorer la Documentation
- Corrigez les fautes de frappe
- Clarifiez les sections confuses
- Ajoutez des exemples
- Traduisez dans d'autres langues

### 💻 Contribuer du Code
- Suivez le [Workflow de Développement](#workflow-de-développement)
- Respectez les [Standards de Code](#standards-de-code)
- Écrivez des [Tests](#tests)
- Soumettez une [Pull Request](#pull-requests)

---

## Configuration de l'Environnement

### Prérequis

#### Logiciels Requis
- **Visual Studio 2022** (v17.10 ou supérieur)
  - Charge de travail "Développement Desktop avec C++"
  - Charge de travail "Développement .NET Desktop"
- **Windows SDK 10.0** ou supérieur
- **Git** pour le contrôle de version
- **vcpkg** pour les dépendances C++

#### Optionnels
- **ReSharper** ou **Rider** pour le C#
- **Visual Assist** pour le C++
- **WinDbg** pour le débogage avancé

### Installation

```bash
# 1. Cloner le dépôt
git clone https://github.com/Sartome/OpenWizz.git
cd OpenWizz

# 2. Installer vcpkg (si pas déjà fait)
git clone https://github.com/microsoft/vcpkg.git
cd vcpkg
.\bootstrap-vcpkg.bat
.\vcpkg integrate install

# 3. Restaurer les dépendances
cd ..
vcpkg install --triplet=x64-windows-static

# 4. Ouvrir la solution dans Visual Studio
start OpenWizz.sln
```

### Configuration Initiale

1. **Définir la configuration** : `Release` ou `Debug`
2. **Sélectionner la plateforme** : `x64` (uniquement)
3. **Build** : `Ctrl+Shift+B` ou menu `Build > Build Solution`

### Vérification

```bash
# Exécuter les tests C++
cd bin\x64\Debug
TestRunner.exe

# Exécuter les tests C#
dotnet test tests\OpenWizz.Tests\OpenWizz.Tests.csproj

# Lancer l'interface
cd bin\x64\Debug
OpenWizz.UI.exe
```

---

## Workflow de Développement

### 1. Créer une Branche

```bash
# Toujours partir de main à jour
git checkout main
git pull origin main

# Créer une branche feature/fix
git checkout -b feature/ma-nouvelle-fonctionnalite
# ou
git checkout -b fix/correction-bug-123
```

### 2. Faire des Commits Atomiques

```bash
# Commits fréquents et atomiques
git add .
git commit -m "feat: ajoute support du chiffrement AES-256"

# Ou pour un fix
git commit -m "fix: corrige la fuite mémoire dans ProfileManager"
```

#### Convention de Commits

Nous utilisons [Conventional Commits](https://www.conventionalcommits.org/) :

```
<type>(<scope>): <description>

[optional body]

[optional footer]
```

**Types** :
- `feat`: Nouvelle fonctionnalité
- `fix`: Correction de bug
- `docs`: Documentation uniquement
- `style`: Formatage, point-virgules, etc.
- `refactor`: Refactorisation sans changement de fonctionnalité
- `perf`: Amélioration de performance
- `test`: Ajout ou correction de tests
- `chore`: Tâches de maintenance

**Exemples** :
```bash
feat(ui): ajoute sélection multiple de profils
fix(core): corrige deadlock dans AsyncFileOperations
docs(readme): met à jour les instructions d'installation
perf(compression): optimise la compression Zstd avec SIMD
```

### 3. Pousser et Créer une PR

```bash
# Pousser la branche
git push origin feature/ma-nouvelle-fonctionnalite

# Ouvrir une Pull Request sur GitHub
# Remplir le template de PR
```

---

## Standards de Code

### C++

#### Naming Conventions

```cpp
// Classes : PascalCase
class ProfileManager { };

// Fonctions : PascalCase
void ExportProfile() { }

// Variables : camelCase
int fileCount = 0;

// Membres privés : m_ prefix
class MyClass {
    int m_count;
    std::string m_name;
};

// Constantes : UPPER_SNAKE_CASE
const int MAX_BUFFER_SIZE = 4096;

// Namespaces : PascalCase
namespace MigrationTool { }
```

#### Style de Code

```cpp
// ✅ BIEN : Accolades sur nouvelle ligne pour fonctions/classes
class ProfileManager
{
public:
    void ExportProfile()
    {
        if (condition)
        {
            // Code
        }
    }
};

// ✅ BIEN : const correctness
void ProcessData(const std::string& input, std::string& output) const;

// ✅ BIEN : Smart pointers
auto manager = std::make_unique<ProfileManager>();

// ❌ MAL : new/delete manuels
ProfileManager* manager = new ProfileManager();
delete manager; // Risque de fuite

// ✅ BIEN : RAII
{
    FileHandle file(L"test.txt");
    // ... utilisation ...
} // Fermeture automatique

// ✅ BIEN : std::expected ou OwResult
OwResult<std::string> GetProfilePath(const std::wstring& username);

// ❌ MAL : Exceptions pour le contrôle de flux
std::string GetProfilePath(const std::wstring& username) {
    throw std::runtime_error("Not found"); // Mauvais usage
}
```

#### Documentation

```cpp
/// <summary>
/// Exporte un profil utilisateur vers un fichier compressé
/// </summary>
/// <param name="username">Nom d'utilisateur Windows</param>
/// <param name="outputPath">Chemin du fichier .wizz.zst</param>
/// <param name="options">Options d'export</param>
/// <returns>Résultat de l'opération avec détails</returns>
OwResult<CompressionResult> ExportProfile(
    const std::wstring& username,
    const std::filesystem::path& outputPath,
    const ExportOptions& options
);
```

### C#

#### Naming Conventions

```csharp
// Classes : PascalCase
public class CoreApiService { }

// Méthodes : PascalCase
public async Task ExportProfileAsync() { }

// Propriétés : PascalCase
public string Username { get; set; }

// Champs privés : _camelCase
private readonly CoreApiService _coreApi;
private int _count;

// Constantes : PascalCase
private const int MaxRetries = 3;

// Paramètres : camelCase
public void ProcessData(string inputPath, int maxSize) { }
```

#### Style de Code

```csharp
// ✅ BIEN : Nullable activé
#nullable enable
public string? GetUsername() { ... }

// ✅ BIEN : Async/await
public async Task<OperationResult> ExportAsync(
    string username,
    CancellationToken cancellationToken = default)
{
    await Task.Delay(1000, cancellationToken);
}

// ✅ BIEN : using pour IDisposable
using var stream = File.OpenRead("file.txt");
// Dispose automatique

// ✅ BIEN : Pattern matching
if (obj is UserProfile profile)
{
    Console.WriteLine(profile.Username);
}

// ✅ BIEN : Expression-bodied members
public string FullName => $"{FirstName} {LastName}";

// ✅ BIEN : Null-coalescing
var name = profile.Username ?? "Unknown";
```

#### Documentation XML

```csharp
/// <summary>
/// Exporte un profil utilisateur de manière asynchrone
/// </summary>
/// <param name="username">Nom d'utilisateur à exporter</param>
/// <param name="outputPath">Chemin du fichier de sortie</param>
/// <param name="options">Options d'export</param>
/// <param name="progress">Callback de progression (optionnel)</param>
/// <param name="cancellationToken">Token d'annulation</param>
/// <returns>Résultat de l'opération</returns>
/// <exception cref="ArgumentNullException">Si username ou outputPath est null</exception>
/// <exception cref="InvalidOperationException">Si l'API n'est pas initialisée</exception>
public async Task<OperationResult> ExportProfileAsync(
    string username,
    string outputPath,
    ExportOptions options,
    IProgress<ProgressInfo>? progress = null,
    CancellationToken cancellationToken = default)
{
    ArgumentNullException.ThrowIfNull(username);
    ArgumentNullException.ThrowIfNull(outputPath);
    
    // ... implémentation ...
}
```

### Formatage

#### C++
- **Indentation** : 4 espaces (pas de tabs)
- **Largeur ligne** : 100 caractères max
- **Accolades** : Nouvelle ligne pour fonctions/classes
- **Espaces** : Autour des opérateurs (`a + b`, pas `a+b`)

#### C#
- **Indentation** : 4 espaces
- **Largeur ligne** : 120 caractères max
- **Accolades** : Toujours sur nouvelle ligne
- **Usings** : Triés et en dehors du namespace

### Fichiers `.editorconfig`

Le projet inclut des fichiers `.editorconfig` pour appliquer automatiquement ces règles.

---

## Tests

### Tests C++

Les tests C++ utilisent un framework custom (TestRunner).

#### Créer un Test

```cpp
// tests/TestRunner.cpp
TEST_CASE("ProfileManager::ExportProfile")
{
    // Arrange
    ProfileManager manager;
    ExportOptions options;
    options.includeDocuments = true;
    
    // Act
    auto result = manager.ExportProfile(
        L"TestUser",
        L"C:\\Temp\\test.wizz.zst",
        options
    );
    
    // Assert
    ASSERT_TRUE(result.has_value());
    ASSERT_TRUE(std::filesystem::exists(L"C:\\Temp\\test.wizz.zst"));
}
```

#### Exécuter les Tests

```bash
cd bin\x64\Debug
TestRunner.exe
```

### Tests C#

Les tests C# utilisent **xUnit**.

#### Créer un Test

```csharp
// tests/OpenWizz.Tests/CoreApiServiceTests.cs
public class CoreApiServiceTests
{
    [Fact]
    public async Task ExportProfileAsync_ValidUser_ReturnsSuccess()
    {
        // Arrange
        var service = new CoreApiService();
        var options = new ExportOptions
        {
            IncludeDocuments = true
        };
        
        // Act
        var result = await service.ExportProfileAsync(
            "TestUser",
            "C:\\Temp\\test.wizz.zst",
            options
        );
        
        // Assert
        Assert.True(result.Success);
        Assert.True(File.Exists("C:\\Temp\\test.wizz.zst"));
    }
    
    [Theory]
    [InlineData(null)]
    [InlineData("")]
    public async Task ExportProfileAsync_InvalidUsername_ThrowsException(string username)
    {
        // Arrange
        var service = new CoreApiService();
        
        // Act & Assert
        await Assert.ThrowsAsync<ArgumentNullException>(
            () => service.ExportProfileAsync(username, "output.wizz.zst", new ExportOptions())
        );
    }
}
```

#### Exécuter les Tests

```bash
dotnet test tests\OpenWizz.Tests\OpenWizz.Tests.csproj
```

### Couverture de Code

```bash
# Installer dotnet-coverage
dotnet tool install -g dotnet-coverage

# Générer le rapport
dotnet-coverage collect -f cobertura -o coverage.xml dotnet test

# Voir le rapport (avec ReportGenerator)
dotnet tool install -g dotnet-reportgenerator-globaltool
reportgenerator -reports:coverage.xml -targetdir:coverage-report
```

**Objectif** : > 80% de couverture pour le nouveau code

---

## Pull Requests

### Checklist Avant PR

- [ ] Le code compile sans warnings
- [ ] Tous les tests passent
- [ ] Les nouveaux tests ont été ajoutés
- [ ] La documentation a été mise à jour
- [ ] Le code respecte les standards
- [ ] Les commits suivent la convention
- [ ] La branche est à jour avec `main`

### Template de PR

```markdown
## Description
Brève description de la PR.

## Type de Changement
- [ ] Bug fix (non-breaking change qui corrige un problème)
- [ ] Nouvelle fonctionnalité (non-breaking change qui ajoute une fonctionnalité)
- [ ] Breaking change (fix ou feature qui causerait un dysfonctionnement des fonctionnalités existantes)
- [ ] Documentation

## Tests
Décrivez les tests effectués.

## Screenshots (si applicable)
Ajoutez des captures d'écran.

## Checklist
- [ ] Mon code respecte les standards du projet
- [ ] J'ai effectué une auto-review
- [ ] J'ai commenté mon code dans les parties complexes
- [ ] J'ai mis à jour la documentation
- [ ] Mes changements ne génèrent pas de nouveaux warnings
- [ ] J'ai ajouté des tests qui prouvent que mon fix/feature fonctionne
- [ ] Les tests unitaires passent localement
```

### Processus de Review

1. **Soumission** : Créez la PR avec un titre et une description clairs
2. **CI/CD** : Les checks automatiques doivent passer
3. **Review** : Au moins 1 approbation requise
4. **Corrections** : Adressez les commentaires de review
5. **Merge** : Squash & merge dans `main`

---

## Rapporter des Bugs

### Template de Bug Report

```markdown
**Description du Bug**
Description claire et concise du bug.

**Reproduction**
Étapes pour reproduire :
1. Allez à '...'
2. Cliquez sur '....'
3. Faites défiler jusqu'à '....'
4. Voir l'erreur

**Comportement Attendu**
Ce qui devrait se passer.

**Comportement Actuel**
Ce qui se passe réellement.

**Screenshots**
Si applicable, ajoutez des captures d'écran.

**Environnement**
- OS : [ex: Windows 11 Pro 22H2]
- .NET : [ex: .NET 10.0.0]
- Version OpenWizz : [ex: 1.0.0]

**Logs**
Collez les logs pertinents ici.

**Informations Additionnelles**
Tout autre contexte utile.
```

---

## Proposer des Fonctionnalités

### Template de Feature Request

```markdown
**Problème à Résoudre**
Décrivez le problème que cette fonctionnalité résoudrait.

**Solution Proposée**
Description claire de la solution.

**Alternatives Considérées**
Autres solutions envisagées et pourquoi elles ont été rejetées.

**Impact**
Qui bénéficierait de cette fonctionnalité ?

**Implémentation**
Sketch technique de l'implémentation (optionnel).

**Références**
Liens vers des projets similaires, docs, etc.
```

---

## Ressources

### Documentation
- [Architecture Globale](docs/Architecture.md)
- [Détails Techniques C++](docs/Core_Cpp.md)
- [Interface C#](docs/Client_CSharp.md)
- [Format de Fichier](docs/FileFormat.md)

### Guides Externes
- [Conventional Commits](https://www.conventionalcommits.org/)
- [Git Flow](https://nvie.com/posts/a-successful-git-branching-model/)
- [C++ Core Guidelines](https://isocpp.github.io/CppCoreGuidelines/)
- [.NET Coding Conventions](https://learn.microsoft.com/dotnet/csharp/fundamentals/coding-style/coding-conventions)

### Communication
- **Discussions** : Pour les questions et idées générales
- **Issues** : Pour les bugs et tâches spécifiques
- **Pull Requests** : Pour le code review

---

## Licence

En contribuant à OpenWizz, vous acceptez que vos contributions soient licenciées sous la **GNU General Public License v3.0**.

---

**Merci de contribuer à OpenWizz ! 🎉**

Chaque contribution, aussi petite soit-elle, est appréciée et aide à améliorer le projet pour tous les utilisateurs.

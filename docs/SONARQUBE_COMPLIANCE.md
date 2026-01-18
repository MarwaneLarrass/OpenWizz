# SonarQube Compliance Checklist - OpenWizz

## ?? Standards de Code Moderne (.NET 10 & C++20)

### ? C# (.NET 10) - Règles SonarQube

#### **Nullable Reference Types (Activé)**
```csharp
// ? Ancien
public string GetUsername() { return username; }

// ? Moderne
public string? GetUsername() => _username;
```

#### **File-Scoped Namespaces**
```csharp
// ? Ancien
namespace OpenWizz.UI.Views
{
    public class AdvancedView { }
}

// ? Moderne (.NET 10)
namespace OpenWizz.UI.Views;

public class AdvancedView { }
```

#### **Record Types pour DTOs**
```csharp
// ? Ancien
public class ProfileInfo
{
    public string Username { get; set; }
    public long Size { get; set; }
}

// ? Moderne
public record ProfileInfo(string Username, long Size);
```

#### **Pattern Matching Moderne**
```csharp
// ? Ancien
if (result.Success == true && result.Data != null)
{
    ProcessData(result.Data);
}

// ? Moderne
if (result is { Success: true, Data: not null })
{
    ProcessData(result.Data);
}
```

#### **Global Usings**
```csharp
// Dans GlobalUsings.cs
global using System;
global using System.Collections.Generic;
global using System.Linq;
global using System.Threading.Tasks;
global using OpenWizz.UI.Services;
global using OpenWizz.UI.Models;
```

---

### ? C++ (C++20) - Règles SonarQube

#### **S5025: Utiliser std::make_unique**
```cpp
// ? Ancien
CoreApi* api = new CoreApi();

// ? Moderne
auto api = std::make_unique<CoreApi>();
```

#### **S5008: Éviter les casts C-style**
```cpp
// ? Ancien
void* handle = (void*)apiPtr;

// ? Moderne
void* handle = static_cast<void*>(apiPtr);
```

#### **S1141: Éviter les try-catch imbriqués**
```cpp
// ? Ancien
try {
    try {
        DoWork();
    } catch (...) {}
} catch (...) {}

// ? Moderne - Extraire dans une fonction
void SafeDoWork() noexcept {
    try {
        DoWork();
    } catch (...) {
        // Log error
    }
}
```

#### **[[nodiscard]] pour valeurs de retour importantes**
```cpp
// ? Moderne
[[nodiscard]] bool Initialize();
[[nodiscard]] std::optional<std::wstring> GetProfilePath();
```

#### **constexpr et noexcept**
```cpp
// ? Moderne
constexpr int MAX_PROFILES = 100;

bool IsValid() const noexcept {
    return _handle != nullptr;
}
```

#### **std::format au lieu de sprintf**
```cpp
// ? Ancien
char buffer[256];
sprintf_s(buffer, "Error: %d", errorCode);

// ? Moderne (C++20)
auto message = std::format("Error: {}", errorCode);
```

#### **Structured Bindings**
```cpp
// ? Moderne
auto [success, data] = GetResult();
if (success) {
    ProcessData(data);
}
```

---

### ? WPF/XAML - Meilleures Pratiques

#### **MVVM avec Commands (pas d'event handlers)**
```xml
<!-- ? Ancien -->
<Button Click="ExecuteCommand_Click" />

<!-- ? Moderne -->
<Button Command="{Binding ExecuteCommand}" />
```

#### **x:Bind au lieu de Binding (performance)**
```xml
<!-- ? Ancien -->
<TextBlock Text="{Binding Username}" />

<!-- ? Moderne (WPF ne supporte pas x:Bind, mais UWP/WinUI oui) -->
<!-- Pour WPF, rester avec Binding mais optimiser Mode -->
<TextBlock Text="{Binding Username, Mode=OneWay}" />
```

#### **Nullable dans XAML**
```xml
<!-- ? Utiliser FallbackValue pour éviter null -->
<TextBlock Text="{Binding Username, FallbackValue='N/A'}" />
```

---

## ?? Règles SonarQube Critiques à Éviter

### **Blockers**

| Règle | Description | Solution |
|-------|-------------|----------|
| S2589 | Boolean expressions always true/false | Simplifier la logique |
| S1862 | Identical expressions on both sides of operator | Corriger la duplication |
| S2583 | Conditions always true/false | Revoir la logique |

### **Critical**

| Règle | Description | Solution |
|-------|-------------|----------|
| S1066 | Collapsible if statements | Combiner avec && |
| S1764 | Identical expressions | Éviter copier-coller |
| S2068 | Hard-coded credentials | Utiliser configuration |
| S2077 | SQL injection risk | Parameterized queries |

### **Major**

| Règle | Description | Solution |
|-------|-------------|----------|
| S1172 | Unused parameters | Supprimer ou utiliser |
| S125 | Commented-out code | Supprimer complètement |
| S1481 | Unused local variables | Supprimer |
| S3776 | Cognitive complexity | Extraire méthodes |

---

## ?? Exemple Modernisé - AdvancedView

### **Avant (Code Legacy)**

```csharp
namespace OpenWizz.UI.Views
{
    public partial class AdvancedView : UserControl
    {
        private ICoreApiService _coreApi;
        
        public AdvancedView()
        {
            InitializeComponent();
        }
        
        private void ExecuteCommand_Click(object sender, RoutedEventArgs e)
        {
            var command = CommandBox.Text;
            if (command == null || command == "")
                return;
            // Execute...
        }
    }
}
```

### **Après (Code Moderne .NET 10)**

```csharp
namespace OpenWizz.UI.Views;

public partial class AdvancedView : UserControl
{
    private ICoreApiService? _coreApi;
    
    public AdvancedView()
    {
        InitializeComponent();
        DataContext = new AdvancedViewModel();
    }
}

// ViewModel séparé
public sealed class AdvancedViewModel : ObservableObject
{
    private string? _commandText;
    private string? _output;
    
    [ObservableProperty]
    private string? commandText;
    
    [ObservableProperty]
    private string? output;
    
    [RelayCommand]
    private async Task ExecuteCommandAsync()
    {
        if (string.IsNullOrWhiteSpace(CommandText))
            return;
            
        await ExecuteAsync(CommandText);
    }
    
    [RelayCommand]
    private void ClearOutput() => Output = string.Empty;
}
```

---

## ?? Actions Prioritaires

### **1. Activer Nullable Reference Types**

Dans tous les .csproj :
```xml
<PropertyGroup>
    <Nullable>enable</Nullable>
    <TreatWarningsAsErrors>true</TreatWarningsAsErrors>
</PropertyGroup>
```

### **2. Configurer SonarQube Analyzer**

```xml
<ItemGroup>
    <PackageReference Include="SonarAnalyzer.CSharp" Version="9.*" />
</ItemGroup>
```

### **3. Fichier .editorconfig**

Créer `.editorconfig` à la racine :
```ini
root = true

[*.cs]
# Nullable
csharp_nullable_reference_types = enable

# File-scoped namespaces
csharp_style_namespace_declarations = file_scoped:warning

# Pattern matching
csharp_style_pattern_matching_over_is_with_cast_check = true:warning
csharp_style_pattern_matching_over_as_with_null_check = true:warning

# Var usage
csharp_style_var_for_built_in_types = false:warning
csharp_style_var_when_type_is_apparent = true:warning

[*.cpp]
cpp_indent_case_contents = true
cpp_indent_case_labels = true
cpp_new_line_before_open_brace_function = new_line
```

### **4. Suppression des Warnings**

```bash
# Compiler sans warnings
dotnet build --configuration Release /warnaserror

# Analyser avec SonarQube
dotnet sonarscanner begin /k:"OpenWizz" /d:sonar.host.url="http://localhost:9000"
dotnet build
dotnet sonarscanner end
```

---

## ?? Métriques de Qualité Cibles

| Métrique | Cible | Actuel |
|----------|-------|--------|
| Code Coverage | >80% | - |
| Cognitive Complexity | <15 | - |
| Duplications | <3% | - |
| Technical Debt | <5% | - |
| Bugs | 0 | - |
| Code Smells | <50 | - |

---

## ??? Outils Recommandés

1. **SonarLint** (IDE Extension) - Analyse en temps réel
2. **ReSharper** - Refactoring avancé
3. **Code Maid** - Nettoyage automatique
4. **StyleCop** - Standards de code
5. **FxCop Analyzers** - Analyse statique

---

## ?? Références

- [SonarQube C# Rules](https://rules.sonarsource.com/csharp)
- [SonarQube C++ Rules](https://rules.sonarsource.com/cpp)
- [.NET 10 What's New](https://learn.microsoft.com/en-us/dotnet/core/whats-new/dotnet-10)
- [C++20 Features](https://en.cppreference.com/w/cpp/20)
- [WPF Best Practices](https://learn.microsoft.com/en-us/dotnet/desktop/wpf/best-practices)

---

**Dernière mise à jour** : 2025-01-17  
**Version** : 4.0.0  
**Conforme à** : SonarQube 10.x, .NET 10, C++20

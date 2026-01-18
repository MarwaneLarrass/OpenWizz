# 🛡️ Guide des Suppressions SonarQube - OpenWizz

## Format Correct pour C++

### ✅ CORRECT - Commentaire sur la même ligne
```cpp
int myFunction() // NOSONAR S1234 - Justification claire
{
    return reinterpret_cast<int>(ptr); // NOSONAR S3630 - Required by WinAPI
}
```

### ❌ INCORRECT - Commentaire sur la ligne précédente
```cpp
// NOSONAR S1234 - Justification
int myFunction()
{
    // NOSONAR S3630 - Required by WinAPI
    return reinterpret_cast<int>(ptr);
}
```

---

## Suppressions Appliquées dans OpenWizz

| Règle | Ligne | Justification | Commentaire |
|-------|-------|---------------|-------------|
| **S107** | 41 | Signature imposée par `CopyFileEx` callback | `// NOSONAR S107 - Required by CopyFileEx callback signature (Windows API)` |
| **S3630** | 463 | `reinterpret_cast` requis par `FormatMessageW` | `// NOSONAR S3630 - Required by FormatMessageW API with FORMAT_MESSAGE_ALLOCATE_BUFFER` |
| **S6010** | 222 | `std::wstring` requis pour interop WinAPI | `// NOSONAR S6010 - std::wstring required for WinAPI interop` |

---

## Règles SonarQube Fréquentes

### S107 - Trop de paramètres (max 7)
**Quand supprimer** : Callbacks d'APIs natives (WinAPI, COM) avec signatures imposées
```cpp
DWORD CALLBACK MyCallback(...) // NOSONAR S107 - Required by WinAPI signature
```

### S3630 - reinterpret_cast dangereux
**Quand supprimer** : APIs Windows nécessitant des casts spécifiques (ex: `FormatMessage`, `LPARAM`)
```cpp
auto ptr = reinterpret_cast<LPWSTR>(&buf); // NOSONAR S3630 - Required by FormatMessageW
```

### S6010 - Préférer std::filesystem::path
**Quand supprimer** : Fonctions publiques nécessitant `std::wstring` pour compatibilité WinAPI
```cpp
void ProcessFile(const std::wstring& path) // NOSONAR S6010 - std::wstring required for WinAPI interop
```

### S1066 - Fusionner if imbriqués
**Quand supprimer** : Clarté de la logique métier prioritaire
```cpp
if (condition1) {
    if (condition2) { // NOSONAR S1066 - Business logic clarity
        // Complex operation
    }
}
```

---

## Checklist Avant d'Ajouter un NOSONAR

✅ **1. Justification Légitime**
- [ ] Contrainte technique réelle (API externe, performance)
- [ ] Alternative non viable ou plus dangereuse
- [ ] Impact mesuré et documenté

✅ **2. Format Correct**
- [ ] Commentaire sur la même ligne que le code
- [ ] Format : `// NOSONAR S<code> - <justification claire>`
- [ ] Code de règle spécifique (S107, S3630, etc.)

✅ **3. Documentation**
- [ ] Ajouté dans `CONFIGURATION_QUALITE_CODE.md`
- [ ] Justification technique claire
- [ ] Référence à la documentation API si applicable

✅ **4. Validation**
- [ ] Build réussie
- [ ] Avertissement SonarQube effectivement supprimé
- [ ] Pas d'alternative plus sûre disponible

---

## Exemples Validés dans OpenWizz

### 1. Callback Windows avec 9 paramètres
```cpp
// CopyFileEx impose cette signature - pas d'alternative
DWORD CALLBACK FileOperations::CopyProgressRoutine( // NOSONAR S107 - Required by CopyFileEx callback signature (Windows API)
    LARGE_INTEGER TotalFileSize,
    LARGE_INTEGER TotalBytesTransferred,
    LARGE_INTEGER StreamSize [[maybe_unused]],
    LARGE_INTEGER StreamBytesTransferred [[maybe_unused]],
    DWORD dwStreamNumber [[maybe_unused]],
    DWORD dwCallbackReason [[maybe_unused]],
    HANDLE hSourceFile [[maybe_unused]],
    HANDLE hDestinationFile [[maybe_unused]],
    LPVOID lpData)
{
    // Implementation
}
```

### 2. reinterpret_cast pour FormatMessage
```cpp
// FORMAT_MESSAGE_ALLOCATE_BUFFER nécessite LPWSTR* qui n'est pas compatible avec wchar_t**
wchar_t* msgBuf = nullptr;
DWORD size = ::FormatMessageW(
    FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM,
    nullptr,
    errorCode,
    MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
    reinterpret_cast<LPWSTR>(&msgBuf), // NOSONAR S3630 - Required by FormatMessageW API with FORMAT_MESSAGE_ALLOCATE_BUFFER
    0,
    nullptr);
```

### 3. std::wstring pour interop WinAPI
```cpp
// Les APIs Windows attendent const wchar_t*, pas std::filesystem::path
FileCopyResult FileOperations::CopyDirectoryTree( // NOSONAR S6010 - std::wstring required for WinAPI interop
    const std::wstring& sourcePath,
    const std::wstring& destPath,
    const FileCopyOptions& options)
{
    // Conversion interne vers fs::path pour les algorithmes
    fs::path srcPath(sourcePath);
    // ...
}
```

---

## Anti-Patterns à Éviter

### ❌ Suppression par paresse
```cpp
// Mauvais : supprime juste pour faire taire l'avertissement
void badFunction(int a, int b, int c, int d, int e, int f, int g, int h) // NOSONAR S107 - Too many params
{
    // Devrait être refactoré en utilisant une struct de paramètres
}
```

### ❌ Justification vague
```cpp
auto ptr = reinterpret_cast<int*>(buffer); // NOSONAR - needed
// Devrait être : // NOSONAR S3630 - Required by legacy COM interface IFoo::GetBuffer
```

### ❌ Suppression générique
```cpp
// NOSONAR
void problematicFunction() // Toutes les règles supprimées - dangereux !
```

---

## Ressources

- [SonarQube C++ Rules](https://rules.sonarsource.com/cpp/)
- [Microsoft Windows API Reference](https://learn.microsoft.com/en-us/windows/win32/api/)
- [Configuration OpenWizz](CONFIGURATION_QUALITE_CODE.md)

---

**Dernière mise à jour** : 2026  
**Responsable** : Lead Tech OpenWizz  
**Statut** : ✅ Validé en production

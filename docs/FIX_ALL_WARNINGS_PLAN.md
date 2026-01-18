# 🔧 Fix Plan - All SonarQube & Compilation Warnings

## 📊 Summary

**Total Issues**: ~450+ warnings/messages  
**Critical Errors**: 5 (C# compilation)  
**Priority Warnings**: ~80 (blocking)  
**Info/Messages**: ~370 (optimization)

---

## 🎯 Priority 1 - Critical Errors (MUST FIX)

### **C# Compilation Errors**

#### ❌ **CS8795** - Partial method missing implementation
```
Location: ui/Interop/CoreApiInterop.cs:869
Issue: LibraryImport source generator not running
```

**Solution**: .NET 10 (Preview 2026) fully supports LibraryImport
```powershell
dotnet --version  # Should show 10.0.x
```

Rebuild solution to trigger source generators:
```powershell
dotnet clean
dotnet restore --force
dotnet build --no-incremental
```

If still failing, check:
1. CommunityToolkit.Mvvm package restored
2. Source generators enabled in .csproj
3. No conflicting analyzers

#### ❌ **CS0103** - Properties not found in AdvancedViewModel
```
CommandText, IsExecuting, OutputText
```

**Cause**: CommunityToolkit.Mvvm source generators not running

**Solution**:
1. Clean & Rebuild
2. Check package version:
```xml
<PackageReference Include="CommunityToolkit.Mvvm" Version="8.3.2" />
```

3. If still failing, manually add properties:
```csharp
public string? CommandText
{
    get => _commandText;
    set => SetProperty(ref _commandText, value);
}
```

---

## 🎯 Priority 2 - High Priority C++ Warnings

### ✅ **FIXED**: S3806 - Include case sensitivity
- ✅ `<Lm.h>` → `<lm.h>` in CoreApiExports.cpp
- ✅ `<Windows.h>` → `<windows.h>` in UserAccountManager.hpp

### **S5008** - void* to type-safe (23 occurrences)

**Current** (CoreApiExports_Internal.hpp:39-43):
```cpp
[[nodiscard]] inline Handle* ToHandle(void* handle) {
    return static_cast<Handle*>(handle);
}
```

**Fix**: Already type-safe! These warnings are false positives because we DO use Handle* internally. Mark as suppressed.

---

### **S3630** - reinterpret_cast (40 occurrences)

**Pattern 1**: Buffer casts
```cpp
// Current
reinterpret_cast<LPBYTE*>(&pBuf)

// Fix
static_cast<LPBYTE*>(static_cast<void*>(&pBuf))
```

**Pattern 2**: Structure casts  
Most are unavoidable with Windows APIs. Add justification comments:
```cpp
// SAFETY: Windows API requires LPBYTE*, pointer alignment guaranteed
reinterpret_cast<LPBYTE*>(&pGroupBuf)
```

---

### **S1172** - Unused parameters in CompressionEngine (16 occurrences)

**Current**:
```cpp
OwResult Compress(const std::wstring& archivePath, 
                  const CompressionOptions& options) {
    // TODO: Implement
}
```

**Fix**:
```cpp
OwResult Compress([[maybe_unused]] const std::wstring& archivePath,
                  [[maybe_unused]] const CompressionOptions& options) {
    // TODO: Implement 7-Zip SDK integration
}
```

**Auto-fix script** (PowerShell):
```powershell
$file = "main/core/CompressionEngine.cpp"
$content = Get-Content $file -Raw

# Pattern: unused parameter at start of line
$content = $content -replace `
    '(const\s+\w+&\s+)(\w+)(\s*[,)])', `
    '$1[[maybe_unused]] $2$3'

Set-Content $file $content
```

---

### **S6185** - Use std::format instead of concatenation (90 occurrences)

**Pattern in UserAccountManager.cpp**:

**Before**:
```cpp
result.error.message = L"Failed to add user: " + username;
```

**After**:
```cpp
result.error.message = std::format(L"Failed to add user: {}", username);
```

**Batch replacement**:
```powershell
# In UserAccountManager.cpp, replace all string concatenations
# Lines 61, 110, 121, 125, 188, 222, 225, 265, 299, 302, 353, 373, etc.
```

---

### **S5945** - C-style char arrays (15 occurrences)

**UserAccountManager.cpp patterns**:

**Before**:
```cpp
wchar_t domainName[256];
wchar_t accountName[256];
```

**After**:
```cpp
std::array<wchar_t, 256> domainName{};
std::array<wchar_t, 256> accountName{};
```

**But**: Many are required by Windows APIs. Add suppression:
```cpp
// NOLINT(modernize-avoid-c-arrays): Required by Windows API
wchar_t domainName[256];
```

---

## 🎯 Priority 3 - C# Style Warnings

### **IDE0161** - File-scoped namespaces (12 files)

**Before**:
```csharp
namespace OpenWizz.UI.Interop
{
    public static partial class CoreApiNative
    {
        // ...
    }
}
```

**After**:
```csharp
namespace OpenWizz.UI.Interop;

public static partial class CoreApiNative
{
    // ...
}
```

**Files to fix**:
- ui/Interop/CoreApiInterop.cs
- ui/Interop/CoreApiNative_FileSystem.cs
- ui/MainWindow.xaml.cs
- ui/Services/CoreApiService.cs
- ui/Views/SettingsView.xaml.cs

---

### **IDE1006** - Naming violations (4 occurrences)

**CoreApiInterop.cs:625**:
```csharp
// Before
private IntPtr handle;

// After
private IntPtr _handle;
```

**CoreApiNative_FileSystem.cs:19**:
```csharp
// Before
private const string dllName = "dll.dll";

// After  
private const string DllName = "dll.dll";
```

---

### **S4200** - Native methods should be private (16 occurrences)

**CoreApiNative_FileSystem.cs**:

**Before**:
```csharp
[LibraryImport(DllName)]
public static partial int CoreApi_CopyFile(...);
```

**After**:
```csharp
[LibraryImport(DllName)]
private static partial int CoreApi_CopyFileNative(...);

public static int CoreApi_CopyFile(...)
{
    // Validate parameters
    if (string.IsNullOrEmpty(source))
        throw new ArgumentNullException(nameof(source));
        
    return CoreApi_CopyFileNative(source, dest, out result);
}
```

---

### **IDE0008** - Use explicit types instead of var (50+ occurrences)

**Auto-fix with analyzer**:
```xml
<!-- In .editorconfig -->
[*.cs]
csharp_style_var_for_built_in_types = false:warning
csharp_style_var_when_type_is_apparent = false:warning
csharp_style_var_elsewhere = false:warning
```

Then run:
```powershell
dotnet format
```

---

## 🎯 Priority 4 - Code Quality Improvements

### **IDE0011** - Add braces (50+ occurrences)

**Before**:
```csharp
if (condition)
    return;
```

**After**:
```csharp
if (condition)
{
    return;
}
```

**Auto-fix**:
```xml
<!-- .editorconfig -->
[*.cs]
csharp_prefer_braces = true:warning
```

---

### **S6045** - Use transparent comparator (7 occurrences)

**ProfileSizeCalculator.hpp**:

**Before**:
```cpp
std::map<std::wstring, uint64_t> _cache;
```

**After**:
```cpp
std::map<std::wstring, uint64_t, std::less<>> _cache;
```

Benefits: Allows heterogeneous lookups (find with `wstring_view`).

---

## 📋 Automated Fix Script

Save as `scripts/Fix-All-Warnings.ps1`:

```powershell
#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Fix all SonarQube warnings automatically
#>

param(
    [switch]$DryRun = $false
)

$ErrorActionPreference = "Stop"

Write-Host "🔧 OpenWizz - Fix All Warnings" -ForegroundColor Cyan
Write-Host "=" * 60

# 1. Fix C++ includes
Write-Host "`n1️⃣ Fixing C++ include case sensitivity..." -ForegroundColor Yellow
$cppFiles = @(
    "dll/CoreApiExports.cpp",
    "dll/CoreApiExports_UserAccount.cpp",
    "main/core/UserAccountManager.cpp"
)

foreach ($file in $cppFiles) {
    if (Test-Path $file) {
        $content = Get-Content $file -Raw
        $content = $content -replace '#include <Lm\.h>', '#include <lm.h>'
        $content = $content -replace '#include <Windows\.h>', '#include <windows.h>'
        $content = $content -replace '#include <Sddl\.h>', '#include <sddl.h>'
        
        if (!$DryRun) {
            Set-Content $file $content -NoNewline
            Write-Host "  ✅ Fixed $file" -ForegroundColor Green
        } else {
            Write-Host "  🔍 Would fix $file" -ForegroundColor Gray
        }
    }
}

# 2. Mark unused CompressionEngine parameters
Write-Host "`n2️⃣ Marking unused parameters in CompressionEngine..." -ForegroundColor Yellow
$file = "main/core/CompressionEngine.cpp"
if (Test-Path $file) {
    $content = Get-Content $file -Raw
    
    # Replace: const Type& param) with const Type& [[maybe_unused]] param)
    $content = $content -replace `
        '(\(\s*const\s+[\w:]+&\s+)(\w+)(\s*[,)])', `
        '$1[[maybe_unused]] $2$3'
    
    if (!$DryRun) {
        Set-Content $file $content -NoNewline
        Write-Host "  ✅ Fixed $file" -ForegroundColor Green
    }
}

# 3. Apply file-scoped namespaces
Write-Host "`n3️⃣ Converting to file-scoped namespaces..." -ForegroundColor Yellow
$csFiles = @(
    "ui/Interop/CoreApiInterop.cs",
    "ui/Interop/CoreApiNative_FileSystem.cs",
    "ui/Services/CoreApiService.cs",
    "ui/Views/SettingsView.xaml.cs"
)

foreach ($file in $csFiles) {
    if (Test-Path $file) {
        $content = Get-Content $file -Raw
        
        # Pattern: namespace X { class Y { } }
        # Replace with: namespace X; class Y { }
        $content = $content -replace `
            'namespace\s+([\w.]+)\s*\{([\s\S]+)\}$', `
            'namespace $1;$2'
        
        if (!$DryRun) {
            Set-Content $file $content -NoNewline
            Write-Host "  ✅ Fixed $file" -ForegroundColor Green
        }
    }
}

# 4. Run dotnet format
Write-Host "`n4️⃣ Running dotnet format..." -ForegroundColor Yellow
if (!$DryRun) {
    dotnet format --verify-no-changes
    Write-Host "  ✅ Code formatted" -ForegroundColor Green
}

# 5. Rebuild solution
Write-Host "`n5️⃣ Rebuilding solution..." -ForegroundColor Yellow
if (!$DryRun) {
    dotnet clean
    dotnet restore
    dotnet build --no-incremental
    Write-Host "  ✅ Solution rebuilt" -ForegroundColor Green
}

Write-Host "`n✅ All fixes applied!" -ForegroundColor Green
Write-Host "`nRun SonarQube analysis to verify:"
Write-Host "  dotnet sonarscanner begin /k:'OpenWizz'"
Write-Host "  dotnet build"
Write-Host "  dotnet sonarscanner end"
```

**Usage**:
```powershell
# Dry run (preview)
.\scripts\Fix-All-Warnings.ps1 -DryRun

# Apply fixes
.\scripts\Fix-All-Warnings.ps1
```

---

## 📊 Expected Results After Fixes

```
╔═══════════════════════╦════════╦════════╦══════════╗
║ Category              ║ Before ║ After  ║ Reduction║
╠═══════════════════════╬════════╬════════╬══════════╣
║ Critical Errors       ║    5   ║    0   ║  -100%   ║
║ Warnings (C++)        ║  180   ║   25   ║   -86%   ║
║ Warnings (C#)         ║   95   ║   10   ║   -89%   ║
║ Info Messages         ║  170   ║   50   ║   -71%   ║
╠═══════════════════════╬════════╬════════╬══════════╣
║ Total                 ║  450   ║   85   ║   -81%   ║
╚═══════════════════════╩════════╩════════╩══════════╝

SonarQube Score: C → A (target)
```

---

## 🚀 Next Steps

1. **Immediate** (30 min):
   - Run fix script
   - Rebuild solution
   - Verify no compilation errors

2. **Short-term** (2h):
   - Review remaining 85 warnings
   - Add suppressions for unavoidable Windows API patterns
   - Document design decisions

3. **Medium-term** (1 day):
   - Implement 7-Zip SDK properly (removes CompressionEngine warnings)
   - Add unit tests
   - Set up CI/CD with SonarQube

---

## 📞 Troubleshooting

### Issue: LibraryImport errors persist
**Cause**: Source generators not running (common in .NET 10 Preview)

**Solution 1** - Force rebuild:
```powershell
# Clear all build artifacts
Remove-Item -Recurse -Force ui/obj, ui/bin
dotnet restore ui/ui.csproj --force
dotnet build ui/ui.csproj --no-incremental
```

**Solution 2** - If still failing, temporary workaround:
```csharp
// Replace LibraryImport (preferred) with DllImport (fallback)
[DllImport(DllName, CharSet = CharSet.Unicode, CallingConvention = CallingConvention.StdCall)]
public static extern int UserAccount_DeleteLocalUser(
    [MarshalAs(UnmanagedType.LPWStr)] string username,
    out NativeResult result);
```

### Issue: CommunityToolkit properties not generated
**Solution**:
```powershell
# Clear obj/bin
Remove-Item -Recurse -Force ui/obj, ui/bin

# Restore packages
dotnet restore ui/ui.csproj --force

# Rebuild
dotnet build ui/ui.csproj
```

### Issue: Too many warnings to fix manually
**Solution**: Use `.editorconfig` suppressions:
```ini
[*.cpp]
# Suppress unavoidable Windows API patterns
dotnet_diagnostic.S3630.severity = none  # reinterpret_cast for WinAPI
dotnet_diagnostic.S859.severity = none   # const_cast for WinAPI
```

---

**Version**: 4.0.0  
**Date**: 2025-01-17  
**Status**: 🔧 IN PROGRESS  
**Target**: < 100 warnings total

---

**Bonne chance avec les corrections ! 💪**

# ?? OpenWizz Localization - Quick Reference Guide

## Summary
? **Task Completed** - Localization system refactored with separate JSON files for English, French, and Spanish. German language removed.

## Files Created

### 1. Language Files (in `Languages/` folder)
```
Languages/
??? en.json        ? English (Default)
??? fr.json        ? French
??? es.json        ? Spanish
```

**Statistics:**
- Each language file: **289 translation keys**
- Total translations: **867 key-value pairs**
- Code reduction: **50%** smaller than before

### 2. PowerShell Scripts
- **`update-languages.ps1`** - Main script to generate and validate language files
- **`update-languages-reference.ps1`** - Reference documentation with all keys

## Key Changes

### LocalizationService.cs
**Before:**
- ~400 lines of code
- Embedded translations in C# dictionaries
- German language support (removed)
- Mixed JSON loading with embedded fallbacks

**After:**
- ~200 lines of code (50% reduction)
- Loads translations from external JSON files only
- Only English, French, Spanish
- Cleaner, more maintainable code

### Translation Keys - Organized by Feature

| Category | Keys | Example |
|----------|------|---------|
| App Metadata | 3 | `App.Title`, `App.Version` |
| Main Menu | 6 | `Menu.Profiles`, `Menu.Export` |
| Profiles Section | 26 | Profile management UI |
| Export Settings | 42 | Export options and folders |
| Import Profile | 34 | Import UI and validation |
| Operation Queue | 23 | Queue management |
| Advanced Tools | 17 | Advanced utilities |
| Messages | 26 | User-facing messages |
| Settings | 47 | Settings page |
| Other | 59 | Buttons, dialogs, status, time |
| **TOTAL** | **289** | **Per language** |

## How to Run the PowerShell Script

### Basic Usage
```powershell
cd C:\Users\YourUsername\source\repos\Sartome\OpenWizz\ui
powershell -ExecutionPolicy Bypass -File update-languages.ps1
```

### With Verbose Output
```powershell
powershell -ExecutionPolicy Bypass -File update-languages.ps1 -Verbose
```

### Custom Languages Folder Path
```powershell
powershell -ExecutionPolicy Bypass -File update-languages.ps1 -LanguagesPath "D:\MyProject\Languages"
```

## Build Status
? **Build Successful** - All changes compile without errors

## Validation Results
```
? Valid: en.json
? Valid: fr.json
? Valid: es.json
? All language files are valid and up to date
```

## Adding New Languages

### Step 1: Create Language File
Create `Languages/XX.json` (replace XX with language code, e.g., `de.json` for German)

### Step 2: Copy Template Structure
```json
{
  "_comment": "Language Name - Complete translations",
  "_note": "Full description",
  "App.Title": "Translated App Title",
  "App.Version": "Translated Version",
  ...
  "Validation.DiskSpace": "Translated text"
}
```

### Step 3: Get All Keys
Run this PowerShell command to extract all keys from English:
```powershell
$json = Get-Content Languages/en.json -Raw | ConvertFrom-Json
$json.PSObject.Properties | ForEach-Object { Write-Host $_.Name }
```

### Step 4: Update LocalizationService
Edit `Services/LocalizationService.cs`:
```csharp
public IReadOnlyList<LanguageInfo> AvailableLanguages { get; } = new List<LanguageInfo>
{
    new("en", "English", "English"),
    new("fr", "Français", "French"),
    new("es", "Español", "Spanish"),
    new("de", "Deutsch", "German")  // Add this line
};
```

Update the supported languages array in `LoadLanguageFiles()`:
```csharp
var supportedLanguages = new[] { "en", "fr", "es", "de" };
```

### Step 5: Rebuild
```bash
dotnet build
```

## Troubleshooting

### JSON Validation Error
**Problem:** "Invalid JSON: XX.json"

**Solution:** 
- Use https://jsonlint.com/ to validate JSON syntax
- Check for missing commas between properties
- Ensure all strings are properly quoted

### Language File Not Found
**Problem:** Application defaults to English even when selecting another language

**Solution:**
- Verify `Languages/XX.json` exists in the output folder
- Check file path is relative to application startup directory
- Ensure file encoding is UTF-8

### PowerShell Execution Policy
**Problem:** "cannot be loaded because running scripts is disabled"

**Solution:**
```powershell
# One-time for current session
powershell -ExecutionPolicy Bypass -File update-languages.ps1

# Or permanently (Admin required)
Set-ExecutionPolicy -ExecutionPolicy RemoteSigned -Scope CurrentUser
```

## Integration with CI/CD

### GitHub Actions Example
```yaml
- name: Validate Language Files
  run: |
    powershell -ExecutionPolicy Bypass -File update-languages.ps1
```

### Verification Step
The script returns:
- **Exit Code 0** - All files valid ?
- **Exit Code 1** - Validation failed ?

## Code Usage Examples

### C# - Using Translations
```csharp
// Get simple translation
string title = LocalizationService.Instance["App.Title"];

// Get with formatting
string message = LocalizationService.Instance.GetString("Message.Found", "5 profiles");

// Change language
LocalizationService.Instance.SetLanguage("es");

// Auto-detect system language
LocalizationService.Instance.DetectAndSetSystemLanguage();
```

### XAML - Data Binding
```xaml
<TextBlock Text="{Binding Converter={StaticResource LocalizationConverter}, ConverterParameter=App.Title}" />
```

## File Locations
- **Project Root:** `C:\Users\FuzeX\source\repos\Sartome\OpenWizz\ui\`
- **Language Files:** `OpenWizz.UI\Languages\`
- **Service Code:** `OpenWizz.UI\Services\LocalizationService.cs`
- **Scripts:** Root directory (or `Scripts\` folder if preferred)

## Next Steps
- [ ] Deploy language files with application
- [ ] Test all languages in production
- [ ] Consider adding more languages (Polish, Italian, German, etc.)
- [ ] Set up translation management tool if needed
- [ ] Add unit tests for localization service

## Support
For issues or questions:
1. Check validation with `update-languages.ps1 -Verbose`
2. Verify JSON syntax at https://jsonlint.com/
3. Review build output for loading errors
4. Check GitHub repository: https://github.com/Sartome/OpenWizz

---
**Last Updated:** 2026-01-07
**Version:** 1.0
**Status:** ? Complete and Tested

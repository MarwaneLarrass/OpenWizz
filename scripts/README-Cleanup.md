# OpenWizz Workspace Cleanup - Quick Reference

## How to Use the Cleanup Script

### Option 1: Run in PowerShell (Recommended)

```powershell
# 1. Open PowerShell as Administrator
# 2. Navigate to your OpenWizz directory
cd C:\Users\FuzeX\source\repos\Sartome\OpenWizz

# 3. Allow script execution
Set-ExecutionPolicy -ExecutionPolicy Bypass -Scope Process -Force

# 4. Run the cleanup script
.\scripts\Cleanup-OpenWizz.ps1

# 5. Optional: Run with build
.\scripts\Cleanup-OpenWizz.ps1 -RunBuild

# 6. Optional: Verbose output
.\scripts\Cleanup-OpenWizz.ps1 -Verbose
```

### Option 2: One-Liner Paste

Copy and paste this entire command into PowerShell as Administrator:

```powershell
Set-ExecutionPolicy -ExecutionPolicy Bypass -Scope Process -Force; cd "C:\Users\FuzeX\source\repos\Sartome\OpenWizz"; .\scripts\Cleanup-OpenWizz.ps1
```

### Option 3: With Build

To also verify the build compiles after cleanup:

```powershell
Set-ExecutionPolicy -ExecutionPolicy Bypass -Scope Process -Force; cd "C:\Users\FuzeX\source\repos\Sartome\OpenWizz"; .\scripts\Cleanup-OpenWizz.ps1 -RunBuild
```

---

## What the Script Does

### Cleanup
- ? Removes `bin/` and `obj/` folders (will be regenerated)
- ? Deletes old documentation files (.md, .ps1, .bat)
- ? Removes backup files

### Validation
- ? Verifies all 3 projects exist (Console, DLL, UI)
- ? Checks directory structure
- ? Validates solution file
- ? Counts source files
- ? Checks build tools installed

### Report
- ? Generates `WORKSPACE_VALIDATION_REPORT.md`
- ? Documents project structure
- ? Lists recommendations

---

## Expected Output

```
============================================================================
OpenWizz Workspace Cleanup & Validation
Repository: C:\Users\FuzeX\source\repos\Sartome\OpenWizz
============================================================================

>>> Cleaning Build Artifacts
?????????????????????????????????????????????????????
[?] Removed: C:\Users\FuzeX\source\repos\Sartome\OpenWizz\dll\obj

>>> Removing Old Documentation Files
?????????????????????????????????????????????????????
[?] Deleted: COMBOBOX_IMPROVEMENTS.md
[?] Deleted: COMPLETE_PROFILE_ANALYSIS.md
...

>>> Validating Project Structure
?????????????????????????????????????????????????????
[i] Checking: Console App (C++)
[?] Found: OpenWizz.vcxproj
...

>>> Summary Report
?????????????????????????????????????????????????????
[?] Report saved: WORKSPACE_VALIDATION_REPORT.md

>>> Cleanup Complete
?????????????????????????????????????????????????????
[?] All validations passed!
[i] Your OpenWizz workspace is ready for development
```

---

## Project Architecture After Cleanup

```
OpenWizz/
??? OpenWizz.sln                 # Main solution
?
??? OpenWizz.vcxproj             # Console App (C++)
??? main/
?   ??? header/                  # C++ headers
?   ??? core/                    # Core migration engine
?   ??? system/                  # Windows system integration
?   ??? util/                    # Utilities
?   ??? io/                      # File I/O
?   ??? main.cpp                 # Console entry point
?
??? dll/
?   ??? dll.vcxproj              # DLL Project
?   ??? CoreApiExports.cpp       # P/Invoke exports
?   ??? CoreApiExportsAdvanced.cpp
?   ??? dllmain.cpp              # DLL entry point
?
??? ui/
?   ??? OpenWizz.UI.csproj       # C# WPF Project (.NET 10)
?   ??? Views/                   # XAML windows
?   ??? ViewModels/              # MVVM view models
?   ??? Services/                # Business logic
?   ??? Models/                  # Data models
?   ??? Helpers/                 # Utility classes
?   ??? Languages/               # i18n files
?   ??? App.xaml                 # Application config
?
??? scripts/
?   ??? Cleanup-OpenWizz.ps1     # This cleanup script
?
??? LICENSE.txt                  # GPL v3 License
```

---

## Troubleshooting

### "Script cannot be run because file not found"
- Make sure you're in the correct directory
- Check that `scripts/Cleanup-OpenWizz.ps1` exists

### "Access Denied" errors
- Run PowerShell as Administrator
- Use `Set-ExecutionPolicy -ExecutionPolicy Bypass -Scope Process -Force`

### Build fails
- Ensure Visual Studio or Build Tools are installed
- Check that C++ workload is installed (for console/dll)
- Check that .NET 10 SDK is installed (for UI)

### Missing projects
- Run `git status` to check if files were deleted
- Run `git restore` if needed
- Ensure the solution file wasn't modified

---

## After Cleanup

Your workspace is now:
- ? Clean (no build artifacts)
- ? Validated (all projects present)
- ? Documented (clear structure)
- ? Ready for development

Next steps:
1. Open `OpenWizz.sln` in Visual Studio
2. Build the solution (F7 or Build ? Build Solution)
3. Run tests to verify everything works
4. Start developing!

---

## Additional Resources

- `WORKSPACE_VALIDATION_REPORT.md` - Detailed validation report
- `LICENSE.txt` - GPL v3 license information
- `ui/Languages/README.md` - Localization guide

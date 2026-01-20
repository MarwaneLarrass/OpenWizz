# OpenWizz Tools

This directory contains utility scripts for maintaining and fixing the OpenWizz project.

## Available Scripts

### QuickFixFrench.ps1
**Purpose:** Fix double-encoded UTF-8 characters (mojibake) in French resource files  
**Usage:**
```powershell
.\tools\QuickFixFrench.ps1
```

This script automatically corrects encoding issues in all French `.resx` files where characters like:
- `Ã©` → `é`
- `Ã ` → `à`
- `Ã¨` → `è`
- And other common mojibake patterns

**When to use:** 
- After editing French resource files if you notice garbled characters
- After importing/copying French translations from external sources
- When French text displays incorrectly in the application

### FixValidationIssues.ps1
**Purpose:** Fix validation issues in the project  
**Usage:**
```powershell
.\tools\FixValidationIssues.ps1
```

### Enable-VcpkgManifest.ps1
**Purpose:** Enable vcpkg manifest mode for dependency management  
**Usage:**
```powershell
.\tools\Enable-VcpkgManifest.ps1
```

### Install-Zstd.ps1 / Install-Zstd-Auto.bat
**Purpose:** Install Zstandard compression library dependency  
**Usage:**
```powershell
.\tools\Install-Zstd.ps1
```
Or run the batch file:
```cmd
.\tools\Install-Zstd-Auto.bat
```

## Maintenance Notes

### French Resource Files
All French resource files should be saved with UTF-8 encoding without BOM. If you encounter encoding issues:

1. Run `QuickFixFrench.ps1` to automatically fix common issues
2. Verify the fix by checking the affected `.fr.resx` files
3. Build the project to ensure no compilation errors

### Icon Files
The project icon (`OWizz.ico`) is automatically copied to the build output directory. This is required for the Setup project (WiX installer) to include the icon in shortcuts and Add/Remove Programs.

## Troubleshooting

### Build Errors Related to French Text
If you see build errors or warnings related to French resource files, run `QuickFixFrench.ps1` first, then rebuild.

### Missing Dependencies
If compression features are disabled, run `Install-Zstd.ps1` to install the required Zstandard library.

### WiX Setup Build Failures
The Setup project requires all UI project outputs including `OWizz.ico`. If you encounter missing file errors, verify that:
1. The UI project builds successfully
2. `OWizz.ico` exists in `ui\` directory
3. The icon file is set to copy to output directory in `OpenWizz.UI.csproj`

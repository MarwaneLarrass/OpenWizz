# GPL-3 License Header Automation Scripts

## Overview

These scripts automate the process of adding GPL-3 license headers to all OpenWizz source files to ensure license compliance.

## Scripts

### 1. `check_license_compliance.ps1`
**Purpose**: Scan all source files and generate a compliance report.

**Usage**:
```powershell
.\scripts\check_license_compliance.ps1
```

**Output**:
- Console report showing files with/without GPL headers
- Detailed report saved to `docs/LICENSE_COMPLIANCE_REPORT.md`

---

### 2. `backup_before_license.ps1`
**Purpose**: Create a full backup of source code before applying license headers.

**Usage**:
```powershell
.\scripts\backup_before_license.ps1
```

**Output**:
- Creates `backup_before_gpl_YYYYMMDD_HHMMSS/` folder
- Contains copies of `main/`, `dll/`, and `ui/` directories

---

### 3. `add_gpl_headers.ps1`
**Purpose**: Automatically add GPL-3 license headers to all source files.

**Usage**:

**Dry Run (recommended first)**:
```powershell
.\scripts\add_gpl_headers.ps1 -DryRun
```
Shows what would be changed without modifying files.

**Apply Changes**:
```powershell
.\scripts\add_gpl_headers.ps1
```
Adds GPL-3 headers to all files.

**Force Replace Existing Headers**:
```powershell
.\scripts\add_gpl_headers.ps1 -Force
```
Replaces partial headers with full GPL-3 headers.

**Parameters**:
- `-DryRun`: Preview changes without modifying files
- `-Force`: Replace existing partial headers

---

## Recommended Workflow

### Step 1: Check Current Status
```powershell
.\scripts\check_license_compliance.ps1
```
Review the report to see which files need headers.

### Step 2: Create Backup
```powershell
.\scripts\backup_before_license.ps1
```
Safety first! Create a backup before making changes.

### Step 3: Test with Dry Run
```powershell
.\scripts\add_gpl_headers.ps1 -DryRun
```
Preview what will be changed.

### Step 4: Apply Headers
```powershell
.\scripts\add_gpl_headers.ps1
```
Apply GPL-3 headers to all files.

### Step 5: Verify Compliance
```powershell
.\scripts\check_license_compliance.ps1
```
Confirm all files now have proper headers.

### Step 6: Build and Test
```powershell
# Build the solution to ensure no compilation errors
dotnet build OpenWizz.sln -c Release
```

---

## What Gets Modified

### C++ Files (`.cpp`, `.hpp`, `.h`)
- Files in `main/` directory
- Files in `dll/` directory
- Adds standard GPL-3 header with file description

**Example Header**:
```cpp
// ============================================================================
// FileSystemCopier.cpp - File system operations with VSS support
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================
```

### C# Files (`.cs`)
- Files in `ui/` directory
- Excludes: `*.Designer.cs`, `*.g.cs`, `AssemblyInfo.cs`, generated files
- Adds standard GPL-3 header with file description

**Example Header**:
```csharp
// ============================================================================
// CoreApiService.cs - Service for interacting with native library
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================
```

---

## Files Automatically Skipped

The script intelligently skips:
- ? `*.Designer.cs` - Visual Studio generated files
- ? `*.g.cs` / `*.g.i.cs` - XAML generated code
- ? `AssemblyInfo.cs` - Assembly metadata
- ? `AssemblyAttributes.cs` - Build-generated attributes
- ? Files in `obj/` and `bin/` directories
- ? Files that already have full GPL-3 headers

---

## Smart Features

### Intelligent Description Detection
The script tries to extract meaningful file descriptions:
1. Reads existing comments from first 10 lines
2. Detects patterns like `// FileName - Description`
3. Falls back to intelligent defaults based on:
   - File name patterns (ViewModel, Service, Manager, etc.)
   - File location
   - Common naming conventions

### Safe Operation
- Creates `.bak` backup of each file before modification
- Removes backup only after successful write
- UTF-8 encoding preserved
- Error handling with detailed reporting

### Statistics and Reporting
Provides detailed summary:
- Total files processed
- Headers added
- Headers replaced
- Files skipped
- Errors encountered

---

## Troubleshooting

### Issue: "Execution Policy" Error
**Solution**:
```powershell
Set-ExecutionPolicy -Scope Process -ExecutionPolicy Bypass
```

### Issue: Files Still Missing Headers After Run
**Check**:
1. Review console output for skipped files
2. Run with `-Force` flag if partial headers exist
3. Check file is not in exclusion list

### Issue: Compilation Errors After Adding Headers
**Solution**:
1. Check console output for error messages
2. Restore from backup: `backup_before_gpl_*/`
3. Report issue with specific file name

---

## License Compliance Requirements

According to GPL-3:
> Each file should have a license notice stating it is released under GNU GPL v3

? **This is now automated!**

All source files will include:
- Copyright notice
- GPL-3 license statement
- Link to full license text
- Warranty disclaimer

---

## Questions?

- Check `docs/LICENSE_COMPLIANCE_REPORT.md` for detailed file list
- Review `LICENSE.txt` for full GPL-3 license text
- See console output for per-file status

---

**Last Updated**: 2026-01-17
**Script Version**: 1.0
**License**: GPL-3.0-or-later

# GPL-3 License Application Guide for OpenWizz

## Current Status (as of 2026-01-17)

### Scan Results:
- **Total files scanned**: 304 source files
- **Files with full GPL-3 header**: ~9 files (3%)
- **Files with partial headers**: ~263 files (86%)
- **Files with no header**: ~32 files (11%)

### File Breakdown:
- **C++ files** (main/, dll/): 114 files
- **C# files** (ui/): 74 files (excluding generated files)
- **Generated files** (auto-skipped): ~116 files

---

## ?? Critical Finding

**Only 3% of source files have complete GPL-3 license headers!**

Most files have partial headers like:
```cpp
// ============================================================================
// FileName.cpp - Description
// Copyright (c) 2025 - OpenWizz
// ============================================================================
```

**This is NOT sufficient for GPL-3 compliance!**

GPL-3 requires:
1. ? Copyright notice
2. ? **Missing**: GPL-3 license statement
3. ? **Missing**: Link to full license
4. ? **Missing**: Warranty disclaimer

---

## ?? Step-by-Step Application Process

### Option 1: Safe Incremental Approach (Recommended)

#### Step 1: Backup Everything
```powershell
.\scripts\backup_before_license.ps1
```
Creates timestamped backup in `backup_before_gpl_YYYYMMDD_HHMMSS/`

#### Step 2: Test Dry Run
```powershell
.\scripts\add_gpl_headers.ps1 -DryRun
```
Preview changes without modifying files.

#### Step 3: Add Headers to New Files Only
```powershell
.\scripts\add_gpl_headers.ps1
```
Adds GPL-3 to 32 files without any header.

**Result**: 32 files updated, 272 skipped (have partial headers)

#### Step 4: Review and Test Build
```powershell
# Build to ensure no compilation errors
dotnet build OpenWizz.sln -c Release

# Or use Visual Studio: Build -> Build Solution
```

#### Step 5: Replace Partial Headers with Full GPL-3
```powershell
.\scripts\add_gpl_headers.ps1 -Force
```
Replaces 263 partial headers with complete GPL-3 headers.

**Result**: All 304 files now have proper GPL-3 headers!

#### Step 6: Verify Compliance
```powershell
.\scripts\check_license_compliance.ps1
```
Should report 100% compliance.

#### Step 7: Final Build and Test
```powershell
dotnet build OpenWizz.sln -c Release
# Run integration tests
```

---

### Option 2: All-at-Once Approach

For experienced developers who want to apply everything at once:

```powershell
# 1. Backup
.\scripts\backup_before_license.ps1

# 2. Apply with Force (replaces all headers)
.\scripts\add_gpl_headers.ps1 -Force

# 3. Verify
.\scripts\check_license_compliance.ps1

# 4. Build
dotnet build OpenWizz.sln -c Release
```

---

## ?? What Will Be Changed?

### Files That Will Get New Headers (32 files):
- `main/system/FileSystemCopier.cpp`
- `main/system/Config.cpp`
- `main/system/Privileges.cpp`
- Various `.hpp` header files
- Several UI ViewModels and Services

### Files That Will Get Updated Headers with `-Force` (263 files):
- Most C++ implementation and header files
- Most C# service and ViewModel files
- All files with partial copyright notices

### Files That Will Be Skipped (116 files):
- `*.Designer.cs` - Visual Studio generated
- `*.g.cs` / `*.g.i.cs` - XAML generated
- `AssemblyInfo.cs` - Assembly metadata
- Files in `obj/` and `bin/` directories

---

## ? Before and After Examples

### Before (Insufficient):
```cpp
// ============================================================================
// FileSystemCopier.cpp
// OpenWizz Profile Migration Tool
// ============================================================================

#include "../header/FileSystemCopier.hpp"
```

### After (GPL-3 Compliant):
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

#include "../header/FileSystemCopier.hpp"
```

---

## ??? Safety Features

### Automatic Backups
Each file is backed up before modification:
- Creates `.bak` file before write
- Removes backup only after successful write
- If error occurs, original file is restored

### Smart Detection
- Detects existing headers to avoid duplication
- Extracts meaningful descriptions from comments
- Skips generated files automatically

### Error Handling
- Continues processing if one file fails
- Reports errors with file names
- Provides detailed statistics

---

## ?? Recommended Execution

**Best practice for production code:**

```powershell
# Day 1: Add to new files only
.\scripts\backup_before_license.ps1
.\scripts\add_gpl_headers.ps1
# Build and test
dotnet build OpenWizz.sln -c Release

# Day 2: Replace all partial headers (if Day 1 successful)
.\scripts\backup_before_license.ps1  # New backup
.\scripts\add_gpl_headers.ps1 -Force
# Build and test
dotnet build OpenWizz.sln -c Release

# Day 3: Verify and commit
.\scripts\check_license_compliance.ps1
git add .
git commit -m "feat: Add GPL-3 license headers to all source files"
git push
```

---

## ?? Git Commit Message Template

After applying headers:

```
feat: Add GPL-3 license headers to all source files

- Added complete GPL-3 license headers to 304 source files
- Ensures compliance with GPL-3 distribution requirements
- Includes copyright notice, license statement, and warranty disclaimer
- Generated/designer files excluded as appropriate

Refs: #license-compliance
```

---

## ? Frequently Asked Questions

### Q: Will this break my code?
**A**: No. Headers are added before code, not modifying logic. Build after to verify.

### Q: What about generated files?
**A**: Automatically skipped (*.Designer.cs, *.g.cs, AssemblyInfo.cs, etc.)

### Q: Can I revert if something goes wrong?
**A**: Yes! Use the backup: `backup_before_gpl_YYYYMMDD_HHMMSS/`

### Q: Will this affect performance?
**A**: No. Comments don't affect compiled code performance.

### Q: Do I need to do this for every file?
**A**: Yes, for GPL-3 compliance. Every source file should have the header.

### Q: What about third-party code?
**A**: Don't add GPL headers to third-party libraries. Only OpenWizz code.

---

## ?? Support

If you encounter issues:

1. **Check the backup**: Restore from `backup_before_gpl_*/`
2. **Review console output**: Error messages show which files failed
3. **Check file permissions**: Ensure write access to source files
4. **Build errors**: May indicate files that need manual adjustment

---

## ? Final Checklist

Before pushing to GitHub:

- [ ] Backup created
- [ ] Dry run tested
- [ ] Headers applied successfully
- [ ] Build completed without errors
- [ ] Compliance verified (100%)
- [ ] Tests passing
- [ ] Changes committed
- [ ] Documentation updated

---

**Status**: Ready for application
**Risk Level**: Low (safe with backups)
**Time Required**: 5-10 minutes
**Recommended**: Use incremental approach for first time

---

*Last Updated: 2026-01-17*
*Generated by: GPL-3 License Automation Suite v1.0*

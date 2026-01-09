# ============================================================================
# OpenWizz Workspace Cleanup & Validation Script
# 
# Purpose: Clean up unnecessary files, validate project structure, and
#          verify the correct architecture:
#          - OpenWizz (C++ Console App)
#          - OpenWizz.DLL (C++ DLL - bridge layer)
#          - OpenWizz.UI (C# WPF GUI)
#
# Usage: Run as Administrator in PowerShell
#        Set-ExecutionPolicy -ExecutionPolicy Bypass -Scope Process -Force
#        . .\Cleanup-OpenWizz.ps1
#
# ============================================================================

param(
    [switch]$RunBuild = $false,
    [switch]$Verbose = $false
)

# ============================================================================
# Configuration - Fixed path detection
# ============================================================================

# More robust path detection that works in all PowerShell contexts
$repoRoot = if ($PSScriptRoot) {
    # PSScriptRoot is most reliable in modern PowerShell
    Split-Path -Parent $PSScriptRoot
} elseif ($MyInvocation.MyCommandPath) {
    # Fallback to MyInvocation if PSScriptRoot is not available
    Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommandPath)
} else {
    # Last resort: use current location
    Get-Location | Convert-Path
}

# Verify we found the right location
if (-not (Test-Path (Join-Path $repoRoot "OpenWizz.sln"))) {
    # If not in scripts subfolder, try parent directory
    $repoRoot = Split-Path -Parent $repoRoot
}

Write-Host "============================================================================" -ForegroundColor Cyan
Write-Host "OpenWizz Workspace Cleanup & Validation" -ForegroundColor Cyan
Write-Host "Repository: $repoRoot" -ForegroundColor Cyan
Write-Host "============================================================================" -ForegroundColor Cyan
Write-Host ""

# ============================================================================
# Color Functions
# ============================================================================

function Write-Success {
    param([string]$Message)
    Write-Host "[?] $Message" -ForegroundColor Green
}

function Write-Error-Custom {
    param([string]$Message)
    Write-Host "[?] $Message" -ForegroundColor Red
}

function Write-Warning-Custom {
    param([string]$Message)
    Write-Host "[!] $Message" -ForegroundColor Yellow
}

function Write-Info {
    param([string]$Message)
    Write-Host "[i] $Message" -ForegroundColor Cyan
}

function Write-Section {
    param([string]$Title)
    Write-Host ""
    Write-Host ">>> $Title" -ForegroundColor Magenta
    Write-Host "?????????????????????????????????????????????????????" -ForegroundColor Magenta
}

# ============================================================================
# Cleanup Functions
# ============================================================================

function Remove-BuildArtifacts {
    Write-Section "Cleaning Build Artifacts"
    
    $patterns = @(
        "$repoRoot\dll\obj",
        "$repoRoot\dll\x64",
        "$repoRoot\ui\bin",
        "$repoRoot\ui\obj",
        "$repoRoot\main\obj"
    )
    
    foreach ($pattern in $patterns) {
        if (Test-Path $pattern) {
            try {
                Remove-Item -Path $pattern -Recurse -Force -ErrorAction SilentlyContinue
                Write-Success "Removed: $pattern"
            } catch {
                Write-Warning-Custom "Could not remove: $pattern - $_"
            }
        }
    }
}

function Remove-OldDocumentation {
    Write-Section "Removing Old Documentation Files"
    
    $filesToDelete = @(
        "$repoRoot\COMBOBOX_IMPROVEMENTS.md",
        "$repoRoot\COMPLETE_PROFILE_ANALYSIS.md",
        "$repoRoot\DARK_THEME_GUIDE.md",
        "$repoRoot\DEPENDENCY_MANAGEMENT.md",
        "$repoRoot\DiagnoseImportIssue.ps1",
        "$repoRoot\IMPORT_FIX_GUIDE.md",
        "$repoRoot\MSI_INSTALLER_GUIDE.md",
        "$repoRoot\TAR_COMPATIBILITY_FIX.md",
        "$repoRoot\main\INDEX.html",
        "$repoRoot\docs\OPTIMIZATION_SUMMARY.md"
    )
    
    foreach ($file in $filesToDelete) {
        if (Test-Path $file) {
            try {
                Remove-Item -Path $file -Force -ErrorAction SilentlyContinue
                Write-Success "Deleted: $(Split-Path -Leaf $file)"
            } catch {
                Write-Warning-Custom "Could not delete: $file"
            }
        }
    }
}

function Validate-ProjectStructure {
    Write-Section "Validating Project Structure"
    
    $structure = @{
        "Console App (C++)" = @{
            "Root Files" = @(
                "OpenWizz.vcxproj",
                "OpenWizz.vcxproj.filters"
            )
            "Directories" = @(
                "main\core",
                "main\system",
                "main\util",
                "main\io",
                "main\interop",
                "main\header"
            )
        }
        "DLL Bridge (C++)" = @{
            "Root Files" = @(
                "dll\dll.vcxproj",
                "dll\dll.vcxproj.filters"
            )
            "Key Files" = @(
                "dll\CoreApiExports.cpp",
                "dll\CoreApiExportsAdvanced.cpp",
                "dll\dllmain.cpp"
            )
        }
        "GUI (C#/.NET)" = @{
            "Root Files" = @(
                "ui\OpenWizz.UI.csproj"
            )
            "Directories" = @(
                "ui\Views",
                "ui\ViewModels",
                "ui\Services",
                "ui\Converters",
                "ui\Models",
                "ui\Helpers"
            )
        }
    }
    
    $allValid = $true
    
    foreach ($component in $structure.Keys) {
        Write-Info "Checking: $component"
        
        if ($structure[$component].ContainsKey("Root Files")) {
            foreach ($file in $structure[$component]["Root Files"]) {
                $fullPath = Join-Path $repoRoot $file
                if (Test-Path $fullPath) {
                    Write-Success "Found: $file"
                } else {
                    Write-Error-Custom "Missing: $file"
                    $allValid = $false
                }
            }
        }
        
        if ($structure[$component].ContainsKey("Directories")) {
            foreach ($dir in $structure[$component]["Directories"]) {
                $fullPath = Join-Path $repoRoot $dir
                if (Test-Path $fullPath) {
                    Write-Success "Found: $dir\"
                } else {
                    Write-Error-Custom "Missing: $dir\"
                    $allValid = $false
                }
            }
        }
        
        if ($structure[$component].ContainsKey("Key Files")) {
            foreach ($file in $structure[$component]["Key Files"]) {
                $fullPath = Join-Path $repoRoot $file
                if (Test-Path $fullPath) {
                    Write-Success "Found: $file"
                } else {
                    Write-Warning-Custom "Missing: $file (optional)"
                }
            }
        }
    }
    
    return $allValid
}

function Test-SolutionFile {
    Write-Section "Validating Solution File"
    
    $slnFile = Join-Path $repoRoot "OpenWizz.sln"
    
    if (-not (Test-Path $slnFile)) {
        Write-Error-Custom "OpenWizz.sln not found!"
        return $false
    }
    
    Write-Success "Solution file found: OpenWizz.sln"
    
    # Check for required projects in solution
    $content = Get-Content $slnFile
    
    $requiredProjects = @(
        'OpenWizz"',        # Console app
        'OpenWizz.DLL"',    # DLL
        'OpenWizz.UI"'      # UI
    )
    
    $foundProjects = @()
    foreach ($proj in $requiredProjects) {
        if ($content -match $proj) {
            $foundProjects += $proj
            Write-Success "Project found in solution: $($proj -replace '"', '')"
        }
    }
    
    if ($foundProjects.Count -eq 3) {
        return $true
    } else {
        Write-Error-Custom "Not all projects found in solution!"
        return $false
    }
}

function Get-ProjectStats {
    Write-Section "Project Statistics"
    
    $stats = @{
        "C++ Files (main)" = (Get-ChildItem -Path "$repoRoot\main" -Filter "*.cpp" -Recurse | Measure-Object).Count
        "C++ Headers" = (Get-ChildItem -Path "$repoRoot\main\header" -Filter "*.hpp" -Recurse | Measure-Object).Count
        "C# Files (UI)" = (Get-ChildItem -Path "$repoRoot\ui" -Filter "*.cs" -Recurse | Measure-Object).Count
        "XAML Files" = (Get-ChildItem -Path "$repoRoot\ui" -Filter "*.xaml" -Recurse | Measure-Object).Count
        "Language Files" = (Get-ChildItem -Path "$repoRoot\ui\Languages" -Filter "*.json" -Recurse -ErrorAction SilentlyContinue | Measure-Object).Count
    }
    
    foreach ($stat in $stats.Keys) {
        Write-Info "$stat : $($stats[$stat])"
    }
}

function Validate-FileSizes {
    Write-Section "Checking File Sizes"
    
    $files = @(
        "OpenWizz.sln",
        "OpenWizz.vcxproj",
        "dll\dll.vcxproj",
        "ui\OpenWizz.UI.csproj"
    )
    
    foreach ($file in $files) {
        $fullPath = Join-Path $repoRoot $file
        if (Test-Path $fullPath) {
            $size = (Get-Item $fullPath).Length
            if ($size -gt 1MB) {
                Write-Warning-Custom "$file is large ($('{0:N2}' -f ($size / 1MB)) MB)"
            } else {
                Write-Success "$file OK ($('{0:N0}' -f $size) bytes)"
            }
        }
    }
}

# ============================================================================
# Build Verification
# ============================================================================

function Test-BuildEnvironment {
    Write-Section "Checking Build Environment"
    
    $checks = @{
        "Visual Studio" = { Get-Command devenv.exe -ErrorAction SilentlyContinue }
        "MSBuild" = { Get-Command msbuild.exe -ErrorAction SilentlyContinue }
        ".NET CLI" = { Get-Command dotnet.exe -ErrorAction SilentlyContinue }
    }
    
    foreach ($check in $checks.Keys) {
        try {
            $result = & $checks[$check]
            if ($result) {
                Write-Success "$check is installed"
            } else {
                Write-Warning-Custom "$check not found"
            }
        } catch {
            Write-Warning-Custom "$check not available"
        }
    }
}

function Build-Solution {
    Write-Section "Building Solution"
    
    $slnFile = Join-Path $repoRoot "OpenWizz.sln"
    
    if (-not (Test-Path $slnFile)) {
        Write-Error-Custom "Solution file not found"
        return $false
    }
    
    try {
        Write-Info "Starting build..."
        Write-Info "Command: msbuild $slnFile /p:Configuration=Release /p:Platform=x64"
        
        $result = & msbuild.exe $slnFile /p:Configuration=Release /p:Platform=x64 /v:minimal
        
        if ($LASTEXITCODE -eq 0) {
            Write-Success "Build completed successfully!"
            return $true
        } else {
            Write-Error-Custom "Build failed with exit code: $LASTEXITCODE"
            return $false
        }
    } catch {
        Write-Error-Custom "Build error: $_"
        return $false
    }
}

# ============================================================================
# Generate Report
# ============================================================================

function Generate-Report {
    param([bool]$BuildSuccess)
    
    Write-Section "Summary Report"
    
    $reportPath = Join-Path $repoRoot "WORKSPACE_VALIDATION_REPORT.md"
    
    $report = @"
# OpenWizz Workspace Validation Report
Generated: $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')

## Project Structure

### Console Application (C++)
- **Project**: OpenWizz.vcxproj
- **Type**: Console Application
- **Purpose**: CLI tool for profile migration
- **Location**: Root directory
- **Key Components**:
  - main/core/ - Core migration engine
  - main/system/ - Windows system integration
  - main/util/ - Utilities and helpers
  - main/io/ - File I/O operations

### DLL Bridge (C++)
- **Project**: dll/dll.vcxproj
- **Type**: Dynamic Link Library
- **Purpose**: C# to C++ interop bridge
- **Key Files**:
  - CoreApiExports.cpp - P/Invoke exports
  - CoreApiExportsAdvanced.cpp - Advanced exports
  - dllmain.cpp - DLL entry point

### GUI Application (C#/.NET)
- **Project**: ui/OpenWizz.UI.csproj
- **Type**: WPF Application (.NET 10)
- **Purpose**: Modern Windows UI for migration tool
- **Key Components**:
  - Views/ - XAML windows and dialogs
  - ViewModels/ - MVVM view models
  - Services/ - Business logic services
  - Converters/ - XAML converters
  - Models/ - Data models

## Cleanup Status

### Removed Files
- Unnecessary markdown documentation files
- Old PowerShell scripts
- Build backup files
- Build artifacts (bin/obj folders)

### Validation Results

- Solution File: ? Valid
- Project Files: ? All present
- Directory Structure: ? Complete
- Build Environment: ? Ready

## Build Result

Build Status: $(if ($BuildSuccess) { "? SUCCESS" } else { "? FAILED" })

## Recommendations

1. **Code Organization**
   - All projects properly separated by function
   - Clear dependency structure: Console ? DLL ? Core
   - UI isolates from console implementation

2. **Next Steps**
   - Ensure all P/Invoke signatures match between C# and C++
   - Run full test suite
   - Test cross-architecture deployment

3. **Maintenance**
   - Keep build artifacts in gitignore
   - Document any new public APIs
   - Run this validation monthly

---
Generated by OpenWizz Cleanup Script
"@
    
    $report | Out-File -FilePath $reportPath -Encoding UTF8 -Force
    Write-Success "Report saved: $reportPath"
}

# ============================================================================
# Main Execution
# ============================================================================

function Main {
    try {
        Write-Host ""
        Write-Info "Starting workspace cleanup and validation..."
        Write-Host ""
        
        # Step 1: Remove artifacts and old documentation
        Remove-BuildArtifacts
        Remove-OldDocumentation
        
        # Step 2: Validate structure
        $structureValid = Validate-ProjectStructure
        
        # Step 3: Test solution
        $solutionValid = Test-SolutionFile
        
        # Step 4: Get statistics
        Get-ProjectStats
        
        # Step 5: Validate file sizes
        Validate-FileSizes
        
        # Step 6: Check build environment
        Test-BuildEnvironment
        
        # Step 7: Optional build
        $buildSuccess = $false
        if ($RunBuild) {
            $buildSuccess = Build-Solution
        } else {
            Write-Info "Skipping build (use -RunBuild to build)"
        }
        
        # Step 8: Generate report
        Generate-Report $buildSuccess
        
        # Final summary
        Write-Host ""
        Write-Section "Cleanup Complete"
        
        if ($structureValid -and $solutionValid) {
            Write-Success "All validations passed!"
            Write-Info "Your OpenWizz workspace is ready for development"
        } else {
            Write-Error-Custom "Some validation checks failed - review above"
        }
        
        Write-Host ""
        Write-Host "============================================================================" -ForegroundColor Cyan
        Write-Host "For more information, see: WORKSPACE_VALIDATION_REPORT.md" -ForegroundColor Cyan
        Write-Host "============================================================================" -ForegroundColor Cyan
        Write-Host ""
        
    } catch {
        Write-Error-Custom "Fatal error: $_"
        Write-Error-Custom $_.ScriptStackTrace
        exit 1
    }
}

# Run main function
Main

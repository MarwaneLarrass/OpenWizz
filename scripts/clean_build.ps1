# ============================================================================
# clean_build.ps1 - OpenWizz Build Cleanup Script
# 
# Purpose: Removes build artifacts, cache files, and temporary outputs
# Usage: Run from the solution root directory
#
# Copyright (C) 2024-2026 OpenWizz Contributors
# ============================================================================

param(
    [switch]$Deep,       # Also clean .vs folder and user settings
    [switch]$Force,      # Skip confirmation
    [switch]$Verbose     # Show detailed output
)

$ErrorActionPreference = "Continue"
$SolutionRoot = $PSScriptRoot
if (-not $SolutionRoot) {
    $SolutionRoot = Get-Location
}

# Move to parent if we're in scripts folder
if ((Split-Path -Leaf $SolutionRoot) -eq "scripts") {
    $SolutionRoot = Split-Path -Parent $SolutionRoot
}

Write-Host "============================================" -ForegroundColor Cyan
Write-Host "  OpenWizz Build Cleanup Script" -ForegroundColor Cyan
Write-Host "============================================" -ForegroundColor Cyan
Write-Host ""
Write-Host "Solution Root: $SolutionRoot" -ForegroundColor Yellow
Write-Host ""

# Directories to clean
$DirsToClean = @(
    "x64",
    "x86",
    "Debug",
    "Release",
    "bin",
    "obj",
    "lib\obj",
    "dll\obj",
    "dll\x64",
    "dll\x86",
    "ui\bin",
    "ui\obj",
    "main\obj",
    "tests\bin",
    "tests\obj",
    "tools\bin",
    "tools\obj"
)

# Additional directories for deep clean
$DeepCleanDirs = @(
    ".vs",
    "packages",
    "TestResults"
)

# File patterns to clean
$FilePatterns = @(
    "*.user",
    "*.suo",
    "*.cache",
    "*.log",
    "*.pdb",
    "*.ilk",
    "*.iobj",
    "*.ipdb",
    "*.tlog",
    "*.lastbuildstate",
    "*.nupkg"
)

# Files to preserve (won't be deleted even if matching patterns)
$PreservePatterns = @(
    "*\AI\*",
    "*\docs\*"
)

function Should-Preserve {
    param([string]$Path)
    foreach ($pattern in $PreservePatterns) {
        if ($Path -like $pattern) {
            return $true
        }
    }
    return $false
}

function Remove-DirectorySafe {
    param([string]$Path)
    
    if (-not (Test-Path $Path)) {
        if ($Verbose) {
            Write-Host "  [SKIP] Not found: $Path" -ForegroundColor DarkGray
        }
        return 0
    }
    
    if (Should-Preserve $Path) {
        Write-Host "  [PRESERVE] $Path" -ForegroundColor Yellow
        return 0
    }
    
    try {
        $items = Get-ChildItem -Path $Path -Recurse -Force -ErrorAction SilentlyContinue
        $count = $items.Count
        $sizeMB = [math]::Round(($items | Measure-Object -Property Length -Sum).Sum / 1MB, 2)
        
        Remove-Item -Path $Path -Recurse -Force -ErrorAction Stop
        Write-Host "  [REMOVED] $Path ($count items, $sizeMB MB)" -ForegroundColor Green
        return $count
    }
    catch {
        Write-Host "  [ERROR] Failed to remove $Path : $_" -ForegroundColor Red
        return 0
    }
}

function Remove-FilePattern {
    param([string]$Pattern)
    
    $files = Get-ChildItem -Path $SolutionRoot -Filter $Pattern -Recurse -File -Force -ErrorAction SilentlyContinue
    $count = 0
    
    foreach ($file in $files) {
        if (Should-Preserve $file.FullName) {
            if ($Verbose) {
                Write-Host "  [PRESERVE] $($file.FullName)" -ForegroundColor Yellow
            }
            continue
        }
        
        try {
            Remove-Item -Path $file.FullName -Force -ErrorAction Stop
            if ($Verbose) {
                Write-Host "  [REMOVED] $($file.FullName)" -ForegroundColor Green
            }
            $count++
        }
        catch {
            Write-Host "  [ERROR] $($file.FullName): $_" -ForegroundColor Red
        }
    }
    
    return $count
}

# Confirmation
if (-not $Force) {
    Write-Host "This will remove:" -ForegroundColor Yellow
    Write-Host "  - Build output directories (x64, Debug, Release, bin, obj)" -ForegroundColor White
    Write-Host "  - Build cache files (*.pdb, *.log, *.cache, etc.)" -ForegroundColor White
    if ($Deep) {
        Write-Host "  - Visual Studio cache (.vs folder)" -ForegroundColor White
        Write-Host "  - NuGet packages folder" -ForegroundColor White
    }
    Write-Host ""
    $confirm = Read-Host "Continue? (Y/N)"
    if ($confirm -ne "Y" -and $confirm -ne "y") {
        Write-Host "Cancelled." -ForegroundColor Yellow
        exit 0
    }
}

Write-Host ""
Write-Host "Cleaning directories..." -ForegroundColor Cyan
Write-Host ""

$totalItems = 0

# Clean standard directories
foreach ($dir in $DirsToClean) {
    $fullPath = Join-Path $SolutionRoot $dir
    $totalItems += Remove-DirectorySafe $fullPath
}

# Deep clean if requested
if ($Deep) {
    Write-Host ""
    Write-Host "Deep cleaning..." -ForegroundColor Cyan
    Write-Host ""
    
    foreach ($dir in $DeepCleanDirs) {
        $fullPath = Join-Path $SolutionRoot $dir
        $totalItems += Remove-DirectorySafe $fullPath
    }
}

Write-Host ""
Write-Host "Cleaning file patterns..." -ForegroundColor Cyan
Write-Host ""

$fileCount = 0
foreach ($pattern in $FilePatterns) {
    $removed = Remove-FilePattern $pattern
    if ($removed -gt 0) {
        Write-Host "  Removed $removed files matching $pattern" -ForegroundColor Green
        $fileCount += $removed
    }
}

# Clean temporary OpenWizz logs
$tempLogPath = Join-Path $env:TEMP "OpenWizz_Logs"
if (Test-Path $tempLogPath) {
    Write-Host ""
    Write-Host "Cleaning temporary logs..." -ForegroundColor Cyan
    $totalItems += Remove-DirectorySafe $tempLogPath
}

Write-Host ""
Write-Host "============================================" -ForegroundColor Cyan
Write-Host "  Cleanup Complete" -ForegroundColor Green
Write-Host "============================================" -ForegroundColor Cyan
Write-Host ""
Write-Host "  Directories processed: $($DirsToClean.Count + $(if($Deep){$DeepCleanDirs.Count}else{0}))"
Write-Host "  Files removed: $fileCount"
Write-Host ""

if (-not $Deep) {
    Write-Host "Tip: Use -Deep flag to also clean .vs folder and packages" -ForegroundColor DarkGray
}

Write-Host ""

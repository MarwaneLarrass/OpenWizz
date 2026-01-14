# ============================================================================
# CleanBuildArtifacts.ps1
# Cleans all build artifacts, cache, and intermediate files from OpenWizz
#
# Usage: Run from the repository root directory
#   .\scripts\CleanBuildArtifacts.ps1
#
# Copyright (c) 2025-2026 OpenWizz
# ============================================================================

param(
    [switch]$WhatIf,
    [switch]$Verbose
)

$ErrorActionPreference = "Continue"
$RepoRoot = Split-Path -Parent $PSScriptRoot

Write-Host "OpenWizz Build Artifact Cleanup" -ForegroundColor Cyan
Write-Host "================================" -ForegroundColor Cyan
Write-Host "Repository: $RepoRoot"
Write-Host ""

# Directories to remove
$DirsToRemove = @(
    "x64",
    "x86", 
    "Debug",
    "Release",
    "bin",
    "obj",
    ".vs",
    "packages",
    "ipch",
    "TestResults",
    "out",
    ".cache"
)

# File patterns to remove
$FilePatterns = @(
    "*.log",
    "*.tlog",
    "*.ilk",
    "*.idb",
    "*.ipdb",
    "*.iobj",
    "*.cache",
    "*.suo",
    "*.user",
    "*.ncb",
    "*.sdf",
    "*.opensdf",
    "*.VC.db",
    "*.VC.VC.opendb"
)

# Track statistics
$DirsRemoved = 0
$FilesRemoved = 0
$SpaceFreed = 0

# Remove directories
Write-Host "Scanning for build directories..." -ForegroundColor Yellow
foreach ($dirName in $DirsToRemove) {
    $dirs = Get-ChildItem -Path $RepoRoot -Recurse -Directory -Filter $dirName -ErrorAction SilentlyContinue
    foreach ($dir in $dirs) {
        $size = (Get-ChildItem -Path $dir.FullName -Recurse -File -ErrorAction SilentlyContinue | Measure-Object -Property Length -Sum).Sum
        if ($WhatIf) {
            Write-Host "[WhatIf] Would remove directory: $($dir.FullName) (~$([math]::Round($size/1MB, 2)) MB)" -ForegroundColor DarkGray
        } else {
            try {
                Remove-Item -Path $dir.FullName -Recurse -Force -ErrorAction Stop
                Write-Host "Removed: $($dir.FullName)" -ForegroundColor Green
                $DirsRemoved++
                $SpaceFreed += $size
            } catch {
                Write-Host "Failed to remove: $($dir.FullName) - $($_.Exception.Message)" -ForegroundColor Red
            }
        }
    }
}

# Remove files by pattern
Write-Host ""
Write-Host "Scanning for artifact files..." -ForegroundColor Yellow
foreach ($pattern in $FilePatterns) {
    $files = Get-ChildItem -Path $RepoRoot -Recurse -File -Filter $pattern -ErrorAction SilentlyContinue
    foreach ($file in $files) {
        if ($WhatIf) {
            Write-Host "[WhatIf] Would remove file: $($file.FullName)" -ForegroundColor DarkGray
        } else {
            try {
                $size = $file.Length
                Remove-Item -Path $file.FullName -Force -ErrorAction Stop
                if ($Verbose) {
                    Write-Host "Removed: $($file.FullName)" -ForegroundColor Green
                }
                $FilesRemoved++
                $SpaceFreed += $size
            } catch {
                Write-Host "Failed to remove: $($file.FullName) - $($_.Exception.Message)" -ForegroundColor Red
            }
        }
    }
}

# Summary
Write-Host ""
Write-Host "================================" -ForegroundColor Cyan
Write-Host "Cleanup Summary:" -ForegroundColor Cyan
if ($WhatIf) {
    Write-Host "Mode: Dry Run (no files were deleted)" -ForegroundColor Yellow
} else {
    Write-Host "Directories removed: $DirsRemoved" -ForegroundColor Green
    Write-Host "Files removed: $FilesRemoved" -ForegroundColor Green
    Write-Host "Space freed: $([math]::Round($SpaceFreed/1MB, 2)) MB" -ForegroundColor Green
}
Write-Host "================================" -ForegroundColor Cyan

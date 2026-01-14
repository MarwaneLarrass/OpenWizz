# OpenWizz Cleanup Script
# Removes build artifacts, caches, and temporary files

$ErrorActionPreference = "SilentlyContinue"
$root = $PSScriptRoot
if (-not $root) { $root = "." }

Write-Host "=== OpenWizz Cleanup Script ===" -ForegroundColor Cyan
Write-Host "Root: $root" -ForegroundColor Gray

# Directories to remove
$dirsToRemove = @(
    "x64",
    "Debug", 
    "Release",
    ".vs",
    "ipch",
    "TestResults",
    "packages"
)

# Also clean bin/obj in subdirectories
$subDirs = @("bin", "obj")

# File extensions to remove
$extToRemove = @(
    "*.log",
    "*.tmp",
    "*.temp",
    "*.cache",
    "*.bak",
    "*.orig",
    "*.suo",
    "*.user",
    "*.ncb",
    "*.aps",
    "*.pch",
    "*.idb",
    "*.ilk",
    "thumbs.db",
    "desktop.ini",
    ".DS_Store"
)

$totalRemoved = 0
$totalSize = 0

# Remove top-level build directories
foreach ($dir in $dirsToRemove) {
    $path = Join-Path $root $dir
    if (Test-Path $path) {
        $size = (Get-ChildItem -Path $path -Recurse -File -ErrorAction SilentlyContinue | Measure-Object -Property Length -Sum).Sum
        $totalSize += $size
        Write-Host "Removing: $path ($([math]::Round($size/1MB, 2)) MB)" -ForegroundColor Yellow
        Remove-Item -Path $path -Recurse -Force -ErrorAction SilentlyContinue
        $totalRemoved++
    }
}

# Remove bin/obj in all subdirectories
foreach ($subDir in $subDirs) {
    $items = Get-ChildItem -Path $root -Directory -Recurse -Filter $subDir -ErrorAction SilentlyContinue
    foreach ($item in $items) {
        $size = (Get-ChildItem -Path $item.FullName -Recurse -File -ErrorAction SilentlyContinue | Measure-Object -Property Length -Sum).Sum
        $totalSize += $size
        Write-Host "Removing: $($item.FullName) ($([math]::Round($size/1MB, 2)) MB)" -ForegroundColor Yellow
        Remove-Item -Path $item.FullName -Recurse -Force -ErrorAction SilentlyContinue
        $totalRemoved++
    }
}

# Remove temporary files
foreach ($ext in $extToRemove) {
    $files = Get-ChildItem -Path $root -Recurse -Filter $ext -File -ErrorAction SilentlyContinue
    foreach ($file in $files) {
        $totalSize += $file.Length
        Write-Host "Removing file: $($file.FullName)" -ForegroundColor Gray
        Remove-Item -Path $file.FullName -Force -ErrorAction SilentlyContinue
    }
}

Write-Host ""
Write-Host "=== Cleanup Complete ===" -ForegroundColor Green
Write-Host "Directories removed: $totalRemoved" -ForegroundColor Cyan
Write-Host "Space freed: $([math]::Round($totalSize/1MB, 2)) MB" -ForegroundColor Cyan

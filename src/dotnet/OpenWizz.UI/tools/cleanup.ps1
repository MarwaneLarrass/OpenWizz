# ============================================================================
# OpenWizz Comprehensive Cleanup Script
# Removes ALL build artifacts, caches, temporary files, and NuGet packages
# ============================================================================

param(
    [switch]$KeepNuGet,      # Keep NuGet packages
    [switch]$KeepVcpkg,      # Keep vcpkg installed packages
    [switch]$Verbose,        # Show detailed output
    [switch]$WhatIf          # Dry-run mode (show what would be deleted)
)

$ErrorActionPreference = "SilentlyContinue"
$root = Resolve-Path (Join-Path $PSScriptRoot "..")

Write-Host ""
Write-Host "╔══════════════════════════════════════════════════════════╗" -ForegroundColor Cyan
Write-Host "║       OpenWizz Comprehensive Cleanup Script            ║" -ForegroundColor Cyan
Write-Host "╚══════════════════════════════════════════════════════════╝" -ForegroundColor Cyan
Write-Host ""
Write-Host "Root Directory: $root" -ForegroundColor Gray

if ($WhatIf) {
    Write-Host "DRY-RUN MODE - No files will be deleted" -ForegroundColor Yellow
    Write-Host ""
}

$totalRemoved = 0
$totalFiles = 0
$totalSize = 0

# ============================================================================
# Build Output Directories (C++ and .NET)
# ============================================================================
$buildDirs = @(
    # Visual Studio C++ output
    "x64",
    "Win32",
    "Debug",
    "Release",
    
    # Visual Studio cache and metadata
    ".vs",
    "ipch",
    "TestResults",
    
    # NuGet packages cache (project-level)
    "packages",
    
    # vcpkg installed packages (optional)
    $(if (-not $KeepVcpkg) { "vcpkg_installed" } else { $null })
) | Where-Object { $_ -ne $null }

Write-Host "► Cleaning top-level build directories..." -ForegroundColor Cyan

foreach ($dir in $buildDirs) {
    $path = Join-Path $root $dir
    if (Test-Path $path) {
        $items = Get-ChildItem -Path $path -Recurse -File -ErrorAction SilentlyContinue
        $size = ($items | Measure-Object -Property Length -Sum).Sum
        $fileCount = ($items | Measure-Object).Count
        
        $totalSize += $size
        $totalFiles += $fileCount
        
        $sizeText = if ($size -gt 1GB) { "$([math]::Round($size/1GB, 2)) GB" } 
                    elseif ($size -gt 1MB) { "$([math]::Round($size/1MB, 2)) MB" }
                    else { "$([math]::Round($size/1KB, 2)) KB" }
        
        Write-Host "  ✓ $dir ($fileCount files, $sizeText)" -ForegroundColor Yellow
        
        if (-not $WhatIf) {
            Remove-Item -Path $path -Recurse -Force -ErrorAction SilentlyContinue
        }
        $totalRemoved++
    }
}

# ============================================================================
# Project-Level Output Directories (.NET bin/obj and C++ intermediate)
# ============================================================================
Write-Host ""
Write-Host "► Cleaning project output directories..." -ForegroundColor Cyan

$projectOutputDirs = @("bin", "obj")

foreach ($subDir in $projectOutputDirs) {
    $items = Get-ChildItem -Path $root -Directory -Recurse -Filter $subDir -ErrorAction SilentlyContinue
    
    foreach ($item in $items) {
        # Skip vcpkg_installed if user wants to keep it
        if ($KeepVcpkg -and $item.FullName -like "*vcpkg_installed*") {
            continue
        }
        
        $files = Get-ChildItem -Path $item.FullName -Recurse -File -ErrorAction SilentlyContinue
        $size = ($files | Measure-Object -Property Length -Sum).Sum
        $fileCount = ($files | Measure-Object).Count
        
        if ($size -gt 0) {
            $totalSize += $size
            $totalFiles += $fileCount
            
            $relativePath = $item.FullName.Replace($root, "").TrimStart('\')
            $sizeText = if ($size -gt 1MB) { "$([math]::Round($size/1MB, 2)) MB" } else { "$([math]::Round($size/1KB, 2)) KB" }
            
            if ($Verbose) {
                Write-Host "  ✓ $relativePath ($fileCount files, $sizeText)" -ForegroundColor Gray
            }
            
            if (-not $WhatIf) {
                Remove-Item -Path $item.FullName -Recurse -Force -ErrorAction SilentlyContinue
            }
            $totalRemoved++
        }
    }
}

if (-not $Verbose) {
    Write-Host "  ✓ Removed $totalRemoved bin/obj directories" -ForegroundColor Yellow
}

# ============================================================================
# C++ Intermediate Build Files (.tlog, .idb, .pch, etc.)
# ============================================================================
Write-Host ""
Write-Host "► Cleaning C++ intermediate files..." -ForegroundColor Cyan

$cppIntermediateExts = @(
    "*.tlog",      # Build logs
    "*.idb",       # Incremental database
    "*.pdb",       # Debug symbols (project-level)
    "*.ilk",       # Incremental linker
    "*.pch",       # Precompiled headers
    "*.exp",       # Export files
    "*.iobj",      # Intermediate object files
    "*.ipdb",      # Incremental program database
    "*.lastbuildstate", # Build state
    "*.unsuccessfulbuild", # Failed build markers
    "*.recipe",    # Build recipes
    "*.CopyComplete", # Copy completion markers
    "*.FileListAbsolute.txt"  # File lists
)

$cppFiles = @()
foreach ($ext in $cppIntermediateExts) {
    $cppFiles += Get-ChildItem -Path $root -Recurse -Filter $ext -File -ErrorAction SilentlyContinue
}

$cppSize = ($cppFiles | Measure-Object -Property Length -Sum).Sum
$cppCount = ($cppFiles | Measure-Object).Count

if ($cppCount -gt 0) {
    $totalSize += $cppSize
    $totalFiles += $cppCount
    
    $sizeText = if ($cppSize -gt 1MB) { "$([math]::Round($cppSize/1MB, 2)) MB" } else { "$([math]::Round($cppSize/1KB, 2)) KB" }
    Write-Host "  ✓ $cppCount C++ intermediate files ($sizeText)" -ForegroundColor Yellow
    
    if (-not $WhatIf) {
        foreach ($file in $cppFiles) {
            Remove-Item -Path $file.FullName -Force -ErrorAction SilentlyContinue
        }
    }
}

# ============================================================================
# NuGet Packages and Caches
# ============================================================================
if (-not $KeepNuGet) {
    Write-Host ""
    Write-Host "► Cleaning NuGet caches..." -ForegroundColor Cyan
    
    # Global NuGet HTTP cache
    $nugetHttpCache = "$env:LOCALAPPDATA\NuGet\v3-cache"
    if (Test-Path $nugetHttpCache) {
        $size = (Get-ChildItem -Path $nugetHttpCache -Recurse -File -ErrorAction SilentlyContinue | Measure-Object -Property Length -Sum).Sum
        if ($size -gt 0) {
            $sizeText = if ($size -gt 1MB) { "$([math]::Round($size/1MB, 2)) MB" } else { "$([math]::Round($size/1KB, 2)) KB" }
            Write-Host "  ✓ NuGet HTTP cache ($sizeText)" -ForegroundColor Yellow
            
            if (-not $WhatIf) {
                Remove-Item -Path $nugetHttpCache -Recurse -Force -ErrorAction SilentlyContinue
            }
        }
    }
    
    # Project-level packages folder (already handled in $buildDirs)
    # Global NuGet packages folder is NOT cleaned by default (shared across projects)
}

# ============================================================================
# Temporary Files and IDE Artifacts
# ============================================================================
Write-Host ""
Write-Host "► Cleaning temporary files and IDE artifacts..." -ForegroundColor Cyan

$tempFilePatterns = @(
    "*.log",          # Log files
    "*.tmp",          # Temporary files
    "*.temp",         # Temporary files
    "*.cache",        # Cache files
    "*.bak",          # Backup files
    "*.orig",         # Merge conflict originals
    "*.suo",          # Visual Studio user options
    "*.user",         # User-specific project settings
    "*.ncb",          # IntelliSense database (old VS)
    "*.aps",          # Resource binary cache
    "thumbs.db",      # Windows thumbnail cache
    "desktop.ini",    # Windows folder settings
    ".DS_Store",      # macOS folder settings
    "*.vscode",       # VS Code settings (directory)
    "*.idea",         # JetBrains settings (directory)
    "*.swp",          # Vim swap files
    "*~"              # Editor backup files
)

$tempFiles = @()
foreach ($pattern in $tempFilePatterns) {
    if ($pattern.EndsWith("*")) {
        # Directory pattern - not handled here
        continue
    }
    $tempFiles += Get-ChildItem -Path $root -Recurse -Filter $pattern -File -ErrorAction SilentlyContinue
}

# Also remove .vs directories that might have been missed
$vsUserDirs = Get-ChildItem -Path $root -Recurse -Directory -Filter ".vs" -ErrorAction SilentlyContinue
foreach ($vsDir in $vsUserDirs) {
    $files = Get-ChildItem -Path $vsDir.FullName -Recurse -File -ErrorAction SilentlyContinue
    $tempFiles += $files
    
    if ($files.Count -gt 0 -and -not $WhatIf) {
        Remove-Item -Path $vsDir.FullName -Recurse -Force -ErrorAction SilentlyContinue
    }
}

$tempSize = ($tempFiles | Measure-Object -Property Length -Sum).Sum
$tempCount = ($tempFiles | Measure-Object).Count

if ($tempCount -gt 0) {
    $totalSize += $tempSize
    $totalFiles += $tempCount
    
    $sizeText = if ($tempSize -gt 1MB) { "$([math]::Round($tempSize/1MB, 2)) MB" } else { "$([math]::Round($tempSize/1KB, 2)) KB" }
    Write-Host "  ✓ $tempCount temporary files ($sizeText)" -ForegroundColor Yellow
    
    if (-not $WhatIf) {
        foreach ($file in $tempFiles) {
            if (Test-Path $file.FullName) {
                Remove-Item -Path $file.FullName -Force -ErrorAction SilentlyContinue
            }
        }
    }
}

# ============================================================================
# ReSharper / Rider Caches
# ============================================================================
$reSharperCache = Get-ChildItem -Path $root -Recurse -Directory -Filter "_ReSharper*" -ErrorAction SilentlyContinue
if ($reSharperCache.Count -gt 0) {
    Write-Host ""
    Write-Host "► Cleaning ReSharper/Rider caches..." -ForegroundColor Cyan
    
    foreach ($cache in $reSharperCache) {
        $size = (Get-ChildItem -Path $cache.FullName -Recurse -File -ErrorAction SilentlyContinue | Measure-Object -Property Length -Sum).Sum
        if ($size -gt 0) {
            $sizeText = if ($size -gt 1MB) { "$([math]::Round($size/1MB, 2)) MB" } else { "$([math]::Round($size/1KB, 2)) KB" }
            Write-Host "  ✓ $($cache.Name) ($sizeText)" -ForegroundColor Yellow
            
            if (-not $WhatIf) {
                Remove-Item -Path $cache.FullName -Recurse -Force -ErrorAction SilentlyContinue
            }
        }
    }
}

# ============================================================================
# MSBuild Binary Logs
# ============================================================================
$binLogs = Get-ChildItem -Path $root -Recurse -Filter "*.binlog" -File -ErrorAction SilentlyContinue
if ($binLogs.Count -gt 0) {
    $binLogSize = ($binLogs | Measure-Object -Property Length -Sum).Sum
    $sizeText = if ($binLogSize -gt 1MB) { "$([math]::Round($binLogSize/1MB, 2)) MB" } else { "$([math]::Round($binLogSize/1KB, 2)) KB" }
    
    Write-Host ""
    Write-Host "► Cleaning MSBuild binary logs..." -ForegroundColor Cyan
    Write-Host "  ✓ $($binLogs.Count) .binlog files ($sizeText)" -ForegroundColor Yellow
    
    if (-not $WhatIf) {
        foreach ($log in $binLogs) {
            Remove-Item -Path $log.FullName -Force -ErrorAction SilentlyContinue
        }
    }
}

# ============================================================================
# Application Data and Logs
# ============================================================================
Write-Host ""
Write-Host "► Checking application runtime artifacts..." -ForegroundColor Cyan

$appDataPath = "$env:APPDATA\OpenWizz"
$localAppDataPath = "$env:LOCALAPPDATA\OpenWizz"

$appDataExists = Test-Path $appDataPath
$localAppDataExists = Test-Path $localAppDataPath

if ($appDataExists -or $localAppDataExists) {
    Write-Host "  ⚠ Application data folders found:" -ForegroundColor Yellow
    
    if ($appDataExists) {
        $size = (Get-ChildItem -Path $appDataPath -Recurse -File -ErrorAction SilentlyContinue | Measure-Object -Property Length -Sum).Sum
        $sizeText = if ($size -gt 1MB) { "$([math]::Round($size/1MB, 2)) MB" } else { "$([math]::Round($size/1KB, 2)) KB" }
        Write-Host "    - $appDataPath ($sizeText)" -ForegroundColor Gray
    }
    
    if ($localAppDataExists) {
        $size = (Get-ChildItem -Path $localAppDataPath -Recurse -File -ErrorAction SilentlyContinue | Measure-Object -Property Length -Sum).Sum
        $sizeText = if ($size -gt 1MB) { "$([math]::Round($size/1MB, 2)) MB" } else { "$([math]::Round($size/1KB, 2)) KB" }
        Write-Host "    - $localAppDataPath ($sizeText)" -ForegroundColor Gray
    }
    
    Write-Host "    Note: User settings and logs NOT removed. Delete manually if needed." -ForegroundColor DarkGray
}

# ============================================================================
# Summary
# ============================================================================
Write-Host ""
Write-Host "╔══════════════════════════════════════════════════════════╗" -ForegroundColor Green
Write-Host "║                  Cleanup Complete                       ║" -ForegroundColor Green
Write-Host "╚══════════════════════════════════════════════════════════╝" -ForegroundColor Green

$finalSize = if ($totalSize -gt 1GB) { 
    "$([math]::Round($totalSize/1GB, 2)) GB" 
} elseif ($totalSize -gt 1MB) { 
    "$([math]::Round($totalSize/1MB, 2)) MB" 
} else { 
    "$([math]::Round($totalSize/1KB, 2)) KB" 
}

Write-Host ""
Write-Host "  Files processed:  $totalFiles" -ForegroundColor Cyan
Write-Host "  Space freed:      $finalSize" -ForegroundColor Cyan

if ($WhatIf) {
    Write-Host ""
    Write-Host "  DRY-RUN: No files were actually deleted." -ForegroundColor Yellow
    Write-Host "  Remove -WhatIf parameter to perform actual cleanup." -ForegroundColor Yellow
}

if ($KeepNuGet) {
    Write-Host ""
    Write-Host "  NuGet caches were preserved (-KeepNuGet)" -ForegroundColor Gray
}

if ($KeepVcpkg) {
    Write-Host ""
    Write-Host "  vcpkg packages were preserved (-KeepVcpkg)" -ForegroundColor Gray
}

Write-Host ""

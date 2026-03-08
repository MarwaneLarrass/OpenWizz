# ============================================================================
# Generate-ResxKeys.ps1
# Automatically generate missing resx keys from XAML Localized bindings
#
# Scans XAML files for {res:Localized ...} markup extension usages and ensures
# each referenced key exists in the matching .resx file. Missing keys are
# appended with a placeholder value.
#
# Usage:
#   .\Generate-ResxKeys.ps1                   # Scan + report only
#   .\Generate-ResxKeys.ps1 -Fix              # Add missing keys to resx
#   .\Generate-ResxKeys.ps1 -Verbose          # Detailed output
#
# Copyright (c) 2025-2026 OpenWizz
# ============================================================================

param(
    [switch]$Fix,            # Actually add missing keys to resx files
    [switch]$Verbose         # Show detailed per-file output
)

$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..")

Write-Host ""
Write-Host "========================================================" -ForegroundColor Cyan
Write-Host "  OpenWizz Resx Key Generator" -ForegroundColor Cyan
Write-Host "========================================================" -ForegroundColor Cyan
Write-Host "  Root: $root" -ForegroundColor Gray
Write-Host ""

# ============================================================================
# Map: prefix -> resx file path (relative to ui/)
# ============================================================================
$resxMap = @{
    "Import"    = "Resources\Import\ImportStrings.resx"
    "Export"    = "Resources\Export\ExportStrings.resx"
    "Settings"  = "Resources\Settings\SettingsStrings.resx"
    "Profiles"  = "Resources\Profiles\ProfilesStrings.resx"
    "Advanced"  = "Resources\Advanced\AdvancedStrings.resx"
    "Queue"     = "Resources\Queue\QueueStrings.resx"
    "Shared"    = "Resources\Shared\SharedStrings.resx"
}

# ============================================================================
# Step 1: Scan XAML files for {res:Localized ...} references
# ============================================================================
$xamlFiles = Get-ChildItem -Path $root -Filter "*.xaml" -Recurse -File | Where-Object {
    $_.FullName -notlike "*\obj\*" -and $_.FullName -notlike "*\bin\*"
}

$allReferences = @()

foreach ($file in $xamlFiles) {
    $content = Get-Content $file.FullName -Raw
    
    # Match patterns like {res:Localized Import.Import_SomeKey} or {res:Localized Settings.Settings_SomeKey}
    $matches = [regex]::Matches($content, '\{res:Localized\s+([A-Za-z]+)\.([A-Za-z0-9_]+)\}')
    
    foreach ($match in $matches) {
        $prefix = $match.Groups[1].Value
        $key = $match.Groups[2].Value
        
        $allReferences += [PSCustomObject]@{
            Prefix   = $prefix
            Key      = $key
            File     = $file.Name
            FullPath = $file.FullName
        }
    }
}

$uniqueRefs = $allReferences | Sort-Object -Property Prefix, Key -Unique

Write-Host "  Found $($allReferences.Count) total references ($($uniqueRefs.Count) unique keys)" -ForegroundColor White
Write-Host ""

# ============================================================================
# Step 2: Check each key exists in the corresponding resx
# ============================================================================
$missingKeys = @()
$existingKeys = @()

foreach ($ref in $uniqueRefs) {
    $resxRelPath = $resxMap[$ref.Prefix]
    
    if (-not $resxRelPath) {
        Write-Host "  [WARN] Unknown prefix '$($ref.Prefix)' for key '$($ref.Key)' in $($ref.File)" -ForegroundColor Yellow
        continue
    }
    
    $resxFullPath = Join-Path $root $resxRelPath
    
    if (-not (Test-Path $resxFullPath)) {
        Write-Host "  [WARN] Resx file not found: $resxRelPath" -ForegroundColor Yellow
        continue
    }
    
    $resxContent = Get-Content $resxFullPath -Raw
    
    # Check if key exists in resx
    $keyPattern = "name=`"$($ref.Key)`""
    
    if ($resxContent -match [regex]::Escape($keyPattern)) {
        $existingKeys += $ref
        if ($Verbose) {
            Write-Host "    [OK] $($ref.Prefix).$($ref.Key)" -ForegroundColor DarkGreen
        }
    } else {
        $missingKeys += [PSCustomObject]@{
            Prefix    = $ref.Prefix
            Key       = $ref.Key
            ResxPath  = $resxFullPath
            ResxRel   = $resxRelPath
            XamlFile  = $ref.File
        }
    }
}

# ============================================================================
# Step 3: Report
# ============================================================================
Write-Host "  Results:" -ForegroundColor White
Write-Host "    Existing keys: $($existingKeys.Count)" -ForegroundColor Green
Write-Host "    Missing keys:  $($missingKeys.Count)" -ForegroundColor $(if ($missingKeys.Count -gt 0) { "Red" } else { "Green" })
Write-Host ""

if ($missingKeys.Count -gt 0) {
    Write-Host "  Missing Keys:" -ForegroundColor Yellow
    
    $grouped = $missingKeys | Group-Object -Property ResxRel
    
    foreach ($group in $grouped) {
        Write-Host ""
        Write-Host "    [$($group.Name)]" -ForegroundColor Cyan
        foreach ($item in $group.Group) {
            Write-Host "      - $($item.Key)  (from $($item.XamlFile))" -ForegroundColor White
        }
    }
    
    Write-Host ""
    
    # ============================================================================
    # Step 4: Fix (add missing keys)
    # ============================================================================
    if ($Fix) {
        Write-Host "  Fixing: adding missing keys to resx files..." -ForegroundColor Yellow
        
        foreach ($group in $grouped) {
            $resxPath = $group.Group[0].ResxPath
            $resxContent = Get-Content $resxPath -Raw
            
            foreach ($item in $group.Group) {
                # Generate a placeholder value from the key name
                # e.g., Import_UserFoldersTitle -> "User Folders Title"
                $placeholder = $item.Key -replace '^[A-Za-z]+_', '' -creplace '([A-Z])', ' $1'
                $placeholder = $placeholder.Trim()
                
                $newEntry = @"

  <data name="$($item.Key)" xml:space="preserve">
    <value>$placeholder</value>
    <comment>Auto-generated by Generate-ResxKeys.ps1</comment>
  </data>
"@
                
                # Insert before closing </root>
                $resxContent = $resxContent -replace '</root>', "$newEntry`n</root>"
                
                Write-Host "      + $($item.Key) = '$placeholder'" -ForegroundColor Green
            }
            
            Set-Content -Path $resxPath -Value $resxContent -Encoding UTF8
            Write-Host "    Saved: $($group.Name)" -ForegroundColor Green
        }
        
        Write-Host ""
        Write-Host "  Done! $($missingKeys.Count) key(s) added." -ForegroundColor Green
    } else {
        Write-Host "  Run with -Fix to add missing keys automatically." -ForegroundColor Gray
    }
} else {
    Write-Host "  All XAML references have matching resx keys." -ForegroundColor Green
}

Write-Host ""
Write-Host "========================================================" -ForegroundColor Cyan
Write-Host ""

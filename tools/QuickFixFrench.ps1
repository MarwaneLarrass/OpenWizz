# Quick fix for French encoding - Run this to fix all remaining encoding issues
$ErrorActionPreference = "Stop"

Write-Host "Fixing French resource file encodings..." -ForegroundColor Cyan

# Get all French resource files
$files = @(
    "ui\Resources\Settings\SettingsStrings.fr.resx",
    "ui\Resources\Profiles\ProfilesStrings.fr.resx",
    "ui\Resources\Export\ExportStrings.fr.resx",
    "ui\Resources\Import\ImportStrings.fr.resx",
    "ui\Resources\Queue\QueueStrings.fr.resx",
    "ui\Resources\Advanced\AdvancedStrings.fr.resx"
)

$fixedCount = 0

foreach ($file in $files) {
    if (-not (Test-Path $file)) {
        Write-Host "  Skipping $file (not found)" -ForegroundColor Gray
        continue
    }
    
    Write-Host "Processing: $file" -ForegroundColor Yellow
    
    # Read file as bytes then decode
    $bytes = [System.IO.File]::ReadAllBytes($file)
    $content = [System.Text.Encoding]::UTF8.GetString($bytes)
    $original = $content
    
    # Fix common mojibake patterns
    $content = $content -replace '\u00C3\u00A9', '\u00E9'  # e-acute
    $content = $content -replace '\u00C3\u00A0', '\u00E0'  # a-grave
    $content = $content -replace '\u00C3\u00A8', '\u00E8'  # e-grave
    $content = $content -replace '\u00C3\u00AA', '\u00EA'  # e-circumflex
    $content = $content -replace '\u00C3\u00B4', '\u00F4'  # o-circumflex
    $content = $content -replace '\u00C3\u00A7', '\u00E7'  # c-cedilla
    $content = $content -replace '\u00C3\u00BB', '\u00FB'  # u-circumflex
    $content = $content -replace '\u00C3\u00AE', '\u00EE'  # i-circumflex
    $content = $content -replace '\u00C3\u00AB', '\u00EB'  # e-diaeresis
    $content = $content -replace '\u00C3\u00A2', '\u00E2'  # a-circumflex
    $content = $content -replace '\u00C3\u00B9', '\u00F9'  # u-grave
    $content = $content -replace '\u00C3\u00AF', '\u00EF'  # i-diaeresis
    
    if ($content -ne $original) {
        $utf8 = New-Object System.Text.UTF8Encoding($false)
        [System.IO.File]::WriteAllText($file, $content, $utf8)
        Write-Host "  Fixed!" -ForegroundColor Green
        $fixedCount++
    } else {
        Write-Host "  Already correct" -ForegroundColor Gray
    }
}

Write-Host "" -ForegroundColor Cyan
Write-Host "Done! Fixed $fixedCount file(s)" -ForegroundColor Green


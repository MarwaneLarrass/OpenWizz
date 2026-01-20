# Fix-JsonEncoding.ps1
# Script to fix double-encoded UTF-8 characters in JSON language files
# This converts incorrectly encoded characters like "Ã©" back to "é"

$jsonFiles = @(
    "fr.json",
    "es.json",
    "de.json"
)

$replacements = @{
    # Common French characters
    "Ã©" = "é"
    "Ã¨" = "è"
    "Ãª" = "ê"
    "Ã " = "à"
    "Ã´" = "ô"
    "Ã»" = "û"
    "Ã§" = "ç"
    "Ã¯" = "ï"
    "Ã®" = "î"
    "Ã¼" = "ü"
    "Ã«" = "ë"
    "Ã‰" = "É"
    "Ãˆ" = "È"
    "ÃŠ" = "Ê"
    "Ã€" = "À"
    "Ã‡" = "Ç"
    
    # Spanish characters
    "Ã±" = "ñ"
    "Ã³" = "ó"
    "Ã­" = "í"
    "Ãº" = "ú"
    "Ã¡" = "á"
    "Ã'" = "Ñ"
    "Ã"" = "Ó"
    "Ã" = "Í"
    "Ãš" = "Ú"
    "Ã" = "Á"
    "Â¿" = "¿"
    "Â¡" = "¡"
    
    # German characters
    "Ã¤" = "ä"
    "Ã¶" = "ö"
    "ÃŸ" = "ß"
    "Ã„" = "Ä"
    "Ã–" = "Ö"
    "Ãœ" = "Ü"
}

foreach ($file in $jsonFiles) {
    $filePath = Join-Path $PSScriptRoot $file
    
    if (Test-Path $filePath) {
        Write-Host "Processing $file..." -ForegroundColor Cyan
        
        # Read file content as UTF-8
        $content = Get-Content -Path $filePath -Raw -Encoding UTF8
        
        # Apply replacements
        $fixedCount = 0
        foreach ($bad in $replacements.Keys) {
            $good = $replacements[$bad]
            $matches = ([regex]::Matches($content, [regex]::Escape($bad))).Count
            if ($matches -gt 0) {
                $content = $content -replace [regex]::Escape($bad), $good
                $fixedCount += $matches
                Write-Host "  Fixed $matches occurrence(s) of '$bad' -> '$good'" -ForegroundColor Yellow
            }
        }
        
        if ($fixedCount -gt 0) {
            # Create backup
            $backupPath = "$filePath.backup"
            Copy-Item -Path $filePath -Destination $backupPath -Force
            Write-Host "  Created backup: $backupPath" -ForegroundColor Gray
            
            # Save fixed content with UTF-8 encoding (with BOM)
            $content | Out-File -FilePath $filePath -Encoding UTF8 -NoNewline
            Write-Host "  Saved fixed file with proper UTF-8 encoding" -ForegroundColor Green
            Write-Host "  Total fixes: $fixedCount" -ForegroundColor Green
        } else {
            Write-Host "  No encoding issues found" -ForegroundColor Green
        }
        
        Write-Host ""
    } else {
        Write-Host "File not found: $file" -ForegroundColor Red
    }
}

Write-Host "Encoding fix complete!" -ForegroundColor Green
Write-Host ""
Write-Host "IMPORTANT: Please verify the changes and test the application." -ForegroundColor Yellow
Write-Host "Backup files (.backup) have been created for safety." -ForegroundColor Yellow

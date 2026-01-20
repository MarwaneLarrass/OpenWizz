# Fix-ResxAccents.ps1
# Script pour corriger tous les accents français mal encodés dans les fichiers .resx

Write-Host "=== Correction des accents français dans les fichiers .resx ===" -ForegroundColor Cyan
Write-Host ""

# Mapping des caractères mal encodés vers les bons caractères
$replacements = @{
    # Minuscules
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
    
    # Majuscules
    "Ã‰" = "É"
    "Ãˆ" = "È"
    "ÃŠ" = "Ê"
    "Ã€" = "À"
    "Ã‡" = "Ç"
    "Ã‹" = "Ë"
    "Ã" = "Î"
    "Ã'" = "Ô"
    "Ã›" = "Û"
}

# Trouver tous les fichiers .fr.resx
$resxFiles = Get-ChildItem -Path "ui" -Filter "*.fr.resx" -Recurse

$totalFiles = $resxFiles.Count
$fixedFiles = 0
$totalReplacements = 0

Write-Host "Fichiers trouvés: $totalFiles" -ForegroundColor Yellow
Write-Host ""

foreach ($file in $resxFiles) {
    $relativePath = $file.FullName.Replace($PSScriptRoot + "\", "")
    Write-Host "Traitement: $relativePath" -ForegroundColor Cyan
    
    # Lire le contenu
    $content = Get-Content -Path $file.FullName -Raw -Encoding UTF8
    $originalContent = $content
    $fileReplacements = 0
    
    # Appliquer les remplacements
    foreach ($bad in $replacements.Keys) {
        $good = $replacements[$bad]
        $matches = ([regex]::Matches($content, [regex]::Escape($bad))).Count
        if ($matches -gt 0) {
            $content = $content -replace [regex]::Escape($bad), $good
            $fileReplacements += $matches
            Write-Host "  ✓ Corrigé $matches occurrence(s) de '$bad' → '$good'" -ForegroundColor Green
        }
    }
    
    if ($fileReplacements -gt 0) {
        # Créer un backup
        $backupPath = $file.FullName + ".bak"
        Copy-Item -Path $file.FullName -Destination $backupPath -Force
        
        # Sauvegarder avec UTF-8 BOM
        [System.IO.File]::WriteAllText($file.FullName, $content, [System.Text.UTF8Encoding]::new($true))
        
        $fixedFiles++
        $totalReplacements += $fileReplacements
        Write-Host "  💾 Sauvegardé avec $fileReplacements correction(s)" -ForegroundColor Yellow
        Write-Host "  📋 Backup créé: $backupPath" -ForegroundColor Gray
    } else {
        Write-Host "  ✓ Aucune correction nécessaire" -ForegroundColor Green
    }
    
    Write-Host ""
}

Write-Host "=== Résumé ===" -ForegroundColor Cyan
Write-Host "Fichiers traités: $totalFiles" -ForegroundColor White
Write-Host "Fichiers corrigés: $fixedFiles" -ForegroundColor Yellow
Write-Host "Corrections totales: $totalReplacements" -ForegroundColor Green
Write-Host ""
Write-Host "✓ Terminé! Les backups (.bak) ont été créés pour chaque fichier modifié." -ForegroundColor Green

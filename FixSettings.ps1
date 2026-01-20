# Correction finale des accents français dans tous les fichiers .resx

$replacements = @{
    'VÃ©rifier les mises Ã  jour' = 'Vérifier les mises à jour'
    'Notifier Ã  la fin' = 'Notifier à la fin'
    'paramÃ¨tres' = 'paramètres'
    'problÃ¨mes' = 'problèmes'
    'compatibilitÃ©' = 'compatibilité'
    'prÃ©caution' = 'précaution'
    'rÃ©seaux' = 'réseaux'
    'tÃ©lÃ©chargements' = 'téléchargements'
}

$file = "ui\Resources\Settings\SettingsStrings.fr.resx"
Write-Host "Correction de $file..." -ForegroundColor Cyan

$content = [System.IO.File]::ReadAllText($file, [System.Text.Encoding]::UTF8)

foreach ($key in $replacements.Keys) {
    $value = $replacements[$key]
    if ($content.Contains($key)) {
        $content = $content.Replace($key, $value)
        Write-Host "  ✓ Corrigé: $key -> $value" -ForegroundColor Green
    }
}

[System.IO.File]::WriteAllText($file, $content, [System.Text.UTF8Encoding]::new($true))
Write-Host "✓ Fichier sauvegardé" -ForegroundColor Green

# Vérification
$remaining = (Select-String -Path $file -Pattern "[ÃƒÂ]").Count
if ($remaining -eq 0) {
    Write-Host "✓ Settings fini!" -ForegroundColor Green
} else {
    Write-Host "⚠ Il reste $remaining occurrences" -ForegroundColor Yellow
}

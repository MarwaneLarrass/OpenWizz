$ErrorActionPreference = "Stop"

Write-Host "Fixing resource file validation issues..." -ForegroundColor Cyan

# Fix SharedStrings.fr.resx
$fileFr = "ui\Resources\Shared\SharedStrings.fr.resx"
Write-Host "`nProcessing: $fileFr"
$contentFr = [System.IO.File]::ReadAllText($fileFr, [System.Text.Encoding]::UTF8)

# Fix Message_AddedToQueue - add {0} parameter
if ($contentFr -match "Message_AddedToQueue") {
    $contentFr = $contentFr -replace '(<data name="Message_AddedToQueue"[^>]*>\s*<value>)[^<]*(</value>)', '$1&apos;{0}&apos; ajouté à la file$2'
    Write-Host "  - Fixed Message_AddedToQueue (added {0} parameter)" -ForegroundColor Green
}

# Fix Validation_PleaseSelectArchive - add period
if ($contentFr -match "Validation_PleaseSelectArchive") {
    $contentFr = $contentFr -replace '(<data name="Validation_PleaseSelectArchive"[^>]*>\s*<value>Veuillez sélectionner un fichier archive)(</value>)', '$1.$2'
    Write-Host "  - Fixed Validation_PleaseSelectArchive (added period)" -ForegroundColor Green
}

# Fix Validation_PleaseSelectTargetUser - add period
if ($contentFr -match "Validation_PleaseSelectTargetUser") {
    $contentFr = $contentFr -replace '(<data name="Validation_PleaseSelectTargetUser"[^>]*>\s*<value>Veuillez sélectionner un utilisateur cible)(</value>)', '$1.$2'
    Write-Host "  - Fixed Validation_PleaseSelectTargetUser (added period)" -ForegroundColor Green
}

$utf8 = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllText($fileFr, $contentFr, $utf8)
Write-Host "  Saved!" -ForegroundColor Cyan

Write-Host "`nComplete!" -ForegroundColor Cyan

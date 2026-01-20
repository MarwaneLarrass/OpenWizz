# ============================================================================
# quick-fix-zstd.ps1
# Solution rapide pour télécharger et configurer zstd manuellement
#
# Usage: .\quick-fix-zstd.ps1
#
# Ce script est une alternative si vcpkg ne fonctionne pas.
# ============================================================================

$ErrorActionPreference = "Stop"

Write-Host ""
Write-Host "=== Solution Rapide - Installation manuelle de zstd ===" -ForegroundColor Cyan
Write-Host ""

$zstdVersion = "1.5.5"
$zstdUrl = "https://github.com/facebook/zstd/releases/download/v$zstdVersion/zstd-v$zstdVersion-win64.zip"
$tempZip = "$env:TEMP\zstd.zip"
$extractPath = "$env:TEMP\zstd-extracted"
$targetLibDir = ".\external\zstd\lib"
$targetIncludeDir = ".\external\zstd\include"

try {
    # Create directories
    Write-Host "Création des répertoires..." -ForegroundColor Yellow
    New-Item -ItemType Directory -Force -Path $targetLibDir | Out-Null
    New-Item -ItemType Directory -Force -Path $targetIncludeDir | Out-Null
    New-Item -ItemType Directory -Force -Path $extractPath | Out-Null

    # Download zstd
    Write-Host "Téléchargement de zstd v$zstdVersion..." -ForegroundColor Yellow
    Write-Host "URL: $zstdUrl" -ForegroundColor Gray
    
    $webClient = New-Object System.Net.WebClient
    $webClient.DownloadFile($zstdUrl, $tempZip)
    
    Write-Host "✓ Téléchargement terminé" -ForegroundColor Green

    # Extract
    Write-Host "Extraction de l'archive..." -ForegroundColor Yellow
    Expand-Archive -Path $tempZip -DestinationPath $extractPath -Force

    # Find and copy files
    Write-Host "Copie des fichiers..." -ForegroundColor Yellow
    
    # Find lib files (static library)
    $libFiles = Get-ChildItem -Path $extractPath -Filter "libzstd_static.lib" -Recurse -ErrorAction SilentlyContinue
    if (-not $libFiles) {
        $libFiles = Get-ChildItem -Path $extractPath -Filter "zstd_static.lib" -Recurse -ErrorAction SilentlyContinue
    }
    if (-not $libFiles) {
        $libFiles = Get-ChildItem -Path $extractPath -Filter "zstd.lib" -Recurse -ErrorAction SilentlyContinue
    }

    if ($libFiles) {
        $libFile = $libFiles[0]
        Copy-Item -Path $libFile.FullName -Destination "$targetLibDir\zstd.lib" -Force
        Write-Host "  ✓ Copié: zstd.lib" -ForegroundColor Green
    }
    else {
        Write-Host "  ⚠ Aucun fichier .lib trouvé dans l'archive" -ForegroundColor Yellow
        Write-Host "  Recherche de DLL pour créer lib d'import..." -ForegroundColor Yellow
        
        # Find DLL and create import lib
        $dllFiles = Get-ChildItem -Path $extractPath -Filter "libzstd.dll" -Recurse -ErrorAction SilentlyContinue
        if ($dllFiles) {
            $dllFile = $dllFiles[0]
            Copy-Item -Path $dllFile.FullName -Destination "$targetLibDir\libzstd.dll" -Force
            Write-Host "  ✓ Copié: libzstd.dll" -ForegroundColor Green
            Write-Host "  ℹ Vous devrez peut-être utiliser la version pré-compilée de vcpkg" -ForegroundColor Cyan
        }
    }

    # Find and copy header files
    $headerFiles = Get-ChildItem -Path $extractPath -Filter "*.h" -Recurse | Where-Object { $_.DirectoryName -match "include" -or $_.Directory.Name -eq "zstd" }
    
    if ($headerFiles) {
        foreach ($header in $headerFiles) {
            $destPath = Join-Path $targetIncludeDir $header.Name
            Copy-Item -Path $header.FullName -Destination $destPath -Force
        }
        Write-Host "  ✓ Copié: $($headerFiles.Count) fichiers d'en-tête" -ForegroundColor Green
    }

    # Cleanup
    Remove-Item -Path $tempZip -Force -ErrorAction SilentlyContinue
    Remove-Item -Path $extractPath -Recurse -Force -ErrorAction SilentlyContinue

    Write-Host ""
    Write-Host "=== Installation manuelle terminée ===" -ForegroundColor Green
    Write-Host ""
    Write-Host "Fichiers installés dans:" -ForegroundColor Cyan
    Write-Host "  Bibliothèques: $targetLibDir" -ForegroundColor White
    Write-Host "  En-têtes:      $targetIncludeDir" -ForegroundColor White
    Write-Host ""
    
    # Update vcxproj
    Write-Host "Mise à jour du projet OpenWizz.Core.vcxproj..." -ForegroundColor Yellow
    
    $vcxprojPath = "lib\OpenWizz.Core.vcxproj"
    $vcxprojContent = Get-Content $vcxprojPath -Raw
    
    # Check if already configured
    if ($vcxprojContent -match "external\\zstd") {
        Write-Host "  ✓ Projet déjà configuré" -ForegroundColor Green
    }
    else {
        Write-Host "  ℹ Configuration manuelle requise" -ForegroundColor Cyan
        Write-Host ""
        Write-Host "Ajoutez ces lignes à OpenWizz.Core.vcxproj dans chaque <ItemDefinitionGroup>:" -ForegroundColor Yellow
        Write-Host ""
        Write-Host "<ClCompile>" -ForegroundColor Gray
        Write-Host "  <AdditionalIncludeDirectories>`$(SolutionDir)external\zstd\include;%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>" -ForegroundColor Gray
        Write-Host "</ClCompile>" -ForegroundColor Gray
        Write-Host "<Lib>" -ForegroundColor Gray
        Write-Host "  <AdditionalLibraryDirectories>`$(SolutionDir)external\zstd\lib;%(AdditionalLibraryDirectories)</AdditionalLibraryDirectories>" -ForegroundColor Gray
        Write-Host "</Lib>" -ForegroundColor Gray
        Write-Host ""
    }
    
    Write-Host "IMPORTANT: Vous devez maintenant compiler zstd depuis les sources" -ForegroundColor Red
    Write-Host "ou utiliser vcpkg (recommandé)." -ForegroundColor Yellow
    Write-Host ""
    Write-Host "Pour utiliser vcpkg:" -ForegroundColor Cyan
    Write-Host "  1. Installez vcpkg: https://vcpkg.io/en/getting-started.html" -ForegroundColor White
    Write-Host "  2. Exécutez: .\setup-vcpkg.ps1" -ForegroundColor White
    Write-Host "  3. Redémarrez Visual Studio" -ForegroundColor White
    Write-Host ""

}
catch {
    Write-Host ""
    Write-Host "❌ Erreur: $($_.Exception.Message)" -ForegroundColor Red
    Write-Host ""
    Write-Host "Solution alternative:" -ForegroundColor Yellow
    Write-Host "  1. Téléchargez manuellement: $zstdUrl" -ForegroundColor White
    Write-Host "  2. Extrayez et copiez les fichiers .lib et .h" -ForegroundColor White
    Write-Host "  3. Placez-les dans external\zstd\" -ForegroundColor White
    Write-Host ""
    exit 1
}

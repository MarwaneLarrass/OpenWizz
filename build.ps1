<#
.SYNOPSIS
    Script de compilation complète pour OpenWizz
.DESCRIPTION
    Compile tous les projets (C++, DLL, UI) et crée un package de distribution
#>

param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Release",
    
    [switch]$SkipTests,
    [switch]$CreatePackage
)

$ErrorActionPreference = "Stop"

Write-Host "========================================" -ForegroundColor Cyan
Write-Host " OpenWizz - Build Script" -ForegroundColor Cyan
Write-Host " Configuration: $Configuration" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan

# Vérifier Visual Studio
$vsWhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vsWhere)) {
    Write-Error "Visual Studio non trouvé"
    exit 1
}

$vsPath = & $vsWhere -latest -property installationPath
$msbuild = Join-Path $vsPath "MSBuild\Current\Bin\MSBuild.exe"

# 1. Nettoyer
Write-Host "`n[1/5] Nettoyage..." -ForegroundColor Yellow
& $msbuild OpenWizz.sln /t:Clean /p:Configuration=$Configuration /p:Platform=x64 /v:minimal

# 2. Compiler Console C++
Write-Host "`n[2/5] Compilation Console C++..." -ForegroundColor Yellow
& $msbuild OpenWizz.vcxproj /t:Build /p:Configuration=$Configuration /p:Platform=x64 /v:minimal
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 3. Compiler DLL
Write-Host "`n[3/5] Compilation DLL..." -ForegroundColor Yellow
& $msbuild dll\dll.vcxproj /t:Build /p:Configuration=$Configuration /p:Platform=x64 /v:minimal
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 4. Compiler UI
Write-Host "`n[4/5] Compilation UI .NET..." -ForegroundColor Yellow
dotnet build ui\OpenWizz.UI.csproj -c $Configuration --nologo
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 5. Créer package (optionnel)
if ($CreatePackage) {
    Write-Host "`n[5/5] Création du package..." -ForegroundColor Yellow
    
    $packageDir = ".\dist\OpenWizz-v2.3.0"
    New-Item -ItemType Directory -Force -Path $packageDir | Out-Null
    
    # Copier binaires
    Copy-Item "x64\$Configuration\OpenWizz.exe" $packageDir
    Copy-Item "ui\bin\$Configuration\net10.0-windows10.0.17763.0\*" $packageDir -Recurse
    Copy-Item "LICENSE.txt" $packageDir
    Copy-Item "README.md" $packageDir
    
    # Créer archive
    Compress-Archive -Path $packageDir -DestinationPath ".\dist\OpenWizz-v2.3.0.zip" -Force
    
    Write-Host "`n✅ Package créé : dist\OpenWizz-v2.3.0.zip" -ForegroundColor Green
}

Write-Host "`n✅ Build terminé avec succès !" -ForegroundColor Green
# ============================================================================
# setup-vcpkg.ps1 - Version ultra-compatible
# ============================================================================
$InstallPath = "C:\vcpkg"

Write-Host "--- OpenWizz - Configuration vcpkg ---" -ForegroundColor Cyan

# 1. Installation ou Mise a jour
if (Test-Path "$InstallPath\vcpkg.exe") {
    Write-Host "vcpkg deja present." -ForegroundColor Green
} else {
    Write-Host "Installation de vcpkg..." -ForegroundColor Yellow
    git clone https://github.com/microsoft/vcpkg.git $InstallPath
    Push-Location $InstallPath
    .\bootstrap-vcpkg.bat -disableMetrics
    Pop-Location
}

# 2. Configuration Variables environnement
Write-Host "Reglage de VCPKG_ROOT..."
[System.Environment]::SetEnvironmentVariable('VCPKG_ROOT', $InstallPath, 'User')
$env:VCPKG_ROOT = $InstallPath

# 3. Integration Visual Studio
Write-Host "Integration dans Visual Studio..."
Push-Location $InstallPath
.\vcpkg integrate install
Pop-Location

# 4. Installation de ZSTD
Write-Host "Installation de zstd:x64-windows-static..." -ForegroundColor Yellow
Push-Location $InstallPath
.\vcpkg install zstd:x64-windows-static
Pop-Location

Write-Host "--- TERMINE. REDEMARREZ VISUAL STUDIO ---" -ForegroundColor Green
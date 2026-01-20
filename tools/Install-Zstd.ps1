# ============================================================================
# Install-Zstd.ps1
# Automatic script to install Zstandard (zstd.lib) via vcpkg
#
# Usage: .\tools\Install-Zstd.ps1 [-VcpkgPath <path>] [-NoPrompt]
# ============================================================================

#Requires -Version 5.1

[CmdletBinding()]
param(
    [string]$VcpkgPath = $env:VCPKG_ROOT,
    [switch]$NoPrompt
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# Resolve default vcpkg path
if (-not $VcpkgPath) {
    $VcpkgPath = 'C:\tools\vcpkg'
}

function Write-Step {
    param([int]$Step, [int]$Total, [string]$Message, [switch]$Success)
    $color = if ($Success) { 'Green' } else { 'Cyan' }
    $prefix = if ($Success) { '  ✓' } else { "[$Step/$Total]" }
    Write-Host "$prefix $Message" -ForegroundColor $color
}

function Test-AdminRights {
    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = [Security.Principal.WindowsPrincipal]$identity
    $principal.IsInRole([Security.Principal.WindowsBuiltinRole]::Administrator)
}

Write-Host ""
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "  Automatic zstd Installation" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host ""

# Check admin rights
if (-not (Test-AdminRights)) {
    Write-Warning "This script requires administrator privileges for Visual Studio integration."
    Write-Host "Relaunch with: Start-Process powershell -Verb RunAs -ArgumentList '-File',`"$PSCommandPath`"" -ForegroundColor Yellow
    exit 1
}

$totalSteps = 4

try {
    # Step 1: Install vcpkg if missing
    if (-not (Test-Path $VcpkgPath)) {
        Write-Step 1 $totalSteps "Installing vcpkg..."
        
        $vcpkgDir = Split-Path $VcpkgPath -Parent
        if (-not (Test-Path $vcpkgDir)) {
            New-Item -ItemType Directory -Path $vcpkgDir -Force | Out-Null
        }
        
        git clone --depth 1 https://github.com/Microsoft/vcpkg.git $VcpkgPath
        if ($LASTEXITCODE -ne 0) { throw "Failed to clone vcpkg" }
        
        Write-Step 1 $totalSteps "vcpkg cloned to $VcpkgPath" -Success
    } else {
        Write-Step 1 $totalSteps "vcpkg already installed at $VcpkgPath" -Success
    }

    # Step 2: Bootstrap vcpkg
    $vcpkgExe = Join-Path $VcpkgPath 'vcpkg.exe'
    if (-not (Test-Path $vcpkgExe)) {
        Write-Step 2 $totalSteps "Bootstrapping vcpkg..."
        
        & (Join-Path $VcpkgPath 'bootstrap-vcpkg.bat') -disableMetrics
        if (-not (Test-Path $vcpkgExe)) { throw "vcpkg bootstrap failed" }
        
        Write-Step 2 $totalSteps "vcpkg.exe created" -Success
    } else {
        Write-Step 2 $totalSteps "vcpkg.exe already present" -Success
    }

    # Step 3: Install zstd (skip if using manifest mode)
    $manifestFile = Join-Path $PSScriptRoot '..\lib\vcpkg.json'
    if (Test-Path $manifestFile) {
        Write-Step 3 $totalSteps "vcpkg.json manifest found - zstd will be installed automatically during build" -Success
    } else {
        Write-Step 3 $totalSteps "Installing zstd:x64-windows-static..."
        
        $installedPackages = & $vcpkgExe list 2>&1
        if ($installedPackages -match 'zstd:x64-windows-static') {
            Write-Step 3 $totalSteps "zstd:x64-windows-static already installed" -Success
        } else {
            & $vcpkgExe install zstd:x64-windows-static
            if ($LASTEXITCODE -ne 0) { throw "Failed to install zstd" }
            Write-Step 3 $totalSteps "zstd:x64-windows-static installed" -Success
        }
    }

    # Step 4: Integrate with Visual Studio
    Write-Step 4 $totalSteps "Integrating with Visual Studio..."
    & $vcpkgExe integrate install
    Write-Step 4 $totalSteps "vcpkg integrated with Visual Studio" -Success

    # Summary
    Write-Host ""
    Write-Host "========================================" -ForegroundColor Cyan
    Write-Host "  Installation Complete!" -ForegroundColor Green
    Write-Host "========================================" -ForegroundColor Cyan
    Write-Host ""
    Write-Host "Next steps:" -ForegroundColor Yellow
    Write-Host "  1. Restart Visual Studio" -ForegroundColor White
    Write-Host "  2. Rebuild the solution: Build -> Rebuild Solution" -ForegroundColor White
    Write-Host "  3. Verify OpenWizz.Core.lib is created" -ForegroundColor White
    Write-Host ""
    Write-Host "zstd location:" -ForegroundColor Yellow
    Write-Host "  $VcpkgPath\installed\x64-windows-static\lib\zstd.lib" -ForegroundColor White
    Write-Host ""

} catch {
    Write-Host ""
    Write-Error "Installation failed: $_"
    exit 1
}

if (-not $NoPrompt) {
    Write-Host "Press any key to continue..." -ForegroundColor Gray
    $null = $Host.UI.RawUI.ReadKey('NoEcho,IncludeKeyDown')
}

# OpenWizz Build Setup Script
# This script sets up the build environment using vcpkg for dependency management

param(
    [switch]$Force,
    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"
$SolutionRoot = $PSScriptRoot
$VcpkgRoot = Join-Path $SolutionRoot "vcpkg"
$VcpkgExe = Join-Path $VcpkgRoot "vcpkg.exe"

Write-Host "======================================" -ForegroundColor Cyan
Write-Host "OpenWizz Build Setup (vcpkg)" -ForegroundColor Cyan
Write-Host "======================================" -ForegroundColor Cyan
Write-Host ""

# Step 1: Check/Install vcpkg
if (!(Test-Path $VcpkgExe)) {
    Write-Host "vcpkg not found. Running installation script..." -ForegroundColor Yellow
    $installScript = Join-Path $SolutionRoot "install-vcpkg.ps1"
    
    if (!(Test-Path $installScript)) {
        Write-Host "âœ— Error: install-vcpkg.ps1 not found" -ForegroundColor Red
        Write-Host "  Please ensure install-vcpkg.ps1 exists in the solution root" -ForegroundColor Red
        exit 1
    }
    
    & $installScript
    
    if ($LASTEXITCODE -ne 0) {
        Write-Host "âœ— vcpkg installation failed" -ForegroundColor Red
        exit 1
    }
}
else {
    Write-Host "âœ" vcpkg found" -ForegroundColor Green
    Write-Host "  Location: $VcpkgRoot" -ForegroundColor Gray
}

Write-Host ""

# Step 2: Install dependencies using vcpkg manifest mode
Write-Host "Installing dependencies from vcpkg.json..." -ForegroundColor Yellow

$vcpkgJson = Join-Path $SolutionRoot "vcpkg.json"
if (!(Test-Path $vcpkgJson)) {
    Write-Host "âœ— Error: vcpkg.json not found" -ForegroundColor Red
    exit 1
}

# Install for x64-windows-static triplet
Write-Host "  Installing zstd (x64-windows-static)..." -ForegroundColor Gray
& $VcpkgExe install --triplet x64-windows-static

if ($LASTEXITCODE -ne 0) {
    Write-Host "âœ— Dependency installation failed" -ForegroundColor Red
    exit 1
}

Write-Host "âœ" Dependencies installed successfully" -ForegroundColor Green

# Verify zstd installation
$vcpkgInstalled = Join-Path $SolutionRoot "vcpkg_installed"
$zstdLib = Join-Path $vcpkgInstalled "x64-windows-static\lib\zstd.lib"

if (Test-Path $zstdLib) {
    Write-Host "âœ" zstd library verified" -ForegroundColor Green
    Write-Host "  Location: $zstdLib" -ForegroundColor Gray
}
else {
    Write-Host "⚠ Warning: zstd.lib not found at expected location" -ForegroundColor Yellow
    Write-Host "  Expected: $zstdLib" -ForegroundColor Gray
}

Write-Host ""

# Step 3: Build the solution (optional)
if (!$SkipBuild) {
    Write-Host "Building OpenWizz solution..." -ForegroundColor Yellow
    $sln = Join-Path $SolutionRoot "OpenWizz.sln"
    
    if (!(Test-Path $sln)) {
        Write-Host "⚠ Warning: OpenWizz.sln not found, skipping build" -ForegroundColor Yellow
    }
    else {
        Write-Host "  Configuration: Debug, Platform: x64" -ForegroundColor Gray
        $buildOutput = & msbuild $sln /p:Configuration=Debug /p:Platform=x64 /m /v:minimal /nologo 2>&1
        
        if ($LASTEXITCODE -ne 0) {
            Write-Host "âœ— Build failed!" -ForegroundColor Red
            Write-Host $buildOutput
            exit 1
        }
        
        Write-Host "âœ" Build successful!" -ForegroundColor Green
        
        # Verify DLL
        $dllPath = Join-Path $SolutionRoot "ui\bin\Debug\net10.0-windows10.0.17763.0\win-x64\OpenWizz.dll"
        if (Test-Path $dllPath) {
            $dllInfo = Get-Item $dllPath
            Write-Host ""
            Write-Host "âœ" Native DLL ready:" -ForegroundColor Green
            Write-Host "  Location: $dllPath" -ForegroundColor Gray
            Write-Host "  Size: $([math]::Round($dllInfo.Length/1KB,2)) KB" -ForegroundColor Gray
            Write-Host "  Modified: $($dllInfo.LastWriteTime)" -ForegroundColor Gray
        }
        else {
            Write-Host ""
            Write-Host "⚠ Warning: OpenWizz.dll not found at expected location" -ForegroundColor Yellow
        }
    }
}
else {
    Write-Host "Skipping build (use without -SkipBuild to build)" -ForegroundColor Gray
}

Write-Host ""
Write-Host "======================================" -ForegroundColor Cyan
Write-Host "Setup Complete!" -ForegroundColor Green
Write-Host "======================================" -ForegroundColor Cyan
Write-Host ""
Write-Host "Dependencies are managed by vcpkg using vcpkg.json manifest mode." -ForegroundColor Gray
Write-Host ""
Write-Host "You can now build the solution from Visual Studio or run:" -ForegroundColor Gray
Write-Host "  msbuild OpenWizz.sln /p:Configuration=Debug /p:Platform=x64 /m" -ForegroundColor White
Write-Host ""
Write-Host "vcpkg will automatically handle dependencies during MSBuild." -ForegroundColor Gray
Write-Host ""

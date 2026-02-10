# OpenWizz vcpkg Installation Script
# This script installs vcpkg to the repository root and integrates it with Visual Studio

param(
    [switch]$Force,
    [switch]$NoIntegration
)

$ErrorActionPreference = "Stop"
$SolutionRoot = Resolve-Path (Join-Path $PSScriptRoot "..")
$VcpkgRoot = Join-Path $SolutionRoot "vcpkg"

Write-Host "======================================" -ForegroundColor Cyan
Write-Host "vcpkg Installation Script" -ForegroundColor Cyan
Write-Host "======================================" -ForegroundColor Cyan
Write-Host ""

# Check if vcpkg is already installed
$vcpkgExe = Join-Path $VcpkgRoot "vcpkg.exe"
$vcpkgInstalled = Test-Path $vcpkgExe

if ($vcpkgInstalled -and !$Force) {
    Write-Host "âœ" vcpkg is already installed" -ForegroundColor Green
    Write-Host "  Location: $VcpkgRoot" -ForegroundColor Gray
    Write-Host ""
    Write-Host "Use -Force to reinstall" -ForegroundColor Yellow
    exit 0
}

# Clone vcpkg if not present
if (!(Test-Path $VcpkgRoot)) {
    Write-Host "Cloning vcpkg repository..." -ForegroundColor Yellow
    try {
        git clone https://github.com/microsoft/vcpkg.git $VcpkgRoot
        Write-Host "âœ" Repository cloned successfully" -ForegroundColor Green
    }
    catch {
        Write-Host "âœ— Error cloning vcpkg repository" -ForegroundColor Red
        Write-Host "  $_" -ForegroundColor Red
        exit 1
    }
}
else {
    Write-Host "âœ" vcpkg directory exists" -ForegroundColor Green
    
    if ($Force) {
        Write-Host "Updating vcpkg repository..." -ForegroundColor Yellow
        Push-Location $VcpkgRoot
        try {
            git pull
            Write-Host "âœ" Repository updated" -ForegroundColor Green
        }
        catch {
            Write-Host "âš  Warning: Could not update repository" -ForegroundColor Yellow
            Write-Host "  $_" -ForegroundColor Yellow
        }
        finally {
            Pop-Location
        }
    }
}

Write-Host ""

# Bootstrap vcpkg
Write-Host "Bootstrapping vcpkg..." -ForegroundColor Yellow
$bootstrapScript = Join-Path $VcpkgRoot "bootstrap-vcpkg.bat"

if (!(Test-Path $bootstrapScript)) {
    Write-Host "âœ— Error: bootstrap-vcpkg.bat not found" -ForegroundColor Red
    exit 1
}

try {
    & $bootstrapScript -disableMetrics
    
    if ($LASTEXITCODE -ne 0) {
        Write-Host "âœ— Error: vcpkg bootstrap failed" -ForegroundColor Red
        exit 1
    }
    
    Write-Host "âœ" vcpkg bootstrapped successfully" -ForegroundColor Green
}
catch {
    Write-Host "âœ— Error during bootstrap" -ForegroundColor Red
    Write-Host "  $_" -ForegroundColor Red
    exit 1
}

Write-Host ""

# Verify installation
if (Test-Path $vcpkgExe) {
    Write-Host "âœ" vcpkg.exe created successfully" -ForegroundColor Green
    
    # Get version
    $version = & $vcpkgExe version 2>&1 | Select-Object -First 1
    Write-Host "  Version: $version" -ForegroundColor Gray
}
else {
    Write-Host "âœ— Error: vcpkg.exe was not created" -ForegroundColor Red
    exit 1
}

Write-Host ""

# Integrate with Visual Studio
if (!$NoIntegration) {
    Write-Host "Integrating vcpkg with Visual Studio..." -ForegroundColor Yellow
    
    try {
        & $vcpkgExe integrate install
        
        if ($LASTEXITCODE -eq 0) {
            Write-Host "âœ" Integration successful" -ForegroundColor Green
            Write-Host "  vcpkg is now available to all Visual Studio projects" -ForegroundColor Gray
        }
        else {
            Write-Host "âš  Warning: Integration may have failed" -ForegroundColor Yellow
            Write-Host "  You may need to run 'vcpkg integrate install' manually as Administrator" -ForegroundColor Yellow
        }
    }
    catch {
        Write-Host "âš  Warning: Could not integrate with Visual Studio" -ForegroundColor Yellow
        Write-Host "  $_" -ForegroundColor Yellow
        Write-Host "  Run 'vcpkg integrate install' manually if needed" -ForegroundColor Yellow
    }
}
else {
    Write-Host "Skipping Visual Studio integration (use without -NoIntegration to enable)" -ForegroundColor Gray
}

Write-Host ""

# Update PATH suggestion
Write-Host "======================================" -ForegroundColor Cyan
Write-Host "Installation Complete!" -ForegroundColor Green
Write-Host "======================================" -ForegroundColor Cyan
Write-Host ""
Write-Host "vcpkg location: $VcpkgRoot" -ForegroundColor White
Write-Host ""
Write-Host "Next steps:" -ForegroundColor Yellow
Write-Host "  1. Add vcpkg to your PATH (optional):" -ForegroundColor White
Write-Host "     `$env:PATH += ';$VcpkgRoot'" -ForegroundColor Gray
Write-Host ""
Write-Host "  2. Install dependencies for this project:" -ForegroundColor White
Write-Host "     cd '$SolutionRoot'" -ForegroundColor Gray
Write-Host "     vcpkg install --triplet x64-windows-static" -ForegroundColor Gray
Write-Host ""
Write-Host "  3. Or let MSBuild handle it automatically with vcpkg.json" -ForegroundColor White
Write-Host ""
Write-Host "For more information, see: https://vcpkg.io/" -ForegroundColor Cyan
Write-Host ""

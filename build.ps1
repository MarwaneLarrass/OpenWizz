# ============================================================================
# OpenWizz Build Script (PowerShell)
# Professional build automation for OpenWizz
#
# Copyright (C) 2024-2026 OpenWizz Contributors
# This file is part of OpenWizz.
#
# OpenWizz is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# OpenWizz is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY, without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
# ============================================================================

param(
    [Parameter(Position=0)]
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',
    
    [switch]$Clean,
    [switch]$Run,
    [switch]$Rebuild,
    [switch]$Help
)

# Colors for output
$script:OriginalForegroundColor = $Host.UI.RawUI.ForegroundColor

function Write-ColorOutput {
    param(
        [string]$Message,
        [ConsoleColor]$ForegroundColor = $Host.UI.RawUI.ForegroundColor
    )
    $Host.UI.RawUI.ForegroundColor = $ForegroundColor
    Write-Output $Message
    $Host.UI.RawUI.ForegroundColor = $script:OriginalForegroundColor
}

function Write-Header {
    param([string]$Text)
    Write-Output ""
    Write-ColorOutput "============================================" Cyan
    Write-ColorOutput "  $Text" Cyan
    Write-ColorOutput "============================================" Cyan
    Write-Output ""
}

function Write-Success {
    param([string]$Message)
    Write-ColorOutput "[OK] $Message" Green
}

function Write-Info {
    param([string]$Message)
    Write-ColorOutput "[INFO] $Message" White
}

function Write-Warning {
    param([string]$Message)
    Write-ColorOutput "[WARN] $Message" Yellow
}

function Write-Error-Msg {
    param([string]$Message)
    Write-ColorOutput "[ERROR] $Message" Red
}

# Show help
if ($Help) {
    Write-Header "OpenWizz Build Script Help"
    Write-Output "Usage: .\build.ps1 [Configuration] [Options]"
    Write-Output ""
    Write-Output "Configurations:"
    Write-Output "  Debug              Build debug configuration"
    Write-Output "  Release            Build release configuration (default)"
    Write-Output ""
    Write-Output "Options:"
    Write-Output "  -Clean             Clean before building"
    Write-Output "  -Rebuild           Clean and rebuild"
    Write-Output "  -Run               Run after successful build"
    Write-Output "  -Help              Show this help message"
    Write-Output ""
    Write-Output "Examples:"
    Write-Output "  .\build.ps1                    # Build release"
    Write-Output "  .\build.ps1 Debug              # Build debug"
    Write-Output "  .\build.ps1 Release -Run       # Build and run"
    Write-Output "  .\build.ps1 -Clean -Rebuild    # Full rebuild"
    exit 0
}

Write-Header "OpenWizz Build Script"

# Check for MSBuild
$msbuild = Get-Command msbuild -ErrorAction SilentlyContinue
if (-not $msbuild) {
    Write-Error-Msg "MSBuild not found in PATH"
    Write-Output "Please run this from:"
    Write-Output "  - Visual Studio Developer Command Prompt"
    Write-Output "  - Developer PowerShell for VS"
    Write-Output ""
    Write-Output "Or add MSBuild to your PATH"
    exit 1
}

$msbuildPath = $msbuild.Source
Write-Info "Using MSBuild: $msbuildPath"
Write-Info "Configuration: $Configuration"
Write-Output ""

# Project file
$projectFile = "OpenWizz.vcxproj"
if (-not (Test-Path $projectFile)) {
    Write-Error-Msg "Project file not found: $projectFile"
    Write-Output "Make sure you're in the correct directory"
    exit 1
}

# Build targets
$targets = @()
if ($Clean -or $Rebuild) {
    $targets += "Clean"
}
$targets += "Build"

$targetString = $targets -join ","

# MSBuild arguments
$msbuildArgs = @(
    $projectFile,
    "/t:$targetString",
    "/p:Configuration=$Configuration",
    "/p:Platform=x64",
    "/v:minimal",
    "/nologo",
    "/m"  # Multi-core build
)

# Execute build
try {
    Write-Info "Building OpenWizz..."
    Write-Output ""
    
    $buildResult = & msbuild $msbuildArgs
    
    if ($LASTEXITCODE -eq 0) {
        Write-Output ""
        Write-Success "Build completed successfully!"
        
        $outputPath = "x64\$Configuration\OpenWizz.exe"
        if (Test-Path $outputPath) {
            $fileInfo = Get-Item $outputPath
            Write-Info "Output: $outputPath"
            Write-Info "Size: $($fileInfo.Length / 1KB) KB"
            Write-Info "Modified: $($fileInfo.LastWriteTime)"
        }
    } else {
        Write-Output ""
        Write-Error-Msg "Build failed with exit code $LASTEXITCODE"
        exit $LASTEXITCODE
    }
} catch {
    Write-Output ""
    Write-Error-Msg "Build error: $_"
    exit 1
}

# Run if requested
if ($Run) {
    Write-Output ""
    Write-Header "Running OpenWizz"
    
    # Check admin rights
    $isAdmin = ([Security.Principal.WindowsPrincipal] [Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
    
    if (-not $isAdmin) {
        Write-Warning "Not running as Administrator"
        Write-Output "OpenWizz requires administrator privileges for full functionality"
        Write-Output ""
        $response = Read-Host "Continue anyway? (y/n)"
        if ($response -notmatch '^[Yy]') {
            Write-Info "Cancelled"
            exit 0
        }
    }
    
    $exePath = "x64\$Configuration\OpenWizz.exe"
    if (Test-Path $exePath) {
        Write-Output ""
        & $exePath
    } else {
        Write-Error-Msg "Executable not found: $exePath"
        exit 1
    }
}

Write-Output ""
Write-Header "Done!"

# Usage hints
if (-not $Run) {
    Write-Output "To run OpenWizz:"
    Write-Output "  x64\$Configuration\OpenWizz.exe"
    Write-Output ""
    Write-Output "Or build and run with:"
    Write-Output "  .\build.ps1 -Run"
    Write-Output ""
}

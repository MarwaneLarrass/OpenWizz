# OpenWizz root build entrypoint

$ErrorActionPreference = "Stop"
$script = Join-Path $PSScriptRoot "tools\build-all.ps1"

if (!(Test-Path $script)) {
    Write-Error "tools/build-all.ps1 not found."
    exit 1
}

& $script

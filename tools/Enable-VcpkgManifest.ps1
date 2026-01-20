# ============================================================================
# Enable-VcpkgManifest.ps1
# Script to enable vcpkg manifest mode for the project
# ============================================================================

#Requires -Version 5.1

[CmdletBinding()]
param(
    [string]$ProjectFile = (Join-Path $PSScriptRoot '..\lib\OpenWizz.Core.vcxproj')
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if (-not (Test-Path $ProjectFile)) {
    Write-Error "Project file not found: $ProjectFile"
    exit 1
}

# Lire le fichier
[xml]$xml = Get-Content $ProjectFile

# Créer le namespace manager
$ns = New-Object System.Xml.XmlNamespaceManager($xml.NameTable)
$ns.AddNamespace("ms", "http://schemas.microsoft.com/developer/msbuild/2003")

# Trouver ou créer PropertyGroup pour vcpkg
$propertyGroup = $xml.SelectSingleNode("//ms:PropertyGroup[ms:VcpkgEnabled]", $ns)

if (-not $propertyGroup) {
    # Créer un nouveau PropertyGroup
    $propertyGroup = $xml.CreateElement("PropertyGroup", $xml.DocumentElement.NamespaceURI)
    
    # Trouver où l'insérer (après le premier PropertyGroup)
    $firstPropGroup = $xml.SelectSingleNode("//ms:PropertyGroup", $ns)
    $firstPropGroup.ParentNode.InsertAfter($propertyGroup, $firstPropGroup)
}

# Ajouter les propriétés vcpkg
$props = @{
    "VcpkgEnabled" = "true"
    "VcpkgEnableManifest" = "true"
    "VcpkgManifestRoot" = "`$(ProjectDir)"
    "VcpkgTriplet" = "x64-windows-static"
}

foreach ($prop in $props.GetEnumerator()) {
    $existingNode = $propertyGroup.SelectSingleNode("ms:$($prop.Key)", $ns)
    if ($existingNode) {
        $existingNode.InnerText = $prop.Value
    } else {
        $newNode = $xml.CreateElement($prop.Key, $xml.DocumentElement.NamespaceURI)
        $newNode.InnerText = $prop.Value
        $propertyGroup.AppendChild($newNode) | Out-Null
    }
}

# Retirer l'import manuel de vcpkg.targets (any path)
$imports = $xml.SelectNodes("//ms:Import[contains(@Project, 'vcpkg.targets')]", $ns)
foreach ($import in $imports) {
    $import.ParentNode.RemoveChild($import) | Out-Null
}

# Sauvegarder
$xml.Save($ProjectFile)

Write-Host "[OK] vcpkg manifest mode enabled in $ProjectFile" -ForegroundColor Green
Write-Host ""
Write-Host "Properties added:" -ForegroundColor Yellow
Write-Host "  VcpkgEnabled = true" -ForegroundColor White
Write-Host "  VcpkgEnableManifest = true" -ForegroundColor White
Write-Host "  VcpkgManifestRoot = `$(ProjectDir)" -ForegroundColor White
Write-Host "  VcpkgTriplet = x64-windows-static" -ForegroundColor White
Write-Host ""
Write-Host "Duplicate vcpkg.targets imports removed" -ForegroundColor Green

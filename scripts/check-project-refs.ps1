param([string]$Root = (Split-Path $PSScriptRoot -Parent))
$vcxprojs = @(
    'src\native\lib\OpenWizz.Core.vcxproj',
    'src\native\app\main.vcxproj',
    'src\native\dll\dll.vcxproj',
    'tests\native\TestRunner.vcxproj'
)
$missing = @()
$ok      = 0
foreach ($proj in $vcxprojs) {
    $projDir = Split-Path (Join-Path $Root $proj) -Parent
    $xml = [xml](Get-Content (Join-Path $Root $proj))
    $nodes = @($xml.GetElementsByTagName('ClCompile')) +
             @($xml.GetElementsByTagName('ClInclude')) +
             @($xml.GetElementsByTagName('ProjectReference'))
    foreach ($node in $nodes) {
        $inc = $node.GetAttribute('Include')
        if ($inc -and $inc -match '\.(cpp|hpp|h|vcxproj)$') {
            $full = [System.IO.Path]::GetFullPath((Join-Path $projDir $inc))
            if (Test-Path $full) { $ok++ }
            else { $missing += "$proj -> $inc" }
        }
    }
}
Write-Host "Checked: $($ok + $missing.Count) refs | OK: $ok | Missing: $($missing.Count)"
if ($missing.Count -gt 0) {
    $missing | ForEach-Object { Write-Host "  [MISSING] $_" -ForegroundColor Red }
} else {
    Write-Host "All project references resolve correctly." -ForegroundColor Green
}

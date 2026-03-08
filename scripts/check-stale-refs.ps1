param([string]$Root = (Split-Path $PSScriptRoot -Parent))

$stalePatterns = @('"lib\', 'main\tests\', 'main\header', 'header/')
$self = $MyInvocation.MyCommand.Path
$files = Get-ChildItem $Root -Recurse -Include "*.vcxproj","*.csproj","*.sln","*.yml","*.filters" -File |
    Where-Object { $_.FullName -notmatch '\\(\.vs|vcpkg|vcpkg_installed|obj|bin|x64)\\' -and
                   $_.FullName -ne $self }

$found = @()
foreach ($file in $files) {
    foreach ($pat in $stalePatterns) {
        $hits = Select-String -Path $file.FullName -Pattern ([regex]::Escape($pat)) -ErrorAction SilentlyContinue
        if ($hits) {
            foreach ($h in $hits) {
                $found += [PSCustomObject]@{ File = $file.Name; Line = $h.LineNumber; Text = $h.Line.Trim() }
            }
        }
    }
}

if ($found.Count -eq 0) {
    Write-Host "No stale old-path references found." -ForegroundColor Green
} else {
    Write-Host "$($found.Count) stale reference(s) found:" -ForegroundColor Red
    $found | ForEach-Object { Write-Host "  $($_.File):$($_.Line): $($_.Text)" -ForegroundColor Yellow }
}

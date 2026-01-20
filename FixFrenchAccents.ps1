# Fix French Accents - ASCII safe version
Write-Host "Fixing French accents in .resx files..." -ForegroundColor Cyan

$files = Get-ChildItem -Path "ui\Resources" -Filter "*.fr.resx" -Recurse
$total = 0
$modified = 0

foreach ($f in $files) {
    Write-Host "Processing: $($f.Name)" -ForegroundColor Yellow
    $content = [IO.File]::ReadAllText($f.FullName, [Text.Encoding]::UTF8)
    $original = $content
    
    # Replace bad encodings with good ones
    $content = $content -replace 'Ã©','é' -replace 'Ã¨','è' -replace 'Ãª','ê' -replace 'Ã ','à' -replace 'Ã´','ô' -replace 'Ã»','û' -replace 'Ã§','ç' -replace 'Ã¯','ï' -replace 'Ã®','î' -replace 'Ã«','ë' -replace 'Ã‰','É' -replace 'Ãˆ','È' -replace 'ÃŠ','Ê' -replace 'Ã€','À' -replace 'Ã‡','Ç'
    
    if ($content -ne $original) {
        [IO.File]::Copy($f.FullName, ($f.FullName + ".bak"), $true)
        [IO.File]::WriteAllText($f.FullName, $content, [Text.UTF8Encoding]::new($true))
        Write-Host "  Fixed and saved" -ForegroundColor Green
        $modified++
    } else {
        Write-Host "  No changes needed" -ForegroundColor Gray
    }
    $total++
}

Write-Host "`nDone! $modified of $total files modified" -ForegroundColor Green

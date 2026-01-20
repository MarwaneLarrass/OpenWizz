@echo off
chcp 65001 >nul
echo Fixing French accents...

powershell -Command "$files = Get-ChildItem -Path 'ui\Resources' -Filter '*.fr.resx' -Recurse; foreach ($f in $files) { $c = [IO.File]::ReadAllText($f.FullName, [Text.Encoding]::UTF8); $o = $c; $c = $c.Replace([char]195 + [char]169, [char]233); $c = $c.Replace([char]195 + [char]168, [char]232); $c = $c.Replace([char]195 + [char]170, [char]234); $c = $c.Replace([char]195 + [char]160, [char]224); $c = $c.Replace([char]195 + [char]180, [char]244); $c = $c.Replace([char]195 + [char]187, [char]251); $c = $c.Replace([char]195 + [char]167, [char]231); $c = $c.Replace([char]195 + [char]175, [char]239); $c = $c.Replace([char]195 + [char]174, [char]238); $c = $c.Replace([char]195 + [char]171, [char]235); $c = $c.Replace([char]195 + [char]137, [char]201); $c = $c.Replace([char]195 + [char]136, [char]200); $c = $c.Replace([char]195 + [char]138, [char]202); $c = $c.Replace([char]195 + [char]128, [char]192); $c = $c.Replace([char]195 + [char]135, [char]199); if ($c -ne $o) { [IO.File]::WriteAllText($f.FullName, $c, [Text.UTF8Encoding]::new($true)); Write-Host 'Fixed:' $f.Name -ForegroundColor Green } }"

echo Done!
pause

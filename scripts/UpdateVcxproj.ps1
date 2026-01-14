$vcxprojPath = "$PSScriptRoot\..\lib\OpenWizz.Core.vcxproj"
$content = Get-Content $vcxprojPath -Raw

# Add missing source files
$oldText = '    <ClCompile Include="..\main\interop\CoreApiInterop.cpp" />
  </ItemGroup>'

$newText = '    <ClCompile Include="..\main\interop\CoreApiInterop.cpp" />
    <!-- Crypto -->
    <ClCompile Include="..\main\crypto\CryptoEngine.cpp" />
    <!-- Integrity -->
    <ClCompile Include="..\main\integrity\IntegrityVerifier.cpp" />
    <!-- Privacy -->
    <ClCompile Include="..\main\privacy\SanitizationFilter.cpp" />
  </ItemGroup>'

$content = $content.Replace($oldText, $newText)

[System.IO.File]::WriteAllText($vcxprojPath, $content, [System.Text.UTF8Encoding]::new($false))
Write-Host "Updated OpenWizz.Core.vcxproj with missing source files"

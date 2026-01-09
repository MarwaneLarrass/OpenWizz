# Script to add migration files to dll.vcxproj
$vcxprojPath = "$PSScriptRoot\dll.vcxproj"
$content = Get-Content $vcxprojPath -Raw

# Check if files already added
if ($content -match "SidTranslation\.cpp") {
    Write-Host "Migration files already in project"
    exit 0
}

# Find the insertion point - after WifiExporter.cpp entry
$insertPattern = '</ClCompile>\s*<ClCompile Include="\.\.\\main\\io\\Compression\.cpp">'

$newEntries = @'
</ClCompile>
    <ClCompile Include="..\main\system\SidTranslation.cpp">
      <PrecompiledHeader Condition="'$(Configuration)|$(Platform)'=='Debug|x64'">NotUsing</PrecompiledHeader>
      <PrecompiledHeader Condition="'$(Configuration)|$(Platform)'=='Release|x64'">NotUsing</PrecompiledHeader>
    </ClCompile>
    <ClCompile Include="..\main\system\RegistryRemapping.cpp">
      <PrecompiledHeader Condition="'$(Configuration)|$(Platform)'=='Debug|x64'">NotUsing</PrecompiledHeader>
      <PrecompiledHeader Condition="'$(Configuration)|$(Platform)'=='Release|x64'">NotUsing</PrecompiledHeader>
    </ClCompile>
    <ClCompile Include="..\main\system\ShellFolderRedirection.cpp">
      <PrecompiledHeader Condition="'$(Configuration)|$(Platform)'=='Debug|x64'">NotUsing</PrecompiledHeader>
      <PrecompiledHeader Condition="'$(Configuration)|$(Platform)'=='Release|x64'">NotUsing</PrecompiledHeader>
    </ClCompile>
    <ClCompile Include="..\main\io\Compression.cpp">
'@

$content = $content -replace $insertPattern, $newEntries
$content | Set-Content $vcxprojPath -NoNewline -Encoding UTF8

Write-Host "Added migration files to dll.vcxproj"

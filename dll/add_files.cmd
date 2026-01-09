@echo off
:: Script to add migration files to dll.vcxproj manually
:: Run this from the dll folder

echo Adding migration source files to dll.vcxproj...

powershell -Command "$f = Get-Content 'dll.vcxproj' -Raw; if ($f -notmatch 'SidTranslation') { $f = $f -replace '(<ClCompile Include=\"MigrationExports.cpp\" />)', ('$1' + \"`n    <ClCompile Include=\"\"..\main\system\SidTranslation.cpp\"\"><PrecompiledHeader Condition=\"\"'$(Configuration)|$(Platform)'=='Debug|x64'\"\">NotUsing</PrecompiledHeader><PrecompiledHeader Condition=\"\"'$(Configuration)|$(Platform)'=='Release|x64'\"\">NotUsing</PrecompiledHeader></ClCompile>`n    <ClCompile Include=\"\"..\main\system\RegistryRemapping.cpp\"\"><PrecompiledHeader Condition=\"\"'$(Configuration)|$(Platform)'=='Debug|x64'\"\">NotUsing</PrecompiledHeader><PrecompiledHeader Condition=\"\"'$(Configuration)|$(Platform)'=='Release|x64'\"\">NotUsing</PrecompiledHeader></ClCompile>`n    <ClCompile Include=\"\"..\main\system\ShellFolderRedirection.cpp\"\"><PrecompiledHeader Condition=\"\"'$(Configuration)|$(Platform)'=='Debug|x64'\"\">NotUsing</PrecompiledHeader><PrecompiledHeader Condition=\"\"'$(Configuration)|$(Platform)'=='Release|x64'\"\">NotUsing</PrecompiledHeader></ClCompile>\"); Set-Content 'dll.vcxproj' $f } else { Write-Host 'Already added' }"

echo Done.

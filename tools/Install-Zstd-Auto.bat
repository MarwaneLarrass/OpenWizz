@echo off
:: ============================================================================
:: Install-Zstd-Auto.bat
:: Script batch pour installer automatiquement zstd via vcpkg
:: Lance PowerShell avec élévation automatique
:: ============================================================================

echo.
echo ========================================
echo   Installation automatique de zstd
echo ========================================
echo.

:: Vérifier les droits admin
net session >nul 2>&1
if %errorLevel% neq 0 (
    echo [!] Droits administrateur requis
    echo [*] Relancement en mode administrateur...
    echo.
    
    :: Relancer en admin
    powershell -Command "Start-Process '%~f0' -Verb RunAs"
    exit /b
)

echo [+] Droits administrateur OK
echo.

:: Définir les chemins
set VCPKG_ROOT=C:\tools\vcpkg
set SCRIPT_DIR=%~dp0

:: Étape 1 : Installer vcpkg si nécessaire
if not exist "%VCPKG_ROOT%" (
    echo [1/5] Installation de vcpkg...
    
    if not exist "C:\tools" mkdir "C:\tools"
    
    cd /d "C:\tools"
    git clone https://github.com/Microsoft/vcpkg.git
    
    if not exist "%VCPKG_ROOT%" (
        echo [ERREUR] Échec du clone de vcpkg
        pause
        exit /b 1
    )
    
    echo [OK] vcpkg cloné avec succès
) else (
    echo [1/5] vcpkg déjà présent
)
echo.

:: Étape 2 : Bootstrap vcpkg
if not exist "%VCPKG_ROOT%\vcpkg.exe" (
    echo [2/5] Bootstrap de vcpkg...
    
    cd /d "%VCPKG_ROOT%"
    call bootstrap-vcpkg.bat
    
    if not exist "%VCPKG_ROOT%\vcpkg.exe" (
        echo [ERREUR] Échec du bootstrap
        pause
        exit /b 1
    )
    
    echo [OK] vcpkg.exe créé
) else (
    echo [2/5] vcpkg.exe déjà présent
)
echo.

:: Étape 3 : Installer zstd
echo [3/5] Installation de zstd:x64-windows-static...

cd /d "%VCPKG_ROOT%"

:: Vérifier si déjà installé
vcpkg list | findstr /C:"zstd:x64-windows-static" >nul
if %errorLevel% equ 0 (
    echo [OK] zstd déjà installé
) else (
    echo [*] Installation en cours (peut prendre 5-10 minutes)...
    vcpkg install zstd:x64-windows-static
    
    vcpkg list | findstr /C:"zstd:x64-windows-static" >nul
    if %errorLevel% neq 0 (
        echo [ERREUR] Échec de l'installation de zstd
        pause
        exit /b 1
    )
    
    echo [OK] zstd installé avec succès
)
echo.

:: Étape 4 : Intégrer avec Visual Studio
echo [4/5] Intégration avec Visual Studio...

vcpkg integrate install

echo [OK] vcpkg intégré avec Visual Studio
echo.

:: Étape 5 : Ajouter vcpkg.targets au projet
echo [5/5] Configuration du projet OpenWizz.Core...

set PROJECT_FILE=%SCRIPT_DIR%..\lib\OpenWizz.Core.vcxproj

if exist "%PROJECT_FILE%" (
    findstr /C:"vcpkg.targets" "%PROJECT_FILE%" >nul
    if %errorLevel% neq 0 (
        echo [*] Ajout de vcpkg.targets au projet...
        
        :: Utiliser PowerShell pour la modification XML
        powershell -Command "$file='%PROJECT_FILE%'; $content=Get-Content $file -Raw; if ($content -notlike '*vcpkg.targets*') { $content=$content -replace '</Project>','  <Import Project=\"%VCPKG_ROOT:\=\\%\\scripts\\buildsystems\\msbuild\\vcpkg.targets\" />`r`n</Project>'; Set-Content $file $content; Write-Host '[OK] vcpkg.targets ajouté' } else { Write-Host '[OK] vcpkg.targets déjà présent' }"
    ) else (
        echo [OK] vcpkg.targets déjà présent
    )
) else (
    echo [!] Projet OpenWizz.Core.vcxproj introuvable
)
echo.

:: Récapitulatif
echo ========================================
echo   Installation terminée !
echo ========================================
echo.
echo Prochaines étapes :
echo   1. Redémarrer Visual Studio
echo   2. Build ^> Rebuild Solution
echo   3. Vérifier que OpenWizz.Core.lib est créé
echo.
echo Localisation de zstd :
echo   %VCPKG_ROOT%\installed\x64-windows-static\lib\zstd.lib
echo.

pause

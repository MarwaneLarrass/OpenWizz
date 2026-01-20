@echo off
REM ============================================================================
REM setup-vcpkg.bat
REM Script pour installer et configurer vcpkg automatiquement (Windows)
REM
REM Usage: setup-vcpkg.bat
REM
REM Copyright (C) 2024-2026 OpenWizz Contributors
REM This file is part of OpenWizz.
REM ============================================================================

setlocal enabledelayedexpansion

set "INSTALL_PATH=C:\vcpkg"

echo.
echo === OpenWizz - Configuration vcpkg ===
echo.

REM Check for Administrator privileges (recommended but not required)
net session >nul 2>&1
if %errorLevel% == 0 (
    echo [92m[OK][0m Execution avec privileges administrateur
) else (
    echo [93m[AVERTISSEMENT][0m Non execute en tant qu'administrateur
    echo Certaines operations pourraient echouer
    echo.
    set /p "CONTINUE=Voulez-vous continuer quand meme? (y/n): "
    if /i not "!CONTINUE!"=="y" exit /b 1
)

REM Check if git is installed
where git >nul 2>nul
if errorlevel 1 (
    echo [91m[ERREUR][0m Git n'est pas installe.
    echo.
    echo Telechargez et installez Git depuis:
    echo   https://git-scm.com/download/win
    echo.
    echo Apres installation, redemarrez ce script.
    pause
    exit /b 1
)

echo [92m[OK][0m Git est installe
echo.

REM Check if vcpkg is already installed
if exist "%INSTALL_PATH%\vcpkg.exe" (
    echo [92m[OK][0m vcpkg deja installe a: %INSTALL_PATH%
    set /p "UPDATE=Voulez-vous le mettre a jour? (y/n): "
    if /i "!UPDATE!"=="y" (
        echo Mise a jour de vcpkg...
        cd /d "%INSTALL_PATH%"
        git pull
        if errorlevel 1 (
            echo [93m[AVERTISSEMENT][0m Echec de git pull, continuation...
        )
        call bootstrap-vcpkg.bat -disableMetrics
        if errorlevel 1 (
            echo [91m[ERREUR][0m Echec du bootstrap
            exit /b 1
        )
    )
) else (
    echo Installation de vcpkg a: %INSTALL_PATH%
    echo.
    
    REM Clone vcpkg
    echo Clonage du depot vcpkg (peut prendre quelques minutes)...
    if exist "%INSTALL_PATH%" (
        echo Nettoyage du dossier existant...
        rmdir /s /q "%INSTALL_PATH%"
    )
    
    git clone https://github.com/microsoft/vcpkg.git "%INSTALL_PATH%"
    if errorlevel 1 (
        echo [91m[ERREUR][0m Echec du clonage de vcpkg
        echo.
        echo Solutions possibles:
        echo   1. Verifiez votre connexion internet
        echo   2. Verifiez que vous avez les droits d'ecriture sur C:\
        echo   3. Essayez un autre emplacement en modifiant INSTALL_PATH
        pause
        exit /b 1
    )
    
    REM Bootstrap vcpkg
    echo.
    echo Compilation de vcpkg (peut prendre 2-5 minutes)...
    cd /d "%INSTALL_PATH%"
    call bootstrap-vcpkg.bat -disableMetrics
    if errorlevel 1 (
        echo [91m[ERREUR][0m Echec de la compilation de vcpkg
        pause
        exit /b 1
    )
    
    echo [92m[OK][0m vcpkg installe avec succes!
)

REM Set VCPKG_ROOT environment variable
echo.
echo Configuration de la variable VCPKG_ROOT...
setx VCPKG_ROOT "%INSTALL_PATH%" >nul 2>&1
if errorlevel 1 (
    echo [93m[AVERTISSEMENT][0m Impossible de definir VCPKG_ROOT de facon permanente
    echo Vous devrez le definir manuellement ou reexecuter en tant qu'admin
) else (
    echo [92m[OK][0m VCPKG_ROOT defini de facon permanente
)
set "VCPKG_ROOT=%INSTALL_PATH%"
echo [92m[OK][0m VCPKG_ROOT = %INSTALL_PATH% (session actuelle)

REM Optional: Global integration
echo.
set /p "INTEGRATE=Voulez-vous integrer vcpkg globalement pour tous projets VS? (y/n): "
if /i "!INTEGRATE!"=="y" (
    echo Integration globale de vcpkg...
    cd /d "%INSTALL_PATH%"
    vcpkg integrate install
    if errorlevel 1 (
        echo [93m[AVERTISSEMENT][0m Integration globale a echoue
        echo Le mode manifest fonctionnera quand meme
    ) else (
        echo [92m[OK][0m Integration globale activee
    )
) else (
    echo [94m[INFO][0m Integration globale ignoree (le projet utilisera le mode manifest)
)

REM Install zstd
echo.
echo Installation de zstd pour OpenWizz...
echo Ceci peut prendre 5-10 minutes...
echo Triplet: x64-windows-static
echo.
cd /d "%INSTALL_PATH%"
vcpkg install zstd:x64-windows-static

if errorlevel 1 (
    echo [93m[AVERTISSEMENT][0m Installation manuelle de zstd a echoue
    echo.
    echo Ce n'est pas grave! vcpkg l'installera automatiquement
    echo lors de la premiere compilation du projet dans Visual Studio.
) else (
    echo [92m[OK][0m zstd installe avec succes
)

REM Verify installation
echo.
echo Verification de l'installation...
cd /d "%INSTALL_PATH%"
vcpkg list | findstr /i "zstd" >nul
if errorlevel 1 (
    echo [94m[INFO][0m zstd sera installe lors de la compilation
) else (
    echo [92m[OK][0m zstd detecte dans vcpkg
)

REM Summary
echo.
echo ========================================================================
echo === Configuration terminee ===
echo ========================================================================
echo.
echo [92mProchaines etapes IMPORTANTES:[0m
echo.
echo   1. [93mFERMEZ COMPLETEMENT Visual Studio[0m
echo      - Fichier ^> Quitter
echo      - Verifiez dans Gestionnaire des taches qu'aucun devenv.exe n'est actif
echo.
echo   2. [93mRedemarrez Visual Studio[0m
echo      - Ouvrez OpenWizz.sln
echo.
echo   3. [93mBuild ^> Rebuild Solution[0m (Ctrl+Shift+B)
echo.
echo Les dependances vcpkg (zstd) seront automatiquement installees
echo lors de la premiere compilation si ce n'est pas deja fait.
echo.
echo [94mSi vous rencontrez encore des erreurs:[0m
echo   - Consultez URGENT_FIX.md pour des solutions detaillees
echo   - Consultez BUILD_FIX_GUIDE.md pour le guide complet
echo.
echo VCPKG_ROOT = %INSTALL_PATH%
echo.
echo ========================================================================
echo.

pause


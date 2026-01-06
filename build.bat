@echo off
REM ============================================================================
REM OpenWizz Build Script
REM Quick build and run script for development
REM ============================================================================

setlocal enabledelayedexpansion

echo.
echo ====================================
echo   OpenWizz Build Script
echo ====================================
echo.

REM Check for Visual Studio
where msbuild >nul 2>&1
if %errorlevel% neq 0 (
    echo [ERROR] MSBuild not found in PATH
    echo Please run this from a Visual Studio Developer Command Prompt
    echo or Developer PowerShell
    pause
    exit /b 1
)

REM Parse command line arguments
set BUILD_CONFIG=Release
set RUN_AFTER=0
set CLEAN_FIRST=0

:parse_args
if "%~1"=="" goto end_parse_args
if /i "%~1"=="debug" set BUILD_CONFIG=Debug
if /i "%~1"=="release" set BUILD_CONFIG=Release
if /i "%~1"=="run" set RUN_AFTER=1
if /i "%~1"=="clean" set CLEAN_FIRST=1
shift
goto parse_args
:end_parse_args

echo Configuration: %BUILD_CONFIG%
echo.

REM Clean if requested
if %CLEAN_FIRST%==1 (
    echo [1/3] Cleaning previous build...
    msbuild OpenWizz.vcxproj /t:Clean /p:Configuration=%BUILD_CONFIG% /p:Platform=x64 /v:minimal
    if %errorlevel% neq 0 (
        echo [ERROR] Clean failed
        pause
        exit /b 1
    )
    echo.
)

REM Build
echo [2/3] Building OpenWizz...
msbuild OpenWizz.vcxproj /t:Build /p:Configuration=%BUILD_CONFIG% /p:Platform=x64 /v:minimal /nologo
if %errorlevel% neq 0 (
    echo.
    echo [ERROR] Build failed!
    pause
    exit /b 1
)

echo.
echo [3/3] Build successful!
echo Output: x64\%BUILD_CONFIG%\OpenWizz.exe

REM Run if requested
if %RUN_AFTER%==1 (
    echo.
    echo ====================================
    echo   Running OpenWizz...
    echo ====================================
    echo.
    
    REM Check if running as admin
    net session >nul 2>&1
    if %errorlevel% neq 0 (
        echo [WARNING] Not running as Administrator
        echo OpenWizz requires administrator privileges
        echo.
        echo Press any key to run anyway, or Ctrl+C to cancel
        pause >nul
    )
    
    cd x64\%BUILD_CONFIG%
    OpenWizz.exe
    cd ..\..
)

echo.
echo ====================================
echo   Done!
echo ====================================
echo.

REM Usage instructions
if %RUN_AFTER%==0 (
    echo To run OpenWizz:
    echo   x64\%BUILD_CONFIG%\OpenWizz.exe
    echo.
    echo Or build and run with:
    echo   build.bat run
    echo.
)

pause

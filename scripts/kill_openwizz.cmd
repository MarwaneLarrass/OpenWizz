@echo off
REM ============================================================================
REM kill_openwizz.cmd - Kill OpenWizz processes before building
REM Run this script before building if you get "file locked" errors
REM ============================================================================

echo === OpenWizz Process Killer ===
echo.

REM Try to find and kill OpenWizz.UI.exe
taskkill /F /IM "OpenWizz.UI.exe" 2>nul
if %ERRORLEVEL% EQU 0 (
    echo [OK] Killed OpenWizz.UI.exe
) else (
    echo [--] OpenWizz.UI.exe not running
)

REM Try to find and kill OpenWizz.exe  
taskkill /F /IM "OpenWizz.exe" 2>nul
if %ERRORLEVEL% EQU 0 (
    echo [OK] Killed OpenWizz.exe
) else (
    echo [--] OpenWizz.exe not running
)

echo.
echo Done. You can now rebuild the project.

REM Wait a moment for file handles to be released
timeout /t 2 /nobreak >nul

exit /b 0

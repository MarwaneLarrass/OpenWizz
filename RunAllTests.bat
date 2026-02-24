@echo off
setlocal enabledelayedexpansion

REM ============================================================================
REM Unified Test Runner for OpenWizz (Batch wrapper)
REM Calls the PowerShell script with execution policy bypass
REM ============================================================================

echo.
echo ============================================================
echo   OpenWizz Test Suite Launcher
echo ============================================================
echo.

REM Check if PowerShell is available
where powershell >nul 2>nul
if %errorlevel% neq 0 (
    echo ERROR: PowerShell not found in PATH
    exit /b 1
)

REM Run the PowerShell script
powershell -ExecutionPolicy Bypass -File "%~dp0RunAllTests.ps1" %*

REM Propagate exit code
exit /b %errorlevel%

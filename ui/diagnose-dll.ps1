# Native DLL Diagnostic Tool
# Checks if OpenWizz.dll and its dependencies are properly loaded

$ErrorActionPreference = "Stop"

Write-Host "=== OpenWizz Native DLL Diagnostic ===" -ForegroundColor Cyan
Write-Host ""

# Find the output directory
$projectDir = $PSScriptRoot
$config = "Debug"
$platform = "x64"
$targetFramework = "net10.0-windows10.0.17763.0"
$rid = "win-x64"

$outputDir = Join-Path $projectDir "bin\$platform\$config\$targetFramework\$rid"
$dllPath = Join-Path $outputDir "OpenWizz.dll"

Write-Host "Looking for DLL at: $dllPath" -ForegroundColor Yellow

if (-not (Test-Path $dllPath)) {
    Write-Host "[ERROR] OpenWizz.dll not found!" -ForegroundColor Red
    Write-Host "Build the solution first." -ForegroundColor Red
    exit 1
}

Write-Host "[OK] DLL found" -ForegroundColor Green
Write-Host ""

# Check file properties
$dll = Get-Item $dllPath
Write-Host "File Information:" -ForegroundColor Cyan
Write-Host "  Size: $($dll.Length) bytes"
Write-Host "  Modified: $($dll.LastWriteTime)"
Write-Host ""

# Try to load the DLL using .NET
Write-Host "Attempting to load DLL..." -ForegroundColor Yellow
try {
    # Method 1: Try LoadLibrary via P/Invoke
    Add-Type @"
using System;
using System.Runtime.InteropServices;

public class NativeLoader {
    [DllImport("kernel32.dll", CharSet = CharSet.Auto, SetLastError = true)]
    public static extern IntPtr LoadLibrary(string lpFileName);
    
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern bool FreeLibrary(IntPtr hModule);
    
    [DllImport("kernel32.dll")]
    public static extern uint GetLastError();
}
"@
    
    $handle = [NativeLoader]::LoadLibrary($dllPath)
    
    if ($handle -eq [IntPtr]::Zero) {
        $errorCode = [NativeLoader]::GetLastError()
        Write-Host "[ERROR] Failed to load DLL!" -ForegroundColor Red
        Write-Host "Error code: 0x$($errorCode.ToString('X8'))" -ForegroundColor Red
        
        # Decode common error codes
        switch ($errorCode) {
            126 { Write-Host "ERROR_MOD_NOT_FOUND: The specified module could not be found (missing dependency)" -ForegroundColor Red }
            127 { Write-Host "ERROR_PROC_NOT_FOUND: The specified procedure could not be found" -ForegroundColor Red }
            193 { Write-Host "ERROR_BAD_EXE_FORMAT: Not a valid Win32 application (32/64-bit mismatch)" -ForegroundColor Red }
            1114 { Write-Host "ERROR_DLL_INIT_FAILED: DLL initialization failed" -ForegroundColor Red }
            default { Write-Host "Unknown error code" -ForegroundColor Red }
        }
        
        Write-Host ""
        Write-Host "Possible causes:" -ForegroundColor Yellow
        Write-Host "  1. Missing Visual C++ Runtime (vcruntime140.dll, msvcp140.dll)" -ForegroundColor Yellow
        Write-Host "  2. Missing OpenWizz.Core.lib dependency" -ForegroundColor Yellow
        Write-Host "  3. Missing system DLL (e.g., zstd.dll if using external libs)" -ForegroundColor Yellow
        Write-Host "  4. Architecture mismatch (trying to load 32-bit DLL in 64-bit process)" -ForegroundColor Yellow
        Write-Host ""
        Write-Host "To fix:" -ForegroundColor Cyan
        Write-Host "  1. Rebuild the solution to ensure all C++ projects are built" -ForegroundColor Cyan
        Write-Host "  2. Check that dll.vcxproj successfully produced OpenWizz.dll" -ForegroundColor Cyan
        Write-Host "  3. Verify C++ runtime is statically linked (RuntimeLibrary=MultiThreadedDebug)" -ForegroundColor Cyan
        Write-Host "  4. Check build output window for any linker warnings" -ForegroundColor Cyan
        
        exit 1
    } else {
        Write-Host "[SUCCESS] DLL loaded successfully!" -ForegroundColor Green
        Write-Host "Handle: 0x$($handle.ToString('X'))" -ForegroundColor Gray
        
        # Try to load a function to verify exports
        Write-Host ""
        Write-Host "Verifying exports..." -ForegroundColor Yellow
        
        Add-Type @"
using System;
using System.Runtime.InteropServices;

public class TestImport {
    [DllImport("OpenWizz.dll", CallingConvention = CallingConvention.StdCall)]
    public static extern int GetOpenWizzInstanceCount();
}
"@
        
        try {
            $count = [TestImport]::GetOpenWizzInstanceCount()
            Write-Host "[OK] Exports verified (GetOpenWizzInstanceCount returned: $count)" -ForegroundColor Green
        } catch {
            Write-Host "[WARNING] Could not verify exports: $($_.Exception.Message)" -ForegroundColor Yellow
            Write-Host "This might be OK if the function is not exported yet" -ForegroundColor Yellow
        }
        
        # Clean up
        [NativeLoader]::FreeLibrary($handle) | Out-Null
        
        Write-Host ""
        Write-Host "=== Diagnostic Result: DLL is OK ===" -ForegroundColor Green
        Write-Host "The DLL can be loaded. If you're still getting errors:" -ForegroundColor Cyan
        Write-Host "  1. Make sure the DLL is in the same directory as OpenWizz.UI.exe" -ForegroundColor Cyan
        Write-Host "  2. Check that the Build is copying the DLL correctly" -ForegroundColor Cyan
        Write-Host "  3. Clean and rebuild the solution" -ForegroundColor Cyan
    }
}
catch {
    Write-Host "[ERROR] Exception during DLL test:" -ForegroundColor Red
    Write-Host $_.Exception.Message -ForegroundColor Red
    Write-Host $_.Exception.StackTrace -ForegroundColor Gray
    exit 1
}

Write-Host ""
